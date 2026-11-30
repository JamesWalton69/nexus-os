#include "cpu.h"
#include "kernel.h"
#include "serial.h"
#include "printf.h"

struct cpu_features cpu_feat = { 0 };

void cpu_init(void) {
    uint32_t eax, ebx, ecx, edx;

    /* enable SSE/SSE2 (CR4.OSFXSR | CR4.OSXMMEXCPT) */
    write_cr4(read_cr4() | 0x600);

    /* vendor */
    eax = 0;
    __asm__ volatile ("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "0"(eax));
    ((uint32_t *)cpu_feat.vendor)[0] = ebx;
    ((uint32_t *)cpu_feat.vendor)[1] = edx;
    ((uint32_t *)cpu_feat.vendor)[2] = ecx;
    cpu_feat.vendor[12] = 0;

    /* features */
    eax = 1;
    __asm__ volatile ("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "0"(eax));
    cpu_feat.syscall_avail = (edx & (1u << 11)) != 0;

    /* NX: leaf 0x80000001 */
    eax = 0x80000001;
    __asm__ volatile ("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "0"(eax));
    cpu_feat.nx_avail = (edx & (1u << 20)) != 0;

    serial_printf("[cpu] vendor=%s syscall=%s nx=%s\n",
                  cpu_feat.vendor,
                  cpu_feat.syscall_avail ? "yes" : "no",
                  cpu_feat.nx_avail ? "yes" : "no");
}

_Noreturn void kernel_panic(const char *msg, const char *file, int line) {
    serial_printf("\n*** KERNEL PANIC ***\n%s\n  at %s:%d\n",
                  msg, file, line);
    /* try to print on framebuffer too, if initialized */
    extern void fb_panic_line(const char *msg);
    fb_panic_line(msg);
    cli();
    for (;;) hlt();
}
