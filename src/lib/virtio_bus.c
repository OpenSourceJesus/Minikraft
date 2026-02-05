/* VirtIO Bus Implementation - PCI/MMIO communication layer for QEMU virtio devices
 * This is the low-level bus implementation that provides MMIO access and device discovery.
 * The virtio-net driver (virtio_net.c) uses these functions to communicate with QEMU.
 */

#include "../include/virtio/virtio_bus.h"
#include "../include/virtio/virtqueue.h"
#include "../include/virtio/virtio_ring.h"
#include "../include/pci.h"
#include "../kernel/memory.h"
#include "../kernel/string.h"
#include "../kernel/console.h"
#include "../include/uk/print.h"
#include "../include/uk/sglist.h"
#include "../include/uk/errno.h"
#include <stdint.h>

/* I/O port access functions for I/O space BARs */
static inline uint8_t io_inb(uint16_t port) {
    uint8_t value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_outb(uint16_t port, uint8_t value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint16_t io_inw(uint16_t port) {
    uint16_t value;
    asm volatile("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_outw(uint16_t port, uint16_t value) {
    asm volatile("outw %0, %1" : : "a"(value), "Nd"(port));
    /* I/O port writes are immediately visible to QEMU, but add a small delay for safety */
    asm volatile("" ::: "memory");
}

static inline uint32_t io_inl(uint16_t port) {
    uint32_t value;
    asm volatile("inl %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_outl(uint16_t port, uint32_t value) {
    asm volatile("outl %0, %1" : : "a"(value), "Nd"(port));
    /* I/O port writes are immediately visible to QEMU, but add a small delay for safety */
    asm volatile("" ::: "memory");
}

/* Virtio MMIO register offsets (used by modern virtio-pci in BAR) */
/* These are the offsets within the MMIO BAR region */
#define VIRTIO_MMIO_MAGIC_VALUE         0x000  /* Should read 0x74726976 */
#define VIRTIO_MMIO_VERSION             0x004  /* Should read 0x2 */
#define VIRTIO_MMIO_DEVICE_ID           0x008
#define VIRTIO_MMIO_VENDOR_ID           0x00C
#define VIRTIO_MMIO_DEVICE_FEATURES      0x010  /* Low 32 bits */
#define VIRTIO_MMIO_DEVICE_FEATURES_SEL 0x014
#define VIRTIO_MMIO_DRIVER_FEATURES     0x020  /* Low 32 bits */
#define VIRTIO_MMIO_DRIVER_FEATURES_SEL 0x024
#define VIRTIO_MMIO_QUEUE_SEL           0x030
#define VIRTIO_MMIO_QUEUE_NUM_MAX       0x034
#define VIRTIO_MMIO_QUEUE_NUM           0x038
#define VIRTIO_MMIO_QUEUE_READY        0x044
#define VIRTIO_MMIO_QUEUE_NOTIFY       0x050
#define VIRTIO_MMIO_INTERRUPT_STATUS    0x060
#define VIRTIO_MMIO_INTERRUPT_ACK       0x064
#define VIRTIO_MMIO_STATUS              0x070
#define VIRTIO_MMIO_QUEUE_DESC_LOW     0x080
#define VIRTIO_MMIO_QUEUE_DESC_HIGH     0x084
#define VIRTIO_MMIO_QUEUE_AVAIL_LOW     0x090
#define VIRTIO_MMIO_QUEUE_AVAIL_HIGH    0x094
#define VIRTIO_MMIO_QUEUE_USED_LOW      0x0A0
#define VIRTIO_MMIO_QUEUE_USED_HIGH     0x0A4
#define VIRTIO_MMIO_CONFIG_GENERATION   0x0FC

/* Legacy PCI register offsets (I/O space access) */
#define VIRTIO_PCI_HOST_FEATURES        0x00
#define VIRTIO_PCI_GUEST_FEATURES       0x04
#define VIRTIO_PCI_QUEUE_PFN            0x08
#define VIRTIO_PCI_QUEUE_NUM            0x0C
#define VIRTIO_PCI_QUEUE_SEL           0x0E
#define VIRTIO_PCI_QUEUE_NOTIFY        0x10
#define VIRTIO_PCI_STATUS              0x12
#define VIRTIO_PCI_ISR                 0x13
#define VIRTIO_PCI_CONFIG              0x14
#define VIRTIO_PCI_QUEUE_SIZE          0x0C  /* Read queue size from this offset */

/* MMIO BAR address (BAR0) - exported for use in virtqueue.c */
uint32_t virtio_mmio_base = 0;

/* Legacy PCI base address (memory-mapped, like Unikraft's pci_dev->base) */
uint32_t virtio_pci_legacy_base = 0;  /* Exported for virtqueue.c */

/* Device mode: 0 = unknown, 1 = legacy PCI, 2 = modern MMIO, 3 = modern PCI */
int virtio_device_mode = 0;  /* Exported for virtqueue.c */

/* Track if BAR is I/O space (1) or memory space (0) */
int virtio_bar_is_io_space = 0;

/* Modern PCI capability offsets */
uint8_t virtio_pci_common_cap = 0;
uint8_t virtio_pci_notify_cap = 0;
uint8_t virtio_pci_isr_cap = 0;
uint8_t virtio_pci_device_cap = 0;
uint32_t virtio_pci_notify_offset_multiplier = 0;

/* PCI bus/device/function for modern PCI access */
static uint8_t virtio_pci_bus_num = 0;
static uint8_t virtio_pci_device_num = 0;
static uint8_t virtio_pci_function_num = 0;

/* Legacy PCI access functions - use I/O ports for I/O space BARs, memory-mapped for memory space */
/* Inline versions for internal use */
static inline uint32_t virtio_pci_legacy_read32_inline(uint32_t offset) {
    if (virtio_bar_is_io_space) {
        uint16_t port = (uint16_t)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        uint32_t value = io_inl(port);
        asm volatile("" ::: "memory");
        return value;
    } else {
        volatile uint32_t *reg = (volatile uint32_t *)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        uint32_t value = *reg;
        asm volatile("" ::: "memory");
        return value;
    }
}

static inline void virtio_pci_legacy_write32_inline(uint32_t offset, uint32_t value) {
    if (virtio_bar_is_io_space) {
        uint16_t port = (uint16_t)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        io_outl(port, value);
        asm volatile("" ::: "memory");
    } else {
        volatile uint32_t *reg = (volatile uint32_t *)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        *reg = value;
        asm volatile("" ::: "memory");
    }
}

static inline uint16_t virtio_pci_legacy_read16_inline(uint32_t offset) {
    if (virtio_bar_is_io_space) {
        uint16_t port = (uint16_t)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        uint16_t value = io_inw(port);
        asm volatile("" ::: "memory");
        return value;
    } else {
        volatile uint16_t *reg = (volatile uint16_t *)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        uint16_t value = *reg;
        asm volatile("" ::: "memory");
        return value;
    }
}

static inline void virtio_pci_legacy_write16_inline(uint32_t offset, uint16_t value) {
    if (virtio_bar_is_io_space) {
        uint16_t port = (uint16_t)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        io_outw(port, value);
        asm volatile("" ::: "memory");
    } else {
        volatile uint16_t *reg = (volatile uint16_t *)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        *reg = value;
        asm volatile("" ::: "memory");
    }
}

/* Non-static wrapper functions for external use */
uint32_t virtio_pci_legacy_read32(uint32_t offset) {
    return virtio_pci_legacy_read32_inline(offset);
}

void virtio_pci_legacy_write32(uint32_t offset, uint32_t value) {
    virtio_pci_legacy_write32_inline(offset, value);
}

uint16_t virtio_pci_legacy_read16(uint32_t offset) {
    return virtio_pci_legacy_read16_inline(offset);
}

void virtio_pci_legacy_write16(uint32_t offset, uint16_t value) {
    virtio_pci_legacy_write16_inline(offset, value);
}

static inline uint8_t virtio_pci_legacy_read8(uint32_t offset) {
    if (virtio_bar_is_io_space) {
        uint16_t port = (uint16_t)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        uint8_t value = io_inb(port);
        asm volatile("" ::: "memory");
        return value;
    } else {
        volatile uint8_t *reg = (volatile uint8_t *)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        uint8_t value = *reg;
        asm volatile("" ::: "memory");
        return value;
    }
}

static inline void virtio_pci_legacy_write8(uint32_t offset, uint8_t value) {
    if (virtio_bar_is_io_space) {
        uint16_t port = (uint16_t)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        io_outb(port, value);
        asm volatile("" ::: "memory");
    } else {
        volatile uint8_t *reg = (volatile uint8_t *)(virtio_pci_legacy_base + offset);
        asm volatile("" ::: "memory");
        *reg = value;
        asm volatile("" ::: "memory");
    }
}

/* MMIO access functions - read/write to MMIO registers */
static inline uint32_t virtio_mmio_read32(uint32_t offset) {
    volatile uint32_t *reg = (volatile uint32_t *)(virtio_mmio_base + offset);
    /* Memory barrier before read to ensure previous writes are visible */
    asm volatile("" ::: "memory");
    uint32_t value = *reg;
    /* Memory barrier after read to ensure read completes */
    asm volatile("" ::: "memory");
    return value;
}

static inline void virtio_mmio_write32(uint32_t offset, uint32_t value) {
    volatile uint32_t *reg = (volatile uint32_t *)(virtio_mmio_base + offset);
    *reg = value;
    /* Memory barrier to ensure write completes */
    asm volatile("" ::: "memory");
}

static inline uint16_t virtio_mmio_read16(uint32_t offset) {
    volatile uint16_t *reg = (volatile uint16_t *)(virtio_mmio_base + offset);
    asm volatile("" ::: "memory");
    uint16_t value = *reg;
    asm volatile("" ::: "memory");
    return value;
}

static inline void virtio_mmio_write16(uint32_t offset, uint16_t value) {
    volatile uint16_t *reg = (volatile uint16_t *)(virtio_mmio_base + offset);
    *reg = value;
    asm volatile("" ::: "memory");
}

static inline uint8_t virtio_mmio_read8(uint32_t offset) {
    volatile uint8_t *reg = (volatile uint8_t *)(virtio_mmio_base + offset);
    asm volatile("" ::: "memory");
    uint8_t value = *reg;
    asm volatile("" ::: "memory");
    return value;
}

static inline void virtio_mmio_write8(uint32_t offset, uint8_t value) {
    volatile uint8_t *reg = (volatile uint8_t *)(virtio_mmio_base + offset);
    *reg = value;
    asm volatile("" ::: "memory");
}

/* Modern PCI capability access functions */
/* Modern PCI uses capability structures with BAR and offset */
static inline uint32_t virtio_pci_modern_read_cap32(uint8_t cap_offset, uint8_t offset) {
    /* Read capability structure: offset 4 = BAR, offset 8 = offset within BAR */
    uint32_t bar = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 4);
    uint32_t bar_offset = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 8);
    
    uint32_t bar_base = bar & ~0xF;
    uint32_t offset_in_bar = bar_offset & 0xFFFFFFFF;
    
    volatile uint32_t *reg = (volatile uint32_t *)(bar_base + offset_in_bar + offset);
    asm volatile("" ::: "memory");
    uint32_t value = *reg;
    asm volatile("" ::: "memory");
    return value;
}

static inline void virtio_pci_modern_write_cap32(uint8_t cap_offset, uint8_t offset, uint32_t value) {
    uint32_t bar = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 4);
    uint32_t bar_offset = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 8);
    
    uint32_t bar_base = bar & ~0xF;
    uint32_t offset_in_bar = bar_offset & 0xFFFFFFFF;
    
    volatile uint32_t *reg = (volatile uint32_t *)(bar_base + offset_in_bar + offset);
    asm volatile("" ::: "memory");
    *reg = value;
    asm volatile("" ::: "memory");
}

