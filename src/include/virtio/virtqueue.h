#ifndef __VIRTIO_VIRTQUEUE_H__
#define __VIRTIO_VIRTQUEUE_H__

#include "../uk/essentials.h"
#include "../uk/sglist.h"
#include "virtio_ring.h"
#include "virtio_bus.h"

struct virtio_dev;
struct virtqueue;
struct uk_alloc;

/* Typedefs must be defined before struct virtqueue */
typedef int (*virtqueue_callback_t)(struct virtqueue *vq, void *priv);
typedef void (*virtqueue_notify_host_t)(struct virtio_dev *vdev, __u16 queue_id);

struct virtqueue {
    __u16 queue_id;
    struct virtio_dev *vdev;
    virtqueue_callback_t vq_callback;
    virtqueue_notify_host_t vq_notify_host;
    void *priv;
};

/* Virtqueue operations */
struct virtqueue *virtio_vqueue_setup(struct virtio_dev *vdev, __u16 queue_id,
                                      __u16 nb_desc, virtqueue_callback_t callback,
                                      struct uk_alloc *a);
struct virtqueue *virtqueue_create(__u16 queue_id, __u16 nr_descs, __u16 align,
                                   virtqueue_callback_t callback,
                                   virtqueue_notify_host_t notify,
                                   struct virtio_dev *vdev, struct uk_alloc *a);
int virtqueue_buffer_enqueue(struct virtqueue *vq, void *cookie,
                            struct uk_sglist *sg, __u16 out_segs, __u16 in_segs);
int virtqueue_buffer_dequeue(struct virtqueue *vq, void **cookie, __u32 *len);
int virtqueue_is_full(struct virtqueue *vq);
int virtqueue_hasdata(struct virtqueue *vq);
void virtqueue_host_notify(struct virtqueue *vq);
int virtqueue_intr_enable(struct virtqueue *vq);
int virtqueue_intr_disable(struct virtqueue *vq);
void virtqueue_destroy(struct virtqueue *vq, struct uk_alloc *a);
/* Force available ring index to be visible to QEMU (for cache coherency) */
void virtqueue_flush_avail_idx(struct virtqueue *vq);
/* Reset available ring index to 0 (used when reinitializing queue) */
void virtqueue_reset_avail_idx(struct virtqueue *vq);

#endif /* __VIRTIO_VIRTQUEUE_H__ */

