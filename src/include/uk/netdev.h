#ifndef __UK_NETDEV_H__
#define __UK_NETDEV_H__

#include "essentials.h"
#include "netbuf.h"
#include <stdint.h>

/* Network constants */
#define UK_ETH_HDR_UNTAGGED_LEN  14
#define UK_ETH_PAYLOAD_MAXLEN    1500
#define UK_NETDEV_HWADDR_LEN     6

/* Netdev features */
#define UK_NETDEV_F_RXQ_INTR     (1 << 0)
#define UK_NETDEV_F_PARTIAL_CSUM (1 << 1)
#define UK_NETDEV_F_TSO4         (1 << 2)
#define UK_NETDEV_F_LRO          (1 << 3)

/* Netdev status */
#define UK_NETDEV_STATUS_SUCCESS  0x01
#define UK_NETDEV_STATUS_MORE    0x02
#define UK_NETDEV_STATUS_UNDERRUN 0x04

struct uk_alloc;

struct uk_hwaddr {
    __u8 addr_bytes[UK_NETDEV_HWADDR_LEN];
};

struct uk_netdev_info {
    __u16 max_rx_queues;
    __u16 max_tx_queues;
    __u16 max_mtu;
    __u16 nb_encap_tx;
    __u16 nb_encap_rx;
    __u16 ioalign;
    __u32 features;
};

struct uk_netdev_queue_info {
    __u16 nb_min;
    __u16 nb_max;
    int nb_is_power_of_two;
};

struct uk_netdev_conf {
    __u16 nb_rx_queues;
    __u16 nb_tx_queues;
    int lro;
};

/* Allocator callback - must be defined before structs that use it */
typedef __u16 (*uk_netdev_alloc_rxpkts)(void *argp, struct uk_netbuf **pkts, __u16 count);

struct uk_netdev_rxqueue_conf {
    struct uk_alloc *a;
    uk_netdev_alloc_rxpkts alloc_rxpkts;
    void *alloc_rxpkts_argp;
    void *callback;
    void *callback_cookie;
#ifdef CONFIG_LIBUKNETDEV_DISPATCHERTHREADS
    void *s;
#endif
};

struct uk_netdev_txqueue_conf {
    struct uk_alloc *a;
};

struct uk_netdev_rx_queue;
struct uk_netdev_tx_queue;

/* Forward declarations */
struct uk_netdev_data;
struct uk_netdev_event_handler;

/* Netdev states */
enum uk_netdev_state {
    UK_NETDEV_UNPROBED = 0,
    UK_NETDEV_UNCONFIGURED,
    UK_NETDEV_CONFIGURED,
    UK_NETDEV_RUNNING
};

/* Event handler */
struct uk_netdev_event_handler {
    void *callback;
    void *cookie;
};

struct uk_netdev_ops {
    int (*probe)(struct uk_netdev *n);
    int (*configure)(struct uk_netdev *n, const struct uk_netdev_conf *conf);
    struct uk_netdev_rx_queue *(*rxq_configure)(struct uk_netdev *n,
                                                 __u16 queue_id, __u16 nb_desc,
                                                 struct uk_netdev_rxqueue_conf *conf);
    struct uk_netdev_tx_queue *(*txq_configure)(struct uk_netdev *n,
                                                 __u16 queue_id, __u16 nb_desc,
                                                 struct uk_netdev_txqueue_conf *conf);
    int (*start)(struct uk_netdev *n);
    int (*rxq_intr_enable)(struct uk_netdev *n, struct uk_netdev_rx_queue *queue);
    int (*rxq_intr_disable)(struct uk_netdev *n, struct uk_netdev_rx_queue *queue);
    void (*info_get)(struct uk_netdev *dev, struct uk_netdev_info *dev_info);
    unsigned (*promiscuous_get)(struct uk_netdev *n);
    const struct uk_hwaddr *(*hwaddr_get)(struct uk_netdev *n);
    __u16 (*mtu_get)(struct uk_netdev *n);
    int (*txq_info_get)(struct uk_netdev *dev, __u16 queue_id,
                       struct uk_netdev_queue_info *qinfo);
    int (*rxq_info_get)(struct uk_netdev *dev, __u16 queue_id,
                       struct uk_netdev_queue_info *qinfo);
};

struct uk_netdev {
    int (*rx_one)(struct uk_netdev *dev, struct uk_netdev_rx_queue *queue,
                  struct uk_netbuf **pkt);
    int (*tx_one)(struct uk_netdev *dev, struct uk_netdev_tx_queue *queue,
                  struct uk_netbuf *pkt);
    const struct uk_netdev_ops *ops;
    __u8 state;
    
