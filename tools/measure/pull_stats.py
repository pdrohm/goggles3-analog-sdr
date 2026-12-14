#!/usr/bin/env python3
"""Pull and summarise the Analog FPV measurement log (build/tinkerglass/patches/0003-measure.patch).

The goggles write one CSV row a second to /data/local/tmp/odji/tg/run/analog-measure.csv while the flag file
/data/local/tmp/odji/tg/run/analog-measure exists. This script (stdlib only) turns the flag on or off, pulls the
file with adb, and prints min/avg/max, histograms and sync-by-signal tables. With matplotlib it also draws a PNG.

  pull_stats.py --serial SERIAL --on            # create the flag file (logging starts within 1 s)
  pull_stats.py --serial SERIAL                 # pull the CSV (and .csv.1) into results/measure/, then summarise
  pull_stats.py --serial SERIAL --off           # remove the flag file
  pull_stats.py --file some.csv [--png out.png] [--from 120 --to 600]   # only summarise a local file

The serial can also come from ANDROID_SERIAL. Every adb step is a step on the goggles: get the owner's approval
first (AGENTS.md section 6). The script only reads, creates or deletes files under /data/local/tmp/odji/tg/run.
"""
import argparse
import csv
import datetime as dt
import math
import os
import subprocess
import sys

RUN = "/data/local/tmp/odji/tg/run"
FLAG = RUN + "/analog-measure"
CSV = RUN + "/analog-measure.csv"
NUMERIC = ["fields_per_s", "synced_pct", "shown_per_s", "lat_ms", "lat_max_ms", "late_rows_pct", "lost_pct",
           "signal_db", "gain", "noise_pct", "ant0_db", "ant1_db", "ant2_db", "ant3_db"]
COUNTERS = ["dropped", "no_buffer", "display_skipped", "display_errors", "restarts"]


def adb(serial, *args, check=True):
    cmd = ["adb"] + (["-s", serial] if serial else []) + list(args)
    return subprocess.run(cmd, check=check, capture_output=True, text=True)


