#ifndef DRIVERS_SERIAL_H
#define DRIVERS_SERIAL_H

#include <stdarg.h>

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);
void serial_printf(const char *fmt, ...);
void serial_vprintf(const char *fmt, va_list ap);

#endif
