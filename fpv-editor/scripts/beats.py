#!/usr/bin/env python3
"""Find the beat grid of a music file (for cutting on the beat).

Uses librosa when installed; otherwise a numpy spectral-flux tracker that is
good enough for electronic / rock music with a clear pulse.

Usage:
  python beats.py <music> [--start 0] [--json beats.json]
Prints BPM and writes {"bpm":..,"beats":[sec,..],"downbeats":[..]}.
"""
import argparse
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import need  # noqa: E402

import numpy as np  # noqa: E402

SR = 22050
HOP = 512
# spectral flux fires before the attack (the window sees it early); measured on click tracks
LATENCY = 0.056


def load_audio(path):
    raw = subprocess.run([need("ffmpeg"), "-v", "error", "-i", path, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"],
                         check=True, capture_output=True).stdout
    return np.frombuffer(raw, np.float32)


def onset_env(y):
    n_fft = 2048
    n = 1 + (len(y) - n_fft) // HOP
    if n < 10:
        return np.zeros(1)
    win = np.hanning(n_fft).astype(np.float32)
    frames = np.lib.stride_tricks.as_strided(y, shape=(n, n_fft), strides=(y.strides[0] * HOP, y.strides[0]))
    mag = np.log1p(10 * np.abs(np.fft.rfft(frames * win, axis=1)))
    flux = np.maximum(0, np.diff(mag, axis=0)).sum(axis=1)
    flux = np.concatenate([[0], flux])
    flux -= np.convolve(flux, np.ones(16) / 16, mode="same")
    flux = np.maximum(flux, 0)
    return flux / (flux.max() + 1e-9)


def track(env):
    fps = SR / HOP
    ac = np.correlate(env, env, mode="full")[len(env) - 1:]
    lags = np.arange(len(ac))
    bpm = 60 * fps / np.maximum(lags, 1)
    ok = (bpm >= 70) & (bpm <= 180)
    weight = np.exp(-0.5 * (np.log2(np.maximum(bpm, 1) / 120) / 0.9) ** 2)
    cand = np.where(ok, ac * weight, -1)
    lag = int(np.argmax(cand))
    # refine with sub-frame precision
    if 1 <= lag < len(ac) - 1:
        a, b, c = ac[lag - 1], ac[lag], ac[lag + 1]
        lag_f = lag + 0.5 * (a - c) / (a - 2 * b + c + 1e-9)
    else:
        lag_f = float(lag)
    period = lag_f
    best, best_off = -1, 0
    for off in np.linspace(0, period, 64, endpoint=False):
        idx = (off + np.arange(0, len(env) / period) * period).astype(int)
        idx = idx[idx < len(env)]
        s = env[idx].sum()
        if s > best:
            best, best_off = s, off
    beats = (best_off + np.arange(0, len(env) / period) * period) / fps + LATENCY
    return 60 * fps / period, beats


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("music")
    ap.add_argument("--start", type=float, default=0.0, help="music start offset; beats are made relative to it")
    ap.add_argument("--json")
    a = ap.parse_args()
    try:
        import librosa  # type: ignore
        y, sr = librosa.load(a.music, sr=SR, mono=True)
        tempo, frames = librosa.beat.beat_track(y=y, sr=sr, hop_length=HOP)
        beats = librosa.frames_to_time(frames, sr=sr, hop_length=HOP)
        bpm = float(np.atleast_1d(tempo)[0])
        engine = "librosa"
    except ImportError:
        bpm, beats = track(onset_env(load_audio(a.music)))
        engine = "numpy"
    beats = [round(float(b) - a.start, 3) for b in beats if b >= a.start]
    res = {"bpm": round(float(bpm), 1), "engine": engine, "beats": beats, "downbeats": beats[::4]}
    if a.json:
        with open(a.json, "w") as f:
            json.dump(res, f)
    print(f"BPM {res['bpm']} ({engine}), {len(beats)} beats, first at {beats[0] if beats else '-'}s")


if __name__ == "__main__":
    main()
