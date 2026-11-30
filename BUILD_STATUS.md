# BUILD_STATUS

Toolchain: clang 23.1.6 (target x86_64-none-elf), lld, nasm 3.02, mingw32-make 4.4.1.
Bootloader: Limine 12.11.3 (BIOS CD; `limine.conf`).

- `mingw32-make all` → build/NEXUS.ELF (clean link).
- `mingw32-make iso` → nexus.iso (El Torito BIOS + UEFI).
- `mingw32-make hosttest` → host-side lib unit tests: ALL PASS.
- QEMU 11.1: `-m 512M -cdrom nexus.iso -serial file:serial.log -display none`.

Final serial boot log (clean, no exceptions):
```
=== NEXUS OS 0.4.0 ===
[cpu] vendor=AuthenticAMD syscall=yes nx=yes
[gdt] building tables... ltr ok
[vmm] hhdm offset=0xffff800000000000 root=0x...
[fb] probed 1280x800 ...
[boot] 1 module(s) from limine
[pmm] frames=268435456 ...
[heap] initial 16 MiB ...
[fb] mapped at 0xffffffffc0000000
[fbcon] 160x100 text grid
[idt] loaded with 256 entries
[pic] remapped ...
[pit] PIT at 250 Hz
[syscall] interface ready
[keyboard] PS/2 enabled
[mouse] PS/2 enabled
[sched] initialized, idle task 0
[initrd] parsing /initrd.tar ... 4 files
[kernel] boot sequence complete, launching desktop
```

Desktop: Terminal, System Info, File Manager, Settings (wallpaper palette), Editor windows.
Input verified via QEMU monitor `sendkey` (terminal echo + command execution).

## Networking (experimental)
- `e1000` PCI discovery, MMIO/I/O BAR handling, ring setup: device found,
  link UP, registers sane (CTRL/STATUS/RCTL/TCTL).
- Fixed: kernel-image physical base now derived from Limine's Executable Address
  feature (was assumed 0) — descriptor DMA writeback confirmed working
  (status/DD observed).
- TX: frames transmit successfully at boot (verified via QEMU filter-dump
  pcap). Under this QEMU/TCG setup, later transmissions (after interrupts are
  enabled) stall: TDH readback becomes garbage and no frames reach the wire.
  Driver shell is complete; this timing/emulation issue remains the open item
  (see TODO).
