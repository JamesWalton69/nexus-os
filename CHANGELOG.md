# CHANGELOG

## 0.4.0
- Boot via Limine 12.11.3 (BIOS CD; `limine.conf`).
- GDT (kernel/user/TSS), IDT (256), PIC remap, exceptions with register dump.
- PMM bitmap allocator; VMM 4-level paging; kmalloc/kfree heap.
- Framebuffer + text console; serial console.
- PIT 250 Hz; PS/2 keyboard & mouse drivers.
- Kernel task scheduler (preemptive round-robin; boot-path integration pending stress test).
- Syscall interface via `int 0x80`.
- VFS + tarfs initramfs + in-memory tmpfs files.
- Graphical desktop (window manager, movable windows, taskbar, gradient background,
  cursor) with Terminal, System Info, File Manager windows; terminal shell commands.
