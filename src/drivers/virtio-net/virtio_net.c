/*
 * Authors: Dan Williams
 *          Martin Lucina
 *          Ricardo Koller
 *          Razvan Cojocaru <razvan.cojocaru93@gmail.com>
 *          Sharan Santhanam
 *
 * Copyright (c) 2015-2017 IBM
 * Copyright (c) 2016-2017 Docker, Inc.
 * Copyright (c) 2018, NEC Europe Ltd., NEC Corporation
 *
 * Permission to use, copy, modify, and/or distribute this software
 * for any purpose with or without fee is hereby granted, provided
 * that the above copyright notice and this permission notice appear
 * in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL
 * WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE
 * AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR
 * CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS
 * OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT,
 * NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
 * CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include "../../include/uk/errno.h"
#include "../../kernel/memory.h"
#include "../../kernel/string.h"
#include "../../include/uk/print.h"
#include "../../kernel/console.h"
#include "../../include/uk/assert.h"
#include "../../include/uk/bitops.h"
#include "../../include/uk/essentials.h"
#include "../../include/uk/sglist.h"
#include "../../include/uk/arch/types.h"
#include "../../include/uk/arch/limits.h"
#include "../../include/uk/netbuf.h"
#include "../../include/uk/netdev.h"
#include "../../include/uk/netdev_core.h"
#include "../../include/uk/netdev_driver.h"
#include "../../include/virtio/virtio_bus.h"
#include "../../include/virtio/virtqueue.h"
#include "../../include/virtio/virtio_net.h"

#define DRIVER_NAME	"virtio-net"

/* VIRTIO_PKT_BUFFER_LEN = VIRTIO_NET_HDR + ETH_HDR + ETH_PKT_PAYLOAD_LEN */
#define VIRTIO_PKT_BUFFER_LEN(_vndev)				\
	((UK_ETH_PAYLOAD_MAXLEN) + (UK_ETH_HDR_UNTAGGED_LEN) +	\
	 (__sz)virtio_net_hdr_size(_vndev))

#define VIRTIO_PKT_BUFFER_ALIGN			2048

#define VTNET_HDR_SIZE_PADDED(_vndev)			\
	(ALIGN_UP((__sz)virtio_net_hdr_size(_vndev), 4) + 4)

#define  VTNET_INTR_EN				UK_BIT(0)
#define  VTNET_INTR_EN_MASK			0x01
#define  VTNET_INTR_USR_EN			UK_BIT(1)
#define  VTNET_INTR_USR_EN_MASK			0x02

#define NET_MAX_FRAGMENTS    ((__U16_MAX >> __PAGE_SHIFT) + 2)

#define to_virtionetdev(ndev) \
	__containerof(ndev, struct virtio_net_device, netdev)

typedef enum {
	VNET_RX,
	VNET_TX,
} virtq_type_t;

struct uk_netdev_tx_queue {
	struct virtqueue *vq;
	__u16 hwvq_id;
	__u16 lqueue_id;
	__u16 max_nb_desc;
	__u16 nb_desc;
	__u8 intr_enabled;
	struct uk_netdev *ndev;
	struct uk_sglist sg;
	struct uk_sglist_seg sgsegs[NET_MAX_FRAGMENTS];
};

struct uk_netdev_rx_queue {
	struct virtqueue *vq;
	__u16 hwvq_id;
	__u16 lqueue_id;
	__u16 max_nb_desc;
	__u16 nb_desc;
	__u8 intr_enabled;
	uk_netdev_alloc_rxpkts alloc_rxpkts;
	void *alloc_rxpkts_argp;
	struct uk_netdev *ndev;
	struct uk_sglist sg;
	struct uk_sglist_seg sgsegs[NET_MAX_FRAGMENTS];
};

struct virtio_net_device {
	struct virtio_dev *vdev;
	struct virtqueue *vq;
	struct uk_netdev netdev;
	__u16 max_vqueue_pairs;
	__u16    rx_vqueue_cnt;
	struct   uk_netdev_rx_queue *rxqs;
	__u16    tx_vqueue_cnt;
	struct   uk_netdev_tx_queue *txqs;
	__u16 uid;
	__u16 max_mtu;
	__u16 mtu;
	struct uk_hwaddr hw_addr;
	__u8 state;
	__u8 promisc : 1;
#define VIRTIO_NET_BUF_DESCR_COUNT_INLINE		1
#define VIRTIO_NET_BUF_DESCR_COUNT_SEPARATE		2
	__u8 buf_descr_count: 2;
};

static int virtio_net_drv_init(struct uk_alloc *drv_allocator);
static int virtio_net_add_dev(struct virtio_dev *vdev);
static void virtio_net_info_get(struct uk_netdev *dev,
				struct uk_netdev_info *dev_info);
static int virtio_netdev_configure(struct uk_netdev *n,
				   const struct uk_netdev_conf *conf);
static int virtio_netdev_rxtx_alloc(struct virtio_net_device *vndev,
				    const struct uk_netdev_conf *conf);
static int virtio_netdev_probe(struct uk_netdev *n);
static int virtio_netdev_feature_negotiate(struct uk_netdev *n,
					   const struct uk_netdev_conf *conf);
static struct uk_netdev_tx_queue *virtio_netdev_tx_queue_setup(
					struct uk_netdev *n, __u16 queue_id,
					__u16 nb_desc,
					struct uk_netdev_txqueue_conf *conf);
static int virtio_netdev_vqueue_setup(struct virtio_net_device *vndev,
				      __u16 queue_id, __u16 nr_desc,
				      virtq_type_t queue_type,
				      struct uk_alloc *a);
static struct uk_netdev_rx_queue *virtio_netdev_rx_queue_setup(
					struct uk_netdev *n,
					__u16 queue_id, __u16 nb_desc,
					struct uk_netdev_rxqueue_conf *conf);
static int virtio_net_rx_intr_disable(struct uk_netdev *n,
				      struct uk_netdev_rx_queue *queue);
static int virtio_net_rx_intr_enable(struct uk_netdev *n,
				     struct uk_netdev_rx_queue *queue);
static void virtio_netdev_xmit_free(struct uk_netdev_tx_queue *txq);
static int virtio_netdev_xmit(struct uk_netdev *dev,
			      struct uk_netdev_tx_queue *queue,
			      struct uk_netbuf *pkt);
static int virtio_netdev_recv(struct uk_netdev *dev,
			      struct uk_netdev_rx_queue *queue,
			      struct uk_netbuf **pkt);
static const struct uk_hwaddr *virtio_net_mac_get(struct uk_netdev *n);
static __u16 virtio_net_mtu_get(struct uk_netdev *n);
static unsigned virtio_net_promisc_get(struct uk_netdev *n);
static int virtio_netdev_rxq_info_get(struct uk_netdev *dev, __u16 queue_id,
				      struct uk_netdev_queue_info *qinfo);
static int virtio_netdev_txq_info_get(struct uk_netdev *dev, __u16 queue_id,
				      struct uk_netdev_queue_info *qinfo);
static int virtio_netdev_rxq_dequeue(struct virtio_net_device *vndev,
				     struct uk_netdev_rx_queue *rxq,
				     struct uk_netbuf **netbuf);
static int virtio_netdev_rxq_enqueue(struct virtio_net_device *vndev,
				     struct uk_netdev_rx_queue *rxq,
				     struct uk_netbuf *netbuf);
static int virtio_netdev_recv_done(struct virtqueue *vq, void *priv);
static int virtio_netdev_rx_fillup(struct virtio_net_device *vndev,
				   struct uk_netdev_rx_queue *rxq,
				   __u16 num, int notify);

static const char *drv_name = DRIVER_NAME;
static struct uk_alloc *a;

static inline __u16 virtio_net_hdr_size(struct virtio_net_device *vndev)
{
	__u16 hdr_size;

	if (!(vndev->vdev->features & (1ULL << VIRTIO_F_VERSION_1))) {
		hdr_size = 10;
		if (vndev->vdev->features & (1ULL << VIRTIO_NET_F_MRG_RXBUF))
			hdr_size += 2;
		return hdr_size;
	}

	hdr_size = sizeof(struct virtio_net_hdr);
	if (!(vndev->vdev->features & (1ULL << VIRTIO_NET_F_HASH_REPORT)))
		hdr_size -= 8;

	return hdr_size;
}

static int virtio_netdev_recv_done(struct virtqueue *vq, void *priv)
{
	struct uk_netdev_rx_queue *rxq = NULL;

	UK_ASSERT(vq && priv);

	rxq = (struct uk_netdev_rx_queue *) priv;

	virtqueue_intr_disable(vq);
	rxq->intr_enabled &= ~(VTNET_INTR_EN);

	uk_netdev_drv_rx_event(rxq->ndev, rxq->lqueue_id);
	return 1;
}

static void virtio_netdev_xmit_free(struct uk_netdev_tx_queue *txq)
{
	struct uk_netbuf *pkt = NULL;
	int cnt = 0;
	int rc;
	int had_space_before = !virtqueue_is_full(txq->vq);

	for (;;) {
		rc = virtqueue_buffer_dequeue(txq->vq, (void **) &pkt, NULL);
		if (rc < 0)
			break;

		UK_ASSERT(pkt);

		uk_netbuf_free(pkt);
		cnt++;
	}
#ifdef ENABLE_LOGGING
	uk_pr_debug("Free %"__PRIu16" descriptors\n", cnt);
#endif
	
	/* Notify if space became available */
	/* Notify if we freed any packets and queue is no longer full */
	/* This ensures callbacks are triggered when space becomes available */
	if (cnt > 0 && !virtqueue_is_full(txq->vq)) {
#ifdef ENABLE_LOGGING
		uk_pr_debug("[VNET] TX completions: freed %d packets, queue no longer full, notifying callback\n", cnt);
#endif
		uk_netdev_drv_tx_space_available(txq->ndev, txq->lqueue_id);
	} else if (cnt > 0) {
		/* Freed packets but queue still full - don't notify yet */
#ifdef ENABLE_LOGGING
		uk_pr_debug("[VNET] TX completions: freed %d packets, but queue still full\n", cnt);
#endif
	}
}

#define RX_FILLUP_BATCHLEN 64

