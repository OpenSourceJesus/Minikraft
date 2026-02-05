#ifndef MEMORY_H
#define MEMORY_H

#include <stddef.h>

void memory_init(void);
void *kmalloc(size_t size);
void *kmalloc_aligned(size_t size, size_t alignment);
void kfree(void *ptr);

#endif /* MEMORY_H */



