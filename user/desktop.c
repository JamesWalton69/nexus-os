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
#include "net.h"
#include "serial.h"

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

/* ---------------- sysinfo window ---------------- */

typedef struct {
    gui_window_t *win;
    uint64_t last_ms;
} info_t;

typedef struct {
    gui_window_t *win;
} fm_t;

typedef struct {
    gui_window_t *win;
} set_t;

typedef struct {
    char buf[8192];
    int len;
    int dirty;
    gui_window_t *win;
} ed_t;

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

static term_t g_term;
static info_t g_info;
static fm_t g_fm;
static set_t g_set;
static ed_t g_ed;

static void term_print_emit(const char *line) {
    term_print(&g_term, line);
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
        term_print(t, "commands: help ls cat touch echo rm meminfo sysinfo uptime ps clear stest runuser\n");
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
    } else if (strcmp(args[0], "runuser") == 0) {
        extern uint64_t task_create_user(const char *name, size_t stack_size);
        uint64_t id = task_create_user("user-demo", 16384);
        char tmp[64];
        snprintf(tmp, sizeof(tmp), "created user task #%llu\n", id);
        term_print(t, tmp);
    } else if (strcmp(args[0], "ps") == 0) {
        extern void scheduler_list(void (*emit)(const char *line));
        scheduler_list(term_print_emit);
    } else if (strcmp(args[0], "settings") == 0) {
        gui_render();
    } else if (strcmp(args[0], "edit") == 0) {
        gui_render();
    } else if (strcmp(args[0], "saveedit") == 0 && argc > 1) {
        char full[VFS_MAX_PATH];
        if (args[1][0] != '/') snprintf(full, sizeof(full), "/tmp/%s", args[1]);
        else strlcpy(full, args[1], sizeof(full));
        vfs_node_t *node = vfs_lookup(full);
        if (!node) {
            if (vfs_create_file(full) != 0) { term_print(t, "saveedit: create failed\n"); return; }
            node = vfs_lookup(full);
        }
        if (node) {
            vfs_write(node, 0, g_ed.buf, g_ed.len);
            g_ed.dirty = 0;
            gui_redraw(g_ed.win);
            term_print(t, "saved\n");
        }
    } else if (strcmp(args[0], "loadedit") == 0 && argc > 1) {
        vfs_node_t *node = vfs_lookup(args[1]);
        if (!node) { term_print(t, "loadedit: no file\n"); return; }
        g_ed.len = vfs_read(node, 0, g_ed.buf, sizeof(g_ed.buf) - 1);
        if (g_ed.len < 0) g_ed.len = 0;
        g_ed.buf[g_ed.len] = 0;
        g_ed.dirty = 0;
        gui_redraw(g_ed.win);
        term_print(t, "loaded\n");
    } else if (strcmp(args[0], "netstat") == 0) {
        extern void net_poll(void);
        extern netif_t *net_get_if(void);
        net_poll();
        netif_t *n = net_get_if();
        if (!n || (n->rx_total == 0 && n->tx_total == 0 && n->mac[0] == 0)) {
            term_print(t, "net: not initialized\n");
        } else {
            char tmp[192];
            snprintf(tmp, sizeof(tmp),
                     "net: %02x:%02x:%02x:%02x:%02x:%02x rx=%llu tx=%llu arp=%llu icmp=%llu\n",
                     n->mac[0], n->mac[1], n->mac[2], n->mac[3],
                     n->mac[4], n->mac[5], n->rx_total, n->tx_total,
                     n->rx_arp, n->rx_icmp);
            term_print(t, tmp);
            serial_printf("%s", tmp);
        }
    } else if (strcmp(args[0], "ping") == 0) {
        extern bool net_icmp_echo(uint32_t dst_ip);
        extern netif_t *net_get_if(void);
        netif_t *n = net_get_if();
        uint64_t before = n ? n->rx_icmp : 0;
        net_icmp_echo(0x0A000202); /* 10.0.2.2 */
        for (int i = 0; i < 5000; i++) {
            extern void net_poll(void);
            net_poll();
            if (n && n->rx_icmp > before) break;
            cpu_pause();
        }
        if (n && n->rx_icmp > before) {
            term_print(t, "ping: reply received\n");
            serial_printf("[net] ping reply received\n");
        } else {
            term_print(t, "ping: no reply\n");
            serial_printf("[net] ping no reply (rx=%llu)\n", n ? n->rx_icmp : 0);
        }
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

static void info_draw(void *ctx, int x, int y, int w, int h) {
    (void)w; (void)h;
    (void)ctx;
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

/* ---------------- settings window ---------------- */

static const uint32_t palette[8] = {
    0x0d1220, 0x1a2a52, 0x243b55, 0x3d2c3e,
    0x4a3f35, 0x203a2e, 0x3a2020, 0x2a2a2a,
};

static void set_draw(void *ctx, int x, int y, int w, int h) {
    (void)ctx; (void)w; (void)h;
    fb_fill_rect(x, y, 340, 150, 0x101018);
    fb_draw_string(x + 8, y + 8, "Wallpaper palette (click)", 0xCCCCE0, 0x101018);
    for (int i = 0; i < 8; i++) {
        int sx = x + 8 + (i % 4) * 80;
        int sy = y + 28 + (i / 4) * 48;
        fb_fill_rect(sx, sy, 68, 36, palette[i]);
        fb_draw_rect(sx, sy, 68, 36, 0x555577);
    }
}

static void set_mouse(void *ctx, int x, int y, bool left) {
    (void)ctx;
    if (!left) return;
    for (int i = 0; i < 8; i++) {
        int sx = 8 + (i % 4) * 80;
        int sy = 28 + (i / 4) * 48;
        if (x >= sx && x < sx + 68 && y >= sy && y < sy + 36) {
            uint32_t base = palette[i];
            /* choose a complementary bottom tone */
            uint32_t r = (base >> 16) & 0xFF, g = (base >> 8) & 0xFF, b = base & 0xFF;
            uint32_t bottom = ((r + 56 > 255 ? 255 : r + 56) << 16) |
                              ((g + 56 > 255 ? 255 : g + 56) << 8) |
                              (b + 56 > 255 ? 255 : b + 56);
            extern void gui_set_wallpaper(uint32_t top, uint32_t bottom);
            gui_set_wallpaper(base, bottom);
            return;
        }
    }
}

/* ---------------- editor window ---------------- */

static void ed_draw(void *ctx, int x, int y, int w, int h) {
    (void)w; (void)h;
    ed_t *e = ctx;
    fb_fill_rect(x, y, 480, 320, 0x0a0a14);
    /* draw first 20 lines */
    int line = 0, col = 0;
    char linebuf[64];
    int li = 0;
    for (int i = 0; i < e->len && line < 20; i++) {
        char c = e->buf[i];
        if (c == '\n') {
            linebuf[li] = 0;
            fb_draw_string(x + 6, y + 6 + line * 16, linebuf, 0xC8C8D8, 0x0a0a14);
            line++;
            li = 0;
            col = 0;
        } else if (li < 63) {
            linebuf[li++] = c;
        }
    }
    if (li > 0) {
        linebuf[li] = 0;
        fb_draw_string(x + 6, y + 6 + line * 16, linebuf, 0xC8C8D8, 0x0a0a14);
    }
    fb_draw_string(x + 6, y + 300, e->dirty ? "modified" : "saved", 0x666688, 0x0a0a14);
}

static void ed_key(void *ctx, char c) {
    ed_t *e = ctx;
    if (c == '\b') {
        if (e->len > 0) { e->len--; e->dirty = 1; }
    } else if (c >= 0x20 || c == '\n') {
        if (e->len < (int)sizeof(e->buf) - 1) {
            e->buf[e->len++] = c;
            e->dirty = 1;
        }
    }
    gui_redraw(e->win);
}

/* ---------------- desktop main ---------------- */

static void draw_cursor(void) {
    mouse_state_t m = mouse_get_state();
    fb_fill_rect(m.x, m.y, 1, 9, 0xFFFFFF);
    fb_fill_rect(m.x, m.y, 7, 1, 0xFFFFFF);
    fb_draw_line(m.x + 1, m.y + 1, m.x + 5, m.y + 5, 0xFFFFFF);
}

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
    g_set.win = gui_window_create("Settings", 520, 320, 340, 150 + GUI_TITLE_H,
                                  &g_set, set_draw, NULL, set_mouse);
    g_ed.win = gui_window_create("Editor", 690, 60, 480, 320 + GUI_TITLE_H,
                                 &g_ed, ed_draw, ed_key, NULL);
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
        /* poll NIC occasionally */
        extern void net_poll(void);
        net_poll();
        /* yield once per second to exercise the scheduler */
        static uint64_t last_yield = 0;
        uint64_t now = timer_uptime_ms();
        if (now - last_yield >= 1000) {
            last_yield = now;
            extern void task_yield(void);
            task_yield();
        }
        cpu_pause();
    }
}
