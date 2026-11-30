#include "fb.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "printf.h"
#include "limine.h"
#include "vmm.h"
#include "font8x8_basic.h"

static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0,
};

struct limine_framebuffer **framebuffers = NULL;
uint64_t framebuffer_count = 0;

static struct limine_framebuffer *fb = NULL;
static uint32_t *fb_mem = NULL;
static uint64_t fb_w = 0, fb_h = 0, fb_p = 0;

int fbcon_ready = 0;

#define FONT_W 8
#define FONT_H 8

static uint32_t con_fg = 0xE0E0E0;
static uint32_t con_bg = 0x101018;
static int con_cols = 0, con_rows = 0;
static int con_cx = 0, con_cy = 0;

void fb_probe(void) {
    if (framebuffer_request.response == NULL ||
        framebuffer_request.response->framebuffer_count < 1) {
        serial_printf("[fb] no framebuffer available!\n");
        return;
    }
    framebuffers = framebuffer_request.response->framebuffers;
    framebuffer_count = framebuffer_request.response->framebuffer_count;
    fb = framebuffers[0];
    fb_w = fb->width;
    fb_h = fb->height;
    fb_p = fb->pitch;
    serial_printf("[fb] probed %llux%llu pitch=%llu bpp=%u model=%u phys=%p\n",
                  fb_w, fb_h, fb_p, fb->bpp, fb->memory_model,
                  (void *)(uint64_t)fb->address);
}

void fb_init(void) {
    if (!fb) {
        serial_printf("[fb] not probed, cannot init\n");
        return;
    }

    /* Limine returns the framebuffer address in the higher half for base
     * revisions that map it; recover the physical address. */
    uint64_t fb_phys = (uint64_t)fb->address;
    if (fb_phys >= hhdm_offset) fb_phys -= hhdm_offset;

    /* Map the framebuffer physical range into our address space (it is not
     * part of the HHDM RAM mapping). */
    uint64_t fb_len = ALIGN_UP(fb_p * fb_h, 4096);
    uint64_t fb_virt = MMIO_VMA_BASE;
    for (uint64_t off = 0; off < fb_len; off += 4096) {
        if (vmm_map_page(fb_virt + off, fb_phys + off,
                         PAGE_WRITABLE | PAGE_NX) != 0) {
            serial_printf("[fb] FAILED to map framebuffer!\n");
            return;
        }
    }
    fb_mem = (uint32_t *)fb_virt;

    serial_printf("[fb] mapped at %p (phys %p)\n",
                  (void *)fb_virt, (void *)fb_phys);

    /* clear */
    for (uint64_t y = 0; y < fb_h; y++) {
        for (uint64_t x = 0; x < fb_w; x++) {
            fb_mem[y * (fb_p / 4) + x] = 0;
        }
    }
}

uint64_t fb_width(void) { return fb_w; }
uint64_t fb_height(void) { return fb_h; }
uint64_t fb_pitch(void) { return fb_p; }
uint32_t *fb_addr(void) { return fb_mem; }

static inline uint32_t pack_color(uint32_t c) {
    /* c is 0xRRGGBB; if fb is 32bpp RGB with those masks it already matches */
    if (fb->bpp == 32 && fb->memory_model == LIMINE_FRAMEBUFFER_RGB) return c;
    uint32_t r = (c >> 16) & 0xFF;
    uint32_t g = (c >> 8) & 0xFF;
    uint32_t b = c & 0xFF;
    /* generic: shift by mask shift */
    return ((r >> (8 - fb->red_mask_size)) << fb->red_mask_shift) |
           ((g >> (8 - fb->green_mask_size)) << fb->green_mask_shift) |
           ((b >> (8 - fb->blue_mask_size)) << fb->blue_mask_shift);
}

void fb_put_pixel(int x, int y, uint32_t color) {
    if (x < 0 || y < 0 || (uint64_t)x >= fb_w || (uint64_t)y >= fb_h) return;
    fb_mem[(uint64_t)y * (fb_p / 4) + x] = pack_color(color);
}

void fb_fill_rect(int x, int y, int w, int h, uint32_t color) {
    int x0 = MAX(x, 0), y0 = MAX(y, 0);
    int x1 = MIN(x + w, (int)fb_w), y1 = MIN(y + h, (int)fb_h);
    if (x1 <= x0 || y1 <= y0) return;
    uint32_t c = pack_color(color);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = fb_mem + (uint64_t)yy * (fb_p / 4);
        for (int xx = x0; xx < x1; xx++) row[xx] = c;
    }
}

