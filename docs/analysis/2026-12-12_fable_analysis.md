# Goggles 3 analog receiver (v0.2): analysis and best improvements

Date: 2026-12-12. Read-only analysis on the Mac. No project file was changed. No device was touched.
All experiments are in `tools/an_2026-12-12/ (pictures in docs/analysis/) `
(scripts `*.py`, a patched copy of the decoder in `an/fs/`, pictures `*.png`).

Paths below are relative to `~/Documents/Pedro/goggles3-analog-sdr/`.

---

## 0. The short answer

| # | Idea | Area | Evidence | Gain | Effort | Risk |
|---|---|---|---|---|---|---|
| 1 | Hook: use the ring in small parts, skip later | smoothness | measured + simulated | hook loss 8.7 % -> 2.6 % (0 % with idea 2) | S | low/medium |
| 2 | Hook: 10 % faster loop + endless stream | smoothness, latency | measured + simulated; speed tricks are estimates | 33 -> ~41 fields/s, -5 ms delay | M | medium |
| 3 | Colour gate kills colour in weak signal | weak signal | offline test with added noise | colour stays to ~9 dB CNR (now it is gone at 16-20 dB) | S/M | low |
| 4 | Luma filter width follows the noise | weak signal | offline test with added noise | +2 dB PSNR, 2-3x fewer bad pixels at 5-9 dB CNR | S | low |
| 5 | Chroma gain depends on brightness (the halo) | picture | simulation + code + picture | removes the bright-area colour boost (x1.5-2.0) and hue error | S/M | low |
| 6 | A55: 3 cheap CPU cuts (needed for ideas 1+2) | CPU | profile numbers in placar + code | ~150 % -> ~100 % CPU | M | low |
| 7 | Antenna selection in the hook | weak signal | code + notes in placar (not tested) | fewer fades (multipath), 0 CPU | S/M | medium |
| 8 | Interlace: draw the 2nd field half a row lower | picture | measured V-sync timing | less line flicker, sharper | S | low |
| 9 | Faster recovery of a deaf radio | robustness | scripts + daemon code | 50 s -> ~25 s | S | low |
| 10 | Better 3x scaling in the display mod | cosmetic | code | smoother edges | M | low |

Honest limits:
- The radio firmware (L1C core) stops the receiver for 6 ms, 12-30 times each second, when the drone is on.
  That is 12-17 % of the time (measured on 15 recordings). The hook cannot fix this. So with ideas 1+2 the
  ceiling is about 83-88 % of the lines = about 41-44 fields/s. Real 50 needs an L1C change that nobody knows yet.
- Line and field lock are already very strong. With added noise the decoder held 97.9 % of the rows down to
  5 dB CNR. Do not spend time there.
- The existing 1-sample impulse filter (`cfg.ph_imp`) makes the picture worse with thermal noise. Keep it off.

---

## 1. Where the lines are lost today (measured)

I read the 64-byte record headers of the recordings in `results/home2/rec3/` (script `an/hdr.py`, `an/pz.py`, `an/pz2.py`).
The headers hold: skipped samples, pause events, CPU cycle counter, write and read counters.

Typical recording (`centro/f8rec_bw4_a2e.rec`, drone on, live settings):

| Part of real time | Share |
|---|---|
| Samples sent | 75.5 % |
| Dropped by the hook (it was late) | 8.2 % |
| Receiver pause made by the radio firmware | 16.3 % |

Over 15 `bw 4` recordings with the drone on: pauses 9-20 % (most 12-17 %), hook drops 7-10 %.
Live gives a little less (10.4 MB/s = 68 %) because of the 11-17 ms gap between two commands (each 6 MiB = 0.58 s).

Facts about the hook loop (from the cycle counter in the headers):
- One record (65472 samples) takes 4.9 ms when the hook is busy (median 4.89-4.97 ms in 7 files). Real time is 4.26 ms.
  So the hook speed is 13.36 MSPS.