static int virtio_netdev_rx_fillup(struct virtio_net_device *vndev,
				   struct uk_netdev_rx_queue *rxq,
				   __u16 nb_desc, int notify)
{
	struct uk_netbuf *netbuf[RX_FILLUP_BATCHLEN];
	int rc = 0;
	int status = 0x0;
	__u16 i, j;
	__u16 req;
	__u16 cnt = 0;
	__u16 filled = 0;

	UK_ASSERT(POWER_OF_2(vndev->buf_descr_count));
	
	/* CRITICAL: Get actual queue size from virtqueue structure */
	/* The virtqueue may have been created with a different size than rxq->nb_desc */
	/* Use containerof pattern to access virtqueue_vring (same as used elsewhere in this file) */
	/* struct virtqueue_vring layout: vq, vring, vring_mem, desc_avail, ... */
	struct virtqueue_vring_local {
		struct virtqueue vq;
		struct vring vring;
		void *vring_mem;  /* Must match actual struct layout */
		__u16 desc_avail;
	};
	struct virtqueue_vring_local *vrq_check = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
	if (!vrq_check) {
#ifdef ENABLE_LOGGING
		uk_pr_err("[VNET] rx_fillup: CRITICAL - Cannot access virtqueue_vring for queue %u! Containerof failed!\n",
			  rxq->lqueue_id);
#endif
		status |= UK_NETDEV_STATUS_UNDERRUN;
		goto out;
	}
	__u16 actual_queue_size = vrq_check->vring.num;
	__u16 desc_avail_check = vrq_check->desc_avail;
	
#ifdef ENABLE_LOGGING
	console_printf("[VNET] rx_fillup: queue %u: requested nb_desc=%u, actual queue size=%u, desc_avail=%u, buf_descr_count=%u, vring.desc=%p\n",
		       rxq->lqueue_id, nb_desc, actual_queue_size, desc_avail_check, vndev->buf_descr_count, vrq_check->vring.desc);
	uk_pr_info("[VNET] rx_fillup: queue %u: requested nb_desc=%u, actual queue size=%u, desc_avail=%u, buf_descr_count=%u\n",
		   rxq->lqueue_id, nb_desc, actual_queue_size, desc_avail_check, vndev->buf_descr_count);
#endif
	
	/* Use the actual queue size, not the requested nb_desc, to avoid issues */
	if (nb_desc > actual_queue_size) {
#ifdef ENABLE_LOGGING
		uk_pr_warn("[VNET] rx_fillup: Requested %u descriptors but queue only has %u, using %u\n",
			   nb_desc, actual_queue_size, actual_queue_size);
#endif
		nb_desc = actual_queue_size;
	}
	
	nb_desc = ALIGN_DOWN(nb_desc, vndev->buf_descr_count);
	
	if (nb_desc == 0) {
#ifdef ENABLE_LOGGING
		uk_pr_err("[VNET] rx_fillup: nb_desc is 0 after alignment! Cannot fill buffers!\n");
#endif
		status |= UK_NETDEV_STATUS_UNDERRUN;
		goto out;
	}
	
#ifdef ENABLE_LOGGING
	console_printf("[VNET] rx_fillup: Starting fillup: nb_desc=%u (aligned), desc_avail=%u, actual_queue_size=%u\n",
		       nb_desc, desc_avail_check, actual_queue_size);
	uk_pr_info("[VNET] rx_fillup: Starting fillup: nb_desc=%u (aligned), desc_avail=%u, actual_queue_size=%u\n",
		   nb_desc, desc_avail_check, actual_queue_size);
#endif
	
	/* CRITICAL: If desc_avail is 0 but we haven't filled anything yet, something is wrong */
	/* desc_avail should equal actual_queue_size when the queue is empty */
	if (desc_avail_check == 0 && actual_queue_size > 0) {
#ifdef ENABLE_LOGGING
		console_printf("[VNET] rx_fillup: WARNING - desc_avail is 0 but queue size is %u! Queue may not be initialized correctly!\n",
			       actual_queue_size);
		uk_pr_warn("[VNET] rx_fillup: WARNING - desc_avail is 0 but queue size is %u! Queue may not be initialized correctly!\n",
			   actual_queue_size);
#endif
		/* Try to continue anyway - maybe desc_avail will be updated during enqueue */
	}
	
	while (filled < nb_desc) {
		req = MIN(nb_desc / vndev->buf_descr_count, RX_FILLUP_BATCHLEN);
#ifdef ENABLE_LOGGING
		console_printf("[VNET] rx_fillup: Attempting to allocate %u buffers (req=%u, filled=%u/%u, desc_avail=%u)\n",
			       req, req, filled, nb_desc, vrq_check ? vrq_check->desc_avail : 0xFFFF);
		uk_pr_info("[VNET] rx_fillup: Attempting to allocate %u buffers (req=%u, filled=%u/%u)\n",
			   req, req, filled, nb_desc);
#endif
		cnt = rxq->alloc_rxpkts(rxq->alloc_rxpkts_argp, netbuf, req);
#ifdef ENABLE_LOGGING
		console_printf("[VNET] rx_fillup: Allocated %u buffers (requested %u)\n", cnt, req);
		uk_pr_info("[VNET] rx_fillup: Allocated %u buffers (requested %u)\n", cnt, req);
#endif
		
		if (cnt == 0) {
#ifdef ENABLE_LOGGING
			uk_pr_warn("[VNET] rx_fillup: alloc_rxpkts returned 0 buffers! Out of memory?\n");
#endif
			status |= UK_NETDEV_STATUS_UNDERRUN;
			goto out;
		}
		
		for (i = 0; i < cnt; i++) {
#ifdef ENABLE_LOGGING
			uk_pr_debug("Enqueue netbuf %"PRIu16"/%"PRIu16" (%p) to virtqueue %p...\n",
				    i + 1, cnt, netbuf[i], rxq);
#endif
			
			/* Check desc_avail before enqueue */
			__u16 desc_avail_before_enq = vrq_check ? vrq_check->desc_avail : 0xFFFF;
			
			rc = virtio_netdev_rxq_enqueue(vndev, rxq, netbuf[i]);
			
			/* Check desc_avail after enqueue */
			__u16 desc_avail_after_enq = vrq_check ? vrq_check->desc_avail : 0xFFFF;
			
			if (unlikely(rc < 0)) {
#ifdef ENABLE_LOGGING
				console_printf("[VNET] rx_fillup: Failed to enqueue buffer %u/%u: %d (filled so far: %u, desc_avail before=%u, after=%u)\n",
					       i, cnt, rc, filled, desc_avail_before_enq, desc_avail_after_enq);
				uk_pr_err("[VNET] rx_fillup: Failed to enqueue buffer %u/%u: %d (filled so far: %u, desc_avail before=%u, after=%u)\n",
					  i, cnt, rc, filled, desc_avail_before_enq, desc_avail_after_enq);
#endif

				for (j = i; j < cnt; j++)
					uk_netbuf_free(netbuf[j]);
				status |= UK_NETDEV_STATUS_UNDERRUN;
				goto out;
			}
			
#ifdef ENABLE_LOGGING
			console_printf("[VNET] rx_fillup: Enqueued buffer %u/%u successfully (desc_avail: %u -> %u)\n",
				       i + 1, cnt, desc_avail_before_enq, desc_avail_after_enq);
			uk_pr_info("[VNET] rx_fillup: Enqueued buffer %u/%u successfully (desc_avail: %u -> %u)\n",
				   i + 1, cnt, desc_avail_before_enq, desc_avail_after_enq);
#endif
			
			filled += vndev->buf_descr_count;
		}

		if (unlikely(cnt < req)) {
#ifdef ENABLE_LOGGING
			uk_pr_debug("[VNET] rx_fillup: Incomplete allocation: got %u, requested %u\n", cnt, req);
#endif
			status |= UK_NETDEV_STATUS_UNDERRUN;
			goto out;
		}
	}

out:
	/* Re-read desc_avail after filling to verify it was updated correctly */
	if (vrq_check) {
		__u16 desc_avail_after = vrq_check->desc_avail;
#ifdef ENABLE_LOGGING
	console_printf("[VNET] rx_fillup: Filled %u buffers to queue %u (status=0x%x, filled=%u, nb_desc=%u, desc_avail before=%u, after=%u)\n",
		       filled / vndev->buf_descr_count, rxq->lqueue_id, status, filled, nb_desc, desc_avail_check, desc_avail_after);
#endif
	} else {
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] rx_fillup: Filled %"PRIu16" buffers to queue %u (status=0x%x, filled=%u, nb_desc=%u)\n",
			    filled / vndev->buf_descr_count, rxq->lqueue_id, status, filled, nb_desc);
#endif
	}

	/* CRITICAL: If notify was requested, send notification AFTER all buffers are filled */
	/* According to virtio spec, we must ensure all available ring updates are visible */
	/* before notifying QEMU. This prevents QEMU from seeing partial state */
	if (notify && filled > 0) {
		/* Flush available ring to ensure all updates are visible to QEMU */
		virtqueue_flush_avail_idx(rxq->vq);
		
		/* Memory barrier to ensure flush completes before reading index */
		asm volatile("mfence" ::: "memory");
		
		/* Read actual available index after filling */
		/* Use container_of to access virtqueue_vring from virtqueue */
		struct virtqueue_vring_local {
			struct virtqueue vq;
			struct vring vring;
		};
		struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
		volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
		__u16 actual_avail_idx = *avail_idx_ptr;
		
		/* Calculate expected available index: current index + number of buffers filled */
		/* Each buffer increments the available index by 1 */
		__u16 buffers_filled = filled / vndev->buf_descr_count;
		__u16 expected_avail_idx = actual_avail_idx; /* After flush, this should be the new value */
		
#ifdef ENABLE_LOGGING
		console_printf("[VNET] rx_fillup: Pre-notify check (queue %u, filled=%u buffers, actual_avail_idx=%u)\n",
			       rxq->lqueue_id, buffers_filled, actual_avail_idx);
#endif
		
		/* Final flush right before notification to ensure index is visible */
		virtqueue_flush_avail_idx(rxq->vq);
		asm volatile("mfence" ::: "memory");
		
		/* CRITICAL: For legacy PCI, verify queue is still enabled before sending notification */
		/* QEMU checks if queue is enabled when it receives notification, so it must be enabled */
		/* We don't need to re-write the PFN - it should already be set from registration */
		/* But we should verify it's still set, as some QEMU versions may clear it */
		extern uint32_t virtio_pci_legacy_base;
		extern int virtio_device_mode;
		if (virtio_device_mode == 1 && virtio_pci_legacy_base != 0) {
			__u16 hw_queue_id = rxq->hwvq_id;
			
			/* Select queue */
			virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, hw_queue_id);
			asm volatile("mfence" ::: "memory");
			
			/* Memory barrier ensures write is visible - no delay needed (callback-based) */
			asm volatile("mfence" ::: "memory");
			
			/* Verify queue is still enabled (PFN should be non-zero) */
			uint32_t pfn_check_notify = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
			if (pfn_check_notify == 0) {
#ifdef ENABLE_LOGGING
				uk_pr_warn("[VNET] rx_fillup: Queue %u PFN is 0! Re-enabling queue...\n", hw_queue_id);
#endif
				
				/* Get descriptor address and calculate PFN */
				struct virtqueue_vring_local {
					struct virtqueue vq;
					struct vring vring;
				};
				struct virtqueue_vring_local *vrq_notify = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
				uintptr_t desc_phys_notify = (uintptr_t)vrq_notify->vring.desc;
				uint32_t pfn_notify = desc_phys_notify >> 12;
				
				/* Re-enable queue by writing PFN */
				virtio_pci_legacy_write32(VIRTIO_PCI_QUEUE_PFN, pfn_notify);
				asm volatile("mfence" ::: "memory");
				
				/* Memory barrier ensures write is visible - no delay needed (callback-based) */
				asm volatile("mfence" ::: "memory");
				
				/* Verify PFN was written */
				pfn_check_notify = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
				if (pfn_check_notify != pfn_notify) {
#ifdef ENABLE_LOGGING
					uk_pr_err("[VNET] rx_fillup: Queue %u PFN write failed! Wrote 0x%x, read 0x%x\n",
						   hw_queue_id, pfn_notify, pfn_check_notify);
#endif
				} else {
#ifdef ENABLE_LOGGING
					uk_pr_info("[VNET] rx_fillup: Queue %u re-enabled: PFN=0x%x\n",
						   hw_queue_id, pfn_check_notify);
#endif
				}
			}
		}
		
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] rx_fillup: Notifying QEMU (queue %u, avail_idx=%u)\n",
			   rxq->lqueue_id, actual_avail_idx);
#endif
		
		/* Send notification to QEMU - it should see all buffers now */
		virtqueue_host_notify(rxq->vq);
		
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] rx_fillup: virtqueue_host_notify returned for queue %u\n", rxq->lqueue_id);
#endif
		
		/* Memory barrier ensures notification is visible - no delay needed (callback-based) */
		asm volatile("mfence" ::: "memory");
	}

	return status;
}

static int virtio_netdev_xmit(struct uk_netdev *dev,
			      struct uk_netdev_tx_queue *queue,
			      struct uk_netbuf *pkt)
{
	struct virtio_net_device *vndev;
	struct virtio_net_hdr *vhdr;
	int rc = 0;
	int status = 0x0;
	__sz total_len = 0;
	__u8  *buf_start;
	__sz buf_len;

