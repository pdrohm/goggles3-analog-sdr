#!/usr/bin/env python3
"""Copy footage from the goggles SD card / the O4 air unit to the PC library. Never deletes the source.

Library layout:  <library>/<YYYY-MM-DD>/<label>/<file>
  label = "goggles" (DJI Goggles DVR, what you saw live, 1080p, maybe with OSD)
          "o4"      (recorded on the air unit: higher quality, the MASTER for edits)
Copies videos + their sidecars (.SRT telemetry, .OSD, .LRF). Copy goes to *.part then rename;
size is verified (and SHA-256 with --hash). Files already in the library with the same size are skipped.
Writes <library>/<date>/ingest.json and pairs.json (goggles <-> o4 files of the same flight).

Usage:
  python ingest.py --src E:\\DCIM goggles --src F:\\DCIM o4 --library D:\\FPV [--hash] [--dry-run]
  python ingest.py --find            # list drives / mounts that look like DJI media
"""
import argparse
import datetime as dt
import hashlib
import json
import os
import platform
import shutil
import string
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import VIDEO_EXT, fmt_t, probe  # noqa: E402

SIDECAR_EXT = {".srt", ".osd", ".lrf", ".lrv"}


def candidate_roots():
    if platform.system() == "Windows":
        return [f"{d}:\\" for d in string.ascii_uppercase if os.path.exists(f"{d}:\\")]
    roots = []
    for base in ("/Volumes", "/media", f"/media/{os.environ.get('USER', '')}", "/run/media"):
        if os.path.isdir(base):
            roots += [os.path.join(base, d) for d in os.listdir(base)]
    return roots


