#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

#include <stdint.h>

/* Syscall numbers (int 0x80 / future syscall instruction) */
#define SYS_YIELD      0
#define SYS_SLEEP_MS   1
#define SYS_GET_TICKS  2
#define SYS_LOG        3
#define SYS_GETPID     4
#define SYS_GET_UPTIME 5
#define SYS_READ_SERIAL 6
#define SYS_WRITE_SERIAL 7
#define SYS_TERM_PUTC  8
#define SYS_RAND       9

uint64_t syscall_dispatch(uint64_t num, uint64_t a, uint64_t b, uint64_t c);

#endif
