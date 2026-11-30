# TEST_RESULTS

Machine: QEMU 11.1, `-m 512M -smp 1`, 1280x800 32bpp framebuffer.
Serial via `-serial file:serial.log`; screen via `screendump` + PNG.

## Verified (final)
1. Limine 12.11.3 boots the ISO.
2. CPUID vendor/features; SSE via CR4.OSFXSR.
3. GDT/TSS loaded; IDT 256 entries; PIC remap; exceptions dump registers.
4. VMM: HHDM; framebuffer mapped; heap mapped (4 KiB pages).
5. PMM bitmap allocator works; heap alloc/reuse works.
6. PIT 250 Hz; PS/2 keyboard + mouse.
7. VFS tarfs initramfs: `/etc/motd`, `/home/readme.txt`, `/usr/hello.txt`,
   `/var/log/boot.log` parsed.
8. GUI: gradient desktop, taskbar, 5 windows; keyboard input reaches Terminal.
9. Host unit tests (`mingw32-make hosttest`): lib/string + lib/printf ALL PASS
   (caught and fixed a real `%d` vararg bug; corrected test expectations).
10. Kernel/task scheduling: task creation works; preemptive switching path
    implemented (quantum handling fixed); not yet stress-validated end-to-end.

## Networking status
- e1000: found via PCI (class 0x0200), MMIO BAR mapped, MAC derived, link UP,
  RX/TX rings programmed, RCTL/TCTL enabled.
- Descriptor addresses fixed via Limine Executable Address physical base;
  TX descriptor write-back confirmed (DD/status observed).
- TX at boot: frames on the wire (verified with QEMU filter-dump pcap).
- TX after interrupts enabled: stalls under QEMU TCG (TDH readback corrupt,
  0 packets on wire). Open item — see TODO.

## Issue history (resolved)
- Limine v12 config file is `limine.conf`.
- Framebuffer address returned in higher half → subtract `hhdm_offset`.
- ISR stubs were not uniformly 16 bytes → IDT offsets mispointed; fixed.
- Duplicate `heap_init()` during boot wiped VFS root allocation.
- PIT unmask timing; interrupt-flag discipline (allocator restores IF).
- `%d`/`%u` vararg width mismatch fixed in lib/printf.