static inline uint16_t virtio_pci_modern_read_cap16(uint8_t cap_offset, uint8_t offset) {
    uint32_t bar = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 4);
    uint32_t bar_offset = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 8);
    
    uint32_t bar_base = bar & ~0xF;
    uint32_t offset_in_bar = bar_offset & 0xFFFFFFFF;
    
    volatile uint16_t *reg = (volatile uint16_t *)(bar_base + offset_in_bar + offset);
    asm volatile("" ::: "memory");
    uint16_t value = *reg;
    asm volatile("" ::: "memory");
    return value;
}

static inline void virtio_pci_modern_write_cap16(uint8_t cap_offset, uint8_t offset, uint16_t value) {
    uint32_t bar = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 4);
    uint32_t bar_offset = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 8);
    
    uint32_t bar_base = bar & ~0xF;
    uint32_t offset_in_bar = bar_offset & 0xFFFFFFFF;
    
    volatile uint16_t *reg = (volatile uint16_t *)(bar_base + offset_in_bar + offset);
    asm volatile("" ::: "memory");
    *reg = value;
    asm volatile("" ::: "memory");
}

static inline uint8_t virtio_pci_modern_read_cap8(uint8_t cap_offset, uint8_t offset) {
    uint32_t bar = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 4);
    uint32_t bar_offset = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 8);
    
    uint32_t bar_base = bar & ~0xF;
    uint32_t offset_in_bar = bar_offset & 0xFFFFFFFF;
    
    volatile uint8_t *reg = (volatile uint8_t *)(bar_base + offset_in_bar + offset);
    asm volatile("" ::: "memory");
    uint8_t value = *reg;
    asm volatile("" ::: "memory");
    return value;
}

static inline void virtio_pci_modern_write_cap8(uint8_t cap_offset, uint8_t offset, uint8_t value) {
    uint32_t bar = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 4);
    uint32_t bar_offset = pci_config_read(virtio_pci_bus_num, virtio_pci_device_num, virtio_pci_function_num, cap_offset + 8);
    
    uint32_t bar_base = bar & ~0xF;
    uint32_t offset_in_bar = bar_offset & 0xFFFFFFFF;
    
    volatile uint8_t *reg = (volatile uint8_t *)(bar_base + offset_in_bar + offset);
    asm volatile("" ::: "memory");
    *reg = value;
    asm volatile("" ::: "memory");
}

/* Exported modern PCI access functions */
uint32_t virtio_pci_modern_read32(uint8_t cap_offset, uint8_t offset) {
    return virtio_pci_modern_read_cap32(cap_offset, offset);
}

void virtio_pci_modern_write32(uint8_t cap_offset, uint8_t offset, uint32_t value) {
    virtio_pci_modern_write_cap32(cap_offset, offset, value);
}

uint16_t virtio_pci_modern_read16(uint8_t cap_offset, uint8_t offset) {
    return virtio_pci_modern_read_cap16(cap_offset, offset);
}

void virtio_pci_modern_write16(uint8_t cap_offset, uint8_t offset, uint16_t value) {
    virtio_pci_modern_write_cap16(cap_offset, offset, value);
}

uint8_t virtio_pci_modern_read8(uint8_t cap_offset, uint8_t offset) {
    return virtio_pci_modern_read_cap8(cap_offset, offset);
}

void virtio_pci_modern_write8(uint8_t cap_offset, uint8_t offset, uint8_t value) {
    virtio_pci_modern_write_cap8(cap_offset, offset, value);
}

static struct virtio_driver *drivers[8];
static int driver_count = 0;

/* PCI device information for virtio-net */
uint8_t virtio_pci_bus = 0;
uint8_t virtio_pci_device = 0;
uint8_t virtio_pci_function = 0;
int virtio_pci_found = 0;

void virtio_bus_register_driver(struct virtio_driver *drv) {
    if (driver_count < 8) {
        drivers[driver_count++] = drv;
#ifdef ENABLE_LOGGING
        uk_pr_info("Registered virtio driver, count: %d\n", driver_count);
#endif
    }
}

__u64 virtio_feature_get(struct virtio_dev *vdev) {
    (void)vdev;
    if (!virtio_pci_found) {
        goto fallback;
    }
    
    if (virtio_device_mode == 1) {
        /* Legacy PCI mode - read from memory-mapped or I/O port registers */
        uint32_t features = virtio_pci_legacy_read32(VIRTIO_PCI_HOST_FEATURES);
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Read host features from legacy PCI 0x%x: 0x%x\n",
                   virtio_pci_legacy_base, features);
#endif
        
        /* If features are all zero, device might not be responding - use fallback */
        if (features == 0) {
#ifdef ENABLE_LOGGING
            uk_pr_warn("virtio: Legacy PCI read returned zero features, using fallback\n");
#endif
            goto fallback;
        }
        
        /* Legacy mode only supports 32-bit features */
        return (__u64)features;
    } else if (virtio_device_mode == 3 && virtio_pci_common_cap != 0) {
        /* Modern PCI mode - read from Common capability */
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x00, 0); /* Select low 32 bits */
        uint32_t features_low = virtio_pci_modern_read32(virtio_pci_common_cap, 0x04);
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x00, 1); /* Select high 32 bits */
        uint32_t features_high = virtio_pci_modern_read32(virtio_pci_common_cap, 0x04);
        
        __u64 features = ((__u64)features_high << 32) | features_low;
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Read host features from modern PCI: 0x%llx\n", (unsigned long long)features);
#endif
        return features;
    } else if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
        /* Modern MMIO mode - read from MMIO registers */
        /* First select low 32 bits (select 0) */
        virtio_mmio_write32(VIRTIO_MMIO_DEVICE_FEATURES_SEL, 0);
        uint32_t features_low = virtio_mmio_read32(VIRTIO_MMIO_DEVICE_FEATURES);
        
        /* Then select high 32 bits (select 1) */
        virtio_mmio_write32(VIRTIO_MMIO_DEVICE_FEATURES_SEL, 1);
        uint32_t features_high = virtio_mmio_read32(VIRTIO_MMIO_DEVICE_FEATURES);
        
        __u64 features = ((__u64)features_high << 32) | features_low;
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Read host features from MMIO 0x%x: low=0x%x, high=0x%x, combined=0x%llx\n",
                   virtio_mmio_base, features_low, features_high, (unsigned long long)features);
