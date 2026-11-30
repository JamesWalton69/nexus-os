; NEXUS OS - interrupt stubs
; Layout: 32 exception stubs, 16 IRQ stubs, 1 syscall stub
; EVERY stub is padded to exactly 16 bytes so IDT offsets (i*16) are valid.

section .text
bits 64

extern isr_exception_handler
extern isr_irq_handler
extern isr_syscall_handler

%macro EXC_STUB 1
%%s:
    push qword 0          ; fake error code
    push qword %1         ; vector number
    jmp common_exception
    times 16-($-%%s) nop
%endmacro

%macro EXC_STUB_ERR 1
%%s:
    push qword %1         ; error code already on stack
    jmp common_exception
    times 16-($-%%s) nop
%endmacro

%macro IRQ_STUB 1
%%s:
    push qword 0
    push qword (0x20 + %1)
    jmp common_irq
    times 16-($-%%s) nop
%endmacro

global isr_stub_table
isr_stub_table:
    EXC_STUB 0
    EXC_STUB 1
    EXC_STUB 2
    EXC_STUB 3
    EXC_STUB 4
    EXC_STUB 5
    EXC_STUB 6
    EXC_STUB 7
    EXC_STUB_ERR 8
    EXC_STUB 9
    EXC_STUB_ERR 10
    EXC_STUB_ERR 11
    EXC_STUB_ERR 12
    EXC_STUB_ERR 13
    EXC_STUB_ERR 14
    EXC_STUB 15
    EXC_STUB 16
    EXC_STUB_ERR 17
    EXC_STUB 18
    EXC_STUB 19
    EXC_STUB 20
    EXC_STUB_ERR 21
    EXC_STUB 22
    EXC_STUB 23
    EXC_STUB 24
    EXC_STUB 25
    EXC_STUB 26
    EXC_STUB 27
    EXC_STUB 28
    EXC_STUB 29
    EXC_STUB_ERR 30
    EXC_STUB 31
    IRQ_STUB 0
    IRQ_STUB 1
    IRQ_STUB 2
    IRQ_STUB 3
    IRQ_STUB 4
    IRQ_STUB 5
    IRQ_STUB 6
    IRQ_STUB 7
    IRQ_STUB 8
    IRQ_STUB 9
    IRQ_STUB 10
    IRQ_STUB 11
    IRQ_STUB 12
    IRQ_STUB 13
    IRQ_STUB 14
    IRQ_STUB 15
syscall_stub:
    push qword 0
    push qword 0x80
    jmp common_syscall
    times 16-($-syscall_stub) nop

; CPU state must be fully saved. The frame expects:
;   r15 r14 r13 r12 r11 r10 r9 r8 rbp rdi rsi rdx rcx rbx rax
;   int_no err_code rip cs rflags rsp ss

common_exception:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rdi, rsp
    call isr_exception_handler
    ; unreachable on fault (kernel halts); ret for safety
    jmp $

common_irq:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rdi, rsp
    call isr_irq_handler
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16
    iretq

common_syscall:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rdi, rsp
    call isr_syscall_handler
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16
    iretq
