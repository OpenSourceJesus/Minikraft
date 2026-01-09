/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Simplified virtqueue implementation for MiniKraft
 * Based on Unikraft's virtqueue implementation
 */

#include "../include/virtio/virtqueue.h"
#include "../include/virtio/virtio_ring.h"
#include "../include/uk/print.h"
#include "../include/uk/assert.h"
#include "../include/uk/errno.h"
#include "../include/uk/errptr.h"
#include "../kernel/memory.h"
#include "../kernel/string.h"
#include <stdint.h>

#define VIRTQUEUE_MAX_SIZE  32768
#define PAGE_SIZE 4096
#define PAGE_ALIGN_UP(x) (((x) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1))

struct virtqueue_desc_info {
    void *cookie;
    __u16 desc_count;
};

struct virtqueue_vring {
    struct virtqueue vq;
    struct vring vring;
    void *vring_mem;
    __u16 desc_avail;
    __u16 head_free_desc;
    __u16 last_used_desc_idx;
    __u8 uses_event_idx;
    __u16 last_notified_idx;
    struct virtqueue_desc_info vq_info[];
};

#define to_virtqueue_vring(vq) \
    __containerof(vq, struct virtqueue_vring, vq)

static inline void virtqueue_ring_update_avail(struct virtqueue_vring *vrq,
                                               __u16 idx)
{
    __u16 avail_idx;

    avail_idx = vrq->vring.avail->idx & (vrq->vring.num - 1);
    vrq->vring.avail->ring[avail_idx] = idx;
    /* Write barrier */
    asm volatile("" ::: "memory");
    vrq->vring.avail->idx++;
}

static inline void virtqueue_detach_desc(struct virtqueue_vring *vrq,
                                        __u16 head_idx)
{
    struct vring_desc *desc;
    struct virtqueue_desc_info *vq_info;

    desc = &vrq->vring.desc[head_idx];
    vq_info = &vrq->vq_info[head_idx];
    vrq->desc_avail += vq_info->desc_count;
    vq_info->desc_count--;

    while (desc->flags & VRING_DESC_F_NEXT) {
        desc = &vrq->vring.desc[desc->next];
        vq_info->desc_count--;
    }

    UK_ASSERT(vq_info->desc_count == 0);

    desc->next = vrq->head_free_desc;
    vrq->head_free_desc = head_idx;
}

static int virtqueue_notify_enabled(struct virtqueue *vq)
{
    struct virtqueue_vring *vrq;
    __u16 old, new;

    UK_ASSERT(vq);
    vrq = to_virtqueue_vring(vq);
    if (vrq->uses_event_idx) {
        new = vrq->vring.avail->idx;
        old = vrq->last_notified_idx;
        return vring_need_event(vring_avail_event(&vrq->vring), new, old);
    }
    return ((vrq->vring.used->flags & VRING_USED_F_NO_NOTIFY) == 0);
}

void virtqueue_host_notify(struct virtqueue *vq)
{
    struct virtqueue_vring *vrq;

    UK_ASSERT(vq);
    vrq = to_virtqueue_vring(vq);

    /* Memory barrier */
    asm volatile("" ::: "memory");

    if (vq->vq_notify_host && virtqueue_notify_enabled(vq)) {
        vrq->last_notified_idx = vrq->vring.avail->idx;
        vq->vq_notify_host(vq->vdev, vq->queue_id);
    }
}

static inline int virtqueue_buffer_enqueue_segments(
        struct virtqueue_vring *vrq,
        __u16 head, struct uk_sglist *sg, __u16 read_bufs,
        __u16 write_bufs)
{
    int i = 0, total_desc = 0;
    struct uk_sglist_seg *segs;
    __u16 idx = 0;

    total_desc = read_bufs + write_bufs;

    for (i = 0, idx = head; i < total_desc; i++) {
        segs = &sg->sg_segs[i];
        vrq->vring.desc[idx].addr = (__u64)(uintptr_t)segs->sg_base;
        vrq->vring.desc[idx].len = (__u32)segs->sg_len;
        vrq->vring.desc[idx].flags = 0;
        if (i >= read_bufs)
            vrq->vring.desc[idx].flags |= VRING_DESC_F_WRITE;

        if (i < total_desc - 1)
            vrq->vring.desc[idx].flags |= VRING_DESC_F_NEXT;
        idx = vrq->vring.desc[idx].next;
    }
    return idx;
}