- The radio writes only 15.36 x (1 - 0.16) = 12.9 MSPS on average, because of the pauses.
- **So on average the hook is fast enough already.** It drops samples only because the buffer has no room to stretch:
  - It waits until a full record (65472 samples) is in the ring before it starts
    (`build/hookx/s2_ap_hook.c` line 1116: `if (lag < (ns << bsh) + 64u)`).
  - It drops when the lag is above 3/4 of the ring = 98304 samples (line 1135).
  - So the lag can move only between 65k and 98k samples = 33k samples = 2.1 ms of room.
  - Between two pauses (about 34 ms) the hook falls behind by ~68k samples. The room is 33k. It drops ~34k samples
    (35 lines) about every 15 ms. These are the "bursts with 11-21 ms gaps".

Facts about the pauses:
- Length 6.000 ms (92160 samples, most), 9 ms, sometimes 15 ms. Not periodic (I tested for a period: none).
- `bw 5` recordings: only 2.6-2.8 % (9 ms, 3 per second). Drone off (placar section 7): ~5 %.
  Drone on in `bw 4`: 9-20 %. So the pause rate depends on the L1C scan state and on what the radio hears.
  This is a lead, not a fix.

Extra delay inside the radio (not in the placar table): the lag in the ring is 3.6 ms (median), 4.7 ms (p90),
and a sample at the start of a record waits 4.9 ms more for the record to be done. Mean ~6 ms + USB.
The placar table says "1-6 ms estimated"; the real number is about 6-9 ms.

---

## Idea 1 — Hook: use the ring in small parts and skip later  (rank 1)

**What to change.** `build/hookx/s2_ap_hook.c`, `run_iq_demod_f8()`:
1. Do not wait for a full record. The inner loop already works in parts of 8192 samples (line 1145).
   Move the wait there: wait (1 tick) only when fewer than one part is in the ring.
2. Raise the drop limit from 3/4 to 15/16 of the ring. When it must drop, drop down to half of the ring.
3. The check for "ring nearly full" must also run inside the record. When it trips, close the record early
   (smaller `ns` in the header) and start a new record with the `skipped` count.
   The decoder already takes any `ns` from 1 to 65536 (`build/fstream/fpv.c` line 1371).
4. Optional: ring 1.25 MiB (the buffer has room up to 0x733c0000). Small extra gain. Needs non-power-of-2 index math.

**Why.** See section 1. I simulated the hook against the real pause times of 3 recordings (`an/sim.py`).
The model gives the same numbers as the real hook (74.9 % sent / 8.7 % dropped, real: 75.5 / 8.2), so it is sound.

| Hook speed | Policy | Dropped | Holes per second |
|---|---|---|---|
| 13.36 MSPS (today) | today | 8.7 % | 36 |
| 13.36 MSPS (today) | parts + late skip | 2.6 % | 7 |
| 14.0 MSPS (+5 %) | parts + late skip | 1.0 % | 3 |
| 14.7 MSPS (+10 %) | parts + late skip | 0.0 % | 0 |
| 14.7 MSPS (+10 %) | today | 1.5 % | 7 |

(`f8rec_bw4_a2e.rec`; the other two files give the same shape.)

**Gain.** About +6 points of lines with no speed change (75 -> 81 %). 5 times fewer holes. Also about 3 ms less delay,
because the ring lag drops from ~55k samples to ~10-20k when the hook is not behind.

**Effort.** S (logic only, ~40 lines). **Risk.** Low/medium: any hook change can hang the radio (RAM only, bring-up fixes it).
The header format does not change.

---

## Idea 2 — Hook: 10 % faster, then an endless stream  (rank 2)

**2a. Make the loop about 10 % faster.** With idea 1, +10 % speed removes all hook drops (table above).
The loop is bound by memory, not by math: I disassembled `f8_block` (39 instructions for 4 samples, no stack use, fine).
The placar says a ring read costs 31 ns of the 45 ns per sample (one 32-byte cache line = 4 samples = ~124 ns).
Candidates, all in `s2_ap_hook.c`. The gains are estimates. Measure each one with `CMD_F8_STAT` and the header clock.
- `f8_peak()` (line 985) reads 1 sample of 64 over 64 KiB before `f8_block` reads the same data. The data cache is 8 KiB,
  so each of those reads is a second line fill: 128 extra line fills per part = about 2 ns per sample (4 %).
  Fix: find the peak on parts of 512 samples (4 KiB, stays in the cache), or OR the samples inside `f8_block`.
