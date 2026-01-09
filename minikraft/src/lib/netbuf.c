/* Network buffer implementation */

#include "../include/uk/netbuf.h"
#include "../include/uk/sglist.h"
#include "../kernel/memory.h"
#include "../kernel/string.h"

struct uk_netbuf *uk_netbuf_alloc(__sz size) {
    struct uk_netbuf *pkt = kmalloc(sizeof(struct uk_netbuf) + size);
    if (!pkt)
        return NULL;
    
    pkt->data = (char *)pkt + sizeof(struct uk_netbuf);
    pkt->len = 0;
    pkt->buflen = size;
    pkt->flags = 0;
    pkt->next = NULL;
    return pkt;
}

void uk_netbuf_free(struct uk_netbuf *pkt) {
    if (pkt)
        kfree(pkt);
}

int uk_netbuf_header(struct uk_netbuf *pkt, __s16 len) {
    char *pkt_start = (char *)pkt + sizeof(struct uk_netbuf);
    
    if (len > 0) {
        /* Add header space - check if we have enough room before pkt->data */
        if ((__sz)len > (__sz)((char *)pkt->data - pkt_start))
            return 0;
        pkt->data = (char *)pkt->data - len;
        pkt->len += len;
        return 1;
    } else if (len < 0) {
        /* Remove header space */
        pkt->data = (char *)pkt->data - len;  /* len is negative, so this adds */
        pkt->len += len;   /* len is negative, so this subtracts */
        return 1;
    }
    return 1;
}

void uk_netbuf_append(struct uk_netbuf *head, struct uk_netbuf *tail) {
    struct uk_netbuf *cur = head;
    while (cur->next)
        cur = cur->next;
    cur->next = tail;
}

int uk_netbuf_sglist_append(struct uk_sglist *sg, struct uk_netbuf *pkt) {
    struct uk_netbuf *cur = pkt;
    while (cur) {
        if (uk_sglist_append(sg, cur->data, cur->len) != 0)
            return -1;
        cur = cur->next;
    }
    return 0;
}

