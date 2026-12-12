# Current state (2026-12-12, ~10:30 local)

## 1. Versions

| Version | Where | State |
|---|---|---|
| v0.1.0 | tag `v0.1.0`, `versoes/2026-12-11d_partida_automatica/` | released; on goggles as `/data/local/tmp/s2_sdr_fpvd.v01` |
| v0.2.0 | tag `v0.2.0`, `versoes/2026-12-11e_v0.2_linha_a_linha/` | released, owner-approved ("Liso e bom"); on goggles as `.v02` |
| **v0.3 (candidate)** | `build/` in this repo (commit after `v0.2.0`), not tagged | **deployed and running on the goggles, owner test pending** |

v0.3 = Fable ideas 3 + 4 + 5 (decoder only; radio hook unchanged):
- soft colour gate `g = m²/(m² + β²·junk)`, β 1.4 (`fpv_tune.cgate`, `cbeta`);
- chroma average over fields in `sfield_put`, `a = d²/(cmot·nx)` clamped to [`ctc` 0.25, 1], motion-adaptive
  (`cmot` 32);
- wide [1 2 3 2 1] chroma smoothing on noisy rows (`cwide`);
- luma filter follows porch noise (`post = 4`): PF26 normally, PF15 when `nz_var > nzhi` (0.035), back below 0.021;
  PF30 never (`nzlo = 0`);
- chroma gain divided by the luma-dependent model gain (`yw_table`, `ygain`) with highlight fade `(244−v)/40`;
- `--sat 100` (v0.2 used 130); `persist.sh` charger-mode fix; `start_rx.sh` / `versao.sh` version switch.
Default tuning `fpv_tune = {cgate 1, cbeta 1.4, ctc 0.25, cmot 32, cwide 1, ygain 1, ilace 0, nzhi 0.035, nzlo 0}`.

## 2. Goggles state at handoff (last known; not re-checked, no device access in this task)

- Powered on, on the USB cable. Root ADB enabled this boot (lost at power-off). SELinux permissive (this boot).
- Autostart armed with the v0.3 `persist.sh`. `odji/versao.ativa` = 0.3. Receiver running on F4 5800 MHz
  (`--centre` → nf `0xa2e`). Watchdog running.
- Owner was asked to turn the drone ON and report the picture; switch commands ready:
  `adb -s 987654321ABCDEF shell sh /data/local/tmp/odji/autostart/versao.sh 0.2` (then `0.3`).
- Leftovers on the goggles from the shutdown study (can be deleted with owner OK): `odji/offlog.sh`,
  `odji/off_logcat.txt` (~2 MB), `odji/off_kmsg.txt`, `odji/off_ps.txt`.
- A Mac background shell (task `by12ikuzc`, an `adb shell` that restarted the UI + bring-up) may still be attached;
  it was not stopped because killing the adb client may affect the processes it started.

## 3. Measurements

Live, drone on, v0.2 (placar (22)): 31–41 frames drawn/s, the radio delivers **~33 fields/s** (10.4 MB/s of 15.36);
skipped draws 0; `lat_ms` 4–10 (radio bytes → screen ready ~7 ms); view copy 0.9 ms; CPU ~1.7 cores for our
processes; colour lock in almost all fields; bad pixels ~1.3 % (recording, centred). v0.3 live: only drone-off
numbers so far (`decode_pct` 90–93 with noise input, `pf=2`).

Weak-signal bench (`f8rec_bw4_a2e.rec` + white noise; live settings; v0.2 → v0.3):

| CNR | luma PSNR | colour kept (1.0 = v0.2 clean) | false colour (rms, 8-bit) |
|---|---|---|---|
| clean | 25.7 → 25.7 | 0.99 → 1.15 | 3.0 → 4.8 |
| 16 dB | — | 0.13 → 0.89 | — |
| 13 dB | 23.6 → 24.3 | 0.06 → 0.78 | — |
| 9 dB | 21.6 → 23.5 | 0.03 → 0.57 | → 8.4 |
| 5 dB | 17.1 → 19.3 (bad px 13.3 % → 5.0 %) | 0.01 → 0.38 | → 14.7 |

Latency (estimated total in the goggles): radio 6–9 ms (measured from headers) + decode/draw ~5 ms + copy ~2 ms +
panel 5–16 ms (not measured) → ~18–32 ms, plus the camera. No glass-to-glass measurement exists.

## 4. Working / partial / not working

Working: hook bring-up on device at boot; F8 stream with skip/pause marks; PAL colour; own AGC; `--centre`
tuning; row-band drawing; RAM canvas; native "Analog" menu (band, channel, scan, close); scan + 1 MHz fine scan;
"SEM SINAL" snow; decoder reset after 3 empty bursts; watchdog bring-up after 30 s silence; clean shutdown.

Partial: smoothness capped at ~33 fields/s by the radio (pauses 12–17 % + hook drops 7–10 %); colour halo near bright
light (v0.3 model fix, not proven live); weak-signal behaviour only bench-tested; charger-mode autostart fix untested;
`versao.sh` untested on device; NTSC path exists (`--std auto`) but only tested on shramko's recordings.

Not working / not done: 50 fields/s; `bw 5` live; return to digital without a power cycle (the hook blocks TX;
`CMD_RESTORE_DIGITAL` only restores tuning); DVR; real 5D button test; glass-to-glass measurement; uninstall from
the goggles UI; any other firmware build (scripts exit on build ≠ 38460).

## 5. Known bugs / limits / bottlenecks

1. Radio firmware receiver pauses (L1C) 12–17 % of the time with the drone on — no known fix (H-2).
2. Hook ring slack 2.1 ms → 7–10 % drops (fixable, N-1).
3. 11–17 ms gap between radio commands (~2.5 %) (N-2b).
4. "Deaf radio" after long runs; recovery ~50 s via watchdog (N-9).
5. CPU: decoder near its limit if the radio delivers more (N-6 first).
6. 4:3 stretched to 16:9 by default (`odji/box43-on` switches).
7. Hook priority default in source is `0x1a`; the tested build uses `HOOK_DEFS=-DHOOK_PRIO=0x1eu`. The priority
   compiled into the deployed `s2_ap_hook.bin` (13788 B, md5 `d99fa764addf52fce8c375c45c1a05fe`) was not re-verified.
8. Everything is tied to build 38460 (SELinux address, hook addresses).

## 6. Blockers

- L1C code is encrypted and not in AP-visible RAM: pauses and `bw 5` stops can only be studied by RAM state diffs.
- No second VTX/channel to separate H-1 (tuning offset vs VTX).
- Owner time with drone on for every live test; each new kind of device step needs approval.
