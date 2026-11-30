#include "mouse.h"
#include "cpu.h"
#include "idt.h"
#include "serial.h"
#include "fb.h"

static mouse_state_t mstate;
static uint8_t mcycle = 0;
static uint8_t mpacket[3];

static void mouse_wait_write(void) {
    int tries = 100000;
    while (tries-- && (inb(0x64) & 0x02)) cpu_pause();
}
static void mouse_wait_read(void) {
    int tries = 100000;
    while (tries-- && !(inb(0x64) & 0x01)) cpu_pause();
}

static void mouse_irq(irq_frame_t *f) {
    (void)f;
    mouse_irq_poll();
}

void mouse_irq_poll(void) {
    while (inb(0x64) & 0x01) {
        uint8_t data = inb(0x60);
        mpacket[mcycle++] = data;
        if (mcycle == 3) {
            mcycle = 0;
            /* standard PS/2 mouse packet */
            int dx = (int)(int8_t)mpacket[1];
            int dy = (int)(int8_t)mpacket[2];
            mstate.left = (mpacket[0] & 1) != 0;
            mstate.right = (mpacket[0] & 2) != 0;
            mstate.middle = (mpacket[0] & 4) != 0;
            mstate.dx = dx;
            mstate.dy = dy;
            mstate.x += dx;
            mstate.y -= dy;
            if (mstate.x < 0) mstate.x = 0;
            if (mstate.y < 0) mstate.y = 0;
            if (mstate.x >= (int32_t)fb_width()) mstate.x = (int32_t)fb_width() - 1;
            if (mstate.y >= (int32_t)fb_height()) mstate.y = (int32_t)fb_height() - 1;
        }
    }
}

void mouse_init(void) {
    /* enable auxiliary device */
    mouse_wait_write();
    outb(0x64, 0xA8);
    mouse_wait_write();
    outb(0x64, 0x20);
    mouse_wait_read();
    uint8_t status = inb(0x60);
    status |= 0x02; /* enable IRQ12 */
    mouse_wait_write();
    outb(0x64, 0x60);
    mouse_wait_write();
    outb(0x60, status);

    /* set defaults & enable streaming */
    mouse_wait_write();
    outb(0x64, 0xD4);
    mouse_wait_write();
    outb(0x60, 0xF6);
    mouse_wait_read();

    mouse_wait_write();
    outb(0x64, 0xD4);
    mouse_wait_write();
    outb(0x60, 0xF4);
    mouse_wait_read();

    mstate.x = (int32_t)fb_width() / 2;
    mstate.y = (int32_t)fb_height() / 2;

    register_irq_handler(12, mouse_irq);
    pic_unmask(12);
    serial_printf("[mouse] PS/2 enabled at %d,%d\n", mstate.x, mstate.y);
}

mouse_state_t mouse_get_state(void) {
    cli();
    mouse_state_t s = mstate;
    sti();
    return s;
}
