#include "desktop.h"
#include "kernel.h"
#include "string.h"
#include "fb.h"
#include "gui.h"
#include "keyboard.h"
#include "mouse.h"
#include "vfs.h"
#include "heap.h"
#include "printf.h"
#include "cpu.h"

extern uint64_t timer_uptime_ms(void);

/* ---------------- terminal window ---------------- */

#define TERM_COLS 96
#define TERM_ROWS 30
#define TERM_BUF (TERM_COLS * TERM_ROWS)

typedef struct {
    char buf[TERM_BUF];
    int cx, cy;
    char line[256];
    int line_len;
    gui_window_t *win;
} term_t;

static void term_draw(void *ctx, int x, int y, int w, int h) {
    (void)w; (void)h;
    term_t *t = ctx;
    fb_fill_rect(x, y, TERM_COLS * 8, TERM_ROWS * 8, 0x0a0a14);
    for (int row = 0; row < TERM_ROWS; row++) {
        for (int col = 0; col < TERM_COLS; col++) {
            char c = t->buf[row * TERM_COLS + col];
            if (c) fb_draw_char(x + col * 8, y + row * 8, c, 0xC8C8D8, 0x0a0a14);
        }
    }
    /* cursor */
    fb_draw_char(x + t->cx * 8, y + t->cy * 8, '_', 0x88FF88, 0x0a0a14);
}

static void term_putc(term_t *t, char c) {
    if (c == '\n') {
        t->cx = 0;
        t->cy++;
    } else if (c == '\r') {
        t->cx = 0;
    } else if (c == '\b') {
        if (t->cx > 0) { t->cx--; t->buf[t->cy * TERM_COLS + t->cx] = 0; }
    } else if (c == '\t') {
        t->cx = (t->cx + 4) & ~3;
    } else {
        if (c >= 0x20) {
            t->buf[t->cy * TERM_COLS + t->cx] = c;
            t->cx++;
            if (t->cx >= TERM_COLS) { t->cx = 0; t->cy++; }
        }
    }
    if (t->cy >= TERM_ROWS) {
        /* scroll */
        for (int row = 0; row < TERM_ROWS - 1; row++)
            memcpy(&t->buf[row * TERM_COLS], &t->buf[(row + 1) * TERM_COLS], TERM_COLS);
        memset(&t->buf[(TERM_ROWS - 1) * TERM_COLS], 0, TERM_COLS);
        t->cy = TERM_ROWS - 1;
    }
    gui_redraw(t->win);
}

static void term_print(term_t *t, const char *s) {
    while (*s) term_putc(t, *s++);
}

static void term_prompt(term_t *t) {
    term_print(t, "nexus:/# ");
}