#endif
        
        /* If features are all zero, MMIO might not be working */
        if (features == 0) {
#ifdef ENABLE_LOGGING
            uk_pr_warn("virtio: MMIO read returned zero features, trying fallback\n");
#endif
            goto fallback;
        }
        
        return features;
    }
    
fallback:
    /* Fallback: return basic features */
    __u64 fallback_features = (1ULL << VIRTIO_F_VERSION_1) |
                              (1ULL << VIRTIO_NET_F_MAC) |
                              (1ULL << VIRTIO_NET_F_STATUS);
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio: Using fallback features (device not available): 0x%llx\n",
               (unsigned long long)fallback_features);
#endif
    return fallback_features;
}

void virtio_feature_set(struct virtio_dev *vdev) {
    if (!virtio_pci_found || !vdev) {
        return;
    }
    
    if (virtio_device_mode == 1) {
        /* Legacy PCI mode - write to memory-mapped registers */
        virtio_pci_legacy_write32(VIRTIO_PCI_GUEST_FEATURES, (uint32_t)(vdev->features & 0xFFFFFFFF));
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Features negotiated (legacy): 0x%x\n", (uint32_t)(vdev->features & 0xFFFFFFFF));
#endif
    } else if (virtio_device_mode == 3 && virtio_pci_common_cap != 0) {
        /* Modern PCI mode - write to Common capability */
        /* 0x08 = DriverFeaturesSel, 0x0C = DriverFeatures */
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x08, 0); /* Select low 32 bits */
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x0C, (uint32_t)(vdev->features & 0xFFFFFFFF));
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x08, 1); /* Select high 32 bits */
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x0C, (uint32_t)(vdev->features >> 32));
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Features negotiated (modern PCI): 0x%llx\n", (unsigned long long)vdev->features);
#endif
    } else if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
        /* Modern MMIO mode - write to MMIO registers */
        /* First write low 32 bits (select 0) */
        virtio_mmio_write32(VIRTIO_MMIO_DRIVER_FEATURES_SEL, 0);
        uint32_t features_low = (uint32_t)(vdev->features & 0xFFFFFFFF);
        virtio_mmio_write32(VIRTIO_MMIO_DRIVER_FEATURES, features_low);
        
        /* Then write high 32 bits (select 1) */
        virtio_mmio_write32(VIRTIO_MMIO_DRIVER_FEATURES_SEL, 1);
        uint32_t features_high = (uint32_t)(vdev->features >> 32);
        virtio_mmio_write32(VIRTIO_MMIO_DRIVER_FEATURES, features_high);
        
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Features negotiated (MMIO): 0x%llx\n", (unsigned long long)vdev->features);
#endif
    }
}

void virtio_dev_status_update(struct virtio_dev *vdev, __u8 status) {
    (void)vdev;
    if (!virtio_pci_found) {
        return;
    }
    
    if (virtio_device_mode == 1) {
        /* Legacy PCI mode - write to memory-mapped registers */
        virtio_pci_legacy_write8(VIRTIO_PCI_STATUS, status);
        
        /* Log status changes */
#ifdef ENABLE_LOGGING
        if (status & VIRTIO_CONFIG_STATUS_DRIVER_OK) {
            uk_pr_info("virtio: Device status set to DRIVER_OK (legacy PCI 0x%x)\n", virtio_pci_legacy_base);
            uk_pr_info("virtio: QEMU should now be able to forward packets to the guest\n");
        } else if (status & VIRTIO_CONFIG_STATUS_FEATURES_OK) {
            uk_pr_info("virtio: Device status: FEATURES_OK (0x%x)\n", status);
        } else if (status & VIRTIO_CONFIG_STATUS_DRIVER) {
            uk_pr_info("virtio: Device status: DRIVER (0x%x)\n", status);
        } else if (status & VIRTIO_CONFIG_STATUS_ACK) {
            uk_pr_info("virtio: Device status: ACK (0x%x)\n", status);
        }
#endif
        
        /* Verify status was written correctly */
        uint8_t status_read = virtio_pci_legacy_read8(VIRTIO_PCI_STATUS);
        if (status_read != status) {
#ifdef ENABLE_LOGGING
            uk_pr_warn("virtio: Status write mismatch: wrote 0x%x, read 0x%x\n", status, status_read);
#endif
        }
    } else if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
        /* Modern MMIO mode - write to MMIO */
        virtio_mmio_write8(VIRTIO_MMIO_STATUS, status);
        if (status & VIRTIO_CONFIG_STATUS_DRIVER_OK) {
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio: Device status set to DRIVER_OK (MMIO 0x%x)\n", virtio_mmio_base);
            uk_pr_info("virtio: QEMU should now be able to forward packets to the guest\n");
#endif
        }
    }
}

void virtio_dev_drv_up(struct virtio_dev *vdev) {
    (void)vdev;
    /* Set device status to DRIVER_OK - this tells QEMU the driver is ready */
    /* CRITICAL: QEMU won't process packets until status is DRIVER_OK */
    /* Read current status and add DRIVER_OK bit */
    uint8_t current_status = 0;
    if (virtio_device_mode == 1 && virtio_pci_legacy_base != 0) {
        current_status = virtio_pci_legacy_read8(VIRTIO_PCI_STATUS);
    } else if (virtio_device_mode == 3 && virtio_pci_common_cap != 0) {
        current_status = virtio_pci_modern_read8(virtio_pci_common_cap, 0x14);
    } else if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
        current_status = virtio_mmio_read8(VIRTIO_MMIO_STATUS);
    }
    /* Add DRIVER_OK bit to current status */
    uint8_t new_status = current_status | VIRTIO_CONFIG_STATUS_DRIVER_OK;
    virtio_dev_status_update(vdev, new_status);
}

void virtio_config_get(struct virtio_dev *vdev, __u16 offset, void *buf,
                      __sz len, int unaligned) {
    (void)vdev;
    (void)unaligned;
    if (!virtio_pci_found) {
        goto fallback;
    }
    
    if (virtio_device_mode == 1) {
        /* Legacy PCI mode - read from memory-mapped config region */
        uint8_t *dst = (uint8_t *)buf;
        uint32_t config_offset = VIRTIO_PCI_CONFIG + offset;
        for (__sz i = 0; i < len; i++) {
            dst[i] = virtio_pci_legacy_read8(config_offset + i);
        }
        return;
    } else if (virtio_device_mode == 3 && virtio_pci_device_cap != 0) {
        /* Modern PCI mode - read from Device capability */
        uint8_t *dst = (uint8_t *)buf;
        for (__sz i = 0; i < len; i++) {
            dst[i] = virtio_pci_modern_read8(virtio_pci_device_cap, (uint8_t)(offset + i));
        }
        return;
    } else if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
        /* Modern MMIO mode - read from MMIO config space */
        /* For virtio MMIO, config space starts at offset 0x100 */
        uint8_t *dst = (uint8_t *)buf;
        uint32_t config_offset = 0x100 + offset;
        for (__sz i = 0; i < len; i++) {
            dst[i] = virtio_mmio_read8(config_offset + i);
        }
        return;
    }
    
fallback:
    /* Fallback: return stub MAC */
    if (offset == 0 && len == 6) {
        unsigned char *mac = (unsigned char *)buf;
        mac[0] = 0x02;  /* Locally administered */
        mac[1] = 0x00;
        mac[2] = 0x00;
        mac[3] = 0x00;
        mac[4] = 0x00;
        mac[5] = 0x01;
    } else if (offset == 8 && len == 2) {
        /* MTU */
        __u16 *mtu = (__u16 *)buf;
        *mtu = 1500;
    } else {
        memset(buf, 0, len);
    }
}

int virtio_find_vqs(struct virtio_dev *vdev, int nvqs, __u16 *desc_sizes) {
    (void)vdev;
    int i;
    for (i = 0; i < nvqs; i++)
        desc_sizes[i] = 256;  /* Default queue size */
    return nvqs;
}

/* Try to detect and initialize modern PCI mode */
static int try_modern_pci_mode(void) {
    extern uint8_t pci_find_capability(uint8_t bus, uint8_t device, uint8_t function, uint8_t cap_id);
    
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Attempting to detect modern PCI mode...\n");
    console_puts_serial("[VIO] Attempting modern PCI detection...\n");
#endif
    
    /* Store PCI coordinates for modern PCI access */
    virtio_pci_bus_num = virtio_pci_bus;
    virtio_pci_device_num = virtio_pci_device;
    virtio_pci_function_num = virtio_pci_function;
    
    /* Check if device supports capabilities list */
    uint16_t status = pci_config_read16(virtio_pci_bus, virtio_pci_device, virtio_pci_function, 0x04);
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: PCI status register = 0x%x (capabilities bit = %s)\n",
               status, (status & 0x10) ? "set" : "not set");
