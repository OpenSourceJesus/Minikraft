/* Simple memory management */

#include "memory.h"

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

void kfree(void *ptr) {
    /* Simple allocator - no free for now */
    (void)ptr;
}



