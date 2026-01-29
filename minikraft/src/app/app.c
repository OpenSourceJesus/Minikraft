/* UDP/TCP Echo Server for MiniKraft using IP Stack */

#include "../kernel/console.h"
#include "../kernel/string.h"
#include "../kernel/memory.h"
#include "../kernel/interrupts.h"
#include "../include/uk/assert.h"
#include "../include/uk/netdev.h"
#include "../include/uk/netbuf.h"
#include "../include/uk/print.h"
#include "../include/uk/errno.h"
#include <stdint.h>

/* Ethernet header */
struct eth_hdr {
    uint8_t dst[6];
    uint8_t src[6];
    uint16_t type;
} __attribute__((packed));

/* IP header */
struct ip_hdr {
    uint8_t version_ihl;
    uint8_t tos;
    uint16_t total_len;
    uint16_t id;
    uint16_t frag_off;
    uint8_t ttl;
    uint8_t protocol;
    uint16_t checksum;
    uint32_t src_addr;
    uint32_t dst_addr;
} __attribute__((packed));

/* UDP header */
struct udp_hdr {
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t len;
    uint16_t checksum;
} __attribute__((packed));

/* TCP header */
struct tcp_hdr {
    uint16_t src_port;
    uint16_t dst_port;
    uint32_t seq_num;
    uint32_t ack_num;
    uint8_t data_offset;
    uint8_t flags;
    uint16_t window;
    uint16_t checksum;
    uint16_t urg_ptr;
} __attribute__((packed));

#define ETH_TYPE_IP 0x0800
#define ETH_TYPE_ARP 0x0806
#define IP_PROTO_UDP 17
#define IP_PROTO_TCP 6
#define ECHO_PORT 8080
/* Guest IP: 192.168.100.2 */
#define GUEST_IP_HOST ((192UL << 24) | (168UL << 16) | (100UL << 8) | 2UL)

/* Netdev status flags (from uk/netdev.h) */
#ifndef UK_NETDEV_STATUS_SUCCESS
#define UK_NETDEV_STATUS_SUCCESS  0x01
#define UK_NETDEV_STATUS_MORE    0x02
#define UK_NETDEV_STATUS_UNDERRUN 0x04
#endif

/* ARP header */
struct arp_hdr {
    uint16_t hw_type;
    uint16_t proto_type;
    uint8_t hw_len;
    uint8_t proto_len;
    uint16_t op;
    uint8_t sender_hw[6];
    uint32_t sender_proto;
    uint8_t target_hw[6];
    uint32_t target_proto;
} __attribute__((packed));

#define ARP_OP_REQUEST 1
#define ARP_OP_REPLY 2

/* TCP flags */
#define TCP_FLAG_FIN 0x01
#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_RST 0x04
#define TCP_FLAG_PSH 0x08
#define TCP_FLAG_ACK 0x10
#define TCP_FLAG_URG 0x20

static struct uk_netdev *netdev = NULL;
static uint32_t packet_count = 0;

/* Flag to signal packet received (set by interrupt handler) */
volatile int netdev_packet_received = 0;

/* Pending TX packet queue - callback-based instead of delays */
#define MAX_PENDING_PACKETS 32
static struct uk_netbuf *pending_tx_packets[MAX_PENDING_PACKETS];
static int pending_tx_count = 0;
static volatile int tx_space_available = 0;  /* Set by callback when space becomes available */

/* Network interrupt handler - called when packet arrives */
static void network_interrupt_handler(void) {
    /* Set flag to indicate packet received - this will be checked in main loop */
    netdev_packet_received = 1;
    /* Memory barrier to ensure flag is visible */
    asm volatile("" ::: "memory");
}

/* TX space available callback - called when TX queue has space */
static void tx_space_available_callback(void *cookie) {
    (void)cookie;
    /* Set flag to indicate TX space is available */
    tx_space_available = 1;
    /* Memory barrier to ensure flag is visible */
    asm volatile("" ::: "memory");
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[TX_CALLBACK] TX space available callback triggered!\n");
#endif
}

/* Check for TX completions by attempting a dummy send */
/* This triggers xmit_free() which checks for completions and triggers callbacks */
static void check_tx_completions(void) {
    /* Try to send a minimal dummy packet to trigger xmit_free() */
    /* If queue is full, it will fail but xmit_free() will still be called */
    /* Actually, we can't do this without a real packet... */
    /* Instead, we rely on trying to send pending packets, which always calls xmit_free() */
    /* So we need to always have something to try, or check completions another way */
    
    /* For now, if we have pending packets, trying to send them will check completions */
    /* If we don't have pending packets, the next real send will check completions */
    /* But we should check more frequently... */
}

/* Process pending TX packets when space becomes available */
/* Also checks for TX completions by attempting to send */
static void process_pending_tx_packets(void) {
    /* Always try to send pending packets - this will call xmit_free() to check completions */
    /* The key is that xmit_free() is called at the start of every xmit attempt, */
    /* so we check for completions every time we try to send, even if it fails */
    
    /* CRITICAL: Even if there are no pending packets, we should periodically check for completions */
    /* of packets that were already sent. However, xmit_free() is only called from xmit(), */
    /* which requires a packet. So we can't check without trying to send something. */
    /* The solution: Always try to process pending packets, and if there are none, */
    /* we'll check completions on the next real send attempt. */
    
    if (pending_tx_count == 0) {
        /* No pending packets - can't check completions without a packet to send */
        /* Completions will be checked on the next real send attempt */
        return;
    }
    
    /* Try to send all pending packets */
    /* Keep trying until queue is full or all packets are sent */
    int processed = 0;
    int attempts = 0;
    const int max_attempts = pending_tx_count * 2; /* Allow multiple attempts */
    
    while (attempts < max_attempts && processed < pending_tx_count) {
        /* Find next pending packet */
        struct uk_netbuf *pkt_to_send = NULL;
        int pkt_idx = -1;
        for (int i = 0; i < pending_tx_count; i++) {
            if (pending_tx_packets[i] != NULL) {
                pkt_to_send = pending_tx_packets[i];
                pkt_idx = i;
                break;
            }
        }
        
        if (pkt_to_send == NULL) {
            /* No more pending packets */
            break;
        }
        
        /* Try to send - this will call xmit_free() first to check for completions */
        int ret = uk_netdev_tx_one(netdev, 0, pkt_to_send);
        attempts++;
        
        if (ret >= 0) {
            /* Successfully sent - this also checked for completions via xmit_free() */
            pending_tx_packets[pkt_idx] = NULL;
            processed++;
#ifdef ENABLE_LOGGING
            console_puts_serial("[TX] Successfully sent queued packet\n");
#endif
        } else if (ret == -EAGAIN) {
            /* Still full - keep in queue */
            /* But xmit_free() was still called, so completions were checked */
            /* The callback will be triggered if space became available */
            /* Break and try again next iteration */
            break;
        } else {
            /* Error - free packet */
            uk_netbuf_free(pkt_to_send);
            pending_tx_packets[pkt_idx] = NULL;
            processed++;
#ifdef ENABLE_LOGGING
            console_puts_serial("[TX] Error sending queued packet, freed\n");
#endif
        }
    }
    
    /* Compact array by removing NULL entries */
    if (processed > 0) {
        int write_idx = 0;
        for (int read_idx = 0; read_idx < pending_tx_count; read_idx++) {
            if (pending_tx_packets[read_idx] != NULL) {
                if (write_idx != read_idx) {
                    pending_tx_packets[write_idx] = pending_tx_packets[read_idx];
                }
                write_idx++;
            }
        }
        pending_tx_count = write_idx;
    }
}

/* Dummy allocator pointer (uk_alloc is opaque, we just need a non-NULL pointer) */
/* The allocator is asserted but not actually used - the code uses kmalloc directly */
static struct uk_alloc *dummy_allocator = (struct uk_alloc *)1;

/* Allocator callback for RX packets */
/* The virtio-net driver needs space to prepend a virtio header, so we allocate
 * a larger buffer and position the data pointer after the header space */
static __u16 alloc_rx_packets(void *argp, struct uk_netbuf **pkts, __u16 count) {
    __u16 i;
    __u16 allocated = 0;
    /* Allocate enough space for:
     * - virtio header (12 bytes, padded to 16 bytes)
     * - Ethernet frame (14 bytes header + 1500 bytes payload)
     * Total: ~2048 bytes should be enough */
    __sz buf_size = 2048;
    __sz header_space = 16; /* VTNET_HDR_SIZE_PADDED - space for virtio header */
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[RX_ALLOC] alloc_rx_packets called, count=");
#endif
    char count_str[16];
    memset(count_str, 0, sizeof(count_str));
    uint32_t count_val = count;
    int count_pos = 0;
    if (count_val == 0) {
        count_str[count_pos++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (count_val > 0) {
            tmp[j++] = '0' + (count_val % 10);
            count_val /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            count_str[count_pos++] = tmp[k];
        }
    }
    count_str[count_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(count_str);
    console_puts_serial("\n");
#endif
    
    for (i = 0; i < count; i++) {
        /* Allocate buffer with extra space for the virtio header */
        pkts[i] = uk_netbuf_alloc(buf_size + header_space);
        if (!pkts[i]) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[RX_ALLOC] Out of memory allocating buffer ");
#endif
            char idx_str[16];
            memset(idx_str, 0, sizeof(idx_str));
            uint32_t idx_val = i;
            int idx_pos = 0;
            if (idx_val == 0) {
                idx_str[idx_pos++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (idx_val > 0) {
                    tmp[j++] = '0' + (idx_val % 10);
                    idx_val /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    idx_str[idx_pos++] = tmp[k];
                }
            }
            idx_str[idx_pos] = '\0';
#ifdef ENABLE_LOGGING
            console_puts_serial(idx_str);
            console_puts_serial("\n");
#endif
            break; /* Out of memory */
        }
        
        /* Position data pointer after the header space so uk_netbuf_header can prepend */
        /* CRITICAL: buflen should be the total buffer size available after header prepend */
        /* We allocate buf_size + header_space total, and after prepending header, */
        /* the available space is buf_size (payload) + header_space (header) = total allocated */
        /* But actually, uk_netbuf_header will adjust buflen, so we set it to the payload size */
        /* The total allocated buffer is buf_size + header_space, but buflen is just payload */
        pkts[i]->data = (char *)pkts[i]->data + header_space;
        pkts[i]->buflen = buf_size + header_space; /* Total buffer size including header space */
        pkts[i]->len = 0;
        
        allocated++;
    }
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[RX_ALLOC] Allocated ");
#endif
    char alloc_str[16];
    memset(alloc_str, 0, sizeof(alloc_str));
    uint32_t alloc_val = allocated;
    int alloc_pos = 0;
    if (alloc_val == 0) {
        alloc_str[alloc_pos++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (alloc_val > 0) {
            tmp[j++] = '0' + (alloc_val % 10);
            alloc_val /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            alloc_str[alloc_pos++] = tmp[k];
        }
    }
    alloc_str[alloc_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(alloc_str);
    console_puts_serial(" buffers\n");
#endif
    
    return allocated;
}

/* Helper to swap bytes for network/host conversion */
static uint16_t swap_bytes(uint16_t val) {
    return ((val & 0xFF) << 8) | ((val >> 8) & 0xFF);
}

/* IP checksum calculation - sums 16-bit words in network byte order */
static uint16_t ip_checksum(const void *data, int len) {
    const uint16_t *words = (const uint16_t *)data;
    uint32_t sum = 0;
    int i;
    
    /* Sum all 16-bit words - convert from network to host byte order for addition */
    for (i = 0; i < len / 2; i++) {
        uint16_t word = words[i];
        word = swap_bytes(word);  /* Network to host byte order */
        sum += word;
    }
    
    /* Handle odd byte if present */
    if (len % 2) {
        sum += ((uint8_t *)data)[len - 1] << 8;
    }
    
    /* Fold carry bits */
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    
    /* One's complement and convert back to network byte order */
    sum = ~sum;
    return swap_bytes((uint16_t)sum);
}

/* Swap bytes for network byte order */
static uint16_t htons(uint16_t hostshort) {
    return ((hostshort & 0xFF) << 8) | ((hostshort >> 8) & 0xFF);
}

static uint16_t ntohs(uint16_t netshort) {
    return htons(netshort);
}

static uint32_t htonl(uint32_t hostlong) {
    return ((hostlong & 0xFF) << 24) |
           ((hostlong & 0xFF00) << 8) |
           ((hostlong >> 8) & 0xFF00) |
           ((hostlong >> 24) & 0xFF);
}

static uint32_t ntohl(uint32_t netlong) {
    return htonl(netlong);
}

/* Send a gratuitous ARP announcement to inform the host of our IP/MAC mapping */
static void send_gratuitous_arp(void) {
    struct uk_netbuf *pkt;
    struct eth_hdr *eth;
    struct arp_hdr *arp;
    int eth_len = sizeof(struct eth_hdr);
    int arp_len = sizeof(struct arp_hdr);
    int total_len = eth_len + arp_len;
    const struct uk_hwaddr *hwaddr;
    uint8_t broadcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint32_t guest_ip = htonl(GUEST_IP_HOST);  /* 192.168.100.2 */
    
    if (!netdev) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Network device not available for gratuitous ARP\n");
#endif
        return;
    }
    
    hwaddr = uk_netdev_hwaddr_get(netdev);
    if (!hwaddr) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Could not get MAC address for gratuitous ARP\n");
#endif
        return;
    }
    
    /* Allocate packet with space for virtio header */
    pkt = uk_netbuf_alloc(total_len + 16);
    if (!pkt) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to allocate gratuitous ARP packet\n");
#endif
        return;
    }
    
    /* Position data pointer after header space (like other TX packets) */
    pkt->data = (char *)pkt->data + 16;
    pkt->len = total_len;
    
    /* Build Ethernet header */
    eth = (struct eth_hdr *)pkt->data;
    memcpy(eth->dst, broadcast_mac, 6);  /* Broadcast MAC */
    memcpy(eth->src, hwaddr->addr_bytes, 6);  /* Our MAC */
    eth->type = htons(ETH_TYPE_ARP);
    
    /* Build ARP header - gratuitous ARP is an ARP request where sender and target IP are the same */
    arp = (struct arp_hdr *)(pkt->data + eth_len);
    arp->hw_type = htons(1);  /* Ethernet */
    arp->proto_type = htons(0x0800);  /* IPv4 */
    arp->hw_len = 6;
    arp->proto_len = 4;
    arp->op = htons(ARP_OP_REQUEST);
    memcpy(arp->sender_hw, hwaddr->addr_bytes, 6);  /* Our MAC */
    arp->sender_proto = guest_ip;  /* Our IP: 192.168.100.2 */
    memcpy(arp->target_hw, hwaddr->addr_bytes, 6);  /* Our MAC (gratuitous ARP) */
    arp->target_proto = guest_ip;  /* Our IP: 192.168.100.2 (gratuitous ARP) */
    
    /* Send the gratuitous ARP */
    int ret = uk_netdev_tx_one(netdev, 0, pkt);
    if (ret < 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to send gratuitous ARP packet\n");
#endif
        uk_netbuf_free(pkt);
    } else {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Gratuitous ARP sent (announcing 192.168.100.2 -> our MAC)\n");
#endif
        /* Driver takes ownership on success */
    }
}

/* Send an ARP request to the host to initialize virtio-net connection */
static void send_init_packet_to_host(void) {
    struct uk_netbuf *pkt;
    struct eth_hdr *eth;
    struct arp_hdr *arp;
    int eth_len = sizeof(struct eth_hdr);
    int arp_len = sizeof(struct arp_hdr);
    int total_len = eth_len + arp_len;
    const struct uk_hwaddr *hwaddr;
    uint8_t broadcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint32_t host_ip = htonl(0xC0A86401);  /* 192.168.100.1 */
    uint32_t guest_ip = htonl(GUEST_IP_HOST);  /* 192.168.100.2 */
    
    if (!netdev) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Network device not available for init packet\n");
#endif
        return;
    }
    
    hwaddr = uk_netdev_hwaddr_get(netdev);
    if (!hwaddr) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Could not get MAC address for init packet\n");
#endif
        return;
    }
    
    /* Allocate packet with space for virtio header */
    pkt = uk_netbuf_alloc(total_len + 16);
    if (!pkt) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to allocate init packet\n");
