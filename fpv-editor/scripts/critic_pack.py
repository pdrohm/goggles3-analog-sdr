#!/usr/bin/env python3
"""Build the evidence pack the critic needs to judge a rendered edit.

Claude cannot play the video. This script gives it what a human editor notices
on the first watch: the hook (first 3 s), every cut (frame before / after),
text over the Shorts safe zone, black or frozen frames, loudness, and how far
each cut is from the music beat.

Usage:
  python critic_pack.py <rendered.mp4> [--plan <name>.edit.json] [--out <dir>]

Writes <dir> (default <video>.critic/):
  hook.jpg       8 frames over the first 3 s
  cuts.jpg       each cut: frame 0.15 s before | 0.15 s after
  safe.jpg       4 frames with the 9:16 Shorts UI zones shaded (9:16 only)
  report.json    numbers: length, cuts, cut rhythm, beat offsets, black, freeze, loudness
  report.md      the same, short, for reading
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import fmt_t, load_font, need, probe  # noqa: E402

from PIL import Image, ImageDraw  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))


def grab(video, t, width):
    with tempfile.NamedTemporaryFile(suffix=".jpg", delete=False) as tf:
        p = tf.name
    subprocess.run([need("ffmpeg"), "-v", "error", "-y", "-ss", f"{max(0, t):.3f}", "-i", video,
                    "-frames:v", "1", "-vf", f"scale={width}:-2", "-q:v", "3", p], check=True)
    im = Image.open(p).convert("RGB")
    im.load()
    os.unlink(p)
    return im


def grid(cells, cols, out, label_h=30):
    """cells = [(label, image)]"""
    font = load_font(20)
    w, h = cells[0][1].size
    rows = (len(cells) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * w, rows * (h + label_h)), (18, 18, 18))
    d = ImageDraw.Draw(sheet)
    for i, (lab, im) in enumerate(cells):
        x, y = (i % cols) * w, (i // cols) * (h + label_h)
        sheet.paste(im.resize((w, h)), (x, y))
        d.text((x + 6, y + h + 4), lab, fill=(240, 240, 240), font=font)
    sheet.save(out, quality=85)
    return out


def cut_times(plan):
    t, cuts = 0.0, []
    for c in plan.get("clips", []):
        t += (float(c["out"]) - float(c["in"])) / float(c.get("speed", 1.0) or 1.0)
        cuts.append(round(t, 3))
    return cuts[:-1]  # last one is the end, not a cut


def beat_offsets(plan, cuts):
    m = plan.get("music") or {}
    if not m.get("path") or not os.path.exists(m["path"]) or not cuts:
        return None
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        path = tf.name
    try:
        subprocess.run([sys.executable, os.path.join(HERE, "beats.py"), m["path"], "--start",
                        str(m.get("start", 0)), "--json", path], check=True, capture_output=True)
        with open(path) as f:
            data = json.load(f)
    except Exception as e:  # noqa: BLE001
        return {"error": str(e)}
    finally:
        if os.path.exists(path):
            os.unlink(path)
    beats = data.get("beats") or data.get("beat_times") or []
    if not beats:
        return None
    offs = [round(min(abs(c - b) for b in beats), 3) for c in cuts]
    return {"bpm": data.get("bpm"), "offsets": offs, "max": max(offs),
            "off_beat_cuts": [cuts[i] for i, o in enumerate(offs) if o > 0.08]}


def ffmpeg_detect(video):
    r = subprocess.run([need("ffmpeg"), "-hide_banner", "-nostats", "-i", video, "-vf",
                        "blackdetect=d=0.15:pix_th=0.10,freezedetect=n=0.003:d=0.5",
                        "-af", "ebur128=peak=true", "-f", "null", "-"], capture_output=True, text=True,
                       errors="replace")
    log = r.stderr
    black = [(float(a), float(b)) for a, b in re.findall(r"black_start:([\d.]+) black_end:([\d.]+)", log)]
    fs = [float(x) for x in re.findall(r"freeze_start: ([\d.]+)", log)]
    fe = [float(x) for x in re.findall(r"freeze_end: ([\d.]+)", log)]
    freeze = [(s, fe[i] if i < len(fe) else None) for i, s in enumerate(fs)]
    summ = log[log.rfind("Summary:"):] if "Summary:" in log else ""
    lufs = re.search(r"I:\s+(-?[\d.]+) LUFS", summ)
    peak = re.search(r"Peak:\s+(-?[\d.]+) dBFS", summ)
    return {"black": black, "freeze": freeze,
            "lufs": float(lufs.group(1)) if lufs else None,
            "true_peak": float(peak.group(1)) if peak else None}


def safe_sheet(video, total, out):
    cells = []
    for t in [0.5, total * 0.33, total * 0.66, max(0.3, total - 1.0)]:
        im = grab(video, t, 300)
        w, h = im.size
        ov = Image.new("RGBA", im.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(ov)
        d.rectangle([0, int(h * 0.80), w, h], fill=(255, 0, 0, 90))          # caption / title / music bar
        d.rectangle([int(w * 0.85), int(h * 0.45), w, h], fill=(255, 0, 0, 90))  # like / comment / share
        d.rectangle([0, 0, w, int(h * 0.07)], fill=(255, 0, 0, 60))             # top bar
        cells.append((fmt_t(t), Image.alpha_composite(im.convert("RGBA"), ov).convert("RGB")))
    return grid(cells, 4, out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("video")
    ap.add_argument("--plan")
    ap.add_argument("--out")
    a = ap.parse_args()
    video = a.video
    plan_path = a.plan or os.path.splitext(video)[0] + ".edit.json"
    plan = {}
    if os.path.exists(plan_path):
        with open(plan_path, encoding="utf-8") as f:
            plan = json.load(f)
    out = a.out or os.path.splitext(video)[0] + ".critic"
    os.makedirs(out, exist_ok=True)

    info = probe(video)
    total = float(info.get("duration") or 0)
    w, h = info.get("width") or 0, info.get("height") or 0
    vertical = h > w

    grid([(fmt_t(0.05 + i * 2.9 / 7), grab(video, 0.05 + i * 2.9 / 7, 320)) for i in range(8)], 8,
         os.path.join(out, "hook.jpg"))

    cuts = cut_times(plan)
    if cuts:
        cells = []
        for i, c in enumerate(cuts):
            cells.append((f"#{i + 1} {fmt_t(c)} before", grab(video, c - 0.15, 260)))
            cells.append((f"#{i + 1} after", grab(video, c + 0.15, 260)))
        grid(cells, 8, os.path.join(out, "cuts.jpg"))
    if vertical:
        safe_sheet(video, total, os.path.join(out, "safe.jpg"))

    det = ffmpeg_detect(video)
    lens = [round(b - a_, 2) for a_, b in zip([0.0] + cuts, cuts + [total])]
    rep = {"video": video, "length": round(total, 2), "size": f"{w}x{h}", "vertical": vertical,
           "clips": len(plan.get("clips", [])), "cuts": cuts, "shot_lengths": lens,
           "avg_shot": round(sum(lens) / len(lens), 2) if lens else None,
           "beats": beat_offsets(plan, cuts), **det,
           "texts": [t.get("text") for t in plan.get("texts", [])]}
    with open(os.path.join(out, "report.json"), "w", encoding="utf-8") as f:
        json.dump(rep, f, indent=2, ensure_ascii=False)

    md = [f"# critic pack: {os.path.basename(video)}",
          f"- length {fmt_t(total)}, {w}x{h}, {rep['clips']} clips, avg shot {rep['avg_shot']} s",
          f"- shot lengths: {lens}",
          f"- loudness {det['lufs']} LUFS (target -14 for YouTube), true peak {det['true_peak']} dBFS (max -1)",
          f"- black frames: {det['black'] or 'none'}", f"- frozen: {det['freeze'] or 'none'}"]
    b = rep["beats"]
    if b and "offsets" in b:
        md.append(f"- beat: {b['bpm']} bpm, max cut offset {b['max']} s, off-beat cuts (>80 ms): "
                  f"{b['off_beat_cuts'] or 'none'}")
    md.append("- images: hook.jpg, cuts.jpg" + (", safe.jpg (red = Shorts UI, keep text out)" if vertical else ""))
    with open(os.path.join(out, "report.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(md) + "\n")
    print("\n".join(md))
    print(f"\npack: {out}")


if __name__ == "__main__":
    main()
