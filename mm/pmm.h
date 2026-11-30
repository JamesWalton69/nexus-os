#ifndef MM_PMM_H
#define MM_PMM_H

#include <stdint.h>
#include <stddef.h>

void pmm_init(void);
uint64_t pmm_alloc_frame(void);
void pmm_free_frame(uint64_t phys);
uint64_t pmm_alloc_frames(size_t count);      /* contiguous; returns base, 0 on fail */
void pmm_free_frames(uint64_t phys, size_t count);
uint64_t pmm_total_frames(void);
uint64_t pmm_used_frames(void);
uint64_t pmm_highest_frame(void);

#endif
