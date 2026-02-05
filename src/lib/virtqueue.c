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
    /* Read current index to force memory access and get current value */
    /* This is the value that QEMU will see when it reads the available ring */
    __u16 current_idx = *avail_idx_ptr;
    
    /* CRITICAL: If index is 0, there are no buffers available - this is OK during initialization */
    /* But if we're flushing after filling buffers, the index should be > 0 */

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
#ifdef ENABLE_LOGGING
                        uk_pr_err("[VQ] CRITICAL: Descriptor %u in available ring has INDIRECT flag! Clearing it.\n", chain_idx);
#endif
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
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] CRITICAL: Found INDIRECT flags in available ring! This will cause QEMU errors.\n");
#endif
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

    /* CRITICAL: Force all available ring data to be visible to QEMU */
    /* In legacy PCI virtio, QEMU reads the available ring from physical memory */
    /* We need to ensure all ring entries and the index are fully written and visible */
    
    /* Step 1: Force write all ring entries to memory */
    /* QEMU will read these entries to get descriptor indices */
    for (__u16 i = 0; i < num && i < current_idx; i++) {
        volatile __u16 val = ring[i];
        /* Write it back to force memory write - this ensures QEMU sees the descriptor indices */
        ring[i] = val;
        /* Small delay to ensure write is processed */
        asm volatile("" ::: "memory");
    }
    
    /* Step 2: Ensure flags are visible */
    volatile __u16 *flags_ptr = (volatile __u16 *)&vrq->vring.avail->flags;
    __u16 flags = *flags_ptr;
    *flags_ptr = flags;
    
    /* Step 3: Re-read and re-write the index to ensure it's visible */
    /* The index is the most critical - QEMU checks this to see how many descriptors are available */
    __u16 final_idx = *avail_idx_ptr;
    *avail_idx_ptr = final_idx;
    
    /* Step 4: Force a complete memory barrier to ensure all writes are visible to QEMU */
    /* This is critical - QEMU must see both the ring entries AND the index */
    /* In a VM, mfence should be sufficient for cache coherency */
    asm volatile("mfence" ::: "memory");
    
    /* Step 5: Additional synchronization - read back to verify visibility */
    /* This forces the CPU to actually read from memory, ensuring writes are complete */
    volatile __u16 verify_idx = *avail_idx_ptr;
    volatile __u16 verify_flags = *flags_ptr;
    (void)verify_idx;  /* Use values to prevent optimization */
    (void)verify_flags;
    
    /* Memory barrier ensures visibility - no delay needed (callback-based) */
    asm volatile("mfence" ::: "memory");
    
    /* Debug: Log the flush */
    static __u32 flush_count = 0;
    if (++flush_count <= 10 || (flush_count % 100 == 0)) {
#ifdef ENABLE_LOGGING
        uk_pr_info("[VQ] flush_avail_idx: queue_id=%u, idx=%u, num=%u\n",
                   vq->queue_id, current_idx, num);
#endif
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
#ifdef ENABLE_LOGGING
        uk_pr_err("virtqueue: Invalid descriptor index %u (queue size %u)\n",
                  idx, vrq->vring.num);
#endif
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
    /* CRITICAL: avail_idx is already the position (modulo calculated above) */
    volatile __u16 *ring = (volatile __u16 *)vrq->vring.avail->ring;
    ring[avail_idx] = (__u16)idx; /* Explicit cast to ensure 16-bit value */
    
    /* Force memory write by reading back to ensure it's in memory and visible to QEMU */
    volatile __u16 verify_ring = ring[avail_idx];
    if (unlikely(verify_ring != idx)) {
#ifdef ENABLE_LOGGING
        uk_pr_err("[VQ] CRITICAL: Available ring write failed! Wrote %u, read back %u at pos %u\n",
                  idx, verify_ring, avail_idx);
#endif
        ring[avail_idx] = idx;  /* Retry write */
        asm volatile("mfence" ::: "memory");
        verify_ring = ring[avail_idx];
        if (verify_ring != idx) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] CRITICAL: Retry also failed! Available ring may not be accessible to QEMU!\n");
#endif
        }
    }
    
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
    __u16 desc_count_before = vrq->desc_avail;
    __u16 desc_count_to_add = vq_info->desc_count;
    
    /* CRITICAL: If desc_count is 0, manually count the descriptor chain */
    /* This can happen if vq_info was cleared or never set correctly */
    if (desc_count_to_add == 0) {
#ifdef ENABLE_LOGGING
        console_printf("[VQ] ERROR: detach_desc: head_idx=%u has desc_count=0! Manually counting chain...\n", head_idx);
#endif
        /* Manually traverse the chain to count descriptors */
        __u16 chain_count = 1;
        __u16 check_idx = head_idx;
        struct vring_desc *check_desc = &vrq->vring.desc[check_idx];
        while (check_desc->flags & VRING_DESC_F_NEXT) {
            check_idx = check_desc->next;
            if (check_idx >= vrq->vring.num && check_idx != VIRTQUEUE_MAX_SIZE) {
#ifdef ENABLE_LOGGING
                console_printf("[VQ] ERROR: Invalid next index %u in chain, stopping\n", check_idx);
#endif
                break;
            }
            check_desc = &vrq->vring.desc[check_idx];
            chain_count++;
            if (chain_count > 256) {
#ifdef ENABLE_LOGGING
                console_printf("[VQ] ERROR: Chain too long, stopping at 256\n");
#endif
                break;
            }
        }
        desc_count_to_add = chain_count;
        /* Update vq_info so the traversal below works correctly */
        vq_info->desc_count = chain_count;
#ifdef ENABLE_LOGGING
        console_printf("[VQ] Recovered: Manually counted %u descriptors in chain\n", chain_count);
#endif
    }
    
    /* CRITICAL: Validate head_idx BEFORE incrementing desc_avail */
    /* If head_idx is invalid, we can't add it to the free list, so don't increment desc_avail */
    if (unlikely(head_idx >= vrq->vring.num)) {
#ifdef ENABLE_LOGGING
        console_printf("[VQ] ERROR: detach_desc: Invalid head_idx %u (queue size %u), cannot free descriptors\n",
                       head_idx, vrq->vring.num);
#endif
        return; /* Don't increment desc_avail if we can't actually free the descriptors */
    }
    
    /* First, collect all descriptor indices in the chain */
    descs_to_clear[desc_count++] = head_idx;
    vq_info->desc_count--;
    
    /* Traverse the chain to find all descriptors */
    while (desc->flags & VRING_DESC_F_NEXT && vq_info->desc_count > 0) {
        idx = desc->next;
        if (idx >= vrq->vring.num && idx != VIRTQUEUE_MAX_SIZE) {
#ifdef ENABLE_LOGGING
            console_printf("[VQ] ERROR: Invalid next index %u in chain during detach\n", idx);
#endif
            break;
        }
        desc = &vrq->vring.desc[idx];
        descs_to_clear[desc_count++] = idx;
        vq_info->desc_count--;
    }

    /* Verify we traversed the entire chain */
    if (vq_info->desc_count != 0) {
#ifdef ENABLE_LOGGING
        console_printf("[VQ] WARNING: detach_desc: desc_count mismatch! Expected 0, got %u (chain had %u descriptors)\n",
                       vq_info->desc_count, desc_count);
#endif
    }
    UK_ASSERT(desc_count <= 256); /* Sanity check */

    /* CRITICAL: Validate all descriptor indices before using them */
    __u16 valid_desc_count = 0;
    for (i = 0; i < desc_count; i++) {
        if (unlikely(descs_to_clear[i] >= vrq->vring.num)) {
#ifdef ENABLE_LOGGING
            console_printf("[VQ] ERROR: detach_desc: Invalid descriptor index %u in chain (queue size %u)\n",
                           descs_to_clear[i], vrq->vring.num);
#endif
            /* Skip invalid descriptors - don't try to free them */
            continue;
        }
        valid_desc_count++;
    }
    
    /* If no valid descriptors, can't add to free list */
    if (valid_desc_count == 0) {
#ifdef ENABLE_LOGGING
        console_printf("[VQ] ERROR: detach_desc: No valid descriptors in chain (head_idx=%u)\n", head_idx);
#endif
        return;
    }
    
    /* CRITICAL: Now clear all valid descriptors in the chain */
    /* This prevents QEMU from seeing stale INDIRECT flags when descriptors are reused */
    /* We must clear flags, addr, and len to ensure clean state */
    for (i = 0; i < desc_count; i++) {
        if (descs_to_clear[i] >= vrq->vring.num) continue; /* Skip invalid */
        desc = &vrq->vring.desc[descs_to_clear[i]];
        desc->flags = 0;
        desc->addr = 0;
        desc->len = 0;
    }
    /* Memory barrier to ensure all clears are visible */
    asm volatile("mfence" ::: "memory");

    /* Find the last valid descriptor in the chain to link */
    __u16 last_valid_idx = head_idx;
    for (i = desc_count - 1; i >= 0; i--) {
        if (descs_to_clear[i] < vrq->vring.num) {
            last_valid_idx = descs_to_clear[i];
            break;
        }
    }
    
    /* Validate the last descriptor index */
    if (unlikely(last_valid_idx >= vrq->vring.num)) {
#ifdef ENABLE_LOGGING
        console_printf("[VQ] ERROR: detach_desc: No valid descriptor in chain to link (head_idx=%u)\n", head_idx);
#endif
        return;
    }
    
    /* Validate head_free_desc before using it */
    /* VIRTQUEUE_MAX_SIZE (32768) means end of free list */
    __u16 next_free = vrq->head_free_desc;
    if (unlikely(next_free >= vrq->vring.num && next_free != VIRTQUEUE_MAX_SIZE)) {
#ifdef ENABLE_LOGGING
        console_printf("[VQ] ERROR: detach_desc: head_free_desc is corrupted (%u), resetting to VIRTQUEUE_MAX_SIZE\n",
                       vrq->head_free_desc);
#endif
        next_free = VIRTQUEUE_MAX_SIZE; /* End of list marker */
    }
    
    /* Link the chain back to free list (use the last descriptor) */
    desc = &vrq->vring.desc[last_valid_idx];
    desc->next = (next_free == VIRTQUEUE_MAX_SIZE) ? VIRTQUEUE_MAX_SIZE : next_free;
    vrq->head_free_desc = head_idx;
    
    /* CRITICAL: Only increment desc_avail AFTER successfully adding to free list */
    /* Use the actual number of valid descriptors we freed */
    vrq->desc_avail += valid_desc_count;
