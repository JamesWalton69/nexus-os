#include "shell.h"
#include "kernel.h"
#include "string.h"
#include "serial.h"
#include "fb.h"
#include "vfs.h"
#include "heap.h"
#include "sched.h"
#include "keyboard.h"
#include "syscall.h"
#include "printf.h"
#include "cpu.h"

extern uint64_t timer_uptime_ms(void);

#define LINE_MAX 256

static char line[LINE_MAX];
static int line_len = 0;

static void putstr(const char *s) {
    fbcon_print(s);
    serial_puts(s);
}

static void print_prompt(void) {
    extern int fbcon_ready;
    if (fbcon_ready) {
        fbcon_set_color(0x66DD66, 0x101018);
        fbcon_print("nexus:/# ");
        fbcon_set_color(0xE0E0E0, 0x101018);
    }
    serial_puts("nexus:/# ");
}

static void cmd_help(void) {
    putstr("NEXUS OS shell commands:\n"
           "  help            - this help\n"
           "  ls [path]      - list directory\n"
           "  cat <file>     - print file\n"
           "  touch <file>   - create empty file in /tmp\n"
           "  echo <text> > <file> - write to file\n"
           "  rm <file>      - delete file\n"
           "  meminfo        - memory usage\n"
           "  sysinfo        - system information\n"
           "  uptime         - system uptime\n"
           "  ps             - list tasks\n"
           "  stest          - exercise syscall interface\n"
           "  clear          - clear screen\n");
}

static void cmd_ls(const char *path) {
    vfs_node_t *dir = (path && *path) ? vfs_lookup(path) : vfs_get_root();
    if (!dir || !vfs_is_dir(dir)) {
        putstr("ls: not a directory\n");
        return;
    }
    fbcon_printf("%-24s %10s  %s\n", "name", "size", "type");
    for (vfs_node_t *c = dir->children; c; c = c->next) {
        fbcon_printf("%-24s %10llu  %s\n",
                     c->name, c->size,
                     (c->flags & VFS_DIR) ? "DIR" : "FILE");
    }
}

static void cmd_cat(const char *path) {
    vfs_node_t *node = vfs_lookup(path);
    if (!node || (node->flags & VFS_DIR)) {
        putstr("cat: no such file\n");
        return;
    }
    char buf[256];
    uint64_t off = 0;
    int n;
    while ((n = vfs_read(node, off, buf, sizeof(buf))) > 0) {
        fbcon_print(buf);
        off += n;
    }
    putstr("\n");
}

static void cmd_touch(const char *path) {
    char full[VFS_MAX_PATH];
    if (path[0] != '/') snprintf(full, sizeof(full), "/tmp/%s", path);
    else strlcpy(full, path, sizeof(full));
    if (vfs_create_file(full) != 0) {
        putstr("touch: failed\n");
    } else {
        fbcon_printf("created %s\n", full);
    }
}

static void cmd_echo(const char *text, const char *path) {
    char full[VFS_MAX_PATH];
    if (path[0] != '/') snprintf(full, sizeof(full), "/tmp/%s", path);
    else strlcpy(full, path, sizeof(full));
    vfs_node_t *node = vfs_lookup(full);
    if (!node) {
        if (vfs_create_file(full) != 0) {
            putstr("echo: cannot create file\n");
            return;
        }
        node = vfs_lookup(full);
    }
    if (!node) { putstr("echo: failed\n"); return; }
    vfs_write(node, 0, text, strlen(text));
    fbcon_printf("wrote %llu bytes to %s\n", (uint64_t)strlen(text), full);
}

static void cmd_rm(const char *path) {
    if (!path || !*path) { putstr("rm: usage rm <file>\n"); return; }
    vfs_node_t *dir = vfs_get_root();
    const char *name = path;
    if (path[0] == '/') {
        char buf[VFS_MAX_PATH];
        strlcpy(buf, path, sizeof(buf));
        char *slash = strrchr(buf, '/');
        if (slash && slash != buf) {
            *slash = 0;
            dir = vfs_lookup(buf);
            name = slash + 1;
        } else {
            name = buf + 1;
        }
        if (!dir) { putstr("rm: bad path\n"); return; }
    }
    if (vfs_unlink(dir, name) != 0) {
        putstr("rm: failed (read-only?)\n");
    } else {
        fbcon_printf("removed %s\n", name);
    }
}

static void cmd_meminfo(void) {
    extern uint64_t pmm_total_frames(void);
    extern uint64_t pmm_used_frames(void);
    uint64_t total = pmm_total_frames() * 4 / 1024; /* MiB */
    uint64_t used = pmm_used_frames() * 4 / 1024;
    uint64_t hused, hfree, hovh;
    heap_stats(&hused, &hfree, &hovh);
    fbcon_printf("Physical: %llu MiB total, %llu MiB used, %llu MiB free\n",
                 total, used, total - used);
    fbcon_printf("Heap:    %llu KiB used, %llu KiB free, %llu KiB overhead\n",
                 hused / 1024, hfree / 1024, hovh / 1024);
}