def find_media():
    hits = []
    for root in candidate_roots():
        for sub in ("DCIM", ""):
            p = os.path.join(root, sub)
            if not os.path.isdir(p):
                continue
            n = 0
            for r, dirs, files in os.walk(p):
                dirs[:] = [d for d in dirs if not d.startswith(".")]
                n += sum(1 for f in files if os.path.splitext(f)[1].lower() in VIDEO_EXT)
                if r.count(os.sep) - p.count(os.sep) > 2:
                    dirs[:] = []
            if n:
                hits.append((p, n))
                break
    return hits


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(8 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def clip_date(path, info):
    ct = (info or {}).get("creation_time")
    if ct:
        try:
            return dt.datetime.fromisoformat(ct.replace("Z", "+00:00")).astimezone()
        except ValueError:
            pass
    return dt.datetime.fromtimestamp(os.path.getmtime(path))


def collect(src):
    vids, side = [], {}
    for r, dirs, files in os.walk(src):
        dirs[:] = [d for d in dirs if not d.startswith(".")]
        for f in files:
            if f.startswith("._"):
                continue
            ext = os.path.splitext(f)[1].lower()
            full = os.path.join(r, f)
            if ext in VIDEO_EXT and ext != ".lrv":
                vids.append(full)
            elif ext in SIDECAR_EXT:
                side.setdefault(os.path.splitext(full)[0].lower(), []).append(full)
    return sorted(vids), side


def copy_one(src, dst, do_hash, dry):
    if os.path.exists(dst) and os.path.getsize(dst) == os.path.getsize(src):
        return "skip"
    if dry:
        return "would copy"
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    part = dst + ".part"
    shutil.copy2(src, part)
    if os.path.getsize(part) != os.path.getsize(src):
        os.remove(part)
        raise IOError(f"size mismatch: {src}")
    if do_hash and sha256(part) != sha256(src):
        os.remove(part)
        raise IOError(f"hash mismatch: {src}")
    os.replace(part, dst)
    return "copied"


def pair(day_entries):
    """Match goggles and o4 clips of the same flight: start times close and similar length."""
    g = [e for e in day_entries if e["label"] == "goggles"]
    o = [e for e in day_entries if e["label"] == "o4"]
    pairs, used = [], set()
    for a in g:
        best, bd = None, 1e9
        for b in o:
            if b["dest"] in used:
                continue
            dtime = abs(a["start_ts"] - b["start_ts"])
            dlen = abs(a["duration"] - b["duration"])
            if dtime < 120 and dlen < max(5, 0.15 * max(a["duration"], b["duration"])) and dtime + dlen < bd:
                best, bd = b, dtime + dlen
        if best:
            used.add(best["dest"])
            pairs.append({"goggles": a["dest"], "o4": best["dest"], "use": best["dest"]})
    return pairs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", nargs=2, action="append", metavar=("PATH", "LABEL"), default=[])
    ap.add_argument("--library")
    ap.add_argument("--hash", action="store_true", help="verify SHA-256 (slower, safest)")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--find", action="store_true")
    a = ap.parse_args()

    if a.find:
        hits = find_media()
        for p, n in hits:
            print(f"{p}\t{n} videos")
        if not hits:
            print("No DJI media found. Insert the goggles SD card / connect the O4 by USB-C.")
        return
    if not a.src or not a.library:
        ap.error("--src PATH LABEL (one or more) and --library are required")

    lib = os.path.abspath(a.library)
    plan = []
    for src, label in a.src:
        vids, side = collect(src)
        print(f"{src} [{label}]: {len(vids)} videos")
        for v in vids:
            info = probe(v)
            when = clip_date(v, info)
            day = when.strftime("%Y-%m-%d")
            dest = os.path.join(lib, day, label, os.path.basename(v))
            files = [(v, dest)] + [(s, os.path.join(lib, day, label, os.path.basename(s)))
                                   for s in side.get(os.path.splitext(v)[0].lower(), [])]
            plan.append({"label": label, "day": day, "src": v, "dest": dest, "files": files,
                         "duration": (info or {}).get("duration", 0), "start_ts": when.timestamp(),
                         "res": f"{(info or {}).get('width')}x{(info or {}).get('height')}"})

    need = sum(os.path.getsize(s) for p in plan for s, d in p["files"]
               if not (os.path.exists(d) and os.path.getsize(d) == os.path.getsize(s)))
    os.makedirs(lib, exist_ok=True)
    free = shutil.disk_usage(lib).free
    print(f"To copy: {need / 1e9:.1f} GB, free on library disk: {free / 1e9:.1f} GB")
    if need > free * 0.95:
        sys.exit("ERROR: not enough free space on the library disk")

    counts = {"copied": 0, "skip": 0, "would copy": 0}
    for i, p in enumerate(plan, 1):
        for s, d in p["files"]:
            r = copy_one(s, d, a.hash, a.dry_run)
            if s == p["src"]:
                counts[r] += 1
                print(f"[{i}/{len(plan)}] {r:10s} {p['label']:8s} {os.path.basename(s)} "
                      f"{fmt_t(p['duration'])} {p['res']}", flush=True)
    if a.dry_run:
        print(counts)
        return

    for day in sorted({p["day"] for p in plan}):
        entries = [{k: v for k, v in p.items() if k != "files"} for p in plan if p["day"] == day]
        logp = os.path.join(lib, day, "ingest.json")
        old = []
        if os.path.exists(logp):
            with open(logp, encoding="utf-8") as f:
                old = json.load(f).get("clips", [])
        merged = {e["dest"]: e for e in old + entries}
        with open(logp, "w", encoding="utf-8") as f:
            json.dump({"day": day, "clips": list(merged.values())}, f, indent=1)
        pairs = pair(list(merged.values()))
        with open(os.path.join(lib, day, "pairs.json"), "w", encoding="utf-8") as f:
            json.dump(pairs, f, indent=1)
        print(f"{day}: {len(merged)} clips, {len(pairs)} goggles<->o4 pairs -> {os.path.join(lib, day)}")
    print(counts, "\nSource files were NOT deleted.")


if __name__ == "__main__":
    main()
