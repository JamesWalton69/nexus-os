#ifndef DRIVERS_FB_H
#define DRIVERS_FB_H

#include <stdint.h>

#define FB_COLOR_BLACK   0x000000
#define FB_COLOR_WHITE   0xFFFFFF
#define FB_COLOR_RED     0xCC3333
#define FB_COLOR_GREEN   0x33CC33
#define FB_COLOR_BLUE    0x3366CC
#define FB_COLOR_CYAN    0x33CCCC
#define FB_COLOR_YELLOW  0xCCCC33
#define FB_COLOR_MAGENTA 0xCC33CC
#define FB_COLOR_GRAY    0x888888
#define FB_COLOR_DARK    0x1a1a2e
#define FB_COLOR_PANEL   0x2d2d44
#define FB_COLOR_TITLE   0x1f1f33

void fb_probe(void);
void fb_init(void);
void fb_put_pixel(int x, int y, uint32_t color);
void fb_fill_rect(int x, int y, int w, int h, uint32_t color);
void fb_draw_rect(int x, int y, int w, int h, uint32_t color);
void fb_draw_line(int x0, int y0, int x1, int y1, uint32_t color);
void fb_draw_char(int x, int y, char c, uint32_t fg, uint32_t bg);
void fb_draw_string(int x, int y, const char *s, uint32_t fg, uint32_t bg);
void fb_draw_char_sized(int x, int y, char c, uint32_t fg, uint32_t bg, int scale);
void fb_draw_string_sized(int x, int y, const char *s, uint32_t fg, uint32_t bg, int scale);

/* text console on top of framebuffer */
void fbcon_init(void);
void fbcon_putc(char c);
void fbcon_print(const char *s);
void fbcon_printf(const char *fmt, ...);
void fbcon_set_color(uint32_t fg, uint32_t bg);
void fbcon_clear(void);
void fbcon_scroll_lines(int n);
void fbcon_get_cursor(int *x, int *y);

uint64_t fb_width(void);
uint64_t fb_height(void);
uint64_t fb_pitch(void);
uint32_t *fb_addr(void);

#endif
