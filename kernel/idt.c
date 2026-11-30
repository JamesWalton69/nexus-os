#include "idt.h"
#include "cpu.h"
#include "serial.h"
#include "printf.h"
#include "kernel.h"
#include "string.h"
#include "gdt.h"

#define IDT_ENTRIES 256
#define PIC1_CMD 0x20
#define PIC1_DATA 0x21
#define PIC2_CMD 0xA0
#define PIC2_DATA 0xA1

typedef struct {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} __attribute__((packed)) idt_entry_t;

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) idt_ptr_t;

static idt_entry_t idt[IDT_ENTRIES];
static idt_ptr_t idt_ptr;

extern void isr_stub_table(void);

static void (*irq_handlers[16])(irq_frame_t *) = { 0 };

static void idt_set_entry(int i, uint64_t handler, uint8_t type_attr) {
    idt[i].offset_low = handler & 0xFFFF;
    idt[i].selector = GDT_KERNEL_CODE;
    idt[i].ist = 0;
    idt[i].type_attr = type_attr;
    idt[i].offset_mid = (handler >> 16) & 0xFFFF;
    idt[i].offset_high = (handler >> 32) & 0xFFFFFFFF;
    idt[i].zero = 0;
}

void pic_init(void) {
    /* remap PIC to vectors 0x20-0x2F */
    outb(PIC1_CMD, 0x11);
    outb(PIC2_CMD, 0x11);
    outb(PIC1_DATA, 0x20);
    outb(PIC2_DATA, 0x28);
    outb(PIC1_DATA, 0x04);
    outb(PIC2_DATA, 0x02);
    outb(PIC1_DATA, 0x01);
    outb(PIC2_DATA, 0x01);

    outb(PIC1_DATA, 0xFF); /* mask all */
    outb(PIC2_DATA, 0xFF);
}

void pic_unmask(uint8_t irq) {
    if (irq < 8) {
        outb(PIC1_DATA, inb(PIC1_DATA) & ~(1u << irq));
    } else {
        outb(PIC1_DATA, inb(PIC1_DATA) & ~(1u << 2));
        outb(PIC2_DATA, inb(PIC2_DATA) & ~(1u << (irq - 8)));
    }
}

void pic_send_eoi(uint8_t irq) {
    if (irq >= 8) outb(PIC2_CMD, 0x20);
    outb(PIC1_CMD, 0x20);
}

void idt_init(void) {
    idt_ptr.limit = sizeof(idt) - 1;
    idt_ptr.base = (uint64_t)idt;

    /* stubs are laid out sequentially: 32 exceptions, 16 IRQs, 1 syscall */
    for (int i = 0; i < 32; i++) {
        uint64_t handler = (uint64_t)isr_stub_table + (uint64_t)i * 16;
        idt_set_entry(i, handler, 0x8E); /* interrupt gate (ring0) */
    }
    for (int i = 0; i < 16; i++) {
        uint64_t handler = (uint64_t)isr_stub_table + (uint64_t)(32 + i) * 16;
        idt_set_entry(0x20 + i, handler, 0x8E);
    }
    /* syscall vector 0x80 */
    {
        uint64_t handler = (uint64_t)isr_stub_table + (uint64_t)48 * 16;
        idt_set_entry(0x80, handler, 0xEE); /* DPL3 gate */
    }

    __asm__ volatile ("lidt %0" : : "m"(idt_ptr));
    serial_printf("[idt] loaded with 256 entries\n");

    /* dual PIC */
    pic_init();
    serial_printf("[pic] remapped to 0x20/0x28\n");
}

void register_irq_handler(uint8_t irq, void (*handler)(irq_frame_t *)) {
    if (irq < 16) irq_handlers[irq] = handler;
}

void isr_irq_handler(irq_frame_t *frame) {
    uint8_t irq = (uint8_t)(frame->int_no - 0x20);
    if (irq_handlers[irq]) {
        irq_handlers[irq](frame);
    }
    pic_send_eoi(irq);
}

static const char *exception_names[32] = {
    "Divide Error", "Debug", "NMI", "Breakpoint", "Overflow",
    "BOUND Range Exceeded", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS",
    "Segment Not Present", "Stack-Segment Fault", "General Protection Fault",
    "Page Fault", "Reserved", "x87 FPU Error", "Alignment Check",
    "Machine Check", "SIMD FP Exception", "Virtualization Exception",
    "Control Protection Exception", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Hypervisor Injection",
    "VMM Communication", "Security Exception", "Reserved"
};

void isr_exception_handler(isr_frame_t *frame) {
    uint64_t n = frame->int_no;
    if (n < 32) {
        serial_printf("\n[EXCEPTION] %s (vector %llu), err=0x%llx\n",
                      exception_names[n], n, frame->err_code);
        serial_printf("  rip=%p cs=0x%llx rflags=0x%llx rsp=%p ss=0x%llx\n",
                      (void *)frame->rip, frame->cs, frame->rflags,
                      (void *)frame->rsp, frame->ss);
        serial_printf("  rax=0x%llx rbx=0x%llx rcx=0x%llx rdx=0x%llx\n",
                      frame->rax, frame->rbx, frame->rcx, frame->rdx);
        serial_printf("  rsi=0x%llx rdi=0x%llx rbp=0x%llx cr2=0x%llx\n",
                      frame->rsi, frame->rdi, frame->rbp, read_cr2());
        serial_printf("  r8=0x%llx r9=0x%llx r10=0x%llx r11=0x%llx\n",
                      frame->r8, frame->r9, frame->r10, frame->r11);
        serial_printf("  r12=0x%llx r13=0x%llx r14=0x%llx r15=0x%llx\n",
                      frame->r12, frame->r13, frame->r14, frame->r15);
    }
    /* faulting kernel context: halt, allow panic dump to screen */
    extern void fb_panic_line(const char *msg);
    fb_panic_line(exception_names[n]);
    cli();
    for (;;) hlt();
}

void isr_syscall_handler(isr_frame_t *frame) {
    /* System call entry (int 0x80):
     *   rax = call number
     *   rdi, rsi, rdx = args
     *   return value in rax (modified in place)
     */
    extern uint64_t syscall_dispatch(uint64_t num, uint64_t a, uint64_t b, uint64_t c);
    frame->rax = syscall_dispatch(frame->rax, frame->rdi, frame->rsi, frame->rdx);
}