#endif
        return;
    }
    
    /* Position data pointer after header space (like other TX packets) */
    pkt->data = (char *)pkt->data + 16;
    pkt->len = total_len;
    
    /* Build Ethernet header */
    eth = (struct eth_hdr *)pkt->data;
    memcpy(eth->dst, broadcast_mac, 6);  /* Broadcast MAC for ARP */
    memcpy(eth->src, hwaddr->addr_bytes, 6);  /* Our MAC */
    eth->type = htons(ETH_TYPE_ARP);
    
    /* Build ARP header */
    arp = (struct arp_hdr *)(pkt->data + eth_len);
    arp->hw_type = htons(1);  /* Ethernet */
    arp->proto_type = htons(0x0800);  /* IPv4 */
    arp->hw_len = 6;
    arp->proto_len = 4;
    arp->op = htons(ARP_OP_REQUEST);
    memcpy(arp->sender_hw, hwaddr->addr_bytes, 6);  /* Our MAC */
    arp->sender_proto = guest_ip;  /* Our IP: 192.168.100.2 */
    memset(arp->target_hw, 0, 6);  /* Unknown (we're asking) */
    arp->target_proto = host_ip;  /* Host IP: 192.168.100.1 */
    
    /* Send the ARP request */
    int ret = uk_netdev_tx_one(netdev, 0, pkt);
    if (ret < 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to send init ARP packet\n");
#endif
        uk_netbuf_free(pkt);
    } else {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Init ARP packet sent to 192.168.100.1 (driver takes ownership)\n");
#endif
        /* Driver takes ownership on success */
    }
}

/* Create and send a test UDP packet to ourselves */
static void send_test_packet(void) {
    struct uk_netbuf *pkt;
    struct eth_hdr *eth;
    struct ip_hdr *ip;
    struct udp_hdr *udp;
    uint8_t *payload;
    const char *test_msg = "Self-test packet";
    int msg_len = 16; /* strlen of test_msg */
    int eth_len = sizeof(struct eth_hdr);
    int ip_len = 20; /* Standard IP header length */
    int udp_len = sizeof(struct udp_hdr) + msg_len;
    int total_len = eth_len + ip_len + udp_len;
    const struct uk_hwaddr *hwaddr;
    
    if (!netdev) return;
    
    hwaddr = uk_netdev_hwaddr_get(netdev);
    if (!hwaddr) return;
    
    /* Allocate packet with space for virtio header */
    pkt = uk_netbuf_alloc(total_len + 16);
    if (!pkt) {
#ifdef ENABLE_LOGGING
        console_puts_serial("Failed to allocate test packet\n");
#endif
        return;
    }
    
    /* Position data pointer after header space */
    pkt->data = (char *)pkt->data + 16;
    pkt->len = total_len;
    
    /* Build Ethernet header */
    eth = (struct eth_hdr *)pkt->data;
    memcpy(eth->dst, hwaddr->addr_bytes, 6);  /* Send to ourselves */
    memcpy(eth->src, hwaddr->addr_bytes, 6);  /* From ourselves */
    eth->type = htons(ETH_TYPE_IP);
    
    /* Build IP header */
    ip = (struct ip_hdr *)(pkt->data + eth_len);
    ip->version_ihl = 0x45;  /* IPv4, header length 5 (20 bytes) */
    ip->tos = 0;
    ip->total_len = htons(ip_len + udp_len);
    ip->id = htons(1);
    ip->frag_off = 0;
    ip->ttl = 64;
    ip->protocol = IP_PROTO_UDP;
    ip->checksum = 0;
    ip->src_addr = htonl(0x7f000001);  /* 127.0.0.1 (localhost) */
    ip->dst_addr = htonl(0x7f000001);  /* 127.0.0.1 (localhost - loopback) */
    ip->checksum = ip_checksum(ip, ip_len);
    
    /* Build UDP header */
    udp = (struct udp_hdr *)(pkt->data + eth_len + ip_len);
    udp->src_port = htons(12345);  /* Random source port */
    udp->dst_port = htons(ECHO_PORT);
    udp->len = htons(udp_len);
    udp->checksum = 0;
    
    /* Add payload */
    payload = (uint8_t *)(pkt->data + eth_len + ip_len + sizeof(struct udp_hdr));
    memcpy(payload, test_msg, msg_len);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("Sending self-test packet...\n");
#endif
    
    /* Check if network device is available */
    if (!netdev) {
#ifdef ENABLE_LOGGING
        console_puts_serial("ERROR: Network device not available\n");
#endif
        uk_netbuf_free(pkt);
        return;
    }
    
    /* Send the packet using uk_netdev_tx_one which checks queue exists */
    {
        int ret = uk_netdev_tx_one(netdev, 0, pkt);
        if (ret < 0) {
#ifdef ENABLE_LOGGING
            console_puts_serial("Failed to send test packet\n");
#endif
            uk_netbuf_free(pkt);
        } else {
#ifdef ENABLE_LOGGING
            console_puts_serial("Test packet sent, waiting for echo...\n");
#endif
            /* Driver takes ownership on success */
        }
    }
}

/* Handle ARP packet - returns 1 if ARP reply was sent, 0 otherwise */
static int handle_arp_packet(struct uk_netbuf *pkt) {
    struct eth_hdr *eth;
    struct arp_hdr *arp;
    int eth_len = sizeof(struct eth_hdr);
    uint8_t tmp_mac[6];
    uint32_t tmp_ip;
    
    if (pkt->len < eth_len + sizeof(struct arp_hdr)) {
        return 0;
    }
    
    eth = (struct eth_hdr *)pkt->data;
    arp = (struct arp_hdr *)(pkt->data + eth_len);
    
    /* Check if it's an ARP request for our IP */
    if (ntohs(arp->op) != ARP_OP_REQUEST) {
        return 0; /* Not an ARP request */
    }
    
    /* Check if it's asking for our IP address */
    uint32_t requested_ip = arp->target_proto; /* Already in network byte order */
#ifdef ENABLE_LOGGING
    console_puts_serial("[ARP] ARP request asking for IP: ");
#endif
    /* Print requested IP */
    uint32_t req_ip = ntohl(requested_ip);
    uint8_t req_b1 = (req_ip >> 24) & 0xFF;
    uint8_t req_b2 = (req_ip >> 16) & 0xFF;
    uint8_t req_b3 = (req_ip >> 8) & 0xFF;
    uint8_t req_b4 = req_ip & 0xFF;
    char req_ip_buf[32];
    int req_pos = 0;
    if (req_b1 >= 100) req_ip_buf[req_pos++] = '0' + (req_b1 / 100);
    if (req_b1 >= 10) req_ip_buf[req_pos++] = '0' + ((req_b1 / 10) % 10);
    req_ip_buf[req_pos++] = '0' + (req_b1 % 10);
    req_ip_buf[req_pos++] = '.';
    if (req_b2 >= 100) req_ip_buf[req_pos++] = '0' + (req_b2 / 100);
    if (req_b2 >= 10) req_ip_buf[req_pos++] = '0' + ((req_b2 / 10) % 10);
    req_ip_buf[req_pos++] = '0' + (req_b2 % 10);
    req_ip_buf[req_pos++] = '.';
    if (req_b3 >= 100) req_ip_buf[req_pos++] = '0' + (req_b3 / 100);
    if (req_b3 >= 10) req_ip_buf[req_pos++] = '0' + ((req_b3 / 10) % 10);
    req_ip_buf[req_pos++] = '0' + (req_b3 % 10);
    req_ip_buf[req_pos++] = '.';
    if (req_b4 >= 100) req_ip_buf[req_pos++] = '0' + (req_b4 / 100);
    if (req_b4 >= 10) req_ip_buf[req_pos++] = '0' + ((req_b4 / 10) % 10);
    req_ip_buf[req_pos++] = '0' + (req_b4 % 10);
    req_ip_buf[req_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(req_ip_buf);
    console_puts_serial("\n");
#endif
    
    if (arp->target_proto != htonl(GUEST_IP_HOST)) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ARP] Not for our IP, ignoring\n");
#endif
        return 0; /* Not asking for our IP */
    }
    
    /* Get our MAC address */
    const struct uk_hwaddr *hwaddr = uk_netdev_hwaddr_get(netdev);
    if (!hwaddr) {
        return 0;
    }
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[ARP] Received ARP request for ");
#endif
    /* Print IP address */
    uint32_t ip = GUEST_IP_HOST;
    uint8_t b1 = (ip >> 24) & 0xFF;
    uint8_t b2 = (ip >> 16) & 0xFF;
    uint8_t b3 = (ip >> 8) & 0xFF;
    uint8_t b4 = ip & 0xFF;
    char ip_buf[32];
    int pos = 0;
    if (b1 >= 100) ip_buf[pos++] = '0' + (b1 / 100);
    if (b1 >= 10) ip_buf[pos++] = '0' + ((b1 / 10) % 10);
    ip_buf[pos++] = '0' + (b1 % 10);
    ip_buf[pos++] = '.';
    if (b2 >= 100) ip_buf[pos++] = '0' + (b2 / 100);
    if (b2 >= 10) ip_buf[pos++] = '0' + ((b2 / 10) % 10);
    ip_buf[pos++] = '0' + (b2 % 10);
    ip_buf[pos++] = '.';
    if (b3 >= 100) ip_buf[pos++] = '0' + (b3 / 100);
    if (b3 >= 10) ip_buf[pos++] = '0' + ((b3 / 10) % 10);
    ip_buf[pos++] = '0' + (b3 % 10);
    ip_buf[pos++] = '.';
    if (b4 >= 100) ip_buf[pos++] = '0' + (b4 / 100);
    if (b4 >= 10) ip_buf[pos++] = '0' + ((b4 / 10) % 10);
    ip_buf[pos++] = '0' + (b4 % 10);
    ip_buf[pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(ip_buf);
    console_puts_serial(", sending ARP reply\n");
#endif
    
    /* Convert ARP request to ARP reply */
    arp->op = htons(ARP_OP_REPLY);
    
    /* Swap MAC addresses */
    memcpy(tmp_mac, arp->sender_hw, 6);
    memcpy(arp->sender_hw, hwaddr->addr_bytes, 6);  /* Our MAC */
    memcpy(arp->target_hw, tmp_mac, 6);
    
    /* Swap IP addresses */
    tmp_ip = arp->sender_proto;
    arp->sender_proto = htonl(GUEST_IP_HOST);  /* Our IP */
    arp->target_proto = tmp_ip;
    
    /* Swap Ethernet addresses */
    memcpy(tmp_mac, eth->dst, 6);
    memcpy(eth->dst, eth->src, 6);
    memcpy(eth->src, hwaddr->addr_bytes, 6);  /* Our MAC */
    
    /* When we received this packet, the driver moved pkt->data forward to remove the virtio header */
    /* For transmission, we need to prepend space for the virtio header using uk_netbuf_header */
    /* Use POSITIVE value to prepend (move data pointer backward) */
#ifdef ENABLE_LOGGING
    console_puts_serial("[ARP] Prepending virtio header space for ARP reply\n");
#endif
    if (uk_netbuf_header(pkt, 16) != 1) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ARP] Failed to prepend virtio header space\n");
#endif
        return 0;
    }
    
    /* Send ARP reply */
    if (netdev) {
        int ret = uk_netdev_tx_one(netdev, 0, pkt);
        if (ret < 0) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[ARP] Failed to send ARP reply\n");
#endif
            return 0;
        } else {
#ifdef ENABLE_LOGGING
            console_puts_serial("[ARP] ARP reply sent successfully\n");
#endif
            return 1; /* Packet sent, driver takes ownership */
        }
    }
    return 0;
}

/* Echo a UDP packet - returns 1 if packet was sent, 0 otherwise */
static int echo_udp_packet(struct uk_netbuf *pkt) {
    struct eth_hdr *eth;
    struct ip_hdr *ip;
    struct udp_hdr *udp;
    int eth_len = sizeof(struct eth_hdr);
    int ip_len, payload_len;
    uint8_t tmp_mac[6];
    uint32_t tmp_ip;
    uint16_t tmp_port;
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Processing packet, len=");
#endif
    char len_buf[16];
    memset(len_buf, 0, sizeof(len_buf));
    uint32_t n = pkt->len;
    int i = 0;
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial("\n");
#endif
    
    if (pkt->len < eth_len) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Packet too short for Ethernet header (need 14, have ");
#endif
        n = pkt->len;
        i = 0;
        memset(len_buf, 0, sizeof(len_buf));
        if (n == 0) {
            len_buf[i++] = '0';
        } else {
            char tmp[16];
            int j = 0;
            while (n > 0) {
                tmp[j++] = '0' + (n % 10);
                n /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                len_buf[i++] = tmp[k];
            }
        }
        len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(len_buf);
        console_puts_serial(")\n");
#endif
        return 0;
    }
    
    eth = (struct eth_hdr *)pkt->data;
    
    /* Check if it's an IP packet */
    uint16_t eth_type = ntohs(eth->type);
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Ethernet type: 0x");
#endif
    char hex_buf[8];
    memset(hex_buf, 0, sizeof(hex_buf));
    n = eth_type;
    i = 0;
    if (n == 0) {
        hex_buf[i++] = '0';
    } else {
        char tmp[8];
        int j = 0;
        while (n > 0) {
            uint8_t digit = n & 0xF;
            tmp[j++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
            n >>= 4;
        }
        for (int k = j - 1; k >= 0; k--) {
            hex_buf[i++] = tmp[k];
        }
    }
    hex_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(hex_buf);
    console_puts_serial(" (expected 0x800 for IP, 0x806 for ARP)\n");
#endif
    
    if (eth_type == ETH_TYPE_ARP) {
        /* Handle ARP packets */
        return handle_arp_packet(pkt);
    } else if (eth_type != ETH_TYPE_IP) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Not an IP packet (type=");
#endif
        n = eth_type;
        i = 0;
        memset(hex_buf, 0, sizeof(hex_buf));
        if (n == 0) {
            hex_buf[i++] = '0';
        } else {
            char tmp[8];
            int j = 0;
            while (n > 0) {
                uint8_t digit = n & 0xF;
                tmp[j++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
                n >>= 4;
            }
            for (int k = j - 1; k >= 0; k--) {
                hex_buf[i++] = tmp[k];
            }
        }
        hex_buf[i] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(hex_buf);
        console_puts_serial("), ignoring\n");
#endif
        return 0; /* Not an IP packet, ignore */
    }
    
    if (pkt->len < eth_len + sizeof(struct ip_hdr)) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Packet too short for IP header\n");
#endif
        return 0;
    }
    
    ip = (struct ip_hdr *)(pkt->data + eth_len);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] IP protocol: ");
#endif
    n = ip->protocol;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial(" (expected 17 for UDP)\n");
#endif
    
    /* Check if it's UDP */
    if (ip->protocol != IP_PROTO_UDP) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Not UDP, ignoring\n");
#endif
        return 0; /* Not UDP, ignore */
    }
    
    ip_len = (ip->version_ihl & 0x0F) * 4;
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] IP header length: ");
#endif
    n = ip_len;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial("\n");
