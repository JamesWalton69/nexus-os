# NEXUS OS — "NEXUS OS" (0.4.x)

A real, independently developed, 64-bit x86 operating system built from scratch:

- **Architecture**: x86_64
- **Language**: C11 (clang) + x86-64 assembly (NASM)
- **Bootloader**: Limine 12.11.3 (BIOS + UEFI)
- **Toolchain**: clang 23 (`x86_64-none-elf`), lld, nasm, GNU make (mingw32-make)
- **Emulator**: QEMU 11.1

## Status: Phase 3–4 (bootable kernel + core OS)

Progress:

| Area | Status |
|---|---|
| Limine boot handoff | ✅ boots to kernel entry |
| GDT / TSS / IDT | ✅ |
| CPU init (SSE, CPUID) | ✅ |
| Physical memory manager (bitmap) | ✅ |
| Virtual memory (4-level paging) | ✅ |
| Kernel heap allocator | ✅ |
| PIT timer (250 Hz) | ✅ |
| PS/2 keyboard | ✅ |
| PS/2 mouse | ✅ |
| Serial console (COM1) | ✅ |
| Framebuffer console | ✅ |
| Scheduler + task creation | ⚠️ implemented, stress-test pending |
| Syscall interface (int 0x80) | ✅ |
| Ring-3 user tasks | ⚠️ implemented (`runuser`), not yet validated |
| VFS + tarfs initramfs | ✅ |
| tmpfs | ✅ |
| GUI / window manager | ✅ |
| Applications (terminal, sysinfo, file manager, settings, editor) | ✅ |
| Networking (e1000) | ⚠️ experimental; init+l link up, TX pending |

## Building

```
mingw32-make all      # build/ NEXUS.ELF
mingw32-make iso      # nexus.iso (BIOS+UEFI bootable)
mingw32-make qemu     # run in QEMU (headless, serial to stdout)
```

Requires the ucrt64 toolchain (clang, lld, nasm, mingw32-make, qemu) and xorriso.

## Layout

```
boot/       linker script, Limine config, limine.h, requests
kernel/     entry, cpu, gdt, idt, interrupts, scheduler
mm/         pmm, vmm, heap
drivers/    serial, framebuffer, pit, keyboard, mouse
fs/         vfs, initramfs (tar), tmpfs
lib/        string, printf
user/       syscalls, shell
docs/       architecture + protocol notes
tools/      mktar.py (initramfs builder), test_heap.c
```