def pull(serial, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    stamp = dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    got = []
    for remote, suffix in ((CSV + ".1", "-1"), (CSV, "")):     # the older part first
        if adb(serial, "shell", "ls", remote, check=False).returncode != 0:
            continue
        local = os.path.join(out_dir, f"analog-measure-{stamp}{suffix}.csv")
        adb(serial, "pull", remote, local)
        got.append(local)
    if not got:
        sys.exit(f"no {CSV} on the goggles: is the flag {FLAG} there, and is analog on?")
    return got


def num(v):
    try:
        x = float(v)
    except (TypeError, ValueError):
        return None
    return None if math.isnan(x) else x


def read(paths, t_from=None, t_to=None):
    rows = []
    for p in paths:
        with open(p, newline="") as f:
            for r in csv.DictReader(f):
                if r.get("wall_s") in (None, "", "wall_s"):
                    continue
                rows.append(r)
    rows.sort(key=lambda r: float(r["wall_s"]))
    if rows and (t_from is not None or t_to is not None):
        t0 = float(rows[0]["wall_s"])
        rows = [r for r in rows if (t_from is None or float(r["wall_s"]) - t0 >= t_from)
                and (t_to is None or float(r["wall_s"]) - t0 <= t_to)]
    return rows


def stats(values):
    v = [x for x in values if x is not None]
    if not v:
        return None
    v.sort()
    pct = lambda q: v[min(len(v) - 1, int(q * (len(v) - 1) + 0.5))]
    return {"n": len(v), "min": v[0], "avg": sum(v) / len(v), "p50": pct(0.5), "p95": pct(0.95), "max": v[-1]}


def histogram(values, width, label):
    v = [x for x in values if x is not None]
    if not v:
        return
    bins = {}
    for x in v:
        b = math.floor(x / width) * width
        bins[b] = bins.get(b, 0) + 1
    most = max(bins.values())
    print(f"\n{label} (bin {width:g})")
    for b in sorted(bins):
        bar = "#" * max(1, round(40 * bins[b] / most))
        print(f"  {b:7.1f} .. {b + width:7.1f}  {bins[b]:6d}  {bar}")


def summary(rows):
    if not rows:
        sys.exit("no rows")
    t0, t1 = float(rows[0]["wall_s"]), float(rows[-1]["wall_s"])
    print(f"rows {len(rows)}, from {dt.datetime.fromtimestamp(t0)} to {dt.datetime.fromtimestamp(t1)} "
          f"({(t1 - t0) / 60:.1f} min)")
    for key in ("standard", "mode", "mhz"):
        counts = {}
        for r in rows:
            counts[r[key]] = counts.get(r[key], 0) + 1
        print(f"{key}: " + ", ".join(f"{k} {n}" for k, n in sorted(counts.items())))
    no_video = sum(1 for r in rows if r["video"] == "0")
    no_colour = sum(1 for r in rows if r["colour"] == "0")
    print(f"seconds without video: {no_video}; without colour lock: {no_colour}")

    print(f"\n{'column':15s} {'n':>6s} {'min':>9s} {'avg':>9s} {'p50':>9s} {'p95':>9s} {'max':>9s}")
    for c in NUMERIC:
        s = stats([num(r.get(c)) for r in rows])
        if s:
            print(f"{c:15s} {s['n']:6d} {s['min']:9.2f} {s['avg']:9.2f} {s['p50']:9.2f} {s['p95']:9.2f} {s['max']:9.2f}")
    print("\ntotals: " + ", ".join(f"{c} {sum(int(num(r.get(c)) or 0) for r in rows)}" for c in COUNTERS))

    histogram([num(r["signal_db"]) for r in rows if r["video"] == "1"], 5, "signal_db, seconds with video")
    histogram([num(r["lat_ms"]) for r in rows], 1, "lat_ms (capture to display, in the viewer)")

    print("\nsync by signal (range): seconds, mean synced %, seconds with synced < 90 %")
    by = {}
    for r in rows:
        s, y = num(r["signal_db"]), num(r["synced_pct"])
        if s is None or y is None:
            continue
        b = math.floor(s / 5) * 5
        by.setdefault(b, []).append(y)
    for b in sorted(by, reverse=True):
        ys = by[b]
        print(f"  {b:5.0f} .. {b + 5:5.0f} dB  {len(ys):6d}  {sum(ys) / len(ys):6.1f}  {sum(1 for y in ys if y < 90):6d}")


def plot(rows, png):
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        print("matplotlib not found: no PNG")
        return
    t0 = float(rows[0]["wall_s"])
    t = [float(r["wall_s"]) - t0 for r in rows]
    series = [("signal_db", "signal (dB, not RSSI)"), ("synced_pct", "synced fields (%)"), ("lat_ms", "latency in viewer (ms)")]
    fig, axes = plt.subplots(len(series), 1, sharex=True, figsize=(10, 7))
    for ax, (col, label) in zip(axes, series):
        ax.plot(t, [num(r[col]) if num(r[col]) is not None else float("nan") for r in rows], linewidth=0.8)
        ax.set_ylabel(label)
    axes[-1].set_xlabel("seconds since first row")
    fig.tight_layout()
    fig.savefig(png, dpi=110)
    print(f"PNG: {png}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--serial", default=os.environ.get("ANDROID_SERIAL"), help="adb serial (or ANDROID_SERIAL)")
    ap.add_argument("--on", action="store_true", help="create the flag file and exit")
    ap.add_argument("--off", action="store_true", help="remove the flag file and exit")
    ap.add_argument("--clear", action="store_true", help="delete the CSV on the goggles after the pull")
    ap.add_argument("--file", nargs="+", help="local CSV file(s): no adb")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "results", "measure"),
                    help="where pulled files go (default results/measure)")
    ap.add_argument("--png", help="write a plot here (needs matplotlib); default: beside the CSV")
    ap.add_argument("--no-png", action="store_true")
    ap.add_argument("--from", dest="t_from", type=float, help="seconds after the first row")
    ap.add_argument("--to", dest="t_to", type=float, help="seconds after the first row")
    a = ap.parse_args()

    if a.on or a.off:
        adb(a.serial, "shell", *(["touch", FLAG] if a.on else ["rm", "-f", FLAG]))
        print(f"flag {'on' if a.on else 'off'}: {FLAG}")
        return
    paths = a.file or pull(a.serial, os.path.normpath(a.out))
    if not a.file:
        print("pulled: " + ", ".join(paths))
        if a.clear:
            adb(a.serial, "shell", "rm", "-f", CSV, CSV + ".1")
    rows = read(paths, a.t_from, a.t_to)
    summary(rows)
    if not a.no_png:
        plot(rows, a.png or os.path.splitext(paths[-1])[0] + ".png")


if __name__ == "__main__":
    main()
