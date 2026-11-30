; NEXUS OS user-mode demo program (built with `nasm -f bin`)
; Runs in ring 3; uses the int 0x80 syscall interface.
bits 64
section .text
global _start

_start:
    mov eax, 6              ; SYS_WRITE_SERIAL
    lea rdi, [rel msg]
    int 0x80

.loop:
    mov eax, 5              ; SYS_GET_UPTIME
    int 0x80

    ; busy counter (no sleep syscall from ring 3 yet)
    mov ecx, 2000000
.1:
    dec ecx
    jnz .1

    mov eax, 6              ; SYS_WRITE_SERIAL (tick)
    lea rdi, [rel tick]
    int 0x80
    jmp .loop

msg:  db "USER: hello from ring 3", 10
tick: db ".", 0