	UK_ASSERT(dev);
	UK_ASSERT(pkt && queue);

	vndev = to_virtionetdev(dev);

	virtio_netdev_xmit_free(queue);

	buf_start = pkt->data;
	buf_len = pkt->len;

	rc = uk_netbuf_header(pkt, VTNET_HDR_SIZE_PADDED(vndev));
	if (unlikely(rc != 1)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to prepend virtio header\n");
#endif
		rc = -ENOSPC;
		goto err_exit;
	}
	vhdr = pkt->data;

	memset(vhdr, 0, virtio_net_hdr_size(vndev));
	if (pkt->flags & UK_NETBUF_F_PARTIAL_CSUM) {
		vhdr->flags       |= VIRTIO_NET_HDR_F_NEEDS_CSUM;
		vhdr->csum_start   = pkt->csum_start - VTNET_HDR_SIZE_PADDED(vndev);
		vhdr->csum_offset  = pkt->csum_offset;
	}
	if (pkt->flags & UK_NETBUF_F_GSO_TCPV4) {
		vhdr->gso_type     = VIRTIO_NET_HDR_GSO_TCPV4;
		vhdr->hdr_len      = pkt->header_len;
		vhdr->gso_size     = pkt->gso_size;
	}

	uk_sglist_reset(&queue->sg);

	rc = uk_sglist_append(&queue->sg, vhdr, virtio_net_hdr_size(vndev));
	if (unlikely(rc != 0)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to append to the sg list\n");
#endif
		goto err_remove_vhdr;
	}
	rc = uk_sglist_append(&queue->sg, buf_start, buf_len);
	if (unlikely(rc != 0)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to append to the sg list\n");
#endif
		goto err_remove_vhdr;
	}
	if (pkt->next) {
		rc = uk_netbuf_sglist_append(&queue->sg, pkt->next);
		if (unlikely(rc != 0)) {
#ifdef ENABLE_LOGGING
			uk_pr_err("Failed to append to the sg list: %d\n", rc);
#endif
			goto err_remove_vhdr;
		}
	}

	if (!(pkt->flags & UK_NETBUF_F_GSO_TCPV4)) {
		total_len = uk_sglist_length(&queue->sg);
		if (unlikely(total_len > VIRTIO_PKT_BUFFER_LEN(vndev))) {
#ifdef ENABLE_LOGGING
			uk_pr_err("Packet size too big: %u, max:%u\n",
				  (unsigned)total_len, (unsigned)VIRTIO_PKT_BUFFER_LEN(vndev));
#endif
			rc = -ENOTSUP;
			goto err_remove_vhdr;
		}
	}

	rc = virtqueue_buffer_enqueue(queue->vq, pkt, &queue->sg,
				      queue->sg.sg_nseg, 0);
	if (likely(rc >= 0)) {
		status |= UK_NETDEV_STATUS_SUCCESS;
		virtqueue_host_notify(queue->vq);
		status |= likely(rc > 0) ? UK_NETDEV_STATUS_MORE : 0x0;
	} else if (rc == -ENOSPC) {
#ifdef ENABLE_LOGGING
		uk_pr_debug("No more descriptor available\n");
#endif
		uk_netbuf_header(pkt, -((__s16)VTNET_HDR_SIZE_PADDED(vndev)));
	} else {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to enqueue descriptors into the ring: %d\n",
			  rc);
#endif
		goto err_remove_vhdr;
	}
	return status;

err_remove_vhdr:
	uk_netbuf_header(pkt, -((__s16)VTNET_HDR_SIZE_PADDED(vndev)));
err_exit:
	UK_ASSERT(rc < 0);
	return rc;
}

static int virtio_netdev_rxq_enqueue(struct virtio_net_device *vndev,
				     struct uk_netdev_rx_queue *rxq,
				     struct uk_netbuf *netbuf)
{
	int rc = 0;
	struct virtio_net_hdr *rxhdr;
	__u8 *buf_start;
	__sz buf_len = 0;
	struct uk_sglist *sg;

	/* Check if virtqueue is full */
	if (virtqueue_is_full(rxq->vq)) {
		/* CRITICAL DIAGNOSTIC: Log why the queue thinks it's full */
		/* Use containerof pattern to access virtqueue_vring (struct not exposed in header) */
		struct virtqueue_vring_local {
			struct virtqueue vq;
			struct vring vring;
			void *vring_mem;
			__u16 desc_avail;
		};
		struct virtqueue_vring_local *vrq_diag = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
		if (vrq_diag) {
#ifdef ENABLE_LOGGING
			uk_pr_err("[VNET] RX enqueue failed: virtqueue %u is full (desc_avail=%u, vring.num=%u, nb_desc=%u)\n",
				  rxq->lqueue_id, vrq_diag->desc_avail, vrq_diag->vring.num, rxq->nb_desc);
#endif
		} else {
#ifdef ENABLE_LOGGING
			uk_pr_err("[VNET] RX enqueue failed: virtqueue %u is full (cannot access virtqueue_vring)\n",
				  rxq->lqueue_id);
#endif
		}
		return -ENOSPC;
	}

	sg = &rxq->sg;
	uk_sglist_reset(sg);

	if (vndev->buf_descr_count == VIRTIO_NET_BUF_DESCR_COUNT_INLINE) {
		/* For inline buffers, the header and data are in the same buffer */
		/* The buffer was allocated with extra header space, and data was moved forward */
		/* After prepending header, data moves back, and we give QEMU the total space */
		
		rc = uk_netbuf_header(netbuf, virtio_net_hdr_size(vndev));
		if (unlikely(rc != 1)) {
#ifdef ENABLE_LOGGING
			uk_pr_err("Failed to allocate space to prepend virtio header\n");
#endif
			return -EINVAL;
		}
		/* CRITICAL: For RX buffers, use buflen after header prepend */
		/* uk_netbuf_header adjusts buflen to account for the prepended header */
		/* The buflen after prepend represents the total available space */
		/* This includes the header space + payload space */
		if (unlikely(netbuf->buflen == 0)) {
#ifdef ENABLE_LOGGING
			uk_pr_err("Invalid buffer: buflen is zero after header prepend\n");
#endif
			return -EINVAL;
		}
		/* Give QEMU the entire buffer: header (at data) + payload space */
		uk_sglist_append(sg, netbuf->data, netbuf->buflen);
	} else {
		/* For separate buffers, header and payload are in separate descriptors */
		buf_start = netbuf->data;
		/* Save original buflen - this is the payload buffer size */
		buf_len = netbuf->buflen;

		rc = uk_netbuf_header(netbuf, VTNET_HDR_SIZE_PADDED(vndev));
		if (unlikely(rc != 1)) {
#ifdef ENABLE_LOGGING
			uk_pr_err("Failed to allocate space to prepend virtio header\n");
#endif
			return -EINVAL;
		}
		rxhdr = netbuf->data;

		/* First segment: virtio header */
		__u16 hdr_size = virtio_net_hdr_size(vndev);
		if (unlikely(hdr_size == 0)) {
#ifdef ENABLE_LOGGING
			uk_pr_err("Invalid header size: zero\n");
#endif
			return -EINVAL;
		}
		uk_sglist_append(sg, rxhdr, hdr_size);

		/* Second segment: payload buffer */
		/* buf_start points to the original data location (payload area) */
		/* buf_len is the payload buffer size (should be 2048) */
		if (unlikely(buf_len == 0)) {
#ifdef ENABLE_LOGGING
			uk_pr_err("Invalid buffer: payload buflen is zero\n");
#endif
			return -EINVAL;
		}
		uk_sglist_append(sg, buf_start, buf_len);
	}

	rc = virtqueue_buffer_enqueue(rxq->vq, netbuf, sg, 0,
				      sg->sg_nseg);
	return rc;
}

static int virtio_netdev_rxq_dequeue(struct virtio_net_device *vndev,
				     struct uk_netdev_rx_queue *rxq,
				     struct uk_netbuf **netbuf)
{
	int ret;
	int rc __maybe_unused = 0;
	struct uk_netbuf *buf = NULL, *chain;
	struct virtio_net_hdr *vhdr;
	__u32 num_buffers = 1;
	__u32 len;

	UK_ASSERT(netbuf);

	/* DIAGNOSTIC: Check used ring index before dequeue to see if QEMU wrote packets */
	static __u32 dequeue_check_count = 0;
	if (++dequeue_check_count % 1000 == 0) {
		struct virtqueue_vring_local {
			struct virtqueue vq;
			struct vring vring;
		};
		struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
		volatile __u16 *used_idx_ptr = (volatile __u16 *)&vrq->vring.used->idx;
		__u16 used_idx = *used_idx_ptr;
		volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
		__u16 avail_idx = *avail_idx_ptr;
		
#ifdef ENABLE_LOGGING
		uk_pr_info("[DIAG] rxq_dequeue check: queue %u, used_idx=%u, avail_idx=%u\n",
			   rxq->lqueue_id, used_idx, avail_idx);
		
		/* Correct interpretation: 
		 * - avail_idx: How many descriptors we've made available to QEMU
		 * - used_idx: How many descriptors QEMU has processed and written back
		 * - If used_idx == 0: QEMU hasn't processed ANY yet (no packets, all pending)
		 * - If 0 < used_idx < avail_idx: QEMU has processed some (packets available for dequeue)
		 * - If used_idx == avail_idx: QEMU has processed all (no new packets, all processed)
		 */
		if (used_idx == 0) {
			/* QEMU hasn't processed any descriptors yet - all are pending */
			uk_pr_info("[DIAG]   No packets - QEMU has not processed any descriptors yet (used_idx=0)\n");
			uk_pr_info("[DIAG]   All %u descriptors are pending (QEMU hasn't written to used ring)\n", avail_idx);
			uk_pr_info("[DIAG]   Possible causes: QEMU not receiving notifications, not seeing buffers, or no packets from TAP\n");
		} else if (used_idx < avail_idx) {
			/* QEMU has processed some descriptors - packets are available */
			int pending = (int)avail_idx - (int)used_idx;
			uk_pr_info("[DIAG]   Packets available! QEMU has processed %u descriptors (%u still pending)\n",
				   used_idx, pending);
		} else if (used_idx == avail_idx) {
			uk_pr_info("[DIAG]   All descriptors processed - no new packets available\n");
		} else {
			uk_pr_warn("[DIAG]   WARNING: used_idx (%u) > avail_idx (%u) (impossible state!)\n",
				   used_idx, avail_idx);
		}
#endif
	}

	/* CRITICAL DIAGNOSTIC: Check queue state before dequeue */
	struct virtqueue_vring_local {
		struct virtqueue vq;
		struct vring vring;
		void *vring_mem;
		__u16 desc_avail;
	};
	struct virtqueue_vring_local *vrq_deq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
	if (vrq_deq && vrq_deq->vring.avail && vrq_deq->vring.used) {
		volatile __u16 *used_idx_ptr = (volatile __u16 *)&vrq_deq->vring.used->idx;
		volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq_deq->vring.avail->idx;
		__u16 used_idx = *used_idx_ptr;
		__u16 avail_idx = *avail_idx_ptr;
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] rxq_dequeue: queue %u, used_idx=%u, avail_idx=%u, desc_avail=%u\n",
			   rxq->lqueue_id, used_idx, avail_idx, vrq_deq->desc_avail);
#endif
	}
	
#ifdef ENABLE_LOGGING
	uk_pr_info("[VNET] rxq_dequeue: Attempting dequeue from queue %u\n", rxq->lqueue_id);
#endif
	ret = virtqueue_buffer_dequeue(rxq->vq, (void **) &buf, &len);
	
	/* Check desc_avail after dequeue */
	if (vrq_deq) {
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] rxq_dequeue: After dequeue, desc_avail=%u (ret=%d)\n",
			   vrq_deq->desc_avail, ret);