#endif
    
    if (pkt->len < eth_len + ip_len + sizeof(struct udp_hdr)) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Packet too short for UDP header\n");
#endif
        return 0;
    }
    
    udp = (struct udp_hdr *)(pkt->data + eth_len + ip_len);
    
    uint16_t dst_port = ntohs(udp->dst_port);
    uint16_t src_port = ntohs(udp->src_port);
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] UDP src_port: ");
#endif
    n = src_port;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial(", dst_port: ");
#endif
    n = dst_port;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial(" (expected dst_port ");
#endif
    n = ECHO_PORT;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial(")\n");
#endif
    
    /* Check if it's for echo port */
    if (dst_port != ECHO_PORT) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Not for echo port, ignoring\n");
#endif
        return 0; /* Not for echo port, ignore */
    }
    
    payload_len = ntohs(udp->len) - sizeof(struct udp_hdr);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] UDP payload length: ");
#endif
    n = payload_len;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
    
    /* Print source and destination IP addresses */
    /* These variables are needed outside the logging block */
    uint32_t src_ip = ntohl(ip->src_addr);
    uint32_t dst_ip = ntohl(ip->dst_addr);
    
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial("\n");
    console_puts_serial("[DEBUG] IP src: ");
    /* Format IP address manually */
    {
        uint8_t b1 = (src_ip >> 24) & 0xFF;
        uint8_t b2 = (src_ip >> 16) & 0xFF;
        uint8_t b3 = (src_ip >> 8) & 0xFF;
        uint8_t b4 = src_ip & 0xFF;
        char ip_buf[32];
        int pos = 0;
        /* Format first byte */
        if (b1 >= 100) {
            ip_buf[pos++] = '0' + (b1 / 100);
            ip_buf[pos++] = '0' + ((b1 / 10) % 10);
        } else if (b1 >= 10) {
            ip_buf[pos++] = '0' + (b1 / 10);
        }
        ip_buf[pos++] = '0' + (b1 % 10);
        ip_buf[pos++] = '.';
        /* Format second byte */
        if (b2 >= 100) {
            ip_buf[pos++] = '0' + (b2 / 100);
            ip_buf[pos++] = '0' + ((b2 / 10) % 10);
        } else if (b2 >= 10) {
            ip_buf[pos++] = '0' + (b2 / 10);
        }
        ip_buf[pos++] = '0' + (b2 % 10);
        ip_buf[pos++] = '.';
        /* Format third byte */
        if (b3 >= 100) {
            ip_buf[pos++] = '0' + (b3 / 100);
            ip_buf[pos++] = '0' + ((b3 / 10) % 10);
        } else if (b3 >= 10) {
            ip_buf[pos++] = '0' + (b3 / 10);
        }
        ip_buf[pos++] = '0' + (b3 % 10);
        ip_buf[pos++] = '.';
        /* Format fourth byte */
        if (b4 >= 100) {
            ip_buf[pos++] = '0' + (b4 / 100);
            ip_buf[pos++] = '0' + ((b4 / 10) % 10);
        } else if (b4 >= 10) {
            ip_buf[pos++] = '0' + (b4 / 10);
        }
        ip_buf[pos++] = '0' + (b4 % 10);
        ip_buf[pos] = '\0';
        console_puts_serial(ip_buf);
    }
    console_puts_serial(", dst: ");
    /* Format destination IP address manually */
    {
        uint8_t b1 = (dst_ip >> 24) & 0xFF;
        uint8_t b2 = (dst_ip >> 16) & 0xFF;
        uint8_t b3 = (dst_ip >> 8) & 0xFF;
        uint8_t b4 = dst_ip & 0xFF;
        char ip_buf[32];
        int pos = 0;
        /* Format first byte */
        if (b1 >= 100) {
            ip_buf[pos++] = '0' + (b1 / 100);
            ip_buf[pos++] = '0' + ((b1 / 10) % 10);
        } else if (b1 >= 10) {
            ip_buf[pos++] = '0' + (b1 / 10);
        }
        ip_buf[pos++] = '0' + (b1 % 10);
        ip_buf[pos++] = '.';
        /* Format second byte */
        if (b2 >= 100) {
            ip_buf[pos++] = '0' + (b2 / 100);
            ip_buf[pos++] = '0' + ((b2 / 10) % 10);
        } else if (b2 >= 10) {
            ip_buf[pos++] = '0' + (b2 / 10);
        }
        ip_buf[pos++] = '0' + (b2 % 10);
        ip_buf[pos++] = '.';
        /* Format third byte */
        if (b3 >= 100) {
            ip_buf[pos++] = '0' + (b3 / 100);
            ip_buf[pos++] = '0' + ((b3 / 10) % 10);
        } else if (b3 >= 10) {
            ip_buf[pos++] = '0' + (b3 / 10);
        }
        ip_buf[pos++] = '0' + (b3 % 10);
        ip_buf[pos++] = '.';
        /* Format fourth byte */
        if (b4 >= 100) {
            ip_buf[pos++] = '0' + (b4 / 100);
            ip_buf[pos++] = '0' + ((b4 / 10) % 10);
        } else if (b4 >= 10) {
            ip_buf[pos++] = '0' + (b4 / 10);
        }
        ip_buf[pos++] = '0' + (b4 % 10);
        ip_buf[pos] = '\0';
        console_puts_serial(ip_buf);
    }
    console_puts_serial("\n");
#endif
    
    packet_count++;
#ifdef ENABLE_LOGGING
    console_puts_serial("[INFO] Echoed UDP packet #");
#endif
    char buf[32];
    memset(buf, 0, sizeof(buf));
    /* Simple itoa */
    n = packet_count;
    i = 0;
    if (n == 0) {
        buf[i++] = '0';
    } else {
        char tmp[32];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            buf[i++] = tmp[k];
        }
    }
    buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(buf);
    console_puts_serial(" (");
    /* Print payload length */
#endif
    n = payload_len;
    i = 0;
    memset(buf, 0, sizeof(buf));
    if (n == 0) {
        buf[i++] = '0';
    } else {
        char tmp[32];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            buf[i++] = tmp[k];
        }
    }
    buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(buf);
    console_puts_serial(" bytes)\n");
    
    console_puts_serial("[DEBUG] Setting MAC addresses for echo\n");
#endif
    /* Get our MAC address to use as source */
    const struct uk_hwaddr *hwaddr = uk_netdev_hwaddr_get(netdev);
    if (!hwaddr) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Could not get our MAC address\n");
#endif
        return 0;
    }
    /* Set destination MAC to the source MAC from incoming packet */
    memcpy(tmp_mac, eth->src, 6);
    memcpy(eth->dst, tmp_mac, 6);
    /* Set source MAC to our MAC address */
    memcpy(eth->src, hwaddr->addr_bytes, 6);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Setting IP addresses for echo\n");