#ifdef ENABLE_LOGGING
    console_printf("[VQ] detach_desc: head_idx=%u, desc_count=%u (valid=%u), desc_avail: %u -> %u\n",
                   head_idx, desc_count_to_add, valid_desc_count, desc_count_before, vrq->desc_avail);
#endif
    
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
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] host_notify PRE-CHECK: avail_idx=");
#endif
            /* Convert avail_idx to string */
#ifdef ENABLE_LOGGING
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
#endif
            /* Convert desc_addr to hex */
#ifdef ENABLE_LOGGING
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
#endif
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
#ifdef ENABLE_LOGGING
                console_puts_serial("[VQ] QEMU read check: desc=0x");
#endif
                /* Convert desc_addr to hex */
#ifdef ENABLE_LOGGING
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
                /* These variables are needed outside the logging block for the if statement at line 686 */
                uint32_t pfn = (uint32_t)(desc_addr >> 12);
                uintptr_t qemu_desc_addr = (uintptr_t)pfn * 4096;
                uintptr_t qemu_avail_addr = qemu_desc_addr + expected_avail_offset;
#ifdef ENABLE_LOGGING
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
#endif
                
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
#ifdef ENABLE_LOGGING
                            console_puts_serial("[VQ] First available descriptor: idx=");
#endif
                            /* Convert first_desc_idx */
#ifdef ENABLE_LOGGING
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
#endif
                            /* Convert first_desc->addr to hex */