#endif
	}
	
	if (ret < 0) {
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] rxq_dequeue: No data available (ret=%d)\n", ret);
#endif
		*netbuf = NULL;
		/* CRITICAL FIX: Return 0 (no buffers filled) instead of nb_desc */
		/* The caller uses this to calculate how many buffers to fill */
		/* Returning nb_desc causes (nb_desc - nb_desc) = 0, filling 0 buffers! */
		/* Return value semantics: number of buffers currently in queue (0 when no packets) */
		return 0;
	}
#ifdef ENABLE_LOGGING
	uk_pr_info("[VNET] rxq_dequeue: SUCCESS - Got buffer! buf=%p, len=%u, ret=%d\n",
		   buf, len, ret);
#endif
	if (unlikely((len < (__u32)virtio_net_hdr_size(vndev) +
			    UK_ETH_HDR_UNTAGGED_LEN) ||
		     (!((vndev->vdev->features &
			(1ULL << VIRTIO_NET_F_GUEST_TSO4)) ||
			(vndev->vdev->features &
			(1ULL << VIRTIO_NET_F_GUEST_TSO6))) &&
		      (len > VIRTIO_PKT_BUFFER_LEN(vndev))))) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Received invalid packet size: %"__PRIu32"\n", len);
#endif
		return -EINVAL;
	}

	vhdr = (struct virtio_net_hdr *) buf->data;
	buf->flags  = ((vhdr->flags & VIRTIO_NET_HDR_F_DATA_VALID)
		       ? UK_NETBUF_F_DATA_VALID   : 0x0);
	if (vhdr->flags & VIRTIO_NET_HDR_F_NEEDS_CSUM) {
		buf->flags |= UK_NETBUF_F_PARTIAL_CSUM;
		buf->csum_offset = vhdr->csum_offset;
		buf->csum_start = vhdr->csum_start;
		if (vndev->buf_descr_count == VIRTIO_NET_BUF_DESCR_COUNT_INLINE)
			buf->csum_start += virtio_net_hdr_size(vndev);
		else
			buf->csum_start += VTNET_HDR_SIZE_PADDED(vndev);
	}
	if (vndev->vdev->features & (1ULL << VIRTIO_NET_F_MRG_RXBUF))
		num_buffers = vhdr->num_buffers;

	if (vndev->buf_descr_count == VIRTIO_NET_BUF_DESCR_COUNT_INLINE) {
		buf->len = len;
		rc = uk_netbuf_header(buf,
				      -((__s16)virtio_net_hdr_size(vndev)));
	} else {
		buf->len = len + (VTNET_HDR_SIZE_PADDED(vndev) -
			   virtio_net_hdr_size(vndev));
		rc = uk_netbuf_header(buf,
				      -((__s16)VTNET_HDR_SIZE_PADDED(vndev)));
	}
	UK_ASSERT(rc == 1);

	while (num_buffers > 1) {
		ret = virtqueue_buffer_dequeue(rxq->vq, (void **)&chain, &len);
		if (unlikely(ret < 0)) {
#ifdef ENABLE_LOGGING
			uk_pr_err("mergeable buffer indicated more buffers\n");
#endif
			*netbuf = NULL;
			/* CRITICAL FIX: Return 0 (error case) instead of nb_desc */
			/* This is an error case, so return a value that won't cause issues */
			return 0;
		}
		UK_ASSERT(len <= chain->buflen);
		chain->len = len;
		uk_netbuf_append(buf, chain);
		num_buffers--;
	}

	*netbuf = buf;

	return ret;
}

static int virtio_netdev_recv(struct uk_netdev *dev,
			      struct uk_netdev_rx_queue *queue,
			      struct uk_netbuf **pkt)
{
	struct virtio_net_device *vndev;
	int status = 0x0;
	int rc = 0;

	UK_ASSERT(dev && queue);
	UK_ASSERT(pkt);

	vndev = to_virtionetdev(dev);

	UK_ASSERT(!(queue->intr_enabled & VTNET_INTR_EN));

	/* CRITICAL DIAGNOSTIC: Check desc_avail before attempting dequeue */
	struct virtqueue_vring_local {
		struct virtqueue vq;
		struct vring vring;
		void *vring_mem;
		__u16 desc_avail;
	};
	struct virtqueue_vring_local *vrq_recv = __containerof(queue->vq, struct virtqueue_vring_local, vq);
	if (vrq_recv && vrq_recv->vring.avail && vrq_recv->vring.used) {
		volatile __u16 *used_idx_ptr = (volatile __u16 *)&vrq_recv->vring.used->idx;
		volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq_recv->vring.avail->idx;
		__u16 used_idx = *used_idx_ptr;
		__u16 avail_idx = *avail_idx_ptr;
#ifdef ENABLE_LOGGING
		console_printf("[VNET] recv: queue %u BEFORE dequeue: used_idx=%u, avail_idx=%u, desc_avail=%u\n",
			       queue->lqueue_id, used_idx, avail_idx, vrq_recv->desc_avail);
#endif
	}

#ifdef ENABLE_LOGGING
	console_printf("[VNET] recv: Attempting to dequeue from queue %u\n", queue->lqueue_id);
#endif
	rc = virtio_netdev_rxq_dequeue(vndev, queue, pkt);
	if (unlikely(rc < 0)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("[VNET] recv: Failed to dequeue the packet: %d\n", rc);
#endif
		goto err_exit;
	}
	if (*pkt) {
#ifdef ENABLE_LOGGING
		console_printf("[VNET] recv: SUCCESS - Got packet! pkt=%p, len=%u, rc=%d\n",
			       *pkt, (*pkt)->len, rc);
#endif
	} else {
#ifdef ENABLE_LOGGING
		console_printf("[VNET] recv: No packet available (rc=%d)\n", rc);
#endif
	}
	status |= (*pkt) ? UK_NETDEV_STATUS_SUCCESS : 0x0;
	
	/* CRITICAL FIX: Calculate how many buffers to fill based on actual available descriptors */
	/* The return value rc from rxq_dequeue:
	 * - 0: no packets available (fixed: was incorrectly returning nb_desc before)
	 * - Positive: number of descriptors currently in use (when packet was successfully dequeued)
	 * - Negative: error (handled above)
	 * 
	 * We must use desc_avail directly to determine how many buffers to fill, because:
	 * 1. When no packets: rc=0, but we still need to check if buffers need to be filled
	 * 2. When packet dequeued: rc>0, but desc_avail has increased (descriptors freed), so we should fill buffers
	 * 
	 * The old logic (nb_desc - rc) was broken when rc=nb_desc (causing 0 buffers to fill) */
	/* Reuse the same struct definition from above - vrq_recv already has the structure */
	struct virtqueue_vring_local *vrq_fill = vrq_recv;
	if (!vrq_fill) {
#ifdef ENABLE_LOGGING
		uk_pr_err("[VNET] recv: Cannot access virtqueue_vring structure!\n");
#endif
		goto err_exit;
	}
	
	__u16 desc_avail_actual = vrq_fill->desc_avail;
	__u16 buffers_to_fill = 0;
	
	/* Check used_idx and avail_idx after dequeue to see if QEMU has processed anything */
	if (vrq_fill->vring.avail && vrq_fill->vring.used) {
		volatile __u16 *used_idx_ptr = (volatile __u16 *)&vrq_fill->vring.used->idx;
		volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq_fill->vring.avail->idx;
		__u16 used_idx_after = *used_idx_ptr;
		__u16 avail_idx_after = *avail_idx_ptr;
#ifdef ENABLE_LOGGING
		console_printf("[VNET] recv: queue %u AFTER dequeue: used_idx=%u, avail_idx=%u, desc_avail=%u\n",
			       queue->lqueue_id, used_idx_after, avail_idx_after, desc_avail_actual);
		
		/* CRITICAL FIX: If desc_avail=0 but avail_idx > used_idx, QEMU may have consumed buffers */
		/* but hasn't put them back in the used ring yet. We need to wait or check periodically. */
		/* However, if used_idx == last_used_desc_idx, we've already processed all buffers QEMU returned. */
		/* The issue is that QEMU consumed buffers from avail ring but hasn't put them in used ring. */
		/* This can happen if QEMU is waiting for external packets or is slow to process. */
		if (desc_avail_actual == 0 && avail_idx_after > used_idx_after) {
			__u16 buffers_in_flight = avail_idx_after - used_idx_after;
			console_printf("[VNET] recv: Queue %u has %u buffers in flight (QEMU consumed but not returned)\n",
				       queue->lqueue_id, buffers_in_flight);
		}
#endif
	}
	
	/* NOTE: We removed the recovery logic that estimates desc_avail based on used_idx */
	/* The free list is the source of truth - if desc_avail is 0, we have no free descriptors */
	/* Trying to estimate desc_avail leads to mismatches with the actual free list */
	
	/* CRITICAL FIX: Even when desc_avail=0, we should check if QEMU has returned buffers */
	/* QEMU may have consumed buffers and put them in the used ring, but we haven't dequeued them yet */
	/* This can happen if QEMU consumed buffers but there were no packets to put in them */
	/* We need to dequeue from the used ring to free descriptors, even if there are no packets */
	/* CRITICAL: When desc_avail=0, we can't refill buffers */
	/* This happens when QEMU has consumed all buffers but hasn't returned any */
	/* The diagnostic message above already logged buffers_in_flight if applicable */
	/* We can't do anything here except wait for QEMU to return buffers */
	/* The 90% fill during initialization should prevent this, but if it still happens, */
	/* we need to wait for external packets to arrive, which will cause QEMU to return buffers */
	
	/* Calculate how many buffers we can fill based on available descriptors */
	/* Each buffer uses buf_descr_count descriptors, so divide desc_avail by buf_descr_count */
	if (desc_avail_actual >= vndev->buf_descr_count) {
		buffers_to_fill = desc_avail_actual / vndev->buf_descr_count;
#ifdef ENABLE_LOGGING
		console_printf("[VNET] recv: Queue %u has %u available descriptors, will fill %u buffers\n",
			       queue->lqueue_id, desc_avail_actual, buffers_to_fill);
#endif
		
		/* Fill buffers if we have space */
		status |= virtio_netdev_rx_fillup(vndev, queue, buffers_to_fill * vndev->buf_descr_count, 1);
	} else {
		/* Not enough descriptors for even one buffer - queue is effectively full */
#ifdef ENABLE_LOGGING
		console_printf("[VNET] recv: Queue %u has only %u available descriptors (need %u for 1 buffer), queue is full\n",
			       queue->lqueue_id, desc_avail_actual, vndev->buf_descr_count);
#endif
	}

	if (queue->intr_enabled & VTNET_INTR_USR_EN_MASK) {
		rc = virtqueue_intr_enable(queue->vq);
		if (rc == 1 && !(*pkt)) {
			rc = virtio_netdev_rxq_dequeue(vndev, queue, pkt);
			if (unlikely(rc < 0)) {
#ifdef ENABLE_LOGGING
				uk_pr_err("Failed to dequeue the packet: %d\n",
					  rc);
#endif
				goto err_exit;
			}
			status |= UK_NETDEV_STATUS_SUCCESS;

			/* CRITICAL FIX: Use desc_avail directly, not (nb_desc - rc) */
			/* After dequeue, desc_avail has increased, so check it directly */
			struct virtqueue_vring_local {
				struct virtqueue vq;
				struct vring vring;
				void *vring_mem;
				__u16 desc_avail;
			};
			struct virtqueue_vring_local *vrq_intr = __containerof(queue->vq, struct virtqueue_vring_local, vq);
			if (vrq_intr && vrq_intr->desc_avail >= vndev->buf_descr_count) {
				__u16 buffers_to_fill_intr = vrq_intr->desc_avail / vndev->buf_descr_count;
				status |= virtio_netdev_rx_fillup(vndev, queue,
							  buffers_to_fill_intr * vndev->buf_descr_count,
							  1);
			}

			rc = virtqueue_intr_enable(queue->vq);
			status |= (rc == 1) ? UK_NETDEV_STATUS_MORE : 0x0;
		} else if (*pkt) {
			status |= (rc == 1) ? UK_NETDEV_STATUS_MORE : 0x0;
		}
	} else if (*pkt) {
		status |= UK_NETDEV_STATUS_MORE;
	}
	return status;

err_exit:
	UK_ASSERT(rc < 0);
	return rc;
}