static void term_exec(term_t *t, const char *cmd) {
    char args[8][64];
    int argc = 0;
    const char *p = cmd;
    while (*p && argc < 8) {
        while (*p == ' ') p++;
        if (!*p) break;
        int n = 0;
        while (*p && *p != ' ' && n < 63) args[argc][n++] = *p++;
        args[argc][n] = 0;
        argc++;
    }
    if (argc == 0) return;

    if (strcmp(args[0], "help") == 0) {
        term_print(t, "commands: help ls cat touch echo rm meminfo sysinfo uptime ps clear stest\n");
    } else if (strcmp(args[0], "ls") == 0) {
        vfs_node_t *dir = (argc > 1) ? vfs_lookup(args[1]) : vfs_get_root();
        if (!dir || !vfs_is_dir(dir)) { term_print(t, "ls: not a dir\n"); return; }
        for (vfs_node_t *c = dir->children; c; c = c->next) {
            term_print(t, c->name);
            term_print(t, (c->flags & VFS_DIR) ? "/  " : "   ");
        }
        term_print(t, "\n");
    } else if (strcmp(args[0], "cat") == 0 && argc > 1) {
        vfs_node_t *node = vfs_lookup(args[1]);
        if (!node || (node->flags & VFS_DIR)) { term_print(t, "cat: no file\n"); return; }
        char buf[256];
        uint64_t off = 0;
        int n;
        while ((n = vfs_read(node, off, buf, sizeof(buf))) > 0) {
            buf[n] = 0;
            term_print(t, buf);
            off += n;
        }
        term_print(t, "\n");
    } else if (strcmp(args[0], "touch") == 0 && argc > 1) {
        char full[VFS_MAX_PATH];
        if (args[1][0] != '/') snprintf(full, sizeof(full), "/tmp/%s", args[1]);
        else strlcpy(full, args[1], sizeof(full));
        if (vfs_create_file(full) == 0) term_print(t, "created\n");
        else term_print(t, "touch failed\n");
    } else if (strcmp(args[0], "echo") == 0) {
        if (argc >= 4 && strcmp(args[argc - 2], ">") == 0) {
            char text[512] = "";
            for (int i = 1; i < argc - 2; i++) {
                strcat(text, args[i]);
                if (i < argc - 3) strcat(text, " ");
            }
            char full[VFS_MAX_PATH];
            if (args[argc - 1][0] != '/') snprintf(full, sizeof(full), "/tmp/%s", args[argc - 1]);
            else strlcpy(full, args[argc - 1], sizeof(full));
            vfs_node_t *node = vfs_lookup(full);
            if (!node) {
                if (vfs_create_file(full) != 0) { term_print(t, "echo: create failed\n"); return; }
                node = vfs_lookup(full);
            }
            if (node) vfs_write(node, 0, text, strlen(text));
        } else {
            for (int i = 1; i < argc; i++) {
                term_print(t, args[i]);
                if (i < argc - 1) term_print(t, " ");
            }
            term_print(t, "\n");
        }
    } else if (strcmp(args[0], "rm") == 0 && argc > 1) {
        vfs_node_t *dir = vfs_get_root();
        const char *name = args[1];
        char buf[VFS_MAX_PATH];
        if (name[0] == '/') {
            strlcpy(buf, name, sizeof(buf));
            char *slash = strrchr(buf, '/');
            if (slash && slash != buf) { *slash = 0; dir = vfs_lookup(buf); name = slash + 1; }
            else name = buf + 1;
        }
        term_print(t, (vfs_unlink(dir, name) == 0) ? "removed\n" : "rm failed\n");
    } else if (strcmp(args[0], "meminfo") == 0) {
        extern uint64_t pmm_total_frames(void);
        extern uint64_t pmm_used_frames(void);
        uint64_t total = pmm_total_frames() * 4 / 1024;
        uint64_t used = pmm_used_frames() * 4 / 1024;
        char tmp[128];
        snprintf(tmp, sizeof(tmp), "mem: %llu MiB total, %llu used\n", total, used);
        term_print(t, tmp);
    } else if (strcmp(args[0], "sysinfo") == 0) {
        char tmp[192];
        snprintf(tmp, sizeof(tmp), "NEXUS OS %s | %s | %llux%llu | %llu ms uptime\n",
                 NEXUS_VERSION_STR, cpu_feat.vendor, fb_width(), fb_height(),
                 timer_uptime_ms());
        term_print(t, tmp);
    } else if (strcmp(args[0], "uptime") == 0) {
        char tmp[64];
        snprintf(tmp, sizeof(tmp), "uptime: %llu ms\n", timer_uptime_ms());
        term_print(t, tmp);
    } else if (strcmp(args[0], "clear") == 0) {
        memset(t->buf, 0, sizeof(t->buf));
        t->cx = t->cy = 0;
        gui_redraw(t->win);
    } else if (strcmp(args[0], "stest") == 0) {
        uint64_t a;
        __asm__ volatile ("mov $4, %%rax\nint $0x80\nmov %%rax, %0\n"
                          : "=r"(a) : : "rax", "rcx", "r11", "memory");
        char tmp[64];
        snprintf(tmp, sizeof(tmp), "syscall getpid=%llu\n", a);
        term_print(t, tmp);
    } else {
        term_print(t, "unknown command (help)\n");
    }
}

static void term_key(void *ctx, char c) {
    term_t *t = ctx;
    if (c == '\n') {
        t->line[t->line_len] = 0;
        term_putc(t, '\n');
        term_exec(t, t->line);
        t->line_len = 0;
        term_prompt(t);
    } else if (c == '\b') {
        if (t->line_len > 0) {
            t->line_len--;
            term_putc(t, '\b');
        }
    } else if (c >= 0x20 && t->line_len < 255) {
        t->line[t->line_len++] = c;
        term_putc(t, c);
    }
}

/* ---------------- sysinfo window ---------------- */

typedef struct {
    gui_window_t *win;
    uint64_t last_ms;
} info_t;

