#ifndef DRIVERS_MOUSE_H
#define DRIVERS_MOUSE_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    int32_t x, y;        /* absolute position (pixels) */
    int32_t dx, dy;      /* relative delta of last packet */
    bool left, right, middle;
} mouse_state_t;

void mouse_init(void);
void mouse_irq_poll(void);   /* read one packet if available */
mouse_state_t mouse_get_state(void);

#endif
