# Failed or abandoned attempts

Status column: **Invalidated** = proven not to work or not to help (do not repeat without a new reason);
**Blocked** = would help but a blocker is unsolved; **Revisit** = abandoned for cost/priority, still promising.

| # | Attempt | What happened | Why | Status |
|---|---|---|---|---|
| X-01 | Radio text shell (`sdr_shell`, DUML op `0x18`) to get raw I/Q | No ack (`-1002`); radio log `autotest cmd 0x18 isn't in list` | Production radio firmware rejects the op | Invalidated |
| X-02 | Switch radio firmware profile | Writes `/cali` and `/vendor` | Forbidden (G4) | Invalidated by rule |
| X-03 | External UVC receiver on the USB-C port | Not tried | Owner decision 2026-12-04: internal radio only | Out of scope |
| X-04 | OpenDJI's boot trick (`/blackbox/system/sys_perf`) for autostart | Not tried | Their own note: does not survive a cold reboot | Invalidated (by source) |
| X-05 | OpenDJI legacy decoder / shramko `cvbs_snap` on our PAL captures | Noise / NTSC-only | Wrong standard, carrier off-centre, sync outside filter | Invalidated (replaced by `fstream`) |
| X-06 | 1-tap I/Q correction for the "bad antenna" | rho 0.41 → 0 but still 0–10 good lines | Real cause = gain states (F-20) | Invalidated |
| X-07 | DC high-pass to save the bad antenna | DC −30 dB, still 38 ‰ clicks, 0 lines | Same as X-06 | Invalidated |
| X-08 | MRC (2-antenna combine) in snapshot mode | 142 → 144 lines | Small gain; M7 has no time for a sum today | Revisit (as antenna *selection*, N-7) |
| X-09 | Tune 2 MHz lower (`0a34`/`0a33`) in early tests | Picture worse, snow near centre | DC canceller near 0 Hz (F-13) + gain cycling | Invalidated (understood) |
| X-10 | Snapshot ("photo") mode to reach 25 fps | Max ~6–7 captures/s; capture+USB ~100 ms per round | Each capture is a 16 ms photo; half a field | Invalidated (replaced by stream) |
| X-11 | 1-antenna I/Q at 4 B/sample per capture (~10–12 full frames/s) | Planned, not built | Stream mode made it obsolete | Revisit only if H-10 |
| X-12 | `demods8` (original on-radio FM) as the stream | 4.0 MB/s = 26 % of real time | 250 ns/sample (uncached reads + divide + blocking USB) | Invalidated (replaced by `demodf8`) |
| X-13 | Bigger send queue, 16/64 KiB chunks, queue in SHARERAM or LK SRAM, priorities 26/27 or 30/31 | Did not pass ~12 MB/s | CPU-bound: compute + USB service on one M7 core | Invalidated |
| X-14 | Hook priority 40 | Hook does not start | Max usable priority 31 | Invalidated |
| X-15 | Queue 48 × 16 KiB at `0x73300000` with 512 KiB ring | Radio fell after 4 s (recovered alone) | Memory owned by the firmware | Invalidated (`.queue733_crashed`) |
| X-16 | Wait inside a record with a 1-tick delay (`bw 5`) | Slow, counters overflowed | — | Invalidated |
| X-17 | Busy-wait spin in the hook (`bw 5`) | Killed the USB | Starves the USB service | Invalidated |
| X-18 | Live `--bw5` (20 MHz) | 4 bursts then stop, hook stopped answering | Radio stops RX 0.4–3 s at random in `bw 5` (F-26) | **Blocked** (best picture if solved; H-3) |
| X-19 | Re-arm the dump on a stall (hook watchdog 14 ms) | 214 re-arms, no recovery | Stall is upstream of the DMA | Invalidated (kept, harmless; 0 re-arms in `bw 4`) |
| X-20 | Slot changes for `bw 5` (slot0 bw5 + slot1 bw4, reverse; words `0x71286aa0/aa4/aa8/aac/ac0/adc`) | No change | Unknown | Invalidated (values restored) |
| X-21 | Zero slot-1 flag `0x71286ab8` to stop pauses | 31 pauses / 219 ms in 1.4 s, unchanged | Slot flag is not the pause source | Invalidated (restored `0x0a360001`) |
| X-22 | Gain candidates `0x71248f5c`, `0x71203578`, `0x71286028`, `0x71286a9c` | Did not track the gain | Wrong words (F-22) | Invalidated |
| X-23 | Decoder 1-sample impulse filter `cfg.ph_imp` (`FPV_PHIMP`, limits 48/72/100) | Removes spikes but the junk band turns black; worse PSNR in thermal noise at every level | Wrong model of the noise | Invalidated (code kept, OFF) |
| X-24 | Click remover (`click.py`, windows 4–5, limits 150–190) | Finds 1.8 % samples, picture not better | — | Invalidated in that form; `declick.py` helps < 7 dB but too costly (Revisit, N-11) |
| X-25 | Stronger low-pass on the whole stream (`FPV_POST=2`) as a snow fix | Snow stays (spots too big) | Snow came from low gain, not bandwidth | Invalidated for that purpose; PF15 is now used *adaptively* in weak signal (v0.3) |
| X-26 | Audio notch at 1.179 MHz (`cfg.notch & 2`) against the checker | No change | Checker = DC canceller (F-13) | Invalidated (OFF) |
| X-27 | Exact centring (10 MHz lower, `a2c`) live | Checker pattern | DC canceller | Invalidated; 8 MHz (`a2e`) used |
| X-28 | 7 MHz lower (`a2f`) | Wide mode does not lock | Sync tip leaves the filter | Invalidated |
| X-29 | 12 MHz lower (`a2a`, sign error) | Weak checker, clipped whites | — | Invalidated |
| X-30 | Kasa circle fit in the hook for DC | Works on the Mac (±2 counts) | Too costly for the M7 | Revisit (H-11) |
| X-31 | `--stream-mib 64` (4.4 s commands) against blinks | Fewer restarts but AGC/channel change every 4.4 s, 64 MiB buffer | Replaced by clock-based gaps | Invalidated (superseded) |
| X-32 | `--sat 150`/`300` colour | Halos near bright light | Single-sideband chroma gain (F-36) | Invalidated; v0.3 uses a luma-dependent gain + sat 100 |
| X-33 | Interlace half-row shift (Fable idea 8) | Measured offset ~0.2 rows | Not worth it | Invalidated (for now) |
| X-34 | PF30 (3.0 MHz) luma filter on strong signal | Worse already at 16 dB CNR | — | Not used (`nzlo = 0`) |
| X-35 | Static/fake Embedded Wizard objects for the menu row/action | GC crash in `EwReclaimMemory` | GC walks real objects | Invalidated (use `EwNewObjectIndirect` + `EwLockObject`) |
| X-36 | Row kind 0 (label) in the native page | Crash in `MxBindableLabelMenuItem_InitializeWithData` | Needs label data | Invalidated (kind 18 used) |
| X-37 | Coloured DJI icons (e.g. `DuImageRadio`) for the row | Look bad | — | Cosmetic, abandoned |
| X-38 | Screen capture through `/proc/<pid>/mem` | Cannot read dmabufs | — | Invalidated (in-process copy used) |
| X-39 | `test_host.sh` of the view mod (2× scale test) | Failed since the 3× change | Test outdated | Fixed in v0.2 (`test_sdr_view`) |
| X-40 | v0.2 `persist.sh` single re-arm at 8 s | Arm lost in charger mode (F-04) | System stops early in charger mode | Fixed in v0.3 (untested in charger mode) |
| X-41 | Drawing whole fields at once (v0.1) | 1–8 skipped fields per 0.6 s, ~30 ms delay | Row queue overflow during a 13 ms draw | Superseded by `--draw-rows` (v0.2) |
| X-42 | Canvas file in `/data` re-written per frame (v0.1 and before) | Flash writes, page faults | — | Superseded by `/dev/odji` tmpfs canvas |
| X-43 | Sending the render patch / gain finding upstream (shramko, OpenDJI) | Not done | Needs owner approval (public) | Revisit |
| X-44 | Running the step-4 `adb shell` (UI restart + bring-up) in the foreground | Did not return in 180 s | Background children keep the adb session open | Use `setsid … &` + poll the log instead |

Errors and surprises worth remembering:
- `pkill -f` inside `adb shell` kills the shell itself (use `pkill -x`).
- `grep` inside `adb shell "…"` failed silently on the goggles; filter on the Mac.
- The goggles' USB drops and comes back right after power-on; `duml_adb_enable.py` before that fails.
- ADB can break once during the LK stage of a bring-up ("Broken pipe"); retrying works.
- Old `.iq` captures made with the hookx build do not decode with the old `FPV_OFF` (ring moved).
- `--sat 1.5` is read as 1 % (grey picture): `--sat` is in percent.
- A freestanding `fprintf` in `fpv.c` does not link (no libc); print from the host harness instead.
- `fpv_tune` defined inside `#ifdef FPV_DEBUG` gave a link error (moved out).
- zsh does not word-split `$VAR` in `env $VAR cmd`; use `env ${=VAR} cmd`.
