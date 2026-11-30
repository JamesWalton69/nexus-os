; NEXUS OS - low-level assembly helpers

section .text
bits 64

global gdt_flush
gdt_flush:
    lgdt [rdi]
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    push qword 0x08
    lea rax, [rel .reload]
    push rax
    retfq
.reload:
    ret

global tss_flush
tss_flush:
    mov ax, 0x28
    ltr ax
    ret

; void context_switch(uint64_t *old_rsp, uint64_t new_rsp)
global context_switch
context_switch:
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov [rdi], rsp
    mov rsp, rsi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

; Enter ring 3: executed with a iretq frame on the kernel stack.
global task_enter_user
task_enter_user:
    iretq
