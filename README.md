# NEXUS OS

**The 0.4.x kernel base that [OMNIVERSE OS](https://github.com/JamesWalton69/omniverse) grew
out of — preserved for history.**

NEXUS is a small 64-bit x86 hobby operating system written from scratch: Limine boot, higher-half
kernel, bitmap physical allocator, 4-level paging, kernel heap, PIT and PS/2 drivers, a
cooperative scheduler with ring-3 support, `int 0x80` syscalls, a VFS with tarfs and tmpfs, and
a graphical desktop with five applications.

> **Archived lineage.** Active development moved to
> [OMNIVERSE OS](https://github.com/JamesWalton69/omniverse), which was seeded from NEXUS 0.4.2
> and added a FAT32 storage stack, a new JARVIS service layer and a capability broker. This
> repository is kept as the ancestor; it is not receiving new work.

## Status (0.4.2)

| Area | State |
|---|---|
| Limine 12.11.3 boot (BIOS + UEFI) | Boots to desktop |
| GDT / TSS / IDT, exceptions | Working |
| Physical + virtual memory, heap | Working |
| PIT 250 Hz, PS/2 keyboard + mouse | Working |
| Serial console (COM1), framebuffer console | Working |
| Scheduler + task creation | Implemented; preemption stress test pending |
| Syscalls (`int 0x80`) | Working |
| Ring-3 user tasks (`runuser`) | Implemented, lightly exercised |
| VFS + tarfs initramfs + tmpfs | Working |
| GUI + apps (terminal, sysinfo, files, settings, editor) | Working |
| e1000 networking | Experimental — init and link-up work; TX validated at boot, later TX stalls |
| Disk + filesystem | Not in this lineage — added in OMNIVERSE |

## Building

Requires MSYS2 ucrt64 (`clang` with the `x86_64-none-elf` target, `ld.lld`, `nasm`,
`mingw32-make`), QEMU and xorriso.

```bash
mingw32-make all    # build/NEXUS.ELF
mingw32-make iso    # nexus.iso (BIOS + UEFI)
mingw32-make qemu   # headless boot, serial to stdout
mingw32-make clean
```

Toolchain paths live at the top of the [`Makefile`](Makefile).

## Layout

```
boot/       Limine config, linker script, limine requests
kernel/     entry, cpu, gdt, idt, interrupts, scheduler
mm/         pmm, vmm, heap
drivers/    serial, framebuffer, pit, keyboard, mouse, e1000
fs/         vfs, initramfs (tar), tmpfs
lib/        string, printf
user/       syscalls, shell, desktop, apps
docs/       architecture + Limine protocol notes
tools/      mktar.py (initramfs builder), host test harness
```

More detail in [`ARCHITECTURE.md`](ARCHITECTURE.md), [`BUILD_STATUS.md`](BUILD_STATUS.md),
[`CHANGELOG.md`](CHANGELOG.md) and [`TODO.md`](TODO.md).

## License

[MIT](LICENSE) © 2026 Riddhiman Ghosh
