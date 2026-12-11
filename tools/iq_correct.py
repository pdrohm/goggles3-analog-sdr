#!/usr/bin/env python3
"""Per-lane DC and I/Q imbalance correction of a clean I/Q recording (demod/data/*.iq), written back in the
same int16 layout so cvbs_snap / decode_data can decode it unchanged.

usage: iq_correct.py in.iq out.iq single|pair [--mode dc|iq|both] [--block N]

dc:   subtract the mean of I and of Q.
iq:   blind quadrature fix (Gram-Schmidt): Q' = Q - (E[IQ]/E[I^2]) I, then scale Q' to the power of I.
both: dc, then iq.
--block N: estimate the correction per block of N samples instead of once per file (0 = whole file).
Prints the improperness rho = |sum z^2| / sum |z|^2 of each lane before and after (0 = proper/circular).
"""
import argparse

import numpy as np


def rho(z: np.ndarray) -> float:
    return float(abs(np.sum(z * z)) / (np.sum(np.abs(z) ** 2) + 1e-12))


def fix(i: np.ndarray, q: np.ndarray, mode: str) -> tuple[np.ndarray, np.ndarray]:
    if mode in ("dc", "both"):
        i = i - i.mean()
        q = q - q.mean()
    if mode in ("iq", "both"):
        pi = np.mean(i * i)
        q = q - (np.mean(i * q) / pi) * i
        q = q * np.sqrt(pi / (np.mean(q * q) + 1e-12))
    return i, q


def fix_blocks(i, q, mode, block):
    if block <= 0:
        return fix(i, q, mode)
    oi, oq = np.empty_like(i), np.empty_like(q)
    for s in range(0, len(i), block):
        oi[s:s + block], oq[s:s + block] = fix(i[s:s + block], q[s:s + block], mode)
    return oi, oq


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("layout", choices=["single", "pair"])
    ap.add_argument("--mode", choices=["dc", "iq", "both"], default="both")
    ap.add_argument("--block", type=int, default=0)
    a = ap.parse_args()

    v = np.fromfile(a.inp, dtype="<i2").astype(np.float64)
    cols = 2 if a.layout == "single" else 4
    v = v.reshape(-1, cols)
    for lane in range(cols // 2):
        i, q = v[:, 2 * lane], v[:, 2 * lane + 1]
        r0 = rho(i + 1j * q)
        i, q = fix_blocks(i, q, a.mode, a.block)
        v[:, 2 * lane], v[:, 2 * lane + 1] = i, q
        print(f"lane {lane}: rho {r0:.4f} -> {rho(i + 1j * q):.4f}")
    np.clip(np.rint(v), -32768, 32767).astype("<i2").tofile(a.out)


if __name__ == "__main__":
    main()
