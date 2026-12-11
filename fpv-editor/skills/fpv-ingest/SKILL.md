---
name: fpv-ingest
description: Copy the day's FPV footage to the PC before anything else - from the DJI Goggles SD card (DVR) and from the O4 air unit's onboard storage (USB-C) - into a dated library, verified, without deleting the source, and pair goggles/O4 clips of the same flight. Use when the user says "puxa os videos", "copia do oculos", "copia da O4", plugs in the SD card or the drone, or starts a review of footage that is still on a card or device.
argument-hint: [library folder]
---

# FPV ingest: get the footage onto the PC first

Always copy first. Never analyze or edit straight from the SD card or the drone: cards are slow,
the O4 storage is small, and a pulled cable mid-read loses work. Never delete or format the
source. The user does that after they check the library.

`SCRIPTS` = `${CLAUDE_PLUGIN_ROOT}/scripts` (or `../../scripts` from this skill's base directory).
`PY` = `~/.fpv-editor/venv/Scripts/python.exe` (Windows) or `~/.fpv-editor/venv/bin/python`.

## Where the footage is

| source | how to connect | what it is | label |
|---|---|---|---|
| DJI Goggles 3 DVR | take out the goggles microSD → card reader on the PC (or goggles USB-C to PC) | what the pilot saw live, 1080p, may have OSD burned in | `goggles` |
| O4 air unit on the drone (Meteor75 Pro O4) | USB-C cable from the PC to the port on the O4 board; it shows as a drive | recorded on the drone, higher quality, the MASTER for edits | `o4` |

Only the O4 has the onboard copy if recording on the air unit is on (in the goggles menu, or
auto-record on arm). If the O4 drive is empty, the goggles DVR is the only copy: use it.
Remove the props before you plug in the drone. Do not plug in a battery to copy.

## Steps

1. Library: read `library:` from `~/.fpv-editor/channel.md`. None: ask once (e.g. `D:\FPV`), then
   write it there.
2. Find the sources: `PY SCRIPTS/ingest.py --find` (lists drives with videos, usually `X:\DCIM`).
   Not shown: ask the user to insert the card / connect the O4, then run it again. If two drives
   show, ask which is the goggles and which the O4 (or look: O4 files are bigger, 2.7K/4K).
3. Dry run: `PY SCRIPTS/ingest.py --src "E:\DCIM" goggles --src "F:\DCIM" o4 --library "D:\FPV" --dry-run`
   Check the count and the space.
4. Copy: same command without `--dry-run`, add `--hash` for the safest check. Large copies:
   run in the background and tell the user.
5. Result: `<library>/<YYYY-MM-DD>/{goggles,o4}/` + `ingest.json` + `pairs.json`.
   `pairs.json` links a goggles clip and an O4 clip of the same flight; analysis skips the goggles
   copy and edits use the O4 file.
6. Tell the user: files copied per source, GB, the day folder(s), and that the source is still on
   the card / drone (they may format it after they check). Then go on with fpv-review on the day
   folder.

## Optional: stabilization

O4 onboard footage keeps more detail and can carry gyro data. For shaky flights Gyroflow
(https://gyroflow.xyz) stabilizes it far better than any ffmpeg filter. Goggles DVR has no gyro
data.
