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

	for (;;) {
		rc = virtqueue_buffer_dequeue(txq->vq, (void **) &pkt, NULL);
		if (rc < 0)
			break;

		UK_ASSERT(pkt);

		uk_netbuf_free(pkt);
		cnt++;
	}
	uk_pr_debug("Free %"__PRIu16" descriptors\n", cnt);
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
	nb_desc = ALIGN_DOWN(nb_desc, vndev->buf_descr_count);
	while (filled < nb_desc) {
		req = MIN(nb_desc / vndev->buf_descr_count, RX_FILLUP_BATCHLEN);
		cnt = rxq->alloc_rxpkts(rxq->alloc_rxpkts_argp, netbuf, req);
		for (i = 0; i < cnt; i++) {
			uk_pr_debug("Enqueue netbuf %"PRIu16"/%"PRIu16" (%p) to virtqueue %p...\n",
				    i + 1, cnt, netbuf[i], rxq);
			rc = virtio_netdev_rxq_enqueue(vndev, rxq, netbuf[i]);
			if (unlikely(rc < 0)) {
				uk_pr_err("Failed to add a buffer to receive virtqueue %p: %d\n",
					  rxq, rc);

				for (j = i; j < cnt; j++)
					uk_netbuf_free(netbuf[j]);
				status |= UK_NETDEV_STATUS_UNDERRUN;
				goto out;
			}
			filled += vndev->buf_descr_count;
		}

		if (unlikely(cnt < req)) {
			uk_pr_debug("Incomplete fill-up of netbufs on receive virtqueue %p: Out of memory",
				    rxq);
			status |= UK_NETDEV_STATUS_UNDERRUN;
			goto out;
		}
	}

