/* PCI Configuration Space Access
 * Implements basic PCI configuration space read/write for virtio devices
 */

#include "../include/pci.h"
#include "../include/uk/print.h"
#include "../include/uk/errno.h"
#include <stdint.h>

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA   0xCFC

/* PCI Configuration Space Address Format:
 * 31    - Enable bit
 * 30:24 - Reserved
 * 23:16 - Bus number
 * 15:11 - Device number
 * 10:8  - Function number
 * 7:2   - Register number
 * 1:0   - Reserved (must be 0)
 */

static inline uint8_t inb(uint16_t port) {
    uint8_t value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outb(uint16_t port, uint8_t value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t value;
    asm volatile("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outw(uint16_t port, uint16_t value) {
    asm volatile("outw %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t value;
    asm volatile("inl %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outl(uint16_t port, uint32_t value) {
    asm volatile("outl %0, %1" : : "a"(value), "Nd"(port));
}

/* Build PCI configuration address */
static uint32_t pci_make_addr(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset) {
    return (1U << 31) | (bus << 16) | (device << 11) | (function << 8) | (offset & 0xFC);
}

/* Read from PCI configuration space */
/* On real hardware, this should be safe - PCI config space access is standardized */
uint32_t pci_config_read(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset) {
    uint32_t addr = pci_make_addr(bus, device, function, offset);
    outl(PCI_CONFIG_ADDRESS, addr);
    /* Small delay to ensure address is set before reading data */
    asm volatile("" ::: "memory");
    return inl(PCI_CONFIG_DATA);
}

/* Write to PCI configuration space */
void pci_config_write(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint32_t value) {
    uint32_t addr = pci_make_addr(bus, device, function, offset);
    outl(PCI_CONFIG_ADDRESS, addr);
    outl(PCI_CONFIG_DATA, value);
}

/* Read 8-bit value */
uint8_t pci_config_read8(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset) {
    uint32_t value = pci_config_read(bus, device, function, offset);
    return (uint8_t)(value >> ((offset & 3) * 8));
}

/* Write 8-bit value */
void pci_config_write8(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint8_t value) {
    uint32_t addr = pci_make_addr(bus, device, function, offset);
    uint32_t mask = 0xFF << ((offset & 3) * 8);
    uint32_t old = pci_config_read(bus, device, function, offset);
    uint32_t new_val = (old & ~mask) | ((uint32_t)value << ((offset & 3) * 8));
    pci_config_write(bus, device, function, offset, new_val);
}

/* Read 16-bit value */
uint16_t pci_config_read16(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset) {
    uint32_t value = pci_config_read(bus, device, function, offset);
    return (uint16_t)(value >> ((offset & 2) * 8));
}

/* Write 16-bit value */
void pci_config_write16(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint16_t value) {
    uint32_t addr = pci_make_addr(bus, device, function, offset);
    uint32_t mask = 0xFFFF << ((offset & 2) * 8);
    uint32_t old = pci_config_read(bus, device, function, offset);
    uint32_t new_val = (old & ~mask) | ((uint32_t)value << ((offset & 2) * 8));
    pci_config_write(bus, device, function, offset, new_val);
}

/* Read PCI BAR (Base Address Register) */
uint32_t pci_read_bar(uint8_t bus, uint8_t device, uint8_t function, uint8_t bar_num) {
    uint8_t offset = 0x10 + (bar_num * 4); /* BARs start at offset 0x10 */
    return pci_config_read(bus, device, function, offset);
}

/* Find virtio-net device and return BAR0 address */
/* On real hardware, virtio devices don't exist, so this will return -1 */
/* This function is safe on real hardware - PCI config space access is standardized */
/* and non-existent devices return 0xFFFF for vendor ID */
int pci_find_virtio_net(uint8_t *bus, uint8_t *device, uint8_t *function) {
    /* Scan PCI bus 0 for virtio-net device */
    /* QEMU virtio-net-pci uses:
     * - Vendor ID: 0x1AF4 (Red Hat)
     * - Device ID: 0x1000 (virtio-net)
     */
    /* Note: On real hardware, this scan is safe and fast - it just reads PCI config space */
    /* Non-existent devices return 0xFFFF for vendor ID, which we check for */
    /* We limit the scan to prevent any potential issues on problematic hardware */
    
    /* Quick test: Check if PCI config space is accessible by reading device 0, function 0 */
    /* This should always be valid (host bridge) */
    uint32_t test_id = pci_config_read(0, 0, 0, 0);
    uint16_t test_vendor = (uint16_t)(test_id & 0xFFFF);
    
    /* If we can't read a valid vendor ID from device 0, PCI might not be accessible */
    /* In this case, skip the scan to avoid potential hangs */
    if (test_vendor == 0xFFFF || test_vendor == 0x0000) {
        /* PCI config space might not be accessible - skip scan */
        return -1;
    }
    
    /* Scan devices 0-31, functions 0-7 on bus 0 */
    /* Limit scan to first few devices to be safe on real hardware */
    for (uint8_t dev = 0; dev < 32; dev++) {
        for (uint8_t func = 0; func < 8; func++) {
            /* Read vendor/device ID (offset 0) */
            uint32_t id = pci_config_read(0, dev, func, 0);
            uint16_t vendor_id = (uint16_t)(id & 0xFFFF);
            uint16_t device_id = (uint16_t)(id >> 16);
            
            /* Check for valid device (vendor ID != 0xFFFF means device exists) */
            if (vendor_id != 0xFFFF && vendor_id != 0x0000) {
                /* QEMU virtio-net-pci: Vendor 0x1AF4, Device 0x1000 */
                if (vendor_id == 0x1AF4 && device_id == 0x1000) {
                    *bus = 0;
                    *device = dev;
                    *function = func;
                    return 0; /* Found */
                }
            }
        }
    }
    return -1; /* Not found (normal on real hardware) */
}

/* Find PCI capability by ID */
/* Returns capability offset (0 if not found) */
uint8_t pci_find_capability(uint8_t bus, uint8_t device, uint8_t function, uint8_t cap_id) {
    /* Read capability pointer from status register */
    uint16_t status = pci_config_read16(bus, device, function, 0x04);
    if (!(status & 0x10)) {
        /* Capability list not supported */
        return 0;
    }
    
    /* Get capability list pointer (offset 0x34 in PCI config space) */
    uint8_t cap_ptr = pci_config_read8(bus, device, function, PCI_CAPABILITY_LIST);
    if (cap_ptr == 0 || cap_ptr == 0xFF) {
        return 0; /* No capabilities */
    }
    
    /* Scan capability list */
    uint8_t next = cap_ptr;
    int iterations = 0;
    while (next != 0 && iterations < 48) { /* Max 48 capabilities */
        uint8_t offset = next;
        uint8_t id = pci_config_read8(bus, device, function, offset);
        
        /* Debug: log all capabilities found (only first few to avoid spam) */
        if (iterations < 5) { /* Limit logging */
            /* Use printf-style logging if available, otherwise skip */
            /* uk_pr_info("pci_find_capability: Found capability at offset 0x%x, ID=0x%x (looking for 0x%x)\n",
                       offset, id, cap_id); */
        }
        
        if (id == cap_id) {
            return offset; /* Found */
        }
        
        /* Get next capability pointer */
        next = pci_config_read8(bus, device, function, offset + 1);
        if (next < 0x40) {
            /* Invalid pointer - capability list ends */
            break;
        }
        iterations++;
    }
    
    return 0; /* Not found */
}

