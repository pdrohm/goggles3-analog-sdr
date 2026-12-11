#!/usr/bin/env python3
"""Make the radio phase stream (demodf8) from an I/Q capture, with the same table and scaling as the hook.
usage: iq_to_ph8.py in.iq out.ph8 [lane=0] [skip=0xA0000] [lanes=2] [dc=0] [shift_mhz=0]
(dc=1: remove the mean first; shift: move the carrier, the DC spur stays at 0 MHz)"""
import sys, numpy as np
src, dst = sys.argv[1], sys.argv[2]
lane = int(sys.argv[3]) if len(sys.argv) > 3 else 0
skip = int(sys.argv[4], 0) if len(sys.argv) > 4 else 0xA0000
lanes = int(sys.argv[5]) if len(sys.argv) > 5 else 2
dc = int(sys.argv[6]) if len(sys.argv) > 6 else 0
x = np.fromfile(src, dtype=np.int16)[skip // 2:]
x = x[: len(x) // (2 * lanes) * 2 * lanes].reshape(-1, 2 * lanes)
I = x[:, 2 * lane].astype(np.int32); Q = x[:, 2 * lane + 1].astype(np.int32)
shift = float(sys.argv[7]) if len(sys.argv) > 7 else 0.0
mi, mq = I.mean(), Q.mean()
if shift:
    z = ((I - mi) + 1j * (Q - mq)) * np.exp(2j * np.pi * shift / 15.36 * np.arange(len(I)))
    if not dc: z = z + (mi + 1j * mq)
    I = np.round(z.real).astype(np.int32); Q = np.round(z.imag).astype(np.int32)
elif dc:
    I = I - int(round(mi)); Q = Q - int(round(mq))
n = len(I) // 4 * 4; I = I[:n]; Q = Q[:n]
q6 = np.arange(64); q6 = np.where(q6 >= 32, q6 - 64, q6)
tbl = np.zeros(4096, np.int32)
for q in range(64):
    a = np.round(np.arctan2(2 * q6[q] + 1, 2 * q6 + 1) * 128 / np.pi).astype(np.int32)
    tbl[q * 64: q * 64 + 64] = (a + 128) % 256 - 128
out = np.zeros(n, np.int8); sh = 4; prev = 0; CH = 65536
for o in range(0, n, CH):
    i = I[o:o + CH]; q = Q[o:o + CH]
    p = tbl[(((q >> sh) & 63) << 6) | ((i >> sh) & 63)]
    d = np.diff(np.r_[prev, p]); prev = p[-1]
    out[o:o + CH] = d.astype(np.int8)          # wraps mod 256
    pk = int(max(np.abs(i[::64]).max(), np.abs(q[::64]).max())); sh = 0
    while (pk >> sh) > 24 and sh < 10: sh += 1
out.tofile(dst)