#endif
    /* For the echo response, we need to:
     * - Destination IP: source IP from incoming packet (where to send the echo)
     * - Source IP: our actual guest IP (GUEST_IP_HOST = 192.168.100.2 for TAP)
     * 
     * IMPORTANT: For TAP networking, we MUST always use GUEST_IP_HOST (192.168.100.2)
     * as our source IP. The host expects replies from this IP address, and using
     * any other IP will cause packets to be dropped or not match ARP entries.
     * 
     * For user-mode networking (dst=127.0.0.1), we use 10.0.2.15 as a workaround.
     */
    uint32_t src_ip_incoming = ip->src_addr;  /* Where the packet came from - where to echo to */
    uint32_t dst_ip_incoming = ip->dst_addr;  /* Where the packet was sent to */
    uint32_t dst_ip_host = ntohl(dst_ip_incoming);
    uint32_t guest_ip_network = htonl(GUEST_IP_HOST);  /* Our guest IP in network byte order */
    
    /* Set destination IP to source IP from incoming packet (where to send the echo) */
    ip->dst_addr = src_ip_incoming;
    
    /* Log the destination IP we're sending to */
    uint32_t echo_dst_ip_host = ntohl(ip->dst_addr);
    uint8_t echo_dst_b1 = (echo_dst_ip_host >> 24) & 0xFF;
    uint8_t echo_dst_b2 = (echo_dst_ip_host >> 16) & 0xFF;
    uint8_t echo_dst_b3 = (echo_dst_ip_host >> 8) & 0xFF;
    uint8_t echo_dst_b4 = echo_dst_ip_host & 0xFF;
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Echo destination IP: ");
#endif
    char echo_dst_buf[32];
    int echo_dst_pos = 0;
    if (echo_dst_b1 >= 100) {
        echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b1 / 100);
        echo_dst_buf[echo_dst_pos++] = '0' + ((echo_dst_b1 / 10) % 10);
    } else if (echo_dst_b1 >= 10) {
        echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b1 / 10);
    }
    echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b1 % 10);
    echo_dst_buf[echo_dst_pos++] = '.';
    if (echo_dst_b2 >= 100) {
        echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b2 / 100);
        echo_dst_buf[echo_dst_pos++] = '0' + ((echo_dst_b2 / 10) % 10);
    } else if (echo_dst_b2 >= 10) {
        echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b2 / 10);
    }
    echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b2 % 10);
    echo_dst_buf[echo_dst_pos++] = '.';
    if (echo_dst_b3 >= 100) {
        echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b3 / 100);
        echo_dst_buf[echo_dst_pos++] = '0' + ((echo_dst_b3 / 10) % 10);
    } else if (echo_dst_b3 >= 10) {
        echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b3 / 10);
    }
    echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b3 % 10);
    echo_dst_buf[echo_dst_pos++] = '.';
    if (echo_dst_b4 >= 100) {
        echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b4 / 100);
        echo_dst_buf[echo_dst_pos++] = '0' + ((echo_dst_b4 / 10) % 10);
    } else if (echo_dst_b4 >= 10) {
        echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b4 / 10);
    }
    echo_dst_buf[echo_dst_pos++] = '0' + (echo_dst_b4 % 10);
    echo_dst_buf[echo_dst_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(echo_dst_buf);
    console_puts_serial("\n");
#endif
    
    /* Set source IP - ALWAYS use GUEST_IP_HOST for TAP networking, or guest IP for user-mode */
    if (dst_ip_host == 0x7f000001) {  /* 127.0.0.1 - user-mode networking */
        /* With user-mode networking, if packet was sent to 127.0.0.1, the guest IP is typically 10.0.2.15.
         * Use this as our source IP. QEMU should forward the echo back to the host correctly. */
        ip->src_addr = htonl(0x0a00020f);  /* 10.0.2.15 - typical guest IP for user-mode networking */
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Incoming packet had dst=127.0.0.1 (user-mode networking), using 10.0.2.15 as source IP\n");
#endif
    } else if (dst_ip_host == GUEST_IP_HOST) {
        /* TAP networking: incoming packet was sent to our guest IP (192.168.100.2)
         * Always use GUEST_IP_HOST as source IP for echo replies */
        ip->src_addr = guest_ip_network;
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Incoming packet for TAP networking (dst=");
#endif
        char dst_buf[32];
        uint8_t dst_b1 = (dst_ip_host >> 24) & 0xFF;
        uint8_t dst_b2 = (dst_ip_host >> 16) & 0xFF;
        uint8_t dst_b3 = (dst_ip_host >> 8) & 0xFF;
        uint8_t dst_b4 = dst_ip_host & 0xFF;
        int dst_pos = 0;
        if (dst_b1 >= 100) dst_buf[dst_pos++] = '0' + (dst_b1 / 100);
        if (dst_b1 >= 10) dst_buf[dst_pos++] = '0' + ((dst_b1 / 10) % 10);
        dst_buf[dst_pos++] = '0' + (dst_b1 % 10);
        dst_buf[dst_pos++] = '.';
        if (dst_b2 >= 100) dst_buf[dst_pos++] = '0' + (dst_b2 / 100);
        if (dst_b2 >= 10) dst_buf[dst_pos++] = '0' + ((dst_b2 / 10) % 10);
        dst_buf[dst_pos++] = '0' + (dst_b2 % 10);
        dst_buf[dst_pos++] = '.';
        if (dst_b3 >= 100) dst_buf[dst_pos++] = '0' + (dst_b3 / 100);
        if (dst_b3 >= 10) dst_buf[dst_pos++] = '0' + ((dst_b3 / 10) % 10);
        dst_buf[dst_pos++] = '0' + (dst_b3 % 10);
        dst_buf[dst_pos++] = '.';
        if (dst_b4 >= 100) dst_buf[dst_pos++] = '0' + (dst_b4 / 100);
        if (dst_b4 >= 10) dst_buf[dst_pos++] = '0' + ((dst_b4 / 10) % 10);
        dst_buf[dst_pos++] = '0' + (dst_b4 % 10);
        dst_buf[dst_pos] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(dst_buf);
        console_puts_serial("), using GUEST_IP_HOST as source IP\n");
#endif
    } else {
        /* Unexpected: packet not for us. Use GUEST_IP_HOST as fallback for TAP networking.
         * This should not happen if packets are correctly addressed, but handle gracefully. */
        ip->src_addr = guest_ip_network;
#ifdef ENABLE_LOGGING
        console_puts_serial("[WARNING] Unexpected destination IP, using GUEST_IP_HOST as source IP\n");
#endif
    }
    
    /* Log the source IP we're using */
    uint32_t echo_src_ip_host = ntohl(ip->src_addr);
    uint8_t echo_src_b1 = (echo_src_ip_host >> 24) & 0xFF;
    uint8_t echo_src_b2 = (echo_src_ip_host >> 16) & 0xFF;
    uint8_t echo_src_b3 = (echo_src_ip_host >> 8) & 0xFF;
    uint8_t echo_src_b4 = echo_src_ip_host & 0xFF;
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Echo source IP: ");
#endif
    char echo_src_buf[32];
    int echo_src_pos = 0;
    if (echo_src_b1 >= 100) {
        echo_src_buf[echo_src_pos++] = '0' + (echo_src_b1 / 100);
        echo_src_buf[echo_src_pos++] = '0' + ((echo_src_b1 / 10) % 10);
    } else if (echo_src_b1 >= 10) {
        echo_src_buf[echo_src_pos++] = '0' + (echo_src_b1 / 10);
    }
    echo_src_buf[echo_src_pos++] = '0' + (echo_src_b1 % 10);
    echo_src_buf[echo_src_pos++] = '.';
    if (echo_src_b2 >= 100) {
        echo_src_buf[echo_src_pos++] = '0' + (echo_src_b2 / 100);
        echo_src_buf[echo_src_pos++] = '0' + ((echo_src_b2 / 10) % 10);
    } else if (echo_src_b2 >= 10) {
        echo_src_buf[echo_src_pos++] = '0' + (echo_src_b2 / 10);
    }
    echo_src_buf[echo_src_pos++] = '0' + (echo_src_b2 % 10);
    echo_src_buf[echo_src_pos++] = '.';
    if (echo_src_b3 >= 100) {
        echo_src_buf[echo_src_pos++] = '0' + (echo_src_b3 / 100);
        echo_src_buf[echo_src_pos++] = '0' + ((echo_src_b3 / 10) % 10);
    } else if (echo_src_b3 >= 10) {
        echo_src_buf[echo_src_pos++] = '0' + (echo_src_b3 / 10);
    }
    echo_src_buf[echo_src_pos++] = '0' + (echo_src_b3 % 10);
    echo_src_buf[echo_src_pos++] = '.';
    if (echo_src_b4 >= 100) {
        echo_src_buf[echo_src_pos++] = '0' + (echo_src_b4 / 100);
        echo_src_buf[echo_src_pos++] = '0' + ((echo_src_b4 / 10) % 10);
    } else if (echo_src_b4 >= 10) {
        echo_src_buf[echo_src_pos++] = '0' + (echo_src_b4 / 10);
    }
    echo_src_buf[echo_src_pos++] = '0' + (echo_src_b4 % 10);
    echo_src_buf[echo_src_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(echo_src_buf);
    console_puts_serial("\n");
    
    console_puts_serial("[DEBUG] Recalculating IP checksum\n");
#endif
    /* Recalculate IP checksum */
    ip->checksum = 0;
    ip->checksum = ip_checksum(ip, ip_len);
    
    /* Store original ports before swap (needed outside logging block) */
    uint16_t orig_src_port = ntohs(udp->src_port);
    uint16_t orig_dst_port = ntohs(udp->dst_port);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Swapping UDP ports\n");
    /* Log ports before swap */
    console_puts_serial("[DEBUG] UDP before swap: src_port=");
#endif
    char port_buf[16];
    int port_pos = 0;
    uint32_t port_n = orig_src_port;
    memset(port_buf, 0, sizeof(port_buf));
    if (port_n == 0) {
        port_buf[port_pos++] = '0';
    } else {
        char port_tmp[16];
        int port_j = 0;
        while (port_n > 0) {
            port_tmp[port_j++] = '0' + (port_n % 10);
            port_n /= 10;
        }
        for (int port_k = port_j - 1; port_k >= 0; port_k--) {
            port_buf[port_pos++] = port_tmp[port_k];
        }
    }
    port_buf[port_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(port_buf);
    console_puts_serial(", dst_port=");
#endif
    port_pos = 0;
    port_n = orig_dst_port;
    memset(port_buf, 0, sizeof(port_buf));
    if (port_n == 0) {
        port_buf[port_pos++] = '0';
    } else {
        char port_tmp[16];
        int port_j = 0;
        while (port_n > 0) {
            port_tmp[port_j++] = '0' + (port_n % 10);
            port_n /= 10;
        }
        for (int port_k = port_j - 1; port_k >= 0; port_k--) {
            port_buf[port_pos++] = port_tmp[port_k];
        }
    }
    port_buf[port_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(port_buf);
    console_puts_serial("\n");
#endif
    
    /* Swap UDP ports */
    /* Standard echo server behavior: swap source and destination ports */
    tmp_port = udp->dst_port;
    udp->dst_port = udp->src_port;
    udp->src_port = tmp_port;
    
    /* Log ports after swap */
    uint16_t new_src_port = ntohs(udp->src_port);
    uint16_t new_dst_port = ntohs(udp->dst_port);
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] UDP after swap: src_port=");
#endif
    port_pos = 0;
    port_n = new_src_port;
    memset(port_buf, 0, sizeof(port_buf));
    if (port_n == 0) {
        port_buf[port_pos++] = '0';
    } else {
        char port_tmp[16];
        int port_j = 0;
        while (port_n > 0) {
            port_tmp[port_j++] = '0' + (port_n % 10);
            port_n /= 10;
        }
        for (int port_k = port_j - 1; port_k >= 0; port_k--) {
            port_buf[port_pos++] = port_tmp[port_k];
        }
    }
    port_buf[port_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(port_buf);
    console_puts_serial(", dst_port=");
#endif
    port_pos = 0;
    port_n = new_dst_port;
    memset(port_buf, 0, sizeof(port_buf));
    if (port_n == 0) {
        port_buf[port_pos++] = '0';
    } else {
        char port_tmp[16];
        int port_j = 0;
        while (port_n > 0) {
            port_tmp[port_j++] = '0' + (port_n % 10);
            port_n /= 10;
        }
        for (int port_k = port_j - 1; port_k >= 0; port_k--) {
            port_buf[port_pos++] = port_tmp[port_k];
        }
    }
    port_buf[port_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(port_buf);
    console_puts_serial("\n");
#endif
    
    /* Recalculate UDP checksum (simplified - set to 0 for now) */
    udp->checksum = 0;
    
    /* Allocate a new buffer for the echo response (don't reuse RX buffer) */
    /* This avoids issues with buffer layout when reusing RX buffers for TX */
    /* Allocate extra space for virtio header - use 64 bytes to be safe (header can be up to ~20 bytes) */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Allocating new buffer for echo response\n");
#endif
    struct uk_netbuf *echo_pkt = uk_netbuf_alloc(pkt->len + 64);
    if (!echo_pkt) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to allocate echo packet buffer\n");
#endif
        return 0;
    }
    
    /* Copy the entire Ethernet frame (with all our modifications) to the buffer */
    /* Position data pointer 64 bytes into buffer first (space for virtio header) */
    /* The virtio driver will call uk_netbuf_header to prepend the header, which needs space before data */
    echo_pkt->data = (char *)echo_pkt->data + 64;
    echo_pkt->len = pkt->len;
    /* buflen is already set correctly by uk_netbuf_alloc (pkt->len + 64) */
    
    /* Copy the entire Ethernet frame (with all our modifications) */
    memcpy(echo_pkt->data, pkt->data, pkt->len);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Copied packet data to new buffer, attempting to send\n");
#endif
    /* Send the echoed packet using uk_netdev_tx_one */
    /* The virtio driver will prepend the virtio header automatically */
    if (netdev) {
        int ret = uk_netdev_tx_one(netdev, 0, echo_pkt);
        
        if (ret >= 0) {
            /* Success - packet sent */
#ifdef ENABLE_LOGGING
            console_puts_serial("[SUCCESS] Packet sent successfully\n");
#endif
            return 1; /* Packet sent, driver takes ownership of echo_pkt */
        }
        
        /* Check if it's a queue full error - queue for callback */
        if (ret == -EAGAIN) {
            /* TX queue is full - add to pending queue */
            if (pending_tx_count < MAX_PENDING_PACKETS) {
                pending_tx_packets[pending_tx_count++] = echo_pkt;
#ifdef ENABLE_LOGGING
                console_puts_serial("[INFO] TX queue full, packet queued (callback-based)\n");
#endif
                return 1; /* Packet queued, will be sent via callback */
            } else {
                /* Queue full - drop packet */
#ifdef ENABLE_LOGGING
                console_puts_serial("[WARNING] TX queue and pending queue full, dropping packet\n");
#endif
                uk_netbuf_free(echo_pkt);
                return 0;
            }
        } else {
            /* Other error - don't retry */
#ifdef ENABLE_LOGGING
            console_puts_serial("[ERROR] Failed to send echoed packet, error: ");
#endif
            /* Print error code */
            char err_buf[16];
            memset(err_buf, 0, sizeof(err_buf));
            int err_val = -ret;
            uint32_t err_n = err_val;
            int err_i = 0;
            if (err_n == 0) {
                err_buf[err_i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (err_n > 0) {
                    tmp[j++] = '0' + (err_n % 10);
                    err_n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    err_buf[err_i++] = tmp[k];
                }
            }
            err_buf[err_i] = '\0';
#ifdef ENABLE_LOGGING
            console_puts_serial(err_buf);
            console_puts_serial("\n");
#endif
            uk_netbuf_free(echo_pkt);
            return 0;
        }
    } else {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Network device is NULL\n");
#endif
        uk_netbuf_free(echo_pkt);
    }
    return 0; /* Packet not sent */
}

/* Echo a TCP packet - returns 1 if packet was sent, 0 otherwise */
static int echo_tcp_packet(struct uk_netbuf *pkt) {
    struct eth_hdr *eth;
    struct ip_hdr *ip;
    struct tcp_hdr *tcp;
    int eth_len = sizeof(struct eth_hdr);
    int ip_len, tcp_len, tcp_hdr_len, payload_len;
    uint8_t tmp_mac[6];
    uint32_t tmp_ip;
    uint16_t tmp_port;
    uint32_t n;
    int i;
    char len_buf[16];
    char hex_buf[8];
    char buf[32];
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Processing TCP packet, len=");
#endif
    memset(len_buf, 0, sizeof(len_buf));
    n = pkt->len;
    i = 0;
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial("\n");
#endif
    
    if (pkt->len < eth_len + sizeof(struct ip_hdr)) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] TCP packet too short for IP header\n");
#endif
        return 0;
    }
    
    eth = (struct eth_hdr *)pkt->data;
    
    /* Check if it's an IP packet */
    uint16_t eth_type = ntohs(eth->type);
    if (eth_type != ETH_TYPE_IP) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] TCP packet: not an IP packet\n");
#endif
        return 0;
    }
    
    ip = (struct ip_hdr *)(pkt->data + eth_len);
    
    /* Check if it's TCP */
    if (ip->protocol != IP_PROTO_TCP) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] TCP packet: not TCP protocol\n");
#endif
        return 0;
    }
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] TCP packet: confirmed TCP protocol\n");
#endif
    
    ip_len = (ip->version_ihl & 0x0F) * 4;
    if (pkt->len < eth_len + ip_len + sizeof(struct tcp_hdr)) {
        return 0;
    }
    
    tcp = (struct tcp_hdr *)(pkt->data + eth_len + ip_len);
    
    uint16_t dst_port = ntohs(tcp->dst_port);
    uint16_t src_port = ntohs(tcp->src_port);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] TCP packet: dst_port=");
#endif
    n = dst_port;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial(", src_port=");
#endif
    n = src_port;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial("\n");
#endif
    
    /* Check if it's for echo port */
    if (dst_port != ECHO_PORT) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] TCP packet: not for echo port, ignoring\n");
#endif
        return 0;
    }
    
    tcp_hdr_len = ((tcp->data_offset >> 4) & 0x0F) * 4;
    if (tcp_hdr_len < sizeof(struct tcp_hdr)) {
        tcp_hdr_len = sizeof(struct tcp_hdr);
    }
    
    /* Calculate payload length */
    payload_len = ntohs(ip->total_len) - ip_len - tcp_hdr_len;
    if (payload_len < 0) {
        payload_len = 0;
    }
    
    uint32_t seq_num = ntohl(tcp->seq_num);
    uint32_t ack_num = ntohl(tcp->ack_num);
    uint8_t flags = tcp->flags;
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] TCP packet: flags=0x");
#endif
    n = flags;
    i = 0;
    memset(hex_buf, 0, sizeof(hex_buf));
    if (n == 0) {
        hex_buf[i++] = '0';
    } else {
        char tmp[8];
        int j = 0;
        while (n > 0) {
            uint8_t digit = n & 0xF;
            tmp[j++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
            n >>= 4;
        }
        for (int k = j - 1; k >= 0; k--) {
            hex_buf[i++] = tmp[k];
        }
    }
    hex_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(hex_buf);
    console_puts_serial(", seq=");
    console_puts_serial("X"); /* Simplified - skip printing full 32-bit numbers */
    console_puts_serial(", ack=");
    console_puts_serial("X");
    console_puts_serial(", payload_len=");
#endif
    n = payload_len;
    i = 0;
    memset(len_buf, 0, sizeof(len_buf));
    if (n == 0) {
        len_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            len_buf[i++] = tmp[k];
        }
    }
    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(len_buf);
    console_puts_serial("\n");
    
    packet_count++;
    console_puts_serial("[INFO] Echoed TCP packet #");
#endif
    memset(buf, 0, sizeof(buf));
    n = packet_count;
    i = 0;
    if (n == 0) {
        buf[i++] = '0';
    } else {
        char tmp[32];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            buf[i++] = tmp[k];
        }
    }
    buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(buf);
    console_puts_serial(" (");
#endif
    n = payload_len;
    i = 0;
    memset(buf, 0, sizeof(buf));
    if (n == 0) {
        buf[i++] = '0';
    } else {
        char tmp[32];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            buf[i++] = tmp[k];
        }
    }
    buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(buf);
    console_puts_serial(" bytes)\n");
#endif
    
    /* Set MAC addresses for echo */
    /* Get our MAC address to use as source */
    const struct uk_hwaddr *hwaddr = uk_netdev_hwaddr_get(netdev);
    if (!hwaddr) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Could not get our MAC address\n");
