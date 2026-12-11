#!/usr/bin/env python3
"""Convert a clean I/Q recording (demod/data/*.iq: int16 LE, single [I,Q] or pair [Ia,Qa,Ib,Qb])
into .ph stream records (stream_ph.h): int8 FM phase increments, 127 codes == pi, 15360-sample chunks.

usage: iq_to_ph.py in.iq out.ph single|pair [--lane a|b] [--repeat N]
--repeat N writes the same run N times back to back with a sample_index gap of one run between
copies, so the decoder sees a stream with gaps (lines keep their numbers across them).
"""
import argparse
import struct

import numpy as np

PH_MAGIC = 0x31534850
CHUNK = 15360


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("layout", choices=["single", "pair"])
    ap.add_argument("--lane", choices=["a", "b"], default="a")
    ap.add_argument("--repeat", type=int, default=1)
    a = ap.parse_args()

    v = np.fromfile(a.inp, dtype="<i2").astype(np.float64)
    if a.layout == "single":
        z = v[0::2] + 1j * v[1::2]
    else:
        v = v.reshape(-1, 4)
        z = (v[:, 0] + 1j * v[:, 1]) if a.lane == "a" else (v[:, 2] + 1j * v[:, 3])
    d = np.angle(z[1:] * np.conj(z[:-1]))
    codes = np.clip(np.rint(d * 127.0 / np.pi), -127, 127).astype(np.int8)

    seq = 0
    with open(a.out, "wb") as f:
        for r in range(a.repeat):
            base = 1 + r * 2 * len(codes)
            for off in range(0, len(codes), CHUNK):
                p = codes[off:off + CHUNK]
                flags = 0x01 if (r > 0 and off == 0) else 0
                f.write(struct.pack("<IIQIBBHIHH", PH_MAGIC, seq, base + off, len(p),
                                    0 if a.lane == "a" else 1, flags, 127, 0, 0xFFFF, 0xFFFF))
                f.write(p.tobytes())
                seq += 1
    print(f"{a.inp}: {len(codes)} samples x {a.repeat} -> {seq} records")


if __name__ == "__main__":
    main()
