# TODO

- [ ] Network: finish e1000 TX path (DMA completion under QEMU TCG), then
      RX/ARP/ICMP verification; add checksum/tx debug.
- [ ] Stress-test preemptive scheduler (run demo tasks concurrently with desktop).
- [ ] Ring-3: exercise `runuser` + syscall paths; add a user-level test suite.
- [ ] Settings persistence (wallpaper choice to tmpfs).
- [ ] Editor: cursor positioning, scrolling, find/replace.
- [ ] ACPI/APIC + SMP (optional).
- [ ] Disk drivers (ATA/AHCI) + real storage-backed filesystem (optional).
- [ ] Expand host unit tests (mm allocator, vfs).
