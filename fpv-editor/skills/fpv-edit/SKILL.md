---
name: fpv-edit
description: Cut and render a finished FPV drone video (YouTube Short 9:16 or long 16:9) from reviewed moments - edit plan, cuts on the music beat, color, hook text, GPU render with NVENC, visual QA, then learn from the owner's rating. Use after fpv-review, or when the user asks to edit, cut, render or make a Short / montage / video from drone footage.
argument-hint: <footage folder or moments.json> [format]
---

# FPV edit and render

`SCRIPTS` = `${CLAUDE_PLUGIN_ROOT}/scripts` (or `../../scripts` from this skill's base directory).
`PY` = `~/.fpv-editor/venv/Scripts/python.exe` (Windows) or `~/.fpv-editor/venv/bin/python`.

## 1. Inputs

- `~/.fpv-editor/channel.md`: taste and what worked. Follow it.
- `<folder>/_fpv/moments.json` from fpv-review. Missing: run fpv-review first.
- Music: ask the user for a track file if none was given. Only music they have the rights to use
  (YouTube Audio Library, Epidemic, Artlist, own music). Else YouTube can mute or claim the video.
  `PY SCRIPTS/beats.py "<music>"` gives BPM; pick a music `start` at a strong part (a drop).

## 2. Pick a format

| format | aspect | length | rules |
|---|---|---|---|
| Short / Reel | 9:16 | 15-40 s | best moment in the FIRST second, no intro, hook text 0-2 s, cut every 1-2 beats, end on the strongest or a loop back to the start |
| Montage | 16:9 | 1:30-3:30 | open with a 3-5 s teaser of the best shot, build energy with the music, group by place, cut every 2-4 beats, slow down for big reveals |
| One take | 16:9 | 1-3 min | one full good pack, trim only the takeoff/landing, light grade, music low or none. FPV viewers love raw flights |
| Crash / fails | 9:16 or 16:9 | 20-60 s | each crash 1 s before impact → 1 s after, quick cuts, optional slow-mo 0.5 on impact |

New channel with no data: make one Short and one long from the same day, so `channel.md` can learn
which works.

## 3. Write the edit plan

`<folder>/_fpv/edits/<name>.json` (all keys in `SCRIPTS/render.py` docstring):
```json
{"output": "<folder>/_fpv/out/<name>.mp4", "aspect": "9:16", "resolution": 1080, "fps": 60,
 "grade": {"saturation": 1.12, "contrast": 1.05, "sharpen": 0.3},
 "music": {"path": "...", "start": 32.0, "volume": 1.0, "fade_out": 1.5},
 "snap_to_beats": true, "cut_every": 2, "end_fade": 0.4,
 "clips": [{"src": "...", "in": 12.4, "out": 15.0, "speed": 1.0, "focus_x": 0.5, "note": "m01 gap"}],
 "texts": [{"text": "ISSO FOI POR POUCO", "start": 0, "end": 1.8, "pos": "top", "size": 0.065}]}
```
- 9:16 from 16:9 crops the middle; set `focus_x` (0 = left, 1 = right) when the subject is off
  centre. Check with frames.py.
- `fps`: use the source fps (Goggles 3 DVR is usually 60). `speed` < 1 only if the source fps is
  high enough (100/120 fps), else slow-mo stutters.
- Short text: 2-5 words, curiosity or stakes, in the channel language. No text on long videos
  except maybe a place name.
- Animated title / end card (HyperFrames, transparent overlay over the footage):
  `PY SCRIPTS/make_title.py title --text "LINHA ENTRE AS ÁRVORES" --sub "METEOR75 · 05.12.2026" --aspect 9:16 --fps 60 --out "<folder>/_fpv/out/<name>.title.mov"`
  `PY SCRIPTS/make_title.py endcard --text "@canal" --sub "INSCREVA-SE PRA MAIS FPV" --aspect 9:16 --fps 60 --out "<folder>/_fpv/out/<name>.end.mov"`
  Then in the plan: `"overlays": [{"path": "...title.mov", "start": 0}, {"path": "...end.mov", "start": "end"}]`.
  Same `--aspect` and `--fps` as the plan. Title 3.6 s, end card 3 s: the last clip must be long
  enough to sit under the end card. Use `--accent` and the handle from channel.md. Use the animated
  title OR `texts`, not both at the same time. First run downloads the HyperFrames CLI and a
  headless Chrome (needs Node.js 22+, see fpv-setup).
- Do not repeat the same line twice. Vary: proximity → open view → proximity.

## 4. Render

1. `PY SCRIPTS/render.py "<plan>" --dry-run`: check clip count, length, encoder (`h264_nvenc` on
   the RTX PC).
2. `PY SCRIPTS/render.py "<plan>"`: one GPU pass. Writes the video, `<name>.edit.json` (final in/out
   after beat snap) and `<name>.sheet.jpg`.
3. QA: open the sheet. Check: the first frame is strong, no black/frozen frame, crop keeps the
   subject, text readable and not under the YouTube Shorts buttons (right side and bottom 20%).
   Zoom with frames.py on doubtful cuts. Fix the plan and render again. Max 3 rounds.
4. Critic: run the fpv-critic skill in a **subagent** (fresh eyes; give it only the video and plan
   paths). Apply its fixes, render again, and call the critic again until verdict SHIP or 3 rounds.
   Show the owner the last `critique.md` score with the video.

## 5. Deliver and learn

Tell the user: file path, length, format, the moments used, and a title, description and 5-8 tags
(pt-BR, or the channel language). Never upload: the user posts it.

Ask for a rating 1-5 and one line of feedback. Then update `~/.fpv-editor/channel.md`:
- add a row to "Formats tried" (date, format, length, file, rating);
- add taste lines ("likes ...", "hates ...");
- when the user later gives views / retention, fill the row, and when two or more results agree,
  write a rule in "What works";
- update "Next experiments": one change per test (music style, length, cut speed, hook type).
