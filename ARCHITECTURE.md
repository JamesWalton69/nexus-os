# NEXUS OS Architecture

## Overview

NEXUS OS is a modular higher-half kernel. The bootloader (Limine) loads the kernel
ELF at `0xffffffff80000000` (virtual), hands over:

- a physical memory map
- a higher-half direct map (HHDM) of physical memory (`hhdm_offset`)
- a framebuffer (address returned in the higher half)
- the kernel command line
- modules (used as initramfs)

## Boot sequence

1. `_start` (kernel/main.c): switch to kernel's own stack, disable interrupts.
2. Serial console initialized; `kprintf` sink = serial + framebuffer console.
3. `cpu_init` — enables SSE (CR4.OSFXSR), detects features (syscall, NX).
4. `gdt_init` — 64-bit flat GDT (kernel/user segments + TSS).
5. `vmm_init` — records CR3 root and HHDM offset.
6. `fb_probe` — reads Limine framebuffer; later mapped at `MMIO_VMA_BASE`.
7. `pmm_init` — bitmap frame allocator over the memory map (1 frame = 4 KiB).
8. `heap_init` — 16 MiB initial heap at `HEAP_VMA_BASE` (free-list allocator).
9. `fb_init` / `fbcon_init` — map framebuffer, text console on screen.
10. `idt_init` — 256-entry IDT (exceptions, IRQs 0x20-0x2F, int 0x80 syscalls), PIC remap.
11. `pit_init(250)` — PIT at 250 Hz → scheduler tick source.
12. `keyboard_init` / `mouse_init` — PS/2 via 8042.
13. `scheduler_init` — task 0 (idle); `task_create` for kernel tasks.
14. `fs_initramfs_init` — parse tar module into VFS.
15. `shell_init` — shell task; main loop (`hlt`).

## Memory map (virtual)

| Region | Address |
|---|---|
| Kernel image | `0xffffffff80000000` |
| Heap | `0xffffffff90000000` (16 MiB) |
| MMIO (framebuffer) | `0xffffffffc0000000` |
| HHDM (physical direct map) | `hhdm_offset` = `0xffff800000000000` |

## Components

### PMM (mm/pmm.c)
Bitmap allocator. `pmm_alloc_frame`, `pmm_free_frame`, `pmm_alloc_frames`.
Reserves: first 1 MiB, kernel image, modules, framebuffer, bitmap itself.

### VMM (mm/vmm.c)
4-level paging built on Limine's active page tables. `vmm_map_page` (4 KiB),
`vmm_map_large` (2 MiB), `vmm_unmap_page`, `vmm_translate`.
Page-table nodes are allocated from the PMM; intermediate entries are marked
present+writable.

### Heap (mm/heap.c)
Implicit free list with boundary-tag style headers (magic 0x4E45585553).
`kmalloc`, `kfree`, `kcalloc`, `krealloc`, splitting + coalescing.

### Interrupts (kernel/idt.c, isr.S)
- 32 exception stubs, 16 IRQ stubs, 1 syscall stub — each 16 bytes.
- Exceptions print a full register dump to serial and halt.
- IRQs are routed through `register_irq_handler`; EOI after dispatch.
- `int 0x80` gate (DPL 3) → `isr_syscall_handler` → `syscall_dispatch`.

### Scheduler (kernel/sched.c)
Round-robin preemptive. Tasks have private kernel stacks allocated from the heap.
Context switch via `context_switch` (callee-saved regs). `scheduler_tick` runs
from PIT IRQ and switches on quantum expiry.

### VFS (fs/vfs.c)
Tree of nodes with read/write/resize hooks. Root is tmpfs-capable.
tarfs (initramfs) mounted read-only at `/`; files appear under `/` (e.g. `/etc/motd`).

### Syscalls (user/syscall.c)
`SYS_*` numbers: yield, sleep, ticks, log, getpid, uptime, serial, term, rand.

## Known limitations
- Single CPU (SMP not yet used).
- No user-mode (ring 3) tasks yet; applications run as protected kernel tasks.
- No ACPI/APIC; PIC mode only.
- No disk drivers; storage via initramfs + tmpfs.
