#include "vmm.h"
#include "pmm.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "limine.h"
#include "requests.h"
#include "cpu.h"

uint64_t hhdm_offset = 0;
uint64_t kernel_phys_base = 0;
uint64_t kernel_virt_base = 0xffffffff80000000ULL;

static uint64_t paging_root = 0;

static const uint64_t page_level_shifts[4] = { 12, 21, 30, 39 };
static const uint64_t page_level_entries[4] = { 512, 512, 512, 512 };

void vmm_init(void) {
    hhdm_offset = hhdm_request.response->offset;
    paging_root = read_cr3();
    if (executable_address_request.response) {
        kernel_phys_base = executable_address_request.response->physical_base;
        kernel_virt_base = executable_address_request.response->virtual_base;
    }
    serial_printf("[vmm] hhdm offset=0x%llx root=0x%llx kernel phys=0x%llx\n",
                  hhdm_offset, paging_root, kernel_phys_base);
}

static uint64_t *get_table(uint64_t *entry_ptr, int alloc, int *was_alloc) {
    uint64_t entry = *entry_ptr & ~0xFFFULL;
    if (entry == 0) {
        if (!alloc) return NULL;
        uint64_t frame = pmm_alloc_frame();
        if (!frame) return NULL;
        entry = frame;
        /* intermediate table entries must be present + writable */
        *entry_ptr = frame | PAGE_PRESENT | PAGE_WRITABLE;
        if (was_alloc) *was_alloc = 1;
        else memset((void *)(entry + hhdm_offset), 0, 4096);
    }
    return (uint64_t *)(entry + hhdm_offset);
}

int vmm_map_page(uint64_t virt, uint64_t phys, uint64_t flags) {
    if (virt & 0xFFF || phys & 0xFFF) return -1;
    uint64_t *root = (uint64_t *)(paging_root + hhdm_offset);
    uint64_t *tables[4];
    tables[3] = root;

    for (uint64_t l = 3; l > 0; l--) {
        uint64_t idx = (virt >> page_level_shifts[l]) & 0x1FF;
        int alloc = 0;
        uint64_t *next = get_table(&tables[l][idx], 1, &alloc);
        if (!next) return -1;
        if (alloc) {
            memset((void *)((uint64_t)next), 0, 4096);
        }
        tables[l - 1] = next;
    }

    uint64_t idx = (virt >> 12) & 0x1FF;
    tables[0][idx] = phys | (flags & 0xFFF) | PAGE_PRESENT;
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
    return 0;
}

int vmm_map_pages(uint64_t virt, uint64_t phys, size_t count, uint64_t flags) {
    for (size_t i = 0; i < count; i++) {
        if (vmm_map_page(virt + i * 4096, phys + i * 4096, flags) != 0) return -1;
    }
    return 0;
}

int vmm_map_large(uint64_t virt, uint64_t phys, uint64_t flags) {
    if ((virt | phys) & 0x1FFFFF) return -1;
    uint64_t *root = (uint64_t *)(paging_root + hhdm_offset);
    uint64_t l3 = (virt >> 39) & 0x1FF;
    uint64_t l2 = (virt >> 30) & 0x1FF;
    uint64_t l1 = (virt >> 21) & 0x1FF;

    uint64_t *pml4 = root;
    int alloc = 0;
    uint64_t *pdpt = get_table(&pml4[l3], 1, &alloc);
    if (!pdpt) return -1;
    if (alloc) memset((void *)pdpt, 0, 4096);

    alloc = 0;
    uint64_t *pd = get_table(&pdpt[l2], 1, &alloc);
    if (!pd) return -1;
    if (alloc) memset((void *)pd, 0, 4096);

    pd[l1] = phys | PAGE_PRESENT | PAGE_WRITABLE | (flags & 0xFFF) | (1ULL << 7);
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
    return 0;
}

int vmm_unmap_page(uint64_t virt) {
    uint64_t *root = (uint64_t *)(paging_root + hhdm_offset);
    uint64_t l3 = (virt >> 39) & 0x1FF;
    uint64_t l2 = (virt >> 30) & 0x1FF;
    uint64_t l1 = (virt >> 21) & 0x1FF;
    uint64_t l0 = (virt >> 12) & 0x1FF;

    uint64_t *pdpt = get_table(&root[l3], 0, NULL);
    if (!pdpt) return -1;
    uint64_t *pd = get_table(&pdpt[l2], 0, NULL);
    if (!pd) return -1;
    uint64_t *pt = get_table(&pd[l1], 0, NULL);
    if (!pt) return -1;

    pt[l0] = 0;
    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");
    return 0;
}

uint64_t vmm_translate(uint64_t virt) {
    uint64_t *root = (uint64_t *)(paging_root + hhdm_offset);
    uint64_t l3 = (virt >> 39) & 0x1FF;
    uint64_t l2 = (virt >> 30) & 0x1FF;
    uint64_t l1 = (virt >> 21) & 0x1FF;
    uint64_t l0 = (virt >> 12) & 0x1FF;

    uint64_t *pdpt = get_table(&root[l3], 0, NULL);
    if (!pdpt) return 0;
    /* large page at PDPT level */
    if (pdpt[l2] & (1ULL << 7)) {
        return (pdpt[l2] & ~0x1FFFFFULL) | (virt & 0x1FFFFF);
    }
    uint64_t *pd = get_table(&pdpt[l2], 0, NULL);
    if (!pd) return 0;
    if (pd[l1] & (1ULL << 7)) {
        return (pd[l1] & ~0x1FFFFFULL) | (virt & 0x1FFFFF);
    }
    uint64_t *pt = get_table(&pd[l1], 0, NULL);
    if (!pt) return 0;
    return (pt[l0] & ~0xFFFULL) | (virt & 0xFFF);
}

/* diagnostic walk of page table entries for a virtual address */
void vmm_dump(uint64_t virt) {
    uint64_t *root = (uint64_t *)(paging_root + hhdm_offset);
    uint64_t l3 = (virt >> 39) & 0x1FF;
    uint64_t l2 = (virt >> 30) & 0x1FF;
    uint64_t l1 = (virt >> 21) & 0x1FF;
    uint64_t l0 = (virt >> 12) & 0x1FF;
    uint64_t *pdpt = get_table(&root[l3], 0, NULL);
    if (!pdpt) return;
    uint64_t *pd = get_table(&pdpt[l2], 0, NULL);
    if (!pd) return;
    uint64_t *pt = get_table(&pd[l1], 0, NULL);
    if (!pt) return;
}

uint64_t vmm_phys_to_virt(uint64_t phys) {
    return phys + hhdm_offset;
}

uint64_t vmm_virt_to_phys(uint64_t virt) {
    if (virt >= kernel_virt_base)
        return virt - kernel_virt_base + kernel_phys_base;
    return virt + hhdm_offset;
}

uint64_t vmm_alloc_page_in(uint64_t virt, uint64_t flags) {
    uint64_t phys = pmm_alloc_frame();
    if (!phys) return 0;
    if (vmm_map_page(virt, phys, flags) != 0) {
        pmm_free_frame(phys);
        return 0;
    }
    return phys;
}
