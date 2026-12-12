# Unconfirmed hypotheses

Confidence: **High** = strong indirect evidence, one test away; **Medium** = some evidence, plausible;
**Low** = guess with little evidence. Each item says how to prove or kill it. "Drone" = the owner's analog VTX.

## H-1 The "10 MHz below" offset is a tuning-formula offset of `bw 4`, not the VTX being off-frequency
- For: the daemon's own comment for `--bw5` says "the radio centre is its low band edge + 10 MHz"; the same
  ~10 MHz shift appears in `bw 5` and `bw 4` (F-12, F-26); a 25 mW VTX 10 MHz off is unusual.
- Against: never tested with a second VTX or on another channel; nf mapping `MHz − 3186.5` came from OpenDJI and
  was not independently calibrated.
- Confidence: **Medium-High**.
- Test (receive only): with a known VTX on two or three channels (e.g. F4 5800 and R1 5658), record a short F8
  stream at nf offsets −12…+2 and find the centre for each; or tune to a known external CW/Wi-Fi beacon. If the
  offset is constant across channels → formula offset; then fix `nf` once instead of `--centre`.
- Impact: the channel scan (`run_live_scan`) and "fine scan" currently compensate empirically; a wrong model may
  pick neighbour channels (it once picked A4/B4 before the 1 MHz fine search was added).

## H-2 The radio pauses (12–17 % of time, drone on) are the L1C searching for a DJI link
- For: pauses happen with the drone off too (~5 %), more with an analog signal present (9–20 %), less in `bw 5`
  (2.6–2.8 %); during pauses L1C state words flip and the RX path register goes to "off" (F-23).
- Against: no L1C code is visible (encrypted, not in AP RAM); slot-flag change did not help.
- Confidence: **Medium**.
- Test: hook scan (`g_scan_base`/`g_scan_tbl`, majority value per class) with class "drone on" vs "drone off"
  (the earlier scan compared "paused" vs "running"). Look for a threshold/state word; try a RAM write only with
  owner approval. Potential gain: +11 points of delivered lines (more than any other item).

## H-3 The `bw 5` stops are an L1C scheduler/timeout reaction, not a DMA bug
- For: DMA pointer freezes while `DUMP_CTL` stays armed; re-arm does nothing; stock profile uses `bw 5` with
  2 slots, and our hook touches slot words in `bw 4`.
- Against: nothing in `SDRUART-*.log` at the stop time.
- Confidence: **Low-Medium**.
- Test: record `SDRUART` log + hook header clocks around many stops; diff L1C RAM (scan table) "stopped" vs
  "running" in `bw 5`. If found, `bw 5` would give the best picture (F-26).

## H-4 PLD/prefetch or cache tricks can make the hook loop ≥10 % faster
- For: the loop is memory bound (31 of ~45 ns/sample is the ring read); `f8_peak()` re-reads 1 sample in 64 over
  64 KiB (extra line fills, ~4 %); per-part `SCB_DCIMVAC` invalidation (~2–4 %) may be unnecessary after the first lap.
- Against: Cortex-M7 PLD behaviour with this memory is unknown; may be a no-op.
- Confidence: **Medium** (for 5–10 %), **Low** for the 25 % PLD case.
- Test: one change at a time, measure `CMD_F8_STAT` + header cycle counter per record.

## H-5 The second 32-bit word of each ring sample holds antenna 2 when the mask is `0x0c`
- For: ring is `[I,Q,0,0]` with one antenna (F-17); masks 4/8/0xc exist.
- Against: never verified; gains may differ per antenna.
- Confidence: **Medium**.
- Test: one `streamraw` raw capture with mask `0x0c` and the drone on, compare words. Enables antenna selection
  (NEXT_STEPS N-7). Summing both antennas raised line quality 0.84 → 0.92 in high gain (placar (1-noise) item 4).

## H-6 The "deaf radio" comes from an L1C state reached after long idle with our gain-table writes
- For: happened after ~2 h idle and in long sessions; data keeps flowing; only a full bring-up fixes it.
- Against: one occurrence was not after a long idle (18:27); never reproduced on purpose; stock gain table is
  restored by bring-up, which could be the real "fix" or a coincidence.
