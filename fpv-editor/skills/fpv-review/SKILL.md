---
name: fpv-review
description: Watch and rate a folder of FPV drone / DJI goggles footage. Measures every clip (action, camera motion, shake, sharpness, exposure), makes labeled contact sheets, looks at them, finds the best moments and the bad parts, and proposes video ideas for the channel. Use when the user points at raw drone footage, says "olha os videos de hoje", asks which clips are good, or wants to start an edit.
argument-hint: <footage folder>
---

# FPV footage review

Goal: turn a pile of raw flights into a ranked list of moments the editor (fpv-edit skill) can cut.
Claude cannot play video. It sees stills. So: the script measures motion between real consecutive
frames, then Claude looks at contact sheets and zoom strips. Together this is close to watching.

`SCRIPTS` = `${CLAUDE_PLUGIN_ROOT}/scripts` (or `../../scripts` from this skill's base directory).
`PY` = `~/.fpv-editor/venv/Scripts/python.exe` (Windows) or `~/.fpv-editor/venv/bin/python`.
If `PY` is missing, run the fpv-setup skill first.

## 1. Context

- Read `~/.fpv-editor/channel.md` (taste, formats tried, what works). Use it in every judgment.
- Footage folder = the argument, normally a library day folder `<library>/<YYYY-MM-DD>`.
- Footage still on the goggles SD card or on the drone (O4)? Run the fpv-ingest skill FIRST.
  Never analyze from the card or the drone.
- None given: use the newest day folder in the library (`library:` in channel.md), or ask.
- A day folder with `pairs.json`: the analysis skips goggles clips that have an O4 copy. Moments
  must point at the O4 file.

## 2. Measure

`PY SCRIPTS/analyze.py "<folder>"` → writes `<folder>/_fpv/`: `summary.md`, `analysis.json`,
`sheets/<clip>.jpg`. Runs at roughly 10-30x real time. More than ~30 min of footage: run it in the
background and tell the user.

Do not read `analysis.json` whole (it is big). Read `summary.md`. Use `analysis.json` only with a
small script when you need numbers for one clip.

## 3. Look

- Open the sheet of every clip that has a best segment ≥ 30, and at least the top 12. Under every
  thumbnail: time, score `sNN` (green ≥ 50, yellow ≥ 30, red), and a flag word if any.
- For each candidate moment, zoom in: `PY SCRIPTS/frames.py "<video>" <start> <end> --n 8` → a strip
  of 8 frames. Use it to set exact in/out points (start just before the action, end just after).
- Scores are relative to this batch and blind to meaning. Your eyes decide. The numbers find
  candidates and catch problems you cannot see in stills (shake, speed).

### FPV judgment rubric

Good (keep): proximity (close to trees, walls, people, objects), gaps and window/door passes,
dives and power loops with a clear subject, fast low lines, smooth long arcs, chasing something,
golden light, reveals (pass an obstacle → big view), near misses, a crash with a story.

Bad (cut): on the ground / arming / landing, hovering with no subject, sky-only or ground-only,
DJI signal breakup (blocks, frozen frames, pixelation), strong jitter/jello, blur in dark places,
blown sky, repeated same line, OSD junk if the file has OSD burned in.

Tiny whoop (Meteor75) footage: the value is proximity and flow indoors / around people and things.
Speed reads as fast because things are close. Smooth flow > tricks.

## 4. Optional: Gemini second opinion

Only if `GEMINI_API_KEY` is set and the user agrees (it uploads footage to Google):
`PY SCRIPTS/gemini_review.py "<video>" --start S --end E --json "<folder>/_fpv/gemini/<clip>.json"`
Use it on the top 3-5 clips. Gemini sees motion and audio for real. Where you and Gemini disagree,
say so; look again with frames.py.

## 5. Write results

`<folder>/_fpv/moments.json`:
```json
{"folder": "...", "moments": [
  {"id": "m01", "src": "<abs path>", "in": 12.4, "out": 17.9, "rating": 5,
   "tags": ["gap", "proximity", "hook"], "what": "through the tree gap at full speed",
   "use_for": ["short", "long"]}
], "bad": [{"src": "...", "start": 0, "end": 9.5, "why": "on the ground"}]}
```
Rating 1-5: 5 = could open a video, 4 = strong, 3 = filler for long videos only. Do not list 1-2.
Mark the 1-3 best "hook" moments (the first second of a Short).

`<folder>/_fpv/review.md` (pt-BR, short): story of the day in 2 lines, top moments table, what went
wrong in the footage (to fly better next time: e.g. "too much hover", "ND filter missing, sky
blown"), and 2-3 video ideas, each with format, length, moments, music mood, title idea. Lean on
`channel.md`: repeat what worked, test one new thing per video.

## 6. Hand off

Tell the user: N clips, how many usable minutes, the 3 best moments (clip + time), the ideas. Ask
which idea to cut. Then use the fpv-edit skill.