#ifdef ENABLE_LOGGING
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
#endif
                        }
                    }
                }
                
                if (qemu_desc_addr != desc_addr) {
#ifdef ENABLE_LOGGING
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
#endif
                }
#endif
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
#ifdef ENABLE_LOGGING
            uk_pr_err("virtqueue: Zero-sized buffer segment %d not allowed (addr=%p)\n",
                      i, segs->sg_base);
#endif
            return -EINVAL;
        }
        
        /* CRITICAL: Read next descriptor index from free list FIRST, before any modifications */
        /* The free list uses the 'next' field to chain unused descriptors */
        /* We must read this BEFORE we modify any fields of the current descriptor */
        __u16 next_idx = vrq->vring.desc[idx].next;
        
        /* CRITICAL: Validate next index from free list */
        /* If it's invalid, the free list is corrupted - try to recover */
        if (unlikely(next_idx >= vrq->vring.num && next_idx != VIRTQUEUE_MAX_SIZE)) {
            /* Check if this descriptor itself is corrupted */
            struct vring_desc *corrupt_desc = &vrq->vring.desc[idx];
#ifdef ENABLE_LOGGING
            console_printf("[VQ] ERROR: Invalid next descriptor index %u from free list (queue size %u, idx=%u)\n",
                           next_idx, vrq->vring.num, idx);
            console_printf("[VQ] ERROR: Corrupt descriptor state: flags=0x%x, addr=0x%llx, len=%u\n",
                           corrupt_desc->flags, (unsigned long long)corrupt_desc->addr, corrupt_desc->len);
#endif
            /* Force clean this descriptor and mark end of free list */
            corrupt_desc->flags = 0;
            corrupt_desc->addr = 0;
            corrupt_desc->len = 0;
            corrupt_desc->next = VIRTQUEUE_MAX_SIZE;
            asm volatile("mfence" ::: "memory");
            /* This is the last descriptor in the chain */
            next_idx = VIRTQUEUE_MAX_SIZE;
        }
        
        /* CRITICAL: Ensure next descriptor is clean before we use it */
        /* QEMU will read it when traversing the chain, so it must not have stale INDIRECT flags */
        if (i < total_desc - 1 && next_idx < vrq->vring.num) {
            struct vring_desc *next_desc = &vrq->vring.desc[next_idx];
            if (unlikely(next_desc->flags & VRING_DESC_F_INDIRECT)) {
#ifdef ENABLE_LOGGING
                uk_pr_err("[VQ] WARNING: Next descriptor %u has INDIRECT flag! Clearing it.\n", next_idx);
#endif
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
        /* CRITICAL: Validate address and length before setting */
        if (unlikely(segs->sg_base == NULL)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR: NULL sg_base for descriptor %u!\n", idx);
#endif
            return -EINVAL;
        }
        if (unlikely(segs->sg_len == 0)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR: Zero length for descriptor %u!\n", idx);
#endif
            return -EINVAL;
        }
        if (unlikely(segs->sg_len > 0xFFFFFFFF)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR: Length too large for descriptor %u: %u\n", idx, segs->sg_len);
#endif
            return -EINVAL;
        }
        
        vrq->vring.desc[idx].addr = (__u64)(uintptr_t)segs->sg_base;
        vrq->vring.desc[idx].len = (__u32)segs->sg_len;
        
        /* CRITICAL: Set the 'next' field to point to the next descriptor in our chain */
        /* QEMU uses this field to traverse the descriptor chain for this buffer */
        /* Only valid if NEXT flag is set - otherwise QEMU ignores it */
        if (i < total_desc - 1) {
            /* Set next to point to the next descriptor in our chain */
            /* Validate next_idx is valid before using it */
            if (unlikely(next_idx >= vrq->vring.num && next_idx != VIRTQUEUE_MAX_SIZE)) {
#ifdef ENABLE_LOGGING
                uk_pr_err("[VQ] ERROR: Cannot set next=%u for descriptor %u (invalid)\n", next_idx, idx);
#endif
                return -EINVAL;
            }
            vrq->vring.desc[idx].next = next_idx;
        } else {
            /* Last descriptor - NEXT flag is not set, so next field is ignored by QEMU */
            /* Clear it anyway to be safe and prevent QEMU from accidentally reading it */
            vrq->vring.desc[idx].next = 0;
        }
        
        /* CRITICAL: Verify descriptor was set correctly */
        if (unlikely(vrq->vring.desc[idx].addr == 0 || vrq->vring.desc[idx].len == 0)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR: Descriptor %u has zero addr or len after setup! addr=0x%llx, len=%u\n",
                      idx, (unsigned long long)vrq->vring.desc[idx].addr, vrq->vring.desc[idx].len);
#endif
            return -EINVAL;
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
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR - INDIRECT flag in desc_flags! This should never happen.\n");
#endif
            desc_flags &= ~VRING_DESC_F_INDIRECT;
        }
        
        /* Set flags atomically - includes NEXT flag if there's a next descriptor */
        vrq->vring.desc[idx].flags = desc_flags;
        
        /* Final memory barrier to ensure all fields are visible to QEMU */
        asm volatile("mfence" ::: "memory");
        
        /* Double-check flags after setting */
        if (unlikely(vrq->vring.desc[idx].flags & VRING_DESC_F_INDIRECT)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR - INDIRECT flag set after assignment! idx=%u, flags=0x%x\n",
                      idx, vrq->vring.desc[idx].flags);
#endif
            vrq->vring.desc[idx].flags &= ~VRING_DESC_F_INDIRECT;
            asm volatile("mfence" ::: "memory");
        }
        
        /* Debug: Log descriptor setup for first few descriptors */
        static __u32 desc_setup_count = 0;
        if (++desc_setup_count <= 10) {
#ifdef ENABLE_LOGGING
            uk_pr_info("[VQ] desc_setup: idx=%u, addr=0x%llx, len=%u, flags=0x%x, next=%u\n",
                       idx, (unsigned long long)vrq->vring.desc[idx].addr,
                       vrq->vring.desc[idx].len, vrq->vring.desc[idx].flags,
                       vrq->vring.desc[idx].next);
#endif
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
#ifdef ENABLE_LOGGING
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
#endif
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
    
    /* CRITICAL DIAGNOSTIC: Log dequeue state */
#ifdef ENABLE_LOGGING
    console_printf("[VQ] dequeue: queue_id=%u, used_idx=%u, last_idx=%u, desc_avail=%u\n",
                   vq->queue_id, current_used_idx, last_idx, vrq->desc_avail);
#endif
    
    /* CRITICAL FIX: Handle wrap-around correctly */
    /* The used_idx can wrap around (it's a 16-bit counter that can exceed queue size) */
    /* We need to check if there are packets to process, accounting for wrap-around */
    /* If current_used_idx != last_idx, there are packets to process */
    /* But we also need to handle the case where used_idx wrapped but last_idx didn't */
    __u16 packets_available = 0;
    if (current_used_idx >= last_idx) {
        packets_available = current_used_idx - last_idx;
    } else {
        /* Wrap-around case: used_idx wrapped but last_idx didn't */
        /* This shouldn't happen in practice, but handle it */
        packets_available = (65536 - last_idx) + current_used_idx;
    }
    
#ifdef ENABLE_LOGGING
    console_printf("[VQ] dequeue: packets_available=%u (used_idx=%u, last_idx=%u)\n",
                   packets_available, current_used_idx, last_idx);
#endif
    
    /* Check if there's data - account for potential wrap-around */
    if (packets_available == 0) {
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
    /* CRITICAL: last_used_desc_idx is the index of the NEXT packet to dequeue */
    /* We use post-increment: used_idx = last_used_desc_idx, then last_used_desc_idx++ */
    used_idx = vrq->last_used_desc_idx & (vrq->vring.num - 1);
    elem = &vrq->vring.used->ring[used_idx];
    
    /* Read barrier before accessing ring data */
    asm volatile("mfence" ::: "memory");
    
    head_idx = elem->id;
    __u32 pkt_len = (len) ? elem->len : 0;
    
    /* CRITICAL: Check desc_avail before detach */
    __u16 desc_avail_before = vrq->desc_avail;
    __u16 desc_count_expected = vrq->vq_info[head_idx].desc_count;
    
    /* CRITICAL: Verify desc_count is valid */
    if (desc_count_expected == 0) {
#ifdef ENABLE_LOGGING
        console_printf("[VQ] ERROR: dequeue: head_idx=%u has desc_count=0! This descriptor was never properly enqueued!\n", head_idx);
#endif
        /* Try to recover by checking the descriptor chain manually */
        __u16 chain_len = 1;
        __u16 check_idx = head_idx;
        while (vrq->vring.desc[check_idx].flags & VRING_DESC_F_NEXT) {
            check_idx = vrq->vring.desc[check_idx].next;
            chain_len++;
            if (chain_len > 256) break; /* Prevent infinite loop */
        }
#ifdef ENABLE_LOGGING
        console_printf("[VQ] Recovered: Manual chain traversal found %u descriptors\n", chain_len);
#endif
        desc_count_expected = chain_len;
        /* Update vq_info so detach_desc can use it */
        vrq->vq_info[head_idx].desc_count = chain_len;
    }
    
    /* Debug: Log successful dequeue */
#ifdef ENABLE_LOGGING
    console_printf("[VQ] dequeue SUCCESS: queue_id=%u, used_idx=%u, head_idx=%u, len=%u, cookie=%p, desc_count=%u, desc_avail before=%u, last_idx before=%u\n",
                   vq->queue_id, used_idx, head_idx, pkt_len, vrq->vq_info[head_idx].cookie, desc_count_expected, desc_avail_before, vrq->last_used_desc_idx);
#endif
    
    if (len)
        *len = pkt_len;
    *cookie = vrq->vq_info[head_idx].cookie;
    
    /* CRITICAL: Increment last_used_desc_idx BEFORE detaching */
    /* This must happen before detach_desc to ensure we don't try to dequeue the same packet twice */
    vrq->last_used_desc_idx++;
    
    virtqueue_detach_desc(vrq, head_idx);
    vrq->vq_info[head_idx].cookie = NULL;
    
    /* CRITICAL: Verify desc_avail was incremented */
    __u16 desc_avail_after = vrq->desc_avail;
#ifdef ENABLE_LOGGING
    console_printf("[VQ] dequeue: After detach, desc_avail=%u (was %u, expected +%u), last_idx=%u\n",
                   desc_avail_after, desc_avail_before, desc_count_expected, vrq->last_used_desc_idx);
    
    if (desc_avail_after != desc_avail_before + desc_count_expected) {
        console_printf("[VQ] ERROR: desc_avail mismatch! Expected %u, got %u (before=%u, desc_count=%u)\n",
                       desc_avail_before + desc_count_expected, desc_avail_after, desc_avail_before, desc_count_expected);
    }
#endif
    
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
#ifdef ENABLE_LOGGING
        uk_pr_err("%u invalid number of descriptor\n", total_desc);
#endif
        return -EINVAL;
    } else if (vrq->desc_avail < total_desc) {
        return -ENOSPC;
    }
    
    head_idx = vrq->head_free_desc;
    
    /* CRITICAL: Check if free list is empty (VIRTQUEUE_MAX_SIZE = 32768 = end marker) */
    if (unlikely(head_idx == VIRTQUEUE_MAX_SIZE)) {
        /* Free list is empty, but desc_avail might say otherwise - they're out of sync */
#ifdef ENABLE_LOGGING
        console_printf("[VQ] ERROR: Free descriptor list is empty (head_free_desc=%u), but desc_avail=%u\n",
                       head_idx, vrq->desc_avail);
#endif
        
        /* CRITICAL RECOVERY: If desc_avail > 0 but free list is empty, desc_avail is wrong */
        /* The free list is the source of truth - if it's empty, we have no free descriptors */
        /* Reset desc_avail to match reality (0) */
        if (vrq->desc_avail > 0) {
#ifdef ENABLE_LOGGING
            console_printf("[VQ] RECOVERY: Free list empty but desc_avail=%u, resetting desc_avail to 0\n",
                           vrq->desc_avail);
#endif
            vrq->desc_avail = 0;
        }
        
        /* No free descriptors available */
        return -ENOSPC;
    }
    
    /* CRITICAL: Validate head_idx before using it */
    /* If head_idx is invalid (but not the end marker), we have corruption */
    if (unlikely(head_idx >= vrq->vring.num)) {
#ifdef ENABLE_LOGGING
        uk_pr_err("virtqueue: Invalid head_free_desc %u (queue size %u)\n",
                  head_idx, vrq->vring.num);
#endif
        /* CRITICAL RECOVERY: Try to rebuild the free list by scanning for free descriptors */
#ifdef ENABLE_LOGGING
        console_printf("[VQ] RECOVERY: Attempting to rebuild free descriptor list...\n");
#endif
        /* Mark all descriptors as potentially free and rebuild the list */
        __u16 free_count = 0;
        __u16 prev_free = VIRTQUEUE_MAX_SIZE; /* End marker */
        for (__u16 scan_idx = 0; scan_idx < vrq->vring.num; scan_idx++) {
            /* A descriptor is free if it's not in use (we can't perfectly detect this, */
            /* but we can check if it's not part of an active chain by checking vq_info) */
            /* For now, just try to find descriptors that look free */
            struct vring_desc *scan_desc = &vrq->vring.desc[scan_idx];
            if (scan_desc->flags == 0 && scan_desc->addr == 0 && scan_desc->len == 0) {
                /* This descriptor looks free - add it to the free list */
                if (prev_free == VIRTQUEUE_MAX_SIZE) {
                    /* First free descriptor */
                    head_idx = scan_idx;
                    prev_free = scan_idx;
                } else {
                    /* Link to previous free descriptor */
                    vrq->vring.desc[prev_free].next = scan_idx;
                    prev_free = scan_idx;
                }
                free_count++;
            }
        }
        if (prev_free != VIRTQUEUE_MAX_SIZE) {
            vrq->vring.desc[prev_free].next = VIRTQUEUE_MAX_SIZE; /* End marker */
        }
        vrq->head_free_desc = (free_count > 0) ? head_idx : VIRTQUEUE_MAX_SIZE;
        vrq->desc_avail = free_count;
#ifdef ENABLE_LOGGING
        console_printf("[VQ] RECOVERY: Rebuilt free list with %u descriptors, head=%u\n",
                       free_count, vrq->head_free_desc);
#endif
        
        /* Validate again after recovery */
        if (unlikely(vrq->head_free_desc >= vrq->vring.num && vrq->head_free_desc != VIRTQUEUE_MAX_SIZE)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("virtqueue: Recovery failed, head_free_desc still invalid (%u)\n",
                      vrq->head_free_desc);
#endif
            return -EINVAL;
        }
        if (vrq->head_free_desc == VIRTQUEUE_MAX_SIZE) {
            return -ENOSPC; /* No free descriptors found */
        }
        head_idx = vrq->head_free_desc;
    }
    
    /* CRITICAL: Ensure descriptor is completely clean before using it */
    /* Even though it should have been cleared when returned to free list, */
    /* we need to ensure it's clean to prevent QEMU from seeing stale INDIRECT flags */
    /* Also validate that addr/len/next are reasonable values */
    {
        struct vring_desc *desc_check = &vrq->vring.desc[head_idx];
        
        /* Check for any corruption or stale data */
        if (unlikely(desc_check->flags & VRING_DESC_F_INDIRECT) ||
            desc_check->addr != 0 || desc_check->len != 0) {
#ifdef ENABLE_LOGGING
            console_printf("[VQ] WARNING: Descriptor %u from free list is not clean! flags=0x%x, addr=0x%llx, len=%u, next=%u\n",
                           head_idx, desc_check->flags, (unsigned long long)desc_check->addr,
                           desc_check->len, desc_check->next);
#endif
            /* Force clean the descriptor */
            desc_check->flags = 0;
            desc_check->addr = 0;
            desc_check->len = 0;
            /* Validate next field - should be either a valid index or VIRTQUEUE_MAX_SIZE */
            if (desc_check->next >= vrq->vring.num && desc_check->next != VIRTQUEUE_MAX_SIZE) {
#ifdef ENABLE_LOGGING
                console_printf("[VQ] ERROR: Descriptor %u has invalid next=%u, resetting to VIRTQUEUE_MAX_SIZE\n",
                               head_idx, desc_check->next);
#endif
                desc_check->next = VIRTQUEUE_MAX_SIZE;
            }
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
#ifdef ENABLE_LOGGING
        uk_pr_err("virtqueue: Invalid next descriptor index %u (queue size %u)\n",
                  idx, vrq->vring.num);
#endif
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
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR: Descriptor %u in chain has INDIRECT flag set! flags=0x%x\n",
                      check_idx, check_desc->flags);
#endif
            check_desc->flags &= ~VRING_DESC_F_INDIRECT;
            asm volatile("mfence" ::: "memory");
        }
        
        if (unlikely(check_desc->len == 0)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR: Descriptor %u in chain has zero length!\n", check_idx);
#endif
        }
        
        if (unlikely(check_desc->addr == 0)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] ERROR: Descriptor %u in chain has zero address!\n", check_idx);
#endif
        }
        
        chain_count++;
        if (check_desc->flags & VRING_DESC_F_NEXT) {
            check_idx = check_desc->next;
            if (unlikely(check_idx >= vrq->vring.num && check_idx != VIRTQUEUE_MAX_SIZE)) {
#ifdef ENABLE_LOGGING
                uk_pr_err("[VQ] ERROR: Invalid next index %u in descriptor chain!\n", check_idx);
#endif
                break;
            }
        } else {
            break; /* End of chain */
        }
    }
    
    if (unlikely(chain_count != total_desc)) {
#ifdef ENABLE_LOGGING
        uk_pr_err("[VQ] ERROR: Descriptor chain length mismatch! Expected %u, found %u\n",
                  total_desc, chain_count);
#endif
    }
    
    /* Memory barrier to ensure all descriptor writes are visible before updating available ring */
    /* In a VM environment, memory barriers should be sufficient for cache coherency */
    /* QEMU accesses guest memory through memory mappings that should respect barriers */
    asm volatile("mfence" ::: "memory");
    
    /* Debug: Dump actual descriptor values that QEMU will see */
    /* CRITICAL: Validate descriptors before dumping - if they're corrupted, QEMU will crash */
