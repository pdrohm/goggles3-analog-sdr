#!/usr/bin/env python3
"""Render an edit plan (edit.json) to a finished video in ONE encode pass.

GPU: uses NVENC on the RTX PC (h264_nvenc / hevc_nvenc), VideoToolbox on a
Mac, libx264 as a fallback.

edit.json:
{
  "output": "D:/fpv/out/short-01.mp4",
  "aspect": "9:16",            // 16:9 | 9:16 | 1:1 | 4:5
  "resolution": 1080,          // short side in px (1080, 1440, 2160)
  "fps": 60,
  "encoder": null,             // optional: h264_nvenc | hevc_nvenc | libx264 ...
  "grade": {"saturation": 1.12, "contrast": 1.05, "gamma": 1.0, "sharpen": 0.4, "lut": null},
  "music": {"path": "D:/music/track.mp3", "start": 0.0, "volume": 1.0, "fade_out": 2.0},
  "snap_to_beats": true,       // move cut points onto the beat grid of the music
  "cut_every": 2,              // cut every N beats (1 = fast, 4 = slow)
  "end_fade": 0.6,             // fade to black at the end (sec)
  "clips": [
    {"src": "D:/fpv/day1/DJI_0001.mp4", "in": 12.5, "out": 18.0, "speed": 1.0, "focus_x": 0.5,
     "note": "gap through trees"}
  ],
  "texts": [ {"text": "FIRST TRY", "start": 0, "end": 2.2, "pos": "top", "size": 0.07} ],
  "overlays": [ {"path": "title.mov", "start": 0}, {"path": "end.mov", "start": "end"} ]
}
"texts" = quick static text (Pillow). "overlays" = animated alpha .mov from make_title.py
(start in seconds, or "end" to finish with the video).
Usage:
  python render.py edit.json [--dry-run] [--preview]   (--preview = 540p fast draft)
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import ENCODERS, fmt_t, load_font, need, pick_encoder, probe  # noqa: E402

ASPECTS = {"16:9": 16 / 9, "9:16": 9 / 16, "1:1": 1.0, "4:5": 4 / 5, "4:3": 4 / 3}


def out_size(aspect, short):
    a = ASPECTS[aspect]
    if a >= 1:
        w, h = short * a, short
    else:
        w, h = short, short / a
    return int(round(w / 2) * 2), int(round(h / 2) * 2)


def load_beats(music, start):
    here = os.path.dirname(os.path.abspath(__file__))
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        path = tf.name
    try:
        subprocess.run([sys.executable, os.path.join(here, "beats.py"), music, "--start", str(start), "--json", path],
                       check=True)
        with open(path) as f:
            return json.load(f)
    finally:
        os.unlink(path)


def snap(clips, beats, every, min_len=0.6):
    """Change each clip's out point so every cut lands on the beat grid. Never extends past the source."""
    grid = [b for b in beats["beats"] if b > 0][:: max(1, every)]
    if not grid:
        return
    t = 0.0
    for c in clips:
        sp = c.get("speed", 1.0)
        want = t + (c["out"] - c["in"]) / sp
        room = t + (c["_src_dur"] - c["in"]) / sp
        cands = [b for b in grid if b >= t + min_len and b <= room]
        if cands:
            end = min(cands, key=lambda b: abs(b - want))
            c["out"] = round(c["in"] + (end - t) * sp, 3)
            c["_snapped"] = True
        t += (c["out"] - c["in"]) / sp


def text_png(txt, W, H, size, pos, path):
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    font = load_font(max(18, int(H * size)))
    lines = txt.split("\n")
    stroke = max(2, int(H * size * 0.08))
    boxes = [d.textbbox((0, 0), ln, font=font, stroke_width=stroke) for ln in lines]
    lh = max(b[3] - b[1] for b in boxes) * 1.15
    total = lh * len(lines)
    y0 = {"top": H * 0.12, "center": (H - total) / 2, "bottom": H * 0.72 - total}.get(pos, H * 0.12)
    for i, (ln, b) in enumerate(zip(lines, boxes)):
        x = (W - (b[2] - b[0])) / 2
        d.text((x, y0 + i * lh), ln, font=font, fill=(255, 255, 255, 255), stroke_width=stroke,
               stroke_fill=(0, 0, 0, 255))
    im.save(path)


