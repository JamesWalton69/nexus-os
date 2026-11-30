#ifndef DRIVERS_GUI_H
#define DRIVERS_GUI_H

#include <stdint.h>
#include <stdbool.h>

#define GUI_MAX_WINDOWS 16
#define GUI_TITLE_H 18
#define GUI_TASKBAR_H 28

typedef void (*gui_draw_fn)(void *ctx, int x, int y, int w, int h);
typedef void (*gui_key_fn)(void *ctx, char c);
typedef void (*gui_mouse_fn)(void *ctx, int x, int y, bool left);

typedef struct gui_window {
    bool used;
    char title[40];
    int x, y, w, h;
    bool focused;
    bool dragging;
    int drag_off_x, drag_off_y;
    void *ctx;
    gui_draw_fn draw;
    gui_key_fn key;
    gui_mouse_fn mouse;
    struct gui_window *next;
} gui_window_t;

void gui_init(void);
void gui_set_wallpaper(uint32_t top, uint32_t bottom);
gui_window_t *gui_window_create(const char *title, int x, int y, int w, int h,
                                void *ctx, gui_draw_fn draw,
                                gui_key_fn key, gui_mouse_fn mouse);
void gui_window_close(gui_window_t *w);
void gui_render(void);
void gui_redraw(gui_window_t *w);
void gui_input_key(char c);
void gui_input_mouse(int x, int y, bool left_pressed);
gui_window_t *gui_focused(void);
void gui_console_printf(const char *fmt, ...);
void gui_draw_border(int x, int y, int w, int h);

#endif
