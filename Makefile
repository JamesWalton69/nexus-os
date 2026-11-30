# NEXUS OS - Makefile (clang + lld + nasm)

TOOLCHAIN := C:/msys64/ucrt64/bin

CC      := $(TOOLCHAIN)/clang
LD      := $(TOOLCHAIN)/ld.lld
ASM     := $(TOOLCHAIN)/nasm
OBJCOPY := $(TOOLCHAIN)/llvm-objcopy

TARGET := x86_64-none-elf
TAG := x86_64
OPT ?= -O2

BUILD := build
INCLUDE := -Iboot -Ikernel -Imm -Idrivers -Ifs -Ilib -Iuser

CFLAGS := --target=$(TARGET) -m64 -ffreestanding -fno-builtin -fno-stack-protector \
          -fno-pic -fno-pie -mno-red-zone -mcmodel=kernel $(OPT) -g -Wall -Wextra \
          -std=gnu11 -ffunction-sections -fdata-sections $(INCLUDE)

LDFLAGS := -m elf_x86_64 -T boot/linker.ld -nostdlib -z max-page-size=0x1000 \
           --gc-sections

C_SOURCES := \
    boot/requests.c \
    kernel/main.c kernel/cpu.c kernel/gdt.c kernel/idt.c kernel/sched.c \
    mm/pmm.c mm/vmm.c mm/heap.c \
    drivers/serial.c drivers/fb.c drivers/pit.c drivers/keyboard.c drivers/mouse.c \
    drivers/gui.c drivers/e1000.c \
    fs/vfs.c fs/initramfs.c \
    lib/string.c lib/printf.c \
    user/syscall.c user/shell.c user/desktop.c

ASM_SOURCES := kernel/isr.S kernel/cpu_asm.S

OBJS := $(patsubst %.c,$(BUILD)/%.o,$(C_SOURCES)) \
        $(patsubst %.S,$(BUILD)/%.o,$(ASM_SOURCES)) \
        $(BUILD)/userprog.o

.PHONY: all clean qemu iso test initrd_dir

all: $(BUILD)/NEXUS.ELF

$(BUILD)/%.o: %.c
	@cmd /c "if not exist $(subst /,\,$(dir $@)) mkdir $(subst /,\,$(dir $@))"
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.S
	@cmd /c "if not exist $(subst /,\,$(dir $@)) mkdir $(subst /,\,$(dir $@))"
	$(ASM) -f elf64 -o $@ $<

$(BUILD)/userprog.o: user/prog.asm
	@cmd /c "if not exist $(subst /,\,$(dir $@)) mkdir $(subst /,\,$(dir $@))"
	$(ASM) -f bin -o $(BUILD)/userprog.bin $<
	@python tools\mkbin_c.py $(BUILD)\userprog.bin $(BUILD)\userprog.c
	$(CC) $(CFLAGS) -c $(BUILD)/userprog.c -o $@

$(BUILD)/NEXUS.ELF: $(OBJS) boot/linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)
	@echo "== linked NEXUS.ELF =="

clean:
	@cmd /c "if exist $(BUILD) rmdir /s /q $(BUILD)"
	@cmd /c "if exist iso_root rmdir /s /q iso_root"
	@cmd /c "if exist nexus.iso del /q nexus.iso"

initrd_dir:
	@cmd /c "if not exist initrd\etc mkdir initrd\etc"
	@cmd /c "if not exist initrd\usr mkdir initrd\usr"
	@cmd /c "if not exist initrd\home mkdir initrd\home"
	@cmd /c "if not exist initrd\var\log mkdir initrd\var\log"
	@cmd /c "if not exist initrd\tmp mkdir initrd\tmp"

initrd/initrd.tar: initrd_dir
	@echo "Building initrd.tar"
	@python tools\mktar.py

iso: $(BUILD)/NEXUS.ELF initrd/initrd.tar
	@cmd /c "if exist iso_root rmdir /s /q iso_root"
	@mkdir iso_root
	@copy /y $(BUILD)\NEXUS.ELF iso_root\NEXUS.ELF >nul
	@copy /y initrd\initrd.tar iso_root\initrd.tar >nul
	@copy /y boot\limine.conf iso_root\limine.conf >nul
	@copy /y boot\limine.cfg iso_root\limine.cfg >nul
	@copy /y limine\limine-binary\limine-bios.sys iso_root\ >nul
	@copy /y limine\limine-binary\limine-bios-cd.bin iso_root\ >nul
	@copy /y limine\limine-binary\limine-uefi-cd.bin iso_root\ >nul
	@copy /y limine\limine-binary\BOOTX64.EFI iso_root\ >nul
	@echo "Assembling ISO with xorriso"
	@C:\msys64\usr\bin\xorriso.exe -as mkisofs -b limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		--efi-boot limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		iso_root -o nexus.iso

qemu: iso
	$(TOOLCHAIN)/qemu-system-x86_64.exe -m 512M -cdrom nexus.iso \
		-smp 1 -serial stdio -display none -no-reboot \
		-device e1000,netdev=n0 -netdev user,id=n0

qemu-sdl: iso
	$(TOOLCHAIN)/qemu-system-x86_64.exe -m 512M -cdrom nexus.iso \
		-smp 1 -serial stdio -display sdl \
		-device e1000,netdev=n0 -netdev user,id=n0

hosttest:
	@cmd /c "if not exist build mkdir build"
	clang -O0 -g -Ilib -o build/hosttest.exe tools/test_host.c lib/string.c lib/printf.c
	build\hosttest.exe