#ifdef ENABLE_LOGGING
    if (write_bufs > 0) {
        uk_pr_info("[VQ] Descriptor chain dump (QEMU will read these):\n");
        check_idx = head_idx;
        for (check_i = 0; check_i < chain_count && check_i < 5; check_i++) {
            struct vring_desc *check_desc = &vrq->vring.desc[check_idx];
            
            /* CRITICAL: Validate descriptor before dumping */
            if (unlikely(check_desc->addr == 0)) {
                uk_pr_err("[VQ] CRITICAL ERROR: desc[%u] has zero address! This will cause QEMU to crash!\n", check_idx);
            }
            if (unlikely(check_desc->len == 0)) {
                uk_pr_err("[VQ] CRITICAL ERROR: desc[%u] has zero length! This will cause QEMU to crash!\n", check_idx);
            }
            if (unlikely(check_desc->len > 0x1000000)) { /* 16MB max reasonable size */
                uk_pr_err("[VQ] CRITICAL ERROR: desc[%u] has invalid length %u! This will cause QEMU to crash!\n",
                          check_idx, check_desc->len);
            }
            if (unlikely(check_desc->flags & VRING_DESC_F_INDIRECT)) {
                uk_pr_err("[VQ] CRITICAL ERROR: desc[%u] has INDIRECT flag! This will cause QEMU to crash!\n", check_idx);
            }
            if (check_desc->flags & VRING_DESC_F_NEXT) {
                if (unlikely(check_desc->next >= vrq->vring.num && check_desc->next != VIRTQUEUE_MAX_SIZE)) {
                    uk_pr_err("[VQ] CRITICAL ERROR: desc[%u] has invalid next=%u (queue size %u)! This will cause QEMU to crash!\n",
                              check_idx, check_desc->next, vrq->vring.num);
                }
            }
            
            uk_pr_info("[VQ]   desc[%u]: addr=0x%llx, len=%u, flags=0x%x, next=%u\n",
                       check_idx, (unsigned long long)check_desc->addr,
                       check_desc->len, check_desc->flags, check_desc->next);
            if (check_desc->flags & VRING_DESC_F_NEXT) {
                check_idx = check_desc->next;
                if (check_idx >= vrq->vring.num && check_idx != VIRTQUEUE_MAX_SIZE) {
                    uk_pr_err("[VQ] ERROR: Invalid next index %u in dump, stopping\n", check_idx);
                    break;
                }
            } else {
                break;
            }
        }
    }