#endif
        return 0;
    }
    /* Set destination MAC to the source MAC from incoming packet */
    memcpy(tmp_mac, eth->src, 6);
    memcpy(eth->dst, tmp_mac, 6);
    /* Set source MAC to our MAC address */
    memcpy(eth->src, hwaddr->addr_bytes, 6);
    
    /* Set IP addresses for echo */
    /* For the echo response, we need to:
     * - Destination IP: source IP from incoming packet (where to send the echo)
     * - Source IP: our actual guest IP (GUEST_IP_HOST = 192.168.100.2 for TAP)
     * 
     * IMPORTANT: For TAP networking, we MUST always use GUEST_IP_HOST (192.168.100.2)
     * as our source IP. The host expects replies from this IP address, and using
     * any other IP will cause packets to be dropped or not match ARP entries.
     */
    uint32_t src_ip_incoming = ip->src_addr;  /* Where the packet came from - where to echo to */
    uint32_t dst_ip_incoming = ip->dst_addr;  /* Where the packet was sent to */
    uint32_t dst_ip_host = ntohl(dst_ip_incoming);
    uint32_t guest_ip_network = htonl(GUEST_IP_HOST);  /* Our guest IP in network byte order */
    
    /* Set destination IP to source IP from incoming packet (where to send the echo) */
    ip->dst_addr = src_ip_incoming;
    
    /* Set source IP - ALWAYS use GUEST_IP_HOST for TAP networking, or guest IP for user-mode */
    if (dst_ip_host == 0x7f000001) {  /* 127.0.0.1 - user-mode networking */
        /* With user-mode networking, if packet was sent to 127.0.0.1, the guest IP is typically 10.0.2.15.
         * Use this as our source IP. QEMU should forward the echo back to the host correctly. */
        ip->src_addr = htonl(0x0a00020f);  /* 10.0.2.15 - typical guest IP for user-mode networking */
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Incoming TCP packet had dst=127.0.0.1 (user-mode networking), using 10.0.2.15 as source IP\n");
#endif
    } else if (dst_ip_host == GUEST_IP_HOST) {
        /* TAP networking: incoming packet was sent to our guest IP (192.168.100.2)
         * Always use GUEST_IP_HOST as source IP for echo replies */
        ip->src_addr = guest_ip_network;
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Incoming TCP packet for TAP networking, using GUEST_IP_HOST as source IP\n");
#endif
    } else {
        /* Unexpected: packet not for us. Use GUEST_IP_HOST as fallback for TAP networking. */
        ip->src_addr = guest_ip_network;
#ifdef ENABLE_LOGGING
        console_puts_serial("[WARNING] Unexpected TCP destination IP, using GUEST_IP_HOST as source IP\n");
#endif
    }
    
    /* Recalculate IP checksum */
    ip->checksum = 0;
    ip->checksum = ip_checksum(ip, ip_len);
    
    /* Swap TCP ports */
    tmp_port = tcp->dst_port;
    tcp->dst_port = tcp->src_port;
    tcp->src_port = tmp_port;
    
    /* Handle TCP flags and sequence numbers */
    if (flags & TCP_FLAG_SYN) {
        /* SYN packet - respond with SYN-ACK */
        tcp->flags = TCP_FLAG_SYN | TCP_FLAG_ACK;
        tcp->ack_num = htonl(seq_num + 1);
        tcp->seq_num = htonl(1); /* Simple initial sequence number */
        payload_len = 0; /* No payload in SYN-ACK */
    } else if (flags & TCP_FLAG_FIN) {
        /* FIN packet - respond with FIN-ACK */
        tcp->flags = TCP_FLAG_FIN | TCP_FLAG_ACK;
        tcp->ack_num = htonl(seq_num + 1);
        /* Use ack_num as our seq_num for FIN response */
        tcp->seq_num = htonl(ack_num);
        payload_len = 0;
    } else if (flags & TCP_FLAG_ACK && payload_len > 0) {
        /* Data packet - echo data back with ACK */
        tcp->flags = TCP_FLAG_ACK | TCP_FLAG_PSH;
        tcp->ack_num = htonl(seq_num + payload_len);
        /* Use ack_num from received packet as our seq_num for echo */
        /* This is simplified - proper TCP would track connection state */
        tcp->seq_num = htonl(ack_num);
    } else if (flags & TCP_FLAG_ACK) {
        /* ACK only - just acknowledge */
        tcp->flags = TCP_FLAG_ACK;
        tcp->ack_num = htonl(seq_num);
        tcp->seq_num = htonl(ack_num);
    } else {
        /* Unknown flag combination, just ACK */
        tcp->flags = TCP_FLAG_ACK;
        tcp->ack_num = htonl(seq_num + payload_len);
        tcp->seq_num = htonl(ack_num);
    }
    
    /* Update TCP header length (data_offset field) */
    tcp->data_offset = (tcp_hdr_len / 4) << 4;
    
    /* Update IP total length */
    tcp_len = tcp_hdr_len + payload_len;
    ip->total_len = htons(ip_len + tcp_len);
    
    /* Recalculate IP checksum after length change */
    ip->checksum = 0;
    ip->checksum = ip_checksum(ip, ip_len);
    
    /* Calculate TCP checksum (pseudo-header + TCP header + data) */
    uint32_t tcp_checksum = 0;
    
    /* Pseudo-header: src IP + dst IP + protocol + TCP length (all as 16-bit values) */
    uint32_t src_ip = ntohl(ip->src_addr);
    uint32_t dst_ip = ntohl(ip->dst_addr);
    tcp_checksum += (src_ip >> 16) + (src_ip & 0xFFFF);
    tcp_checksum += (dst_ip >> 16) + (dst_ip & 0xFFFF);
    tcp_checksum += IP_PROTO_TCP;
    tcp_checksum += tcp_len;
    
    /* TCP header + data (already in network byte order) */
    uint16_t *tcp_data = (uint16_t *)tcp;
    int tcp_words = (tcp_hdr_len + payload_len + 1) / 2;  /* +1 to round up */
    for (int i = 0; i < tcp_words; i++) {
        if (i == 8) continue;  /* Skip checksum field itself */
        tcp_checksum += ntohs(tcp_data[i]);
    }
    
    /* Handle odd byte */
    if ((tcp_hdr_len + payload_len) % 2 == 1) {
        uint8_t *last_byte = (uint8_t *)tcp + tcp_hdr_len + payload_len - 1;
        tcp_checksum += (*last_byte << 8);
    }
    
    /* Fold carries */
    while (tcp_checksum >> 16) {
        tcp_checksum = (tcp_checksum & 0xFFFF) + (tcp_checksum >> 16);
    }
    
    /* One's complement */
    tcp->checksum = htons(~tcp_checksum);
    
    /* When we received this packet, the driver moved pkt->data forward to remove the virtio header */
    /* For transmission, we need to prepend space for the virtio header using uk_netbuf_header */
    /* Use POSITIVE value to prepend (move data pointer backward) */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Prepending virtio header space for TCP echo transmission\n");
#endif
    if (uk_netbuf_header(pkt, 16) != 1) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to prepend virtio header space for TCP echo\n");
#endif
        return 0;
    }
    
    /* Send the echoed packet */
    if (netdev) {
        /* Retry logic for TX queue full (-EAGAIN) */
        /* Callback-based TX - no delays */
        int ret = uk_netdev_tx_one(netdev, 0, pkt);
        
        if (ret >= 0) {
            /* Success - packet sent */
            return 1; /* Packet sent, driver takes ownership */
        }
        
        /* Check if it's a queue full error - queue for callback */
        if (ret == -EAGAIN) {
            /* TX queue is full - add to pending queue */
            if (pending_tx_count < MAX_PENDING_PACKETS) {
                pending_tx_packets[pending_tx_count++] = pkt;
#ifdef ENABLE_LOGGING
                console_puts_serial("[INFO] TX queue full, TCP packet queued (callback-based)\n");
#endif
                return 1; /* Packet queued, will be sent via callback */
            } else {
                /* Queue full - drop packet */
#ifdef ENABLE_LOGGING
                console_puts_serial("[WARNING] TX queue and pending queue full, dropping TCP packet\n");
#endif
                return 0;
            }
        } else {
            /* Other error - don't retry */
#ifdef ENABLE_LOGGING
            console_puts_serial("[ERROR] Failed to send TCP echoed packet, error: ");
#endif
            char err_buf[16];
            memset(err_buf, 0, sizeof(err_buf));
            int err_val = -ret;
            uint32_t err_n = err_val;
            int err_i = 0;
            if (err_n == 0) {
                err_buf[err_i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (err_n > 0) {
                    tmp[j++] = '0' + (err_n % 10);
                    err_n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    err_buf[err_i++] = tmp[k];
                }
            }
            err_buf[err_i] = '\0';
#ifdef ENABLE_LOGGING
            console_puts_serial(err_buf);
            console_puts_serial("\n");
#endif
            return 0;
        }
    }
    return 0;
}

void app_main(void) {
    struct uk_netdev_info dev_info;
    struct uk_netdev_conf dev_conf;
    struct uk_netdev_rxqueue_conf rx_conf;
    struct uk_netdev_txqueue_conf tx_conf;
    struct uk_netbuf *pkt;
    int ret;
    int i;
    
#ifdef ENABLE_LOGGING
    console_puts_serial("\n");
    console_puts_serial("========================================\n");
    console_puts_serial("MiniKraft UDP/TCP Echo Server\n");
    console_puts_serial("========================================\n\n");
#endif
    
    /* Find network device */
    if (uk_netdev_count() == 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("ERROR: No network devices found\n");
#endif
        return;
    }
    
    netdev = uk_netdev_get(0);
    if (!netdev) {
#ifdef ENABLE_LOGGING
        console_puts_serial("ERROR: Failed to get network device\n");
#endif
        return;
    }
    
#ifdef ENABLE_LOGGING
    console_puts_serial("Found network device: ");
    console_puts_serial(uk_netdev_drv_name_get(netdev));
    console_puts_serial("\n");
#endif
    
    /* Probe the device first */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Probing network device...\n");
#endif
    ret = uk_netdev_probe(netdev);
    if (ret != 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to probe network device, ret=");
#endif
        char err_buf[16];
        memset(err_buf, 0, sizeof(err_buf));
        int err_val = ret;
        uint32_t err_n = (err_val < 0) ? -err_val : err_val;
        int err_i = 0;
        if (err_n == 0) {
            err_buf[err_i++] = '0';
        } else {
            char tmp[16];
            int j = 0;
            while (err_n > 0) {
                tmp[j++] = '0' + (err_n % 10);
                err_n /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                err_buf[err_i++] = tmp[k];
            }
        }
        err_buf[err_i] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(err_buf);
        console_puts_serial("\n");
#endif
        return;
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Network device probed successfully\n");
#endif
    
    /* Get device info */
    uk_netdev_info_get(netdev, &dev_info);
    
    /* Configure device */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Configuring network device (1 RX queue, 1 TX queue)...\n");
#endif
    memset(&dev_conf, 0, sizeof(dev_conf));
    dev_conf.nb_rx_queues = 1;
    dev_conf.nb_tx_queues = 1;
    
    ret = uk_netdev_configure(netdev, &dev_conf);
    if (ret != 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to configure network device, ret=");
#endif
        char err_buf[16];
        memset(err_buf, 0, sizeof(err_buf));
        int err_val = ret;
        uint32_t err_n = (err_val < 0) ? -err_val : err_val;
        int err_i = 0;
        if (err_n == 0) {
            err_buf[err_i++] = '0';
        } else {
            char tmp[16];
            int j = 0;
            while (err_n > 0) {
                tmp[j++] = '0' + (err_n % 10);
                err_n /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                err_buf[err_i++] = tmp[k];
            }
        }
        err_buf[err_i] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(err_buf);
        console_puts_serial("\n");
#endif
        return;
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Network device configured successfully\n");
#endif
    
    /* Configure RX queue */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Configuring RX queue 0 (128 descriptors)...\n");
#endif
    memset(&rx_conf, 0, sizeof(rx_conf));
    rx_conf.a = dummy_allocator; /* Allocator required (not actually used, code uses kmalloc) */
    rx_conf.alloc_rxpkts = alloc_rx_packets;
    rx_conf.alloc_rxpkts_argp = NULL;
    rx_conf.callback = NULL;
    rx_conf.callback_cookie = NULL;
    
    ret = uk_netdev_rxq_configure(netdev, 0, 128, &rx_conf);
    if (ret != 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to configure RX queue, ret=");
#endif
        char err_buf[16];
        memset(err_buf, 0, sizeof(err_buf));
        int err_val = ret;
        uint32_t err_n = (err_val < 0) ? -err_val : err_val;
        int err_i = 0;
        if (err_n == 0) {
            err_buf[err_i++] = '0';
        } else {
            char tmp[16];
            int j = 0;
            while (err_n > 0) {
                tmp[j++] = '0' + (err_n % 10);
                err_n /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                err_buf[err_i++] = tmp[k];
            }
        }
        err_buf[err_i] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(err_buf);
        console_puts_serial("\n");
#endif
        return;
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] RX queue configured successfully\n");
#endif
    
    /* Configure TX queue */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Configuring TX queue 0 (128 descriptors)...\n");
#endif
    memset(&tx_conf, 0, sizeof(tx_conf));
    tx_conf.a = dummy_allocator; /* Allocator required (not actually used, code uses kmalloc) */
    
    ret = uk_netdev_txq_configure(netdev, 0, 128, &tx_conf);
    if (ret != 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to configure TX queue, ret=");
#endif
        char err_buf[16];
        memset(err_buf, 0, sizeof(err_buf));
        int err_val = ret;
        uint32_t err_n = (err_val < 0) ? -err_val : err_val;
        int err_i = 0;
        if (err_n == 0) {
            err_buf[err_i++] = '0';
        } else {
            char tmp[16];
            int j = 0;
            while (err_n > 0) {
                tmp[j++] = '0' + (err_n % 10);
                err_n /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                err_buf[err_i++] = tmp[k];
            }
        }
        err_buf[err_i] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(err_buf);
        console_puts_serial("\n");
#endif
        return;
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] TX queue configured successfully\n");
#endif
    
    /* Register TX space available callback */
    uk_netdev_txq_register_callback(netdev, 0, tx_space_available_callback, NULL);
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] TX callback registered (callback-based, no delays)\n");
#endif
    
    /* Start device */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Starting network device...\n");
#endif
    ret = uk_netdev_start(netdev);
    if (ret != 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] Failed to start network device, ret=");
#endif
        char err_buf[16];
        memset(err_buf, 0, sizeof(err_buf));
        int err_val = ret;
        uint32_t err_n = (err_val < 0) ? -err_val : err_val;
        int err_i = 0;
        if (err_n == 0) {
            err_buf[err_i++] = '0';
        } else {
            char tmp[16];
            int j = 0;
            while (err_n > 0) {
                tmp[j++] = '0' + (err_n % 10);
                err_n /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                err_buf[err_i++] = tmp[k];
            }
        }
        err_buf[err_i] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(err_buf);
        console_puts_serial("\n");
#endif
        return;
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Network device started successfully\n");
#endif
    
    /* Enable RX interrupts so we get notified when packets arrive */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Enabling RX interrupts...\n");
#endif
    ret = uk_netdev_rxq_intr_enable(netdev, 0);  /* queue_id is 0, not a pointer */
    if (ret != 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[WARNING] Failed to enable RX interrupts, will use polling only\n");
#endif
    } else {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] RX interrupts enabled successfully\n");
#endif
    }
    
    /* Verify device state */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Network interface is UP and ready\n");
    console_puts_serial("[INFO] Network configuration:\n");
    console_puts_serial("[INFO]   Guest IP: 192.168.100.2 (GUEST_IP_HOST)\n");
    console_puts_serial("[INFO]   Network: 192.168.100.0/24\n");
    console_puts_serial("[INFO]   Echo server port: ");
#endif
    char port_str[16];
    memset(port_str, 0, sizeof(port_str));
    uint32_t port_val = ECHO_PORT;
    int port_pos = 0;
    if (port_val == 0) {
        port_str[port_pos++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (port_val > 0) {
            tmp[j++] = '0' + (port_val % 10);
            port_val /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            port_str[port_pos++] = tmp[k];
        }
    }
    port_str[port_pos] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(port_str);
    console_puts_serial("\n");
    console_puts_serial("[INFO]   Interface state: UP\n");
    console_puts_serial("[INFO]   Ready to receive ARP requests for 192.168.100.2\n");
    console_puts_serial("[INFO]   Ready to receive UDP/TCP packets on port ");
    console_puts_serial(port_str);
    console_puts_serial("\n");
    
    /* Device is ready immediately after start - no delay needed (callback-based) */
    console_puts_serial("[DEBUG] Network device is ready (callback-based, no delays)\n");
#endif
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Device should now be ready for packet processing\n");
#endif
    
    /* Note: The virtio-net driver requires interrupts to be disabled when calling rx_one.
     * The driver manages interrupts internally - it will disable them during polling
     * and re-enable them when appropriate. We use pure polling approach here.
     */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Using polling approach (interrupts managed by driver)\n");
#endif
    
    /* Get MAC address */
    const struct uk_hwaddr *hwaddr = uk_netdev_hwaddr_get(netdev);
    if (hwaddr) {
#ifdef ENABLE_LOGGING
        console_puts_serial("MAC address: ");
#endif
        char mac_buf[32];
        for (i = 0; i < 6; i++) {
            uint8_t b = hwaddr->addr_bytes[i];
            uint8_t high = (b >> 4) & 0x0F;
            uint8_t low = b & 0x0F;
            mac_buf[i * 3] = (high < 10) ? ('0' + high) : ('a' + high - 10);
            mac_buf[i * 3 + 1] = (low < 10) ? ('0' + low) : ('a' + low - 10);
            if (i < 5) mac_buf[i * 3 + 2] = ':';
        }
        mac_buf[17] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(mac_buf);
        console_puts_serial("\n");
        console_puts_serial("[INFO] IMPORTANT: QEMU/TAP will only forward packets to this MAC address\n");
        console_puts_serial("[INFO] ARP requests (broadcast) should work, but unicast UDP requires matching MAC\n");
#endif
    }
    
    /* Get MTU */
    uint16_t mtu = uk_netdev_mtu_get(netdev);
#ifdef ENABLE_LOGGING
    console_puts_serial("MTU: ");
#endif
    char mtu_buf[16];
    memset(mtu_buf, 0, sizeof(mtu_buf));
    uint32_t n = mtu;
    i = 0;
    if (n == 0) {
        mtu_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            mtu_buf[i++] = tmp[k];
        }
    }
    mtu_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(mtu_buf);
    console_puts_serial("\n");
    
    console_puts_serial("\nUDP/TCP Echo Server running on port ");
#endif
    char port_buf[16];
    memset(port_buf, 0, sizeof(port_buf));
    n = ECHO_PORT;
    i = 0;
    if (n == 0) {
        port_buf[i++] = '0';
    } else {
        char tmp[16];
        int j = 0;
        while (n > 0) {
            tmp[j++] = '0' + (n % 10);
            n /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            port_buf[i++] = tmp[k];
        }
    }
    port_buf[i] = '\0';
#ifdef ENABLE_LOGGING
    console_puts_serial(port_buf);
    console_puts_serial("\n");
    console_puts_serial("[INFO] Waiting for UDP and TCP packets...\n");
    console_puts_serial("[INFO] Note: With QEMU user-mode networking, external packets may not reach the guest.\n");
    console_puts_serial("[INFO] The echo server is ready and will process any packets it receives.\n");
    console_puts_serial("[INFO] Debug output enabled - all packet processing will be logged.\n\n");
#endif
    
    /* Verify RX queue is configured */
    if (!netdev->_rx_queue[0]) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[ERROR] RX queue 0 not configured!\n");
#endif
        return;
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] RX queue 0 is configured and ready\n");
#endif
    
    /* Get RX queue info for debugging */
    {
        struct uk_netdev_queue_info rxq_info;
        int rxq_ret = uk_netdev_rxq_info_get(netdev, 0, &rxq_info);
        if (rxq_ret == 0) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[DEBUG] RX queue info: ");
            console_puts_serial("nb_min=");
#endif
            char info_buf[16];
            memset(info_buf, 0, sizeof(info_buf));
            n = rxq_info.nb_min;
            i = 0;
            if (n == 0) {
                info_buf[i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (n > 0) {
                    tmp[j++] = '0' + (n % 10);
                    n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    info_buf[i++] = tmp[k];
                }
            }
            info_buf[i] = '\0';
#ifdef ENABLE_LOGGING
            console_puts_serial(info_buf);
            console_puts_serial(", nb_max=");
#endif
            memset(info_buf, 0, sizeof(info_buf));
            n = rxq_info.nb_max;
            i = 0;
            if (n == 0) {
                info_buf[i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (n > 0) {
                    tmp[j++] = '0' + (n % 10);
                    n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    info_buf[i++] = tmp[k];
                }
            }
            info_buf[i] = '\0';
#ifdef ENABLE_LOGGING
            console_puts_serial(info_buf);
            console_puts_serial("\n");
#endif
        } else {
#ifdef ENABLE_LOGGING
            console_puts_serial("[WARNING] Could not get RX queue info\n");
#endif
        }
    }
    
    /* Test: Try to receive immediately to see if driver is working */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Testing network device receive function...\n");
    console_puts_serial("[DEBUG] About to call uk_netdev_rx_one for test...\n");
#endif
    {
        struct uk_netbuf *test_pkt = NULL;
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] Calling uk_netdev_rx_one now...\n");
#endif
        int test_ret = uk_netdev_rx_one(netdev, 0, &test_pkt);
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] uk_netdev_rx_one returned, processing result...\n");
#endif
        if (test_ret == 0 && test_pkt) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[DEBUG] WARNING: Received packet during initialization!\n");