- `f8_cache_range(SCB_DCIMVAC, ...)` on each part (line 1147): 2048 register writes per 64 KiB. Not needed after the
  first lap: a line read one lap ago (1 MiB of reads) cannot still be in an 8 KiB cache. Estimate 2-4 %.
- Speculation: `__builtin_prefetch(src + 16)` in `f8_block`. If the Cortex-M7 does a real line fill for PLD, the line
  fill runs while the loop computes, and the read cost can fall a lot (up to ~25 % of the loop). If PLD is a no-op, nothing
  changes. One-line test.
- Speculation (bigger): the ring has 8 bytes per sample and the hook uses 4. Another producer of the firmware writes
  4 bytes per sample (placar: region 0x28000-0xA0000). If the dump can be set to that format, the read cost halves.
  This needs register study (read only first). Effort L.
- First measure where the other ~30 ns per sample go (4.9 ms per record - 45 ns x 65472 = 1.95 ms per record):
  count cycles inside `DEV_WRITE` in `f8_sender_task`. If the "1 ms fixed cost" is sleep, it is free. If it is busy
  time, it is 20 % of the CPU and worth a look.

**2b. Endless stream.** Today each command is 6 MiB (0.58 s), then 11-17 ms with no data (2.5 % of the lines), and the
gain control acts once per command with 48 `CMD_W32` commands. Change: `CMD_IQ_DEMOD_F8` with `total = 0` = run until
a stop. The stop and the gain writes come as small commands that the hook polls between records (non-blocking read, or a
flag word that the daemon writes... the daemon has no path while the stream runs, so the hook must poll `DEV_READ`
with no wait; if `DEV_READ` cannot do that, keep long commands of 64 MiB and put the gain control in the hook).
Gain control inside the hook: it already has the peak of each record; write the 24 table words directly.
This makes the gain follow in ~10-50 ms, not 0.6 s (fly-by near the pilot: today the picture clips for up to 1-2 commands).

**Gain (1 + 2a + 2b).** Lines delivered: 68 % (live) -> about 83-85 %. Fields per second: ~33 -> ~41-42.
Delay: about -5 ms (ring lag 3.6 ms -> ~1 ms, shorter records possible: 16-32 KiB).
**Effort.** M. **Risk.** Medium (radio hang = bring-up again; the placar lists configurations that crashed the radio).

**Warning: do idea 6 first or together.** The A55 decoder is at `decode_pct` 75-83 with 10.4 MB/s. With 12.8 MB/s it goes
to 92-102 % of a core. More lines from the radio are lost again in the goggles if the decoder is not made cheaper.

---

## Idea 3 — Colour is thrown away in weak signal: softer gate + chroma average over fields  (rank 3)

**What I did.** I built a weak-signal test bench (`an/mknoise.py`): it takes a clean recording, turns the phase steps
back into a carrier, adds band-limited noise (+-5.2 MHz) for a given carrier-to-noise ratio (CNR), and writes the phase
steps again. FM clicks appear by themselves. Then the normal host decoder runs on it. Scores: `an/nscore.py`, `an/csat.py`.
This is the first test of weak signal for this project. It is a model (white noise, no multipath), so treat the dB values
as a guide.

**Result (file `centro/f8rec_bw4_a2e.rec`, live settings + colour):**

| CNR | Rows placed | Fields with colour lock | True colour that is left |
|---|---|---|---|
| clean | 97.9 % | 90 of 94 | 1.00 |
| 20 dB | 97.9 % | 89 | **0.32** |
| 16 dB | 97.9 % | 86 | **0.13** |
| 13 dB | 97.9 % | 81 | 0.06 |
| 9 dB | 97.9 % | 66 | 0.03 |

The burst lock holds. The line lock holds. But the picture is gray from about 16-20 dB down
(picture: `an/noise_13_9_7.png`). A real analog visor keeps (noisy) colour much longer.