#endif
    
    /* CRITICAL: Final validation before making descriptors visible to QEMU */
    /* If descriptors are corrupted here, QEMU will crash */
    check_idx = head_idx;
    for (check_i = 0; check_i < total_desc; check_i++) {
        struct vring_desc *final_check = &vrq->vring.desc[check_idx];
        
        if (unlikely(final_check->addr == 0)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] CRITICAL: desc[%u] has zero addr before notify! Aborting enqueue.\n", check_idx);
#endif
            return -EINVAL;
        }
        if (unlikely(final_check->len == 0)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] CRITICAL: desc[%u] has zero len before notify! Aborting enqueue.\n", check_idx);
#endif
            return -EINVAL;
        }
        if (unlikely(final_check->len > 0x1000000)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] CRITICAL: desc[%u] has invalid len %u before notify! Aborting enqueue.\n",
                      check_idx, final_check->len);
#endif
            return -EINVAL;
        }
        if (unlikely(final_check->flags & VRING_DESC_F_INDIRECT)) {
#ifdef ENABLE_LOGGING
            uk_pr_err("[VQ] CRITICAL: desc[%u] has INDIRECT flag before notify! Aborting enqueue.\n", check_idx);
#endif
            return -EINVAL;
        }
        if (final_check->flags & VRING_DESC_F_NEXT) {
            if (unlikely(final_check->next >= vrq->vring.num && final_check->next != VIRTQUEUE_MAX_SIZE)) {
#ifdef ENABLE_LOGGING
                uk_pr_err("[VQ] CRITICAL: desc[%u] has invalid next=%u before notify! Aborting enqueue.\n",
                          check_idx, final_check->next);
#endif
                return -EINVAL;
            }
            check_idx = final_check->next;
        } else {
            break;
        }
    }
    
    /* Now update available ring - all descriptors in chain are fully set up and flushed */
    virtqueue_ring_update_avail(vrq, head_idx);
    
    /* Debug: Log buffer enqueue */
    static __u32 enqueue_count = 0;
    if (write_bufs > 0 || (++enqueue_count <= 20)) {
#ifdef ENABLE_LOGGING
        volatile __u16 *avail_idx_ptr = (volatile __u16 *)&vrq->vring.avail->idx;
        __u16 avail_idx = *avail_idx_ptr;
        uk_pr_info("[VQ] enqueue: queue_id=%u, head_idx=%u, write_bufs=%u, avail_idx=%u, desc_avail=%u, chain_len=%u\n",
                   vq->queue_id, head_idx, write_bufs, avail_idx, vrq->desc_avail, chain_count);
#endif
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
#ifdef ENABLE_LOGGING
            uk_pr_err("virtqueue: Failed to initialize available ring index (got %u)\n",
                      vrq->vring.avail->idx);
#endif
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
#ifdef ENABLE_LOGGING
            uk_pr_err("virtqueue: Failed to initialize used ring index (got %u)\n",
                      vrq->vring.used->idx);
#endif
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
#ifdef ENABLE_LOGGING
        uk_pr_err("Allocation of virtqueue failed\n");
#endif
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
#ifdef ENABLE_LOGGING
        uk_pr_err("virtqueue: CRITICAL - vring_mem is not page-aligned! addr=0x%lx\n",
                  (unsigned long)vrq->vring_mem);
#endif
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
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[VQ] Allocated page-aligned vring memory: addr=0x");
#endif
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
#ifdef ENABLE_LOGGING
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
#endif
    
    /* CRITICAL: Initialize vq_info array to zero */
    /* This ensures desc_count and cookie start at known values */
    memset(vrq->vq_info, 0, nr_descs * sizeof(struct virtqueue_desc_info));
    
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
#ifdef ENABLE_LOGGING
                uk_pr_err("[VQ] ERROR: Descriptor %u STILL has INDIRECT flag after clearing! flags=0x%x\n", 
                         i, vrq->vring.desc[i].flags);
#endif
                vrq->vring.desc[i].flags = 0;
                asm volatile("mfence" ::: "memory");
            }
        }
    }
    /* CRITICAL: Full memory barrier to ensure all descriptor writes are visible to QEMU */
    /* In a VM, mfence is sufficient - clflush doesn't work correctly */
    asm volatile("mfence" ::: "memory");
    
    /* CRITICAL: For legacy PCI, DO NOT register queue here (before DRIVER_OK) */
    /* QEMU will ignore queue registration before DRIVER_OK for legacy PCI */
    /* Queue will be registered/enabled in virtio_net_start() after DRIVER_OK */
    /* For modern PCI/MMIO, registration can happen here as they handle it differently */
    extern int virtio_device_mode;
    if (virtio_device_mode != 1) {
        /* Modern PCI or MMIO mode - register queue now */
        extern void virtio_register_queue(struct virtio_dev *vdev, __u16 queue_id, 
                                          void *desc_addr, void *avail_addr, void *used_addr, __u16 queue_size);
        virtio_register_queue(vdev, queue_id, 
                              vrq->vring.desc, vrq->vring.avail, vrq->vring.used, nr_descs);
    } else {
        /* Legacy PCI mode - defer registration until after DRIVER_OK */
        /* Queue will be enabled in virtio_net_start() */
#ifdef ENABLE_LOGGING
        uk_pr_info("[VQ] Deferring queue %u registration for legacy PCI (will enable after DRIVER_OK)\n", queue_id);
#endif
    }
    
    return vq;

