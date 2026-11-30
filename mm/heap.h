#ifndef MM_HEAP_H
#define MM_HEAP_H

#include <stddef.h>
#include <stdint.h>

void heap_init(void);
void *kmalloc(size_t size);
void kfree(void *ptr);
void *kcalloc(size_t n, size_t size);
void *krealloc(void *ptr, size_t size);
size_t kmalloc_usable(void *ptr);
void heap_stats(uint64_t *used, uint64_t *free, uint64_t *overhead);

#endif