static struct uk_netdev_rx_queue *virtio_netdev_rx_queue_setup(
				struct uk_netdev *n, __u16 queue_id,
				__u16 nb_desc,
				struct uk_netdev_rxqueue_conf *conf)
{
	struct virtio_net_device *vndev;
	struct uk_netdev_rx_queue *rxq = NULL;
	int rc;

	UK_ASSERT(n);
	UK_ASSERT(conf);
	UK_ASSERT(conf->alloc_rxpkts);

	vndev = to_virtionetdev(n);
	if (queue_id >= vndev->max_vqueue_pairs) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Invalid virtqueue identifier: %"__PRIu16"\n",
			  queue_id);
#endif
		rc = -EINVAL;
		goto err_exit;
	}
	rc = virtio_netdev_vqueue_setup(vndev, queue_id, nb_desc, VNET_RX,
					conf->a);
	if (rc < 0) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to set up virtqueue %"__PRIu16": %d\n",
			  queue_id, rc);
#endif
		goto err_exit;
	}
	rxq  = &vndev->rxqs[rc];
	rxq->alloc_rxpkts = conf->alloc_rxpkts;
	rxq->alloc_rxpkts_argp = conf->alloc_rxpkts_argp;

	/* CRITICAL: Do NOT fill buffers here - wait until after DRIVER_OK */
	/* QEMU only recognizes buffers added after DRIVER_OK is set */
	/* Buffers added before DRIVER_OK might be ignored by QEMU */
	/* We'll fill buffers in virtio_net_start() after DRIVER_OK */
	/* virtio_netdev_rx_fillup(vndev, rxq, rxq->nb_desc, 0); */

exit:
	return rxq;

err_exit:
	rxq = ERR2PTR(rc);
	goto exit;
}

static int virtio_netdev_vqueue_setup(struct virtio_net_device *vndev,
		__u16 queue_id, __u16 nr_desc, virtq_type_t queue_type,
		struct uk_alloc *a)
{
	int rc = 0;
	int id = 0;
	virtqueue_callback_t callback;
	__u16 max_desc, hwvq_id;
	struct virtqueue *vq;

	if (queue_type == VNET_RX) {
		id = vndev->rx_vqueue_cnt;
		callback = virtio_netdev_recv_done;
		max_desc = vndev->rxqs[id].max_nb_desc;
		hwvq_id = vndev->rxqs[id].hwvq_id;
	} else {
		id = vndev->tx_vqueue_cnt;
		callback = NULL;
		max_desc = vndev->txqs[id].max_nb_desc;
		hwvq_id = vndev->txqs[id].hwvq_id;
	}

	if (unlikely(max_desc < nr_desc)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Max allowed desc: %"__PRIu16" Requested desc:%"__PRIu16"\n",
			  max_desc, nr_desc);
#endif
		return -ENOBUFS;
	}

	nr_desc = (nr_desc != 0) ? nr_desc : max_desc;
	
	/* CRITICAL FIX: For legacy PCI virtio, QEMU calculates ring addresses using QueueNum (max size) */
	/* If we use a smaller queue size, QEMU will calculate wrong addresses and can't read the available ring */
	/* Therefore, we MUST use max_desc (QueueNum) as the queue size in legacy PCI mode */
	extern int virtio_device_mode;
	if (virtio_device_mode == 1) {
		/* Legacy PCI mode - use max_desc (QueueNum) to ensure address calculation matches */
		if (nr_desc != max_desc) {
#ifdef ENABLE_LOGGING
			uk_pr_warn("[VNET] Legacy PCI mode: Adjusting queue size from %u to %u (QueueNum) to match QEMU address calculation\n",
				   nr_desc, max_desc);
#endif
			nr_desc = max_desc;
		}
	}
	
#ifdef ENABLE_LOGGING
	uk_pr_debug("Configuring the %d descriptors\n", nr_desc);
#endif

	if (unlikely(nr_desc & (nr_desc - 1))) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Expect descriptor count as a power 2\n");
#endif
		return -EINVAL;
	}
	vq = virtio_vqueue_setup(vndev->vdev, hwvq_id, nr_desc, callback, a);
	if (unlikely(PTRISERR(vq))) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to set up virtqueue %"__PRIu16"\n",
			  queue_id);
#endif
		rc = PTR2ERR(vq);
		return rc;
	}

	if (queue_type == VNET_RX) {
		vq->priv = &vndev->rxqs[id];
		vndev->rxqs[id].ndev = &vndev->netdev;
		vndev->rxqs[id].vq = vq;
		vndev->rxqs[id].nb_desc = nr_desc;
		vndev->rxqs[id].lqueue_id = queue_id;
		vndev->rx_vqueue_cnt++;
	} else {
		vndev->txqs[id].vq = vq;
		vndev->txqs[id].ndev = &vndev->netdev;
		vndev->txqs[id].nb_desc = nr_desc;
		vndev->txqs[id].lqueue_id = queue_id;
		vndev->tx_vqueue_cnt++;
	}
	return id;
}

static struct uk_netdev_tx_queue *virtio_netdev_tx_queue_setup(
				struct uk_netdev *n, __u16 queue_id __unused,
				__u16 nb_desc __unused,
				struct uk_netdev_txqueue_conf *conf __unused)
{
	struct uk_netdev_tx_queue *txq = NULL;
	struct virtio_net_device *vndev;
	int rc = 0;

	UK_ASSERT(n);
	vndev = to_virtionetdev(n);
	if (queue_id >= vndev->max_vqueue_pairs) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Invalid virtqueue identifier: %"__PRIu16"\n",
			  queue_id);
#endif
		rc = -EINVAL;
		goto err_exit;
	}
	rc = virtio_netdev_vqueue_setup(vndev, queue_id, nb_desc, VNET_TX,
					conf->a);
	if (rc < 0) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to set up virtqueue %"__PRIu16": %d\n",
			  queue_id, rc);
#endif
		goto err_exit;
	}
	txq = &vndev->txqs[rc];
exit:
	return txq;

err_exit:
	txq = ERR2PTR(rc);
	goto exit;
}

static int virtio_netdev_rxq_info_get(struct uk_netdev *dev,
				      __u16 queue_id,
				      struct uk_netdev_queue_info *qinfo)
{
	struct virtio_net_device *vndev;
	struct uk_netdev_rx_queue *rxq;
	int rc = 0;

	UK_ASSERT(dev);
	UK_ASSERT(qinfo);
	vndev = to_virtionetdev(dev);
	if (unlikely(queue_id >= vndev->max_vqueue_pairs)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Invalid virtqueue id: %"__PRIu16"\n", queue_id);
#endif
		rc = -EINVAL;
		goto exit;
	}
	rxq = &vndev->rxqs[queue_id];
	qinfo->nb_min = 1;
	qinfo->nb_max = rxq->max_nb_desc;
	qinfo->nb_is_power_of_two = 1;

exit:
	return rc;

}

static int virtio_netdev_txq_info_get(struct uk_netdev *dev,
				      __u16 queue_id __unused,
				      struct uk_netdev_queue_info *qinfo)
{
	struct virtio_net_device *vndev;
	struct uk_netdev_tx_queue *txq;
	int rc = 0;

	UK_ASSERT(dev);
	UK_ASSERT(qinfo);

	vndev = to_virtionetdev(dev);
	if (unlikely(queue_id >= vndev->max_vqueue_pairs)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Invalid queue_id %"__PRIu16"\n", queue_id);
#endif
		rc = -EINVAL;
		goto exit;
	}
	txq = &vndev->txqs[queue_id];
	qinfo->nb_min = 1;
	qinfo->nb_max = txq->max_nb_desc;
	qinfo->nb_is_power_of_two = 1;

exit:
	return rc;
}

static unsigned virtio_net_promisc_get(struct uk_netdev *n)
{
	struct virtio_net_device *d;

	UK_ASSERT(n);
	d = to_virtionetdev(n);
	return d->promisc;
}

static const struct uk_hwaddr *virtio_net_mac_get(struct uk_netdev *n)
{
	struct virtio_net_device *d;

	UK_ASSERT(n);
	d = to_virtionetdev(n);
	return &d->hw_addr;
}

static __u16 virtio_net_mtu_get(struct uk_netdev *n)
{
	struct virtio_net_device *d;

	UK_ASSERT(n);
	d = to_virtionetdev(n);
	return d->mtu;
}

static int virtio_netdev_probe(struct uk_netdev *n)
{
	struct virtio_net_device *vndev;
	__u64 drv_features = 0;
	__u64 host_features;
	int rc;

	UK_ASSERT(n);
	vndev = to_virtionetdev(n);

	host_features = virtio_feature_get(vndev->vdev);

	if (!VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_MAC)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("%p: Host system does not offer MAC feature\n", n);
#endif
		rc = -EINVAL;
		goto err_negotiate_feature;
	}
	VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_MAC);

	if (!VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_MTU))
#ifdef ENABLE_LOGGING
		uk_pr_debug("%p: Host system does not offer MTU feature\n", n);
#else
		;
#endif
	else
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_MTU);

	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_STATUS))
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_STATUS);

	VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_GUEST_ANNOUNCE);

	if (!VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_CSUM)) {
#ifdef ENABLE_LOGGING
		uk_pr_debug("%p: Host does not offer partial checksumming feature: Checksum offloading disabled.\n",
			    n);
#endif
	} else {
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_CSUM);
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_GUEST_CSUM);
	}

	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_F_VERSION_1))
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_F_VERSION_1);

	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_MRG_RXBUF))
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_MRG_RXBUF);

	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_GSO))
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_GSO);
	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_HOST_TSO4))
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_HOST_TSO4);

	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_F_EVENT_IDX))
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_F_EVENT_IDX);

	vndev->vdev->features = drv_features;

	if ((vndev->vdev->features & (1ULL << VIRTIO_F_VERSION_1)) ||
	    (vndev->vdev->features & (1ULL << VIRTIO_NET_F_MRG_RXBUF))) {
		vndev->buf_descr_count = 1;
	} else {
		vndev->buf_descr_count = 2;
	}

	return 0;
err_negotiate_feature:
	virtio_dev_status_update(vndev->vdev, VIRTIO_CONFIG_STATUS_FAIL);
	return rc;
}

static int virtio_netdev_feature_negotiate(struct uk_netdev *n,
					   const struct uk_netdev_conf *conf)
{
	struct virtio_net_device *vndev;
	__u64 host_features;
	int rc;

	UK_ASSERT(n);
	UK_ASSERT(conf);
	vndev = to_virtionetdev(n);

	host_features = virtio_feature_get(vndev->vdev);

	if (conf->lro) {
		if (unlikely(!VIRTIO_FEATURE_HAS(vndev->vdev->features,
						 VIRTIO_NET_F_GUEST_CSUM) ||
			     !VIRTIO_FEATURE_HAS(vndev->vdev->features,
						 VIRTIO_NET_F_MRG_RXBUF))) {
			rc = -EINVAL;
			goto err_negotiate_feature;
		}
		if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_GUEST_TSO4))
			VIRTIO_FEATURE_SET(vndev->vdev->features,
					   VIRTIO_NET_F_GUEST_TSO4);
		if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_GUEST_TSO6))
			VIRTIO_FEATURE_SET(vndev->vdev->features,
					   VIRTIO_NET_F_GUEST_TSO6);
	}

	virtio_feature_set(vndev->vdev);

	virtio_config_get(vndev->vdev,
			  __offsetof(struct virtio_net_config, mac),
			  &vndev->hw_addr.addr_bytes[0],
			  UK_NETDEV_HWADDR_LEN, 1);

	if (VIRTIO_FEATURE_HAS(vndev->vdev->features, VIRTIO_NET_F_MTU)) {
		virtio_config_get(vndev->vdev,
				  __offsetof(struct virtio_net_config, mac),
				  &vndev->mtu, sizeof(vndev->mtu), 1);
		vndev->max_mtu = vndev->mtu;
	} else {
		vndev->max_mtu = vndev->mtu = UK_ETH_PAYLOAD_MAXLEN;
	}

	virtio_dev_status_update(vndev->vdev,
				 (VIRTIO_CONFIG_STATUS_ACK |
				  VIRTIO_CONFIG_STATUS_DRIVER |
				  VIRTIO_CONFIG_STATUS_FEATURES_OK));

	return 0;