#endif
            uk_netbuf_free(test_pkt);
        } else if (test_ret == -EAGAIN) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[DEBUG] Receive function working (no packets yet, expected)\n");
#endif
        } else {
#ifdef ENABLE_LOGGING
            console_puts_serial("[DEBUG] Receive function returned: ");
#endif
            char ret_buf[16];
            memset(ret_buf, 0, sizeof(ret_buf));
            int ret_val = test_ret;
            uint32_t ret_n = (ret_val < 0) ? -ret_val : ret_val;
            int ret_i = 0;
            if (ret_n == 0) {
                ret_buf[ret_i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (ret_n > 0) {
                    tmp[j++] = '0' + (ret_n % 10);
                    ret_n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    ret_buf[ret_i++] = tmp[k];
                }
            }
            ret_buf[ret_i] = '\0';
#ifdef ENABLE_LOGGING
            console_puts_serial(ret_buf);
            console_puts_serial("\n");
#endif
        }
    }
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Test receive completed, continuing initialization...\n");
#endif
    
    /* Send gratuitous ARP to announce our IP/MAC mapping to the network */
    /* This ensures the host knows our MAC address before sending packets */
    /* CRITICAL: Ensure RX buffers are available before sending packets */
    /* QEMU will NOT forward packets if there are no RX buffers in the virtqueue */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Ensuring RX buffers are available for QEMU...\n");
#endif
    /* Trigger buffer allocation by attempting to receive (this refills buffers) */
    /* No delay needed - buffers are allocated synchronously by the driver */
    for (int buf_check = 0; buf_check < 10; buf_check++) {
        struct uk_netbuf *dummy_pkt = NULL;
#ifdef ENABLE_LOGGING
        if (buf_check == 0 || buf_check == 9) {
            console_puts_serial("[DEBUG] Buffer check iteration ");
            char buf_num[16];
            memset(buf_num, 0, sizeof(buf_num));
            uint32_t n = buf_check;
            int i = 0;
            if (n == 0) {
                buf_num[i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (n > 0) {
                    tmp[j++] = '0' + (n % 10);
                    n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    buf_num[i++] = tmp[k];
                }
            }
            buf_num[i] = '\0';
            console_puts_serial(buf_num);
            console_puts_serial("\n");
        }
#endif
        int dummy_ret = uk_netdev_rx_one(netdev, 0, &dummy_pkt);
        if (dummy_pkt) {
            /* Got a packet (unlikely during init), free it */
            uk_netbuf_free(dummy_pkt);
        }
        /* This call should trigger buffer refill if needed - no delay needed */
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] RX buffer check complete - buffers should be available for QEMU (callback-based)\n");
#endif
    /* Force a notification to QEMU to ensure it knows buffers are available */
    /* This is done by calling rx_one one more time, which will trigger buffer refill and notification */
    {
        struct uk_netbuf *final_pkt = NULL;
        int final_ret = uk_netdev_rx_one(netdev, 0, &final_pkt);
        if (final_pkt) {
            uk_netbuf_free(final_pkt);
        }
        /* This should have triggered virtqueue_host_notify if buffers were refilled */
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Final notification sent to QEMU - RX buffers are ready\n");
#endif
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Sending gratuitous ARP to announce 192.168.100.2...\n");
#endif
    for (int garp_i = 0; garp_i < 3; garp_i++) {
        send_gratuitous_arp();
        /* Process pending packets to ensure they're sent before queueing more */
        process_pending_tx_packets();
        /* Small delay to allow processing - but use callback-based approach */
        /* Process pending packets a few times to drain the queue */
        for (int drain = 0; drain < 10; drain++) {
            process_pending_tx_packets();
            if (pending_tx_count == 0) {
                break;  /* Queue drained */
            }
        }
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Gratuitous ARP packets sent (callback-based)\n");
#endif
    
    /* Send multiple packets to the host to ensure virtio-net connection is established */
    /* QEMU's virtio-net may need the guest to send packets before it will forward packets TO the guest */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Sending multiple initialization packets to host (192.168.100.1)...\n");
#endif
    for (int init_i = 0; init_i < 5; init_i++) {
        send_init_packet_to_host();
        /* Process pending packets to ensure they're sent before queueing more */
        process_pending_tx_packets();
        /* Small delay to allow processing - but use callback-based approach */
        /* Process pending packets a few times to drain the queue */
        for (int drain = 0; drain < 10; drain++) {
            process_pending_tx_packets();
            if (pending_tx_count == 0) {
                break;  /* Queue drained */
            }
        }
    }
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Initialization packets sent (callback-based)\n");
#endif
    
    /* Wait for all pending packets to be sent before declaring ready */
    /* This ensures the TX queue is not full when the test client starts */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Waiting for all initialization packets to be sent...\n");
#endif
    int drain_iterations = 0;
    const int max_drain_iterations = 500;  /* Allow enough iterations for completions */
    while (pending_tx_count > 0 && drain_iterations < max_drain_iterations) {
        /* Process pending packets aggressively - this checks for TX completions */
        for (int inner_retry = 0; inner_retry < 3 && pending_tx_count > 0; inner_retry++) {
            int prev_count = pending_tx_count;
            process_pending_tx_packets();
            
            /* If callback was triggered, process again immediately */
            if (tx_space_available) {
                tx_space_available = 0;
                process_pending_tx_packets();
            }
            
            /* If progress was made, continue */
            if (pending_tx_count < prev_count) {
                inner_retry = 0;  /* Reset retry counter on progress */
            }
        }
        
        drain_iterations++;
        
        /* Small delay to allow hardware to process - minimal but necessary */
        /* This gives QEMU time to process packets and create completions */
        /* We're actively processing, but hardware still needs time */
        if (pending_tx_count > 0) {
            volatile int process_delay = 1000;  /* Small delay for hardware processing */
            while (process_delay-- > 0);
        }
    }
    if (pending_tx_count == 0) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] All initialization packets sent successfully\n");
#endif
    } else {
#ifdef ENABLE_LOGGING
        console_puts_serial("[DEBUG] WARNING: Some initialization packets still pending (");
#endif
        char count_buf[16];
        memset(count_buf, 0, sizeof(count_buf));
        uint32_t n = pending_tx_count;
        int i = 0;
        if (n == 0) {
            count_buf[i++] = '0';
        } else {
            char tmp[16];
            int j = 0;
            while (n > 0) {
                tmp[j++] = '0' + (n % 10);
                n /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                count_buf[i++] = tmp[k];
            }
        }
        count_buf[i] = '\0';
#ifdef ENABLE_LOGGING
        console_puts_serial(count_buf);
        console_puts_serial(" packets)\n");
#endif
    }
    
    /* No delay needed - QEMU will process asynchronously, packets will arrive via interrupts */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Using callback-based approach - no delays, waiting for interrupts\n");
#endif
    
    /* Check RX buffers once - they should already be allocated by the driver */
    /* The driver allocates buffers during rxq_configure, so no need to poll */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] RX buffers should already be allocated by driver during configuration\n");
#endif
    
    /* Register network interrupt handler - but delay it to avoid interrupt storm */
    /* First, start the main loop, then register interrupts */
#ifdef ENABLE_LOGGING
    console_puts_serial("[DEBUG] Skipping interrupt registration for now - will use polling\n");
    console_puts_serial("[DEBUG] Interrupts can be registered later if needed\n");
#endif
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[INFO] Entering hybrid interrupt/polling receive loop\n");
    console_puts_serial("[INFO] Network device ready, using interrupts with polling fallback...\n");
    console_puts_serial("[INFO] Network testing:\n");
    console_puts_serial("[INFO]   UDP/TCP: User-mode networking is unreliable for packet forwarding\n");
    console_puts_serial("[INFO]   Recommended: Use TAP networking for reliable testing\n");
    console_puts_serial("[INFO]   TAP: send to 192.168.100.2:8080 (requires --network tap)\n");
    console_puts_serial("[INFO] Ready to receive packets - polling every loop iteration\n");
    console_puts_serial("[INFO] Will respond to ARP requests for 192.168.100.2\n");
    console_puts_serial("[INFO] Network stack fully initialized and ready\n");
    console_puts_serial("[INFO] Starting main receive loop NOW...\n");
    console_puts_serial("[INFO] If you see this message, the loop should be running\n");
    console_puts_serial("[READY] Network echo server is ready to receive packets\n");
#endif
    
    uint32_t poll_count = 0;
    uint32_t interrupt_count = 0;
    uint32_t loop_iterations = 0;
    
    /* Main loop - receive and echo packets */
#ifdef ENABLE_LOGGING
    console_puts_serial("[LOOP] ========================================\n");
    console_puts_serial("[LOOP] ABOUT TO ENTER MAIN WHILE(1) LOOP\n");
    console_puts_serial("[LOOP] ========================================\n");
    console_puts_serial("[LOOP] Entering main while(1) loop...\n");
    console_puts_serial("[LOOP] If you see this, the loop should start immediately\n");
#endif
    while (1) {
#ifdef ENABLE_LOGGING
        /* Log immediately on first iteration to confirm loop started */
        if (loop_iterations == 0) {
            console_puts_serial("[LOOP] *** LOOP BODY ENTERED - FIRST TIME ***\n");
        }
#endif
        loop_iterations++;
        int packet_processed = 0;
        
        /* ALWAYS log first iteration to verify loop is running */
        if (loop_iterations == 1) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[LOOP] ========================================\n");
            console_puts_serial("[LOOP] MAIN LOOP STARTED - FIRST ITERATION\n");
            console_puts_serial("[LOOP] ========================================\n");
            console_puts_serial("[LOOP] First iteration - loop is running!\n");
            console_puts_serial("[TEST] IMMEDIATELY attempting to send test packet on first iteration...\n");
#endif
            
            /* Send test packet immediately on first iteration */
            if (netdev) {
                const struct uk_hwaddr *hwaddr = uk_netdev_hwaddr_get(netdev);
                if (hwaddr) {
                    struct uk_netbuf *test_pkt;
                    int eth_len = sizeof(struct eth_hdr);
                    int ip_len = sizeof(struct ip_hdr);
                    int udp_len = sizeof(struct udp_hdr);
                    int payload_len = 10;
                    int total_len = eth_len + ip_len + udp_len + payload_len;
                    uint8_t broadcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
                    
                    test_pkt = uk_netbuf_alloc(total_len + 16);
                    if (test_pkt) {
                        test_pkt->data = (char *)test_pkt->data + 16;
                        test_pkt->len = total_len;
                        
                        struct eth_hdr *eth = (struct eth_hdr *)test_pkt->data;
                        memcpy(eth->dst, broadcast_mac, 6);
                        memcpy(eth->src, hwaddr->addr_bytes, 6);
                        eth->type = htons(ETH_TYPE_IP);
                        
                        struct ip_hdr *ip = (struct ip_hdr *)(test_pkt->data + eth_len);
                        ip->version_ihl = 0x45;
                        ip->tos = 0;
                        ip->total_len = htons(ip_len + udp_len + payload_len);
                        ip->id = htons(0);
                        ip->frag_off = 0;
                        ip->ttl = 64;
                        ip->protocol = IP_PROTO_UDP;
                        ip->checksum = 0;
                        ip->src_addr = htonl(GUEST_IP_HOST);
                        ip->dst_addr = htonl(0xC0A864FF);
                        
                        struct udp_hdr *udp = (struct udp_hdr *)(test_pkt->data + eth_len + ip_len);
                        udp->src_port = htons(8080);
                        udp->dst_port = htons(8080);
                        udp->len = htons(udp_len + payload_len);
                        udp->checksum = 0;
                        
                        char *payload = (char *)(test_pkt->data + eth_len + ip_len + udp_len);
                        memcpy(payload, "TESTPACKET", payload_len);
                        
                        int ret = uk_netdev_tx_one(netdev, 0, test_pkt);
                        if (ret < 0) {
#ifdef ENABLE_LOGGING
                            console_puts_serial("[TEST] FAILED to send test packet on first iteration, ret=");
#endif
                            char ret_buf[16];
                            memset(ret_buf, 0, sizeof(ret_buf));
                            int ret_val = -ret;
                            uint32_t ret_n = ret_val;
                            int ret_i = 0;
                            if (ret_n == 0) {
                                ret_buf[ret_i++] = '0';
                            } else {
                                char tmp[16];
                                int j = 0;
                                while (ret_n > 0) {
                                    tmp[j++] = '0' + (ret_n % 10);
                                    ret_n /= 10;
                                }
                                for (int k = j - 1; k >= 0; k--) {
                                    ret_buf[ret_i++] = tmp[k];
                                }
                            }
                            ret_buf[ret_i] = '\0';
#ifdef ENABLE_LOGGING
                            console_puts_serial(ret_buf);
                            console_puts_serial("\n");
#endif
                            uk_netbuf_free(test_pkt);
                        } else {
#ifdef ENABLE_LOGGING
                            console_puts_serial("[TEST] SUCCESS: Test packet sent on first iteration!\n");
#endif
                        }
                    } else {
#ifdef ENABLE_LOGGING
                        console_puts_serial("[TEST] ERROR: Failed to allocate test packet on first iteration\n");
#endif
                    }
                } else {
#ifdef ENABLE_LOGGING
                    console_puts_serial("[TEST] ERROR: Could not get MAC address on first iteration\n");
#endif
                }
            } else {
#ifdef ENABLE_LOGGING
                console_puts_serial("[TEST] ERROR: netdev is NULL on first iteration\n");
#endif
            }
        }
        
        /* Log first few iterations to verify loop is running */
        if (loop_iterations <= 10 || loop_iterations % 10000 == 0) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[LOOP] Iteration ");