err_freevq:
#ifdef ENABLE_LOGGING
    uk_pr_err("Allocation of vring failed\n");
#endif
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
#ifdef ENABLE_LOGGING
    console_puts_serial("[VQ] notify_host ENTRY: queue_id=");
#endif
    /* Simple itoa for queue_id */
#ifdef ENABLE_LOGGING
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
    } else if (virtio_device_mode == 3) {
        console_puts_serial("3 (modern PCI)");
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
#endif
    
    if (virtio_device_mode == 1) {
        /* Legacy PCI mode - use I/O ports or memory-mapped legacy registers */
        if (virtio_pci_legacy_base == 0) {
            /* Base is 0 - try to re-read BAR0 to get the correct address */
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] WARNING: Legacy PCI base is 0, attempting to re-read BAR0...\n");
#endif
            
            /* Re-read BAR0 from PCI config space */
            uint32_t bar0 = pci_read_bar(virtio_pci_bus, virtio_pci_device, virtio_pci_function, 0);
#ifdef ENABLE_LOGGING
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
#endif
            
            if (bar0 != 0 && bar0 != 0xFFFFFFFF) {
                if ((bar0 & 0x1) == 0) {
                    /* Memory space */
                    virtio_pci_legacy_base = bar0 & ~0xF;
                    virtio_bar_is_io_space = 0;
#ifdef ENABLE_LOGGING
                    console_puts_serial("[VQ] Set legacy PCI base (memory) = 0x");
#endif
                } else {
                    /* I/O space */
                    virtio_pci_legacy_base = bar0 & ~0x3;
                    virtio_bar_is_io_space = 1;
#ifdef ENABLE_LOGGING
                    console_puts_serial("[VQ] Set legacy PCI base (I/O) = 0x");
#endif
                }
                /* Convert base to hex */
#ifdef ENABLE_LOGGING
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
#endif
            } else {
#ifdef ENABLE_LOGGING
                console_puts_serial("[VQ] ERROR: Invalid BAR0, cannot determine base address!\n");
                uk_pr_err("[VQ] notify_host: virtio_pci_legacy_base is 0 and BAR0 is invalid, cannot notify!\n");
#endif
                return;
            }
        }
        
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] notify_host: Using legacy PCI notification\n");
#endif
        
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
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] ERROR: Queue ");
#endif
#ifdef ENABLE_LOGGING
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
            console_puts_serial(" PFN is 0 before notification! Queue not enabled!\n");
            uk_pr_warn("[VQ] notify_host: Queue %u PFN is 0, queue is not enabled. QEMU will ignore notification!\n",
                       queue_id);
