#include "gdt.h"
#include "cpu.h"
#include "serial.h"
#include "string.h"

typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed)) gdt_entry_t;

typedef struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) gdt_ptr_t;

typedef struct {
    uint32_t reserved1;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved2;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved3;
    uint16_t reserved4;
    uint16_t iomap_base;
} __attribute__((packed)) tss_t;

static gdt_entry_t gdt[7];

/* 16-byte TSS descriptor */
typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
    uint32_t base_upper;
    uint32_t reserved;
} __attribute__((packed)) tss_desc_t;

static tss_t tss;
static tss_desc_t tss_desc;

extern void gdt_flush(uint64_t ptr);
extern void tss_flush(void);

static void gdt_set_entry(int i, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran) {
    gdt[i].limit_low = limit & 0xFFFF;
    gdt[i].base_low = base & 0xFFFF;
    gdt[i].base_mid = (base >> 16) & 0xFF;
    gdt[i].access = access;
    gdt[i].granularity = gran & 0xF0;
    gdt[i].base_high = (base >> 24) & 0xFF;
}

static void tss_desc_set(tss_desc_t *d, uint64_t base, uint32_t limit) {
    d->limit_low = limit & 0xFFFF;
    d->base_low = base & 0xFFFF;
    d->base_mid = (base >> 16) & 0xFF;
    d->access = 0x89; /* present, 64-bit TSS (available) */
    d->granularity = 0x00;
    d->base_high = (base >> 24) & 0xFF;
    d->base_upper = (base >> 32) & 0xFFFFFFFF;
    d->reserved = 0;
}

void gdt_init(void) {
    serial_printf("[gdt] building tables...\n");
    memset(&tss, 0, sizeof(tss));
    tss.iomap_base = sizeof(tss);

    gdt_set_entry(0, 0, 0, 0, 0);
    gdt_set_entry(1, 0, 0, 0x9A, 0xA0); /* kernel code: present, DPL0, exec/read, long */
    gdt_set_entry(2, 0, 0, 0x92, 0xA0); /* kernel data */
    gdt_set_entry(3, 0, 0, 0xFA, 0xA0); /* user code  */
    gdt_set_entry(4, 0, 0, 0xF2, 0xA0); /* user data  */
    gdt_set_entry(5, 0, 0, 0x89, 0x80); /* TSS low (replaced) */
    gdt_set_entry(6, 0, 0, 0, 0);       /* TSS high */

    /* TSS descriptor spans entries 5+6; rebuild as 16-byte descriptor */
    tss_desc_set(&tss_desc, (uint64_t)&tss, sizeof(tss) - 1);

    /* write 16-byte descriptor raw over entries 5/6 */
    uint64_t *desc = (uint64_t *)&gdt[5];
    desc[0] = ((uint64_t)tss_desc.limit_low) |
               ((uint64_t)tss_desc.base_low << 16) |
               ((uint64_t)tss_desc.base_mid << 32) |
               ((uint64_t)tss_desc.access << 40) |
               ((uint64_t)tss_desc.granularity << 48) |
               ((uint64_t)tss_desc.base_high << 56);
    desc[1] = ((uint64_t)tss_desc.base_upper) |
               ((uint64_t)tss_desc.reserved << 32);

    gdt_ptr_t ptr;
    ptr.limit = sizeof(gdt) - 1;
    ptr.base = (uint64_t)gdt;
    serial_printf("[gdt] lgdt limit=%u base=%p\n", ptr.limit, (void *)ptr.base);
    gdt_flush((uint64_t)&ptr);
    serial_printf("[gdt] flush ok, ltr...\n");
    tss_flush();
    serial_printf("[gdt] ltr ok\n");

    serial_printf("[gdt] loaded, tss at %p\n", (void *)&tss);
}

void gdt_load_tss(uint64_t rsp0) {
    tss.rsp0 = rsp0;
}