static void cmd_sysinfo(void) {
    fbcon_printf("NEXUS OS %s\n", NEXUS_VERSION_STR);
    fbcon_printf("CPU vendor: %s\n", cpu_feat.vendor);
    fbcon_printf("Frame: %llux%llu\n", fb_width(), fb_height());
    fbcon_printf("Tasks: %llu\n", task_current()->id + 1);
    fbcon_printf("Syscall interface: int 0x80\n");
}

static void cmd_ps(void) {
    extern void scheduler_dump(void);
    scheduler_dump();
}

static void cmd_stest(void) {
    /* exercise the real syscall path through the IDT gate */
    uint64_t a, b, c, d;
    __asm__ volatile (
        "mov $4, %%rax\n"       /* SYS_GETPID */
        "int $0x80\n"
        "mov %%rax, %0\n"
        : "=r"(a) : : "rax", "rcx", "r11", "memory");
    __asm__ volatile (
        "mov $2, %%rax\n"       /* SYS_GET_TICKS */
        "int $0x80\n"
        "mov %%rax, %0\n"
        : "=r"(b) : : "rax", "rcx", "r11", "memory");
    __asm__ volatile (
        "mov $0, %%rax\n"       /* SYS_YIELD */
        "int $0x80\n"
        "mov %%rax, %0\n"
        : "=r"(c) : : "rax", "rcx", "r11", "memory");
    __asm__ volatile (
        "mov $9, %%rax\n"       /* SYS_RAND */
        "int $0x80\n"
        "mov %%rax, %0\n"
        : "=r"(d) : : "rax", "rcx", "r11", "memory");
    fbcon_printf("getpid=%llu ticks=%llu yield=%llu rand=%llu\n", a, b, c, d);
    putstr("syscall interface OK\n");
}

static void execute_line(void) {
    char *args[8];
    int argc = 0;
    char *p = line;

    /* tokenize */
    while (*p && argc < 8) {
        while (*p == ' ') p++;
        if (!*p) break;
        args[argc++] = p;
        while (*p && *p != ' ') p++;
        if (*p) { *p = 0; p++; }
    }
    if (argc == 0) return;

    if (strcmp(args[0], "help") == 0) cmd_help();
    else if (strcmp(args[0], "ls") == 0) cmd_ls(argc > 1 ? args[1] : NULL);
    else if (strcmp(args[0], "cat") == 0) cmd_cat(argc > 1 ? args[1] : "/etc/motd");
    else if (strcmp(args[0], "touch") == 0) cmd_touch(argc > 1 ? args[1] : "a");
    else if (strcmp(args[0], "rm") == 0) cmd_rm(argc > 1 ? args[1] : NULL);
    else if (strcmp(args[0], "meminfo") == 0) cmd_meminfo();
    else if (strcmp(args[0], "sysinfo") == 0) cmd_sysinfo();
    else if (strcmp(args[0], "uptime") == 0)
        fbcon_printf("uptime: %llu ms\n", timer_uptime_ms());
    else if (strcmp(args[0], "ps") == 0) cmd_ps();
    else if (strcmp(args[0], "stest") == 0) cmd_stest();
    else if (strcmp(args[0], "clear") == 0) fbcon_clear();
    else if (strcmp(args[0], "echo") == 0) {
        /* echo text > file  (or plain echo) */
        if (argc >= 4 && strcmp(args[argc - 2], ">") == 0) {
            char text[512] = "";
            for (int i = 1; i < argc - 2; i++) {
                strcat(text, args[i]);
                if (i < argc - 3) strcat(text, " ");
            }
            cmd_echo(text, args[argc - 1]);
        } else {
            for (int i = 1; i < argc; i++) {
                fbcon_print(args[i]);
                if (i < argc - 1) fbcon_print(" ");
            }
            fbcon_print("\n");
        }
    }
    else {
        fbcon_printf("unknown command: %s (try 'help')\n", args[0]);
    }
}

static void handle_key(char c) {
    if (c == '\n') {
        fbcon_print("\n");
        serial_puts("\n");
        line[line_len] = 0;
        execute_line();
        line_len = 0;
        print_prompt();
        return;
    }
    if (c == '\b') {
        if (line_len > 0) {
            line_len--;
            fbcon_putc('\b');
            int cx, cy;
            fbcon_get_cursor(&cx, &cy);
            fb_draw_char(cx * 8, cy * 8, ' ', 0, 0);
        }
        return;
    }
    if (line_len < LINE_MAX - 1) {
        line[line_len++] = c;
        fbcon_putc(c);
    }
}

static void shell_task(void *arg) {
    (void)arg;
    print_prompt();
    for (;;) {
        key_event_t ev;
        if (keyboard_pop_event(&ev)) {
            if (ev.pressed && ev.ascii) handle_key(ev.ascii);
        } else {
            __asm__ volatile ("hlt");
        }
    }
}

void shell_init(void) {
    task_create("shell", shell_task, NULL, 0x8000);
}