**Why.** `build/fstream/fpv.c`, `color_planes_rng()` line 1878:
`g = (m - beta * sqrt(junk)) / m` with `beta = 1.6` fixed (the call at line 1929 passes `1.6f`, not `cfg.c_beta`).
This is a hard subtraction. When the noise in the 5.4 MHz control band rises, `g` goes to 0 for all normal colours.
It also cuts about 37 % of the true colour on a clean signal (with the gate off the colour is 1.59 times stronger),
which is why `--sat 130` was needed.

**What to change (tested in `an/fs/fpv.c`, variables `x_mode`, `x_beta`, `x_tc`, `x_wide`):**
1. Soft gate: `g = m^2 / (m^2 + beta^2 * junk)` with `beta = 1.0` (a Wiener gain).
2. Chroma average over fields in `sfield_put()` (line 1764-1767): `fu += a * (new - fu)` in place of `fu = new`,
   with `a = 0.25` when the signal is noisy and `a = 1` when it is clean (use the junk level `fx` to choose).
   The eye does not see chroma lag as it sees luma lag.
3. Wider chroma smoothing along the line ([1 2 3 2 1]) when noisy.

| CNR | Today: colour left / false colour | Soft gate + field average 0.25 |
|---|---|---|
| clean | 0.98 / 2.4 | 1.57 / 5.9 |
| 20 dB | 0.32 / 2.5 | 1.45 / 5.4 |
| 16 dB | 0.13 / 2.6 | 1.30 / 5.4 |
| 13 dB | 0.06 / 2.7 | 1.10 / 6.0 |
| 9 dB | 0.03 / 2.8 | 0.75 / 8.3 |

("Colour left" is against today's clean picture, so 1.57 = the full colour with no gate loss. "False colour" = rms
colour, in 8-bit steps, where the clean picture is gray. With the gate fully off at 16 dB it is 16.0.)
Picture: `an/col16.png` (left = today at 16 dB: gray; middle = soft gate; right = soft gate + field average: clean colour).

**Gain.** Colour stays usable down to about 9 dB CNR, in place of 16-20 dB. About 8-10 dB more range for colour.
**Effort.** S for 1 and 3, S/M for 2 (adaptive `a`). **Risk.** Low. The scene in the test does not move: with motion a
fixed `a = 0.25` gives colour smear of ~80 ms, so make it adaptive. After this change set `--sat` back near 100.
CPU: no increase.

---

## Idea 4 — Luma: filter width follows the noise; click filter results  (rank 4)

Same test bench, colour off, luma PSNR against the clean picture (the scene has a moving fan, so "clean" is 25.7 dB):

| CNR | Today (2.6 MHz) | 1.5 MHz filter (`FPV_POST=2`) | `ph_imp` 72 | 1.5 MHz + my click remover |
|---|---|---|---|---|
| 9 dB | 21.6 dB, 2.1 % bad px | **23.4 dB, 1.6 %** | 21.2 dB, 2.6 % | 23.2 dB, 1.6 % |
| 7 dB | 20.0 dB, 4.8 % | **22.3 dB, 2.1 %** | 18.4 dB, 8.2 % | 22.5 dB, 1.8 % |
| 5 dB | 17.1 dB, 13.1 % | **19.2 dB, 5.0 %** | 15.0 dB, 23 % | 20.9 dB, 2.9 % |
| 3 dB | 13.4 dB, 31 % | 14.7 dB, 19 % | — | — |

**What to change.**
- `build/fstream/fpv.c`, `fe_post()` line 1223-1226: choose PF30 / PF26 / PF15 from a noise measure, with hysteresis.
  Noise measure that costs nothing: the variance of `d[]` on the sync tip or the back porch in `do_line()` (line 450:
  the loop already sums the back porch; add the sum of squares). The sync tip and the porch are flat by definition,
  so their variance is the noise. The same number can drive the colour gate of idea 3.
  On a strong signal use PF30 (3.0 MHz, same cost as PF26): the picture gets a little sharper where the signal allows it.
