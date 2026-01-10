/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Simplified virtqueue implementation for MiniKraft
 * Based on Unikraft's virtqueue implementation
 */

#include "../include/virtio/virtqueue.h"
#include "../include/virtio/virtio_ring.h"
#include "../include/virtio/virtio_bus.h"
#include "../include/uk/print.h"
#include "../kernel/console.h"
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

/* Force QEMU to see the available ring index by reading and writing it back */
/* This ensures the index is visible in cache/memory after DRIVER_OK */
void virtqueue_flush_avail_idx(struct virtqueue *vq) {
    struct virtqueue_vring *vrq;

    UK_ASSERT(vq);
    vrq = to_virtqueue_vring(vq);

    if (!vrq->vring.avail) {
        return;
    }

    volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
    /* Read current index to force memory access */
    __u16 current_idx = *avail_idx_ptr;

    /* CRITICAL: Check ALL descriptors in available ring for INDIRECT flags */
    /* QEMU will error with "Invalid size for indirect buffer table" if it sees INDIRECT */
    /* This check must happen BEFORE we notify QEMU */
    {
        volatile __u16 *ring = (volatile __u16 *)vrq->vring.avail->ring;
        __u16 num = vrq->vring.num;
        int found_indirect = 0;
        
        for (__u16 i = 0; i < current_idx && i < num; i++) {
            __u16 desc_idx = ring[i & (num - 1)];
            if (desc_idx < num) {
                struct vring_desc *desc = &vrq->vring.desc[desc_idx];
                /* Check if this descriptor or any in its chain has INDIRECT flag */
                __u16 chain_idx = desc_idx;
                int chain_depth = 0;
                while (chain_depth < 256) {  /* Prevent infinite loops */
                    struct vring_desc *chain_desc = &vrq->vring.desc[chain_idx];
                    if (chain_desc->flags & VRING_DESC_F_INDIRECT) {
                        uk_pr_err("[VQ] CRITICAL: Descriptor %u in available ring has INDIRECT flag! Clearing it.\n", chain_idx);
                        chain_desc->flags &= ~VRING_DESC_F_INDIRECT;
                        chain_desc->addr = 0;
                        chain_desc->len = 0;
                        found_indirect = 1;
                        asm volatile("mfence" ::: "memory");
                    }
                    if (!(chain_desc->flags & VRING_DESC_F_NEXT)) {
                        break;  /* End of chain */
                    }
                    chain_idx = chain_desc->next;
                    if (chain_idx >= num) {
                        break;  /* Invalid next index */
                    }
                    chain_depth++;
                }
            }
        }
        
        if (found_indirect) {
            uk_pr_err("[VQ] CRITICAL: Found INDIRECT flags in available ring! This will cause QEMU errors.\n");
            asm volatile("mfence" ::: "memory");
        }
    }

    /* CRITICAL: Write the index back with a memory barrier to ensure QEMU sees it */
    /* This forces the value to be written to memory, not just cache */
    *avail_idx_ptr = current_idx;

    /* Memory barrier to ensure write is visible to all CPUs/QEMU */
    /* This is critical - QEMU must see the updated index */
    asm volatile("mfence" ::: "memory");

    /* CRITICAL: Also ensure the available ring entries are visible */
    /* QEMU reads both the ring entries and the index */
    /* We need to ensure all ring entries up to the current index are in memory */
    volatile __u16 *ring = (volatile __u16 *)vrq->vring.avail->ring;
    __u16 num = vrq->vring.num;

    /* Read and write back each ring entry to ensure they're in memory */
    /* This forces cache coherency for the entire available ring */
    for (__u16 i = 0; i < num && i < current_idx; i++) {
        volatile __u16 val = ring[i];
        /* Write it back to force memory write */
        ring[i] = val;
    }
    
    /* Also ensure flags are visible */
    volatile __u16 *flags_ptr = (volatile __u16 *)&vrq->vring.avail->flags;
    __u16 flags = *flags_ptr;
    *flags_ptr = flags;
    
    /* Final barrier to ensure all writes are visible to QEMU */
    asm volatile("mfence" ::: "memory");
    
    /* Debug: Log the flush */
    static __u32 flush_count = 0;
    if (++flush_count <= 10 || (flush_count % 100 == 0)) {
        uk_pr_info("[VQ] flush_avail_idx: queue_id=%u, idx=%u, num=%u\n",
                   vq->queue_id, current_idx, num);
    }
}

/* Reset available ring index to 0 */
/* This is used when reinitializing the queue after DRIVER_OK */
void virtqueue_reset_avail_idx(struct virtqueue *vq) {
    struct virtqueue_vring *vrq;
    int i;
    
    UK_ASSERT(vq);
    vrq = to_virtqueue_vring(vq);
    
    if (vrq->vring.avail) {
        volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
        *avail_idx_ptr = 0;
        
        /* CRITICAL: Clear the available ring array to prevent QEMU from reading garbage */
        /* QEMU might read from the ring array even if idx is 0, so we need to clear it */
        volatile __u16 *ring = (volatile __u16 *)vrq->vring.avail->ring;
        __u16 num = vrq->vring.num;
        for (i = 0; i < num; i++) {
            ring[i] = 0;
        }
        
        /* Also clear flags */
        vrq->vring.avail->flags = 0;
        
        /* Memory barrier to ensure all writes are visible */
        asm volatile("mfence" ::: "memory");
    }
}

#define to_virtqueue_vring(vq) \
    __containerof(vq, struct virtqueue_vring, vq)

static inline void virtqueue_ring_update_avail(struct virtqueue_vring *vrq,
                                               __u16 idx)
{
    __u16 avail_idx;
    volatile __u16 *avail_idx_ptr;

    /* CRITICAL: Validate descriptor index before writing */
    /* QEMU will reject indices >= queue size, causing "Guest says index X is available" error */
    if (unlikely(idx >= vrq->vring.num)) {
        uk_pr_err("virtqueue: Invalid descriptor index %u (queue size %u)\n",
                  idx, vrq->vring.num);
        return; /* Don't write invalid index */
    }

    /* CRITICAL: Read current available ring index */
    /* According to virtio spec, we write the descriptor index to ring[idx], then increment idx */
    avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
    __u16 current_idx = *avail_idx_ptr;
    
    /* Calculate position in available ring (must be power-of-2 for bitwise AND to work) */
    /* The available ring is a circular buffer, so we use modulo arithmetic */
    avail_idx = current_idx & (vrq->vring.num - 1);
    
    /* STEP 1: Write the descriptor index to the available ring at the current position */
    /* According to virtio spec 2.6.5.2: "Place the head of the descriptor chain into the next
     * free slot in the ring." */
    volatile __u16 *ring = (volatile __u16 *)vrq->vring.avail->ring;
    ring[avail_idx] = (__u16)idx; /* Explicit cast to ensure 16-bit value */
    
    /* STEP 2: Memory barrier - ensure ring entry is written before index update */
    /* This is critical per virtio spec: "The driver MUST perform a suitable memory barrier
     * before the idx field update to ensure the device sees the descriptor update first." */
    asm volatile("mfence" ::: "memory");
    
    /* STEP 3: Increment available ring index - this tells QEMU a new buffer is available */
    /* According to virtio spec 2.6.5.2: "Update idx field to add the ring entry with the
     * head index of the descriptor chain used." */
    /* CRITICAL: Use read-modify-write pattern to ensure cache coherency */
    /* Read current value, increment, write back - this forces memory access */
    __u16 new_idx = current_idx + 1;
    
    /* Write the new index value */
    *avail_idx_ptr = new_idx;
    
    /* CRITICAL: Read back the value to force a memory access and ensure write completed */
    /* This helps ensure the write is flushed from cache to memory */
    volatile __u16 verify_idx = *avail_idx_ptr;
    (void)verify_idx; /* Use the value to prevent optimization */
    
    /* STEP 4: Memory barrier after index update - ensure index is visible before notification */
    /* This ensures QEMU sees the updated index when it checks after notification */
    asm volatile("mfence" ::: "memory");
}