#endif
    if (!(status & 0x10)) {
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: Device does not support PCI capabilities list (status=0x%x)\n", status);
#endif
#ifdef ENABLE_LOGGING
        console_puts_serial("[VIO] Device does not support capabilities list\n");
#endif
        return 0;
    }
    
    /* Get capability list pointer */
    uint8_t cap_list_ptr = pci_config_read8(virtio_pci_bus, virtio_pci_device, virtio_pci_function, PCI_CAPABILITY_LIST);
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Capability list pointer = 0x%x\n", cap_list_ptr);
    console_puts_serial("[VIO] Capability list pointer = 0x");
    if (cap_list_ptr == 0) {
        console_puts_serial("0");
    } else {
        char hex[8];
        int pos = 0;
        for (int i = 1; i >= 0; i--) {
            uint8_t nibble = (cap_list_ptr >> (i * 4)) & 0xF;
            hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
        }
        hex[pos] = '\0';
        console_puts_serial(hex);
    }
    console_puts_serial("\n");
#endif
    
    if (cap_list_ptr == 0 || cap_list_ptr == 0xFF) {
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: No capability list (pointer = 0x%x)\n", cap_list_ptr);
        console_puts_serial("[VIO] No capability list found\n");
#endif
        return 0;
    }
    
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Device supports capabilities list, scanning...\n");
    console_puts_serial("[VIO] Scanning capabilities...\n");
#endif
    
    /* Find Virtio PCI capabilities */
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Searching for Common capability (ID=0x%x)...\n", PCI_CAP_ID_VIRTIO_PCI_COMMON);
#endif
    virtio_pci_common_cap = pci_find_capability(virtio_pci_bus, virtio_pci_device, virtio_pci_function, PCI_CAP_ID_VIRTIO_PCI_COMMON);
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Common capability search result: 0x%x\n", virtio_pci_common_cap);
#endif
    if (virtio_pci_common_cap == 0) {
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: Modern PCI Common capability not found - device may be legacy-only\n");
#endif
#ifdef ENABLE_LOGGING
        console_puts_serial("[VIO] Common capability not found - using legacy mode\n");
#endif
        return 0;
    }
    
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Searching for Notify capability (ID=0x%x)...\n", PCI_CAP_ID_VIRTIO_PCI_NOTIFY);
#endif
    virtio_pci_notify_cap = pci_find_capability(virtio_pci_bus, virtio_pci_device, virtio_pci_function, PCI_CAP_ID_VIRTIO_PCI_NOTIFY);
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Notify capability search result: 0x%x\n", virtio_pci_notify_cap);
#endif
    if (virtio_pci_notify_cap == 0) {
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: Modern PCI Notify capability not found\n");
#endif
#ifdef ENABLE_LOGGING
        console_puts_serial("[VIO] Notify capability not found\n");
#endif
        return 0;
    }
    
    virtio_pci_isr_cap = pci_find_capability(virtio_pci_bus, virtio_pci_device, virtio_pci_function, PCI_CAP_ID_VIRTIO_PCI_ISR);
    virtio_pci_device_cap = pci_find_capability(virtio_pci_bus, virtio_pci_device, virtio_pci_function, PCI_CAP_ID_VIRTIO_PCI_DEVICE);
    
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Found modern PCI capabilities: Common=0x%x, Notify=0x%x, ISR=0x%x, Device=0x%x\n",
               virtio_pci_common_cap, virtio_pci_notify_cap, virtio_pci_isr_cap, virtio_pci_device_cap);
#endif
    
    /* Read notify offset multiplier from notify capability (offset 4) */
    uint32_t notify_cap_data = pci_config_read(virtio_pci_bus, virtio_pci_device, virtio_pci_function, virtio_pci_notify_cap + 4);
    virtio_pci_notify_offset_multiplier = notify_cap_data >> 16;
    if (virtio_pci_notify_offset_multiplier == 0) {
        virtio_pci_notify_offset_multiplier = 2; /* Default */
    }
    
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Notify offset multiplier = %u\n", virtio_pci_notify_offset_multiplier);
#endif
    
        /* Try reading device features from Common capability to verify it works */
        /* Common capability structure offsets:
         * 0x00 = DeviceFeaturesSel
         * 0x04 = DeviceFeatures
         */
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x00, 0); /* Select low 32 bits */
        uint32_t features_low = virtio_pci_modern_read32(virtio_pci_common_cap, 0x04);
    
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Modern PCI features (low) = 0x%x\n", features_low);
#endif
    
    if (features_low == 0xFFFFFFFF || features_low == 0) {
#ifdef ENABLE_LOGGING
        uk_pr_warn("virtio_bus_init: Modern PCI features read invalid, may not work\n");
#endif
        /* Still try it - features might be 0 */
    }
    
    virtio_device_mode = 3; /* Modern PCI mode */
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: Detected modern PCI mode\n");
#endif
    return 1;
}

/* Try to detect and initialize legacy PCI mode */
static int try_legacy_pci_mode(void) {
    /* For legacy PCI, BAR0 can be memory-mapped or I/O space */
    /* Read BAR0 - if it's valid, try accessing it as legacy PCI */
    uint32_t bar0 = pci_read_bar(virtio_pci_bus, virtio_pci_device, virtio_pci_function, 0);
    
    if (bar0 == 0 || bar0 == 0xFFFFFFFF) {
        return 0; /* Invalid BAR */
    }
    
    /* Check if it's memory space (bit 0 = 0) or I/O space (bit 0 = 1) */
    if ((bar0 & 0x1) == 0) {
        /* Memory space BAR - use as legacy PCI base (memory-mapped) */
        uint32_t base = bar0 & ~0xF;
        virtio_pci_legacy_base = base;
        virtio_bar_is_io_space = 0;
        
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: Trying legacy PCI mode (memory space), base = 0x%x\n", base);
        
        /* Try reading status register to verify it works */
        uint8_t status = virtio_pci_legacy_read8(VIRTIO_PCI_STATUS);
        uk_pr_info("virtio_bus_init: Legacy PCI status read = 0x%x\n", status);
        
        /* Try reading host features to verify device responds */
        uint32_t features = virtio_pci_legacy_read32(VIRTIO_PCI_HOST_FEATURES);
        uk_pr_info("virtio_bus_init: Legacy PCI features read = 0x%x\n", features);
#else
        /* Try reading status register to verify it works */
        uint8_t status = virtio_pci_legacy_read8(VIRTIO_PCI_STATUS);
        
        /* Try reading host features to verify device responds */
        uint32_t features = virtio_pci_legacy_read32(VIRTIO_PCI_HOST_FEATURES);
#endif
        
        /* Accept if we get reasonable values (not all 0xFF or 0x00) */
        /* Even if features is 0, if status is reasonable, try using it */
        if (status != 0xFF || features != 0xFFFFFFFF) {
            virtio_device_mode = 1;
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Detected legacy PCI mode (memory space), features = 0x%x\n", features);
#endif
            return 1;
        }
    } else {
        /* I/O space BAR - use I/O port access */
        uint32_t base = bar0 & ~0x3; /* Clear bottom 2 bits for I/O space */
        virtio_pci_legacy_base = base;
        virtio_bar_is_io_space = 1;
        
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: Trying legacy PCI mode (I/O space BAR), base = 0x%x\n", base);
        
        /* Try reading status register using I/O ports */
        uint8_t status = virtio_pci_legacy_read8(VIRTIO_PCI_STATUS);
        uk_pr_info("virtio_bus_init: Legacy PCI (I/O space) status read = 0x%x\n", status);
        
        /* Try reading host features using I/O ports */
        uint32_t features = virtio_pci_legacy_read32(VIRTIO_PCI_HOST_FEATURES);
        uk_pr_info("virtio_bus_init: Legacy PCI (I/O space) features read = 0x%x\n", features);
#else
        /* Try reading status register using I/O ports */
        uint8_t status = virtio_pci_legacy_read8(VIRTIO_PCI_STATUS);
        
        /* Try reading host features using I/O ports */
        uint32_t features = virtio_pci_legacy_read32(VIRTIO_PCI_HOST_FEATURES);
#endif
        
        /* Accept if we get reasonable values */
        if (status != 0xFF || features != 0xFFFFFFFF) {
            virtio_device_mode = 1;
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Detected legacy PCI mode (I/O space), features = 0x%x\n", features);
#endif
            return 1;
        }
    }
    
    return 0;
}

/* Initialize virtio devices - discover devices and call driver add_dev callbacks */
void virtio_bus_init(void) {
    static struct virtio_dev vdev;
    int i;
    
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: driver_count = %d\n", driver_count);
    uk_pr_info("virtio_bus_init: Scanning PCI bus for virtio devices...\n");
    uk_pr_info("virtio_bus_init: Note: virtio only works in virtualized environments (QEMU, etc.)\n");
    uk_pr_info("virtio_bus_init: On real hardware, this will fail gracefully and continue without networking\n");
#endif
    
    /* Discover PCI virtio-net device */
    /* This is safe on real hardware - it just scans PCI config space */
    /* Non-existent devices return 0xFFFF, so the scan completes quickly */
    if (pci_find_virtio_net(&virtio_pci_bus, &virtio_pci_device, &virtio_pci_function) == 0) {
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: Found virtio device - this is a virtualized environment\n");
#endif
        virtio_pci_found = 1;
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: Found virtio-net PCI device at %02x:%02x.%x\n",
                   virtio_pci_bus, virtio_pci_device, virtio_pci_function);
#endif
        
        /* Enable PCI device (set command register bit 0 = I/O space, bit 1 = memory space) */
        uint16_t command = pci_config_read16(virtio_pci_bus, virtio_pci_device, virtio_pci_function, 0x04);
        pci_config_write16(virtio_pci_bus, virtio_pci_device, virtio_pci_function, 0x04, command | 0x07);
        /* Bits: 0=I/O space, 1=Memory space, 2=Bus master */
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: Enabled PCI device (command was 0x%x, now 0x%x)\n",
                   command, command | 0x07);