#endif
            
            /* CRITICAL: Try to re-register the queue if PFN is 0 */
            /* This can happen if QEMU cleared the PFN or if registration failed */
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] Attempting to re-register queue ");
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
            console_puts_serial("...\n");
#endif
            
            /* Get the virtqueue structure to find the descriptor addresses */
            /* This is a bit of a hack - we need to get the vq from somewhere */
            /* For now, just return - the caller should handle queue registration */
            /* TODO: Store queue registration info so we can re-register here */
            return;
        }
        
        /* Log PFN value for debugging */
        if (queue_id == 0 && notify_count <= 5) {
#ifdef ENABLE_LOGGING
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
#endif
        }
        
        /* Legacy PCI: Write queue_id to QUEUE_NOTIFY (offset 0x10 = VIRTIO_PCI_QUEUE_NOTIFY) */
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] notify_host: Writing to legacy PCI notification register...\n");
#endif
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
#ifdef ENABLE_LOGGING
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
#endif
            }
        }
        asm volatile("mfence" ::: "memory");
        
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] notify_host: Legacy PCI notification written successfully\n");
#endif
        
    } else if (virtio_device_mode == 3) {
        /* Modern PCI mode - use Notify capability */
        extern uint8_t virtio_pci_notify_cap;
        extern uint32_t virtio_pci_notify_offset_multiplier;
        extern void virtio_pci_modern_write16(uint8_t cap_offset, uint8_t offset, uint16_t value);
        
        if (virtio_pci_notify_cap == 0) {
#ifdef ENABLE_LOGGING
            uk_pr_warn("[VQ] notify_host: Modern PCI Notify capability not found!\n");
#endif
            return;
        }
        
        /* Modern PCI notification: write queue_id to notify offset */
        /* Notify offset = queue_id * notify_offset_multiplier */
        uint32_t notify_offset = queue_id * virtio_pci_notify_offset_multiplier;
        
        virtio_pci_modern_write16(virtio_pci_notify_cap, (uint8_t)notify_offset, queue_id);
        asm volatile("mfence" ::: "memory");
        
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] notify_host: Modern PCI notification written (queue_id=");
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
        console_puts_serial(", offset=");
        if (notify_offset == 0) {
            console_puts_serial("0");
        } else {
            char offset_str[16];
            char tmp[16];
            memset(offset_str, 0, sizeof(offset_str));
            uint32_t offset_val = notify_offset;
            int pos = 0;
            int j = 0;
            while (offset_val > 0) {
                tmp[j++] = '0' + (offset_val % 10);
                offset_val /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                offset_str[pos++] = tmp[k];
            }
            offset_str[pos] = '\0';
            console_puts_serial(offset_str);
        }
        console_puts_serial(")\n");
#endif
        
    } else if (virtio_device_mode == 2) {
        /* Modern MMIO mode - use MMIO registers */
        if (virtio_mmio_base == 0) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] ERROR: MMIO base is 0, cannot notify!\n");
            uk_pr_err("[VQ] notify_host: virtio_mmio_base is 0, cannot notify!\n");