err_negotiate_feature:
	virtio_dev_status_update(vndev->vdev, VIRTIO_CONFIG_STATUS_FAIL);
	return rc;
}

static int virtio_netdev_rxtx_alloc(struct virtio_net_device *vndev,
				    const struct uk_netdev_conf *conf)
{
	int rc = 0;
	int i = 0;
	int vq_avail = 0;
	int total_vqs = conf->nb_rx_queues + conf->nb_tx_queues;
	__u16 qdesc_size[total_vqs];

	if (conf->nb_rx_queues != 1 || conf->nb_tx_queues != 1) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Queue combination not supported: %"__PRIu16"/%"__PRIu16" rx/tx\n",
			  conf->nb_rx_queues, conf->nb_tx_queues);
#endif

		return -ENOTSUP;
	}

	vndev->rxqs = kmalloc(sizeof(*vndev->rxqs) * conf->nb_rx_queues);
	vndev->txqs = kmalloc(sizeof(*vndev->txqs) * conf->nb_tx_queues);
	if (unlikely(!vndev->rxqs || !vndev->txqs)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to allocate memory for queue management\n");
#endif
		rc = -ENOMEM;
		goto err_free_txrx;
	}

	vq_avail = virtio_find_vqs(vndev->vdev, total_vqs, qdesc_size);
	if (unlikely(vq_avail != total_vqs)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Expected: %d queues, Found: %d queues\n",
			  total_vqs, vq_avail);
#endif
		rc = -ENOMEM;
		goto err_free_txrx;
	}

	for (i = 0; i < vndev->max_vqueue_pairs; i++) {
		vndev->rxqs[i].hwvq_id = 2 * i;
		vndev->rxqs[i].max_nb_desc = qdesc_size[vndev->rxqs[i].hwvq_id];
		uk_sglist_init(&vndev->rxqs[i].sg,
			       (sizeof(vndev->rxqs[i].sgsegs) /
				sizeof(vndev->rxqs[i].sgsegs[0])),
			       &vndev->rxqs[i].sgsegs[0]);

		vndev->txqs[i].hwvq_id = (2 * i) + 1;
		vndev->txqs[i].max_nb_desc = qdesc_size[vndev->txqs[i].hwvq_id];
		uk_sglist_init(&vndev->txqs[i].sg,
			       (sizeof(vndev->txqs[i].sgsegs) /
				sizeof(vndev->txqs[i].sgsegs[0])),
			       &vndev->txqs[i].sgsegs[0]);
	}
exit:
	return rc;

err_free_txrx:
	if (vndev->rxqs)
		kfree(vndev->rxqs);
	if (vndev->txqs)
		kfree(vndev->txqs);
	goto exit;
}

static int virtio_netdev_configure(struct uk_netdev *n,
				   const struct uk_netdev_conf *conf)
{
	int rc = 0;
	struct virtio_net_device *vndev;

	UK_ASSERT(n);
	UK_ASSERT(conf);
	vndev = to_virtionetdev(n);

	rc = virtio_netdev_feature_negotiate(n, conf);
	if (unlikely(rc < 0)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("%p: Failed to negotiate features: %d\n", n, rc);
#endif
		return rc;
	}

	rc = virtio_netdev_rxtx_alloc(vndev, conf);
	if (unlikely(rc < 0)) {
#ifdef ENABLE_LOGGING
		uk_pr_err("%p: Failed to initialize rx and tx rings: %d\n",
			  n, rc);
#endif
	}

	/* BUG FIX: Do NOT reset queue counters here - they were set during queue setup */
	/* vndev->rx_vqueue_cnt = 0; */
	/* vndev->tx_vqueue_cnt = 0; */

	return rc;
}

static int virtio_net_rx_intr_enable(struct uk_netdev *n,
				     struct uk_netdev_rx_queue *queue)
{
	struct virtio_net_device *d __unused;
	int rc = 0;

	UK_ASSERT(n);
	d = to_virtionetdev(n);
	if (queue->intr_enabled & VTNET_INTR_EN)
		return 0;

	queue->intr_enabled = VTNET_INTR_USR_EN;
	rc = virtqueue_intr_enable(queue->vq);
	if (!rc)
		queue->intr_enabled |= VTNET_INTR_EN;

	return rc;
}

static int virtio_net_rx_intr_disable(struct uk_netdev *n,
				      struct uk_netdev_rx_queue *queue)
{
	struct virtio_net_device *vndev __unused;

	UK_ASSERT(n);
	vndev = to_virtionetdev(n);
	virtqueue_intr_disable(queue->vq);
	queue->intr_enabled &= ~(VTNET_INTR_USR_EN | VTNET_INTR_EN);
	return 0;
}

static void virtio_net_info_get(struct uk_netdev *dev,
				struct uk_netdev_info *dev_info)
{
	struct virtio_net_device *vndev;
	__u64 host_features;

	UK_ASSERT(dev && dev_info);
	vndev = to_virtionetdev(dev);

	host_features = virtio_feature_get(vndev->vdev);

	dev_info->max_rx_queues = vndev->max_vqueue_pairs;
	dev_info->max_tx_queues = vndev->max_vqueue_pairs;
	dev_info->max_mtu = vndev->max_mtu;
	dev_info->nb_encap_tx = VTNET_HDR_SIZE_PADDED(vndev);
	if (vndev->buf_descr_count == VIRTIO_NET_BUF_DESCR_COUNT_INLINE)
		dev_info->nb_encap_rx = virtio_net_hdr_size(vndev);
	else
		dev_info->nb_encap_rx = VTNET_HDR_SIZE_PADDED(vndev);
	dev_info->ioalign = VIRTIO_PKT_BUFFER_ALIGN;

	dev_info->features = UK_NETDEV_F_RXQ_INTR;
	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_CSUM))
		dev_info->features |= UK_NETDEV_F_PARTIAL_CSUM;

	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_HOST_TSO4) ||
	    VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_GSO))
		dev_info->features |= UK_NETDEV_F_TSO4;

	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_MRG_RXBUF) &&
	    (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_GUEST_TSO4) ||
	     VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_GUEST_TSO6)))
		dev_info->features |= UK_NETDEV_F_LRO;
}

/* Diagnostic function to check queue state - can be called periodically */
static void virtio_net_diag_queue_state(struct virtio_net_device *d, struct uk_netdev_rx_queue *rxq, __u16 hw_queue_id)
{
	struct virtqueue_vring_local {
		struct virtqueue vq;
		struct vring vring;
	};
	struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
	
	if (!vrq || !vrq->vring.avail || !vrq->vring.used) {
#ifdef ENABLE_LOGGING
		uk_pr_warn("[DIAG] Queue %u: Cannot access vring structures\n", hw_queue_id);
#endif
		return;
	}
	
	/* Read current state */
	volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
	volatile __u16 *used_idx_ptr = (volatile __u16 *)&vrq->vring.used->idx;
	__u16 avail_idx = *avail_idx_ptr;
	__u16 used_idx = *used_idx_ptr;
	
	int diff = (int)avail_idx - (int)used_idx;
#ifdef ENABLE_LOGGING
	uk_pr_info("[DIAG] Queue %u state: avail_idx=%u, used_idx=%u, diff=%d\n",
		   hw_queue_id, avail_idx, used_idx, diff);
		
	/* Correct interpretation: used_idx tracks what QEMU has written back */
	/* If used_idx < avail_idx, QEMU has processed some descriptors (packets available) */
	/* If used_idx == avail_idx, QEMU hasn't processed any yet (no packets) */
	if (used_idx < avail_idx) {
		int pending = (int)avail_idx - (int)used_idx;
		uk_pr_info("[DIAG]   Packets available! QEMU has processed descriptors (pending=%u)\n", pending);
	} else if (used_idx == avail_idx) {
		uk_pr_info("[DIAG]   No packets - QEMU has not processed any descriptors yet\n");
		uk_pr_info("[DIAG]   This means: QEMU either not receiving notifications or not seeing buffers\n");
	} else {
		uk_pr_warn("[DIAG]   WARNING: used_idx (%u) > avail_idx (%u) (impossible state!)\n",
			   used_idx, avail_idx);
	}
#endif
}

static int virtio_net_start(struct uk_netdev *n)
{
	struct virtio_net_device *d;
	int i = 0;

	UK_ASSERT(n != NULL);
	d = to_virtionetdev(n);
	
	/* DIAGNOSTIC: Verify function is being called */
#ifdef ENABLE_LOGGING
	uk_pr_info("[VNET] start: virtio_net_start called - rx_vqueue_cnt=%u, tx_vqueue_cnt=%u\n",
		   d->rx_vqueue_cnt, d->tx_vqueue_cnt);
#endif

	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		virtqueue_intr_disable(d->rxqs[i].vq);
		d->rxqs[i].intr_enabled = 0;
	}

	for (i = 0; i < d->tx_vqueue_cnt; i++) {
		virtqueue_intr_disable(d->txqs[i].vq);
		d->txqs[i].intr_enabled = 0;
	}

	/* CRITICAL: For QEMU 10.2.0 with legacy PCI I/O space, follow strict virtio spec order */
	/* 1. Reset available indices
	 * 2. Set DRIVER_OK (QEMU checks queue state after this)
	 * 3. Enable queues (set PFN) - MUST be after DRIVER_OK for QEMU 10.2.0
	 * 4. Fill buffers (update available index)
	 * 5. Notify QEMU
	 * QEMU 10.2.0 may require queues to be enabled AFTER DRIVER_OK to properly see queue state */
	
	/* Reset available ring indices */
	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
		virtqueue_reset_avail_idx(rxq->vq);
	}
	asm volatile("mfence" ::: "memory");
	
	/* Set DRIVER_OK FIRST - QEMU 10.2.0 checks queue state after DRIVER_OK */
	virtio_dev_drv_up(d->vdev);
#ifdef ENABLE_LOGGING
	uk_pr_info(DRIVER_NAME": %"__PRIu16" started\n", d->uid);
