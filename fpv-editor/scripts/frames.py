#!/usr/bin/env python3
"""Zoom in on a time range: write one labeled strip image so Claude can look closer.

Usage:
  python frames.py <video> <start_sec> <end_sec> [--n 8] [--out strip.jpg] [--width 480]
"""
import argparse
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import fmt_t, load_font, need  # noqa: E402

from PIL import Image, ImageDraw  # noqa: E402


def grab(video, t, width, path):
    subprocess.run([need("ffmpeg"), "-v", "error", "-y", "-ss", f"{t:.3f}", "-i", video, "-frames:v", "1",
                    "-vf", f"scale={width}:-2", "-q:v", "3", path], check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("video")
    ap.add_argument("start", type=float)
    ap.add_argument("end", type=float)
    ap.add_argument("--n", type=int, default=8)
    ap.add_argument("--width", type=int, default=480)
    ap.add_argument("--cols", type=int, default=4)
    ap.add_argument("--out")
    a = ap.parse_args()
    n = max(1, a.n)
    step = (a.end - a.start) / max(1, n - 1) if n > 1 else 0
    times = [a.start + i * step for i in range(n)]
    out = a.out or os.path.splitext(a.video)[0] + f"_{int(a.start)}-{int(a.end)}.jpg"
    font = load_font(22)
    ims = []
    with tempfile.TemporaryDirectory() as tmp:
        for i, t in enumerate(times):
            p = os.path.join(tmp, f"{i}.jpg")
            grab(a.video, t, a.width, p)
            if os.path.exists(p):
                ims.append((t, Image.open(p).convert("RGB")))
        if not ims:
            sys.exit("no frames")
        w, h = ims[0][1].size
        cols = min(a.cols, len(ims))
        rows = (len(ims) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * w, rows * (h + 30)), (18, 18, 18))
        d = ImageDraw.Draw(sheet)
        for i, (t, im) in enumerate(ims):
            x, y = (i % cols) * w, (i // cols) * (h + 30)
            sheet.paste(im.resize((w, h)), (x, y))
            d.text((x + 8, y + h + 3), fmt_t(t), fill=(240, 240, 240), font=font)
        sheet.save(out, quality=85)
    print(out)


if __name__ == "__main__":
    main()