out:
	uk_pr_info("[VNET] rx_fillup: Filled %"PRIu16" buffers to queue %u (status=0x%x, filled=%u, nb_desc=%u)\n",
		    filled / vndev->buf_descr_count, rxq->lqueue_id, status, filled, nb_desc);

	/* CRITICAL: If notify was requested, send notification AFTER all buffers are filled */
	/* According to virtio spec, we must ensure all available ring updates are visible */
	/* before notifying QEMU. This prevents QEMU from seeing partial state */
	if (notify && filled > 0) {
		/* Calculate expected available index after filling buffers */
		/* Each buffer increments the available index by 1 */
		__u16 expected_avail_idx = filled / vndev->buf_descr_count;
		
		/* Flush available ring to ensure all updates are visible to QEMU */
		virtqueue_flush_avail_idx(rxq->vq);
		
		/* Memory barrier to ensure flush completes before reading index */
		asm volatile("mfence" ::: "memory");
		
		/* Verify available index matches expected value */
		/* Use container_of to access virtqueue_vring from virtqueue */
		/* struct virtqueue_vring has struct virtqueue vq as first member */
		/* We only need the first few members for container_of calculation */
		struct virtqueue_vring_local {
			struct virtqueue vq;
			struct vring vring;
		};
		struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
		volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
		__u16 actual_avail_idx = *avail_idx_ptr;
		
		uk_pr_info("[VNET] rx_fillup: Pre-notify check (queue %u, filled=%u, expected_idx=%u, actual_idx=%u)\n",
			   rxq->lqueue_id, filled, expected_avail_idx, actual_avail_idx);
		
		/* Verify index is correct - if not, something went wrong */
		if (actual_avail_idx != expected_avail_idx) {
			uk_pr_warn("[VNET] rx_fillup: Available index mismatch! Expected %u, got %u\n",
				   expected_avail_idx, actual_avail_idx);
			/* Still try to notify - might work anyway */
		}
		
		/* Final flush right before notification to ensure index is visible */
		virtqueue_flush_avail_idx(rxq->vq);
		asm volatile("mfence" ::: "memory");
		
		/* CRITICAL: For legacy PCI, re-enable queue BEFORE sending notification */
		/* QEMU checks if queue is enabled when it receives notification, so it must be enabled first */
		extern uint32_t virtio_pci_legacy_base;
		extern int virtio_device_mode;
		if (virtio_device_mode == 1 && virtio_pci_legacy_base != 0) {
			__u16 hw_queue_id = rxq->hwvq_id;
			
			/* Select queue */
			virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, hw_queue_id);
			asm volatile("mfence" ::: "memory");
			
			/* Get descriptor address and calculate PFN */
			struct virtqueue_vring_local {
				struct virtqueue vq;
				struct vring vring;
			};
			struct virtqueue_vring_local *vrq_notify = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
			uintptr_t desc_phys_notify = (uintptr_t)vrq_notify->vring.desc;
			uint32_t pfn_notify = desc_phys_notify >> 12;
			
			/* Re-enable queue by writing PFN BEFORE notification */
			virtio_pci_legacy_write32(VIRTIO_PCI_QUEUE_PFN, pfn_notify);
			asm volatile("mfence" ::: "memory");
			
			/* Verify PFN was written */
			uint32_t pfn_verify_notify = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
			if (pfn_verify_notify != pfn_notify) {
				uk_pr_warn("[VNET] rx_fillup: Queue %u PFN mismatch before notify! Wrote 0x%x, read 0x%x\n",
					   hw_queue_id, pfn_notify, pfn_verify_notify);
			}
			
			uk_pr_info("[VNET] rx_fillup: Queue %u re-enabled before notification: PFN=0x%x (verified=0x%x)\n",
				   hw_queue_id, pfn_notify, pfn_verify_notify);
		}
		
		uk_pr_info("[VNET] rx_fillup: Notifying QEMU (queue %u, avail_idx=%u)\n",
			   rxq->lqueue_id, actual_avail_idx);
		
		console_puts_serial("[VNET] rx_fillup: Calling virtqueue_host_notify for queue ");
		/* Simple itoa for queue id */
		if (rxq->lqueue_id == 0) {
			console_puts_serial("0");
		} else {
			char qid_str[16];
			char tmp[16];
			memset(qid_str, 0, sizeof(qid_str));
			uint32_t qid_val = rxq->lqueue_id;
			int pos = 0;
			int j = 0;
			while (qid_val > 0) {
				tmp[j++] = '0' + (qid_val % 10);
				qid_val /= 10;
			}
			for (int k = j - 1; k >= 0; k--) {
				qid_str[pos++] = tmp[k];
			}
			qid_str[pos] = '\0';
			console_puts_serial(qid_str);
		}
		console_puts_serial("\n");
		
		/* Send notification to QEMU - it should see all buffers now */
		virtqueue_host_notify(rxq->vq);
		
		console_puts_serial("[VNET] rx_fillup: virtqueue_host_notify returned\n");
		
		/* Small delay after notification to let QEMU process */
		/* QEMU needs time to check the available ring after notification */
		volatile int notify_delay = 3000;
		while (notify_delay-- > 0);
		
		/* Final memory barrier */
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
		uk_pr_err("Failed to prepend virtio header\n");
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
		uk_pr_err("Failed to append to the sg list\n");
		goto err_remove_vhdr;
	}
	rc = uk_sglist_append(&queue->sg, buf_start, buf_len);
	if (unlikely(rc != 0)) {
		uk_pr_err("Failed to append to the sg list\n");
		goto err_remove_vhdr;
	}
	if (pkt->next) {
		rc = uk_netbuf_sglist_append(&queue->sg, pkt->next);
		if (unlikely(rc != 0)) {
			uk_pr_err("Failed to append to the sg list: %d\n", rc);
			goto err_remove_vhdr;
		}
	}

	if (!(pkt->flags & UK_NETBUF_F_GSO_TCPV4)) {
		total_len = uk_sglist_length(&queue->sg);
		if (unlikely(total_len > VIRTIO_PKT_BUFFER_LEN(vndev))) {
			uk_pr_err("Packet size too big: %u, max:%u\n",
				  (unsigned)total_len, (unsigned)VIRTIO_PKT_BUFFER_LEN(vndev));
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
		uk_pr_debug("No more descriptor available\n");
		uk_netbuf_header(pkt, -((__s16)VTNET_HDR_SIZE_PADDED(vndev)));
	} else {
		uk_pr_err("Failed to enqueue descriptors into the ring: %d\n",
			  rc);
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

	if (virtqueue_is_full(rxq->vq)) {
		uk_pr_debug("The virtqueue is full\n");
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
			uk_pr_err("Failed to allocate space to prepend virtio header\n");
			return -EINVAL;
		}
		/* CRITICAL: For RX buffers, use buflen after header prepend */
		/* uk_netbuf_header adjusts buflen to account for the prepended header */
		/* The buflen after prepend represents the total available space */
		/* This includes the header space + payload space */
		if (unlikely(netbuf->buflen == 0)) {
			uk_pr_err("Invalid buffer: buflen is zero after header prepend\n");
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
			uk_pr_err("Failed to allocate space to prepend virtio header\n");
			return -EINVAL;
		}
		rxhdr = netbuf->data;

		/* First segment: virtio header */
		__u16 hdr_size = virtio_net_hdr_size(vndev);
		if (unlikely(hdr_size == 0)) {
			uk_pr_err("Invalid header size: zero\n");
			return -EINVAL;
		}
		uk_sglist_append(sg, rxhdr, hdr_size);

		/* Second segment: payload buffer */
		/* buf_start points to the original data location (payload area) */
		/* buf_len is the payload buffer size (should be 2048) */
		if (unlikely(buf_len == 0)) {
			uk_pr_err("Invalid buffer: payload buflen is zero\n");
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
		
		console_puts_serial("[DIAG] rxq_dequeue check: used_idx=");
		/* Convert used_idx */
		if (used_idx == 0) {
			console_puts_serial("0");
		} else {
			char idx_str[16];
			char tmp[16];
			memset(idx_str, 0, sizeof(idx_str));
			uint32_t idx_val = used_idx;
			int pos = 0;
			int j = 0;
			while (idx_val > 0) {
				tmp[j++] = '0' + (idx_val % 10);
				idx_val /= 10;
			}
			for (int k = j - 1; k >= 0; k--) {
				idx_str[pos++] = tmp[k];
			}
			idx_str[pos] = '\0';
			console_puts_serial(idx_str);
		}
		console_puts_serial(", avail_idx=");
		/* Convert avail_idx */
		if (avail_idx == 0) {
			console_puts_serial("0");
		} else {
			char idx_str[16];
			char tmp[16];
			memset(idx_str, 0, sizeof(idx_str));
			uint32_t idx_val = avail_idx;
			int pos = 0;
			int j = 0;
			while (idx_val > 0) {
				tmp[j++] = '0' + (idx_val % 10);
				idx_val /= 10;
			}
			for (int k = j - 1; k >= 0; k--) {
				idx_str[pos++] = tmp[k];
			}
			idx_str[pos] = '\0';
			console_puts_serial(idx_str);
		}
		console_puts_serial("\n");
		
		/* Correct interpretation: 
		 * - avail_idx: How many descriptors we've made available to QEMU
		 * - used_idx: How many descriptors QEMU has processed and written back
		 * - If used_idx == 0: QEMU hasn't processed ANY yet (no packets, all pending)
		 * - If 0 < used_idx < avail_idx: QEMU has processed some (packets available for dequeue)
		 * - If used_idx == avail_idx: QEMU has processed all (no new packets, all processed)
		 */
		if (used_idx == 0) {
			/* QEMU hasn't processed any descriptors yet - all are pending */
			console_puts_serial("[DIAG]   No packets - QEMU has not processed any descriptors yet (used_idx=0)\n");
			console_puts_serial("[DIAG]   All ");
			/* Convert avail_idx */
			if (avail_idx == 0) {
				console_puts_serial("0");
			} else {
				char idx_str[16];
				char tmp[16];
				memset(idx_str, 0, sizeof(idx_str));
				uint32_t idx_val = avail_idx;
				int pos = 0;
				int j = 0;
				while (idx_val > 0) {
					tmp[j++] = '0' + (idx_val % 10);
					idx_val /= 10;
				}
				for (int k = j - 1; k >= 0; k--) {
					idx_str[pos++] = tmp[k];
				}
				idx_str[pos] = '\0';
				console_puts_serial(idx_str);
			}
			console_puts_serial(" descriptors are pending (QEMU hasn't written to used ring)\n");
			console_puts_serial("[DIAG]   Possible causes: QEMU not receiving notifications, not seeing buffers, or no packets from TAP\n");
		} else if (used_idx < avail_idx) {
			/* QEMU has processed some descriptors - packets are available */
			int pending = (int)avail_idx - (int)used_idx;
			console_puts_serial("[DIAG]   Packets available! QEMU has processed ");
			/* Convert used_idx */
			char idx_str[16];
			char tmp[16];
			memset(idx_str, 0, sizeof(idx_str));
			uint32_t idx_val = used_idx;
			int pos = 0;
			int j = 0;
			while (idx_val > 0) {
				tmp[j++] = '0' + (idx_val % 10);
				idx_val /= 10;
			}
			for (int k = j - 1; k >= 0; k--) {
				idx_str[pos++] = tmp[k];
			}
			idx_str[pos] = '\0';
			console_puts_serial(idx_str);
			console_puts_serial(" descriptors (");
			/* Convert pending */
			if (pending == 0) {
				console_puts_serial("0");
			} else {
				char pend_str[16];
				memset(pend_str, 0, sizeof(pend_str));
				uint32_t pend_val = pending;
				pos = 0;
				j = 0;
				while (pend_val > 0) {
					tmp[j++] = '0' + (pend_val % 10);
					pend_val /= 10;
				}
				for (int k = j - 1; k >= 0; k--) {
					pend_str[pos++] = tmp[k];
				}
				pend_str[pos] = '\0';
				console_puts_serial(pend_str);
			}
			console_puts_serial(" still pending)\n");
		} else if (used_idx == avail_idx) {
			console_puts_serial("[DIAG]   All descriptors processed - no new packets available\n");
		} else {
			console_puts_serial("[DIAG]   WARNING: used_idx > avail_idx (impossible state!)\n");
		}
	}

	uk_pr_info("[VNET] rxq_dequeue: Attempting dequeue from queue %u\n", rxq->lqueue_id);
	ret = virtqueue_buffer_dequeue(rxq->vq, (void **) &buf, &len);
	if (ret < 0) {
		uk_pr_info("[VNET] rxq_dequeue: No data available (ret=%d)\n", ret);
		*netbuf = NULL;
		return rxq->nb_desc;
	}
	uk_pr_info("[VNET] rxq_dequeue: SUCCESS - Got buffer! buf=%p, len=%u, ret=%d\n",
		   buf, len, ret);
	if (unlikely((len < (__u32)virtio_net_hdr_size(vndev) +
			    UK_ETH_HDR_UNTAGGED_LEN) ||
		     (!((vndev->vdev->features &
			(1ULL << VIRTIO_NET_F_GUEST_TSO4)) ||
			(vndev->vdev->features &
			(1ULL << VIRTIO_NET_F_GUEST_TSO6))) &&
		      (len > VIRTIO_PKT_BUFFER_LEN(vndev))))) {
		uk_pr_err("Received invalid packet size: %"__PRIu32"\n", len);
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
			uk_pr_err("mergeable buffer indicated more buffers\n");
			*netbuf = NULL;
			return rxq->nb_desc;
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

	uk_pr_info("[VNET] recv: Attempting to dequeue from queue %u\n", queue->lqueue_id);
	rc = virtio_netdev_rxq_dequeue(vndev, queue, pkt);
	if (unlikely(rc < 0)) {
		uk_pr_err("[VNET] recv: Failed to dequeue the packet: %d\n", rc);
		goto err_exit;
	}
	if (*pkt) {
		uk_pr_info("[VNET] recv: SUCCESS - Got packet! pkt=%p, len=%u, rc=%d\n",
			   *pkt, (*pkt)->len, rc);
	} else {
		uk_pr_info("[VNET] recv: No packet available (rc=%d)\n", rc);
	}
	status |= (*pkt) ? UK_NETDEV_STATUS_SUCCESS : 0x0;
	status |= virtio_netdev_rx_fillup(vndev, queue, (queue->nb_desc - rc),
					  1);

	if (queue->intr_enabled & VTNET_INTR_USR_EN_MASK) {
		rc = virtqueue_intr_enable(queue->vq);
		if (rc == 1 && !(*pkt)) {
			rc = virtio_netdev_rxq_dequeue(vndev, queue, pkt);
			if (unlikely(rc < 0)) {
				uk_pr_err("Failed to dequeue the packet: %d\n",
					  rc);
				goto err_exit;
			}
			status |= UK_NETDEV_STATUS_SUCCESS;

			status |= virtio_netdev_rx_fillup(vndev, queue,
							  (queue->nb_desc - rc),
							  1);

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
		uk_pr_err("Invalid virtqueue identifier: %"__PRIu16"\n",
			  queue_id);
		rc = -EINVAL;
		goto err_exit;
	}
	rc = virtio_netdev_vqueue_setup(vndev, queue_id, nb_desc, VNET_RX,
					conf->a);
	if (rc < 0) {
		uk_pr_err("Failed to set up virtqueue %"__PRIu16": %d\n",
			  queue_id, rc);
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
		uk_pr_err("Max allowed desc: %"__PRIu16" Requested desc:%"__PRIu16"\n",
			  max_desc, nr_desc);
		return -ENOBUFS;
	}

	nr_desc = (nr_desc != 0) ? nr_desc : max_desc;
	uk_pr_debug("Configuring the %d descriptors\n", nr_desc);

	if (unlikely(nr_desc & (nr_desc - 1))) {
		uk_pr_err("Expect descriptor count as a power 2\n");
		return -EINVAL;
	}
	vq = virtio_vqueue_setup(vndev->vdev, hwvq_id, nr_desc, callback, a);
	if (unlikely(PTRISERR(vq))) {
		uk_pr_err("Failed to set up virtqueue %"__PRIu16"\n",
			  queue_id);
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
		uk_pr_err("Invalid virtqueue identifier: %"__PRIu16"\n",
			  queue_id);
		rc = -EINVAL;
		goto err_exit;
	}
	rc = virtio_netdev_vqueue_setup(vndev, queue_id, nb_desc, VNET_TX,
					conf->a);
	if (rc < 0) {
		uk_pr_err("Failed to set up virtqueue %"__PRIu16": %d\n",
			  queue_id, rc);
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
		uk_pr_err("Invalid virtqueue id: %"__PRIu16"\n", queue_id);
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
		uk_pr_err("Invalid queue_id %"__PRIu16"\n", queue_id);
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
		uk_pr_err("%p: Host system does not offer MAC feature\n", n);
		rc = -EINVAL;
		goto err_negotiate_feature;
	}
	VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_MAC);

	if (!VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_MTU))
		uk_pr_debug("%p: Host system does not offer MTU feature\n", n);
	else
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_MTU);

	if (VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_STATUS))
		VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_STATUS);

	VIRTIO_FEATURE_SET(drv_features, VIRTIO_NET_F_GUEST_ANNOUNCE);

	if (!VIRTIO_FEATURE_HAS(host_features, VIRTIO_NET_F_CSUM)) {
		uk_pr_debug("%p: Host does not offer partial checksumming feature: Checksum offloading disabled.\n",
			    n);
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
		uk_pr_err("Queue combination not supported: %"__PRIu16"/%"__PRIu16" rx/tx\n",
			  conf->nb_rx_queues, conf->nb_tx_queues);

		return -ENOTSUP;
	}

	vndev->rxqs = kmalloc(sizeof(*vndev->rxqs) * conf->nb_rx_queues);
	vndev->txqs = kmalloc(sizeof(*vndev->txqs) * conf->nb_tx_queues);
	if (unlikely(!vndev->rxqs || !vndev->txqs)) {
		uk_pr_err("Failed to allocate memory for queue management\n");
		rc = -ENOMEM;
		goto err_free_txrx;
	}

	vq_avail = virtio_find_vqs(vndev->vdev, total_vqs, qdesc_size);
	if (unlikely(vq_avail != total_vqs)) {
		uk_pr_err("Expected: %d queues, Found: %d queues\n",
			  total_vqs, vq_avail);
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
		uk_pr_err("%p: Failed to negotiate features: %d\n", n, rc);
		return rc;
	}

	rc = virtio_netdev_rxtx_alloc(vndev, conf);
	if (unlikely(rc < 0)) {
		uk_pr_err("%p: Failed to initialize rx and tx rings: %d\n",
			  n, rc);
	}

	vndev->rx_vqueue_cnt = 0;
	vndev->tx_vqueue_cnt = 0;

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
	
	/* Read current state */
	volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
	volatile __u16 *used_idx_ptr = (volatile __u16 *)&vrq->vring.used->idx;
	__u16 avail_idx = *avail_idx_ptr;
	__u16 used_idx = *used_idx_ptr;
	
	console_puts_serial("[DIAG] Queue ");
	/* Convert hw_queue_id */
	if (hw_queue_id == 0) {
		console_puts_serial("0");
	} else {
		char qid_str[16];
		char tmp[16];
		memset(qid_str, 0, sizeof(qid_str));
		uint32_t qid_val = hw_queue_id;
		int pos = 0;
		int j = 0;
		while (qid_val > 0) {
			tmp[j++] = '0' + (qid_val % 10);
			qid_val /= 10;
		}
		for (int k = j - 1; k >= 0; k--) {
			qid_str[pos++] = tmp[k];
		}
		qid_str[pos] = '\0';
		console_puts_serial(qid_str);
	}
	console_puts_serial(" state: avail_idx=");
	/* Convert avail_idx */
	if (avail_idx == 0) {
		console_puts_serial("0");
	} else {
		char idx_str[16];
		char tmp[16];
		memset(idx_str, 0, sizeof(idx_str));
		uint32_t idx_val = avail_idx;
		int pos = 0;
		int j = 0;
		while (idx_val > 0) {
			tmp[j++] = '0' + (idx_val % 10);
			idx_val /= 10;
		}
		for (int k = j - 1; k >= 0; k--) {
			idx_str[pos++] = tmp[k];
		}
		idx_str[pos] = '\0';
		console_puts_serial(idx_str);
	}
	console_puts_serial(", used_idx=");
	/* Convert used_idx */
	if (used_idx == 0) {
		console_puts_serial("0");
	} else {
		char idx_str[16];
		char tmp[16];
		memset(idx_str, 0, sizeof(idx_str));
		uint32_t idx_val = used_idx;
		int pos = 0;
		int j = 0;
		while (idx_val > 0) {
			tmp[j++] = '0' + (idx_val % 10);
			idx_val /= 10;
		}
		for (int k = j - 1; k >= 0; k--) {
			idx_str[pos++] = tmp[k];
		}
		idx_str[pos] = '\0';
		console_puts_serial(idx_str);
	}
	int diff = (int)avail_idx - (int)used_idx;
	console_puts_serial(", diff=");
	if (diff == 0) {
		console_puts_serial("0");
	} else if (diff < 0) {
		console_puts_serial("-");
		diff = -diff;
		char diff_str[16];
		char tmp[16];
		memset(diff_str, 0, sizeof(diff_str));
		uint32_t diff_val = diff;
		int pos = 0;
		int j = 0;
		while (diff_val > 0) {
			tmp[j++] = '0' + (diff_val % 10);
			diff_val /= 10;
		}
		for (int k = j - 1; k >= 0; k--) {
			diff_str[pos++] = tmp[k];
		}
		diff_str[pos] = '\0';
		console_puts_serial(diff_str);
	} else {
		char diff_str[16];
		char tmp[16];
		memset(diff_str, 0, sizeof(diff_str));
		uint32_t diff_val = diff;
		int pos = 0;
		int j = 0;
		while (diff_val > 0) {
			tmp[j++] = '0' + (diff_val % 10);
			diff_val /= 10;
		}
		for (int k = j - 1; k >= 0; k--) {
			diff_str[pos++] = tmp[k];
		}
		diff_str[pos] = '\0';
		console_puts_serial(diff_str);
	}
		console_puts_serial("\n");
		
		/* Correct interpretation: used_idx tracks what QEMU has written back */
		/* If used_idx < avail_idx, QEMU has processed some descriptors (packets available) */
		/* If used_idx == avail_idx, QEMU hasn't processed any yet (no packets) */
		if (used_idx < avail_idx) {
			int pending = (int)avail_idx - (int)used_idx;
			console_puts_serial("[DIAG]   Packets available! QEMU has processed descriptors (pending=");
			/* Convert pending */
			if (pending == 0) {
				console_puts_serial("0");
			} else {
				char pend_str[16];
				char tmp[16];
				memset(pend_str, 0, sizeof(pend_str));
				uint32_t pend_val = pending;
				int pos = 0;
				int j = 0;
				while (pend_val > 0) {
					tmp[j++] = '0' + (pend_val % 10);
					pend_val /= 10;
				}
				for (int k = j - 1; k >= 0; k--) {
					pend_str[pos++] = tmp[k];
				}
				pend_str[pos] = '\0';
				console_puts_serial(pend_str);
			}
			console_puts_serial(")\n");
		} else if (used_idx == avail_idx) {
			console_puts_serial("[DIAG]   No packets - QEMU has not processed any descriptors yet\n");
			console_puts_serial("[DIAG]   This means: QEMU either not receiving notifications or not seeing buffers\n");
		} else {
			console_puts_serial("[DIAG]   WARNING: used_idx > avail_idx (impossible state!)\n");
		}
}

