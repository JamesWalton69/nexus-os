#include "timer.h"
#include "cpu.h"
#include "idt.h"
#include "string.h"
#include "serial.h"

#define PIT_CH0 0x40
#define PIT_CMD 0x43

static volatile uint64_t ticks = 0;
static uint64_t freq_hz = 250;

static void pit_irq_handler(irq_frame_t *f) {
    (void)f;
    ticks++;
    extern void scheduler_tick(void);
    scheduler_tick();
}

void pit_init(uint32_t freq) {
    freq_hz = freq;
    uint16_t divisor = (uint16_t)(1193182 / freq);
    outb(PIT_CMD, 0x36);
    outb(PIT_CH0, divisor & 0xFF);
    outb(PIT_CH0, (divisor >> 8) & 0xFF);
    register_irq_handler(0, pit_irq_handler);
    /* IRQ0 stays masked until timer_start() */
    serial_printf("[pit] PIT at %u Hz (divisor=%u)\n", freq, divisor);
}

void timer_start(void) {
    pic_unmask(0);
}

uint64_t timer_ticks(void) { return ticks; }
uint64_t timer_uptime_ms(void) { return ticks * 1000 / freq_hz; }

void timer_sleep_ms(uint64_t ms) {
    uint64_t target = timer_uptime_ms() + ms;
    while (timer_uptime_ms() < target) {
        __asm__ volatile ("hlt");
    }
}