#endif
            char iter_buf[16];
            memset(iter_buf, 0, sizeof(iter_buf));
            uint32_t iter_n = loop_iterations;
            int iter_i = 0;
            if (iter_n == 0) {
                iter_buf[iter_i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (iter_n > 0) {
                    tmp[j++] = '0' + (iter_n % 10);
                    iter_n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    iter_buf[iter_i++] = tmp[k];
                }
            }
            iter_buf[iter_i] = '\0';
#ifdef ENABLE_LOGGING
            console_puts_serial(iter_buf);
            console_puts_serial("\n");
#endif
        }
        
        /* TEST: Send periodic test packets to verify TX works - DO THIS FIRST */
        /* Send a UDP packet on first iteration and every 10 iterations for immediate testing */
        if (loop_iterations == 1 || loop_iterations % 10 == 0) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[TEST] ATTEMPTING to send test packet (iter=");
#endif
            char iter_buf[16];
            memset(iter_buf, 0, sizeof(iter_buf));
            uint32_t iter_n = loop_iterations;
            int iter_i = 0;
            if (iter_n == 0) {
                iter_buf[iter_i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (iter_n > 0) {
                    tmp[j++] = '0' + (iter_n % 10);
                    iter_n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    iter_buf[iter_i++] = tmp[k];
                }
            }
            iter_buf[iter_i] = '\0';
#ifdef ENABLE_LOGGING
            console_puts_serial(iter_buf);
            console_puts_serial(") to verify TX works...\n");
#endif
            
            /* Send to broadcast address 192.168.100.255:8080 */
            struct uk_netbuf *test_pkt;
            struct eth_hdr *eth;
            struct ip_hdr *ip;
            struct udp_hdr *udp;
            int eth_len = sizeof(struct eth_hdr);
            int ip_len = sizeof(struct ip_hdr);
            int udp_len = sizeof(struct udp_hdr);
            int payload_len = 10;
            int total_len = eth_len + ip_len + udp_len + payload_len;
            const struct uk_hwaddr *hwaddr;
            uint8_t broadcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
            
            if (!netdev) {
#ifdef ENABLE_LOGGING
                console_puts_serial("[TEST] ERROR: netdev is NULL, cannot send test packet\n");
#endif
            } else if (!(hwaddr = uk_netdev_hwaddr_get(netdev))) {
#ifdef ENABLE_LOGGING
                console_puts_serial("[TEST] ERROR: Could not get MAC address, cannot send test packet\n");
#endif
            } else {
                test_pkt = uk_netbuf_alloc(total_len + 16);
                if (!test_pkt) {
#ifdef ENABLE_LOGGING
                    console_puts_serial("[TEST] ERROR: Failed to allocate test packet buffer\n");
#endif
                } else {
                    test_pkt->data = (char *)test_pkt->data + 16;
                    test_pkt->len = total_len;
                    
                    eth = (struct eth_hdr *)test_pkt->data;
                    memcpy(eth->dst, broadcast_mac, 6);
                    memcpy(eth->src, hwaddr->addr_bytes, 6);
                    eth->type = htons(ETH_TYPE_IP);
                    
                    ip = (struct ip_hdr *)(test_pkt->data + eth_len);
                    ip->version_ihl = 0x45;
                    ip->tos = 0;
                    ip->total_len = htons(ip_len + udp_len + payload_len);
                    ip->id = htons(0);
                    ip->frag_off = 0;
                    ip->ttl = 64;
                    ip->protocol = IP_PROTO_UDP;
                    ip->checksum = 0;
                    ip->src_addr = htonl(GUEST_IP_HOST);  /* 192.168.100.2 */
                    ip->dst_addr = htonl(0xC0A864FF);  /* 192.168.100.255 (broadcast) */
                    ip->checksum = 0;  /* Simplified - no checksum calculation */
                    
                    udp = (struct udp_hdr *)(test_pkt->data + eth_len + ip_len);
                    udp->src_port = htons(8080);
                    udp->dst_port = htons(8080);
                    udp->len = htons(udp_len + payload_len);
                    udp->checksum = 0;
                    
                    char *payload = (char *)(test_pkt->data + eth_len + ip_len + udp_len);
                    memcpy(payload, "TESTPACKET", payload_len);
                    
                    int ret = uk_netdev_tx_one(netdev, 0, test_pkt);
                    if (ret < 0) {
#ifdef ENABLE_LOGGING
                        console_puts_serial("[TEST] Failed to send test packet\n");
#endif
                        uk_netbuf_free(test_pkt);
                    } else {
#ifdef ENABLE_LOGGING
                        console_puts_serial("[TEST] Test packet sent successfully\n");
#endif
                    }
                }
            }
        }
        
        /* Process pending TX packets when space becomes available (callback-based) */
        /* This also checks for TX completions by calling xmit_free() */
        /* CRITICAL: Always process pending packets every loop iteration */
        /* This ensures we check for TX completions regularly */
        
        /* Process pending packets - this checks for completions */
        process_pending_tx_packets();
        
        /* If callback flag was set, process again (space became available) */
        if (tx_space_available) {
            tx_space_available = 0;  /* Clear flag */
            process_pending_tx_packets();  /* Try again now that space is available */
        }
        
        /* CRITICAL: We need to check for TX completions regularly */
        /* The issue is that xmit_free() is only called from xmit(), which requires a packet */
        /* So we can only check completions when trying to send. If we have pending packets, */
        /* trying to send them will check completions. If we don't, we can't check until */
        /* the next real send. However, we should process pending packets aggressively. */
        
        /* If we have pending packets, keep trying to send them (this checks completions) */
        /* This is critical - we need to keep checking for completions of already-sent packets */
        if (pending_tx_count > 0) {
            /* Try multiple times per iteration to ensure we check for completions frequently */
            /* Each attempt calls xmit_free() which checks for completions */
            for (int retry = 0; retry < 5 && pending_tx_count > 0; retry++) {
                int prev_count = pending_tx_count;
                process_pending_tx_packets();
                
                /* If callback was triggered, process again immediately */
                if (tx_space_available) {
                    tx_space_available = 0;
                    process_pending_tx_packets();
                }
                
                /* If no progress was made and queue is still full, add small delay */
                /* This gives QEMU time to process packets and create completions */
                if (pending_tx_count == prev_count && pending_tx_count > 0) {
                    /* Very small delay to allow hardware to process - callback-based with minimal delay */
                    volatile int hw_delay = 500;  /* Minimal delay for hardware processing */
                    while (hw_delay-- > 0);
                } else {
                    /* Progress was made, no delay needed */
                    break;
                }
            }
        }
        
        /* Check for interrupt signal first - process packets when interrupt arrives */
        if (netdev_packet_received) {
            interrupt_count++;
            netdev_packet_received = 0;  /* Clear flag */
#ifdef ENABLE_LOGGING
            console_puts_serial("[IRQ] Interrupt received, processing packets...\n");
#endif
            
            /* CRITICAL: Driver requires interrupts to be disabled when calling rx_one */
            /* Disable interrupts before processing packets */
            uk_netdev_rxq_intr_disable(netdev, 0);
            
            struct uk_netbuf *pkt = NULL;
            int ret;
            
            /* Process all available packets */
            while (1) {
                pkt = NULL;
                ret = uk_netdev_rx_one(netdev, 0, &pkt);
                
                if (ret < 0) {
                    if (ret == -EAGAIN) {
                        /* No more packets */
                        break;
                    }
                    /* Error - log and break */
#ifdef ENABLE_LOGGING
                    console_puts_serial("[ERROR] uk_netdev_rx_one returned error in interrupt handler\n");
#endif
                    break;
                } else if (ret == 0) {
                    /* No packet available */
                    break;
                } else if (pkt != NULL) {
                    /* Packet received! Process it */
                    packet_processed = 1;
#ifdef ENABLE_LOGGING
                    console_puts_serial("[RX] *** PACKET RECEIVED (INTERRUPT) *** len=");
#endif
                    char len_buf[16];
                    memset(len_buf, 0, sizeof(len_buf));
                    uint32_t n = pkt->len;
                    int i = 0;
                    if (n == 0) {
                        len_buf[i++] = '0';
                    } else {
                        char tmp[16];
                        int j = 0;
                        while (n > 0) {
                            tmp[j++] = '0' + (n % 10);
                            n /= 10;
                        }
                        for (int k = j - 1; k >= 0; k--) {
                            len_buf[i++] = tmp[k];
                        }
                    }
                    len_buf[i] = '\0';
#ifdef ENABLE_LOGGING
                    console_puts_serial(len_buf);
                    console_puts_serial("\n");
#endif
                    
                    /* Process the packet using the existing packet processing code */
                    int was_sent = 0;
                    if (pkt->len >= sizeof(struct eth_hdr)) {
                        struct eth_hdr *eth_check = (struct eth_hdr *)pkt->data;
                        uint16_t eth_type = ntohs(eth_check->type);
                        
                        if (eth_type == ETH_TYPE_ARP) {
                            was_sent = handle_arp_packet(pkt);
                            if (was_sent) {
                                continue; /* Handler took ownership */
                            } else {
                                uk_netbuf_free(pkt);
                                continue;
                            }
                        } else if (eth_type == ETH_TYPE_IP && pkt->len >= sizeof(struct eth_hdr) + sizeof(struct ip_hdr)) {
                            struct ip_hdr *ip_check = (struct ip_hdr *)(pkt->data + sizeof(struct eth_hdr));
                            
                            if (ip_check->protocol == IP_PROTO_UDP) {
                                was_sent = echo_udp_packet(pkt);
                            } else if (ip_check->protocol == IP_PROTO_TCP) {
                                was_sent = echo_tcp_packet(pkt);
                            }
                        }
                    }
                    
                    if (!was_sent) {
                        uk_netbuf_free(pkt);
                    }
                    
                    /* Check if there are more packets */
                    if (!(ret & UK_NETDEV_STATUS_MORE)) {
                        break;
                    }
                } else {
                    /* ret > 0 but pkt is NULL - shouldn't happen, but break */
                    break;
                }
            }
            
            /* Re-enable interrupts after processing packets */
            uk_netdev_rxq_intr_enable(netdev, 0);
        }
        
        /* Also poll occasionally as fallback */
        /* Process all available packets using polling.
         * CRITICAL: Driver requires interrupts to be disabled when calling rx_one
         */
        /* Ensure interrupts are disabled before polling (driver requirement) */
        uk_netdev_rxq_intr_disable(netdev, 0);
        
#ifdef ENABLE_LOGGING
        /* Log that we're about to poll - this helps catch hangs */
        if (loop_iterations <= 5 || loop_iterations % 1000 == 0) {
            console_puts_serial("[POLL] About to poll for packets (iter=");
            char iter_buf[16];
            memset(iter_buf, 0, sizeof(iter_buf));
            uint32_t iter_n = loop_iterations;
            int iter_i = 0;
            if (iter_n == 0) {
                iter_buf[iter_i++] = '0';
            } else {
                char tmp[16];
                int j = 0;
                while (iter_n > 0) {
                    tmp[j++] = '0' + (iter_n % 10);
                    iter_n /= 10;
                }
                for (int k = j - 1; k >= 0; k--) {
                    iter_buf[iter_i++] = tmp[k];
                }
            }
            iter_buf[iter_i] = '\0';
            console_puts_serial(iter_buf);
            console_puts_serial(")\n");
        }
#endif
        
        /* Add a memory barrier to ensure we see updates from host/QEMU */
        /* Use a stronger barrier that ensures cache coherency */
        /* This is critical - QEMU writes to shared memory, and we need to see those writes */
        asm volatile("mfence" ::: "memory");
        /* Also add compiler barrier to prevent reordering */
        asm volatile("" ::: "memory");
        
        /* Additional barrier - sometimes needed for virtio shared memory */
        asm volatile("lock; addl $0,0(%%esp)" ::: "memory");
        
        /* Try to receive packets - check multiple times per loop iteration */
        /* Increase attempts to be more aggressive about checking for packets */
        int rx_attempts = 0;
        while (rx_attempts < 20) {
            rx_attempts++;
            
            /* Before calling rx_one, make sure we have RX buffers available */
            /* The alloc_rx_packets callback should have allocated buffers */
            pkt = NULL; /* Reset pointer before call */
            
            /* Log when we're about to check for packets (first few iterations and periodically) */
            if (loop_iterations <= 5 || (loop_iterations % 1000 == 0 && rx_attempts == 1)) {
#ifdef ENABLE_LOGGING
                console_puts_serial("[RX_CHECK] Checking for packets (iter=");
#endif
                char iter_buf[16];
                memset(iter_buf, 0, sizeof(iter_buf));
                uint32_t iter_n = loop_iterations;
                int iter_i = 0;
                if (iter_n == 0) {
                    iter_buf[iter_i++] = '0';
                } else {
                    char tmp[16];
                    int j = 0;
                    while (iter_n > 0) {
                        tmp[j++] = '0' + (iter_n % 10);
                        iter_n /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        iter_buf[iter_i++] = tmp[k];
                    }
                }
                iter_buf[iter_i] = '\0';
#ifdef ENABLE_LOGGING
                console_puts_serial(iter_buf);
                console_puts_serial(", attempt=");
#endif
                char att_buf[16];
                memset(att_buf, 0, sizeof(att_buf));
                uint32_t att_n = rx_attempts;
                int att_i = 0;
                if (att_n == 0) {
                    att_buf[att_i++] = '0';
                } else {
                    char tmp[16];
                    int j = 0;
                    while (att_n > 0) {
                        tmp[j++] = '0' + (att_n % 10);
                        att_n /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        att_buf[att_i++] = tmp[k];
                    }
                }
                att_buf[att_i] = '\0';
#ifdef ENABLE_LOGGING
                console_puts_serial(att_buf);
                console_puts_serial(")\n");
#endif
            }
            
            /* CRITICAL: Flush any pending serial output before calling rx_one */
            /* This ensures we see logs even if rx_one hangs */
            asm volatile("" ::: "memory");  /* Compiler barrier */
            
            ret = uk_netdev_rx_one(netdev, 0, &pkt);
            
            /* CRITICAL: Immediately log after rx_one returns to catch hangs */
            /* Debug: log what uk_netdev_rx_one returns - ALWAYS log to see what's happening */
            /* Log every call to see packet reception */
            if (1) {  /* Always log to debug */
#ifdef ENABLE_LOGGING
                console_puts_serial("[DEBUG] Iter ");
#endif
                char iter_str[16];
                memset(iter_str, 0, sizeof(iter_str));
                uint32_t iter_val = loop_iterations;
                int iter_pos = 0;
                if (iter_val == 0) {
                    iter_str[iter_pos++] = '0';
                } else {
                    char tmp[16];
                    int j = 0;
                    while (iter_val > 0) {
                        tmp[j++] = '0' + (iter_val % 10);
                        iter_val /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        iter_str[iter_pos++] = tmp[k];
                    }
                }
                iter_str[iter_pos] = '\0';
#ifdef ENABLE_LOGGING
                console_puts_serial(iter_str);
                console_puts_serial(", attempt ");
#endif
                char attempt_str[16];
                memset(attempt_str, 0, sizeof(attempt_str));
                uint32_t attempt_val = rx_attempts;
                int attempt_pos = 0;
                if (attempt_val == 0) {
                    attempt_str[attempt_pos++] = '0';
                } else {
                    char tmp[16];
                    int j = 0;
                    while (attempt_val > 0) {
                        tmp[j++] = '0' + (attempt_val % 10);
                        attempt_val /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        attempt_str[attempt_pos++] = tmp[k];
                    }
                }
                attempt_str[attempt_pos] = '\0';
#ifdef ENABLE_LOGGING
                console_puts_serial(attempt_str);
                console_puts_serial(": uk_netdev_rx_one ret=");
#endif
                char ret_buf[16];
                memset(ret_buf, 0, sizeof(ret_buf));
                int ret_val = ret;
                uint32_t ret_n = (ret_val < 0) ? -ret_val : ret_val;
                int ret_i = 0;
                if (ret_n == 0) {
                    ret_buf[ret_i++] = '0';
                } else {
                    char tmp[16];
                    int j = 0;
                    if (ret_val < 0) tmp[j++] = '-';
                    while (ret_n > 0) {
                        tmp[j++] = '0' + (ret_n % 10);
                        ret_n /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        ret_buf[ret_i++] = tmp[k];
                    }
                }
                ret_buf[ret_i] = '\0';
#ifdef ENABLE_LOGGING
                console_puts_serial(ret_buf);
                console_puts_serial(", pkt=");
                if (pkt) {
                    console_puts_serial("NOT_NULL");
                } else {
                    console_puts_serial("NULL");
                }
                console_puts_serial("\n");
#endif
            }
            
            /* Check return value - it's a status value, not just error code */
            /* UK_NETDEV_STATUS_SUCCESS (0x01) bit indicates packet received */
            /* Negative values are errors, 0 or positive without SUCCESS bit means no packet */
            if (ret < 0) {
                /* Error condition */
                if (ret == -EAGAIN) {
                    /* Normal - no packets available */
                    break;
                } else {
                    /* Unexpected error - log it */
#ifdef ENABLE_LOGGING
                    console_puts_serial("[ERROR] uk_netdev_rx_one returned error: ");
#endif
                    char err_buf[16];
                    memset(err_buf, 0, sizeof(err_buf));
                    int err_val = ret;
                    uint32_t err_n = (err_val < 0) ? -err_val : err_val;
                    int err_i = 0;
                    if (err_n == 0) {
                        err_buf[err_i++] = '0';
                    } else {
                        char tmp[16];
                        int j = 0;
                        if (err_val < 0) tmp[j++] = '-';
                        while (err_n > 0) {
                            tmp[j++] = '0' + (err_n % 10);
                            err_n /= 10;
                        }
                        for (int k = j - 1; k >= 0; k--) {
                            err_buf[err_i++] = tmp[k];
                        }
                    }
                    err_buf[err_i] = '\0';
#ifdef ENABLE_LOGGING
                    console_puts_serial(err_buf);
                    console_puts_serial("\n");
#endif
                    break;
                }
            } else if (ret == 0) {
                /* ret == 0 means no packet available */
                /* This is normal - continue checking in next iteration */
                /* But also check if pkt is non-NULL (shouldn't happen with ret==0, but be safe) */
                if (pkt != NULL) {
#ifdef ENABLE_LOGGING
                    console_puts_serial("[WARNING] ret==0 but pkt is not NULL, freeing packet\n");
#endif
                    uk_netbuf_free(pkt);
                    pkt = NULL;
                }
                break;
            } else {
                /* ret > 0 - check if we got a packet */
                /* The driver returns a status value - check if SUCCESS bit is set AND pkt is non-NULL */
                /* Both conditions must be true for a valid packet */
#ifdef ENABLE_LOGGING
                console_puts_serial("[DEBUG] ret > 0, checking packet: ret=");
                char ret_debug_buf[32];
                memset(ret_debug_buf, 0, sizeof(ret_debug_buf));
                uint32_t ret_debug_n = ret;
                int ret_debug_i = 0;
                if (ret_debug_n == 0) {
                    ret_debug_buf[ret_debug_i++] = '0';
                } else {
                    char tmp[32];
                    int j = 0;
                    while (ret_debug_n > 0) {
                        tmp[j++] = '0' + (ret_debug_n % 10);
                        ret_debug_n /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        ret_debug_buf[ret_debug_i++] = tmp[k];
                    }
                }
                ret_debug_buf[ret_debug_i] = '\0';
                console_puts_serial(ret_debug_buf);
                console_puts_serial(", SUCCESS bit=");
                console_puts_serial((ret & UK_NETDEV_STATUS_SUCCESS) ? "1" : "0");
                console_puts_serial(", pkt=");
                console_puts_serial(pkt != NULL ? "non-NULL" : "NULL");
                console_puts_serial("\n");
#endif
                
                /* Check if we have a packet - if pkt is non-NULL, we have a packet to process */
                /* The SUCCESS bit should be set, but check pkt directly as the source of truth */
                if (pkt != NULL) {
                    /* Packet received! */
                    packet_processed = 1;
#ifdef ENABLE_LOGGING
                    console_puts_serial("[RX] *** PACKET RECEIVED *** len=");
                    char len_buf[16];
                    memset(len_buf, 0, sizeof(len_buf));
                    uint32_t n = pkt->len;
                    int i = 0;
                    if (n == 0) {
                        len_buf[i++] = '0';
                    } else {
                        char tmp[16];
                        int j = 0;
                        while (n > 0) {
                            tmp[j++] = '0' + (n % 10);
                            n /= 10;
                        }
                        for (int k = j - 1; k >= 0; k--) {
                            len_buf[i++] = tmp[k];
                        }
                    }
                    len_buf[i] = '\0';
                    console_puts_serial(len_buf);
                    console_puts_serial("\n");
#endif
                    
                    /* Check protocol type and process accordingly */
                    int was_sent = 0;
                    if (pkt->len >= sizeof(struct eth_hdr)) {
                    struct eth_hdr *eth_check = (struct eth_hdr *)pkt->data;
                    uint16_t eth_type = ntohs(eth_check->type);
#ifdef ENABLE_LOGGING
                    console_puts_serial("[DEBUG] Packet ethertype: 0x");
                    char hex_buf[8];
                    memset(hex_buf, 0, sizeof(hex_buf));
                    uint32_t n = eth_type;
                    int i = 0;
                    if (n == 0) {
                        hex_buf[i++] = '0';
                    } else {
                        char tmp[8];
                        int j = 0;
                        while (n > 0) {
                            uint8_t digit = n & 0xF;
                            tmp[j++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
                            n >>= 4;
                        }
                        for (int k = j - 1; k >= 0; k--) {
                            hex_buf[i++] = tmp[k];
                        }
                    }
                    hex_buf[i] = '\0';
                    console_puts_serial(hex_buf);
                    console_puts_serial("\n");
#endif
                    
                    if (eth_type == ETH_TYPE_ARP) {
                        /* Handle ARP packets */
#ifdef ENABLE_LOGGING
                        console_puts_serial("[DEBUG] Processing as ARP packet\n");
#endif
                        was_sent = handle_arp_packet(pkt);
                        /* ARP handler manages packet ownership */
                        if (was_sent) {
#ifdef ENABLE_LOGGING
                            console_puts_serial("[DEBUG] ARP reply sent successfully\n");
#endif
                            continue; /* Don't free, handler took ownership */
                        } else {
#ifdef ENABLE_LOGGING
                            console_puts_serial("[DEBUG] ARP packet not handled, freeing\n");
#endif
                            uk_netbuf_free(pkt);
                            continue;
                        }
                    } else if (eth_type == ETH_TYPE_IP && pkt->len >= sizeof(struct eth_hdr) + sizeof(struct ip_hdr)) {
                        struct ip_hdr *ip_check = (struct ip_hdr *)(pkt->data + sizeof(struct eth_hdr));
#ifdef ENABLE_LOGGING
                        console_puts_serial("[DEBUG] IP protocol: ");
                        n = ip_check->protocol;
                        i = 0;
                        memset(hex_buf, 0, sizeof(hex_buf));
                        if (n == 0) {
                            hex_buf[i++] = '0';
                        } else {
                            char tmp[8];
                            int j = 0;
                            while (n > 0) {
                                uint8_t digit = n & 0xF;
                                tmp[j++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
                                n >>= 4;
                            }
                            for (int k = j - 1; k >= 0; k--) {
                                hex_buf[i++] = tmp[k];
                            }
                        }
                        hex_buf[i] = '\0';
                        console_puts_serial(hex_buf);
                        console_puts_serial(" (17=UDP, 6=TCP)\n");
#endif
                        
                        if (ip_check->protocol == IP_PROTO_UDP) {
                            /* Process UDP packet */
#ifdef ENABLE_LOGGING
                            console_puts_serial("[DEBUG] Processing as UDP packet\n");
#endif
                            was_sent = echo_udp_packet(pkt);
                        } else if (ip_check->protocol == IP_PROTO_TCP) {
                            /* Process TCP packet */
#ifdef ENABLE_LOGGING
                            console_puts_serial("[DEBUG] Processing as TCP packet\n");
#endif
                            was_sent = echo_tcp_packet(pkt);
                        } else {
#ifdef ENABLE_LOGGING
                            console_puts_serial("[DEBUG] Unknown IP protocol, ignoring\n");
#endif
                        }
                    } else {
#ifdef ENABLE_LOGGING
                        console_puts_serial("[DEBUG] Not an IP packet, ignoring\n");
#endif
                    }
                    } else {
#ifdef ENABLE_LOGGING
                        console_puts_serial("[DEBUG] Packet too short, ignoring\n");
#endif
                    }
                    
                    /* Only free if packet wasn't sent (driver takes ownership on successful send) */
                    if (!was_sent) {
#ifdef ENABLE_LOGGING
                        console_puts_serial("[DEBUG] Packet not echoed (not UDP/TCP port 8080 or error), freeing\n");
#endif
                        uk_netbuf_free(pkt);
                    } else {
#ifdef ENABLE_LOGGING
                        console_puts_serial("[DEBUG] Packet echoed successfully\n");
#endif
                    }
                    
                    /* Check if there might be more packets (UK_NETDEV_STATUS_MORE bit is 0x02) */
                    if (ret & UK_NETDEV_STATUS_MORE) {
                        /* Continue in inner loop to check for more packets */
                        continue;
                    } else {
                        /* No more packets, break inner loop */
                        break;
                    }
                } else {
                    /* ret > 0 but no packet received (no SUCCESS bit or pkt is NULL) */
                    /* This shouldn't happen, but handle it gracefully */
#ifdef ENABLE_LOGGING
                    console_puts_serial("[DEBUG] ret > 0 but no packet (ret=");
                    char ret_hex_buf[16];
                    memset(ret_hex_buf, 0, sizeof(ret_hex_buf));
                    uint32_t ret_hex = ret;
                    int ret_hex_i = 0;
                    if (ret_hex == 0) {
                        ret_hex_buf[ret_hex_i++] = '0';
                    } else {
                        char tmp[16];
                        int j = 0;
                        while (ret_hex > 0) {
                            uint8_t digit = ret_hex & 0xF;
                            tmp[j++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
                            ret_hex >>= 4;
                        }
                        for (int k = j - 1; k >= 0; k--) {
                            ret_hex_buf[ret_hex_i++] = tmp[k];
                        }
                    }
                    ret_hex_buf[ret_hex_i] = '\0';
                    console_puts_serial(ret_hex_buf);
                    console_puts_serial(", pkt=");
                    if (pkt) {
                        console_puts_serial("NOT_NULL)\n");
                    } else {
                        console_puts_serial("NULL)\n");
                    }
#endif
                    break;
                }
            }
            
            /* Re-enable interrupts after polling */
            uk_netdev_rxq_intr_enable(netdev, 0);
        }
        
        /* If no packet was processed, continue polling */
        if (!packet_processed) {
            poll_count++;
            /* Log periodically to show the loop is running */
#ifdef ENABLE_LOGGING
            if (poll_count % 10000 == 0) {
                console_puts_serial("[STATUS] Loop iteration ");
                char iter_buf[16];
                memset(iter_buf, 0, sizeof(iter_buf));
                uint32_t iter_n = loop_iterations;
                int iter_i = 0;
                if (iter_n == 0) {
                    iter_buf[iter_i++] = '0';
                } else {
                    char tmp[16];
                    int j = 0;
                    while (iter_n > 0) {
                        tmp[j++] = '0' + (iter_n % 10);
                        iter_n /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        iter_buf[iter_i++] = tmp[k];
                    }
                }
                iter_buf[iter_i] = '\0';
                console_puts_serial(iter_buf);
                console_puts_serial(", poll #");
                char poll_buf[16];
                memset(poll_buf, 0, sizeof(poll_buf));
                uint32_t poll_n = poll_count / 1000;
                int poll_i = 0;
                if (poll_n == 0) {
                    poll_buf[poll_i++] = '0';
                } else {
                    char tmp[16];
                    int j = 0;
                    while (poll_n > 0) {
                        tmp[j++] = '0' + (poll_n % 10);
                        poll_n /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        poll_buf[poll_i++] = tmp[k];
                    }
                }
                poll_buf[poll_i] = '\0';
                console_puts_serial(poll_buf);
                console_puts_serial(", interrupts: ");
                char int_buf[16];
                memset(int_buf, 0, sizeof(int_buf));
                uint32_t n = interrupt_count;
                int i = 0;
                if (n == 0) {
                    int_buf[i++] = '0';
                } else {
                    char tmp[16];
                    int j = 0;
                    while (n > 0) {
                        tmp[j++] = '0' + (n % 10);
                        n /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        int_buf[i++] = tmp[k];
                    }
                }
                int_buf[i] = '\0';
                console_puts_serial(int_buf);
                console_puts_serial(")\n");
            }
#endif
            /* No delay - callback-based approach, interrupts will notify us when packets arrive */
        }
    }
}