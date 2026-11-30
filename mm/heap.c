#include "heap.h"
#include "kernel.h"
#include "pmm.h"
#include "vmm.h"
#include "string.h"
#include "serial.h"
#include "cpu.h"

#define HEAP_INITIAL_SIZE (16ULL * 1024 * 1024)
#define BLOCK_ALIGN 16
#define MIN_BLOCK 32

typedef struct block_hdr {
    uint64_t size;          /* payload size, size|1 if free */
    struct block_hdr *prev;
    struct block_hdr *next;
    uint64_t magic;
} block_hdr_t;

#define HDR_MAGIC 0x4E45585553ULL

static uint64_t heap_base = HEAP_VMA_BASE;
static uint64_t heap_used = 0;
static uint64_t heap_free = 0;
static block_hdr_t *head = NULL;

static inline block_hdr_t *hdr_of(void *p) {
    return (block_hdr_t *)p - 1;
}
static inline uint64_t block_size(block_hdr_t *h) { return h->size & ~1ULL; }
static inline int block_is_free(block_hdr_t *h) { return h->size & 1; }

void heap_init(void) {
    /* map the initial heap region with 4 KiB pages (large-page mapping is
     * available via vmm_map_large once aligned physical ranges are used) */
    uint64_t need = HEAP_INITIAL_SIZE;
    uint64_t phys = pmm_alloc_frames(need / 4096);
    if (!phys) PANIC("heap init: out of physical memory");
    int rc = vmm_map_pages(heap_base, phys, need / 4096,
                           PAGE_WRITABLE | PAGE_NX);
    if (rc != 0) {
        PANIC("heap init: mapping failed");
    }

    head = (block_hdr_t *)heap_base;
    head->size = HEAP_INITIAL_SIZE - sizeof(block_hdr_t) | 1;
    head->prev = NULL;
    head->next = NULL;
    head->magic = HDR_MAGIC;
    heap_free = HEAP_INITIAL_SIZE - sizeof(block_hdr_t);

    serial_printf("[heap] initial %llu MiB at %p\n",
                  HEAP_INITIAL_SIZE / 1024 / 1024, (void *)heap_base);
}

/* tiny direct print (avoids printf re-entrancy during debugging) */
void klog(const char *s) {
    extern void serial_puts(const char *s);
    serial_puts(s);
}

void *kmalloc(size_t size) {
    if (size == 0) size = 1;
    size = ALIGN_UP(size, BLOCK_ALIGN);
    if (size < MIN_BLOCK) size = MIN_BLOCK;

    uint64_t flags;
    __asm__ volatile ("pushfq; popq %0" : "=r"(flags));
    cli();
    for (block_hdr_t *h = head; h; h = h->next) {
        if (h->magic != HDR_MAGIC) PANIC("kmalloc: bad magic");
        if (block_is_free(h) && block_size(h) >= size) {
            uint64_t total = block_size(h);
            if (total >= size + sizeof(block_hdr_t) + MIN_BLOCK) {
                /* split */
                block_hdr_t *newb = (block_hdr_t *)((uint8_t *)h + sizeof(block_hdr_t) + size);
                newb->size = (total - size - sizeof(block_hdr_t)) | 1;
                newb->magic = HDR_MAGIC;
                newb->prev = h;
                newb->next = h->next;
                if (h->next) h->next->prev = newb;
                h->next = newb;
                h->size = size;
                heap_free -= sizeof(block_hdr_t);
            }
            h->size &= ~1ULL;
            heap_used += block_size(h);
            heap_free -= block_size(h);
            if (flags & 0x200) sti();
            return (void *)(h + 1);
        }
    }
    if (flags & 0x200) sti();
    PANIC("kmalloc: out of heap memory");
    return NULL;
}

void kfree(void *ptr) {
    if (!ptr) return;
    block_hdr_t *h = hdr_of(ptr);
    if (h->magic != HDR_MAGIC) PANIC("kfree: bad magic");
    uint64_t flags;
    __asm__ volatile ("pushfq; popq %0" : "=r"(flags));
    cli();
    if (block_is_free(h)) { if (flags & 0x200) sti(); return; }
    heap_used -= block_size(h);
    heap_free += block_size(h);
    h->size |= 1;

    /* merge with next */
    if (h->next && block_is_free(h->next)) {
        h->size = (block_size(h) + sizeof(block_hdr_t) + block_size(h->next)) | 1;
        heap_free += sizeof(block_hdr_t);
        h->next = h->next->next;
        if (h->next) h->next->prev = h;
    }
    /* merge with prev */
    if (h->prev && block_is_free(h->prev)) {
        block_hdr_t *p = h->prev;
        p->size = (block_size(p) + sizeof(block_hdr_t) + block_size(h)) | 1;
        heap_free += sizeof(block_hdr_t);
        p->next = h->next;
        if (h->next) h->next->prev = p;
    }
    if (flags & 0x200) sti();
}

void *kcalloc(size_t n, size_t size) {
    size_t total = n * size;
    void *p = kmalloc(total);
    if (p) memset(p, 0, total);
    return p;
}

void *krealloc(void *ptr, size_t size) {
    if (!ptr) return kmalloc(size);
    if (size == 0) { kfree(ptr); return NULL; }
    block_hdr_t *h = hdr_of(ptr);
    size_t old = block_size(h);
    if (old >= size) return ptr;
    void *np = kmalloc(size);
    if (!np) return NULL;
    memcpy(np, ptr, old);
    kfree(ptr);
    return np;
}

size_t kmalloc_usable(void *ptr) {
    if (!ptr) return 0;
    return block_size(hdr_of(ptr));
}

void heap_stats(uint64_t *used, uint64_t *free, uint64_t *overhead) {
    if (used) *used = heap_used;
    if (free) *free = heap_free;
    if (overhead) *overhead = HEAP_INITIAL_SIZE - heap_used - heap_free;
}
