#include "limine.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "cpu.h"
#include "fb.h"
#include "pmm.h"
#include "vmm.h"
#include "heap.h"
#include "idt.h"
#include "sched.h"
#include "syscall.h"
#include "timer.h"
#include "keyboard.h"
#include "mouse.h"
#include "printf.h"
#include "requests.h"
#include "cpu.h"

struct limine_module_response *module_response = NULL;
extern struct limine_framebuffer **framebuffers;
extern uint64_t framebuffer_count;

/* our own kernel boot/IDLE stack (Limine's loaned stack may be small) */
static uint8_t boot_stack[131072] __attribute__((aligned(16)));

/* ---------------- Limine requests ---------------- */

/* defined in boot/requests.c */

static void kernel_sink_emit(void *ctx, char c) {
    (void)ctx;
    serial_putc(c);
    /* mirror to framebuffer console once it is initialized */
    extern int fbcon_ready;
    if (fbcon_ready) fbcon_putc(c);
}

/* ---------------- kernel entry ---------------- */

void _start(void) {
    /* Limine starts us with interrupts disabled; switch to our own stack */
    cli();
    __asm__ volatile ("mov %0, %%rsp" : : "r"(boot_stack + sizeof(boot_stack)));
    serial_init();
    serial_printf("\n=== NEXUS OS " NEXUS_VERSION_STR " ===\n");

    /* Sink kprintf to serial+screen */
    printf_set_sink(kernel_sink_emit, NULL);

    cpu_init();
    gdt_init();

    /* memory bootstrap: vmm must precede fb (hhdm offset needed) */
    vmm_init();
    fb_probe();

    /* modules become initramfs */
    module_response = module_request.response;
    if (module_response) {
        serial_printf("[boot] %llu module(s) from limine\n", module_response->module_count);
    }

    pmm_init();
    heap_init();

    /* virtual filesystem */
    extern void vfs_init(void);
    vfs_init();

    /* quick heap smoke test */
    {
        void *p1 = kmalloc(64), *p2 = kmalloc(4096), *p3 = kmalloc(128);
        kfree(p2);
        void *p4 = kmalloc(4096);
        kfree(p1); kfree(p3); kfree(p4);
    }

    /* map framebuffer and bring up the text console */
    fb_init();
    fbcon_init();
    fbcon_printf("NEXUS OS " NEXUS_VERSION_STR " booting...\n");

    /* interrupts */
    idt_init();
    pit_init(250);
    syscall_init();

    /* input */
    keyboard_init();
    mouse_init();

    /* networking */
    extern bool net_init(void);
    net_init();

    /* scheduler + demo tasks */
    scheduler_init();

    /* modules become initramfs */
    module_response = module_request.response;
    if (module_response && module_response->module_count > 0) {
        serial_printf("[initrd] %llu module(s)\n", module_response->module_count);
        for (uint64_t i = 0; i < module_response->module_count; i++) {
            serial_printf("[initrd]   %s (%llu bytes @ %p)\n",
                          module_response->modules[i]->path,
                          module_response->modules[i]->size,
                          module_response->modules[i]->address);
        }
        extern void fs_initramfs_init(void);
        fs_initramfs_init();
    }

    serial_printf("[kernel] boot sequence complete, launching desktop\n");
    fbcon_printf("Boot complete. Launching desktop...\n");

    extern void timer_start(void);
    timer_start();
    sti();

    extern void desktop_init(void);
    desktop_init(); /* never returns */

    for (;;) {
        hlt();
    }
}

/* syscall terminal passthrough (pre-GUI) */
void term_putc_for_task(char c) {
    fbcon_putc(c);
}

void fb_panic_line(const char *msg) {
    extern int fbcon_ready;
    if (!fbcon_ready) {
        /* last-ditch: try framebuffer directly */
        serial_puts("[panic] framebuffer console not ready\n");
        return;
    }
    fbcon_set_color(0xFF3030, 0x101018);
    fbcon_printf("\n*** PANIC: %s\n", msg);
}
