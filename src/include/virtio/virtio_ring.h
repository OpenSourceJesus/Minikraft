#ifndef __VIRTIO_RING_H__
#define __VIRTIO_RING_H__

#include "../uk/essentials.h"

/* VirtIO ring structures */
#define VRING_DESC_F_NEXT       1
#define VRING_DESC_F_WRITE      2
#define VRING_DESC_F_INDIRECT   4

#define VRING_AVAIL_F_NO_INTERRUPT  1

#define VRING_USED_F_NO_NOTIFY  1

struct vring_desc {
    __u64 addr;
    __u32 len;
    __u16 flags;
    __u16 next;
} __attribute__((packed));

struct vring_avail {
    __u16 flags;
    __u16 idx;
    __u16 ring[];
} __attribute__((packed));

struct vring_used_elem {
    __u32 id;
    __u32 len;
} __attribute__((packed));

struct vring_used {
    __u16 flags;
    __u16 idx;
    struct vring_used_elem ring[];
} __attribute__((packed));

struct vring {
    unsigned int num;
    struct vring_desc *desc;
    struct vring_avail *avail;
    struct vring_used *used;
};

/* Helper function */
static inline __sz vring_size(unsigned int num, unsigned long align)
{
    __sz desc_size = sizeof(struct vring_desc) * num;
    __sz avail_size = sizeof(__u16) * (3 + num);
    __sz used_size = sizeof(__u16) * 3 + sizeof(struct vring_used_elem) * num;
    __sz total = desc_size + avail_size + used_size;
    return (total + align - 1) & ~(align - 1);
}

#define vring_used_event(vr) ((vr)->avail->ring[(vr)->num])
#define vring_avail_event(vr) (*(__u16 *)&(vr)->used->ring[(vr)->num])

static inline void vring_init(struct vring *vr, unsigned int num, void *p, unsigned long align)
{
    char *base = (char *)p;
    vr->num = num;
    vr->desc = (struct vring_desc *)base;
    base += sizeof(struct vring_desc) * num;
    vr->avail = (struct vring_avail *)base;
    base += sizeof(__u16) * (3 + num);
    base = (char *)(((unsigned long)base + align - 1) & ~(align - 1));
    vr->used = (struct vring_used *)base;
}

static inline int vring_need_event(__u16 event_idx, __u16 new_idx, __u16 old_idx)
{
    return (__u16)(new_idx - event_idx - 1) < (__u16)(new_idx - old_idx);
}

#endif /* __VIRTIO_RING_H__ */

