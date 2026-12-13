# Next steps

Order agreed with the owner on 2026-12-12 ("do all the Fable ideas, versioned 0.3, 0.4, … so we can compare"):
v0.3 = ideas 3+4+5 (done, under test) → **v0.4 = ideas 6 + 9** → **v0.5 = ideas 1 + 2** → ideas 7, 10. Idea 8 dropped
(F-37). Full reasoning: `docs/analysis/2026-12-12_fable_analysis.md`.

## Milestones and success criteria

| ID | Work | Needs | Success criteria |
|---|---|---|---|
| N-0 | Finish v0.3 test: owner compares v0.2/v0.3 near and far/behind a wall; read `pf=`/`nz=`/`decode_pct` in `st_boot.log` | goggles + drone on (approved) | owner prefers v0.3 or no regression; then snapshot `versions/2026-12-12_v0.3_*` + `NOTES.md`, placar (23), CHANGELOG, tag `v0.3.0` (push/release only on owner's word) |
| N-6 (v0.4) | A55 CPU cuts: `sc_row` running sums (drift search every 16th line); int16 NEON blit (8 px/step, Q7 matrix); int16 NEON front end (half-band + decimate + final filter, notch in FIR taps); pass row pointers instead of 3 copies of the 4.2 kB row | Mac; then device | bit-exact or within tolerance vs float path in `test.sh`; picture process 48 → ~20 %, decoder 62 → ~40 %; headroom for 12.8 MB/s |
| N-9 (v0.4) | Faster deaf-radio recovery: bulk timeouts 5000 → 300–500 ms in `stream_burst()` (`s2_sdr_daemon.c` lines ~1578/1642/1682); read header word 15 `rearms` (3 records > 0 = dead); write `odji/radio-dead`; watchdog loop 1 s; optional soft re-tune before bring-up | Mac; device test (freeze receiver) | recovery 50 s → ≤ 25 s; no false triggers in 1 h |
| N-1 (v0.5) | Hook: process the ring in 8192-sample parts (no full-record wait), drop limit 15/16, drop down to 1/2, close records early (`ns` smaller) | **new kind of device step** (hook change, RAM only, drone on) | hook drops 8.7 % → ~2.6 % (sim); holes/s 36 → 7; header stats prove it |
| N-2 (v0.5) | Hook ~10 % faster (peak inside `f8_block` or on 512-sample parts; skip per-part invalidate after lap 1; try `PLD`), then endless stream (`total = 0`) with polled stop + gain control inside the hook | same | delivered lines 68 % → 83–85 %, ~41–42 fields/s, ~−5 ms delay; AGC reacts in 10–50 ms |
| N-7 | Antenna selection per 8192 samples (3 dB hysteresis) | first a raw capture with mask `0x0c` (H-5) | fewer fades in a walk/flight test |
| N-10 | Scaling: canvas 640×288, mod scales ×3.75/×3 with linear weights; 4:3 as a menu choice | Mac + device | smoother edges, +1–2 ms max |
| N-11 | Cheap click remover at 7.68 MSPS | Mac bench | +1–2 dB below 7 dB CNR at < 3 ns/sample |
| N-12 | Calibrate the bench: record F8 streams at 50 m, 100 m, behind a wall (receive only) | drone + walk | bench CNR ↔ real distance table |
| N-13 | Measure the chroma-gain table with colour bars into a VTX (replace the model in `yw_table`) | PAL colour-bar source | flat colour strength vs luma, no halo |
| N-14 | Glass-to-glass latency (2 phones, 240 fps) | drone + phones | number in ms vs analog box goggles |
| N-15 | Back to digital without power cycle (reload stock radio images = bring-up without hook) | design + approval | digital → analog → digital 10× without power cycle |
| N-16 | Real 5D buttons; page labels after a scan | owner | all menu rows usable with the 5D |

## Research questions with the highest information value

1. **What makes L1C pause the receiver 12–17 % with an analog signal present (H-2)?** Hook RAM scan, class
   "drone on" vs "drone off". Worth +11 points of lines — more than any decoder change.
2. **Why does `bw 5` stop (H-3)?** Solving it gives the best measured picture (1.2 % bad pixels).
3. **Is the 10 MHz offset a tuning-formula offset (H-1)?** Cheap with any second known signal.
4. **Can the DMA write 4 B/sample (H-10)?** Halves the hook's main cost.
5. **What is the deaf-radio state (H-6)?** Long idle test with logging.

## Alternatives not chosen (keep in mind)

- Raw I/Q to the A55 (host demod): bandwidth-limited today (8.7 MB/s measured for raw).
- External UVC receiver: out of scope by owner decision, but technically possible (kernel has `uvcvideo`).
- shramko's lane design (`CMD_IQ_STREAM_PH` 16 with per-chunk antenna choice) — similar to N-1/N-7.

## Dependencies

N-1/N-2 need N-6 first (else the A55 drops the extra lines). Every device step: owner approval per new kind of step,
drone on/off stated, RAM-only radio changes, power cycle as undo.