    /* Internal fields */
    struct uk_netdev_data *_data;
    struct uk_netdev *_list_next;
    struct uk_netdev_rx_queue *_rx_queue[8];
    struct uk_netdev_tx_queue *_tx_queue[8];
    void *scratch_pad;  /* For driver-specific data */
};

/* Driver registration */
int uk_netdev_drv_register(struct uk_netdev *dev, struct uk_alloc *a, const char *name);

/* Driver callbacks */
void uk_netdev_drv_rx_event(struct uk_netdev *dev, __u16 queue_id);
void uk_netdev_drv_tx_space_available(struct uk_netdev *dev, __u16 queue_id);

/* Netdev management */
unsigned int uk_netdev_count(void);
struct uk_netdev *uk_netdev_get(unsigned int id);
uint16_t uk_netdev_id_get(struct uk_netdev *dev);
const char *uk_netdev_drv_name_get(struct uk_netdev *dev);
enum uk_netdev_state uk_netdev_state_get(struct uk_netdev *dev);

/* Netdev operations */
int uk_netdev_probe(struct uk_netdev *dev);
void uk_netdev_info_get(struct uk_netdev *dev, struct uk_netdev_info *dev_info);
int uk_netdev_configure(struct uk_netdev *dev, const struct uk_netdev_conf *dev_conf);
int uk_netdev_rxq_configure(struct uk_netdev *dev, uint16_t queue_id,
                           uint16_t nb_desc, struct uk_netdev_rxqueue_conf *rx_conf);
int uk_netdev_txq_configure(struct uk_netdev *dev, uint16_t queue_id,
                           uint16_t nb_desc, struct uk_netdev_txqueue_conf *tx_conf);
void uk_netdev_txq_register_callback(struct uk_netdev *dev, uint16_t queue_id,
                                     void *callback, void *cookie);
int uk_netdev_start(struct uk_netdev *dev);
const struct uk_hwaddr *uk_netdev_hwaddr_get(struct uk_netdev *dev);
unsigned uk_netdev_promiscuous_get(struct uk_netdev *dev);
uint16_t uk_netdev_mtu_get(struct uk_netdev *dev);

/* Check for TX completions and process them (callback-based) */
int uk_netdev_tx_completions_check(struct uk_netdev *dev, uint16_t queue_id);

/* Convenience wrappers */
static inline int uk_netdev_rx_one(struct uk_netdev *dev, uint16_t queue_id,
                                   struct uk_netbuf **pkt) {
    UK_ASSERT(dev);
    UK_ASSERT(dev->rx_one);
    UK_ASSERT(queue_id < 8);
    UK_ASSERT(dev->_rx_queue[queue_id]);
    return dev->rx_one(dev, dev->_rx_queue[queue_id], pkt);
}

static inline int uk_netdev_tx_one(struct uk_netdev *dev, uint16_t queue_id,
                                   struct uk_netbuf *pkt) {
    UK_ASSERT(dev);
    UK_ASSERT(dev->tx_one);
    UK_ASSERT(queue_id < 8);
    UK_ASSERT(dev->_tx_queue[queue_id]);
    return dev->tx_one(dev, dev->_tx_queue[queue_id], pkt);
}

static inline int uk_netdev_rxq_intr_enable(struct uk_netdev *dev, uint16_t queue_id) {
    UK_ASSERT(dev);
    UK_ASSERT(dev->ops);
    UK_ASSERT(dev->ops->rxq_intr_enable);
    UK_ASSERT(queue_id < 8);
    UK_ASSERT(dev->_rx_queue[queue_id]);
    return dev->ops->rxq_intr_enable(dev, dev->_rx_queue[queue_id]);
}

static inline int uk_netdev_rxq_intr_disable(struct uk_netdev *dev, uint16_t queue_id) {
    UK_ASSERT(dev);
    UK_ASSERT(dev->ops);
    UK_ASSERT(dev->ops->rxq_intr_disable);
    UK_ASSERT(queue_id < 8);
    UK_ASSERT(dev->_rx_queue[queue_id]);
    return dev->ops->rxq_intr_disable(dev, dev->_rx_queue[queue_id]);
}

/* Status helpers */
#define uk_netdev_status_test_set(status, flag) ((status) & (flag))
#define uk_netdev_status_notready(status) ((status) < 0)
#define uk_netdev_status_more(status) (uk_netdev_status_test_set(status, UK_NETDEV_STATUS_MORE))

#endif /* __UK_NETDEV_H__ */

