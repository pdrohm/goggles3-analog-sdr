#!/usr/bin/env python3
"""Find every Sparrow2 IM*H container in a raw partition image (read-only) and print its metadata:
offset, first chunk tag and size, plain_cksum (+0x98), payload_digest[:8] (+0xa0).
usage: carve_imh.py part.img [part2.img ...]
Containers are found by the 'IM*H' magic at 512-byte alignment (ext4 block-aligned files)."""
import mmap
import struct
import sys

MAGIC = b"IM*H\x02\x00\x00\x00"

for path in sys.argv[1:]:
    with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        pos = m.find(MAGIC)
        while pos != -1:
            if pos % 512 == 0 and pos + 0x100 <= len(m):
                h = m[pos:pos + 0x100]
                tag = h[0xC0:0xC4].decode("latin1")
                size = struct.unpack_from("<I", h, 0xC8)[0]
                tag2 = h[0xE0:0xE4].rstrip(b"\0").decode("latin1", "replace")
                cks = h[0x98:0x9C].hex()
                dig = h[0xA0:0xA8].hex()
                print(f"{path.split('/')[-1]} @0x{pos:09x} {tag} {size:7d} {tag2:4s} cksum={cks} digest={dig}")
            pos = m.find(MAGIC, pos + 1)
