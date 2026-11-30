#ifndef KERNEL_IDT_H
#define KERNEL_IDT_H

#include <stdint.h>

typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} __attribute__((packed)) isr_frame_t;

typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} __attribute__((packed)) irq_frame_t;

void idt_init(void);
void pic_init(void);
void pic_unmask(uint8_t irq);
void pic_send_eoi(uint8_t irq);
void isr_exception_handler(isr_frame_t *frame);
void isr_irq_handler(irq_frame_t *frame);
void isr_syscall_handler(isr_frame_t *frame);

void register_irq_handler(uint8_t irq, void (*handler)(irq_frame_t *));

#endif