- Do **not** use `cfg.ph_imp`: it is worse at every level (confirmed, same as the placar finding).
- A real click remover (`an/declick.py`: sum of the step error over 5 samples above 170 codes = one turn too many,
  put the samples back on the local median) helps only below 7 dB CNR (+1.7 dB at 5 dB). It needs a median over 13 samples
  at 15.36 MSPS: too costly for the A55 as written. Keep as a later idea. Speculation: a cheaper detector on the
  7.68 MSPS data could give most of it.

**Gain.** +2 dB and 2-3 times fewer bad pixels between 5 and 9 dB CNR. More sharpness on strong signal (PF30).
**Effort.** S. **Risk.** Low (the filters exist; only the choice is new). CPU: none (PF15 has 9 taps vs 5: +3 ns per sample
only when the signal is weak).

Line lock: 97.9 % of rows placed down to 5 dB, 97.5 % at 3 dB. Acquire from noise also worked. No change needed.
Not tested (no data): multipath fades, moving drone, interference from a second VTX.

---

## Idea 5 — The blue/cyan halo: chroma gain and hue change with brightness  (rank 5)

**Cause (simulation `an/dgain.py`).** With `--centre` the video sits at about -5.1 MHz (sync tip) to -0.1 MHz (white)
(measured histogram of the stream: p1 -5.10, p50 -2.52, p99 0.00 MHz). The radio filter is +-5.2 MHz.
The colour subcarrier makes two side bands at +-4.43 MHz around the carrier. For dark and middle pixels the lower side
band is outside the filter: the colour comes from one side band only. For bright pixels (carrier above about -0.8 MHz)
the lower side band comes back inside the filter: the colour doubles. The burst sits at the blank level (one side band),
and the burst sets the colour gain. So bright areas get too much colour, and with a real (not linear-phase) filter the hue
turns too.

| Luma level (0 = black, 1 = white) | Chroma gain, sharp FIR | Gain / hue, Butterworth 5 | Gain / hue, Chebyshev 5 |
|---|---|---|---|
| 0.0-0.6 | x1.00 | x1.00-1.21 / +2..-7 deg | x0.95-1.05 / +10..-4 deg |
| 0.7 | x1.13 | x1.33 / -10 deg | x1.15 / -18 deg |
| 0.8 | x1.46 | x1.47 / -12 deg | x1.49 / -27 deg |
| 0.9 | x1.82 | x1.60 / -12 deg | x1.85 / -20 deg |
| 1.0 | x1.98 | x1.67 / -12 deg | x1.89 / -13 deg |

This matches what is seen: colour halo near bright light, "colour too strong", a blue cast on the bright wall
(`an/crop1.png`), and the existing patch in the code that removes all colour above 80 % brightness
(`fpv.c` line 1991: `hl = (234.6 - v) / 30.6`). I checked the chroma delay (`FPV_CDELAY` 8/20/32/44/56,
`an/cdel.png`): 32 is right, the halo is not a timing error.

**What to change.** `build/fstream/fpv.c`, `fpv_field_blit_color_rows()` lines 1988-1996 (and 2001-2009):
multiply `uu, vv` by `1 / G(v)` from a small table indexed by the luma value `v` (and, optional, turn the hue by
`-phi(v)`). Then relax the highlight cut (line 1991) so that bright colours come back.
The table: start from the "sharp FIR" column; better, measure it once: colour bars from any PAL source into the VTX,
or compute `G` from the filter shape (the filter shape is in any raw I/Q capture with the drone off).
**Gain.** Even colour strength at all brightness levels; halo much weaker. **Effort.** S for the table from the model,
M with a measured table. **Risk.** Low. CPU: one table read per pixel.

---

## Idea 6 — A55 CPU: three cuts  (rank 6, but a condition for ideas 1+2)

Numbers from placar sections 9, 10, 22: decoder 62 %, colour 32 %, picture 48 %, USB reader 24 %.
Per input sample on the A55: conversion 4.0 + half-band 11.4 + final filter 5.8 + `lb_append` 13.5 + track 11.7 = 48.5 ns;
colour front-end 24.8; `sc_row` 15; drawing 12-14 ms per field.