#endif
            return;
        }
        
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] notify_host: Using MMIO notification\n");
#endif
        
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
        
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] notify_host: queue_ready=");
        console_puts_serial(queue_ready == 1 ? "1" : "0");
        console_puts_serial("\n");
        
        /* CRITICAL: Only notify if queue is ready */
        /* If queue isn't ready, QEMU will ignore the notification */
        if (queue_ready != 1) {
#ifdef ENABLE_LOGGING
            console_puts_serial("[VQ] ERROR: Queue not ready! Skipping notification!\n");
            uk_pr_warn("[VQ] notify_host: Queue %u not ready (ready=%u), skipping notification\n",
                       queue_id, queue_ready);
            uk_pr_warn("[VQ] notify_host: This is a CRITICAL error - QEMU will not process buffers!\n");
#endif
            return;
        }
#endif
        
        /* Write queue_id to QUEUE_NOTIFY register (offset 0x050) */
        /* According to virtio spec 4.2.4: "The driver notifies the device by writing
         * the virtqueue index to this register." */
        volatile uint32_t *notify_reg = (volatile uint32_t *)(virtio_mmio_base + 0x050);
        
        /* Memory barrier before notification write to ensure all previous writes are visible */
        /* This includes available ring updates, descriptor updates, etc. */
        asm volatile("mfence" ::: "memory");
        
        /* Write notification - this triggers QEMU to check the available ring */
        /* According to virtio spec, writing to this register causes QEMU to process the queue */
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] notify_host: Writing to MMIO notification register...\n");
#endif
        *notify_reg = queue_id;
        
        /* Memory barrier after notification to ensure write is visible to QEMU */
        /* QEMU should now see the notification and check the available ring */
        asm volatile("mfence" ::: "memory");
        
        /* Read back to verify write completed (helps ensure write is flushed) */
        /* Note: The notification register might be write-only, so this might always read 0 */
        /* But reading it helps ensure the write is flushed from cache */
        volatile uint32_t verify_notify = *notify_reg;
        (void)verify_notify; /* Use the value to prevent optimization */
        
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] notify_host: MMIO notification written successfully\n");
#endif
        
        if (notify_count <= 10) {
#ifdef ENABLE_LOGGING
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
#endif
        }
        
    } else {
        /* Unknown device mode - cannot notify */
#ifdef ENABLE_LOGGING
        console_puts_serial("[VQ] ERROR: Unknown device mode, cannot notify!\n");
        uk_pr_err("[VQ] notify_host: Unknown device mode %d, cannot notify!\n", virtio_device_mode);
#endif
        return;
    }
    
    if (notify_count <= 10 && virtio_device_mode == 1) {
        /* Additional logging for legacy PCI mode */
#ifdef ENABLE_LOGGING
        uk_pr_info("[VQ] notify_host: ===== Notification Details (Legacy PCI) =====\n");
        uk_pr_info("[VQ] notify_host: Queue ID: %u\n", queue_id);
        uk_pr_info("[VQ] notify_host: Legacy PCI Base: 0x%x\n", virtio_pci_legacy_base);
        uk_pr_info("[VQ] notify_host: I/O Space: %d\n", virtio_bar_is_io_space);
        uk_pr_info("[VQ] notify_host: Notification Count: %u\n", notify_count);
        uk_pr_info("[VQ] notify_host: QEMU should now check available ring for queue %u\n",
                   queue_id);
        uk_pr_info("[VQ] notify_host: ===== End Notification Details =====\n");
#endif
    }
}

/* Wrapper for virtio_vqueue_setup */
struct virtqueue *virtio_vqueue_setup(struct virtio_dev *vdev, __u16 queue_id,
                                      __u16 nb_desc, virtqueue_callback_t callback,
                                      struct uk_alloc *a)
{
    return virtqueue_create(queue_id, nb_desc, 4096, callback, notify_host, vdev, a);
}