#endif
        
        /* Small delay to allow device to initialize after enabling */
        for (volatile int i = 0; i < 1000; i++) {
            asm volatile("" ::: "memory");
        }
        
        /* CRITICAL: For QEMU 10.2.0, try modern PCI mode FIRST */
        /* Modern PCI uses capability structures and should work better than legacy I/O space */
        if (try_modern_pci_mode()) {
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Using modern PCI mode (preferred for QEMU 10.2.0)\n");
#endif
            /* Reset device first (write 0 to status via Common capability) */
            virtio_pci_modern_write8(virtio_pci_common_cap, 0x14, 0); /* Status offset in Common cap */
            
            /* Small delay after reset */
            for (volatile int i = 0; i < 100; i++) {
                asm volatile("" ::: "memory");
            }
            
            /* Set ACK status */
            virtio_pci_modern_write8(virtio_pci_common_cap, 0x14, VIRTIO_CONFIG_STATUS_ACK);
            
            /* Verify ACK was written */
            uint8_t status = virtio_pci_modern_read8(virtio_pci_common_cap, 0x14);
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Modern PCI status after ACK = 0x%x\n", status);
#endif
            
            /* Try reading features again after initialization */
            virtio_pci_modern_write32(virtio_pci_common_cap, 0x00, 0); /* Select low 32 bits */
            uint32_t features = virtio_pci_modern_read32(virtio_pci_common_cap, 0x04);
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Modern PCI features after init = 0x%x\n", features);
#endif
        } else if (try_legacy_pci_mode()) {
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Using legacy PCI mode\n");
#endif
            /* Reset device first (write 0 to status) */
            virtio_pci_legacy_write8(VIRTIO_PCI_STATUS, 0);
            
            /* Small delay after reset */
            for (volatile int i = 0; i < 100; i++) {
                asm volatile("" ::: "memory");
            }
            
            /* Verify reset worked */
            uint8_t status = virtio_pci_legacy_read8(VIRTIO_PCI_STATUS);
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Device status after reset = 0x%x\n", status);
#endif
            
            /* Set ACK status - device found */
            virtio_pci_legacy_write8(VIRTIO_PCI_STATUS, VIRTIO_CONFIG_STATUS_ACK);
            
            /* Verify ACK was written */
            status = virtio_pci_legacy_read8(VIRTIO_PCI_STATUS);
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Device status after ACK = 0x%x\n", status);
#endif
            
            /* Try reading features again after initialization */
            uint32_t features = virtio_pci_legacy_read32(VIRTIO_PCI_HOST_FEATURES);
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Device features after init = 0x%x\n", features);
#endif
        } else {
            /* Try modern MMIO mode (only for memory space BARs) */
            uint32_t bar0 = pci_read_bar(virtio_pci_bus, virtio_pci_device, virtio_pci_function, 0);
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: Raw BAR0 value = 0x%x\n", bar0);
#endif
            
            if (bar0 != 0 && bar0 != 0xFFFFFFFF && (bar0 & 0x1) == 0) {
                /* Memory space BAR - use MMIO layout */
                virtio_mmio_base = bar0 & ~0xF;
#ifdef ENABLE_LOGGING
                uk_pr_info("virtio_bus_init: MMIO BAR0 = 0x%x\n", virtio_mmio_base);
#endif
                
                /* Verify MMIO access by checking MagicValue */
                uint32_t magic = virtio_mmio_read32(VIRTIO_MMIO_MAGIC_VALUE);
                uint32_t version = virtio_mmio_read32(VIRTIO_MMIO_VERSION);
                uint32_t device_id = virtio_mmio_read32(VIRTIO_MMIO_DEVICE_ID);
                
#ifdef ENABLE_LOGGING
                uk_pr_info("virtio_bus_init: MMIO probe - MagicValue=0x%x (expected 0x74726976), Version=0x%x, DeviceID=0x%x\n",
                           magic, version, device_id);
#endif
                
                if (magic == 0x74726976) {
                    virtio_device_mode = 2; /* Modern MMIO mode */
#ifdef ENABLE_LOGGING
                    uk_pr_info("virtio_bus_init: Detected modern MMIO mode\n");
#endif
                    
                    /* Reset device */
                    virtio_mmio_write8(VIRTIO_MMIO_STATUS, 0);
                    /* Set ACK status */
                    virtio_mmio_write8(VIRTIO_MMIO_STATUS, VIRTIO_CONFIG_STATUS_ACK);
                } else {
#ifdef ENABLE_LOGGING
                    uk_pr_warn("virtio_bus_init: MMIO MagicValue mismatch, device may not be accessible\n");
#endif
                    virtio_mmio_base = 0;
                    virtio_device_mode = 0;
                }
            } else if (bar0 != 0 && bar0 != 0xFFFFFFFF) {
                /* I/O space BAR - fall back to legacy mode even if initial detection failed */
                /* This handles the case where BAR0 is I/O space but legacy detection didn't work */
#ifdef ENABLE_LOGGING
                uk_pr_info("virtio_bus_init: BAR0 is I/O space (0x%x), forcing legacy PCI mode\n", bar0);
#endif
                uint32_t base = bar0 & ~0x3;
                virtio_pci_legacy_base = base;
                virtio_bar_is_io_space = 1;
                virtio_device_mode = 1;
#ifdef ENABLE_LOGGING
                uk_pr_info("virtio_bus_init: Using legacy PCI mode with I/O space BAR\n");
#endif
                
                /* Reset device */
                virtio_pci_legacy_write8(VIRTIO_PCI_STATUS, 0);
                /* Set ACK status */
                virtio_pci_legacy_write8(VIRTIO_PCI_STATUS, VIRTIO_CONFIG_STATUS_ACK);
            } else {
#ifdef ENABLE_LOGGING
                uk_pr_warn("virtio_bus_init: Invalid BAR0 (0x%x), cannot initialize device\n", bar0);
#endif
                virtio_mmio_base = 0;
                virtio_device_mode = 0;
            }
        }
    } else {
        virtio_pci_found = 0;
        virtio_mmio_base = 0;
        virtio_device_mode = 0;
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: virtio-net PCI device not found (using stub mode)\n");
#endif
    }
    
    /* Initialize virtio device structure */
    memset(&vdev, 0, sizeof(vdev));
    vdev.features = 0;
    vdev.priv = NULL;
    
    /* For each registered driver, try to match and add devices */
    for (i = 0; i < driver_count; i++) {
        struct virtio_driver *drv = drivers[i];
        const struct virtio_dev_id *id;
        
        if (!drv || !drv->dev_ids || !drv->add_dev) {
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: driver %d invalid\n", i);
#endif
            continue;
        }
        
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio_bus_init: checking driver %d\n", i);
#endif
        
        /* Check if driver matches VIRTIO_ID_NET */
        for (id = drv->dev_ids; id->device_id != VIRTIO_ID_INVALID; id++) {
#ifdef ENABLE_LOGGING
            uk_pr_info("virtio_bus_init: driver device_id = %d\n", id->device_id);
#endif
            if (id->device_id == VIRTIO_ID_NET) {
#ifdef ENABLE_LOGGING
                uk_pr_info("virtio_bus_init: found virtio-net driver, initializing\n");
#endif
                
                /* Initialize driver if needed */
                if (drv->init)
                    drv->init(NULL);
                
                /* Call add_dev to register the device */
#ifdef ENABLE_LOGGING
                uk_pr_info("virtio_bus_init: calling add_dev\n");
#endif
                drv->add_dev(&vdev);
#ifdef ENABLE_LOGGING
                uk_pr_info("virtio_bus_init: add_dev returned\n");
#endif
                break;
            }
        }
    }
    
#ifdef ENABLE_LOGGING
    uk_pr_info("virtio_bus_init: done\n");
#endif
}

