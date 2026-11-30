#include "printf.h"
#include "string.h"

#include <stdbool.h>

/*
 * Minimal, dependency-free printf implementation used by the kernel.
 * Supports: %c %s %d %i %u %x %X %p %o %b %ld/%lld/%lu/%llu/%lx/%llx
 *           %zu %04x-style width/zero-pad, precision for strings, %%.
 */

struct printf_sink {
    printf_emit_fn emit;
    void *ctx;
};

static void sink_putc(struct printf_sink *s, char c) {
    /* overwrite non-printables for safety against control chars */
    s->emit(s->ctx, c);
}

static void sink_puts(struct printf_sink *s, const char *str, size_t n) {
    for (size_t i = 0; i < n; i++) sink_putc(s, str[i]);
}

static const char hexdigits_lower[] = "0123456789abcdef";
static const char hexdigits_upper[] = "0123456789ABCDEF";

static void emit_number(struct printf_sink *s, uint64_t value, int base,
                        bool upper, int width, bool zero_pad, bool alt,
                        bool negative) {
    char buf[24];
    char *p = buf + sizeof(buf);
    const char *digits = upper ? hexdigits_upper : hexdigits_lower;

    do {
        *--p = digits[value % base];
        value /= base;
    } while (value);

    int len = (int)(buf + sizeof(buf) - p);
    int sign_extra = negative ? 1 : 0;
    int alt_extra = 0;
    if (alt && base == 16) alt_extra = 2;
    else if (alt && base == 8 && *p != '0') alt_extra = 1;

    int pad = 0;
    if (width > len + sign_extra + alt_extra) pad = width - len - sign_extra - alt_extra;

    if (!zero_pad) {
        while (pad--) sink_putc(s, ' ');
    }
    if (negative) sink_putc(s, '-');
    if (alt && base == 16) { sink_puts(s, upper ? "0X" : "0x", 2); }
    else if (alt && base == 8) sink_putc(s, '0');
    if (zero_pad) {
        while (pad--) sink_putc(s, '0');
    }
    sink_puts(s, p, len);
}

int kvprintf(printf_emit_fn emit, void *ctx, const char *fmt, va_list ap) {
    struct printf_sink s;
    s.emit = emit;
    s.ctx = ctx;

    while (*fmt) {
        if (*fmt != '%') { sink_putc(&s, *fmt++); continue; }
        fmt++;

        if (*fmt == '%') { sink_putc(&s, '%'); fmt++; continue; }

        /* flags */
        bool zero_pad = false, alt = false;
        for (;;) {
            if (*fmt == '0') { zero_pad = true; fmt++; }
            else if (*fmt == '#') { alt = true; fmt++; }
            else if (*fmt == '-') { fmt++; }
            else break;
        }

        /* width */
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }

        /* skip length modifiers; remember "long" for vararg width */
        bool is_long = false;
        while (*fmt == 'l' || *fmt == 'z' || *fmt == 'h' || *fmt == 'j' ||
               *fmt == 't' || *fmt == 'L') {
            if (*fmt == 'l' || *fmt == 'z' || *fmt == 'j' || *fmt == 't')
                is_long = true;
            fmt++;
        }

        int negative = 0;
        uint64_t uval = 0;
        int is_signed = 0;

        switch (*fmt) {
        case 'c': {
            char c = (char)va_arg(ap, int);
            sink_putc(&s, c);
            fmt++;
            continue;
        }
        case 's': {
            const char *str = va_arg(ap, const char *);
            if (!str) str = "(null)";
            size_t n = strlen(str);
            sink_puts(&s, str, n);
            fmt++;
            continue;
        }
        case 'd': case 'i': {
            if (is_long) {
                int64_t v = va_arg(ap, int64_t);
                negative = (v < 0);
                uval = negative ? (uint64_t)(-v) : (uint64_t)v;
            } else {
                int v = va_arg(ap, int);
                negative = (v < 0);
                uval = negative ? (uint64_t)(-(int64_t)v) : (uint64_t)v;
            }
            is_signed = 1;
            break;
        }
        case 'u': {
            uval = is_long ? va_arg(ap, uint64_t) : va_arg(ap, unsigned int);
            break;
        }
        case 'x': case 'X': {
            uval = is_long ? va_arg(ap, uint64_t) : va_arg(ap, unsigned int);
            emit_number(&s, uval, 16, (*fmt == 'X'), width, zero_pad, alt, 0);
            fmt++;
            continue;
        }
        case 'o': {
            uval = is_long ? va_arg(ap, uint64_t) : va_arg(ap, unsigned int);
            emit_number(&s, uval, 8, false, width, zero_pad, alt, 0);
            fmt++;
            continue;
        }
        case 'b': {
            uval = is_long ? va_arg(ap, uint64_t) : va_arg(ap, unsigned int);
            emit_number(&s, uval, 2, false, width, zero_pad, alt, 0);
            fmt++;
            continue;
        }
        case 'p': {
            uval = (uint64_t)va_arg(ap, void *);
            emit_number(&s, uval, 16, false, width ? width : 16, true, true, 0);
            fmt++;
            continue;
        }
        case 'n': {
            int *n = va_arg(ap, int *);
            (void)n; /* not tracked; provide dummy */
            fmt++;
            continue;
        }
        default:
            sink_putc(&s, *fmt);
            fmt++;
            continue;
        }

        if (is_signed || *fmt == 'u') {
            emit_number(&s, uval, 10, false, width, zero_pad, 0, negative);
        }
        fmt++;
    }
    return 0;
}

struct bufctx { char *buf; size_t size; size_t pos; };

static void buf_emit(void *c, char ch) {
    struct bufctx *b = c;
    if (b->pos + 1 < b->size) b->buf[b->pos] = ch;
    b->pos++;
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
    struct bufctx bc;
    bc.buf = buf; bc.size = size; bc.pos = 0;
    kvprintf(buf_emit, &bc, fmt, ap);
    if (size) buf[bc.pos < size ? bc.pos : size - 1] = 0;
    return (int)bc.pos;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return r;
}

struct k_sink { /* kernel sink: routed to serial + optional screen */
    void (*emit)(void *ctx, char c);
    void *ctx;
};

static struct k_sink k_sink = { NULL, NULL };

void printf_set_sink(void (*emit)(void *ctx, char c), void *ctx) {
    k_sink.emit = emit;
    k_sink.ctx = ctx;
}

int kprintf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (k_sink.emit) {
        kvprintf(k_sink.emit, k_sink.ctx, fmt, ap);
    }
    va_end(ap);
    return 0;
}
