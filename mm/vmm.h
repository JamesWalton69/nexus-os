#ifndef MM_VMM_H
#define MM_VMM_H

#include <stdint.h>
#include <stddef.h>

#define PAGE_PRESENT (1ULL << 0)
#define PAGE_WRITABLE (1ULL << 1)
#define PAGE_USER (1ULL << 2)
#define PAGE_PWT (1ULL << 3)
#define PAGE_PCD (1ULL << 4)
#define PAGE_ACCESSED (1ULL << 5)
#define PAGE_DIRTY (1ULL << 6)
#define PAGE_GLOBAL (1ULL << 8)
#define PAGE_NX (1ULL << 63)

void vmm_init(void);
int vmm_map_page(uint64_t virt, uint64_t phys, uint64_t flags);
int vmm_map_pages(uint64_t virt, uint64_t phys, size_t count, uint64_t flags);
int vmm_map_large(uint64_t virt, uint64_t phys, uint64_t flags);
int vmm_unmap_page(uint64_t virt);
uint64_t vmm_translate(uint64_t virt);
uint64_t vmm_phys_to_virt(uint64_t phys);
uint64_t vmm_virt_to_phys(uint64_t virt);
uint64_t vmm_alloc_page_in(uint64_t virt, uint64_t flags); /* alloc frame + map */

extern uint64_t hhdm_offset;

#endif
