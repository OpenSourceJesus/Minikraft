#ifndef __VIRTIO_NET_H__
#define __VIRTIO_NET_H__

#include "../uk/essentials.h"

struct virtio_net_config {
    __u8 mac[6];
    __u16 status;
    __u16 max_virtqueue_pairs;
    __u16 mtu;
} __attribute__((packed));

struct virtio_net_hdr {
    __u8 flags;
    __u8 gso_type;
    __u16 hdr_len;
    __u16 gso_size;
    __u16 csum_start;
    __u16 csum_offset;
    __u16 num_buffers;
} __attribute__((packed));

#define VIRTIO_NET_HDR_F_NEEDS_CSUM  1
#define VIRTIO_NET_HDR_F_DATA_VALID  2
#define VIRTIO_NET_HDR_F_RSC_INFO    4

#define VIRTIO_NET_HDR_GSO_NONE      0
#define VIRTIO_NET_HDR_GSO_TCPV4      1
#define VIRTIO_NET_HDR_GSO_UDP        3
#define VIRTIO_NET_HDR_GSO_TCPV6      4
#define VIRTIO_NET_HDR_GSO_ECN        0x80

#endif /* __VIRTIO_NET_H__ */