/* Register virtqueue address with QEMU */
/* CRITICAL: Use actual addresses from vring structure, not calculated ones */
/* This ensures QEMU sees the correct layout that matches vring_init */
void virtio_register_queue(struct virtio_dev *vdev, __u16 queue_id, 
                           void *desc_addr, void *avail_addr, void *used_addr, __u16 queue_size) {
    if (!virtio_pci_found) {
#ifdef ENABLE_LOGGING
        uk_pr_err("virtio: Cannot register queue - PCI device not found\n");
#endif
        return;
    }
    
    if (virtio_device_mode == 3 && virtio_pci_common_cap != 0) {
        /* Modern PCI mode - use Common capability queue registers */
        /* Common capability structure offsets (within the BAR region it points to):
         * 0x18: QueueSel
         * 0x1A: QueueNumMax
         * 0x1C: QueueNum
         * 0x1E: QueueReady
         * 0x24: QueueDesc (low 32 bits)
         * 0x28: QueueDesc (high 32 bits)
         * 0x2C: QueueAvail (low 32 bits)
         * 0x30: QueueAvail (high 32 bits)
         * 0x34: QueueUsed (low 32 bits)
         * 0x38: QueueUsed (high 32 bits)
         */
        
        /* Select the queue */
        virtio_pci_modern_write16(virtio_pci_common_cap, 0x18, queue_id);
        asm volatile("mfence" ::: "memory");
        
        /* Read maximum queue size */
        uint16_t queue_num_max = virtio_pci_modern_read16(virtio_pci_common_cap, 0x1A);
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Queue %u (modern PCI): QueueNumMax = 0x%x (%u)\n", queue_id, queue_num_max, queue_num_max);
#endif
        
        if (queue_num_max == 0) {
#ifdef ENABLE_LOGGING
            uk_pr_err("virtio: Queue %u is not available (QueueNumMax = 0)\n", queue_id);
#endif
            return;
        }
        
        if (queue_size > queue_num_max) {
#ifdef ENABLE_LOGGING
            uk_pr_warn("virtio: Queue %u size %u exceeds maximum %u, using %u\n",
                       queue_id, queue_size, queue_num_max, queue_num_max);
#endif
            queue_size = queue_num_max;
        }
        
        /* Set queue size */
        virtio_pci_modern_write16(virtio_pci_common_cap, 0x1C, queue_size);
        asm volatile("mfence" ::: "memory");
        
        /* Write descriptor ring address (64-bit, split into low/high) */
        uintptr_t desc_phys = (uintptr_t)desc_addr;
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x24, (uint32_t)(desc_phys & 0xFFFFFFFF));
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x28, (uint32_t)(desc_phys >> 32));
        asm volatile("mfence" ::: "memory");
        
        /* Write available ring address (64-bit) */
        uintptr_t avail_phys = (uintptr_t)avail_addr;
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x2C, (uint32_t)(avail_phys & 0xFFFFFFFF));
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x30, (uint32_t)(avail_phys >> 32));
        asm volatile("mfence" ::: "memory");
        
        /* Write used ring address (64-bit) */
        uintptr_t used_phys = (uintptr_t)used_addr;
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x34, (uint32_t)(used_phys & 0xFFFFFFFF));
        virtio_pci_modern_write32(virtio_pci_common_cap, 0x38, (uint32_t)(used_phys >> 32));
        asm volatile("mfence" ::: "memory");
        
        /* Set queue ready bit */
        virtio_pci_modern_write16(virtio_pci_common_cap, 0x1E, 1);
        asm volatile("mfence" ::: "memory");
        
        /* Verify queue is ready */
        uint16_t ready = virtio_pci_modern_read16(virtio_pci_common_cap, 0x1E);
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Queue %u (modern PCI) registered: desc=0x%lx, avail=0x%lx, used=0x%lx, ready=%u\n",
                   queue_id, (unsigned long)desc_phys, (unsigned long)avail_phys, (unsigned long)used_phys, ready);
        
        if (ready != 1) {
            uk_pr_warn("virtio: Queue %u ready bit is %u, expected 1\n", queue_id, ready);
        }
#endif
    } else if (virtio_device_mode == 1) {
        /* Legacy PCI mode - use QUEUE_PFN (page frame number) */
        /* Select the queue */
        virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, queue_id);
        /* Small delay for I/O port write to be visible to hardware */
        asm volatile("mfence" ::: "memory");
        /* Minimal delay for hardware I/O port operations (required for QEMU) */
        {
            volatile int io_delay = 10;
            while (io_delay-- > 0);
        }
        
        /* Read queue size */
        uint16_t queue_num = virtio_pci_legacy_read16(VIRTIO_PCI_QUEUE_NUM);
        
        /* Log queue number with serial console for debugging */
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] Queue registration: queue_id=");
        if (queue_id == 0) {
            console_puts_serial("0");
        } else {
            char qid_str[16];
            char tmp[16];
            memset(qid_str, 0, sizeof(qid_str));
            uint32_t qid_val = queue_id;
            int pos = 0;
            int j = 0;
            while (qid_val > 0) {
                tmp[j++] = '0' + (qid_val % 10);
                qid_val /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                qid_str[pos++] = tmp[k];
            }
            qid_str[pos] = '\0';
            console_puts_serial(qid_str);
        }
        console_puts_serial(", QueueNum=");
        if (queue_num == 0) {
            console_puts_serial("0");
        } else {
            char qnum_str[16];
            char tmp[16];
            memset(qnum_str, 0, sizeof(qnum_str));
            uint32_t qnum_val = queue_num;
            int pos = 0;
            int j = 0;
            while (qnum_val > 0) {
                tmp[j++] = '0' + (qnum_val % 10);
                qnum_val /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                qnum_str[pos++] = tmp[k];
            }
            qnum_str[pos] = '\0';
            console_puts_serial(qnum_str);
        }
        console_puts_serial("\n");
        uk_pr_info("virtio: Queue %u: QueueNum = 0x%x (%u)\n", queue_id, queue_num, queue_num);
#endif
        
        if (queue_num == 0) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] ERROR: Queue ");
            if (queue_id == 0) {
                console_puts_serial("0");
            } else {
                char qid_str[16];
                char tmp[16];
                memset(qid_str, 0, sizeof(qid_str));
                uint32_t qid_val = queue_id;
                int pos = 0;
                int j = 0;
                while (qid_val > 0) {
                    tmp[j++] = '0' + (qid_val % 10);
                    qid_val /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    qid_str[pos++] = tmp[k];
                }
                qid_str[pos] = '\0';
                console_puts_serial(qid_str);
            }
            console_puts_serial(" is not available (QueueNum = 0), cannot register!\n");
            uk_pr_err("virtio: Queue %u is not available (QueueNum = 0)\n", queue_id);
#endif
            return;
        }
        
        if (queue_size > queue_num) {
#ifdef ENABLE_LOGGING
            uk_pr_warn("virtio: Queue %u size %u exceeds maximum %u, using %u\n",
                       queue_id, queue_size, queue_num, queue_num);
#endif
            queue_size = queue_num;
        }
        
        /* Legacy PCI uses the descriptor table address as the base */
        /* Calculate physical address (assuming identity mapping) */
        uintptr_t desc_phys = (uintptr_t)desc_addr;
        /* Legacy PCI uses page frame number (PFN) - divide by page size (4096) */
        uint32_t pfn = desc_phys >> 12; /* 4KB pages */
        
        /* Write PFN to register - this activates the queue */
        /* CRITICAL: Queue should already be selected from QueueNum read above, but re-select to be sure */
        virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, queue_id);
        asm volatile("mfence" ::: "memory");
        /* Minimal delay for hardware I/O port operations (required for QEMU) */
        {
            volatile int io_delay = 10;
            while (io_delay-- > 0);
        }
        
        /* Verify queue is still selected by reading QueueNum again */
        uint16_t queue_num_verify = virtio_pci_legacy_read16(VIRTIO_PCI_QUEUE_NUM);
        if (queue_num_verify != queue_num) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] WARNING: Queue selection lost! QueueNum changed from ");
            /* Log queue_num */
            if (queue_num == 0) {
                console_puts_serial("0");
            } else {
                char qnum_str[16];
                char tmp[16];
                memset(qnum_str, 0, sizeof(qnum_str));
                uint32_t qnum_val = queue_num;
                int pos = 0;
                int j = 0;
                while (qnum_val > 0) {
                    tmp[j++] = '0' + (qnum_val % 10);
                    qnum_val /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    qnum_str[pos++] = tmp[k];
                }
                qnum_str[pos] = '\0';
                console_puts_serial(qnum_str);
            }
            console_puts_serial(" to ");
            /* Log queue_num_verify */
            if (queue_num_verify == 0) {
                console_puts_serial("0");
            } else {
                char qnum_str[16];
                char tmp[16];
                memset(qnum_str, 0, sizeof(qnum_str));
                uint32_t qnum_val = queue_num_verify;
                int pos = 0;
                int j = 0;
                while (qnum_val > 0) {
                    tmp[j++] = '0' + (qnum_val % 10);
                    qnum_val /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    qnum_str[pos++] = tmp[k];
                }
                qnum_str[pos] = '\0';
                console_puts_serial(qnum_str);
            }
            console_puts_serial(", re-selecting queue...\n");
