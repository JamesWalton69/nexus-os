#include "keyboard.h"
#include "cpu.h"
#include "idt.h"
#include "serial.h"

#define KEYBUF_SIZE 256

/* PS/2 scancode set 1, US layout - 128 entries each */
static const char keymap_normal[128] = {
    /* 0 */ 0, 0, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b', '\t',
    /* 16 */ 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n', 0, 'a', 's',
    /* 32 */ 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\', 'z', 'x', 'c', 'v',
    /* 48 */ 'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' ', 0, 0, 0, 0, 0, 0,
    /* 64 */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 80 */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 96 */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 112 */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static const char keymap_shift[128] = {
    /* 0 */ 0, 0, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b', '\t',
    /* 16 */ 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n', 0, 'A', 'S',
    /* 32 */ 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0, '|', 'Z', 'X', 'C', 'V',
    /* 48 */ 'B', 'N', 'M', '<', '>', '?', 0, '*', 0, ' ', 0, 0, 0, 0, 0, 0,
    /* 64 */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 80 */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 96 */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 112 */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static key_event_t keybuf[KEYBUF_SIZE];
static volatile int keybuf_head = 0, keybuf_tail = 0;

static bool shift = false, ctrl = false, alt = false, caps = false;

static void keyboard_push(key_event_t ev) {
    int next = (keybuf_head + 1) % KEYBUF_SIZE;
    if (next == keybuf_tail) return; /* full */
    keybuf[keybuf_head] = ev;
    keybuf_head = next;
}

static void keyboard_irq(irq_frame_t *f) {
    (void)f;
    uint8_t sc = inb(0x60);
    bool pressed = !(sc & 0x80);
    sc &= 0x7F;

    if (sc == 0x2A || sc == 0x36) { shift = pressed; return; }
    if (sc == 0x1D) { ctrl = pressed; return; }
    if (sc == 0x38) { alt = pressed; return; }
    if (sc == 0x3A && pressed) { caps = !caps; return; }

    key_event_t ev;
    ev.scancode = sc;
    ev.pressed = pressed;
    ev.shift = shift;
    ev.ctrl = ctrl;
    ev.alt = alt;
    ev.caps = caps;

    char c = 0;
    if (sc < 128) {
        if (shift ^ caps) c = keymap_shift[sc];
        else c = keymap_normal[sc];
        if (ctrl && c >= 'a' && c <= 'z') c = c - 'a' + 1;
    }
    ev.ascii = c;
    keyboard_push(ev);
}

void keyboard_init(void) {
    /* flush any pending data */
    while (inb(0x64) & 0x01) inb(0x60);
    register_irq_handler(1, keyboard_irq);
    pic_unmask(1);
    serial_printf("[keyboard] PS/2 enabled\n");
}

bool keyboard_pop_event(key_event_t *ev) {
    cli();
    if (keybuf_tail == keybuf_head) { sti(); return false; }
    *ev = keybuf[keybuf_tail];
    keybuf_tail = (keybuf_tail + 1) % KEYBUF_SIZE;
    sti();
    return true;
}

bool keyboard_haskey(void) {
    return keybuf_tail != keybuf_head;
}

char keyboard_getch(void) {
    key_event_t ev;
    for (;;) {
        if (keyboard_pop_event(&ev)) {
            if (ev.pressed && ev.ascii) return ev.ascii;
            if (ev.pressed && (ev.scancode == 0x1C)) return '\n';
        } else {
            __asm__ volatile ("hlt");
        }
    }
}

void keyboard_flush(void) {
    cli();
    keybuf_tail = keybuf_head;
    sti();
}