static void info_draw(void *ctx, int x, int y, int w, int h) {
    (void)w; (void)h;
    info_t *inf = ctx;
    fb_fill_rect(x, y, 300, 120, 0x101018);
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "NEXUS OS %s", NEXUS_VERSION_STR);
    fb_draw_string(x + 8, y + 8, tmp, 0xE0E0F0, 0x101018);
    snprintf(tmp, sizeof(tmp), "CPU: %s", cpu_feat.vendor);
    fb_draw_string(x + 8, y + 24, tmp, 0xB0B0C8, 0x101018);
    extern uint64_t pmm_total_frames(void);
    extern uint64_t pmm_used_frames(void);
    snprintf(tmp, sizeof(tmp), "RAM: %llu MiB (%llu%% used)",
             pmm_total_frames() * 4 / 1024,
             pmm_total_frames() ? pmm_used_frames() * 100 / pmm_total_frames() : 0);
    fb_draw_string(x + 8, y + 40, tmp, 0xB0B0C8, 0x101018);
    snprintf(tmp, sizeof(tmp), "Video: %llux%llu %u bpp", fb_width(), fb_height(), 32);
    fb_draw_string(x + 8, y + 56, tmp, 0xB0B0C8, 0x101018);
    snprintf(tmp, sizeof(tmp), "Uptime: %llu ms", timer_uptime_ms());
    fb_draw_string(x + 8, y + 72, tmp, 0xB0B0C8, 0x101018);
    snprintf(tmp, sizeof(tmp), "Kernel: higher-half x86_64");
    fb_draw_string(x + 8, y + 88, tmp, 0x8080A0, 0x101018);
}

/* ---------------- file manager window ---------------- */

typedef struct {
    gui_window_t *win;
} fm_t;

static void fm_draw(void *ctx, int x, int y, int w, int h) {
    (void)ctx; (void)w; (void)h;
    fb_fill_rect(x, y, 340, 220, 0x101018);
    fb_draw_string(x + 8, y + 8, "Filesystem (/):", 0xCCCCE0, 0x101018);
    vfs_node_t *root = vfs_get_root();
    int yy = 26;
    for (vfs_node_t *c = root->children; c && yy < 210; c = c->next, yy += 12) {
        fb_draw_string(x + 8, y + yy, c->name, 0xA0A0C0, 0x101018);
        if (c->flags & VFS_DIR) fb_draw_string(x + 8 + 8 * (int)strlen(c->name) + 4, y + yy, "/", 0x55DD55, 0x101018);
    }
}

/* ---------------- desktop main ---------------- */

static void draw_cursor(void) {
    mouse_state_t m = mouse_get_state();
    fb_fill_rect(m.x, m.y, 1, 9, 0xFFFFFF);
    fb_fill_rect(m.x, m.y, 7, 1, 0xFFFFFF);
    fb_draw_line(m.x + 1, m.y + 1, m.x + 5, m.y + 5, 0xFFFFFF);
}

static term_t g_term;
static info_t g_info;
static fm_t g_fm;

void desktop_init(void) {
    gui_init();

    memset(&g_term, 0, sizeof(g_term));
    memset(&g_info, 0, sizeof(g_info));
    memset(&g_fm, 0, sizeof(g_fm));

    /* create non-input windows first; Terminal last so it gets focus */
    g_info.win = gui_window_create("System Info", 400, 90, 300, 120 + GUI_TITLE_H,
                                   &g_info, info_draw, NULL, NULL);
    g_fm.win = gui_window_create("File Manager", 120, 360, 340, 220 + GUI_TITLE_H,
                                 &g_fm, fm_draw, NULL, NULL);
    g_term.win = gui_window_create("Terminal", 60, 40, TERM_COLS * 8, TERM_ROWS * 8 + GUI_TITLE_H,
                                   &g_term, term_draw, term_key, NULL);

    term_prompt(&g_term);

    for (;;) {
        /* input */
        key_event_t ev;
        while (keyboard_pop_event(&ev)) {
            if (ev.pressed && ev.ascii) gui_input_key(ev.ascii);
        }
        mouse_state_t m = mouse_get_state();
        static bool prev_left = false;
        if (m.left != prev_left) {
            gui_input_mouse(m.x, m.y, m.left);
            prev_left = m.left;
        }
        draw_cursor();
        cpu_pause();
    }
}