- Confidence: **Low**.
- Test: leave the goggles running with the drone off for 2–3 h, log `rec_pk`, gain, `rearms` (header word 15)
  and SDRUART; when deaf, first try a soft step (`CMD_TUNE_5G` + `CMD_SET_BW` again, ~50 ms) before bring-up.

## H-7 v0.3 picture is better on the real radio in weak signal
- For: bench (white noise model) shows big gains (see CURRENT_STATE); clean-signal luma unchanged.
- Against: the bench has no fading, no multipath, no real radio noise; the scene was static (chroma field average
  smears motion ~80 ms if not adaptive; v0.3's average is adaptive by motion `cmot` but not proven in flight);
  false colour rises (clean 3.0 → 4.8, 9 dB 8.4).
- Confidence: **Medium**.
- Test: the owner compares v0.2 and v0.3 on the goggles (`versao.sh`), near and far/behind a wall; record F8
  streams at several distances (receive only) to calibrate the bench.

## H-8 Real 5D buttons work with the native menu (codes 103/108/105/106/28/158)
- For: the DJI menu itself uses the 5D; our page is a native DJI page.
- Against: injected `sendevent` keys moved the list in the opposite direction (F-48).
- Confidence: **Medium-High** (it is DJI's own page). Test: owner presses the real 5D.

## H-9 Total glass-to-glass latency is ~15–30 ms + camera
- Parts: radio 6–9 ms (F-25, measured from headers), decode+draw ~5 ms (`lat_ms`, measured), view copy ~2 ms
  (measured), panel 5–16 ms (estimated, not measured).
- Confidence: **Medium**. Test: phone stopwatch in front of the drone camera + a second phone at 240 fps filming the
  stopwatch and the goggles screen together; compare with an analog box goggle (~15–25 ms) and Visor (~20 ms claimed).

## H-10 A 4-byte-per-sample I/Q format of the DMA can be selected
- For: another firmware producer writes 1-antenna I/Q at 4 B/sample in the window `0x73200000..0x73278000` (F-17).
- Against: no register study yet.
- Confidence: **Low**. Value: halves the hook's read cost (the main cost). Test: read-only register study of the
  RXDFE dump control block before any write.

## H-11 The checker/DC problem could be removed in the hook, allowing exact centring
- For: Kasa circle fit finds the centre to ±2 counts (F-13).
- Against: too costly for the M7 as is; cheaper running-mean of I/Q over a pause-free block may not track the
  piecewise jumps (0.3–3 ms).
- Confidence: **Low**. Gain if it works: chroma side bands both inside the filter → less halo, stronger colour.

## H-12 `versao.sh` (kill daemon + restart) does not break the hook in stream mode
- For: `bringup_on.sh` phase 9 and the v0.1 decoder reset restart/kill the daemon routinely after a bring-up.
- Against: in snapshot mode (2026-12-10) killing the daemon broke the hook (F-19); `versao.sh` has not been run on
  the device yet.
- Confidence: **Medium**. If it breaks: the watchdog recovers in ~30–60 s (bring-up), or run `bringup_on.sh`.

## H-13 Charger-mode boot no longer disarms the autostart (v0.3 `persist.sh`)
- For: the new script re-arms 30 times over 60 s and exits early in charger mode.
- Against: not tested; if the charger-mode system stops within the first 2 s, the arm can still be lost.
- Confidence: **Medium**. Test: power off on USB, wait for charging, unplug, power on: check `autostart.log` for
  "re-armado (N vezes)" and a normal bring-up.

## H-14 Visor uses the same internal-radio method (hook or equivalent)
- For: Visor needs no external hardware and shows analog on the stock antennas; same hardware limits apply.
- Against: Visor's method is not public; TOZ found no stock raw path.
- Confidence: **Medium**. Not testable without Visor; relevant only for "is better possible" reasoning (owner
  reports Visor's picture as superior to v0.1 in noise; no side-by-side measurement exists).

## H-15 Clock-based field changes can reduce visible delay

E-49 supports earlier first use in a PAL scheduling model. Two phase conflicts, unknown worker load and already-visible stale pixels prevent an on-screen claim. Test moving edges, false sync and long gaps with generation tags before changing live scheduling.

## H-16 Early admission can safely gain at least five points of delivery

E-51 gives 2.79–5.98 points with a conservative part reserve. The target fails on some traces. The producer can still lap during long stalls. Independent service timing and ownership evidence are required. H-2 and H-9 remain unresolved.
