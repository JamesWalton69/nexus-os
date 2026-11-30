#include "serial.h"
#include "cpu.h"
#include "printf.h"

#define COM1 0x3F8

static int serial_ready = 0;

void serial_init(void) {
    outb(COM1 + 1, 0x00);    /* disable interrupts */
    outb(COM1 + 3, 0x80);    /* enable DLAB */
    outb(COM1 + 0, 0x03);    /* divisor 3 -> 38400 baud */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);    /* 8N1 */
    outb(COM1 + 2, 0xC7);    /* FIFO enable */
    outb(COM1 + 4, 0x0B);    /* IRQs enabled, RTS/DSR set */
    serial_ready = 1;
}

void serial_putc(char c) {
    if (!serial_ready) return;
    while (!(inb(COM1 + 5) & 0x20)) cpu_pause();
    outb(COM1, (uint8_t)c);
    if (c == '\n') {
        while (!(inb(COM1 + 5) & 0x20)) cpu_pause();
        outb(COM1, '\r');
    }
}

void serial_puts(const char *s) {
    while (*s) serial_putc(*s++);
}

static void serial_emit(void *ctx, char c) {
    (void)ctx;
    serial_putc(c);
}

void serial_vprintf(const char *fmt, va_list ap) {
    kvprintf(serial_emit, NULL, fmt, ap);
}

void serial_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    serial_vprintf(fmt, ap);
    va_end(ap);
}
