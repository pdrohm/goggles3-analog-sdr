#!/usr/bin/env python3
"""Render an animated, TRANSPARENT title or end-card overlay with HyperFrames.

The overlay is a .mov with alpha. render.py lays it over the footage
(edit.json -> "overlays": [{"path": "...mov", "start": 0}]).

Needs Node.js 22+ (npx). First run downloads the HyperFrames CLI + a headless Chrome.

Usage:
  python make_title.py title   --text "LINHA ENTRE AS ÁRVORES" --sub "METEOR75 · 05.12.2026" \
                               --aspect 9:16 --res 1080 --fps 60 --out title.mov
  python make_title.py endcard --text "@seucanal" --sub "INSCREVA-SE PRA MAIS FPV" --aspect 16:9 --out end.mov
Options: --accent "#ffd400"  --layout top|bottom (default: top for 9:16, bottom for 16:9)  --check
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TPL = os.path.join(HERE, "..", "templates", "hyperframes")
sys.path.insert(0, HERE)
from render import out_size  # noqa: E402

HF_VERSION = os.environ.get("FPV_HYPERFRAMES_VERSION", "0.10.15")


def npx():
    exe = shutil.which("npx") or shutil.which("npx.cmd")
    if not exe:
        sys.exit("ERROR: npx not found. Install Node.js 22+ (Windows: winget install OpenJS.NodeJS.LTS).")
    return exe


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("kind", choices=["title", "endcard"])
    ap.add_argument("--text", required=True)
    ap.add_argument("--sub", default="")
    ap.add_argument("--accent", default="#ffd400")
    ap.add_argument("--aspect", default="16:9")
    ap.add_argument("--res", type=int, default=1080)
    ap.add_argument("--fps", type=int, default=60, choices=[24, 30, 60])
    ap.add_argument("--layout", choices=["top", "bottom"])
    ap.add_argument("--out", required=True)
    ap.add_argument("--check", action="store_true", help="run 'hyperframes check' before render")
    a = ap.parse_args()

    W, H = out_size(a.aspect, a.res)
    layout = a.layout or ("top" if W < H else "bottom")
    out = os.path.abspath(a.out)
    if not out.lower().endswith(".mov"):
        out = os.path.splitext(out)[0] + ".mov"
    os.makedirs(os.path.dirname(out), exist_ok=True)

    work = tempfile.mkdtemp(prefix="fpv_hf_")
    try:
        shutil.copytree(os.path.join(TPL, "fonts"), os.path.join(work, "fonts"))
        shutil.copytree(os.path.join(TPL, "vendor"), os.path.join(work, "vendor"))
        with open(os.path.join(TPL, f"{a.kind}.html"), encoding="utf-8") as f:
            html = f.read()
        html = re.sub(r'data-width="\d+"', f'data-width="{W}"', html, count=1)
        html = re.sub(r'data-height="\d+"', f'data-height="{H}"', html, count=1)
        html = html.replace('content="width=1920, height=1080"', f'content="width={W}, height={H}"')
        # make the declared defaults match this render, so 'check' audits what we really render
        html = html.replace('"default":"bottom","options"', f'"default":"{layout}","options"')
        with open(os.path.join(work, "index.html"), "w", encoding="utf-8") as f:
            f.write(html)
        variables = {"title": a.text, "subtitle": a.sub, "accent": a.accent, "layout": layout}
        vfile = os.path.join(work, "vars.json")
        with open(vfile, "w", encoding="utf-8") as f:
            json.dump(variables, f, ensure_ascii=False)
        hf = [npx(), "--yes", f"hyperframes@{HF_VERSION}"]
        if a.check:
            subprocess.run(hf + ["check"], cwd=work, check=True)
        subprocess.run(hf + ["render", ".", "--format", "mov", "--fps", str(a.fps), "--quality", "delivery",
                             "--variables-file", vfile, "--strict-variables", "--quiet", "--output", out],
                       cwd=work, check=True)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if not os.path.exists(out) or os.path.getsize(out) == 0:
        sys.exit("ERROR: HyperFrames render produced no file")
    print(out)


if __name__ == "__main__":
    main()
