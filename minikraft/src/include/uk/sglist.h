#ifndef __UK_SGLIST_H__
#define __UK_SGLIST_H__

#include "essentials.h"

struct uk_sglist_seg {
    void *sg_base;
    __sz sg_len;
};

struct uk_sglist {
    struct uk_sglist_seg *sg_segs;
    __u16 sg_nseg;
    __u16 sg_nseg_max;
};

static inline void uk_sglist_init(struct uk_sglist *sg, __u16 max_segs,
                                  struct uk_sglist_seg *segs) {
    sg->sg_segs = segs;
    sg->sg_nseg = 0;
    sg->sg_nseg_max = max_segs;
}

static inline void uk_sglist_reset(struct uk_sglist *sg) {
    sg->sg_nseg = 0;
}

static inline int uk_sglist_append(struct uk_sglist *sg, void *base, __sz len) {
    if (sg->sg_nseg >= sg->sg_nseg_max)
        return -1;
    
    sg->sg_segs[sg->sg_nseg].sg_base = base;
    sg->sg_segs[sg->sg_nseg].sg_len = len;
    sg->sg_nseg++;
    return 0;
}

static inline __sz uk_sglist_length(struct uk_sglist *sg) {
    __sz total = 0;
    __u16 i;
    for (i = 0; i < sg->sg_nseg; i++)
        total += sg->sg_segs[i].sg_len;
    return total;
}

#endif /* __UK_SGLIST_H__ */