static inline void virtqueue_detach_desc(struct virtqueue_vring *vrq,
                                        __u16 head_idx)
{
    struct vring_desc *desc;
    struct virtqueue_desc_info *vq_info;
    __u16 idx = head_idx;
    __u16 next_idx;
    __u16 descs_to_clear[256]; /* Max descriptors in a chain */
    int desc_count = 0;
    int i;

    desc = &vrq->vring.desc[head_idx];
    vq_info = &vrq->vq_info[head_idx];
    vrq->desc_avail += vq_info->desc_count;
    
    /* First, collect all descriptor indices in the chain */
    descs_to_clear[desc_count++] = head_idx;
    vq_info->desc_count--;
    
    /* Traverse the chain to find all descriptors */
    while (desc->flags & VRING_DESC_F_NEXT && vq_info->desc_count > 0) {
        idx = desc->next;
        desc = &vrq->vring.desc[idx];
        descs_to_clear[desc_count++] = idx;
        vq_info->desc_count--;
    }

    UK_ASSERT(vq_info->desc_count == 0);
    UK_ASSERT(desc_count <= 256); /* Sanity check */

    /* CRITICAL: Now clear all descriptors in the chain */
    /* This prevents QEMU from seeing stale INDIRECT flags when descriptors are reused */
    /* We must clear flags, addr, and len to ensure clean state */
    for (i = 0; i < desc_count; i++) {
        desc = &vrq->vring.desc[descs_to_clear[i]];
        desc->flags = 0;
        desc->addr = 0;
        desc->len = 0;
    }
    /* Memory barrier to ensure all clears are visible */
    asm volatile("mfence" ::: "memory");

    /* Link the chain back to free list (use the last descriptor) */
    desc = &vrq->vring.desc[descs_to_clear[desc_count - 1]];
    desc->next = vrq->head_free_desc;
    vrq->head_free_desc = head_idx;
    
    /* Final memory barrier */
    asm volatile("mfence" ::: "memory");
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

    /* CRITICAL: Memory barrier before notification */
    /* According to virtio spec 2.6.5: "After this the driver performs a memory barrier, */
    /* then notifies the device of the new available descriptors." */
    /* This ensures all available ring updates are visible before QEMU checks */
    asm volatile("mfence" ::: "memory");

    /* CRITICAL: Verify available ring is visible and correct before notifying QEMU */
    /* In legacy PCI mode, QEMU reads the available ring from descriptor table address */
    /* We must ensure the available ring index is visible to QEMU before notification */
    if (vrq && vrq->vring.avail) {
        volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
        __u16 avail_idx = *avail_idx_ptr;
        
        /* Force a read-back of the available index to ensure it's in memory */
        asm volatile("mfence" ::: "memory");
        avail_idx = *avail_idx_ptr;  /* Read again after barrier */
        
        /* Verify descriptor table address matches what QEMU will read from PFN */
        uintptr_t desc_addr = (uintptr_t)vrq->vring.desc;
        uintptr_t avail_addr = (uintptr_t)vrq->vring.avail;
        uint32_t avail_offset = (uint32_t)(avail_addr - desc_addr);
        
        /* Log diagnostic information before notification (only for first few notifications) */
        static __u32 notify_pre_check_count = 0;
        if (++notify_pre_check_count <= 3 || (notify_pre_check_count % 100 == 0)) {
            console_puts_serial("[VQ] host_notify PRE-CHECK: avail_idx=");
            /* Convert avail_idx to string */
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
            console_puts_serial(", desc_addr=0x");
            /* Convert desc_addr to hex */
            char hex_str[32];
            uint64_t val = desc_addr;
            int pos = 0;
            for (int i = 15; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            hex_str[pos] = '\0';
            console_puts_serial(hex_str);
            console_puts_serial(", avail_offset=0x");
            /* Convert avail_offset to hex */
            if (avail_offset == 0) {
                console_puts_serial("0");
            } else {
                char hex_str2[16];
                val = avail_offset;
                pos = 0;
                for (int i = 7; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str2[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str2[pos] = '\0';
                console_puts_serial(hex_str2);
            }
            console_puts_serial("\n");
            
            if (avail_idx == 0) {
                console_puts_serial("[VQ] WARNING: Available index is 0 - QEMU will see no buffers!\n");
            }
        }
    }
    
    /* Final memory barrier to ensure all ring updates are visible to QEMU */
    asm volatile("mfence" ::: "memory");

    /* Always notify if we have a notify function */
    /* For RX queues, QEMU needs to know about buffers immediately */
    if (vq->vq_notify_host) {
        /* Update last_notified_idx to track what we've notified about */
        /* This is used by virtqueue_notify_enabled for optimization */
        vrq->last_notified_idx = vrq->vring.avail->idx;
        
        /* Send notification to QEMU */
        /* According to virtio spec, this writes to QueueNotify register */
        vq->vq_notify_host(vq->vdev, vq->queue_id);
        
        /* Memory barrier after notification to ensure it's complete */
        asm volatile("mfence" ::: "memory");
        
        /* CRITICAL DIAGNOSTIC: Verify what QEMU would read from available ring */
        /* In legacy PCI mode, QEMU uses PFN to get descriptor table, then calculates available ring */
        /* Available ring = descriptor_table + (num_descriptors * sizeof(vring_desc)) */
        /* Let's verify the available ring is at the expected location and has correct index */
        if (vrq && vrq->vring.desc && vrq->vring.avail) {
            uintptr_t desc_addr = (uintptr_t)vrq->vring.desc;
            uintptr_t avail_addr = (uintptr_t)vrq->vring.avail;
            uint32_t expected_avail_offset = vrq->vring.num * 16; /* sizeof(vring_desc) = 16 */
            uint32_t actual_avail_offset = (uint32_t)(avail_addr - desc_addr);
            volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
            __u16 avail_idx = *avail_idx_ptr;
            
            /* Log this diagnostic periodically (first 3 times, then every 100) */
            static __u32 qemu_read_check_count = 0;
            if (++qemu_read_check_count <= 3 || (qemu_read_check_count % 100 == 0)) {
                console_puts_serial("[VQ] QEMU read check: desc=0x");
                /* Convert desc_addr to hex */
                char hex_str[32];
                uint64_t val = desc_addr;
                int pos = 0;
                for (int i = 15; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str[pos] = '\0';
                console_puts_serial(hex_str);
                console_puts_serial(", avail=0x");
                val = avail_addr;
                pos = 0;
                for (int i = 15; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str[pos] = '\0';
                console_puts_serial(hex_str);
                console_puts_serial(", expected_offset=0x");
                val = expected_avail_offset;
                pos = 0;
                for (int i = 7; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str[pos] = '\0';
                console_puts_serial(hex_str);
                console_puts_serial(", actual_offset=0x");
                val = actual_avail_offset;
                pos = 0;
                for (int i = 7; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str[pos] = '\0';
                console_puts_serial(hex_str);
                console_puts_serial(", avail_idx=");
                /* Convert avail_idx */
                if (avail_idx == 0) {
                    console_puts_serial("0");
                } else {
                    char idx_str[16];
                    char tmp[16];
                    memset(idx_str, 0, sizeof(idx_str));
                    uint32_t idx_val = avail_idx;
                    pos = 0;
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
                
                if (actual_avail_offset != expected_avail_offset) {
                    console_puts_serial("[VQ] WARNING: Available ring offset mismatch! QEMU may calculate wrong address!\n");
                }
                
                /* Calculate what QEMU would read: PFN * 4096 + expected_offset */
                uint32_t pfn = (uint32_t)(desc_addr >> 12);
                uintptr_t qemu_desc_addr = (uintptr_t)pfn * 4096;
                uintptr_t qemu_avail_addr = qemu_desc_addr + expected_avail_offset;
                console_puts_serial("[VQ] QEMU would read: PFN=0x");
                val = pfn;
                pos = 0;
                for (int i = 7; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str[pos] = '\0';
                console_puts_serial(hex_str);
                console_puts_serial(", desc_addr_calc=0x");
                val = qemu_desc_addr;
                pos = 0;
                for (int i = 15; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str[pos] = '\0';
                console_puts_serial(hex_str);
                console_puts_serial(", avail_addr_calc=0x");
                val = qemu_avail_addr;
                pos = 0;
                for (int i = 15; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str[pos] = '\0';
                console_puts_serial(hex_str);
                console_puts_serial("\n");
                
                /* CRITICAL: Verify first few descriptors that QEMU would read */
                /* QEMU reads descriptors starting from descriptor_table address */
                /* If descriptors are invalid, QEMU won't process them */
                /* Always check this for RX queue (queue_id 0) to diagnose why QEMU isn't processing */
                if (qemu_desc_addr == desc_addr && vrq->vring.desc && avail_idx > 0) {
                    /* Check first descriptor in available ring */
                    /* For RX queue (queue_id 0), always show this diagnostic */
                    /* For other queues, show first few times */
                    if (vq->queue_id == 0 || qemu_read_check_count <= 5) {
                        __u16 first_desc_idx = vrq->vring.avail->ring[0];
                        if (first_desc_idx < vrq->vring.num) {
                            struct vring_desc *first_desc = &vrq->vring.desc[first_desc_idx];
                            console_puts_serial("[VQ] First available descriptor: idx=");
                            /* Convert first_desc_idx */
                            if (first_desc_idx == 0) {
                                console_puts_serial("0");
                            } else {
                                char idx_str[16];
                                char tmp[16];
                                memset(idx_str, 0, sizeof(idx_str));
                                uint32_t idx_val = first_desc_idx;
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
                            console_puts_serial(", addr=0x");
                            /* Convert first_desc->addr to hex */
                            uint64_t desc_addr_val = first_desc->addr;
                            char addr_hex[32];
                            memset(addr_hex, 0, sizeof(addr_hex));
                            val = desc_addr_val;
                            pos = 0;
                            int started = 0;
                            for (int i = 15; i >= 0; i--) {
                                uint8_t nibble = (val >> (i * 4)) & 0xF;
                                if (nibble != 0 || started || i == 0) {
                                    addr_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                                    started = 1;
                                }
                            }
                            if (pos == 0) {
                                addr_hex[pos++] = '0';
                            }
                            addr_hex[pos] = '\0';
                            console_puts_serial(addr_hex);
                            console_puts_serial(", len=");
                            /* Convert first_desc->len */
                            if (first_desc->len == 0) {
                                console_puts_serial("0");
                            } else {
                                char len_str[16];
                                char tmp[16];
                                memset(len_str, 0, sizeof(len_str));
                                uint32_t len_val = first_desc->len;
                                pos = 0;
                                int j = 0;
                                while (len_val > 0) {
                                    tmp[j++] = '0' + (len_val % 10);
                                    len_val /= 10;
                                }
                                for (int k = j - 1; k >= 0; k--) {
                                    len_str[pos++] = tmp[k];
                                }
                                len_str[pos] = '\0';
                                console_puts_serial(len_str);
                            }
                            console_puts_serial(", flags=0x");
                            /* Convert flags to hex */
                            uint16_t flags_val = first_desc->flags;
                            char flags_hex[8];
                            memset(flags_hex, 0, sizeof(flags_hex));
                            val = flags_val;
                            pos = 0;
                            for (int i = 3; i >= 0; i--) {
                                uint8_t nibble = (val >> (i * 4)) & 0xF;
                                flags_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                            }
                            flags_hex[pos] = '\0';
                            console_puts_serial(flags_hex);
                            console_puts_serial("\n");
                            
                            if (first_desc->addr == 0 || first_desc->len == 0) {
                                console_puts_serial("[VQ] WARNING: First descriptor has zero addr or len! QEMU may reject it!\n");
                            }
                            if (first_desc->flags & VRING_DESC_F_INDIRECT) {
                                console_puts_serial("[VQ] CRITICAL ERROR: First descriptor has INDIRECT flag! QEMU will error!\n");
                            }
                        }
                    }
                }
                
                if (qemu_desc_addr != desc_addr) {
                    console_puts_serial("[VQ] CRITICAL: QEMU descriptor address mismatch! QEMU will read from wrong address!\n");
                    console_puts_serial("[VQ]   Actual desc: 0x");
                    val = desc_addr;
                    pos = 0;
                    for (int i = 15; i >= 0; i--) {
                        uint8_t nibble = (val >> (i * 4)) & 0xF;
                        hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                    }
                    hex_str[pos] = '\0';
                    console_puts_serial(hex_str);
                    console_puts_serial(", QEMU reads: 0x");
                    val = qemu_desc_addr;
                    pos = 0;
                    for (int i = 15; i >= 0; i--) {
                        uint8_t nibble = (val >> (i * 4)) & 0xF;
                        hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                    }
                    hex_str[pos] = '\0';
                    console_puts_serial(hex_str);
                    console_puts_serial(" (error: 0x");
                    val = desc_addr - qemu_desc_addr;
                    pos = 0;
                    for (int i = 7; i >= 0; i--) {
                        uint8_t nibble = (val >> (i * 4)) & 0xF;
                        hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                    }
                    hex_str[pos] = '\0';
                    console_puts_serial(hex_str);
                    console_puts_serial(" bytes)\n");
                }
            }
        }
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
        
        /* CRITICAL: Validate buffer length - zero-sized buffers are not allowed */
        if (unlikely(segs->sg_len == 0)) {
            uk_pr_err("virtqueue: Zero-sized buffer segment %d not allowed (addr=%p)\n",
                      i, segs->sg_base);
            return -EINVAL;
        }
        
        /* CRITICAL: Read next descriptor index from free list FIRST, before any modifications */
        /* The free list uses the 'next' field to chain unused descriptors */
        /* We must read this BEFORE we modify any fields of the current descriptor */
        __u16 next_idx = vrq->vring.desc[idx].next;
        
        /* Validate next index from free list */
        if (unlikely(next_idx >= vrq->vring.num && next_idx != VIRTQUEUE_MAX_SIZE)) {
            uk_pr_err("[VQ] ERROR: Invalid next descriptor index %u from free list (queue size %u)\n",
                      next_idx, vrq->vring.num);
            return -EINVAL;
        }
        
        /* CRITICAL: Ensure next descriptor is clean before we use it */
        /* QEMU will read it when traversing the chain, so it must not have stale INDIRECT flags */
        if (i < total_desc - 1 && next_idx < vrq->vring.num) {
            struct vring_desc *next_desc = &vrq->vring.desc[next_idx];
            if (unlikely(next_desc->flags & VRING_DESC_F_INDIRECT)) {
                uk_pr_err("[VQ] WARNING: Next descriptor %u has INDIRECT flag! Clearing it.\n", next_idx);
                next_desc->flags = 0;
                next_desc->addr = 0;
                next_desc->len = 0;
                asm volatile("mfence" ::: "memory");
            }
        }
        
        /* CRITICAL: Clear ALL descriptor fields first to prevent QEMU from misinterpreting them */
        /* QEMU will error with "Invalid size for indirect buffer table" if it sees INDIRECT flag */
        /* We must clear flags BEFORE setting address/length to prevent race conditions */
        /* But we've already read next_idx, so it's safe to clear fields now */
        vrq->vring.desc[idx].flags = 0;
        /* Memory barrier to ensure flags are cleared before setting other fields */
        asm volatile("mfence" ::: "memory");
        
        /* Now set address and length - flags are already cleared */
        vrq->vring.desc[idx].addr = (__u64)(uintptr_t)segs->sg_base;
        vrq->vring.desc[idx].len = (__u32)segs->sg_len;
        
        /* CRITICAL: Set the 'next' field to point to the next descriptor in our chain */
        /* QEMU uses this field to traverse the descriptor chain for this buffer */
        /* Only valid if NEXT flag is set - otherwise QEMU ignores it */
        if (i < total_desc - 1) {
            /* Set next to point to the next descriptor in our chain */
            vrq->vring.desc[idx].next = next_idx;
        } else {
            /* Last descriptor - NEXT flag is not set, so next field is ignored by QEMU */
            /* Clear it anyway to be safe and prevent QEMU from accidentally reading it */
            vrq->vring.desc[idx].next = 0;
        }
        
        /* Memory barrier before setting flags to ensure address/length/next are visible */
        asm volatile("mfence" ::: "memory");
        
        /* Set flags: WRITE for RX buffers (host writes to guest), NEXT for chaining */
        /* CRITICAL: Only set WRITE and NEXT flags - NEVER set INDIRECT */
        __u16 desc_flags = 0;
        if (i >= read_bufs)
            desc_flags |= VRING_DESC_F_WRITE;
        if (i < total_desc - 1)
            desc_flags |= VRING_DESC_F_NEXT;
        
        /* Verify INDIRECT flag is not accidentally set */
        if (unlikely(desc_flags & VRING_DESC_F_INDIRECT)) {
            uk_pr_err("[VQ] ERROR - INDIRECT flag in desc_flags! This should never happen.\n");
            desc_flags &= ~VRING_DESC_F_INDIRECT;
        }
        
        /* Set flags atomically - includes NEXT flag if there's a next descriptor */
        vrq->vring.desc[idx].flags = desc_flags;
        
        /* Final memory barrier to ensure all fields are visible to QEMU */
        asm volatile("mfence" ::: "memory");
        
        /* Double-check flags after setting */
        if (unlikely(vrq->vring.desc[idx].flags & VRING_DESC_F_INDIRECT)) {
            uk_pr_err("[VQ] ERROR - INDIRECT flag set after assignment! idx=%u, flags=0x%x\n",
                      idx, vrq->vring.desc[idx].flags);
            vrq->vring.desc[idx].flags &= ~VRING_DESC_F_INDIRECT;
            asm volatile("mfence" ::: "memory");
        }
        
        /* Debug: Log descriptor setup for first few descriptors */
        static __u32 desc_setup_count = 0;
        if (++desc_setup_count <= 10) {
            uk_pr_info("[VQ] desc_setup: idx=%u, addr=0x%llx, len=%u, flags=0x%x, next=%u\n",
                       idx, (unsigned long long)vrq->vring.desc[idx].addr,
                       vrq->vring.desc[idx].len, vrq->vring.desc[idx].flags,
                       vrq->vring.desc[idx].next);
        }
        
        /* Move to next descriptor for next iteration */
        idx = next_idx;
    }
    
    /* Final memory barrier to ensure all descriptor writes are complete */
    /* In a VM environment, mfence should be sufficient for cache coherency */
    /* QEMU accesses guest memory through memory mappings, so barriers should work */
    asm volatile("mfence" ::: "memory");
    
    return idx;
}

int virtqueue_hasdata(struct virtqueue *vq)
{
    struct virtqueue_vring *vring;
    __u16 used_idx, last_idx;
    int has_data;

    UK_ASSERT(vq);
    vring = to_virtqueue_vring(vq);
    
    /* CRITICAL: Full memory barrier before reading used->idx (written by host/QEMU) */
    /* QEMU writes to the used ring from a different "CPU" context */
    /* We need to ensure we see QEMU's writes, not cached values */
    asm volatile("mfence" ::: "memory");
    
    /* Read both values with volatile pointers to prevent caching */
    /* Use volatile pointers to force fresh reads from memory each time */
    volatile __u16 *used_idx_ptr = (volatile __u16 *)&vring->vring.used->idx;
    volatile __u16 *last_idx_ptr = (volatile __u16 *)&vring->last_used_desc_idx;
    
    /* Force fresh reads from memory - QEMU may have just written to used->idx */
    /* Read multiple times to ensure we get the latest value */
    used_idx = *used_idx_ptr;
    /* Small delay to allow for memory propagation */
    asm volatile("" ::: "memory");
    used_idx = *used_idx_ptr; /* Read again to ensure we have latest */
    last_idx = *last_idx_ptr;
    
    /* Another barrier after reads to ensure they complete */
    asm volatile("mfence" ::: "memory");
    
    has_data = (last_idx != used_idx);
    
    /* Debug: Log when we detect data OR periodically to see the state */
    static __u32 check_count = 0;
    if (has_data || (++check_count % 1000 == 0)) {
        /* Also check what's actually in the used ring for debugging */
        /* This helps us see if QEMU is writing entries before updating idx */
        __u16 ring_idx = last_idx & (vring->vring.num - 1);
        volatile struct vring_used_elem *check_elem = 
            (volatile struct vring_used_elem *)&vring->vring.used->ring[ring_idx];
        
        /* Read ring entry with volatile to see if QEMU wrote anything */
        __u32 check_id = check_elem->id;
        __u32 check_len = check_elem->len;
        
        uk_pr_info("[VQ] hasdata: queue_id=%u, used_idx=%u, last_idx=%u, has_data=%d, ring[%u].id=%u, ring[%u].len=%u\n",
                   vq->queue_id, used_idx, last_idx, has_data, ring_idx, check_id, check_len);
        
        /* If used_idx != last_idx but we think there's no data, check ring entry */
        if (used_idx != last_idx && !has_data) {
            uk_pr_warn("[VQ] hasdata: Index mismatch but has_data=false! used_idx=%u, last_idx=%u\n",
                       used_idx, last_idx);
        }
    }
    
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
    
    /* Debug: Log dequeue attempts */
    static __u32 dequeue_attempts = 0;
    if (++dequeue_attempts <= 20 || (dequeue_attempts % 1000 == 0)) {
        uk_pr_info("[VQ] dequeue: queue_id=%u, used_idx=%u, last_idx=%u\n",
                   vq->queue_id, current_used_idx, last_idx);
    }
    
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
    __u32 pkt_len = (len) ? elem->len : 0;
    
    /* Debug: Log successful dequeue */
    uk_pr_info("[VQ] dequeue SUCCESS: queue_id=%u, head_idx=%u, len=%u, cookie=%p\n",
               vq->queue_id, head_idx, pkt_len, vrq->vq_info[head_idx].cookie);
    
    if (len)
        *len = pkt_len;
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
    
    /* CRITICAL: Validate head_idx before using it */
    /* If head_idx is invalid, we'll write a bad value to the available ring */
    /* This causes QEMU to error with "Guest says index X is available" */
    if (unlikely(head_idx >= vrq->vring.num)) {
        uk_pr_err("virtqueue: Invalid head_free_desc %u (queue size %u)\n",
                  head_idx, vrq->vring.num);
        return -EINVAL;
    }
    
    /* CRITICAL: Ensure descriptor is clean before using it */
    /* Even though it should have been cleared when returned to free list, */
    /* we need to ensure it's clean to prevent QEMU from seeing stale INDIRECT flags */
    {
        struct vring_desc *desc_check = &vrq->vring.desc[head_idx];
        if (unlikely(desc_check->flags & VRING_DESC_F_INDIRECT)) {
            uk_pr_err("[VQ] WARNING: Descriptor %u from free list has INDIRECT flag! Clearing it.\n", head_idx);
            desc_check->flags = 0;
            desc_check->addr = 0;
            desc_check->len = 0;
            asm volatile("mfence" ::: "memory");
        }
    }
    
    UK_ASSERT(cookie);
    vrq->vq_info[head_idx].cookie = cookie;
    vrq->vq_info[head_idx].desc_count = total_desc;

    idx = virtqueue_buffer_enqueue_segments(vrq, head_idx, sg,
            read_bufs, write_bufs);
    
    /* Validate idx after enqueue */
    if (unlikely(idx >= vrq->vring.num && idx != VIRTQUEUE_MAX_SIZE)) {
        uk_pr_err("virtqueue: Invalid next descriptor index %u (queue size %u)\n",
                  idx, vrq->vring.num);
        return -EINVAL;
    }
    
    vrq->head_free_desc = idx;
    vrq->desc_avail -= total_desc;

    /* CRITICAL: Verify entire descriptor chain is properly set up before making it visible to QEMU */
    /* QEMU will read the entire chain, so all descriptors must be valid */
    __u16 check_idx = head_idx;
    __u16 chain_count = 0;
    int check_i;
    for (check_i = 0; check_i < total_desc && chain_count < total_desc; check_i++) {
        struct vring_desc *check_desc = &vrq->vring.desc[check_idx];
        
        /* Verify descriptor is valid */
        if (unlikely(check_desc->flags & VRING_DESC_F_INDIRECT)) {
            uk_pr_err("[VQ] ERROR: Descriptor %u in chain has INDIRECT flag set! flags=0x%x\n",
                      check_idx, check_desc->flags);
            check_desc->flags &= ~VRING_DESC_F_INDIRECT;
            asm volatile("mfence" ::: "memory");
        }
        
        if (unlikely(check_desc->len == 0)) {
            uk_pr_err("[VQ] ERROR: Descriptor %u in chain has zero length!\n", check_idx);
        }
        
        if (unlikely(check_desc->addr == 0)) {
            uk_pr_err("[VQ] ERROR: Descriptor %u in chain has zero address!\n", check_idx);
        }
        
        chain_count++;
        if (check_desc->flags & VRING_DESC_F_NEXT) {
            check_idx = check_desc->next;
            if (unlikely(check_idx >= vrq->vring.num && check_idx != VIRTQUEUE_MAX_SIZE)) {
                uk_pr_err("[VQ] ERROR: Invalid next index %u in descriptor chain!\n", check_idx);
                break;
            }
        } else {
            break; /* End of chain */
        }
    }
    
    if (unlikely(chain_count != total_desc)) {
        uk_pr_err("[VQ] ERROR: Descriptor chain length mismatch! Expected %u, found %u\n",
                  total_desc, chain_count);
    }
    
    /* Memory barrier to ensure all descriptor writes are visible before updating available ring */
    /* In a VM environment, memory barriers should be sufficient for cache coherency */
    /* QEMU accesses guest memory through memory mappings that should respect barriers */
    asm volatile("mfence" ::: "memory");
    
    /* Debug: Dump actual descriptor values that QEMU will see */
    if (write_bufs > 0) {
        uk_pr_info("[VQ] Descriptor chain dump (QEMU will read these):\n");
        check_idx = head_idx;
        for (check_i = 0; check_i < chain_count && check_i < 5; check_i++) {
            struct vring_desc *check_desc = &vrq->vring.desc[check_idx];
            uk_pr_info("[VQ]   desc[%u]: addr=0x%llx, len=%u, flags=0x%x, next=%u\n",
                       check_idx, (unsigned long long)check_desc->addr,
                       check_desc->len, check_desc->flags, check_desc->next);
            if (check_desc->flags & VRING_DESC_F_NEXT) {
                check_idx = check_desc->next;
            } else {
                break;
            }
        }
    }
    
    /* Now update available ring - all descriptors in chain are fully set up and flushed */
    virtqueue_ring_update_avail(vrq, head_idx);
    
    /* Debug: Log buffer enqueue */
    static __u32 enqueue_count = 0;
    if (write_bufs > 0 || (++enqueue_count <= 20)) {
        volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
        __u16 avail_idx = *avail_idx_ptr;
        uk_pr_info("[VQ] enqueue: queue_id=%u, head_idx=%u, write_bufs=%u, avail_idx=%u, desc_avail=%u, chain_len=%u\n",
                   vq->queue_id, head_idx, write_bufs, avail_idx, vrq->desc_avail, chain_count);
    }
    
    /* NOTE: For RX queues, we do NOT notify here during fillup */
    /* Notifications should be sent once after all buffers are filled */
    /* This prevents excessive notifications and ensures QEMU sees all buffers at once */
    /* The caller (virtio_netdev_rx_fillup) will handle notification after fillup */
    /* Per-buffer notifications during batch fillup can confuse QEMU */
    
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
    
    /* CRITICAL: Initialize ALL descriptor fields to prevent QEMU from misinterpreting them */
    /* If flags are not cleared, QEMU might see VRING_DESC_F_INDIRECT and try to read indirect table */
    /* This causes "Invalid size for indirect buffer table" error */
    for (i = 0; i < nr_desc; i++) {
        vrq->vring.desc[i].addr = 0;
        vrq->vring.desc[i].len = 0;
        vrq->vring.desc[i].flags = 0;  /* CRITICAL: Clear flags to prevent INDIRECT flag */
        if (i < nr_desc - 1)
            vrq->vring.desc[i].next = i + 1;
        else
            vrq->vring.desc[i].next = VIRTQUEUE_MAX_SIZE;
    }
    
    /* CRITICAL: Initialize available ring index to 0 */
    /* QEMU reads this to know how many buffers are available */
    /* If this isn't initialized, QEMU won't see any buffers */
    if (vrq->vring.avail) {
        /* Clear the entire available ring structure to prevent QEMU from reading garbage */
        /* This is critical - QEMU might read from the ring array even if idx is 0 */
        memset((void *)vrq->vring.avail, 0, sizeof(__u16) * (3 + nr_desc));
        
        /* Explicitly set idx to 0 after clearing */
        vrq->vring.avail->idx = 0;
        vrq->vring.avail->flags = 0;
        
        /* Memory barrier to ensure initialization is visible */
        asm volatile("mfence" ::: "memory");
        
        /* Verify initialization */
        if (vrq->vring.avail->idx != 0) {
            uk_pr_err("virtqueue: Failed to initialize available ring index (got %u)\n",
                      vrq->vring.avail->idx);
        }
    }
    
    /* CRITICAL: Initialize used ring index to 0 */
    /* This is where QEMU writes completed packet descriptors */
    /* We track this with last_used_desc_idx to detect new packets */
    if (vrq->vring.used) {
        /* Clear the entire used ring structure */
        /* QEMU will write here when packets arrive */
        memset((void *)vrq->vring.used, 0, 
               sizeof(__u16) * 3 + sizeof(struct vring_used_elem) * nr_desc);
        
        /* Explicitly set idx to 0 - QEMU will increment this when writing packets */
        vrq->vring.used->idx = 0;
        vrq->vring.used->flags = 0;
        
        /* Memory barrier to ensure initialization is visible */
        asm volatile("mfence" ::: "memory");
        
        /* Verify initialization */
        if (vrq->vring.used->idx != 0) {
            uk_pr_err("virtqueue: Failed to initialize used ring index (got %u)\n",
                      vrq->vring.used->idx);
        }
    }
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

    /* CRITICAL: For legacy PCI mode, QEMU uses PFN (page frame number) to access descriptor table */
    /* The descriptor table MUST be page-aligned, or QEMU will read from the wrong address */
    /* QEMU calculates descriptor address as: PFN * 4096, so if descriptor isn't page-aligned, */
    /* QEMU will read from the wrong address and won't see the available ring correctly */
    extern void *kmalloc_aligned(size_t size, size_t alignment);
    vrq->vring_mem = kmalloc_aligned(ring_size, PAGE_SIZE);
    if (!vrq->vring_mem) {
        rc = -ENOMEM;
        goto err_freevq;
    }
    
    /* Verify alignment */
    if (((uintptr_t)vrq->vring_mem & (PAGE_SIZE - 1)) != 0) {
        uk_pr_err("virtqueue: CRITICAL - vring_mem is not page-aligned! addr=0x%lx\n",
                  (unsigned long)vrq->vring_mem);
        kfree(vrq->vring_mem);
        rc = -EINVAL;
        goto err_freevq;
    }
    
    memset(vrq->vring_mem, 0, ring_size);
    
    /* Log alignment for debugging - this is critical for legacy PCI */
    /* Use console_puts_serial to ensure it appears in log */
    uintptr_t vring_addr = (uintptr_t)vrq->vring_mem;
    uint32_t pfn = (uint32_t)(vring_addr >> 12);
    int is_aligned = (vring_addr & (PAGE_SIZE - 1)) == 0;
    
    console_puts_serial("[VQ] Allocated page-aligned vring memory: addr=0x");
    /* Convert address to hex - use proper 64-bit conversion */
    char hex_str[32];
    memset(hex_str, 0, sizeof(hex_str));
    uint64_t val = vring_addr;
    int pos = 0;
    /* Skip leading zeros, but show at least one digit */
    int started = 0;
    for (int i = 15; i >= 0; i--) {
        uint8_t nibble = (val >> (i * 4)) & 0xF;
        if (nibble != 0 || started || i == 0) {
            hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            started = 1;
        }
    }
    if (pos == 0) {
        hex_str[pos++] = '0';
    }
    hex_str[pos] = '\0';
    console_puts_serial(hex_str);
    console_puts_serial(", PFN=0x");
    /* Convert PFN to hex */
    if (pfn == 0) {
        console_puts_serial("0");
    } else {
        char pfn_hex[16];
        memset(pfn_hex, 0, sizeof(pfn_hex));
        val = pfn;
        pos = 0;
        started = 0;
        for (int i = 7; i >= 0; i--) {
            uint8_t nibble = (val >> (i * 4)) & 0xF;
            if (nibble != 0 || started || i == 0) {
                pfn_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                started = 1;
            }
        }
        if (pos == 0) {
            pfn_hex[pos++] = '0';
        }
        pfn_hex[pos] = '\0';
        console_puts_serial(pfn_hex);
    }
    console_puts_serial(", page_aligned=");
    console_puts_serial(is_aligned ? "YES" : "NO");
    console_puts_serial("\n");
    
    if ((vring_addr & (PAGE_SIZE - 1)) != 0) {
        console_puts_serial("[VQ] ERROR: vring_mem is NOT page-aligned! This will cause QEMU to read wrong address!\n");
    }
    
    virtqueue_vring_init(vrq, nr_descs, align);
    vrq->uses_event_idx = VIRTIO_FEATURE_HAS(vdev->features, VIRTIO_F_EVENT_IDX);
    vrq->last_notified_idx = 0;

    vq = &vrq->vq;
    vq->queue_id = queue_id;
    vq->vdev = vdev;
    vq->vq_callback = callback;
    vq->vq_notify_host = notify;
    
    /* CRITICAL: Ensure ALL descriptors are properly initialized before registering with QEMU */
    /* QEMU might read any descriptor in the table, so we must ensure they're all clean */
    /* Double-check all descriptors are clean and use mfence (not clflush - clflush doesn't work in VMs) */
    {
        int i;
        for (i = 0; i < nr_descs; i++) {
            /* CRITICAL: Force clear all fields to prevent QEMU from seeing INDIRECT flag */
            /* Even if vring_init cleared them, we must ensure they're truly zero */
            vrq->vring.desc[i].addr = 0;
            vrq->vring.desc[i].len = 0;
            vrq->vring.desc[i].flags = 0;  /* CRITICAL: Must be 0, not INDIRECT */
            /* Verify descriptor is clean */
            if (unlikely(vrq->vring.desc[i].flags & VRING_DESC_F_INDIRECT)) {
                uk_pr_err("[VQ] ERROR: Descriptor %u STILL has INDIRECT flag after clearing! flags=0x%x\n", 
                         i, vrq->vring.desc[i].flags);
                vrq->vring.desc[i].flags = 0;
                asm volatile("mfence" ::: "memory");
            }
        }
    }
    /* CRITICAL: Full memory barrier to ensure all descriptor writes are visible to QEMU */
    /* In a VM, mfence is sufficient - clflush doesn't work correctly */
    asm volatile("mfence" ::: "memory");
    
    /* CRITICAL: Register the queue with QEMU before returning */
    /* QEMU needs to know about the queue (addresses, size) before it can use it */
    /* This must be done after the vring is initialized but before buffers are added */
    /* Use the actual addresses from the vring structure, not calculated ones */
    extern void virtio_register_queue(struct virtio_dev *vdev, __u16 queue_id, 
                                      void *desc_addr, void *avail_addr, void *used_addr, __u16 queue_size);
    virtio_register_queue(vdev, queue_id, 
                          vrq->vring.desc, vrq->vring.avail, vrq->vring.used, nr_descs);
    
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

/* Virtio bus notification - implemented in virtio_bus.c */
extern uint32_t virtio_mmio_base;
extern uint32_t virtio_pci_legacy_base;
extern int virtio_device_mode;
extern int virtio_bar_is_io_space;
extern uint8_t virtio_pci_bus;
extern uint8_t virtio_pci_device;
extern uint8_t virtio_pci_function;
extern uint32_t pci_read_bar(uint8_t bus, uint8_t device, uint8_t function, uint8_t bar);

/* I/O port access functions for legacy PCI I/O space */
static inline uint16_t io_inw(uint16_t port) {
    uint16_t value;
    asm volatile("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_outw(uint16_t port, uint16_t value) {
    asm volatile("outw %0, %1" : : "a"(value), "Nd"(port));
}

/* Proper notify function - notifies QEMU that buffers are available */
/* This is CRITICAL - QEMU will not forward packets without this notification */
static void notify_host(struct virtio_dev *vdev, __u16 queue_id) {
    (void)vdev; /* Unused parameter */
    extern uint32_t virtio_mmio_base;
    
    /* DIAGNOSTIC: Always log when notify_host is called */
    static __u32 notify_count = 0;
    notify_count++;
    console_puts_serial("[VQ] notify_host ENTRY: queue_id=");
    /* Simple itoa for queue_id */
    if (queue_id == 0) {
        console_puts_serial("0");
    } else {
        char qid_str[16];
        char tmp[16];
        memset(qid_str, 0, sizeof(qid_str));
        uint32_t qid_val = queue_id;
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
    console_puts_serial(", notify_count=");
    /* Convert notify_count */
    if (notify_count == 0) {
        console_puts_serial("0");
    } else {
        char cnt_str[16];
        char tmp[16];
        memset(cnt_str, 0, sizeof(cnt_str));
        uint32_t cnt_val = notify_count;
        int pos = 0;
        int j = 0;
        while (cnt_val > 0) {
            tmp[j++] = '0' + (cnt_val % 10);
            cnt_val /= 10;
        }
        for (int k = j - 1; k >= 0; k--) {
            cnt_str[pos++] = tmp[k];
        }
        cnt_str[pos] = '\0';
        console_puts_serial(cnt_str);
    }
    console_puts_serial("\n");
    
    /* Check device mode and use appropriate notification mechanism */
    console_puts_serial("[VQ] notify_host: device_mode=");
    if (virtio_device_mode == 0) {
        console_puts_serial("0 (unknown)");
    } else if (virtio_device_mode == 1) {
        console_puts_serial("1 (legacy PCI)");
    } else if (virtio_device_mode == 2) {
        console_puts_serial("2 (MMIO)");
    } else {
        console_puts_serial("? (invalid)");
    }
    console_puts_serial(", mmio_base=0x");
    /* Convert virtio_mmio_base to hex string */
    if (virtio_mmio_base == 0) {
        console_puts_serial("0");
    } else {
        char hex_str[16];
        uint32_t val = virtio_mmio_base;
        int pos = 0;
        for (int i = 7; i >= 0; i--) {
            uint8_t nibble = (val >> (i * 4)) & 0xF;
            hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
        }
        hex_str[pos] = '\0';
        console_puts_serial(hex_str);
    }
    console_puts_serial(", legacy_base=0x");
    /* Convert virtio_pci_legacy_base to hex string */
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
    console_puts_serial("\n");
    
    if (virtio_device_mode == 1) {
        /* Legacy PCI mode - use I/O ports or memory-mapped legacy registers */
        if (virtio_pci_legacy_base == 0) {
            /* Base is 0 - try to re-read BAR0 to get the correct address */
            console_puts_serial("[VQ] WARNING: Legacy PCI base is 0, attempting to re-read BAR0...\n");
            
            /* Re-read BAR0 from PCI config space */
            uint32_t bar0 = pci_read_bar(virtio_pci_bus, virtio_pci_device, virtio_pci_function, 0);
            console_puts_serial("[VQ] Re-read BAR0 = 0x");
            /* Convert bar0 to hex */
            if (bar0 == 0) {
                console_puts_serial("0");
            } else {
                char hex_str[16];
                uint32_t val = bar0;
                int pos = 0;
                for (int i = 7; i >= 0; i--) {
                    uint8_t nibble = (val >> (i * 4)) & 0xF;
                    hex_str[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
                }
                hex_str[pos] = '\0';
                console_puts_serial(hex_str);
            }
            console_puts_serial("\n");
            
            if (bar0 != 0 && bar0 != 0xFFFFFFFF) {
                if ((bar0 & 0x1) == 0) {
                    /* Memory space */
                    virtio_pci_legacy_base = bar0 & ~0xF;
                    virtio_bar_is_io_space = 0;
                    console_puts_serial("[VQ] Set legacy PCI base (memory) = 0x");
                } else {
                    /* I/O space */
                    virtio_pci_legacy_base = bar0 & ~0x3;
                    virtio_bar_is_io_space = 1;
                    console_puts_serial("[VQ] Set legacy PCI base (I/O) = 0x");
                }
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
                console_puts_serial("\n");
            } else {
                console_puts_serial("[VQ] ERROR: Invalid BAR0, cannot determine base address!\n");
                uk_pr_err("[VQ] notify_host: virtio_pci_legacy_base is 0 and BAR0 is invalid, cannot notify!\n");
                return;
            }
        }
        
        console_puts_serial("[VQ] notify_host: Using legacy PCI notification\n");
        
        /* Legacy PCI: Select queue first (offset 0x0E = VIRTIO_PCI_QUEUE_SEL) */
        if (virtio_bar_is_io_space) {
            uint16_t port = (uint16_t)(virtio_pci_legacy_base + 0x0E);
            io_outw(port, queue_id);
        } else {
            volatile uint16_t *queue_sel_reg = (volatile uint16_t *)(virtio_pci_legacy_base + 0x0E);
            *queue_sel_reg = queue_id;
        }
        asm volatile("mfence" ::: "memory");
        
        /* CRITICAL: For legacy PCI, verify queue is enabled (PFN != 0) before notifying */
        /* QEMU will ignore notifications if the queue isn't enabled */
        /* Use virtio_pci_legacy_read32 which handles both I/O space and memory space */
        uint32_t pfn_check = virtio_pci_legacy_read32(VIRTIO_PCI_QUEUE_PFN);
        if (pfn_check == 0) {
            console_puts_serial("[VQ] ERROR: Queue PFN is 0 before notification! Queue not enabled!\n");
            uk_pr_warn("[VQ] notify_host: Queue %u PFN is 0, queue is not enabled. QEMU will ignore notification!\n",
                       queue_id);
            return;
        }
        
        /* Log PFN value for debugging */
        if (queue_id == 0 && notify_count <= 5) {
            console_puts_serial("[VQ] Queue 0 PFN check before notify: 0x");
            char pfn_hex[16];
            memset(pfn_hex, 0, sizeof(pfn_hex));
            uint32_t val = pfn_check;
            int pos = 0;
            for (int i = 7; i >= 0; i--) {
                uint8_t nibble = (val >> (i * 4)) & 0xF;
                pfn_hex[pos++] = (nibble < 10) ? ('0' + nibble) : ('a' + nibble - 10);
            }
            pfn_hex[pos] = '\0';
            console_puts_serial(pfn_hex);
            console_puts_serial(" (queue is enabled)\n");
        }
        
        /* Legacy PCI: Write queue_id to QUEUE_NOTIFY (offset 0x10 = VIRTIO_PCI_QUEUE_NOTIFY) */
        console_puts_serial("[VQ] notify_host: Writing to legacy PCI notification register...\n");
        if (virtio_bar_is_io_space) {
            uint16_t port = (uint16_t)(virtio_pci_legacy_base + 0x10);
            io_outw(port, queue_id);
        } else {
            volatile uint16_t *notify_reg = (volatile uint16_t *)(virtio_pci_legacy_base + 0x10);
            *notify_reg = queue_id;
            /* Memory barrier after write to ensure notification is visible */
            asm volatile("mfence" ::: "memory");
            /* For memory-mapped I/O, read back to ensure write completed */
            volatile __u16 verify_notify = *notify_reg;
            if (verify_notify != queue_id) {
                console_puts_serial("[VQ] WARNING: Notification register read back mismatch! wrote=");
                /* Convert queue_id */
                if (queue_id == 0) {
                    console_puts_serial("0");
                } else {
                    char qid_str[16];
                    char tmp[16];
                    memset(qid_str, 0, sizeof(qid_str));
                    uint32_t qid_val = queue_id;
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
                console_puts_serial(", read=");
                /* Convert verify_notify */
                if (verify_notify == 0) {
                    console_puts_serial("0");
                } else {
                    char val_str[16];
                    char tmp[16];
                    memset(val_str, 0, sizeof(val_str));
                    uint32_t val_val = verify_notify;
                    int pos = 0;
                    int j = 0;
                    while (val_val > 0) {
                        tmp[j++] = '0' + (val_val % 10);
                        val_val /= 10;
                    }
                    for (int k = j - 1; k >= 0; k--) {
                        val_str[pos++] = tmp[k];
                    }
                    val_str[pos] = '\0';
                    console_puts_serial(val_str);
                }
                console_puts_serial("\n");
            }
        }
        asm volatile("mfence" ::: "memory");
        
        console_puts_serial("[VQ] notify_host: Legacy PCI notification written successfully\n");
        
    } else if (virtio_device_mode == 2) {
        /* Modern MMIO mode - use MMIO registers */
        if (virtio_mmio_base == 0) {
            console_puts_serial("[VQ] ERROR: MMIO base is 0, cannot notify!\n");
            uk_pr_err("[VQ] notify_host: virtio_mmio_base is 0, cannot notify!\n");
            return;
        }
        
        console_puts_serial("[VQ] notify_host: Using MMIO notification\n");
        
        /* According to virtio spec, we need to select the queue first, then notify */
        /* Select the queue (offset 0x030 = VIRTIO_MMIO_QUEUE_SEL) */
        volatile uint32_t *queue_sel_reg = (volatile uint32_t *)(virtio_mmio_base + 0x030);
        *queue_sel_reg = queue_id;
        /* Memory barrier to ensure queue selection is visible */
        asm volatile("mfence" ::: "memory");
        
        /* CRITICAL: Verify queue is ready before notifying (offset 0x044 = VIRTIO_MMIO_QUEUE_READY) */
        /* According to virtio spec, QEMU will ignore notifications if queue isn't ready */
        /* We MUST check this before notifying */
        volatile uint32_t *queue_ready_reg = (volatile uint32_t *)(virtio_mmio_base + 0x044);
        uint32_t queue_ready = *queue_ready_reg;
        
        console_puts_serial("[VQ] notify_host: queue_ready=");
        console_puts_serial(queue_ready == 1 ? "1" : "0");
        console_puts_serial("\n");
        
        /* CRITICAL: Only notify if queue is ready */
        /* If queue isn't ready, QEMU will ignore the notification */
        if (queue_ready != 1) {
            console_puts_serial("[VQ] ERROR: Queue not ready! Skipping notification!\n");
            uk_pr_warn("[VQ] notify_host: Queue %u not ready (ready=%u), skipping notification\n",
                       queue_id, queue_ready);
            uk_pr_warn("[VQ] notify_host: This is a CRITICAL error - QEMU will not process buffers!\n");
            return;
        }
        
        /* Write queue_id to QUEUE_NOTIFY register (offset 0x050) */
        /* According to virtio spec 4.2.4: "The driver notifies the device by writing
         * the virtqueue index to this register." */
        volatile uint32_t *notify_reg = (volatile uint32_t *)(virtio_mmio_base + 0x050);
        
        /* Memory barrier before notification write to ensure all previous writes are visible */
        /* This includes available ring updates, descriptor updates, etc. */
        asm volatile("mfence" ::: "memory");
        
        /* Write notification - this triggers QEMU to check the available ring */
        /* According to virtio spec, writing to this register causes QEMU to process the queue */
        console_puts_serial("[VQ] notify_host: Writing to MMIO notification register...\n");
        *notify_reg = queue_id;
        
        /* Memory barrier after notification to ensure write is visible to QEMU */
        /* QEMU should now see the notification and check the available ring */
        asm volatile("mfence" ::: "memory");
        
        /* Read back to verify write completed (helps ensure write is flushed) */
        /* Note: The notification register might be write-only, so this might always read 0 */
        /* But reading it helps ensure the write is flushed from cache */
        volatile uint32_t verify_notify = *notify_reg;
        (void)verify_notify; /* Use the value to prevent optimization */
        
        console_puts_serial("[VQ] notify_host: MMIO notification written successfully\n");
        
        if (notify_count <= 10) {
            uk_pr_info("[VQ] notify_host: ===== Notification Details (MMIO) =====\n");
            uk_pr_info("[VQ] notify_host: Queue ID: %u\n", queue_id);
            uk_pr_info("[VQ] notify_host: MMIO Base: 0x%x\n", virtio_mmio_base);
            uk_pr_info("[VQ] notify_host: Queue Ready: %u (must be 1)\n", queue_ready);
            uk_pr_info("[VQ] notify_host: Notification Register: 0x%x (wrote %u)\n",
                       virtio_mmio_base + 0x050, queue_id);
            uk_pr_info("[VQ] notify_host: Register Read Back: %u (may be 0 if write-only)\n",
                       verify_notify);
            uk_pr_info("[VQ] notify_host: Notification Count: %u\n", notify_count);
            uk_pr_info("[VQ] notify_host: QEMU should now check available ring for queue %u\n",
                       queue_id);
            uk_pr_info("[VQ] notify_host: ===== End Notification Details =====\n");
        }
        
    } else {
        /* Unknown device mode - cannot notify */
        console_puts_serial("[VQ] ERROR: Unknown device mode, cannot notify!\n");
        uk_pr_err("[VQ] notify_host: Unknown device mode %d, cannot notify!\n", virtio_device_mode);
        return;
    }
    
    if (notify_count <= 10 && virtio_device_mode == 1) {
        /* Additional logging for legacy PCI mode */
        uk_pr_info("[VQ] notify_host: ===== Notification Details (Legacy PCI) =====\n");
        uk_pr_info("[VQ] notify_host: Queue ID: %u\n", queue_id);
        uk_pr_info("[VQ] notify_host: Legacy PCI Base: 0x%x\n", virtio_pci_legacy_base);
        uk_pr_info("[VQ] notify_host: I/O Space: %d\n", virtio_bar_is_io_space);
        uk_pr_info("[VQ] notify_host: Notification Count: %u\n", notify_count);
        uk_pr_info("[VQ] notify_host: QEMU should now check available ring for queue %u\n",
                   queue_id);
        uk_pr_info("[VQ] notify_host: ===== End Notification Details =====\n");
    }
}

/* Wrapper for virtio_vqueue_setup */
struct virtqueue *virtio_vqueue_setup(struct virtio_dev *vdev, __u16 queue_id,
                                      __u16 nb_desc, virtqueue_callback_t callback,
                                      struct uk_alloc *a)
{
    return virtqueue_create(queue_id, nb_desc, 4096, callback, notify_host, vdev, a);
}