1. **`sc_row()` does the burst sum 4 times per line** (`fpv.c` lines 1707-1719: 3 calls of `sc_sums()` for the 3 drift
   candidates + 1 final call, each over up to 48 bursts with a rotation). That is the 15 ns per sample of the profile.
   Change: keep running sums. Each line: turn the two sums by the per-line phasor, add the new burst, subtract the burst
   that leaves the window. Search the drift (the +-2 Hz candidates) only each 16th line. Result is the same.
   Gain: about -12 ns per sample = about -13 % of a core in the picture process. Effort S/M. Risk low (same math,
   compare with the old function in `test.sh`).
2. **Drawing costs ~57 ns per pixel** (13 ms for 640x360). `fpv_field_blit_color_rows()` uses float math, 3 clamps and
   float-to-int casts per pixel, and a table lookup loop for the chroma. Change: int16 NEON, 8 pixels at a time
   (luma mix, chroma mix, matrix in Q7, `vqmovun` for the clamp). Target 3-4 ms per field.
   Gain: about -30 % of a core (picture process 48 % -> ~20 %). Effort M. Risk low.
3. **Front-end in int16.** In `ph_lin` mode the input is int8 codes. `ph_pairs()` turns them to float, then `hb_lin()` and
   `pf_lin()` run in float (4 lanes). Do the half-band + decimate + final filter in int16 NEON (8 lanes, Q14 taps) and
   convert to float once, after the decimation. Put the 2.066 MHz notch into the FIR taps (a pair of zeros) and drop the
   scalar IIR (6 ns). The placar already lists this (21 -> ~7 ns). Gain: about -18 ns of 48.5 per sample: decoder
   62 % -> ~40 %. Effort M. Risk low (bit-exact test against the float path with a tolerance).

Smaller: the colour front-end runs a second 15-tap complex band-pass at 5.4 MHz only for the junk gate (`ch_bp()`,
about 40 % of that process). With the noise measure of idea 4 the control band can run at half rate or go.
The row struct (about 4.2 kB) is copied 3 times per line (queue, `rc = *row_in` in `fpv_sfield_row`, field): pass a
pointer for the second copy.

**Gain total.** About 150 % -> about 100 % CPU, and the decoder has room for 12.8 MB/s.

---

## Idea 7 — Antenna selection in the hook (speculation, not tested)

**What.** The goggles have 2 receive antennas. The dump ring has 8 bytes per sample; the hook reads only the first
32-bit word of each sample (`f8_block`, line 955: `src[0], src[2], ...`). With antenna mask 0x0c the second word holds the
second antenna (the placar says the ring is `[I,Q,0,0]` with one antenna). `f8_peak()` can measure both words for free
(same cache lines). For each part of 8192 samples (0.5 ms) decode the stronger antenna (3 dB hysteresis).
At a switch, take the previous phase from the sample before the part on the new antenna (it is still in the ring), so
there is no phase jump.

**Why.** In flight the main cause of bad analog video is fading (multipath, antenna angle), not flat noise.
Two antennas with selection is what diversity receivers do. The placar says the two antennas differ a lot in some cases
("the 2nd antenna is no use at low level: 0.13") and that the sum of both helps (0.84 -> 0.92). The sum (the best method)
needs 2 multiplies per antenna per sample: the M7 has no time for it today. Selection costs nothing.
**Gain.** Not measured. In theory several dB against fades. **Effort.** S/M. **Risk.** Medium: first confirm with one
raw capture (`streamraw`, mask 0x0c) that word 2 is antenna 2 and that both gains are equal.
Needs a flight or walk test to prove.

---

## Idea 8 — Interlace: the two fields are drawn at the same place

