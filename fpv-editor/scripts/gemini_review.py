#!/usr/bin/env python3
"""OPTIONAL second opinion: send a clip (or a range of it) to Google Gemini,
which watches real video (motion + audio), not only still frames.

Needs:  pip install google-genai   and   GEMINI_API_KEY in the environment.
Model:  env GEMINI_MODEL (default below). Change it when Google ships a newer one.

Usage:
  python gemini_review.py <video> [--start S --end E] [--prompt "..."] [--json out.json]
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import need  # noqa: E402

DEFAULT_MODEL = os.environ.get("GEMINI_MODEL", "gemini-2.5-pro")

PROMPT = """You are a senior FPV drone video editor for a YouTube channel.
Watch this clip. Return ONLY JSON:
{"overall": 0-10,
 "hook_moment": {"start": sec, "end": sec, "why": "..."},
 "best_moments": [{"start": sec, "end": sec, "score": 0-10, "what": "...", "use_for": "short|long|both"}],
 "bad_parts": [{"start": sec, "end": sec, "problem": "shake|blur|boring|crash|exposure|other", "note": "..."}],
 "story": "one line: what happens in this flight",
 "title_ideas": ["...", "..."],
 "music_mood": "..."}
Times are seconds from the start of THIS file. Be strict: most FPV footage is filler."""


def proxy(src, start, end, path):
    cmd = [need("ffmpeg"), "-v", "error", "-y"]
    if start is not None:
        cmd += ["-ss", str(start)]
    cmd += ["-i", src]
    if end is not None:
        cmd += ["-t", str(end - (start or 0))]
    cmd += ["-vf", "scale=-2:720", "-c:v", "libx264", "-preset", "veryfast", "-crf", "28", "-c:a", "aac",
            "-b:a", "96k", path]
    subprocess.run(cmd, check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("video")
    ap.add_argument("--start", type=float)
    ap.add_argument("--end", type=float)
    ap.add_argument("--prompt")
    ap.add_argument("--json")
    ap.add_argument("--model", default=DEFAULT_MODEL)
    a = ap.parse_args()
    if not os.environ.get("GEMINI_API_KEY"):
        sys.exit("GEMINI_API_KEY is not set. This step is optional; skip it or set the key.")
    try:
        from google import genai  # type: ignore
    except ImportError:
        sys.exit("pip install google-genai")

    client = genai.Client()
    with tempfile.TemporaryDirectory() as tmp:
        p = os.path.join(tmp, "proxy.mp4")
        proxy(a.video, a.start, a.end, p)
        f = client.files.upload(file=p)
        while getattr(f.state, "name", str(f.state)) == "PROCESSING":
            time.sleep(3)
            f = client.files.get(name=f.name)
        resp = client.models.generate_content(
            model=a.model, contents=[f, a.prompt or PROMPT],
            config={"response_mime_type": "application/json"},
        )
        try:
            client.files.delete(name=f.name)
        except Exception:
            pass
    text = resp.text
    try:
        data = json.loads(text)
        if a.start:  # shift times back to the source file
            for key in ("best_moments", "bad_parts"):
                for m in data.get(key, []):
                    m["start"] = round(m["start"] + a.start, 2)
                    m["end"] = round(m["end"] + a.start, 2)
            if isinstance(data.get("hook_moment"), dict):
                data["hook_moment"]["start"] += a.start
                data["hook_moment"]["end"] += a.start
        text = json.dumps(data, indent=2, ensure_ascii=False)
    except (ValueError, TypeError, KeyError):
        pass
    if a.json:
        with open(a.json, "w", encoding="utf-8") as fh:
            fh.write(text)
    print(text)


if __name__ == "__main__":
    main()
