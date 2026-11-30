# TODO

- [ ] Network: solve post-interrupt TX stall under QEMU TCG (TDH readback
      corruption; likely emulator timing quirk) → then validate RX/ARP/ICMP.
- [ ] Stress-test preemptive scheduler (run demo tasks concurrently with desktop).
- [ ] Ring-3: exercise `runuser` + syscall paths; add a user-level test suite.
- [ ] Settings persistence (wallpaper choice to tmpfs).
- [ ] Editor: cursor positioning, scrolling, find/replace.
- [ ] ACPI/APIC + SMP (optional).
- [ ] Disk drivers (ATA/AHCI) + real storage-backed filesystem (optional).
- [ ] Expand host unit tests (mm allocator, vfs).