**Evidence.** In `f8rec_bw4_a2e.rec` the time between V-syncs alternates 312 / 312.5 / 313 lines (32 / 28 / 33 cases),
and the row before the V-sync is 313 or 314. So the camera sends real interlace: the lines of field 2 lie half a row
below the lines of field 1. The decoder puts both fields in the same rows (`frow_clock()`, `sfield_put()`), so all
horizontal edges and the OSD text jump by half a row at 25 Hz. My measure of the picture shift between fields that follow
each other: about 0.4 rows (noisy measure).
**What to change.** Find the field parity: V-sync run centre against the line flywheel (it falls at 0 or at half a line;
the data is in `do_line()` near line 479), or the 312/313 pattern. Give it to the picture process
(`fpv_row_t` has room). In `fpv_field_blit_color_rows()` add 0.5 to `p` (line 1955) for field 2.
**Gain.** Steady edges and OSD, a little more vertical detail. **Effort.** S. **Risk.** Low. With holes in the stream the
parity must come from the clock (`vs_pos`), which already exists.

---

## Idea 9 — Deaf radio: recover in ~25 s, not ~50 s

Today: `build/autostart/watchdog.sh` looks each 5 s and acts after the log is still for 30 s. Then the bring-up takes ~20 s.
- The daemon knows much sooner. In `stream_burst()` (`build/fpvd/s2_sdr_daemon.c` lines 1578, 1642, 1682) the bulk reads
  have a 5000 ms timeout while a record comes each 5 ms. Use 300-500 ms; after 2 timeouts write a file
  `odji/radio-dead` and stop.
- The record header word 15 (`rearms`) is not 0 only when the radio writer is stuck. The daemon does not read it.
  Read it in `fpv_feed_f8rec()` and treat `rearms > 0` in 3 records as "dead".
- `watchdog.sh`: loop each 1 s, act on `radio-dead` at once, keep the 30 s rule as a backup.
- Soft step before the bring-up (speculation): when there is data but no field for 5 s, send `CMD_TUNE_5G` + `CMD_SET_BW`
  again (50 ms). It may wake the case "data flows but the radio hears nothing" (placar 16).
**Gain.** 50 s -> about 22-25 s (the bring-up is the rest). **Effort.** S. **Risk.** Low.

---

## Idea 10 — Scaling to 1920x1080

Today: field 288 rows -> canvas 640x360 (linear, x1.25) -> `mod_sdr_view` copies each pixel 3x3
(`build/mods3x/mods/sdr-view/sdr_view.c` lines 76-117). The x1.25 step gives rows of uneven sharpness (a 5-row beat),
and the 3x copy gives stair steps on slanted edges and text.
Change: canvas = 640x288 (the field rows as they are, less work in the daemon), and the mod scales 288 -> 1080 (x3.75)
and 640 -> 1920 with linear weights (NEON `vrhadd` for the 1/3 and 2/3 mixes). Cost: about +1-2 ms per field in the mod.
Also: the live command has no `--box43`, so the 4:3 picture is stretched to 16:9. This is a taste item: make it a menu choice.
**Effort.** M. **Risk.** Low. Cosmetic.

---

## Things I checked that need no work

- Chroma to luma delay (`c_delay = 32`): right (visual test with 5 values).
- The 6.5 MHz sound carrier is strong in the stream (+24 dB over the floor at full rate), but the half-band filter HB4
  removes it by 55 dB before the decimation. HB6/HB8 change nothing (tested). Not a problem.
- `f8_block` machine code: no stack traffic, nothing to win by hand assembly. The limit is the memory read.
- Line/field lock in noise: strong (see idea 4).

## Open leads (no answer from offline work)

- Why the L1C stops the receiver 3-5 times more often when the drone is on (`bw 4`) than in `bw 5` or with the drone off.
  A test for a session with the goggles: use the hook scan (`g_scan_tbl`) with the class "drone on" against "drone off"
  (the earlier scan compared "paused" against "running"). If a threshold or a state word shows up, the pauses might go
  from 16 % to 5 %: that is worth +11 points of lines, more than any other single item.
- The noise test bench has no fading and no real radio noise. A walk test with the drone (50 m, 100 m, behind a wall) and a
  recording at each place would calibrate it. Receive only.

## Order I recommend

1. Idea 3 + 4 + 5 (decoder only, Mac tests exist, no radio risk): colour in weak signal, noise-adaptive luma, halo.
2. Idea 6 (CPU), because idea 1+2 need the room.
3. Idea 1, then 2a, then 2b (radio hook, one step at a time, with the header statistics as proof).
4. Idea 9, 8, 7, 10.