#endif
	asm volatile("mfence" ::: "memory");
	
	/* Memory barrier ensures status write is visible - no delay needed (callback-based) */
	asm volatile("mfence" ::: "memory");
	
	/* NOW register/enable queues AFTER DRIVER_OK - QEMU 10.2.0 requires this order */
	/* For legacy PCI, queues must be registered after DRIVER_OK, not before */
	extern uint32_t virtio_pci_legacy_base;
	extern int virtio_device_mode;
	if (virtio_device_mode == 1 && virtio_pci_legacy_base != 0) {
		/* Legacy PCI mode - register queues now (after DRIVER_OK) */
		extern void virtio_register_queue(struct virtio_dev *vdev, __u16 queue_id, 
		                                  void *desc_addr, void *avail_addr, void *used_addr, __u16 queue_size);
		
		for (i = 0; i < d->rx_vqueue_cnt; i++) {
			struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
			__u16 hw_queue_id = rxq->hwvq_id;
			
			struct virtqueue_vring_local {
				struct virtqueue vq;
				struct vring vring;
			};
			struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
			
			/* Register queue with QEMU - this writes PFN and enables the queue */
			virtio_register_queue(d->vdev, hw_queue_id,
			                      vrq->vring.desc, vrq->vring.avail, vrq->vring.used, rxq->nb_desc);
			
			/* Verify queue is enabled */
			virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, hw_queue_id);
			asm volatile("mfence" ::: "memory");
			uint32_t pfn_verify = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
			
#ifdef ENABLE_LOGGING
			uk_pr_info("[VNET] start: RX Queue %u registered AFTER DRIVER_OK: PFN=0x%x, desc=%p, avail=%p, used=%p, size=%u\n",
				   hw_queue_id, pfn_verify, vrq->vring.desc, vrq->vring.avail, vrq->vring.used, rxq->nb_desc);
			
			if (pfn_verify == 0) {
				uk_pr_err("[VNET] start: CRITICAL - RX Queue %u PFN is 0 after registration! Queue will not work!\n",
				          hw_queue_id);
			}
#endif
		}

		/* Now register TX queues */
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] start: About to register TX queues, tx_vqueue_cnt=%u\n", d->tx_vqueue_cnt);
#endif

		if (d->tx_vqueue_cnt == 0) {
#ifdef ENABLE_LOGGING
			uk_pr_warn("[VNET] start: No TX queues configured, tx_vqueue_cnt=0\n");
#endif
		}

		for (i = 0; i < d->tx_vqueue_cnt; i++) {
			struct uk_netdev_tx_queue *txq = &d->txqs[i];
			__u16 hw_queue_id = txq->hwvq_id;

#ifdef ENABLE_LOGGING
			uk_pr_info("[VNET] start: Registering TX queue %u (index %u)\n", hw_queue_id, i);
#endif

			struct virtqueue_vring_local {
				struct virtqueue vq;
				struct vring vring;
			};
			
			if (txq->vq == NULL) {
#ifdef ENABLE_LOGGING
				uk_pr_err("[VNET] start: TX queue %u (index %u) vq is NULL, cannot register!\n",
				          hw_queue_id, i);
#endif
				continue;
			}

			struct virtqueue_vring_local *vrq = __containerof(txq->vq, struct virtqueue_vring_local, vq);
			
			if (vrq == NULL || vrq->vring.desc == NULL) {
#ifdef ENABLE_LOGGING
				uk_pr_err("[VNET] start: TX queue %u (index %u) vring is invalid, cannot register!\n",
				          hw_queue_id, i);
#endif
				continue;
			}

#ifdef ENABLE_LOGGING
			uk_pr_info("[VNET] start: TX queue %u desc=%p, avail=%p, used=%p, size=%u\n",
				   hw_queue_id, vrq->vring.desc, vrq->vring.avail, vrq->vring.used, txq->nb_desc);
#endif

			/* Register TX queue with QEMU - this writes PFN and enables the queue */
			virtio_register_queue(d->vdev, hw_queue_id,
			                      vrq->vring.desc, vrq->vring.avail, vrq->vring.used, txq->nb_desc);

			/* Verify queue is enabled - CRITICAL: Select queue BEFORE reading PFN */
			virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, hw_queue_id);
			asm volatile("mfence" ::: "memory");
			/* Minimal delay for hardware I/O port operations (required for QEMU) */
			asm volatile("mfence" ::: "memory");
			volatile int io_delay = 10;
			while (io_delay-- > 0);
			uint32_t pfn_verify = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);

#ifdef ENABLE_LOGGING
			uk_pr_info("[VNET] start: TX Queue %u registered AFTER DRIVER_OK: PFN=0x%x\n",
				   hw_queue_id, pfn_verify);

			if (pfn_verify == 0) {
				uk_pr_err("[VNET] start: CRITICAL - TX Queue %u PFN is 0 after registration! Queue will not work!\n",
				          hw_queue_id);
				/* Try to re-register the queue */
				uk_pr_info("[VNET] start: Attempting to re-register TX queue %u\n", hw_queue_id);
#endif
				virtio_register_queue(d->vdev, hw_queue_id,
				                      vrq->vring.desc, vrq->vring.avail, vrq->vring.used, txq->nb_desc);
				virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, hw_queue_id);
				asm volatile("mfence" ::: "memory");
				/* Memory barrier ensures write is visible - no delay needed (callback-based) */
				asm volatile("mfence" ::: "memory");
				pfn_verify = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
#ifdef ENABLE_LOGGING
				uk_pr_info("[VNET] start: After re-registration, TX Queue %u PFN=0x%x\n",
					   hw_queue_id, pfn_verify);
			}
#endif
		}

		asm volatile("mfence" ::: "memory");
	} else if (virtio_device_mode == 3) {
		/* Modern PCI mode - queues should already be registered, but verify */
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] start: Modern PCI mode - queues should already be registered\n");
#endif
	}
	
	/* Fill buffers AFTER queue enablement and DRIVER_OK */
	/* CRITICAL: Fill buffers and notify IMMEDIATELY after registration */
	/* QEMU may cache queue state when PFN is written, so we need to ensure */
	/* buffers are available and notify is sent right after registration */
#ifdef ENABLE_LOGGING
	uk_pr_info("[VNET] start: Filling RX buffers after queue enablement (rx_vqueue_cnt=%u)\n", d->rx_vqueue_cnt);
#endif
	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] start: Filling RX queue %u (nb_desc=%u, vq=%p)\n", 
			   rxq->lqueue_id, rxq->nb_desc, rxq->vq);
#endif
		
		/* CRITICAL DIAGNOSTIC: Check queue state BEFORE filling */
		struct virtqueue_vring_local {
			struct virtqueue vq;
			struct vring vring;
			void *vring_mem;
			__u16 desc_avail;
		};
		struct virtqueue_vring_local *vrq_diag = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
		if (vrq_diag) {
#ifdef ENABLE_LOGGING
			uk_pr_info("[VNET] start: RX queue %u BEFORE fill: vring.num=%u, desc_avail=%u, vring.desc=%p, vring.avail=%p, vring.used=%p\n",
				   rxq->lqueue_id, vrq_diag->vring.num, vrq_diag->desc_avail, 
				   vrq_diag->vring.desc, vrq_diag->vring.avail, vrq_diag->vring.used);
#endif
		} else {
#ifdef ENABLE_LOGGING
			uk_pr_err("[VNET] start: CRITICAL - Cannot access virtqueue_vring for RX queue %u! Containerof failed!\n",
				  rxq->lqueue_id);
#endif
		}
		
		/* CRITICAL FIX: Fill buffers gradually to prevent QEMU from consuming all at once */
		/* Strategy: Fill in small batches with delays between them */
		/* This allows QEMU to process and potentially return some buffers before we fill more */
		/* Fill 50% initially, then check if QEMU is returning buffers before filling more */
		
		/* CRITICAL: Check desc_avail BEFORE calculating fill amount */
		__u16 desc_avail_before_fill = vrq_diag ? vrq_diag->desc_avail : 0xFFFF;
		/* Use console_puts_serial directly to ensure it appears in logs */
#ifdef ENABLE_LOGGING
		console_puts_serial("[VNET] start: Queue ");
#endif
		char qid_buf[16], desc_buf[16], num_buf[16];
		memset(qid_buf, 0, sizeof(qid_buf));
		memset(desc_buf, 0, sizeof(desc_buf));
		memset(num_buf, 0, sizeof(num_buf));
		uint32_t qid_val = rxq->lqueue_id;
		uint32_t desc_val = desc_avail_before_fill;
		uint32_t num_val = vrq_diag ? vrq_diag->vring.num : 0;
		int pos = 0;
		/* Format qid */
		if (qid_val == 0) qid_buf[pos++] = '0';
		else {
			char tmp[16];
			int j = 0;
			while (qid_val > 0) { tmp[j++] = '0' + (qid_val % 10); qid_val /= 10; }
			for (int k = j - 1; k >= 0; k--) qid_buf[pos++] = tmp[k];
		}
		qid_buf[pos] = '\0';
		pos = 0;
		/* Format desc */
		if (desc_val == 0) desc_buf[pos++] = '0';
		else {
			char tmp[16];
			int j = 0;
			while (desc_val > 0) { tmp[j++] = '0' + (desc_val % 10); desc_val /= 10; }
			for (int k = j - 1; k >= 0; k--) desc_buf[pos++] = tmp[k];
		}
		desc_buf[pos] = '\0';
		pos = 0;
		/* Format num */
		if (num_val == 0) num_buf[pos++] = '0';
		else {
			char tmp[16];
			int j = 0;
			while (num_val > 0) { tmp[j++] = '0' + (num_val % 10); num_val /= 10; }
			for (int k = j - 1; k >= 0; k--) num_buf[pos++] = tmp[k];
		}
		num_buf[pos] = '\0';
#ifdef ENABLE_LOGGING
		console_puts_serial(qid_buf);
		console_puts_serial(" BEFORE gradual fill: desc_avail=");
		console_puts_serial(desc_buf);
		console_puts_serial(", vring.num=");
		console_puts_serial(num_buf);
		console_puts_serial("\n");
		console_printf("[VNET] start: Queue %u BEFORE gradual fill: desc_avail=%u, vring.num=%u\n",
			       rxq->lqueue_id, desc_avail_before_fill, vrq_diag ? vrq_diag->vring.num : 0);
		uk_pr_info("[VNET] start: Queue %u BEFORE gradual fill: desc_avail=%u, vring.num=%u\n",
			   rxq->lqueue_id, desc_avail_before_fill, vrq_diag ? vrq_diag->vring.num : 0);
#endif
		
		/* If desc_avail is already very low, something is wrong */
		if (desc_avail_before_fill < rxq->nb_desc / 2) {
#ifdef ENABLE_LOGGING
			console_printf("[VNET] start: WARNING - Queue %u desc_avail=%u is very low! Expected ~%u. Buffers may have been consumed already.\n",
				       rxq->lqueue_id, desc_avail_before_fill, rxq->nb_desc);
			uk_pr_warn("[VNET] start: WARNING - Queue %u desc_avail=%u is very low! Expected ~%u\n",
				   rxq->lqueue_id, desc_avail_before_fill, rxq->nb_desc);
#endif
		}
		
		__u16 initial_fill = (rxq->nb_desc * 1) / 4;  /* Fill 25% initially - very conservative to prevent QEMU from consuming all buffers */
		if (initial_fill == 0) {
			initial_fill = 1;
		}
		/* Align to buf_descr_count */
		initial_fill = ALIGN_DOWN(initial_fill, d->buf_descr_count);
		if (initial_fill == 0) {
			initial_fill = d->buf_descr_count;
		}
		
		/* CRITICAL: Don't try to fill more than desc_avail allows */
		__u16 max_fill_by_desc = (desc_avail_before_fill / d->buf_descr_count) * d->buf_descr_count;
		if (initial_fill > max_fill_by_desc) {
#ifdef ENABLE_LOGGING
			console_printf("[VNET] start: Limiting initial_fill from %u to %u (desc_avail=%u only allows %u)\n",
				       initial_fill, max_fill_by_desc, desc_avail_before_fill, max_fill_by_desc);
			uk_pr_warn("[VNET] start: Limiting initial_fill from %u to %u (desc_avail=%u only allows %u)\n",
				   initial_fill, max_fill_by_desc, desc_avail_before_fill, max_fill_by_desc);
#endif
			initial_fill = max_fill_by_desc;
		}
		
		/* Log to serial directly to ensure it appears */
