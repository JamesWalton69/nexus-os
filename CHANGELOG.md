# CHANGELOG

## 0.4.0
- Boot via Limine 12.11.3 (BIOS CD; `limine.conf`).
- GDT (kernel/user/TSS), IDT (256), PIC remap, exceptions with register dump.
- PMM bitmap allocator; VMM 4-level paging; kmalloc/kfree heap.
- Framebuffer + text console; serial console; PIT 250 Hz; PS/2 input.
- Kernel scheduler with task creation (static stacks) + context switch.
- Syscall interface via `int 0x80` (gate DPL3).
- VFS + tarfs initramfs + in-memory tmpfs files.
- Graphical desktop: window manager, movable windows, taskbar, gradient
  wallpaper, Terminal / System Info / File Manager / Settings / Editor windows;
  terminal commands incl. `runuser` (user-mode task) and `netstat`/`ping`.
- User-mode task support (ring 3) implemented via `task_create_user` and
  TSS RSP0 handoff; user demo binary embedded (`user/prog.asm`).
- Host-side unit tests for lib (string/printf) — all pass.
- Experimental e1000 NIC driver (init/link; TX not yet proven).
