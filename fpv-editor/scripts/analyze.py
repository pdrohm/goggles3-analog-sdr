#!/usr/bin/env python3
"""Analyze a folder of FPV / drone clips.

For every clip it measures, per sample (4 per second):
  - action   : how much the picture changes (speed / proximity feel)
  - pan      : camera translation (yaw / pitch moves) from phase correlation
  - jitter   : high-frequency shake (prop wash, vibration)
  - sharp    : focus / motion blur (Laplacian variance)
  - bright   : exposure, plus blown highlights and crushed blacks

Then it finds the best segments, flags bad parts (on the ground, black,
blown out, blurry, crash) and writes a labeled contact sheet per clip so
Claude can look at the footage.

Output (in --out, default <folder>/_fpv):
  analysis.json        all numbers, segments and flags
  summary.md           ranked table, read this first
  sheets/<clip>.jpg    contact sheet with timestamps
Usage:
  python analyze.py <folder> [--out DIR] [--rate 4] [--sheet-frames 36]
"""
import argparse
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import fmt_t, hwaccel_args, list_videos, load_font, need, probe  # noqa: E402

import numpy as np  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

W = 320  # analysis width


def decode(path, info, rate):
    """Yield (t, frame_a, frame_b): pairs of CONSECUTIVE frames, `rate` pairs per second.

    Pairs give true per-frame motion (speed, vibration) even with a low sample rate.
    """
    h = max(2, int(round(W * info["height"] / info["width"] / 2)) * 2)
    k = max(2, int(round(info["fps"] / rate)))
    base = [need("ffmpeg"), "-v", "error", "-nostdin"]
    tail = ["-i", path, "-an", "-vf", f"select='lt(mod(n\\,{k})\\,2)',scale={W}:{h}:flags=area",
            "-fps_mode", "passthrough", "-pix_fmt", "rgb24", "-f", "rawvideo", "-"]
    size = W * h * 3
    for hw in (hwaccel_args(), []):
        proc = subprocess.Popen(base + hw + tail, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        i = 0
        while True:
            a = proc.stdout.read(size)
            b = proc.stdout.read(size)
            if len(b) < size:
                break
            yield i * k / info["fps"], np.frombuffer(a, np.uint8).reshape(h, W, 3), \
                np.frombuffer(b, np.uint8).reshape(h, W, 3)
            i += 1
        proc.stdout.close()
        proc.wait()
        if i > 0:
            return
        # hwaccel failed before any frame: retry on CPU


def phase_shift(a, b, win):
    fa = np.fft.fft2(a * win)
    fb = np.fft.fft2(b * win)
    r = fa * np.conj(fb)
    r /= np.abs(r) + 1e-9
    c = np.fft.ifft2(r).real
    dy, dx = np.unravel_index(np.argmax(c), c.shape)
    hh, ww = c.shape
    if dy > hh // 2:
        dy -= hh
    if dx > ww // 2:
        dx -= ww
    return float(dx), float(dy), float(c.max())


def laplacian_var(g):
    lap = -4 * g[1:-1, 1:-1] + g[:-2, 1:-1] + g[2:, 1:-1] + g[1:-1, :-2] + g[1:-1, 2:]
    return float(lap.var())


def measure(path, info, rate, sheet_n):
    dur = info["duration"] or 1
    sheet_every = max(1.0, dur / sheet_n)
    per30 = info["fps"] / 30.0  # make per-frame motion comparable between 30/60/120 fps files
    rows, thumbs = [], []
    win = None
    next_thumb = 0.0
    for t, rgb, rgb2 in decode(path, info, rate):
        g = rgb.astype(np.float32).mean(axis=2)
        g2 = rgb2.astype(np.float32).mean(axis=2)
        small, small2 = g[::2, ::2], g2[::2, ::2]
        if win is None:
            win = np.outer(np.hanning(small.shape[0]), np.hanning(small.shape[1])).astype(np.float32)
        dx, dy, conf = phase_shift(small, small2, win)
        rows.append({
            "t": round(t, 2),
            "bright": round(float(g.mean() / 255), 4),
            "hi": round(float((g >= 250).mean()), 4),
            "lo": round(float((g <= 6).mean()), 4),
            "sharp": round(laplacian_var(g), 2),
            "action": round(float(np.abs(g2 - g).mean() / 255) * per30, 5),
            "dx": dx * 2 * per30, "dy": dy * 2 * per30, "conf": round(conf, 3),
        })
        if t + 1e-6 >= next_thumb:
            thumbs.append((t, Image.fromarray(rgb)))
            next_thumb += sheet_every
    return rows, thumbs


def smooth(x, k):
    if len(x) < k or k < 2:
        return x.copy()
    pad = k // 2
    xp = np.pad(x, pad, mode="edge")
    return np.convolve(xp, np.ones(k) / k, mode="valid")[: len(x)]


def derive(rows, rate):
    """Per-sample derived series: pan speed and jitter (in % of frame width per second)."""
    dx = np.array([r["dx"] for r in rows], np.float32)
    dy = np.array([r["dy"] for r in rows], np.float32)
    k = max(3, int(rate * 1.25) | 1)
    jx, jy = dx - smooth(dx, k), dy - smooth(dy, k)
    pan = np.hypot(smooth(dx, k), smooth(dy, k)) * 30 / W * 100
    jit = np.hypot(jx, jy) * 30 / W * 100
    for r, p, j in zip(rows, pan, jit):
        r["pan"], r["jitter"] = round(float(p), 2), round(float(j), 2)
        del r["dx"], r["dy"]


def pct(values, q):
    return float(np.percentile(values, q)) if len(values) else 0.0


def score_all(clips, rate):
    allr = [r for c in clips for r in c["rows"]]
    if not allr:
        return {}
    act = np.array([r["action"] for r in allr])
    shp = np.array([r["sharp"] for r in allr])
    pan = np.array([r["pan"] for r in allr])
    jit = np.array([r["jitter"] for r in allr])
    ref = {
        "action_lo": pct(act, 10), "action_hi": pct(act, 95),
        "sharp_lo": pct(shp, 10), "sharp_hi": pct(shp, 90),
        "pan_hi": pct(pan, 95), "jitter_hi": pct(jit, 95), "jitter_med": pct(jit, 50),
    }

    def norm(v, lo, hi):
        return float(np.clip((v - lo) / (hi - lo + 1e-9), 0, 1))

    for c in clips:
        for r in c["rows"]:
            a = norm(r["action"], ref["action_lo"], ref["action_hi"])
            p = norm(r["pan"], 0, ref["pan_hi"])
            s = norm(r["sharp"], ref["sharp_lo"], ref["sharp_hi"])
            j = norm(r["jitter"], ref["jitter_med"], ref["jitter_hi"])
            expo = 1.0
            if r["bright"] < 0.08 or r["lo"] > 0.5:
                expo = 0.1
            elif r["hi"] > 0.35:
                expo = 0.4
            # action matters most in FPV; sharpness and steady image keep it watchable
            r["score"] = round(100 * expo * (0.55 * a + 0.2 * p + 0.25 * s) * (1 - 0.35 * j), 1)
            r["static"] = a < 0.05 and r["action"] < ref["action_lo"] * 1.2
    return ref


def flags_and_segments(c, rate, ref, min_len=2.0, max_len=10.0):
    rows = c["rows"]
    n = len(rows)
    sc = smooth(np.array([r["score"] for r in rows], np.float32), max(3, int(rate * 1.5) | 1))
    for r, s in zip(rows, sc):
        r["score_s"] = round(float(s), 1)

    def runs(pred, min_sec):
        out, start = [], None
        for i, r in enumerate(rows + [None]):
            ok = r is not None and pred(r)
            if ok and start is None:
                start = i
            elif not ok and start is not None:
                if (i - start) / rate >= min_sec:
                    out.append([rows[start]["t"], round(rows[i - 1]["t"] + 1 / rate, 2)])
                start = None
        return out

    flags = []
    for a, b in runs(lambda r: r["static"], 3):
        flags.append({"type": "static", "start": a, "end": b, "note": "no movement (on the ground / hover)"})
    for a, b in runs(lambda r: r["bright"] < 0.08 or r["lo"] > 0.5, 1):
        flags.append({"type": "dark", "start": a, "end": b, "note": "black or too dark"})
    for a, b in runs(lambda r: r["hi"] > 0.35, 1):
        flags.append({"type": "blown", "start": a, "end": b, "note": "blown highlights"})
    for a, b in runs(lambda r: r["sharp"] < ref["sharp_lo"] * 0.8, 1.5):
        flags.append({"type": "blurry", "start": a, "end": b, "note": "soft / motion blur"})
    for a, b in runs(lambda r: r["jitter"] > ref["jitter_hi"], 1):
        flags.append({"type": "shaky", "start": a, "end": b, "note": "strong jitter / prop wash"})
    # crash / disarm: big hit, then static to the end of clip
    if n > rate * 4:
        tail_static = all(r["static"] for r in rows[-int(rate * 2):])
        if tail_static:
            k = n - int(rate * 2)
            while k > 0 and rows[k]["static"]:
                k -= 1
            window = rows[max(0, k - int(rate * 2)): k + 1]
            if window and max(r["action"] for r in window) > ref["action_hi"]:
                flags.append({"type": "crash?", "start": rows[max(0, k - 2)]["t"], "end": rows[-1]["t"],
                              "note": "big hit then no movement: crash or hard landing"})

    # segments: local regions above a clip-aware threshold
    thr = max(pct(sc, 60), 25.0)
    segs = []
    for a, b in runs(lambda r: r["score_s"] >= thr and not r["static"], min_len):
        t = a
        while t < b - 0.01:
            e = min(b, t + max_len)
            if e - t >= min_len:
                i0, i1 = int(t * rate), max(int(t * rate) + 1, int(e * rate))
                seg_rows = rows[i0:i1]
                segs.append({
                    "start": round(t, 2), "end": round(e, 2),
                    "score": round(float(np.mean([r["score_s"] for r in seg_rows])), 1),
                    "peak": round(float(max(r["score_s"] for r in seg_rows)), 1),
                    "action": round(float(np.mean([r["action"] for r in seg_rows])) * 100, 2),
                    "jitter": round(float(np.mean([r["jitter"] for r in seg_rows])), 2),
                })
            t = e
    segs.sort(key=lambda s: -s["score"])
    c["flags"] = flags
    c["segments"] = segs[:8]
    usable = sum(1 for r in rows if not r["static"] and r["bright"] >= 0.08) / rate
    c["stats"] = {
        "usable_sec": round(usable, 1),
        "mean_score": round(float(np.mean(sc)) if n else 0, 1),
        "best_segment": segs[0]["score"] if segs else 0,
    }


def contact_sheet(c, thumbs, path, cols=6):
    if not thumbs:
        return
    tw, th = thumbs[0][1].size
    tw2 = 320
    th2 = int(th * tw2 / tw)
    label_h = 26
    rows_n = (len(thumbs) + cols - 1) // cols
    head = 44
    sheet = Image.new("RGB", (cols * tw2, head + rows_n * (th2 + label_h)), (18, 18, 18))
    d = ImageDraw.Draw(sheet)
    font = load_font(20)
    small = load_font(17)
    d.text((10, 10), f"{c['name']}  |  {fmt_t(c['info']['duration'])}  |  "
           f"{c['info']['width']}x{c['info']['height']} {c['info']['fps']:.0f}fps", fill=(240, 240, 240), font=font)
    rate_rows = {r["t"]: r for r in c["rows"]}
    times = sorted(rate_rows)
    bad = [(f["start"], f["end"], f["type"]) for f in c["flags"]]
    for i, (t, im) in enumerate(thumbs):
        x = (i % cols) * tw2
        y = head + (i // cols) * (th2 + label_h)
        sheet.paste(im.resize((tw2, th2)), (x, y))
        near = min(times, key=lambda k: abs(k - t)) if times else None
        sc = rate_rows[near]["score_s"] if near is not None else 0
        tag = next((b[2] for b in bad if b[0] <= t <= b[1]), "")
        col = (90, 200, 90) if sc >= 50 else (220, 190, 60) if sc >= 30 else (200, 80, 80)
        d.rectangle([x, y + th2, x + tw2 - 1, y + th2 + label_h - 1], fill=(30, 30, 30))
        d.rectangle([x, y + th2 + label_h - 5, x + int((tw2 - 1) * min(sc, 100) / 100), y + th2 + label_h - 1],
                    fill=col)
        d.text((x + 6, y + th2 + 2), f"{fmt_t(t)}  s{sc:.0f} {tag}", fill=(235, 235, 235), font=small)
    sheet.save(path, quality=82)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder")
    ap.add_argument("--out")
    ap.add_argument("--rate", type=float, default=4.0, help="samples per second")
    ap.add_argument("--sheet-frames", type=int, default=36)
    ap.add_argument("--keep-goggles-dupes", action="store_true",
                    help="also analyze goggles clips that have an O4 copy of the same flight")
    ap.add_argument("--min-duration", type=float, default=3.0, help="skip clips shorter than this")
    a = ap.parse_args()

    folder = os.path.abspath(a.folder)
    out = os.path.abspath(a.out or os.path.join(folder, "_fpv"))
    os.makedirs(os.path.join(out, "sheets"), exist_ok=True)
    vids = list_videos(folder) if os.path.isdir(folder) else [folder]
    if not vids:
        sys.exit(f"No videos in {folder}")
    pairs_p = os.path.join(folder, "pairs.json")
    if os.path.isdir(folder) and os.path.exists(pairs_p) and not a.keep_goggles_dupes:
        with open(pairs_p, encoding="utf-8") as f:
            dup = {os.path.normcase(os.path.abspath(p["goggles"])) for p in json.load(f)}
        before = len(vids)
        vids = [v for v in vids if os.path.normcase(os.path.abspath(v)) not in dup]
        if before != len(vids):
            print(f"Skipping {before - len(vids)} goggles clips that have a better O4 copy (pairs.json)")

    clips = []
    for i, v in enumerate(vids, 1):
        info = probe(v)
        if not info or info["duration"] < a.min_duration:
            print(f"[{i}/{len(vids)}] skip {os.path.basename(v)} (no video or too short)")
            continue
        print(f"[{i}/{len(vids)}] {os.path.basename(v)}  {fmt_t(info['duration'])}", flush=True)
        rows, thumbs = measure(v, info, a.rate, a.sheet_frames)
        if len(rows) < 3:
            continue
        eff_rate = info["fps"] / max(2, int(round(info["fps"] / a.rate)))
        derive(rows, eff_rate)
        rel = os.path.relpath(v, folder) if os.path.isdir(folder) else os.path.basename(v)
        name = os.path.splitext(rel)[0].replace(os.sep, "__")
        clips.append({"name": name, "path": v, "info": info, "rate": round(eff_rate, 4), "rows": rows,
                      "_thumbs": thumbs})

    ref = score_all(clips, a.rate)
    for c in clips:
        flags_and_segments(c, c["rate"], ref)
        c["sheet"] = os.path.join(out, "sheets", c["name"] + ".jpg")
        contact_sheet(c, c.pop("_thumbs"), c["sheet"])

    clips.sort(key=lambda c: -c["stats"]["best_segment"])
    with open(os.path.join(out, "analysis.json"), "w", encoding="utf-8") as f:
        json.dump({"folder": folder, "rate": a.rate, "ref": ref, "clips": clips}, f)

    total = sum(c["info"]["duration"] for c in clips)
    usable = sum(c["stats"]["usable_sec"] for c in clips)
    lines = [f"# FPV analysis: {folder}", "",
             f"{len(clips)} clips, {fmt_t(total)} total, ~{fmt_t(usable)} usable (moving, not dark).", "",
             "Score 0-100: action + camera motion + sharpness, minus shake and bad exposure. "
             "It is relative to THIS batch.", "",
             "| # | clip | length | best seg | mean | top segments (start-end score) | flags | sheet |",
             "|---|---|---|---|---|---|---|---|"]
    for i, c in enumerate(clips, 1):
        segs = ", ".join(f"{fmt_t(s['start'])}-{fmt_t(s['end'])} ({s['score']:.0f})" for s in c["segments"][:3])
        fl = ", ".join(sorted({f["type"] for f in c["flags"]})) or "-"
        lines.append(f"| {i} | {c['name']} | {fmt_t(c['info']['duration'])} | {c['stats']['best_segment']:.0f} | "
                     f"{c['stats']['mean_score']:.0f} | {segs or '-'} | {fl} | sheets/{c['name']}.jpg |")
    with open(os.path.join(out, "summary.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print(f"\nDone. Read {os.path.join(out, 'summary.md')}")


if __name__ == "__main__":
    main()
