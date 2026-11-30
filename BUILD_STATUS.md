# BUILD_STATUS

Toolchain: clang 23.1.6 (target x86_64-none-elf), lld, nasm 3.02, mingw32-make 4.4.1.
Bootloader: Limine 12.11.3 (BIOS CD image via xorriso).

- `mingw32-make all` → build/NEXUS.ELF (clean link).
- `mingw32-make iso` → nexus.iso (El Torito BIOS + UEFI).
- QEMU 11.1: `-m 512M -cdrom nexus.iso -serial file:serial.log -display none`.

Final boot log (serial) is clean:
```
=== NEXUS OS 0.4.0 ===
[cpu] vendor=AuthenticAMD syscall=yes nx=yes
[gdt] ... ltr ok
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
[initrd] parsing module /initrd.tar ...
[initrd] file /etc/motd ...
[initrd] file /home/readme.txt ...
[initrd] file /usr/hello.txt ...
[initrd] file /var/log/boot.log ...
[kernel] boot sequence complete, launching desktop
```

Desktop boots to a working graphical shell (Terminal + System Info + File Manager windows).
Keyboard input verified via QEMU monitor `sendkey` (help command echoed & executed).
