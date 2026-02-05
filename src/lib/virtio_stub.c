/* Stub implementations for VirtIO functions */

#include "../include/virtio/virtio_bus.h"
#include "../include/virtio/virtqueue.h"
#include "../kernel/memory.h"
#include "../kernel/string.h"
#include "../include/uk/print.h"
#include "../include/uk/sglist.h"
#include "../include/uk/errno.h"
#include <stdint.h>

static struct virtio_driver *drivers[8];
static int driver_count = 0;

void virtio_bus_register_driver(struct virtio_driver *drv) {
    if (driver_count < 8) {
        drivers[driver_count++] = drv;
        uk_pr_info("Registered virtio driver, count: %d\n", driver_count);
    }
}

__u64 virtio_feature_get(struct virtio_dev *vdev) {
    (void)vdev;
    /* Return basic features */
    return (1ULL << VIRTIO_F_VERSION_1) |
           (1ULL << VIRTIO_NET_F_MAC) |
           (1ULL << VIRTIO_NET_F_STATUS);
}

void virtio_feature_set(struct virtio_dev *vdev) {
    (void)vdev;
    /* Feature negotiation complete */
}

void virtio_dev_status_update(struct virtio_dev *vdev, __u8 status) {
    (void)vdev;
    (void)status;
    /* Status update */
}

void virtio_dev_drv_up(struct virtio_dev *vdev) {
    (void)vdev;
    /* Driver is up */
}

void virtio_config_get(struct virtio_dev *vdev, __u16 offset, void *buf,
                      __sz len, int unaligned) {
    (void)vdev;
    (void)unaligned;
    /* Stub: return zero MAC */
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

/* Initialize virtio devices - discover devices and call driver add_dev callbacks */
void virtio_bus_init(void) {
    static struct virtio_dev vdev;
    int i;
    
    uk_pr_info("virtio_bus_init: driver_count = %d\n", driver_count);
    
    /* Initialize virtio device structure */
    memset(&vdev, 0, sizeof(vdev));
    vdev.features = 0;
    vdev.priv = NULL;
    
    /* For each registered driver, try to match and add devices */
    for (i = 0; i < driver_count; i++) {
        struct virtio_driver *drv = drivers[i];
        const struct virtio_dev_id *id;
        
        if (!drv || !drv->dev_ids || !drv->add_dev) {
            uk_pr_info("virtio_bus_init: driver %d invalid\n", i);
            continue;
        }
        
        uk_pr_info("virtio_bus_init: checking driver %d\n", i);
        
        /* Check if driver matches VIRTIO_ID_NET */
        for (id = drv->dev_ids; id->device_id != VIRTIO_ID_INVALID; id++) {
            uk_pr_info("virtio_bus_init: driver device_id = %d\n", id->device_id);
            if (id->device_id == VIRTIO_ID_NET) {
                uk_pr_info("virtio_bus_init: found virtio-net driver, initializing\n");
                
                /* Initialize driver if needed */
                if (drv->init)
                    drv->init(NULL);
                
                /* Call add_dev to register the device */
                uk_pr_info("virtio_bus_init: calling add_dev\n");
                drv->add_dev(&vdev);
                uk_pr_info("virtio_bus_init: add_dev returned\n");
                break;
            }
        }
    }
    
    uk_pr_info("virtio_bus_init: done\n");
}

/* virtqueue functions are now implemented in virtqueue.c */

