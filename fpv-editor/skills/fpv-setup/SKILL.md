---
name: fpv-setup
description: Set up or check the PC for the fpv-editor plugin (Python venv, ffmpeg, NVIDIA NVENC encoder, optional librosa / Gemini). Use the first time on a new machine, when a fpv-editor script fails with a missing tool, or when the user asks if the PC is ready to edit drone videos.
---

# FPV editor setup

Scripts live in the plugin's `scripts/` folder: `${CLAUDE_PLUGIN_ROOT}/scripts`. If that variable is
not set, it is `../../scripts` from this skill's base directory. Call it `SCRIPTS` below.

The plugin uses its own Python venv so it never touches the system Python:

| OS | venv python (`PY`) |
|---|---|
| Windows | `~/.fpv-editor/venv/Scripts/python.exe` |
| Mac / Linux | `~/.fpv-editor/venv/bin/python` |

## Steps

1. Find a Python 3.10+: Windows `py -3 --version` (or `python --version`), Mac `python3 --version`.
   None on Windows: `winget install -e --id Python.Python.3.12`, then open a new terminal.
2. ffmpeg: `ffmpeg -version`. None on Windows: `winget install -e --id Gyan.FFmpeg` (full build, has
   NVENC). Mac: `brew install ffmpeg`. After winget, PATH changes only in a NEW terminal: tell the
   user to restart Claude Code if `ffmpeg` is still not found.
3. Make the venv if `PY` does not exist: `py -3 -m venv ~/.fpv-editor/venv` (Windows) or
   `python3 -m venv ~/.fpv-editor/venv`.
4. Install: `PY -m pip install -U pip numpy pillow`
   Optional, ask once: `librosa` (better beat sync), `google-genai` (Gemini second opinion).
5. Run `PY SCRIPTS/check_env.py`. It must end with `READY`. On the RTX PC `h264_nvenc` must say OK.
   NVENC fails: update the NVIDIA Studio driver; RTX 50 series needs a 2025+ ffmpeg build.
6. Node.js 22+ for the animated titles (HyperFrames): `node --version`. None or older on Windows:
   `winget install -e --id OpenJS.NodeJS.LTS`. Then warm it up once (downloads the CLI and a
   headless Chrome): `npx --yes hyperframes@0.10.15 doctor`.
7. Make `~/.fpv-editor/channel.md` from `SCRIPTS/../templates/channel.md` if it does not exist.
   This file is the channel memory: taste, formats tried, results. The other skills read it.

Tell the user in short lines what is installed and what is missing.

## Optional: Gemini

Gemini watches real video (motion + sound), Claude sees still frames. For a second opinion on the
best clips the user needs a key from https://aistudio.google.com/apikey set as `GEMINI_API_KEY`
(Windows: `setx GEMINI_API_KEY "..."`, new terminal). Never write the key into a file in the repo.

## Optional: Gyroflow

For footage recorded on the drone (not the goggles DVR) with gyro data, Gyroflow
(https://gyroflow.xyz) gives far better stabilization than any ffmpeg filter. Goggles DVR footage
has no gyro data: skip it there.