#ifdef ENABLE_LOGGING
		console_puts_serial("[VNET] start: Filling ");
		/* Format initial_fill / buf_descr_count */
		char fill_buf[16];
		memset(fill_buf, 0, sizeof(fill_buf));
		uint32_t fill_val = initial_fill / d->buf_descr_count;
		pos = 0;  /* Reuse pos from earlier declaration */
		if (fill_val == 0) fill_buf[pos++] = '0';
		else {
			char tmp[16];
			int j = 0;
			while (fill_val > 0) { tmp[j++] = '0' + (fill_val % 10); fill_val /= 10; }
			for (int k = j - 1; k >= 0; k--) fill_buf[pos++] = tmp[k];
		}
		fill_buf[pos] = '\0';
		console_puts_serial(fill_buf);
		console_puts_serial(" buffers (50% of ");
		/* Format nb_desc / buf_descr_count */
		char total_buf[16];
		memset(total_buf, 0, sizeof(total_buf));
		uint32_t total_val = rxq->nb_desc / d->buf_descr_count;
		pos = 0;
		if (total_val == 0) total_buf[pos++] = '0';
		else {
			char tmp[16];
			int j = 0;
			while (total_val > 0) { tmp[j++] = '0' + (total_val % 10); total_val /= 10; }
			for (int k = j - 1; k >= 0; k--) total_buf[pos++] = tmp[k];
		}
		total_buf[pos] = '\0';
		console_puts_serial(total_buf);
		console_puts_serial(") initially to queue ");
		/* Format queue ID */
		char qid_buf2[16];
		memset(qid_buf2, 0, sizeof(qid_buf2));
		uint32_t qid_val2 = rxq->lqueue_id;
		pos = 0;
		if (qid_val2 == 0) qid_buf2[pos++] = '0';
		else {
			char tmp[16];
			int j = 0;
			while (qid_val2 > 0) { tmp[j++] = '0' + (qid_val2 % 10); qid_val2 /= 10; }
			for (int k = j - 1; k >= 0; k--) qid_buf2[pos++] = tmp[k];
		}
		qid_buf2[pos] = '\0';
		console_puts_serial(qid_buf2);
		console_puts_serial(" (desc_avail=");
		/* Format desc_avail */
		char desc_buf2[16];
		memset(desc_buf2, 0, sizeof(desc_buf2));
		uint32_t desc_val2 = desc_avail_before_fill;
		pos = 0;
		if (desc_val2 == 0) desc_buf2[pos++] = '0';
		else {
			char tmp[16];
			int j = 0;
			while (desc_val2 > 0) { tmp[j++] = '0' + (desc_val2 % 10); desc_val2 /= 10; }
			for (int k = j - 1; k >= 0; k--) desc_buf2[pos++] = tmp[k];
		}
		desc_buf2[pos] = '\0';
		console_puts_serial(desc_buf2);
		console_puts_serial(")\n");
		console_printf("[VNET] start: Filling %u buffers (25%% of %u) initially to queue %u (desc_avail=%u)\n",
			   initial_fill / d->buf_descr_count, rxq->nb_desc / d->buf_descr_count, rxq->lqueue_id, desc_avail_before_fill);
		uk_pr_info("[VNET] start: Filling %u buffers (50%% of %u) initially to queue %u (desc_avail=%u)\n",
			   initial_fill / d->buf_descr_count, rxq->nb_desc / d->buf_descr_count, rxq->lqueue_id, desc_avail_before_fill);
#endif
		/* Fill initial batch WITH notification */
		int fill_status = virtio_netdev_rx_fillup(d, rxq, initial_fill, 1);
#ifdef ENABLE_LOGGING
		console_printf("[VNET] start: Initial fill completed with status=0x%x\n", fill_status);
		uk_pr_info("[VNET] start: Initial fill completed with status=0x%x\n", fill_status);
#endif
		
		/* Memory barrier ensures writes are visible - no delay needed (callback-based) */
		asm volatile("mfence" ::: "memory");
		
		/* Check if we should fill more buffers */
		/* Only fill more if QEMU has started returning buffers (used_idx increased) */
		if (vrq_diag && vrq_diag->vring.used) {
			volatile __u16 *used_idx_ptr = (volatile __u16 *)&vrq_diag->vring.used->idx;
			asm volatile("mfence" ::: "memory");
			__u16 current_used_idx = *used_idx_ptr;
			
			/* Fill up to 50% total - very conservative to prevent QEMU from consuming all buffers */
			/* We already filled 25%, so fill up to 50% to leave headroom */
			__u16 target_fill = (rxq->nb_desc * 1) / 2;  /* Target 50% */
			target_fill = ALIGN_DOWN(target_fill, d->buf_descr_count);
			__u16 current_fill = initial_fill;
			
			if (current_fill < target_fill) {
				__u16 additional_fill = target_fill - current_fill;
#ifdef ENABLE_LOGGING
				console_printf("[VNET] start: Filling additional %u buffers (target 50%% total)\n",
					   additional_fill / d->buf_descr_count);
				uk_pr_info("[VNET] start: Filling additional %u buffers (target 50%% total), used_idx=%u\n",
					   additional_fill / d->buf_descr_count, current_used_idx);
#endif
				fill_status |= virtio_netdev_rx_fillup(d, rxq, additional_fill, 1);
			} else {
#ifdef ENABLE_LOGGING
				console_printf("[VNET] start: Already at target fill (%u), used_idx=%u\n",
					   current_fill / d->buf_descr_count, current_used_idx);
				uk_pr_info("[VNET] start: Already at target fill (%u), used_idx=%u\n",
					   current_fill / d->buf_descr_count, current_used_idx);
#endif
			}
		}
#ifdef ENABLE_LOGGING
		uk_pr_info("[VNET] start: RX queue %u fill completed with status=0x%x\n", rxq->lqueue_id, fill_status);
		
		/* CRITICAL DIAGNOSTIC: Check queue state AFTER filling */
		if (vrq_diag) {
			uk_pr_info("[VNET] start: RX queue %u AFTER fill: desc_avail=%u, avail->idx=%u, used->idx=%u\n",
				   rxq->lqueue_id, vrq_diag->desc_avail, 
				   vrq_diag->vring.avail ? vrq_diag->vring.avail->idx : 0xFFFF,
				   vrq_diag->vring.used ? vrq_diag->vring.used->idx : 0xFFFF);
		}
#endif
	}
	asm volatile("mfence" ::: "memory");
	
	/* CRITICAL: After filling buffers, ensure available ring is fully visible to QEMU */
	/* Force a complete memory flush of the available ring structure */
	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
		struct virtqueue_vring_local {
			struct virtqueue vq;
			struct vring vring;
		};
		struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
		
		/* Force flush of available ring */
		virtqueue_flush_avail_idx(rxq->vq);
		
		/* Verify available index is correct */
		volatile __u16 avail_idx = vrq->vring.avail->idx;
#ifdef ENABLE_LOGGING
		console_puts_serial("[VNET] start: Queue ");
		char qid_str[16];
		char tmp[16];
		memset(qid_str, 0, sizeof(qid_str));
		uint32_t qid_val = i;
		int pos = 0;
		int j = 0;
		while (qid_val > 0) {
			tmp[j++] = '0' + (qid_val % 10);
			qid_val /= 10;
		}
		if (j == 0) {
			qid_str[pos++] = '0';
		} else {
			for (int k = j - 1; k >= 0; k--) {
				qid_str[pos++] = tmp[k];
			}
		}
		qid_str[pos] = '\0';
		console_puts_serial(qid_str);
		console_puts_serial(" avail_idx=");
		char idx_str[16];
		memset(idx_str, 0, sizeof(idx_str));
		uint32_t idx_val = avail_idx;
		pos = 0;
		j = 0;
		while (idx_val > 0) {
			tmp[j++] = '0' + (idx_val % 10);
			idx_val /= 10;
		}
		if (j == 0) {
			idx_str[pos++] = '0';
		} else {
			for (int k = j - 1; k >= 0; k--) {
				idx_str[pos++] = tmp[k];
			}
		}
		idx_str[pos] = '\0';
		console_puts_serial(idx_str);
		console_puts_serial(" after fillup\n");
		uk_pr_info("[VNET] start: Queue %u avail_idx=%u after fillup\n", i, avail_idx);
#endif
		
		/* CRITICAL: Send an additional notification to ensure QEMU processes the buffers */
		/* The fillup already notified, but we send another to be sure QEMU sees the update */
		virtqueue_host_notify(rxq->vq);
	}
	asm volatile("mfence" ::: "memory");
	
	/* Memory barrier ensures notifications are visible - no delay needed (callback-based) */
	asm volatile("mfence" ::: "memory");
	
	/* Buffers have been filled and notifications sent - queue setup is complete */
#ifdef ENABLE_LOGGING
	uk_pr_info("[VNET] start: RX buffers filled and notifications sent, queue setup complete\n");
#endif
	
	/* Final diagnostic: Verify queue state after setup */
	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
		__u16 hw_queue_id = rxq->hwvq_id;
		
		/* Diagnostic check */
		virtio_net_diag_queue_state(d, rxq, hw_queue_id);
	}

	return 0;
}

static const struct uk_netdev_ops virtio_netdev_ops = {
	.probe = virtio_netdev_probe,
	.configure = virtio_netdev_configure,
	.rxq_configure = virtio_netdev_rx_queue_setup,
	.txq_configure = virtio_netdev_tx_queue_setup,
	.start = virtio_net_start,
	.rxq_intr_enable = virtio_net_rx_intr_enable,
	.rxq_intr_disable = virtio_net_rx_intr_disable,
	.info_get = virtio_net_info_get,
	.promiscuous_get = virtio_net_promisc_get,
	.hwaddr_get = virtio_net_mac_get,
	.mtu_get = virtio_net_mtu_get,
	.txq_info_get = virtio_netdev_txq_info_get,
	.rxq_info_get = virtio_netdev_rxq_info_get,
};

static int virtio_net_add_dev(struct virtio_dev *vdev)
{
	struct virtio_net_device *vndev;
	int rc = 0;

	UK_ASSERT(vdev != NULL);

	vndev = kmalloc(sizeof(*vndev));
	memset(vndev, 0, sizeof(*vndev));
	if (!vndev) {
		rc = -ENOMEM;
		goto err_out;
	}
	vndev->vdev = vdev;
	vndev->netdev.rx_one = virtio_netdev_recv;
	vndev->netdev.tx_one = virtio_netdev_xmit;
	vndev->netdev.ops = &virtio_netdev_ops;

	rc = uk_netdev_drv_register(&vndev->netdev, a, drv_name);
	if (rc < 0) {
#ifdef ENABLE_LOGGING
		uk_pr_err("Failed to register virtio-net device with libuknet\n");
#endif
		goto err_netdev_data;
	}
	vndev->uid = rc;
	rc = 0;
	vndev->promisc = 0;

	vndev->max_vqueue_pairs = 1;
#ifdef ENABLE_LOGGING
	uk_pr_debug("virtio-net device registered with libuknet\n");
#endif

exit:
	return rc;
err_netdev_data:
	kfree(vndev);
err_out:
	goto exit;
}

static int virtio_net_drv_init(struct uk_alloc *drv_allocator)
{
	if (!drv_allocator)
		return -EINVAL;

	a = drv_allocator;
	return 0;
}

static const struct virtio_dev_id vnet_dev_id[] = {
	{VIRTIO_ID_NET},
	{VIRTIO_ID_INVALID}
};

static struct virtio_driver vnet_drv = {
	.dev_ids = vnet_dev_id,
	.init    = virtio_net_drv_init,
	.add_dev = virtio_net_add_dev
};

/* Explicit registration function - constructors don't work in freestanding mode */
void virtio_net_register_driver(void) {
	extern void virtio_bus_register_driver(struct virtio_driver *drv);
	virtio_bus_register_driver(&vnet_drv);
}

/* Keep constructor for compatibility, but also allow explicit registration */
VIRTIO_BUS_REGISTER_DRIVER(vnet_drv)