int virtqueue_hasdata(struct virtqueue *vq)
{
    struct virtqueue_vring *vring;
    __u16 used_idx, last_idx;
    int has_data;

    UK_ASSERT(vq);
    vring = to_virtqueue_vring(vq);
    
    /* Full memory barrier before reading used->idx (written by host/QEMU) */
    /* This ensures all previous memory operations complete and we see latest value */
    asm volatile("mfence" ::: "memory");
    
    /* Read both values with volatile pointers to prevent caching */
    volatile __u16 *used_idx_ptr = &vring->vring.used->idx;
    volatile __u16 *last_idx_ptr = &vring->last_used_desc_idx;
    
    /* Force fresh reads from memory */
    used_idx = *used_idx_ptr;
    last_idx = *last_idx_ptr;
    
    /* Another barrier after reads to ensure they complete */
    asm volatile("mfence" ::: "memory");
    
    has_data = (last_idx != used_idx);
    
    return has_data;
}

int virtqueue_buffer_dequeue(struct virtqueue *vq, void **cookie, __u32 *len)
{
    struct virtqueue_vring *vrq = NULL;
    __u16 used_idx, head_idx;
    struct vring_used_elem *elem;
    volatile __u16 *used_idx_ptr;

    UK_ASSERT(vq);
    UK_ASSERT(cookie);
    vrq = to_virtqueue_vring(vq);

    /* Full memory barrier before checking */
    asm volatile("mfence" ::: "memory");
    
    /* Force fresh read of used->idx with volatile pointer */
    used_idx_ptr = (volatile __u16 *)&vrq->vring.used->idx;
    __u16 current_used_idx = *used_idx_ptr;
    __u16 last_idx = vrq->last_used_desc_idx;
    
    /* Check if there's data - account for potential wrap-around */
    if (current_used_idx == last_idx) {
        /* No data according to index, but let's double-check the ring entries */
        /* Sometimes QEMU might update entries before idx, or idx might not flush */
        
        /* Try reading the next entry directly to see if it's valid */
        used_idx = last_idx & (vrq->vring.num - 1);
        elem = (struct vring_used_elem *)&vrq->vring.used->ring[used_idx];
        
        /* Read barrier before checking ring entry */
        asm volatile("mfence" ::: "memory");
        
        /* Check if this entry looks valid (has a non-zero id or len) */
        volatile __u32 *elem_id = (volatile __u32 *)&elem->id;
        volatile __u32 *elem_len = (volatile __u32 *)&elem->len;
        __u32 check_id = *elem_id;
        __u32 check_len = *elem_len;
        
        /* If entry looks valid but index hasn't updated, force a re-read */
        if (check_id != 0 || check_len != 0) {
            /* Force another read of idx in case it just updated */
            asm volatile("mfence" ::: "memory");
            current_used_idx = *used_idx_ptr;
            if (current_used_idx == last_idx) {
                /* Still no index update, but entry exists - this shouldn't happen normally */
                /* Return error to be safe */
                return -ENOMSG;
            }
        } else {
            /* No valid entry, definitely no data */
            return -ENOMSG;
        }
    }
    
    /* We have data - proceed with normal dequeue */
    used_idx = vrq->last_used_desc_idx++ & (vrq->vring.num - 1);
    elem = &vrq->vring.used->ring[used_idx];
    
    /* Read barrier before accessing ring data */
    asm volatile("mfence" ::: "memory");
    
    head_idx = elem->id;
    if (len)
        *len = elem->len;
    *cookie = vrq->vq_info[head_idx].cookie;
    virtqueue_detach_desc(vrq, head_idx);
    vrq->vq_info[head_idx].cookie = NULL;
    return (vrq->vring.num - vrq->desc_avail);
}

int virtqueue_buffer_enqueue(struct virtqueue *vq, void *cookie,
                             struct uk_sglist *sg, __u16 read_bufs,
                             __u16 write_bufs)
{
    __u32 total_desc = 0;
    __u16 head_idx = 0, idx = 0;
    struct virtqueue_vring *vrq = NULL;

    UK_ASSERT(vq);
    vrq = to_virtqueue_vring(vq);
    total_desc = read_bufs + write_bufs;
    
    if (unlikely(total_desc < 1 || total_desc > vrq->vring.num)) {
        uk_pr_err("%u invalid number of descriptor\n", total_desc);
        return -EINVAL;
    } else if (vrq->desc_avail < total_desc) {
        return -ENOSPC;
    }
    
    head_idx = vrq->head_free_desc;
    UK_ASSERT(cookie);
    vrq->vq_info[head_idx].cookie = cookie;
    vrq->vq_info[head_idx].desc_count = total_desc;

    idx = virtqueue_buffer_enqueue_segments(vrq, head_idx, sg,
            read_bufs, write_bufs);
    vrq->head_free_desc = idx;
    vrq->desc_avail -= total_desc;

    virtqueue_ring_update_avail(vrq, head_idx);
    return vrq->desc_avail;
}

