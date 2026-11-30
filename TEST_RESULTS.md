# TEST_RESULTS

Machine: QEMU 11.1, `-m 512M -smp 1`, 1280x800 32bpp framebuffer.
Serial log via `-serial file:serial.log`; screen checks via `screendump` + PNG conversion.

## Verified (final)
1. Limine 12.11.3 boots the ISO → kernel banner on serial.
2. CPUID vendor/features; SSE enabled via CR4.OSFXSR.
3. GDT/TSS loaded (lgdt/ltr OK).
4. VMM: HHDM offset; explicit framebuffer mapping at MMIO_VMA_BASE;
   heap mapping at HEAP_VMA_BASE (4 KiB pages; intermediate entries present).
5. PMM bitmap allocator works (alloc/free accounting sane).
6. Heap kmalloc/kfree alloc/reuse works (smoke test passes).
7. IDT/PIC/PIT: 250 Hz ticks; exception/IRQ paths functional.
8. PS/2 keyboard and mouse enabled.
9. VFS: tarfs initramfs modules — 4 files parsed from /initrd.tar.
10. GUI: gradient desktop, taskbar, Terminal/System Info/File Manager windows render.
11. Keyboard input reaches focused terminal: `help` echoed + output displayed.

## Issue history (resolved)
- Limine config filename is `limine.conf` (v12), not `limine.cfg`.
- Framebuffer address returned higher-half → subtract `hhdm_offset` before mapping.
- ISR stubs were not padded to a uniform 16 bytes → IDT offsets pointed into the
  middle of stubs, causing cascading misdelivered faults. Root cause fixed in
  kernel/isr.S (explicit `times 16-... nop` padding).
- Duplicate `heap_init()` call during boot wiped earlier heap allocations (VFS root).
- PIT IRQ0 unmask happened before the system was ready → moved to `timer_start()`
  after boot, and interrupt flag discipline tightened (allocator restores IF).

## Not yet exercised
- Preemptive multi-task scheduling (implemented, not stress-tested: task creation
  was observed to fault under the earlier broken stub/timer conditions; platform
  is untested beyond boot when enabled).
- Ring-3 user tasks (GDT user segments + DPL3 syscall gate are in place).
- UEFI boot path (config/ISO prepared; only BIOS used in tests).
