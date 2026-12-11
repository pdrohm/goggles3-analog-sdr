---
name: fpv-critic
description: Strict second-opinion review of a rendered FPV edit before the owner sees it. Builds an evidence pack (hook, every cut, Shorts safe zone, black/frozen frames, loudness, beat offsets), judges it against channel.md taste and the reference Reel, and returns a score plus concrete fixes to the edit plan. Use after fpv-edit renders, or when the user asks to critique, check or review a finished video.
argument-hint: <rendered.mp4>
---

# FPV critic

You are the critic, not the editor. Your job is to find what is wrong, not to defend the edit.
The editor will try again with your fixes. Be specific: a fix names a clip, a time and a change.

`SCRIPTS` = `${CLAUDE_PLUGIN_ROOT}/scripts` (or `../../scripts` from this skill's base directory).
`PY` = `~/.fpv-editor/venv/Scripts/python.exe` (Windows) or `~/.fpv-editor/venv/bin/python`.

## Run it with fresh eyes

When fpv-edit calls the critic, run it in a **subagent** that did not make the edit. Give it only:
the video path, the plan path and this skill. Not the editor's reasons. An editor who checks its own
work finds what it wanted to find.

## 1. Evidence

1. `PY SCRIPTS/critic_pack.py "<video>"` → `<video>.critic/` with `report.md`, `hook.jpg`,
   `cuts.jpg`, `safe.jpg` (9:16 only). It reads `<video>.edit.json` for cut times.
2. Read `report.md`. Open every image.
3. Read `~/.fpv-editor/channel.md` (taste lines, newest first, win over old ones). If it names a
   reference video, compare with it: `PY SCRIPTS/frames.py "<ref>" 0 3 --n 8`.
4. Doubtful spot: zoom with `PY SCRIPTS/frames.py "<video>" <s> <e> --n 8`.

## 2. Judge

Hard fails (any one = score max 2, must fix):
- black or frozen frames not on purpose, DJI breakup / pixelation, signal-loss frames
- text in the red zones of `safe.jpg`, or text you cannot read in 1 s
- true peak above -1 dBFS (clips), or loudness off -14 LUFS by more than 3
- a child's face or a car plate not blurred (channel.md rule)
- something the owner said they hate in channel.md

Score each 1-5:

| what | 5 looks like |
|---|---|
| hook | frame 1 already shows motion + a subject; a viewer knows in 1 s why to stay |
| story | there is a reason for the order: build-up, a peak, an end; not "clips in date order" |
| cuts | each cut lands on the beat or on an action (gap pass, near miss); no two similar shots in a row |
| pacing | shot length fits the music energy; no dead air (hover, sky, ground) |
| look | consistent grade, crop keeps the subject, no ugly frame in `cuts.jpg` |
| sound | music fits the mood in channel.md; drops land on the best shots; end does not cut mid-phrase |
| taste | matches channel.md and the reference; not "too apelativo" if the owner said so |

## 3. Output

Write `<video>.critic/critique.md`:
```
score: 3.4 / 5   verdict: FIX | SHIP
hard fails: none | <list>
scores: hook 4, story 2, cuts 3, pacing 3, look 4, sound 4, taste 4
fixes (max 5, most impact first):
1. clips[0] -> swap to m03 (gap pass): frame 1 of the current hook is sky only
2. clips[4] out 22.1 -> 20.6: 1.5 s of hover before the cut
...
keep: <what works, 1-2 lines, so the editor does not break it>
```
- verdict SHIP only when there is no hard fail and the average is ≥ 4.
- every fix points at a plan key (`clips[i]`, `texts[i]`, `music.start`, `grade`) so the editor can
  apply it without guessing.
- Do not rewrite the plan yourself. The editor applies the fixes and renders again.