#endif
            /* Re-select queue */
            virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, queue_id);
            asm volatile("mfence" ::: "memory");
            /* Minimal delay for hardware I/O port operations (required for QEMU) */
            {
                volatile int io_delay = 10;
                while (io_delay-- > 0);
            }
        }
        
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] Writing PFN=0x");
        /* Convert pfn to hex */
        if (pfn == 0) {
            console_puts_serial("0");
        } else {
            char pfn_hex[16];
            uint32_t val = pfn;
            int pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                pfn_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            pfn_hex[pos] = '\0';
            console_puts_serial(pfn_hex);
        }
        console_puts_serial(" to queue ");
        if (queue_id == 0) {
            console_puts_serial("0");
        } else {
            char qid_str[16];
            char tmp[16];
            memset(qid_str, 0, sizeof(qid_str));
            uint32_t qid_val = queue_id;
            int pos = 0;
            int j = 0;
            while (qid_val > 0) {
                tmp[j++] = '0' + (qid_val % 10);
                qid_val /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                qid_str[pos++] = tmp[k];
            }
            qid_str[pos] = '\0';
            console_puts_serial(qid_str);
        }
        console_puts_serial("\n");
#endif
        
        virtio_pci_legacy_write32(VIRTIO_PCI_QUEUE_PFN, pfn);
        
        /* Full memory barrier to ensure PFN write is visible to QEMU */
        asm volatile("mfence" ::: "memory");
        
        /* Minimal delay for hardware I/O port operations (required for QEMU) */
        asm volatile("mfence" ::: "memory");
        {
            volatile int io_delay = 10;
            while (io_delay-- > 0);
        }
        
        /* Re-select queue before reading PFN back (queue selection might have been lost) */
        virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, queue_id);
        asm volatile("mfence" ::: "memory");
        /* Minimal delay for hardware I/O port operations (required for QEMU) */
        {
            volatile int io_delay = 10;
            while (io_delay-- > 0);
        }
        
        /* Verify queue is activated by reading PFN back */
        uint32_t pfn_read = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
        
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] Read back PFN=0x");
        /* Convert pfn_read to hex */
        if (pfn_read == 0) {
            console_puts_serial("0");
        } else {
            char pfn_read_hex[16];
            uint32_t val = pfn_read;
            int pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                pfn_read_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            pfn_read_hex[pos] = '\0';
            console_puts_serial(pfn_read_hex);
        }
        console_puts_serial(" from queue ");
        if (queue_id == 0) {
            console_puts_serial("0");
        } else {
            char qid_str[16];
            char tmp[16];
            memset(qid_str, 0, sizeof(qid_str));
            uint32_t qid_val = queue_id;
            int pos = 0;
            int j = 0;
            while (qid_val > 0) {
                tmp[j++] = '0' + (qid_val % 10);
                qid_val /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                qid_str[pos++] = tmp[k];
            }
            qid_str[pos] = '\0';
            console_puts_serial(qid_str);
        }
        console_puts_serial("\n");
#endif
        
        /* CRITICAL: Verify descriptor address is page-aligned for legacy PCI */
        /* QEMU uses PFN * 4096 to access descriptor table, so it must be page-aligned */
        uint32_t page_offset = desc_phys & 0xFFF;
        int is_page_aligned = (page_offset == 0);
        
        /* Use console_puts_serial for critical diagnostics */
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] Queue registration (legacy PCI): queue_id=");
        /* Convert queue_id to string */
        if (queue_id == 0) {
            console_puts_serial("0");
        } else {
            char qid_str[16];
            char tmp[16];
            memset(qid_str, 0, sizeof(qid_str));
            uint32_t qid_val = queue_id;
            int pos = 0;
            int j = 0;
            while (qid_val > 0) {
                tmp[j++] = '0' + (qid_val % 10);
                qid_val /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                qid_str[pos++] = tmp[k];
            }
            qid_str[pos] = '\0';
            console_puts_serial(qid_str);
        }
        console_puts_serial(", desc_addr=0x");
        /* Convert desc_phys to hex */
        char hex_str[32];
        uint64_t val = desc_phys;
        int pos = 0;
        for (int i = 15; i >= 0; i--) {
            uint8_t nibble = (val >> (i * 4)) & 0xF;
            hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
        }
        hex_str[pos] = '\0';
        console_puts_serial(hex_str);
        console_puts_serial(", page_offset=0x");
        /* Convert page_offset to hex */
        if (page_offset == 0) {
            console_puts_serial("0");
        } else {
            char offset_hex[16];
            val = page_offset;
            pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                offset_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            offset_hex[pos] = '\0';
            console_puts_serial(offset_hex);
        }
        console_puts_serial(", page_aligned=");
        console_puts_serial(is_page_aligned ? "YES" : "NO");
        console_puts_serial(", PFN=0x");
        /* Convert pfn to hex */
        if (pfn == 0) {
            console_puts_serial("0");
        } else {
            char pfn_hex[16];
            val = pfn;
            pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                pfn_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            pfn_hex[pos] = '\0';
            console_puts_serial(pfn_hex);
        }
        console_puts_serial(", PFN_read_back=0x");
        /* Convert pfn_read to hex */
        if (pfn_read == 0) {
            console_puts_serial("0");
        } else {
            char pfn_read_hex[16];
            val = pfn_read;
            pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                pfn_read_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            pfn_read_hex[pos] = '\0';
            console_puts_serial(pfn_read_hex);
        }
#endif
        
        /* CRITICAL: Log calculated available and used ring addresses for QEMU */
        /* In legacy PCI virtio, QEMU calculates ring addresses from descriptor address */
        /* IMPORTANT: QEMU uses the actual queue size (queue_size, which should match QueueNum in legacy PCI) */
        /* After the fix above, queue_size should equal queue_num in legacy PCI mode */
        /* The vring layout is: desc -> avail -> used (aligned) */
        uintptr_t avail_calc = desc_phys + (sizeof(struct vring_desc) * queue_size);
        uintptr_t avail_size = sizeof(__u16) * (3 + queue_size);  /* flags + idx + ring[] + used_event */
        uintptr_t used_calc = avail_calc + avail_size;
        /* CRITICAL: Used ring must be aligned to PAGE_SIZE (4096) to match virtqueue_create alignment */
        /* vring_init uses the align parameter passed to virtqueue_create, which is 4096 */
        uintptr_t align_value = 4096;  /* PAGE_SIZE - matches virtio_vqueue_setup alignment */
        used_calc = (used_calc + align_value - 1) & ~(align_value - 1);
        
        /* Verify queue_size matches queue_num - if not, there will be an address mismatch! */
        if (queue_size != queue_num) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] CRITICAL WARNING: queue_size (");
            /* Log queue_size */
            if (queue_size == 0) {
                console_puts_serial("0");
            } else {
                char qsize_str[16];
                char tmp[16];
                memset(qsize_str, 0, sizeof(qsize_str));
                uint32_t qsize_val = queue_size;
                int pos = 0;
                int j = 0;
                while (qsize_val > 0) {
                    tmp[j++] = '0' + (qsize_val % 10);
                    qsize_val /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    qsize_str[pos++] = tmp[k];
                }
                qsize_str[pos] = '\0';
                console_puts_serial(qsize_str);
            }
            console_puts_serial(") != QueueNum (");
            /* Log queue_num */
            if (queue_num == 0) {
                console_puts_serial("0");
            } else {
                char qnum_str[16];
                char tmp[16];
                memset(qnum_str, 0, sizeof(qnum_str));
                uint32_t qnum_val = queue_num;
                int pos = 0;
                int j = 0;
                while (qnum_val > 0) {
                    tmp[j++] = '0' + (qnum_val % 10);
                    qnum_val /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    qnum_str[pos++] = tmp[k];
                }
                qnum_str[pos] = '\0';
                console_puts_serial(qnum_str);
            }
            console_puts_serial(")! QEMU may calculate wrong addresses!\n");
            uk_pr_err("virtio: Queue %u size mismatch! queue_size=%u, QueueNum=%u. QEMU may calculate wrong ring addresses!\n",
                      queue_id, queue_size, queue_num);
#endif
        }
        
        /* CRITICAL: Verify calculated addresses match actual addresses */
        /* In legacy PCI, we only pass desc_addr, but we should verify our calculation is correct */
        /* These variables are needed outside the logging block for the if statements below */
        uintptr_t avail_actual = (uintptr_t)avail_addr;
        uintptr_t used_actual = (uintptr_t)used_addr;
        
#ifdef ENABLE_LOGGING
        console_puts_serial(", avail_calc=0x");
        char avail_hex[16];
        val = avail_calc;
        pos = 0;
        for (int i = 15; i >= 0; i--) {
            uint8_t nibble = (val >> (i * 4)) & 0xF;
            avail_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
        }
        avail_hex[pos] = '\0';
        console_puts_serial(avail_hex);
        
        console_puts_serial(", used_calc=0x");
        char used_hex[16];
        val = used_calc;
        pos = 0;
        for (int i = 15; i >= 0; i--) {
            uint8_t nibble = (val >> (i * 4)) & 0xF;
            used_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
        }
        used_hex[pos] = '\0';
        console_puts_serial(used_hex);
        
        console_puts_serial(", avail_actual=0x");
        char avail_act_hex[16];
        val = avail_actual;
        pos = 0;
        for (int i = 15; i >= 0; i--) {
            uint8_t nibble = (val >> (i * 4)) & 0xF;
            avail_act_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
        }
        avail_act_hex[pos] = '\0';
        console_puts_serial(avail_act_hex);
        
        console_puts_serial(", used_actual=0x");
        char used_act_hex[16];
        val = used_actual;
        pos = 0;
        for (int i = 15; i >= 0; i--) {
            uint8_t nibble = (val >> (i * 4)) & 0xF;
            used_act_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
        }
        used_act_hex[pos] = '\0';
        console_puts_serial(used_act_hex);
        console_puts_serial("\n");
