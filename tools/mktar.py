#!/usr/bin/env python3
"""Build the NEXUS OS initramfs tar archive (ustar format)."""
import os
import tarfile

OUT = "initrd/initrd.tar"
SRC = "initrd"

entries = []
for root, dirs, files in os.walk(SRC):
    # skip the output file itself
    dirs[:] = [d for d in dirs if d not in ("__pycache__",)]
    for f in files:
        p = os.path.join(root, f)
        if os.path.abspath(p) == os.path.abspath(OUT):
            continue
        arc = os.path.relpath(p, SRC).replace(os.sep, "/")
        entries.append((arc, p))

with tarfile.open(OUT, "w", format=tarfile.USTAR_FORMAT) as tar:
    for arc, p in entries:
        info = tar.gettarinfo(p, arcname=arc)
        info.uid = 0
        info.gid = 0
        info.uname = "nexus"
        info.gname = "nexus"
        with open(p, "rb") as fh:
            tar.addfile(info, fh)
        print(f"added {arc} ({info.size} bytes)")

print(f"initrd.tar written ({os.path.getsize(OUT)} bytes)")