def build(plan, preview=False):
    W, H = out_size(plan.get("aspect", "16:9"), 540 if preview else int(plan.get("resolution", 1080)))
    fps = float(plan.get("fps", 60))
    A = W / H
    clips = plan["clips"]
    for c in clips:
        info = probe(c["src"])
        if not info:
            sys.exit(f"ERROR: not a video: {c['src']}")
        c["_src_dur"] = info["duration"]
        c["in"] = max(0.0, float(c["in"]))
        c["out"] = min(float(c["out"]), info["duration"])
        if c["out"] - c["in"] < 0.2:
            sys.exit(f"ERROR: clip too short after limits: {c}")

    music = plan.get("music")
    if music and plan.get("snap_to_beats"):
        snap(clips, load_beats(music["path"], float(music.get("start", 0))), int(plan.get("cut_every", 2)))

    args, filt = [], []
    for i, c in enumerate(clips):
        args += ["-ss", f"{c['in']:.3f}", "-t", f"{c['out'] - c['in']:.3f}", "-i", c["src"]]
        sp = float(c.get("speed", 1.0))
        fx = min(1.0, max(0.0, float(c.get("focus_x", 0.5))))
        fy = min(1.0, max(0.0, float(c.get("focus_y", 0.5))))
        filt.append(
            f"[{i}:v]setpts=(PTS-STARTPTS)/{sp},fps={fps},"
            f"crop=w='min(iw,ih*{A:.6f})':h='min(ih,iw/{A:.6f})':x='(iw-ow)*{fx}':y='(ih-oh)*{fy}',"
            f"scale={W}:{H}:flags=lanczos,setsar=1,format=yuv420p[v{i}]")
    n = len(clips)
    filt.append("".join(f"[v{i}]" for i in range(n)) + f"concat=n={n}:v=1:a=0[vc]")
    total = sum((c["out"] - c["in"]) / float(c.get("speed", 1.0)) for c in clips)

    g = plan.get("grade") or {}
    chain = []
    if g.get("lut"):
        lut = g["lut"].replace("\\", "/").replace(":", "\\:")
        chain.append(f"lut3d='{lut}'")
    eq = []
    for k in ("saturation", "contrast", "gamma", "brightness"):
        if k in g and g[k] is not None:
            eq.append(f"{k}={g[k]}")
    if eq:
        chain.append("eq=" + ":".join(eq))
    if g.get("sharpen"):
        chain.append(f"unsharp=5:5:{float(g['sharpen']):.2f}")
    ef = float(plan.get("end_fade", 0.6))
    if ef > 0:
        chain.append(f"fade=t=out:st={max(0, total - ef):.3f}:d={ef}")
    last = "vc"
    if chain:
        filt.append(f"[vc]{','.join(chain)}[vg]")
        last = "vg"

    tmp = tempfile.mkdtemp(prefix="fpv_txt_")
    idx = n
    if music:
        args += ["-ss", f"{float(music.get('start', 0)):.3f}", "-i", music["path"]]
        mi = idx
        idx += 1
    for k, t in enumerate(plan.get("texts", []) or []):
        png = os.path.join(tmp, f"t{k}.png")
        text_png(t["text"], W, H, float(t.get("size", 0.065)), t.get("pos", "top"), png)
        args += ["-i", png]
        filt.append(f"[{last}][{idx}:v]overlay=0:0:enable='between(t,{t['start']},{t['end']})'[o{k}]")
        last = f"o{k}"
        idx += 1
    for k, ov in enumerate(plan.get("overlays", []) or []):
        # animated overlays with alpha (make_title.py -> .mov ProRes 4444)
        oinfo = probe(ov["path"])
        if not oinfo:
            sys.exit(f"ERROR: overlay not found: {ov['path']}")
        st = ov.get("start", 0)
        st = max(0.0, total - oinfo["duration"]) if st == "end" else float(st)
        args += ["-i", ov["path"]]
        filt.append(f"[{idx}:v]setpts=PTS-STARTPTS+{st:.3f}/TB,scale={W}:{H},format=yuva420p[ovs{k}];"
                    f"[{last}][ovs{k}]overlay=0:0:eof_action=pass:format=auto[ov{k}]")
        last = f"ov{k}"
        idx += 1
    if last != "vc":
        filt.append(f"[{last}]format=yuv420p[vout]")
        last = "vout"
    maps = ["-map", f"[{last}]"]
    if music:
        fo = float(music.get("fade_out", 2.0))
        filt.append(f"[{mi}:a]atrim=0:{total:.3f},asetpts=PTS-STARTPTS,volume={music.get('volume', 1.0)},"
                    f"afade=t=out:st={max(0, total - fo):.3f}:d={fo}[aout]")
        maps += ["-map", "[aout]", "-c:a", "aac", "-b:a", "256k"]
    return W, H, fps, total, args, ";".join(filt), maps


def qa_sheet(video, total):
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.splitext(video)[0] + ".sheet.jpg"
    subprocess.run([sys.executable, os.path.join(here, "frames.py"), video, "0.2", f"{max(0.3, total - 0.3):.2f}",
                    "--n", "12", "--cols", "6", "--width", "320", "--out", out], check=True)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("plan")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--preview", action="store_true", help="fast 540p draft")
    a = ap.parse_args()
    with open(a.plan, encoding="utf-8") as f:
        plan = json.load(f)
    W, H, fps, total, inputs, fc, maps = build(plan, a.preview)
    out = plan["output"]
    if a.preview:
        out = os.path.splitext(out)[0] + ".preview.mp4"
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    enc_name, enc = pick_encoder(plan.get("encoder"))
    if a.preview and "libx264" in enc_name:
        enc = ["-c:v", "libx264", "-preset", "veryfast", "-crf", "24"]
    cmd = [need("ffmpeg"), "-y", "-hide_banner", "-loglevel", "warning", "-stats", *inputs,
           "-filter_complex", fc, *maps, *enc, "-color_range", "tv", "-g", str(int(fps)), "-pix_fmt", "yuv420p",
           "-r", f"{fps}", "-movflags", "+faststart", "-t", f"{total:.3f}", out]
    print(f"{len(plan['clips'])} clips -> {W}x{H} {fps:g}fps, {fmt_t(total)}, encoder {enc_name}", flush=True)
    snapped = sum(1 for c in plan["clips"] if c.get("_snapped"))
    if snapped:
        print(f"{snapped} cuts snapped to the beat", flush=True)
    if a.dry_run:
        print(" ".join(f'"{x}"' if " " in x or ";" in x else x for x in cmd))
        return
    subprocess.run(cmd, check=True)
    # write back the final in/out so the plan matches what was rendered
    final = {k: v for k, v in plan.items()}
    final["clips"] = [{k: v for k, v in c.items() if not k.startswith("_")} for c in plan["clips"]]
    with open(os.path.splitext(out)[0] + ".edit.json", "w", encoding="utf-8") as f:
        json.dump(final, f, indent=2)
    sheet = qa_sheet(out, total)
    print(f"\nOK {out}\nQA sheet: {sheet}")


if __name__ == "__main__":
    main()
