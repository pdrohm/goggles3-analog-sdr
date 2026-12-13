#!/usr/bin/env python3
"""Compare each partition region inside raw/mmcblk0.img with partitions/<name>.img (offline)."""
import hashlib, os, sys
B = "~/Documents/Pedro/goggles3-analog-sdr/goggles3-backup"
raw = open(f"{B}/raw/mmcblk0.img", "rb")
for line in open(f"{B}/device-info/partition_offsets.txt"):
    dev, start, size, name = line.split()
    start, size = int(start) * 512, int(size) * 512
    raw.seek(start); h1 = hashlib.sha256(); left = size
    while left:
        b = raw.read(min(left, 1 << 22)); h1.update(b); left -= len(b)
        if not b: break
    p = f"{B}/partitions/{name}.img"; h2 = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 22), b""): h2.update(b)
    print(f"{name}\t{'SAME' if h1.digest() == h2.digest() else 'DIFF'}\tsize_ok={os.path.getsize(p) == size}")
