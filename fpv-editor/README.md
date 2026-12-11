# fpv-editor (Claude Code plugin)

AI editor for FPV drone / DJI goggles footage. Claude measures every clip, looks at contact sheets,
picks the best moments, cuts them on the music beat and renders on the GPU (NVENC).

## Skills

| skill | what |
|---|---|
| `/fpv-editor:fpv-setup` | install / check Python venv, ffmpeg, NVENC, Node (titles) |
| `/fpv-editor:fpv-ingest` | copy from the goggles SD card and the O4 air unit to the PC library (never deletes) |
| `/fpv-editor:fpv-review <folder>` | analyze footage, rate moments, propose video ideas |
| `/fpv-editor:fpv-edit <folder>` | edit plan → beat-synced render → QA → critic → learn from your rating |
| `/fpv-editor:fpv-critic <video>` | strict second opinion on a rendered edit: score + fixes to the plan |

Channel memory (taste, formats tried, results): `~/.fpv-editor/channel.md`.

## Install on the Windows PC

1. Install Git and GitHub CLI, log in to GitHub (private repo):
   `winget install -e --id Git.Git` · `winget install -e --id GitHub.cli` · `gh auth login`
2. Install Claude Code and log in with the same Claude account.
3. In Claude Code:
   ```
   /plugin marketplace add pdrohm/fpv-editor
   /plugin install fpv-editor@pedro-fpv
   ```
4. Restart Claude Code, then run `/fpv-editor:fpv-setup`.
5. Updates: `/plugin marketplace update pedro-fpv`.

## Scripts (usable without Claude)

```
python scripts/ingest.py --find                         # find goggles SD / O4 drive
python scripts/ingest.py --src E:\DCIM goggles --src F:\DCIM o4 --library D:\FPV
python scripts/analyze.py D:\FPV\2026-12-05            # -> _fpv/summary.md + sheets
python scripts/make_title.py title --text "..." --sub "..." --aspect 9:16 --out title.mov
python scripts/frames.py  D:\fpv\...\DJI_0012.mp4 30 38 # zoom strip
python scripts/beats.py   music.mp3                     # BPM + beat grid
python scripts/render.py  edit.json [--preview|--dry-run]
python scripts/critic_pack.py out.mp4                   # evidence for the critic: hook, cuts, safe zone, loudness
python scripts/gemini_review.py clip.mp4 --start 30 --end 45   # optional, needs GEMINI_API_KEY
```
Needs: Python 3.10+, ffmpeg, `pip install numpy pillow`, Node.js 22+ for titles
(optional: librosa, google-genai).

Bundled: Anton + Space Mono fonts (SIL OFL, licenses in `templates/hyperframes/fonts/`),
GSAP 3.14 (GreenSock standard license) in `templates/hyperframes/vendor/`.