#endif
        
        /* Verify addresses match - if they don't, QEMU will calculate wrong addresses! */
        if (avail_calc != avail_actual) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] CRITICAL ERROR: Available ring address mismatch! QEMU will use wrong address!\n");
            console_puts_serial("[VQ]   Calculated (what QEMU will use): 0x");
            console_puts_serial(avail_hex);
            console_puts_serial("\n");
            console_puts_serial("[VQ]   Actual (what we have): 0x");
            console_puts_serial(avail_act_hex);
            console_puts_serial("\n");
#endif
#ifdef ENABLE_LOGGING
            uk_pr_err("virtio: Available ring address mismatch! QEMU calculated 0x%lx, actual 0x%lx\n",
                      avail_calc, avail_actual);
#endif
        }
        
        if (used_calc != used_actual) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] CRITICAL ERROR: Used ring address mismatch! QEMU will use wrong address!\n");
            console_puts_serial("[VQ]   Calculated (what QEMU will use): 0x");
            console_puts_serial(used_hex);
            console_puts_serial("\n");
            console_puts_serial("[VQ]   Actual (what we have): 0x");
            console_puts_serial(used_act_hex);
            console_puts_serial("\n");
            uk_pr_err("virtio: Used ring address mismatch! QEMU calculated 0x%lx, actual 0x%lx\n",
                      used_calc, used_actual);
#endif
        }
        
        /* CRITICAL: Verify PFN was written correctly */
        if (pfn_read != pfn) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] CRITICAL ERROR: PFN write failed! Wrote 0x");
            char pfn_write_hex[16];
            val = pfn;
            pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                pfn_write_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            pfn_write_hex[pos] = '\0';
            console_puts_serial(pfn_write_hex);
            console_puts_serial(", read back 0x");
            if (pfn_read == 0) {
                console_puts_serial("0");
            } else {
                char pfn_read_hex[16];
                val = pfn_read;
                pos = 0;
                for (int i = 7; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    pfn_read_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                pfn_read_hex[pos] = '\0';
                console_puts_serial(pfn_read_hex);
            }
            console_puts_serial("\n");
            uk_pr_err("virtio: Queue %u PFN write failed! Wrote 0x%x, read back 0x%x\n",
                      queue_id, pfn, pfn_read);
#endif
            
            /* Try one more time with explicit queue selection */
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] Retrying PFN write with explicit queue selection...\n");
#endif
            virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, queue_id);
            asm volatile("mfence" ::: "memory");
            /* Minimal delay for hardware I/O port operations (required for QEMU) */
            {
                volatile int io_delay = 10;
                while (io_delay-- > 0);
            }
            virtio_pci_legacy_write32(VIRTIO_PCI_QUEUE_PFN, pfn);
            asm volatile("mfence" ::: "memory");
            /* Minimal delay for hardware I/O port operations (required for QEMU) */
            {
                volatile int io_delay = 10;
                while (io_delay-- > 0);
            }
            virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, queue_id);
            asm volatile("mfence" ::: "memory");
            /* Minimal delay for hardware I/O port operations (required for QEMU) */
            {
                volatile int io_delay = 10;
                while (io_delay-- > 0);
            }
            pfn_read = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
            if (pfn_read == pfn) {
#ifdef ENABLE_LOGGING
                console_puts_serial("[VQ] Retry succeeded! PFN now correctly set to 0x");
                char pfn_retry_hex[16];
                val = pfn_read;
                pos = 0;
                for (int i = 7; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    pfn_retry_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                pfn_retry_hex[pos] = '\0';
                console_puts_serial(pfn_retry_hex);
                console_puts_serial("\n");
#endif
            } else {
#ifdef ENABLE_LOGGING
                console_puts_serial("[VQ] Retry failed! PFN still 0x");
                if (pfn_read == 0) {
                    console_puts_serial("0");
                } else {
                    char pfn_retry_hex[16];
                    val = pfn_read;
                    pos = 0;
                    for (int i = 7; i >= 0; i--) {
                        uint8_t nibble = (val >> (i * 4)) & 0xF;
                        pfn_retry_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                    }
                    pfn_retry_hex[pos] = '\0';
                    console_puts_serial(pfn_retry_hex);
                }
                console_puts_serial("\n");
#endif
            }
        }
        
        if (!is_page_aligned) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] CRITICAL ERROR: Descriptor address is NOT page-aligned!\n");
            console_puts_serial("[VQ] QEMU will read from wrong address: PFN*4096 = 0x");
            uint32_t qemu_read_addr = pfn * 4096;
            char qemu_addr_hex[16];
            uint64_t val = qemu_read_addr;
            int pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                qemu_addr_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            qemu_addr_hex[pos] = '\0';
            console_puts_serial(qemu_addr_hex);
            console_puts_serial(" (offset error: 0x");
            val = page_offset;
            pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                qemu_addr_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            qemu_addr_hex[pos] = '\0';
            console_puts_serial(qemu_addr_hex);
            console_puts_serial(" bytes)\n");
#endif
        }
        
        /* Also log with uk_pr_info for compatibility */
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Registered queue %u (legacy): desc at %p (phys 0x%lx), PFN 0x%x (read back 0x%x), size %u, page_aligned=%s\n",
                   queue_id, desc_addr, desc_phys, pfn, pfn_read, queue_size, is_page_aligned ? "YES" : "NO");
#endif
    } else if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
        /* Modern MMIO mode */
        /* Select the queue */
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_SEL, queue_id);
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Selected queue %u, reading QueueNumMax from MMIO offset 0x%x\n",
                   queue_id, VIRTIO_MMIO_QUEUE_NUM_MAX);
#endif
        
        /* Check maximum queue size */
        uint32_t queue_num_max = virtio_mmio_read32(VIRTIO_MMIO_QUEUE_NUM_MAX);
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Queue %u: QueueNumMax = 0x%x (%u)\n", queue_id, queue_num_max, queue_num_max);
#endif
        
        if (queue_num_max == 0) {
#ifdef ENABLE_LOGGING
            uk_pr_err("virtio: Queue %u is not available (QueueNumMax = 0)\n", queue_id);
            uk_pr_err("virtio: MMIO base = 0x%x, offset = 0x%x, full address = 0x%x\n",
                      virtio_mmio_base, VIRTIO_MMIO_QUEUE_NUM_MAX, virtio_mmio_base + VIRTIO_MMIO_QUEUE_NUM_MAX);
            
            /* Try reading MagicValue to verify MMIO is accessible */
            uint32_t magic_check = virtio_mmio_read32(VIRTIO_MMIO_MAGIC_VALUE);
            uk_pr_err("virtio: MagicValue check: read 0x%x from offset 0x%x (expected 0x74726976)\n",
                      magic_check, VIRTIO_MMIO_MAGIC_VALUE);
#endif
            return;
        }
        if (queue_size > queue_num_max) {
#ifdef ENABLE_LOGGING
            uk_pr_warn("virtio: Queue %u size %u exceeds maximum %u, using %u\n",
                       queue_id, queue_size, queue_num_max, queue_num_max);
#endif
            queue_size = queue_num_max;
        }
        
        /* Set queue size */
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_NUM, queue_size);
        
        /* CRITICAL: Use actual addresses from vring structure, not calculated ones */
        /* This ensures the addresses match what vring_init actually created */
        /* In x86 with identity mapping, virtual address = physical address in low memory */
        uintptr_t desc_phys = (uintptr_t)desc_addr;
        uintptr_t avail_phys = (uintptr_t)avail_addr;
        uintptr_t used_phys = (uintptr_t)used_addr;
        
        /* Write physical addresses (low 32 bits only for 32-bit system) */
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_DESC_LOW, (uint32_t)desc_phys);
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_DESC_HIGH, 0);
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_AVAIL_LOW, (uint32_t)avail_phys);
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_AVAIL_HIGH, 0);
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_USED_LOW, (uint32_t)used_phys);
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_USED_HIGH, 0);
        
        /* Mark queue as ready */
        virtio_mmio_write32(VIRTIO_MMIO_QUEUE_READY, 1);
        
#ifdef ENABLE_LOGGING
        uk_pr_info("virtio: Registered queue %u (MMIO): size %u via MMIO 0x%x\n",
                   queue_id, queue_size, virtio_mmio_base);
        uk_pr_info("virtio: Queue %u addresses: desc=0x%lx, avail=0x%lx, used=0x%lx\n",
                   queue_id, desc_phys, avail_phys, used_phys);
#endif
    } else {
#ifdef ENABLE_LOGGING
        uk_pr_err("virtio: Cannot register queue - device mode not initialized\n");
#endif
    }
}

/* virtqueue functions are now implemented in virtqueue.c */

