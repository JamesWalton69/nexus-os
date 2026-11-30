#include "syscall.h"
#include "sched.h"
#include "cpu.h"
#include "serial.h"
#include "fb.h"
#include "kernel.h"

extern uint64_t timer_uptime_ms(void);
extern void timer_sleep_ms(uint64_t ms);

void syscall_init(void) {
    /* int 0x80 gate is set up by idt_init; this hook logs availability */
    serial_printf("[syscall] interface ready (int 0x80)\n");
}

static uint64_t rand_state = 0x9E3779B97F4A7C15ULL;
static uint64_t rand_next(void) {
    rand_state ^= rand_state << 13;
    rand_state ^= rand_state >> 7;
    rand_state ^= rand_state << 17;
    return rand_state;
}

uint64_t syscall_dispatch(uint64_t num, uint64_t a, uint64_t b, uint64_t c) {
    (void)b; (void)c;
    switch (num) {
    case SYS_YIELD:
        task_yield();
        return 0;
    case SYS_SLEEP_MS:
        timer_sleep_ms(a);
        return 0;
    case SYS_GET_TICKS:
        return (uint64_t)timer_uptime_ms();
    case SYS_LOG: {
        /* a = pointer to NUL-terminated string (kernel-space) */
        if (a) {
            serial_puts((const char *)a);
            fbcon_print((const char *)a);
        }
        return 0;
    }
    case SYS_GETPID:
        return task_current() ? task_current()->id : 0;
    case SYS_GET_UPTIME:
        return timer_uptime_ms();
    case SYS_WRITE_SERIAL:
        if (a) serial_puts((const char *)a);
        return 0;
    case SYS_TERM_PUTC: {
        extern void term_putc_for_task(char c);
        term_putc_for_task((char)a);
        return 0;
    }
    case SYS_RAND:
        return rand_next();
    default:
        serial_printf("[syscall] unknown syscall %llu from task %llu\n",
                      num, task_current() ? task_current()->id : 0);
        return -1;
    }
}
