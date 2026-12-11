#!/usr/bin/env python3
"""Check the machine is ready: ffmpeg, Python libs, GPU encoder. Prints fixes."""
import importlib
import os
import platform
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

WIN = platform.system() == "Windows"
ok = True


def line(good, name, fix=""):
    global ok
    ok = ok and good
    print(f"[{'OK ' if good else 'FIX'}] {name}" + ("" if good else f"\n      -> {fix}"))


line(sys.version_info >= (3, 9), f"Python {platform.python_version()}", "install Python 3.11+ (winget install Python.Python.3.12)")
for tool in ("ffmpeg", "ffprobe"):
    line(bool(shutil.which(tool)), tool,
         "winget install Gyan.FFmpeg   (then open a NEW terminal)" if WIN else "brew install ffmpeg")
for mod, pipname in (("numpy", "numpy"), ("PIL", "pillow")):
    try:
        importlib.import_module(mod)
        line(True, pipname)
    except ImportError:
        line(False, pipname, f"{sys.executable} -m pip install {pipname}")
for mod, pipname, why in (("librosa", "librosa", "better beat detection (optional)"),
                          ("google.genai", "google-genai", "Gemini second opinion (optional)")):
    try:
        importlib.import_module(mod)
        print(f"[OK ] {pipname} (optional)")
    except ImportError:
        print(f"[ - ] {pipname} not installed: {why}. {sys.executable} -m pip install {pipname}")

if shutil.which("nvidia-smi"):
    r = subprocess.run(["nvidia-smi", "--query-gpu=name,driver_version,memory.total", "--format=csv,noheader"],
                       capture_output=True, text=True)
    print(f"[OK ] GPU: {r.stdout.strip()}")
elif WIN:
    print("[ - ] nvidia-smi not found: install the NVIDIA Studio driver")

if shutil.which("ffmpeg"):
    from common import ENCODERS, _encoder_works
    names = ["h264_nvenc", "hevc_nvenc"] if not platform.system() == "Darwin" else ["h264_videotoolbox"]
    for n in names + ["libx264"]:
        good = _encoder_works(ENCODERS[n])
        print(f"[{'OK ' if good else ' - '}] encoder {n}")
    if WIN and not _encoder_works(ENCODERS["h264_nvenc"]):
        print("      -> NVENC failed: update the NVIDIA driver and use a recent ffmpeg build (Gyan.FFmpeg).")
print("\nREADY" if ok else "\nNOT READY: fix the lines above")
