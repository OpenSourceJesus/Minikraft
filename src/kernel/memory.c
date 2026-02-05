/* Simple memory management */

#include "memory.h"
#include <stdint.h>

#define MEMORY_SIZE (1024 * 1024 * 16)  /* 16MB */
static char memory_pool[MEMORY_SIZE];
static size_t memory_offset = 0;

void memory_init(void) {
    memory_offset = 0;
}

void *kmalloc(size_t size) {
    if (memory_offset + size > MEMORY_SIZE) {
        return NULL;  /* Out of memory */
    }
    void *ptr = &memory_pool[memory_offset];
    memory_offset += size;
    return ptr;
}

/* Allocate page-aligned memory - critical for virtio rings in legacy PCI mode */
void *kmalloc_aligned(size_t size, size_t alignment) {
    /* Calculate how much extra we need to ensure alignment */
    size_t extra = alignment - 1;
    size_t total_size = size + extra;
    
    if (memory_offset + total_size > MEMORY_SIZE) {
        return NULL;  /* Out of memory */
    }
    
    void *raw_ptr = &memory_pool[memory_offset];
    memory_offset += total_size;
    
    /* Align the pointer */
    uintptr_t raw_addr = (uintptr_t)raw_ptr;
    uintptr_t aligned_addr = (raw_addr + alignment - 1) & ~(alignment - 1);
    
    return (void *)aligned_addr;
}

void kfree(void *ptr) {
    /* Simple allocator - no free for now */
    (void)ptr;
}



