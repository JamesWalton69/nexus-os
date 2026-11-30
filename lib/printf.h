#ifndef LIB_PRINTF_H
#define LIB_PRINTF_H

#include <stdarg.h>
#include <stddef.h>

typedef void (*printf_emit_fn)(void *ctx, char c);

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int snprintf(char *buf, size_t size, const char *fmt, ...);
int kvprintf(printf_emit_fn emit, void *ctx, const char *fmt, va_list ap);
int kprintf(const char *fmt, ...); /* routes to kernel output sink (set by kernel) */

void printf_set_sink(void (*emit)(void *ctx, char c), void *ctx);

#endif