void fb_draw_rect(int x, int y, int w, int h, uint32_t color) {
    fb_fill_rect(x, y, w, 1, color);
    fb_fill_rect(x, y + h - 1, w, 1, color);
    fb_fill_rect(x, y, 1, h, color);
    fb_fill_rect(x + w - 1, y, 1, h, color);
}

void fb_draw_line(int x0, int y0, int x1, int y1, uint32_t color) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        fb_put_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

void fb_draw_char(int x, int y, char c, uint32_t fg, uint32_t bg) {
    uint8_t uc = (uint8_t)c;
    if (uc >= 128) uc = '?';
    const uint8_t *glyph = (const uint8_t *)font8x8_basic[uc];
    for (int row = 0; row < FONT_H; row++) {
        uint8_t bits = glyph[row];
        for (int col = 0; col < FONT_W; col++) {
            fb_put_pixel(x + col, y + row, (bits & (0x80 >> col)) ? fg : bg);
        }
    }
}

void fb_draw_string(int x, int y, const char *s, uint32_t fg, uint32_t bg) {
    while (*s) {
        fb_draw_char(x, y, *s++, fg, bg);
        x += FONT_W;
    }
}

void fb_draw_char_sized(int x, int y, char c, uint32_t fg, uint32_t bg, int scale) {
    uint8_t uc = (uint8_t)c;
    if (uc >= 128) uc = '?';
    const uint8_t *glyph = (const uint8_t *)font8x8_basic[uc];
    for (int row = 0; row < FONT_H; row++) {
        uint8_t bits = glyph[row];
        for (int col = 0; col < FONT_W; col++) {
            uint32_t colr = (bits & (0x80 >> col)) ? fg : bg;
            for (int sy = 0; sy < scale; sy++)
                for (int sx = 0; sx < scale; sx++)
                    fb_put_pixel(x + col * scale + sx, y + row * scale + sy, colr);
        }
    }
}

void fb_draw_string_sized(int x, int y, const char *s, uint32_t fg, uint32_t bg, int scale) {
    while (*s) {
        fb_draw_char_sized(x, y, *s++, fg, bg, scale);
        x += FONT_W * scale;
    }
}

void fbcon_init(void) {
    con_cols = (int)(fb_w / FONT_W);
    con_rows = (int)(fb_h / FONT_H);
    con_cx = 0;
    con_cy = 0;
    con_fg = 0xE0E0E0;
    con_bg = 0x101018;
    fb_fill_rect(0, 0, (int)fb_w, (int)fb_h, con_bg);
    fbcon_ready = 1;
    serial_printf("[fbcon] %dx%d text grid\n", con_cols, con_rows);
}

void fbcon_set_color(uint32_t fg, uint32_t bg) {
    con_fg = fg;
    con_bg = bg;
}

void fbcon_clear(void) {
    fb_fill_rect(0, 0, (int)fb_w, (int)fb_h, con_bg);
    con_cx = 0;
    con_cy = 0;
}

void fbcon_scroll_lines(int n) {
    /* scroll by n rows: move FB content up */
    uint32_t *dst = fb_mem;
    const uint32_t *src = fb_mem + (uint64_t)(n * FONT_H) * (fb_p / 4);
    size_t copy = ((size_t)fb_h - (size_t)n * FONT_H) * (fb_p / 4);
    memmove(dst, src, copy * sizeof(uint32_t));
    fb_fill_rect(0, (int)fb_h - n * FONT_H, (int)fb_w, n * FONT_H, con_bg);
    con_cy -= n;
}

void fbcon_putc(char c) {
    switch (c) {
    case '\n':
        con_cx = 0;
        con_cy++;
        break;
    case '\r':
        con_cx = 0;
        break;
    case '\t':
        con_cx = (con_cx + 4) & ~3;
        break;
    case '\b':
        if (con_cx > 0) con_cx--;
        break;
    default:
        if (c < 0x20) break;
        fb_draw_char(con_cx * FONT_W, con_cy * FONT_H, c, con_fg, con_bg);
        con_cx++;
        if (con_cx >= con_cols) { con_cx = 0; con_cy++; }
        break;
    }
    if (con_cy >= con_rows) fbcon_scroll_lines(con_cy - con_rows + 1);
}

void fbcon_print(const char *s) {
    while (*s) fbcon_putc(*s++);
}

static void fbcon_emit(void *ctx, char c) {
    (void)ctx;
    fbcon_putc(c);
}

void fbcon_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    kvprintf(fbcon_emit, NULL, fmt, ap);
    va_end(ap);
}

void fbcon_get_cursor(int *x, int *y) {
    *x = con_cx;
    *y = con_cy;
}