static void virtqueue_vring_init(struct virtqueue_vring *vrq, __u16 nr_desc,
                                 __u16 align)
{
    int i = 0;

    vring_init(&vrq->vring, nr_desc, vrq->vring_mem, align);

    vrq->desc_avail = vrq->vring.num;
    vrq->head_free_desc = 0;
    vrq->last_used_desc_idx = 0;
    for (i = 0; i < nr_desc - 1; i++)
        vrq->vring.desc[i].next = i + 1;
    vrq->vring.desc[nr_desc - 1].next = VIRTQUEUE_MAX_SIZE;
}

struct virtqueue *virtqueue_create(__u16 queue_id, __u16 nr_descs, __u16 align,
                                   virtqueue_callback_t callback,
                                   virtqueue_notify_host_t notify,
                                   struct virtio_dev *vdev, struct uk_alloc *a)
{
    struct virtqueue_vring *vrq;
    struct virtqueue *vq;
    int rc;
    __sz ring_size = 0;

    UK_ASSERT(a);

    vrq = kmalloc(sizeof(*vrq) + nr_descs * sizeof(struct virtqueue_desc_info));
    if (!vrq) {
        uk_pr_err("Allocation of virtqueue failed\n");
        rc = -ENOMEM;
        goto err_exit;
    }

    ring_size = vring_size(nr_descs, align);
    ring_size = PAGE_ALIGN_UP(ring_size);

    vrq->vring_mem = kmalloc(ring_size);
    if (!vrq->vring_mem) {
        rc = -ENOMEM;
        goto err_freevq;
    }
    
    memset(vrq->vring_mem, 0, ring_size);
    virtqueue_vring_init(vrq, nr_descs, align);
    vrq->uses_event_idx = VIRTIO_FEATURE_HAS(vdev->features, VIRTIO_F_EVENT_IDX);
    vrq->last_notified_idx = 0;

    vq = &vrq->vq;
    vq->queue_id = queue_id;
    vq->vdev = vdev;
    vq->vq_callback = callback;
    vq->vq_notify_host = notify;
    return vq;

err_freevq:
    uk_pr_err("Allocation of vring failed\n");
    kfree(vrq);
err_exit:
    return ERR2PTR(rc);
}

void virtqueue_destroy(struct virtqueue *vq, struct uk_alloc *a)
{
    struct virtqueue_vring *vrq;

    UK_ASSERT(vq);
    (void)a; /* Unused parameter */
    vrq = to_virtqueue_vring(vq);
    kfree(vrq->vring_mem);
    kfree(vrq);
}

int virtqueue_is_full(struct virtqueue *vq)
{
    struct virtqueue_vring *vrq;

    UK_ASSERT(vq);
    vrq = to_virtqueue_vring(vq);
    return (vrq->desc_avail == 0);
}

int virtqueue_intr_disable(struct virtqueue *vq)
{
    struct virtqueue_vring *vrq;

    UK_ASSERT(vq);
    vrq = to_virtqueue_vring(vq);

    if (vrq->uses_event_idx) {
        vring_used_event(&vrq->vring) =
            vrq->last_used_desc_idx - vrq->vring.num - 1;
        return 0;
    }
    vrq->vring.avail->flags |= (VRING_AVAIL_F_NO_INTERRUPT);
    return 0;
}

int virtqueue_intr_enable(struct virtqueue *vq)
{
    struct virtqueue_vring *vrq;
    int rc = 0;

    UK_ASSERT(vq);
    vrq = to_virtqueue_vring(vq);
    
    if (!virtqueue_hasdata(vq)) {
        if (vrq->uses_event_idx) {
            vring_used_event(&vrq->vring) = vrq->last_used_desc_idx + 0;
        } else {
            vrq->vring.avail->flags &= (~VRING_AVAIL_F_NO_INTERRUPT);
        }

        /* Memory barrier */
        asm volatile("" ::: "memory");
        
        if (virtqueue_hasdata(vq)) {
            virtqueue_intr_disable(vq);
            rc = 1;
        }
    } else {
        rc = 1;
    }
    return rc;
}

/* Simple notify function */
static void notify_host(struct virtio_dev *vdev, __u16 queue_id) {
    (void)vdev;
    (void)queue_id;
}

/* Wrapper for virtio_vqueue_setup */
struct virtqueue *virtio_vqueue_setup(struct virtio_dev *vdev, __u16 queue_id,
                                      __u16 nb_desc, virtqueue_callback_t callback,
                                      struct uk_alloc *a)
{
    return virtqueue_create(queue_id, nb_desc, 4096, callback, notify_host, vdev, a);
}

