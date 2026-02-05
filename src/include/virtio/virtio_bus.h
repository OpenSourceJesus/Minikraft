#ifndef __VIRTIO_BUS_H__
#define __VIRTIO_BUS_H__

#include "../uk/essentials.h"

#define VIRTIO_ID_NET      1
#define VIRTIO_ID_INVALID  0xFFFF

struct virtio_dev_id {
    __u16 device_id;
};

struct virtio_driver;

struct virtio_dev {
    __u64 features;
    void *priv;
};

/* Feature macros */
#define VIRTIO_FEATURE_HAS(features, bit) \
    ((features) & (1ULL << (bit)))

#define VIRTIO_FEATURE_SET(features, bit) \
    ((features) |= (1ULL << (bit)))

/* Feature bits */
#define VIRTIO_F_VERSION_1           32
#define VIRTIO_F_EVENT_IDX          29
#define VIRTIO_NET_F_CSUM           0
#define VIRTIO_NET_F_GUEST_CSUM    1
#define VIRTIO_NET_F_MAC           5
#define VIRTIO_NET_F_GSO           6
#define VIRTIO_NET_F_GUEST_TSO4    7
#define VIRTIO_NET_F_GUEST_TSO6    8
#define VIRTIO_NET_F_HOST_TSO4     11
#define VIRTIO_NET_F_MRG_RXBUF     15
#define VIRTIO_NET_F_STATUS        16
#define VIRTIO_NET_F_MTU           3
#define VIRTIO_NET_F_GUEST_ANNOUNCE 21
#define VIRTIO_NET_F_HASH_REPORT   57

/* Status bits */
#define VIRTIO_CONFIG_STATUS_ACK       1
#define VIRTIO_CONFIG_STATUS_DRIVER    2
#define VIRTIO_CONFIG_STATUS_DRIVER_OK 4
#define VIRTIO_CONFIG_STATUS_FEATURES_OK 8
#define VIRTIO_CONFIG_STATUS_FAIL      128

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

/* Legacy PCI variables (exported from virtio_bus.c) */
extern uint32_t virtio_pci_legacy_base;
extern int virtio_bar_is_io_space;

/* Modern PCI capability offsets (exported from virtio_bus.c) */
extern uint8_t virtio_pci_common_cap;
extern uint8_t virtio_pci_notify_cap;
extern uint8_t virtio_pci_isr_cap;
extern uint8_t virtio_pci_device_cap;
extern uint32_t virtio_pci_notify_offset_multiplier;

/* Legacy PCI access functions */
uint32_t virtio_pci_legacy_read32(uint32_t offset);
void virtio_pci_legacy_write32(uint32_t offset, uint32_t value);
uint16_t virtio_pci_legacy_read16(uint32_t offset);
void virtio_pci_legacy_write16(uint32_t offset, uint16_t value);

/* Modern PCI access functions */
uint32_t virtio_pci_modern_read32(uint8_t cap_offset, uint8_t offset);
void virtio_pci_modern_write32(uint8_t cap_offset, uint8_t offset, uint32_t value);
uint16_t virtio_pci_modern_read16(uint8_t cap_offset, uint8_t offset);
void virtio_pci_modern_write16(uint8_t cap_offset, uint8_t offset, uint16_t value);
uint8_t virtio_pci_modern_read8(uint8_t cap_offset, uint8_t offset);
void virtio_pci_modern_write8(uint8_t cap_offset, uint8_t offset, uint8_t value);

/* Functions */
__u64 virtio_feature_get(struct virtio_dev *vdev);
void virtio_feature_set(struct virtio_dev *vdev);
void virtio_dev_status_update(struct virtio_dev *vdev, __u8 status);
void virtio_dev_drv_up(struct virtio_dev *vdev);
void virtio_config_get(struct virtio_dev *vdev, __u16 offset, void *buf,
                      __sz len, int unaligned);
int virtio_find_vqs(struct virtio_dev *vdev, int nvqs, __u16 *desc_sizes);

/* Driver registration */
struct virtio_driver {
    const struct virtio_dev_id *dev_ids;
    int (*init)(struct uk_alloc *a);
    int (*add_dev)(struct virtio_dev *vdev);
};

/* Register a virtio driver */
#define VIRTIO_BUS_REGISTER_DRIVER(drv) \
    static void __attribute__((constructor)) __register_virtio_drv(void) { \
        extern struct virtio_driver drv; \
        virtio_bus_register_driver(&drv); \
    }

void virtio_bus_register_driver(struct virtio_driver *drv);
void virtio_bus_init(void);

/* Driver registration functions */
void virtio_net_register_driver(void);

#endif /* __VIRTIO_BUS_H__ */

