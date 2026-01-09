#ifndef __UK_NETBUF_H__
#define __UK_NETBUF_H__

#include "essentials.h"
#include "sglist.h"

/* Netbuf flags */
#define UK_NETBUF_F_PARTIAL_CSUM  (1 << 0)
#define UK_NETBUF_F_GSO_TCPV4     (1 << 1)
#define UK_NETBUF_F_DATA_VALID    (1 << 2)

struct uk_netbuf {
    void *data;
    __sz len;
    __sz buflen;
    __u16 flags;
    __u16 csum_start;
    __u16 csum_offset;
    __u16 header_len;
    __u16 gso_size;
    struct uk_netbuf *next;
};

/* Allocate/free netbuf */
struct uk_netbuf *uk_netbuf_alloc(__sz size);
void uk_netbuf_free(struct uk_netbuf *pkt);

/* Header manipulation */
int uk_netbuf_header(struct uk_netbuf *pkt, __s16 len);

/* Append netbuf to chain */
void uk_netbuf_append(struct uk_netbuf *head, struct uk_netbuf *tail);

/* Append to sglist */
int uk_netbuf_sglist_append(struct uk_sglist *sg, struct uk_netbuf *pkt);

#endif /* __UK_NETBUF_H__ */

