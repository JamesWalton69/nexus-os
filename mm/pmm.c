#include "pmm.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "limine.h"
#include "requests.h"
#include "vmm.h"

#define FRAME_SIZE 4096ULL
#define BITS_PER_WORD 64

static uint64_t *bitmap = NULL;
static uint64_t bitmap_frames = 0;
static uint64_t total_frames = 0;
static uint64_t used_frames = 0;
static uint64_t highest_frame = 0;

static inline uint64_t frame_of(uint64_t phys) { return phys / FRAME_SIZE; }

static int bitmap_test(uint64_t frame) {
    return (bitmap[frame / BITS_PER_WORD] >> (frame % BITS_PER_WORD)) & 1;
}
static void bitmap_set(uint64_t frame) {
    bitmap[frame / BITS_PER_WORD] |= (1ULL << (frame % BITS_PER_WORD));
}
static void bitmap_clear(uint64_t frame) {
    bitmap[frame / BITS_PER_WORD] &= ~(1ULL << (frame % BITS_PER_WORD));
}

static struct limine_memmap_response *mmap;

void pmm_init(void) {
    mmap = memmap_request.response;
    if (!mmap || mmap->entry_count == 0) {
        PANIC("no memory map from bootloader");
    }

    /* find highest frame */
    for (uint64_t i = 0; i < mmap->entry_count; i++) {
        uint64_t end = mmap->entries[i]->base + mmap->entries[i]->length;
        if (end / FRAME_SIZE > highest_frame) highest_frame = end / FRAME_SIZE;
    }
    total_frames = highest_frame;
    used_frames = total_frames; /* all used by default */
    bitmap_frames = ALIGN_UP(total_frames / 8, FRAME_SIZE) / FRAME_SIZE;

    /* find a usable region big enough for the bitmap */
    uint64_t bitmap_phys = 0;
    for (uint64_t i = 0; i < mmap->entry_count; i++) {
        if (mmap->entries[i]->type != LIMINE_MEMMAP_USABLE) continue;
        uint64_t base = ALIGN_UP(mmap->entries[i]->base, FRAME_SIZE);
        uint64_t len = mmap->entries[i]->length - (base - mmap->entries[i]->base);
        if (len >= bitmap_frames * FRAME_SIZE) {
            bitmap_phys = base;
            break;
        }
    }
    if (!bitmap_phys) PANIC("cannot allocate pmm bitmap");

    /* temporary direct access: use bootloader-visible physical mapping via hhdm */
    extern uint64_t hhdm_offset;
    bitmap = (uint64_t *)(bitmap_phys + hhdm_offset);
    memset(bitmap, 0xFF, bitmap_frames * FRAME_SIZE); /* all used */

    /* mark usable frames free */
    for (uint64_t i = 0; i < mmap->entry_count; i++) {
        uint64_t type = mmap->entries[i]->type;
        if (type != LIMINE_MEMMAP_USABLE &&
            type != LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE &&
            type != LIMINE_MEMMAP_ACPI_RECLAIMABLE)
            continue;
        uint64_t base = ALIGN_UP(mmap->entries[i]->base, FRAME_SIZE);
        uint64_t len = mmap->entries[i]->length - (base - mmap->entries[i]->base);
        uint64_t end = MIN(base + len, highest_frame * FRAME_SIZE);
        for (uint64_t f = frame_of(base); f < frame_of(end); f++) {
            if (bitmap_test(f)) { bitmap_clear(f); used_frames--; }
        }
    }

    /* reserve the bitmap itself */
    for (uint64_t f = frame_of(bitmap_phys); f < frame_of(bitmap_phys) + bitmap_frames; f++) {
        if (!bitmap_test(f)) { bitmap_set(f); used_frames++; }
    }

    /* reserve first 1 MiB (real mode IVT/BDA etc.) */
    for (uint64_t f = 0; f < 256; f++) {
        if (!bitmap_test(f)) { bitmap_set(f); used_frames++; }
    }

    /* reserve kernel image */
    extern char _kernel_start[], _kernel_end[];
    uint64_t kern_start = ALIGN_DOWN(vmm_virt_to_phys((uint64_t)_kernel_start), FRAME_SIZE);
    uint64_t kern_end = ALIGN_UP(vmm_virt_to_phys((uint64_t)_kernel_end), FRAME_SIZE);
    for (uint64_t f = frame_of(kern_start); f < frame_of(kern_end); f++) {
        if (!bitmap_test(f)) { bitmap_set(f); used_frames++; }
    }

    /* reserve modules */
    extern struct limine_module_response *module_response;
    if (module_response) {
        for (uint64_t i = 0; i < module_response->module_count; i++) {
            uint64_t mbase = ALIGN_DOWN((uint64_t)module_response->modules[i]->address, FRAME_SIZE);
            uint64_t mend = ALIGN_UP((uint64_t)module_response->modules[i]->address +
                                      module_response->modules[i]->size, FRAME_SIZE);
            for (uint64_t f = frame_of(mbase); f < frame_of(mend); f++) {
                if (f < highest_frame && !bitmap_test(f)) { bitmap_set(f); used_frames++; }
            }
        }
    }

    /* reserve framebuffer */
    extern struct limine_framebuffer **framebuffers;
    extern uint64_t framebuffer_count;
    for (uint64_t i = 0; i < framebuffer_count; i++) {
        uint64_t fbase = (uint64_t)framebuffers[i]->address;
        if (fbase >= hhdm_offset) fbase -= hhdm_offset; /* higher-half? */
        fbase = ALIGN_DOWN(fbase, FRAME_SIZE);
        uint64_t flen = framebuffers[i]->pitch * framebuffers[i]->height;
        uint64_t fend = ALIGN_UP(fbase + flen, FRAME_SIZE);
        for (uint64_t f = frame_of(fbase); f < frame_of(fend); f++) {
            if (f < highest_frame && !bitmap_test(f)) { bitmap_set(f); used_frames++; }
        }
    }

    serial_printf("[pmm] frames=%llu bitmap=%p (%llu frames), used=%llu\n",
                  total_frames, (void *)bitmap, bitmap_frames, used_frames);
}

uint64_t pmm_alloc_frame(void) {
    /* first-fit scan */
    for (uint64_t f = 0; f < total_frames; f++) {
        if (!bitmap_test(f)) {
            bitmap_set(f);
            used_frames++;
            return f * FRAME_SIZE;
        }
    }
    return 0;
}

void pmm_free_frame(uint64_t phys) {
    uint64_t f = frame_of(phys);
    if (f >= total_frames || !bitmap_test(f)) return;
    bitmap_clear(f);
    used_frames--;
}

uint64_t pmm_alloc_frames(size_t count) {
    if (count == 0) return 0;
    uint64_t run = 0, start = 0;
    for (uint64_t f = 0; f < total_frames; f++) {
        if (!bitmap_test(f)) {
            if (run == 0) start = f;
            run++;
            if (run == count) {
                for (uint64_t i = start; i < start + count; i++) bitmap_set(i);
                used_frames += count;
                return start * FRAME_SIZE;
            }
        } else {
            run = 0;
        }
    }
    return 0;
}

void pmm_free_frames(uint64_t phys, size_t count) {
    for (size_t i = 0; i < count; i++) pmm_free_frame(phys + i * FRAME_SIZE);
}

uint64_t pmm_total_frames(void) { return total_frames; }
uint64_t pmm_used_frames(void) { return used_frames; }
uint64_t pmm_highest_frame(void) { return highest_frame; }