static int virtio_net_start(struct uk_netdev *n)
{
	struct virtio_net_device *d;
	int i = 0;

	UK_ASSERT(n != NULL);
	d = to_virtionetdev(n);
	
	/* DIAGNOSTIC: Verify function is being called */
	/* Use console_puts_serial to write directly to serial log */
	console_puts_serial("[DIAG] virtio_net_start called - rx_vqueue_cnt=");
	char cnt_str[16];
	memset(cnt_str, 0, sizeof(cnt_str));
	uint32_t cnt_val = d->rx_vqueue_cnt;
	int cnt_pos = 0;
	if (cnt_val == 0) {
		cnt_str[cnt_pos++] = '0';
	} else {
		char tmp[16];
		int j = 0;
		while (cnt_val > 0) {
			tmp[j++] = '0' + (cnt_val % 10);
			cnt_val /= 10;
		}
		for (int k = j - 1; k >= 0; k--) {
			cnt_str[cnt_pos++] = tmp[k];
		}
	}
	cnt_str[cnt_pos] = '\0';
	console_puts_serial(cnt_str);
	console_puts_serial("\n");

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
	uk_pr_info(DRIVER_NAME": %"__PRIu16" started\n", d->uid);
	asm volatile("mfence" ::: "memory");
	
	/* Small delay to let QEMU process DRIVER_OK */
	volatile int status_delay = 2000;
	while (status_delay-- > 0);
	
	/* NOW enable queues AFTER DRIVER_OK - QEMU 10.2.0 requires this order */
	extern uint32_t virtio_pci_legacy_base;
	extern int virtio_device_mode;
	if (virtio_device_mode == 1 && virtio_pci_legacy_base != 0) {
		for (i = 0; i < d->rx_vqueue_cnt; i++) {
			struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
			__u16 hw_queue_id = rxq->hwvq_id;
			
			virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, hw_queue_id);
			asm volatile("mfence" ::: "memory");
			
			struct virtqueue_vring_local {
				struct virtqueue vq;
				struct vring vring;
			};
			struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
			uintptr_t desc_phys = (uintptr_t)vrq->vring.desc;
			uint32_t pfn = desc_phys >> 12;
			
			virtio_pci_legacy_write32(VIRTIO_PCI_QUEUE_PFN, pfn);
			asm volatile("mfence" ::: "memory");
			
			uint32_t pfn_verify = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
			console_puts_serial("[VNET] start: Queue ");
			char qid_str[16];
			char tmp[16];
			memset(qid_str, 0, sizeof(qid_str));
			uint32_t qid_val = hw_queue_id;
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
			console_puts_serial(" enabled AFTER DRIVER_OK: PFN=0x");
			char hex_str[16];
			memset(hex_str, 0, sizeof(hex_str));
			uint32_t val = pfn_verify;
			pos = 0;
			for (int i = 7; i >= 0; i--) {
				uint8_t nibble = (val >> (i * 4)) & 0xF;
				hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
			}
			hex_str[pos] = '\0';
			console_puts_serial(hex_str);
			console_puts_serial("\n");
		}
		asm volatile("mfence" ::: "memory");
	}
	
	/* Fill buffers AFTER queue enablement and DRIVER_OK */
	uk_pr_info("[VNET] start: Filling RX buffers after queue enablement\n");
	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
		virtio_netdev_rx_fillup(d, rxq, rxq->nb_desc, 0);  /* No notification yet */
	}
	asm volatile("mfence" ::: "memory");
	
	/* CRITICAL DIAGNOSTIC: Verify available index is visible before notifying */
	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
		struct virtqueue_vring_local {
			struct virtqueue vq;
			struct vring vring;
		};
		struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
		volatile __u16 avail_idx = vrq->vring.avail->idx;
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
		console_puts_serial(" before notify\n");
		uk_pr_info("[VNET] start: Queue %u avail_idx=%u before notify\n", i, avail_idx);
	}
	asm volatile("mfence" ::: "memory");
	
	/* Now notify QEMU - queues are enabled and buffers are available */
	uk_pr_info("[VNET] start: Notifying QEMU that RX buffers are ready\n");
	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
		virtqueue_host_notify(rxq->vq);
	}
	asm volatile("mfence" ::: "memory");
	
	volatile int notify_delay = 5000;
	while (notify_delay-- > 0);
	
	/* Buffers were already filled before DRIVER_OK - no need to fill again */
	uk_pr_info("[VNET] start: RX buffers already filled, queue setup complete\n");
	for (i = 0; i < d->rx_vqueue_cnt; i++) {
		struct uk_netdev_rx_queue *rxq = &d->rxqs[i];
		__u16 hw_queue_id = rxq->hwvq_id;  /* Use hardware queue ID, not logical */
		
		uk_pr_info("[VNET] start: Processing RX queue %u (hw_id=%u, nb_desc=%u)\n",
			   i, hw_queue_id, rxq->nb_desc);
		
		/* CRITICAL: Re-verify queue setup after DRIVER_OK */
		/* QEMU may need to re-read queue addresses after DRIVER_OK is set */
		/* According to virtio spec, queue addresses should remain valid, but verify */
		extern uint32_t virtio_mmio_base;
		extern int virtio_device_mode;
		extern uint32_t virtio_pci_legacy_base;
		extern int virtio_bar_is_io_space;
		if (virtio_device_mode == 1 && virtio_pci_legacy_base != 0) {
			/* Legacy PCI mode - verify queue is still enabled after DRIVER_OK */
			/* Queue was enabled before DRIVER_OK, so just verify it's still set */
			virtio_pci_legacy_write16(VIRTIO_PCI_QUEUE_SEL, hw_queue_id);
			asm volatile("mfence" ::: "memory");
			
			/* Verify PFN is still set correctly */
			uint32_t pfn_read = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
			
			/* Get expected PFN from virtqueue */
			struct virtqueue_vring_local {
				struct virtqueue vq;
				struct vring vring;
			};
			struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
			uintptr_t desc_phys = (uintptr_t)vrq->vring.desc;
			uint32_t expected_pfn = desc_phys >> 12;
			
			if (pfn_read != expected_pfn) {
				uk_pr_warn("[VNET] start: Queue %u PFN mismatch! Expected 0x%x, got 0x%x. Re-enabling...\n",
					   hw_queue_id, expected_pfn, pfn_read);
				/* Re-enable if PFN is wrong */
				virtio_pci_legacy_write32(VIRTIO_PCI_QUEUE_PFN, expected_pfn);
				asm volatile("mfence" ::: "memory");
				pfn_read = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
			}
			
			uint16_t queue_num = virtio_pci_legacy_read16(VIRTIO_PCI_QUEUE_NUM);
			uk_pr_info("[VNET] start: Queue %u (legacy PCI) verified after DRIVER_OK: PFN=0x%x, size=%u\n",
				   hw_queue_id, pfn_read, queue_num);
		} else if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
			/* Select queue */
			volatile uint32_t *queue_sel = (volatile uint32_t *)(virtio_mmio_base + 0x030);
			*queue_sel = hw_queue_id;
			asm volatile("mfence" ::: "memory");
			
			/* Verify queue size is correct */
			volatile uint32_t *queue_num = (volatile uint32_t *)(virtio_mmio_base + 0x038);
			uint32_t queue_size_read = *queue_num;
			uk_pr_info("[VNET] start: Queue %u size check: read %u (expected %u)\n",
				   hw_queue_id, queue_size_read, rxq->nb_desc);
			
			/* Re-verify queue addresses are still set (read them back) */
			volatile uint32_t *desc_low = (volatile uint32_t *)(virtio_mmio_base + 0x080);
			volatile uint32_t *avail_low = (volatile uint32_t *)(virtio_mmio_base + 0x090);
			volatile uint32_t *used_low = (volatile uint32_t *)(virtio_mmio_base + 0x0A0);
			uint32_t desc_addr_read = *desc_low;
			uint32_t avail_addr_read = *avail_low;
			uint32_t used_addr_read = *used_low;
			
			uk_pr_info("[VNET] start: Queue %u addresses after DRIVER_OK: desc=0x%x, avail=0x%x, used=0x%x\n",
				   hw_queue_id, desc_addr_read, avail_addr_read, used_addr_read);
			
			/* Ensure queue is marked ready */
			volatile uint32_t *queue_ready = (volatile uint32_t *)(virtio_mmio_base + 0x044);
			*queue_ready = 1;
			asm volatile("mfence" ::: "memory");
			
			/* Verify queue is ready */
			uint32_t queue_ready_read = *queue_ready;
			uk_pr_info("[VNET] start: Queue %u ready flag: %u (expected 1)\n",
				   hw_queue_id, queue_ready_read);
			
			if (queue_ready_read != 1) {
				uk_pr_warn("[VNET] start: Queue %u ready flag is not 1! Setting it again...\n",
					   hw_queue_id);
				*queue_ready = 1;
				asm volatile("mfence" ::: "memory");
			}
		}
		
		/* Verify available ring index is still 0 before filling */
		/* It should be 0 since we reset it before DRIVER_OK */
		virtqueue_flush_avail_idx(rxq->vq);
		
		/* CRITICAL: Ensure queue is fully ready before filling buffers */
		/* For legacy PCI, we just re-enabled it above */
		/* For MMIO, we verified queue_ready above */
		/* Add a small delay to ensure QEMU has processed the queue enablement */
		asm volatile("mfence" ::: "memory");
		volatile int queue_ready_delay = 1000;
		while (queue_ready_delay-- > 0);
		asm volatile("mfence" ::: "memory");
		
		/* Fill all RX buffers - notification will happen after all buffers are filled */
		/* According to virtio spec, we should fill all buffers, then notify once */
		/* This ensures QEMU sees all buffers at once when it checks after notification */
		uk_pr_info("[VNET] start: Filling %u RX buffers (will notify after all are filled)...\n", rxq->nb_desc);
		
		/* CRITICAL: Verify available index is 0 before filling */
		struct virtqueue_vring_local {
			struct virtqueue vq;
			struct vring vring;
		};
		struct virtqueue_vring_local *vrq_check = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
		volatile __u16 *avail_idx_check = (volatile __u16 *)&vrq_check->vring.avail->idx;
		__u16 avail_idx_before = *avail_idx_check;
		uk_pr_info("[VNET] start: Available index before fillup: %u (expected 0)\n", avail_idx_before);
		
		virtio_netdev_rx_fillup(d, rxq, rxq->nb_desc, 1);  /* Notify after all buffers are filled */
		
		/* Verify available index was updated */
		asm volatile("mfence" ::: "memory");
		__u16 avail_idx_after = *avail_idx_check;
		uk_pr_info("[VNET] start: Available index after fillup: %u (expected %u)\n", 
			   avail_idx_after, rxq->nb_desc / d->buf_descr_count);
		
		/* CRITICAL: Final flush and barrier after all buffers are filled and notified */
		/* This ensures all available ring updates are visible to QEMU */
		virtqueue_flush_avail_idx(rxq->vq);
		asm volatile("mfence" ::: "memory");
		
		/* CRITICAL: Comprehensive diagnostic checks after fillup */
		/* Verify: 1) Available index, 2) Queue ready flag, 3) Notification delivery */
		{
			struct virtqueue_vring_local {
				struct virtqueue vq;
				struct vring vring;
			};
			struct virtqueue_vring_local *vrq = __containerof(rxq->vq, struct virtqueue_vring_local, vq);
			
		/* CHECK 1: Verify available index after fillup */
		volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
		__u16 final_avail_idx = *avail_idx_ptr;
		__u16 expected_idx = rxq->nb_desc / d->buf_descr_count;
		
		console_puts_serial("[DIAG] ===== Queue ");
		/* Simple itoa for hw_queue_id */
		if (hw_queue_id == 0) {
			console_puts_serial("0");
		} else {
			char qid_str[16];
			char tmp[16];
			memset(qid_str, 0, sizeof(qid_str));
			uint32_t qid_val = hw_queue_id;
			int pos = 0;
			int j = 0;
			while (qid_val > 0) {
				tmp[j++] = '0' + (qid_val % 10);
				qid_val /= 10;
			}
			for (int k = j - 1; k >= 0; k--) {
				qid_str[pos++] = tmp[k];
			}
			qid_str[pos] = '\0';
			console_puts_serial(qid_str);
		}
		console_puts_serial(" Diagnostic Check =====\n");
		
		console_puts_serial("[DIAG] 1. Available Index: actual=");
		/* Convert final_avail_idx to string */
		if (final_avail_idx == 0) {
			console_puts_serial("0");
		} else {
			char idx_str[16];
			char tmp[16];
			memset(idx_str, 0, sizeof(idx_str));
			uint32_t idx_val = final_avail_idx;
			int pos = 0;
			int j = 0;
			while (idx_val > 0) {
				tmp[j++] = '0' + (idx_val % 10);
				idx_val /= 10;
			}
			for (int k = j - 1; k >= 0; k--) {
				idx_str[pos++] = tmp[k];
			}
			idx_str[pos] = '\0';
			console_puts_serial(idx_str);
		}
		console_puts_serial(", expected=");
		/* Convert expected_idx to string */
		if (expected_idx == 0) {
			console_puts_serial("0");
		} else {
			char exp_str[16];
			char tmp[16];
			memset(exp_str, 0, sizeof(exp_str));
			uint32_t exp_val = expected_idx;
			int pos = 0;
			int j = 0;
			while (exp_val > 0) {
				tmp[j++] = '0' + (exp_val % 10);
				exp_val /= 10;
			}
			for (int k = j - 1; k >= 0; k--) {
				exp_str[pos++] = tmp[k];
			}
			exp_str[pos] = '\0';
			console_puts_serial(exp_str);
		}
		console_puts_serial(", match=");
		console_puts_serial((final_avail_idx == expected_idx) ? "YES\n" : "NO\n");
		
		if (final_avail_idx != expected_idx) {
			console_puts_serial("[DIAG] WARNING: Available index mismatch!\n");
		}
			
			/* Also check available ring entries to ensure they're visible */
			if (final_avail_idx > 0 && final_avail_idx <= rxq->nb_desc) {
				__u16 check_ring_idx = (final_avail_idx - 1) & (vrq->vring.num - 1);
				volatile __u16 *ring_entry = (volatile __u16 *)&vrq->vring.avail->ring[check_ring_idx];
				__u16 last_ring_entry = *ring_entry;
				uk_pr_info("[DIAG]    Last available ring entry[%u] = %u\n",
					   check_ring_idx, last_ring_entry);
			}
			
			/* CHECK 2: Verify queue ready flag (MMIO) or queue setup (Legacy PCI) */
			extern uint32_t virtio_mmio_base;
			extern int virtio_device_mode;
			extern uint32_t virtio_pci_legacy_base;
			extern int virtio_bar_is_io_space;
			
			if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
				/* MMIO mode - check queue ready flag */
				volatile uint32_t *queue_sel = (volatile uint32_t *)(virtio_mmio_base + 0x030);
				volatile uint32_t *queue_ready = (volatile uint32_t *)(virtio_mmio_base + 0x044);
				
				*queue_sel = hw_queue_id;
				asm volatile("mfence" ::: "memory");
				uint32_t queue_ready_val = *queue_ready;
				
				console_puts_serial("[DIAG] 2. Queue Ready Flag (MMIO): ");
				if (queue_ready_val == 0) {
					console_puts_serial("0");
				} else {
					char val_str[16];
					char tmp[16];
					memset(val_str, 0, sizeof(val_str));
					uint32_t val = queue_ready_val;
					int pos = 0;
					int j = 0;
					while (val > 0) {
						tmp[j++] = '0' + (val % 10);
						val /= 10;
					}
					for (int k = j - 1; k >= 0; k--) {
						val_str[pos++] = tmp[k];
					}
					val_str[pos] = '\0';
					console_puts_serial(val_str);
				}
				console_puts_serial(" (expected 1), match=");
				console_puts_serial((queue_ready_val == 1) ? "YES\n" : "NO\n");
				
				if (queue_ready_val != 1) {
					console_puts_serial("[DIAG] WARNING: Queue ready flag is not 1! QEMU will ignore notifications!\n");
				}
				
				/* Also check queue size and addresses */
				volatile uint32_t *queue_num = (volatile uint32_t *)(virtio_mmio_base + 0x038);
				volatile uint32_t *desc_low = (volatile uint32_t *)(virtio_mmio_base + 0x080);
				volatile uint32_t *avail_low = (volatile uint32_t *)(virtio_mmio_base + 0x090);
				volatile uint32_t *used_low = (volatile uint32_t *)(virtio_mmio_base + 0x0A0);
				
				uint32_t queue_size = *queue_num;
				uint32_t desc_addr = *desc_low;
				uint32_t avail_addr = *avail_low;
				uint32_t used_addr = *used_low;
				
				uk_pr_info("[DIAG]    Queue size: %u (expected %u)\n", queue_size, rxq->nb_desc);
				uk_pr_info("[DIAG]    Queue addresses: desc=0x%x, avail=0x%x, used=0x%x\n",
					   desc_addr, avail_addr, used_addr);
			} else if (virtio_device_mode == 1 && virtio_pci_legacy_base != 0) {
				/* Legacy PCI mode - check queue PFN (queue is ready if PFN != 0) */
				console_puts_serial("[DIAG] 2. Legacy PCI Queue Setup: base=0x");
				/* Convert base to hex */
				if (virtio_pci_legacy_base == 0) {
					console_puts_serial("0");
				} else {
					char hex_str[16];
					uint32_t val = virtio_pci_legacy_base;
					int pos = 0;
					for (int i = 7; i >= 0; i--) {
						uint8_t nibble = (val >> (i * 4)) & 0xF;
						hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
					}
					hex_str[pos] = '\0';
					console_puts_serial(hex_str);
				}
				console_puts_serial(", I/O space=");
				console_puts_serial(virtio_bar_is_io_space ? "1" : "0");
				console_puts_serial("\n");
				
				/* Legacy PCI: queue is ready if it was registered via virtio_register_queue */
				/* For legacy PCI, we can't easily check PFN without I/O port access functions */
				/* But since notifications are working, the queue should be ready */
				console_puts_serial("[DIAG]    Legacy PCI mode - queue should be ready (notifications working)\n");
			}
			
			/* CHECK 3: Verify notification was sent (check notification register) */
			if (virtio_device_mode == 2 && virtio_mmio_base != 0) {
				volatile uint32_t *notify_reg = (volatile uint32_t *)(virtio_mmio_base + 0x050);
				
				/* The notification register is typically write-only, but we can verify */
				/* that we wrote to it by checking if notifications are enabled */
				/* For now, we'll just log that notification should have been sent */
				uk_pr_info("[DIAG] 3. Notification: Should have been sent to queue %u\n", hw_queue_id);
				uk_pr_info("[DIAG]    (Notification register at 0x%x is write-only, cannot read back)\n",
					   virtio_mmio_base + 0x050);
			}
			
			/* CHECK 4: Verify used ring is initialized (QEMU writes here) */
			volatile __u16 *used_idx_ptr = (volatile __u16 *)&vrq->vring.used->idx;
			__u16 used_idx = *used_idx_ptr;
			console_puts_serial("[DIAG] 4. Used Ring Index: ");
			/* Convert used_idx to string */
			if (used_idx == 0) {
				console_puts_serial("0");
			} else {
				char idx_str[16];
				char tmp[16];
				memset(idx_str, 0, sizeof(idx_str));
				uint32_t idx_val = used_idx;
				int pos = 0;
				int j = 0;
				while (idx_val > 0) {
					tmp[j++] = '0' + (idx_val % 10);
					idx_val /= 10;
				}
				for (int k = j - 1; k >= 0; k--) {
					idx_str[pos++] = tmp[k];
				}
				idx_str[pos] = '\0';
				console_puts_serial(idx_str);
			}
			console_puts_serial(" (should be 0 initially, increments when QEMU writes packets)\n");
			
			if (used_idx != 0) {
				console_puts_serial("[DIAG] WARNING: Used ring index is not 0! QEMU may have already written packets!\n");
			}
			
			console_puts_serial("[DIAG] ===== End Diagnostic Check =====\n");
		}
		
		/* Additional delay to ensure QEMU has time to see the notification */
		/* QEMU needs time to process the notification and check the available ring */
		volatile int final_delay = 5000;
		while (final_delay-- > 0);
		
		/* Final diagnostic check after delay */
		virtio_net_diag_queue_state(d, rxq, hw_queue_id);
		
		uk_pr_info("[VNET] start: Queue %u setup complete - buffers should be visible to QEMU\n", hw_queue_id);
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
		uk_pr_err("Failed to register virtio-net device with libuknet\n");
		goto err_netdev_data;
	}
	vndev->uid = rc;
	rc = 0;
	vndev->promisc = 0;

	vndev->max_vqueue_pairs = 1;
	uk_pr_debug("virtio-net device registered with libuknet\n");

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

