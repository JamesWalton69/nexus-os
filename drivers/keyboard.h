#ifndef DRIVERS_KEYBOARD_H
#define DRIVERS_KEYBOARD_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint8_t scancode;
    char ascii;          /* 0 if no text char */
    bool pressed;
    bool shift;
    bool ctrl;
    bool alt;
    bool caps;
} key_event_t;

void keyboard_init(void);
bool keyboard_pop_event(key_event_t *ev);
char keyboard_getch(void);           /* blocking read of next text char */
bool keyboard_haskey(void);
void keyboard_flush(void);

#endif
