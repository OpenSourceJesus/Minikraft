#ifndef __PCI_H__
#define __PCI_H__

#include <stdint.h>

/* PCI configuration space access */
uint32_t pci_config_read(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset);
void pci_config_write(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint32_t value);
uint8_t pci_config_read8(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset);
void pci_config_write8(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint8_t value);
uint16_t pci_config_read16(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset);
void pci_config_write16(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint16_t value);

/* Read PCI BAR (Base Address Register) */
uint32_t pci_read_bar(uint8_t bus, uint8_t device, uint8_t function, uint8_t bar_num);

/* Find virtio-net device */
int pci_find_virtio_net(uint8_t *bus, uint8_t *device, uint8_t *function);

/* PCI capability scanning */
#define PCI_CAPABILITY_LIST 0x34
#define PCI_CAP_ID_VIRTIO_PCI_COMMON 0x09
#define PCI_CAP_ID_VIRTIO_PCI_NOTIFY 0x02
#define PCI_CAP_ID_VIRTIO_PCI_ISR 0x03
#define PCI_CAP_ID_VIRTIO_PCI_DEVICE 0x04

/* Find PCI capability */
uint8_t pci_find_capability(uint8_t bus, uint8_t device, uint8_t function, uint8_t cap_id);

#endif /* __PCI_H__ */

