#ifndef KERNEL_H
#define KERNEL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

#define NEXUS_VERSION_STR "0.4.0"
#define NEXUS_CODENAME "NEXUS OS"

/* Kernel virtual base (higher half) */
#define KERNEL_VMA_BASE 0xffffffff80000000ULL

/* Heap region (virtual) - below kernel image region */
#define HEAP_VMA_BASE   0xffffffff90000000ULL
#define HEAP_VMA_SIZE   (128ULL * 1024 * 1024)  /* 128 MiB max */

/* MMIO region for hardware mappings (virtual) */
#define MMIO_VMA_BASE   0xffffffffc0000000ULL

#define ALIGN_UP(v, a) (((v) + ((a) - 1)) & ~((a) - 1))
#define ALIGN_DOWN(v, a) ((v) & ~((a) - 1))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

#define PANIC(msg) kernel_panic(msg, __FILE__, __LINE__)

_Noreturn void kernel_panic(const char *msg, const char *file, int line);

#endif
