#include "gui.h"
#include "fb.h"
#include "kernel.h"
#include "string.h"
#include "printf.h"
#include "heap.h"

static gui_window_t windows[GUI_MAX_WINDOWS];
static gui_window_t *top = NULL;      /* focus order list (top first) */
static gui_window_t *focused = NULL;

static bool left_down = false;
static int mouse_x = 0, mouse_y = 0;

static int desk_bg_mode = 0;
static uint32_t bg_top = 0x0d1220;
static uint32_t bg_bottom = 0x1a2a52;

static uint32_t color_lerp(uint32_t a, uint32_t b, int t, int scale) {
    if (scale <= 0) return a;
    uint32_t r = ((a >> 16) & 0xFF) + ((((b >> 16) & 0xFF) - ((a >> 16) & 0xFF)) * t) / scale;
    uint32_t g = ((a >> 8) & 0xFF) + ((((b >> 8) & 0xFF) - ((a >> 8) & 0xFF)) * t) / scale;
    uint32_t bl = (a & 0xFF) + (((b & 0xFF) - (a & 0xFF)) * t) / scale;
    return (r << 16) | (g << 8) | bl;
}

void gui_set_wallpaper(uint32_t top, uint32_t bottom) {
    bg_top = top;
    bg_bottom = bottom;
    gui_render();
}

void gui_init(void) {
    memset(windows, 0, sizeof(windows));
    top = NULL;
    focused = NULL;
    /* desktop background: vertical gradient */
    int h = (int)fb_height();
    int w = (int)fb_width();
    for (int y = 0; y < h; y++) {
        uint32_t c = color_lerp(bg_top, bg_bottom, y, h);
        fb_fill_rect(0, y, w, 1, c);
    }
    /* taskbar */
    fb_fill_rect(0, h - GUI_TASKBAR_H, w, GUI_TASKBAR_H, 0x1c1c30);
    fb_draw_line(0, h - GUI_TASKBAR_H, w, h - GUI_TASKBAR_H, 0x333355);
}

static void gui_unlink(gui_window_t *w) {
    gui_window_t **pp = &top;
    while (*pp) {
        if (*pp == w) { *pp = w->next; break; }
        pp = &(*pp)->next;
    }
}

static void gui_focus(gui_window_t *w) {
    gui_unlink(w);
    w->next = top;
    top = w;
    for (gui_window_t *it = top; it; it = it->next) {
        it->focused = (it == w);
    }
    focused = w;
}

gui_window_t *gui_window_create(const char *title, int x, int y, int w, int h,
                                void *ctx, gui_draw_fn draw,
                                gui_key_fn key, gui_mouse_fn mouse) {
    gui_window_t *win = NULL;
    for (int i = 0; i < GUI_MAX_WINDOWS; i++) {
        if (!windows[i].used) { win = &windows[i]; break; }
    }
    if (!win) return NULL;
    memset(win, 0, sizeof(*win));
    win->used = true;
    strlcpy(win->title, title, sizeof(win->title));
    win->x = x; win->y = y; win->w = w; win->h = h;
    win->ctx = ctx;
    win->draw = draw;
    win->key = key;
    win->mouse = mouse;
    gui_focus(win);
    gui_redraw(win);
    return win;
}

void gui_window_close(gui_window_t *w) {
    if (!w) return;
    gui_unlink(w);
    if (focused == w) focused = top;
    w->used = false;
    gui_render();
}

void gui_redraw(gui_window_t *w) {
    if (!w || !w->used) return;
    /* frame */
    fb_fill_rect(w->x, w->y, w->w, GUI_TITLE_H, 0x252548);
    fb_fill_rect(w->x, w->y + GUI_TITLE_H, w->w, w->h - GUI_TITLE_H, 0x101018);
    fb_draw_rect(w->x, w->y, w->w, w->h, 0x3a3a66);
    /* title */
    fb_draw_string(w->x + 4, w->y + 5, w->title, 0xD0D0E0, 0x252548);
    /* status bar dot */
    fb_fill_rect(w->x + w->w - 14, w->y + 5, 8, 8,
                  w->focused ? 0x55DD55 : 0x666688);
    if (w->draw) w->draw(w->ctx, w->x, w->y + GUI_TITLE_H, w->w, w->h - GUI_TITLE_H);
    /* taskbar label */
    int tb_y = (int)fb_height() - GUI_TASKBAR_H / 2 - 4;
    fb_draw_string(6, tb_y, "NEXUS OS  [", 0xA0A0C0, 0x1c1c30);
    int tx = 160;
    for (gui_window_t *it = top; it; it = it->next) {
        fb_draw_string(tx, tb_y, it->title, 0xC8C8E8, 0x1c1c30);
        tx += 8 * (int)strlen(it->title) + 16;
        if (tx > (int)fb_width() - 200) break;
    }
    fb_draw_string((int)fb_width() - 90, tb_y, "]", 0xA0A0C0, 0x1c1c30);
}

void gui_render(void) {
    /* repaint desktop + windows in back-to-front order */
    {
        int h = (int)fb_height();
        int w = (int)fb_width();
        for (int y = 0; y < h; y++) {
            uint32_t c = color_lerp(bg_top, bg_bottom, y, h);
            fb_fill_rect(0, y, w, 1, c);
        }
        fb_fill_rect(0, h - GUI_TASKBAR_H, w, GUI_TASKBAR_H, 0x1c1c30);
        fb_draw_line(0, h - GUI_TASKBAR_H, w, h - GUI_TASKBAR_H, 0x333355);
    }
    /* windows back-to-front */
    gui_window_t *order[GUI_MAX_WINDOWS];
    int n = 0;
    for (gui_window_t *w = top; w; w = w->next) order[n++] = w;
    for (int i = n - 1; i >= 0; i--) gui_redraw(order[i]);
}

void gui_input_mouse(int x, int y, bool left_pressed) {
    mouse_x = x; mouse_y = y;
    if (left_pressed && !left_down) {
        left_down = true;
        /* find topmost window containing point */
        for (gui_window_t *w = top; w; w = w->next) {
            if (x >= w->x && x < w->x + w->w &&
                y >= w->y && y < w->y + w->h) {
                gui_focus(w);
                if (y < w->y + GUI_TITLE_H) {
                    w->dragging = true;
                    w->drag_off_x = x - w->x;
                    w->drag_off_y = y - w->y;
                } else if (w->mouse) {
                    w->mouse(w->ctx, x - w->x, y - (w->y + GUI_TITLE_H), true);
                }
                break;
            }
        }
    } else if (!left_pressed && left_down) {
        left_down = false;
        for (gui_window_t *w = top; w; w = w->next) {
            w->dragging = false;
        }
    }
    if (left_down) {
        for (gui_window_t *w = top; w; w = w->next) {
            if (w->dragging) {
                w->x = x - w->drag_off_x;
                w->y = y - w->drag_off_y;
                if (w->x < 0) w->x = 0;
                if (w->y < 0) w->y = 0;
                if (w->y > (int)fb_height() - GUI_TASKBAR_H - 20)
                    w->y = (int)fb_height() - GUI_TASKBAR_H - 20;
                gui_render();
                break;
            }
        }
    }
}

void gui_input_key(char c) {
    if (focused && focused->key) {
        focused->key(focused->ctx, c);
    }
}

gui_window_t *gui_focused(void) { return focused; }
