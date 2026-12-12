# Experiments log

Chronological. Each entry: goal → procedure/commands → expected vs actual → artifacts → how to reproduce.
"WP" = working project `~/Documents/Pedro/drone/` (paths are the same in this repo unless marked *private*).
Private artifacts (recordings, dumps) are listed with checksums in `docs/ARTIFACTS.md`.
Device steps were each approved by the owner at the time. **Do not re-run device steps without new approval.**

Common device prelude (all device experiments): goggles on + USB → `duml_adb_enable.py --enable --i-approve` →
`adb -s 987654321ABCDEF …`. Common host decode: see `AGENTS.md` §5.

---

## 2026-12-04 — Read-only study of the goggles (before this project)

- **E-00a Full backup** of all partitions (private `goggles3-backup/`, 16 GB, `SHA256SUMS`, `MANIFEST.tsv`,
  `scripts/verify_backup.sh` must print `ALL OK`). Docs: `goggles3-backup/README.md`, `docs/RECOVERY.md`.
- **E-00b Read-only RE** of radio daemons, modem paths, display ioctls: `goggles3-backup/analysis/2026-12-04/`
  (`FINDINGS.md`, `RE_RADIO_DAEMONS.md`, `RE_MODEM_PATHS.md`, `*.txt` command outputs).
- **E-00c SELinux permissive (RAM) + radio shell `help`** → shell op 0x18 rejected by the radio firmware (F-28).
  CP state query works.
- **E-00d Desk research**: TOZ, ggurov, Visor coverage → `goggles3-backup/docs/OPEN_ANALOG_VRX_ANALYSIS.md`,
  `ANALOG_FEASIBILITY.md`. Conclusion then: no stock raw-I/Q path (later bypassed by the hook).

## 2026-12-09 — Phase A (Mac only) and first device steps

- **E-01 shramko decoder on the Mac.** Built `cvbs_snap` (clang), ran on shramko's 5 NTSC recordings: `s8_1+s8_6`
  240/240 lines, readable OSD (`resultados/s8.png`, `resultados/t.png`) = same as their README.
- **E-02 shramko streaming decoder** (`referencias/shramko-handoff`, branch `wip/stream-lanes-handoff`, commit
  `accec39`): 29/29 tests pass; hard synthetic stream 125/125 frames right.
- **E-03 Render optimisation patch** `patches/cvbs_stream-render-fir.patch` (`-DCVS_RENDER_FIR=1`): Mac 1.82 → 1.46
  ns/sample (−20 %), PSNR vs old 41.5–57.7 dB; on the goggles (A55 CPU2, 1.2 GHz) 26.6 → 23.6 ns/sample
  decoder-only, 31.0 → 27.9 with their harness, output bit-identical. Not sent upstream (needs owner OK; public).
- **E-04 "Herringbone"/bad antenna** offline (`t_a0c`, `b5_0c`): 1-tap I/Q correction → rho 0.41 → 0 but bad antenna
  still 0–10 lines; DC high-pass (`tools/iq_dc_highpass.py`, window 976) DC −30 dB, blank −0.27 → −0.56 rad;
  MRC 142 → 144 lines. Conclusion: DC is part, not all. (Later explained by gain states, E-10.)
- **E-05 Address check of build 38460** (device, LK only, no hook): loaded stock images into radio RAM, read the
  decrypted AP ITCM → `s2_plain/` (*private*). `0x894` = `0004b95c 0000a625`, L1C `0x71047084` = `0a8009eb`,
  9 hook functions at the same addresses → no port needed (F-08).
- **E-06 Step 5: first hook bring-up** `ODJI_PRODUCT=e3t_zv902 python3 s2_ap_bringup.py` → OPEN OK, PONG
  (`resultados/passo5_bringup2.log`; 1st try failed on an adb "Broken pipe" during LK). Scan 5650–5950 MHz
  (`passo5_scan.log`): noise rms 2–4, Wi-Fi bursts 60–120. `ant 0a3b g3`: 4 live chains.
- **E-07 Step 6: O4 drone** (digital) → not visible; noise equal drone on/off; with hook the O4 does not link (F-09).

## 2026-12-10 — Step 7 (friend's house, first real analog VTX: F4 5800 MHz, 25 mW, PAL)

- **E-08 OpenDJI daemon** `s2_sdr_daemon --analog 5800 --frames 4 --ppm` → `ANALOG RX OK sig=-34dBm hsync=165 vsync=4
  cvbs=1` but said NTSC; picture `resultados/passo7_a5800.png`: shapes visible, bad H-sync, noisy bottom half.
  5795: −50 dBm, cvbs=0. Logs `resultados/passo7_*`.
- **E-09 Raw captures at 4 m** (`resultados/passo7_iq/r4m/`, `raw/`, *private* `.iq`): new Python decoder
  `tools/fable_decoder/paldec.py` → **clean PAL field 288/288** (`resultados/passo7_fable/r4m_field.png`).
  Found: PAL (983.04 samples/line), SNR ~30 dB, carrier 2–3 MHz off-centre, filter cuts sync → amplitude dip used as
  H-sync. shramko `cvbs_snap` (NTSC only) and OpenDJI legacy decoder gave noise.
- **E-10 Tune 2 MHz lower** (`tune 0a34`/`0a33`, `r2mb/`): sync locks but picture worse (snow near centre);
  multi-frame assembly failed. (Explained later by DC canceller F-13 and gain states.)
- **E-11 MILESTONE ~20:07: live analog on the goggles screen.** Recipe: permissive (F-02) → `setprop
  dji.glasses_service 0` → `runcon u:r:dji_services:s0` + `LD_PRELOAD=ui/libodji_loader.so:ui/mods/mod_display_hook.so
  ODJI_MODS_DIR=ui/mods setsid dji_glasses -g -f` (in `/data/local/tmp/odji/ui/`) → `build/fabled/s2_sdr_fabled
  --daemon --live 5800`. 1.5–2.6 fps, only ~40 % of captures usable (OK/RHO/NOSIG pattern). Snapshot mode
  (2 MB photo = 16 ms of signal, half a field per capture).

## 2026-12-10 — Home session 1 (Mac only): `fstream` decoder

- **E-12 Gain-state classification** `tools/gain_states.py` on all captures: 3 states (low rms 2–3, mid ~37, high
  125–500), both antennas change together → not antenna switching, not DMA timing; "RHO" = high-gain clipping.
- **E-13 New streaming C decoder** `build/fstream/` (Hilbert half-band + decimate 2 + product + FIR + atan2):
  Mac 5–7 ns/sample (paldec.c 20). High-gain "fold" trick (sum the mirrored side) recovers clipped captures;
  low gain: narrow filter + DC null gives a blurred picture. Results `resultados/casa1/`.
- **E-14 PAL burst exists** in the discriminator output (`burst_disc.py`): coherence lag-2 0.84 (F-32).
  `color_proto.py` locks but wrong colours at first. `sim_burst.py`: centred tuning or wider filter → stronger burst.

## 2026-12-10 — Home session 2 (Mac): colour; then device session (drone on)

- **E-15 Colour in C** (`cfg.color=1`): synthetic bars hue error ≤ 3°, 6 real MID captures all pairs agree, 0 wrong
  signs (`resultados/casa2/cor_C_20_capturas.png`). Key fixes: full-rate burst, crystal +38…44 Hz, inverted burst,
  30 kHz high-pass, 5.4 MHz junk gate, 4-line average (F-32…F-34). Cost 7.5 vs 5.3 ns/sample (Mac).
- **E-16 Regression/robust loop** `test.sh` + `robust.sh` (rounds 1–2): ASan/UBSan clean; `acq_consistent()` → drone
  off 1497 lines/1 false V-sync → 0/0; LOW 0.551 → 0.618.
- **E-17 Device: new snapshot daemon `s2_sdr_fpvd` + shared canvas** (drone on): 20–50 ms/capture B&W (was 75–158),
  35–68 colour; live 7.1 captures/s B&W, 6.1 colour; `--sat 300` gave visible colour. Recordings `rec3/n0a36`,
  `n0a2c`, `sweep`, `s8` (*private*, 426 MB). Logs `fpvd_oneshot.log`.
- **E-18 Device: stream limits.** `usb_speed.log`: USB 23–26 MB/s; DMA ring 8 B/sample (F-17); `demods8` 4.0 MB/s.
- **E-19 Device: M7 facts** `CMD_SYSINFO`/`CMD_RDBENCH` (`hookx_sysinfo.log`, `hookx_rdbench.log`): caches off,
  104 vs 31 ns (F-15).
- **E-20 Device: `demodf8` v1–v4** (`CMD_IQ_DEMOD_F8`): 3.9 → 7.4 → 12.0 MB/s (1 task) → 12.28 (2 tasks, prio 27)
  → 11.9 MB/s prio 30/31, 85 laps in 10.7 s; content validated with the drone on: clean consecutive fields
  (`resultados/casa2/f8_crude.png`, `f8_crude2.png`; recordings `rec3/f8on*/`). Did not help: bigger queue,
  16/64 KiB chunks, queue in SHARERAM or LK SRAM, priorities 26/27 and 30/31. Crashes: F-19. Snapshots of the
  hook: `s2_ap_hook.c.single`, `.prio26`, `.lkqueue`, `.queue733_crashed`.
  Reproduce: `cd build/hookx && HOOK_DEFS="-DHOOK_PRIO=0x1eu" ./build.sh`; on device after bring-up:
  `s2_usb3_ctl f8run 0x8000000 0x04 0 31 [file]`. Log `hookx_f8run.log`.

## 2026-12-11 — Stream mode, gain, holes, colour live (placar sections (1)–(10))

- **E-21 Decoder reads the F8 stream** (Mac): `fpv_feed_ph8`, `fpv_skip`, `fpv_sfield_row`, causal colour `sc_row`,
  `ph_lin`. Emulated stream vs I/Q corr 0.977; real `f8run_*.bin` 91–96 % good lines, 63–67 % placed. Holes ~94 lines
  every 400–560 lines.
- **E-22 Device: `--stream` live** (drone on, B&W): first 15–22 fields/s with the decoder reading only 44–75 %
  (A55 129 ns/sample B&W); after reader process + one-pass filters + `--ph-lin`: 27–34 fields/s, decode 84–92 %
  (`p3_stream_rapido.log`, `live_fluxo_pb_1.png`). Owner: "much smoother, still a lot of noise, no colour".
- **E-23 Stream-noise analysis** (Mac, `tools/fluxo_ruido/`): noise = low-gain blocks (F-20); hook's 6-bit table is
  not the cause (`lowq.py`); antenna sum helps in high gain 0.84 → 0.92. Decoder fixes tried: impulse filter
  `ph_imp` (kept, OFF), click remover (rejected), stronger low-pass `FPV_POST=2` (rejected), black-level adoption
  (kept: bad pixels −0.3…−0.9 points).
- **E-24 Device: peak-before-block fix + gain hunt** (`CMD_F8_LOG`, `g_scan_base`/`g_scan_tbl`, `scan_show.py`):
  found gain bytes and table (F-21). Logs `hookx_f8log_1.log`, `_2.log`, `hookx_scan1.txt`; data `rec3/scan1`, `ram1`.
- **E-25 Device: gain lock** (approved new step) `sh odji/gain_mid.sh` (48 `w32`): gain fixed +10 dB
  (`hookx_gain_mid.log`); drone on: 32–44 fields/s, bad pixels 4.0 % (was 10–23 %), placed 86 %
  (`live_ganho_travado_1.png`, `rec3/f8gain/f8run_g10.bin`). Stock restore: `gain_stock.sh`.
- **E-26 Device: hole marking** (records with header, `fpv_feed_f8rec`, `--stream-hdr`): simulated holes placed
  52.3 → 72.5 %; real recording still 77 unmarked holes → radio writer pauses found (~24/s, ~7 ms).
- **E-27 Device: pause logging and marking** (`g_f8_pz`, DWT clock in header): pauses 6 ms typical; clock-exact
  accounting; real loss of the writer ~5 % with drone off. Slot-1 flag test: no effect (F-23).
  With marks (`rec3/f8rec/f8rec_pausas2.rec`): placed 98 %, unmarked holes 1, 90 % fields with correct V-sync row
  (`hookx_bringup_pm2.log`, `live_pausas_marcadas_1.png`).
- **E-28 Field clock + V-sync gate + sync_peek + `ph_hold` + NEON** (Mac + device profile with
  `fpv_host -DFPV_PROF`, zig musl static): 100 % (99/99) fields right; bad pixels 4.5 %; A55 69.5 → 48.5 ns/sample;
  live decode_pct 95–99 → 67–78, backlog 600–3000 → 100–450 kB (`st_live19.log`, `live_relogio_campo_*.png`).
- **E-29 Colour live in 3 processes** (`cfg.ch_async`, shared mmap): 10.2–10.6 MB/s, 41–51 fields per burst,
  37–38 with colour lock, decode 73–84, CPU decoder 62 / colour 32 / picture 48 / reader 24 % (`st_live26.log`,
  `live_cor_2_tres_nucleos.png`). Bugs found: epoch reset per burst (1 s stalls), slow colour draw 21 → 13 ms.
  Owner: "better, still grey bands and a lot of noise; Visor is superior". Recording `rec3/f8rec/f8rec_cor1.rec`.

## 2026-12-11 — Tuning, gain, scan, menu, autostart, v0.1/v0.2 (placar (11)–(22))

- **E-30 `bw 5` (20 MHz)** (owner: "do the tests you need"): recording 1.2 % bad pixels (vs 4.5) but live stops
  (F-26). Hook `ds` mode (1 sample of 2), `s2_usb3_ctl f8run … <file> <bw>`; daemon `--bw5` (do not use).
  Tools `tools/fluxo_ruido/bw5hist.py`, `bw5to4.py`. Rearm watchdog in hook (`.before-rearm`), slot experiments.
- **E-31 Centre sweep in `bw 4`** (nf `a28`…`a36`, recordings `rec3/centro/*.rec`): +20 dB at `a2c`–`a2e` (F-12).
  Live `--centre` (then 10 MHz): 50–55 fields/burst, 47–50 with colour (`st_live30.log`, `live_centro_1.png`).
- **E-32 Saturation at centre** → gain 0 (`gain_g0.sh`, `gain_g5.sh`): 16000–17700 lines in every burst
  (`st_live31.log`). Checker pattern investigated: not audio (notch at 1.179 MHz `cfg.notch & 2`, no change),
  not 6-bit quantisation (simulated from raw I/Q).
- **E-33 Raw I/Q at centre** (`streamraw … 4 1`; beware ±32768 junk samples at joins) → DC canceller (F-13);
  `--centre` set to 8 MHz (`a2e`); own AGC `--agc` (gain 3–6, peak 600–990 live; `st_live36.log`).
- **E-34 Colour "strong-weak"** (`FPV_CDBG=1`, `a2e_b.rec`): burst amplitude filter fixed (F-35); `--sat 130`
  (`st_live37.log`, `live_centro_5_cor_firme.png`). Snapshot `versoes/2026-12-11_centro8_agc_cor_firme/`.
- **E-35 Blinks**: `--stream-mib 64` (4.4 s commands) fewer restarts but slow AGC; real fix: clock-based gap
  (`fpv_rec_gap`) + keep old pixels in rows without data → `lost=0` (`st_live41.log`). Snapshot
  `versoes/2026-12-11b_sem_piscar/`. Test on Mac: `FPV_GAP=start,cut,mode`.
- **E-36 Channel scan** in stream mode: `echo 'search common' >> odji/analog.cmd` → `SCAN DONE: ch=47 hits=0`
  (drone off), `odji/scan-results.txt`; gain fixed 10 during scan. Later 1 MHz fine scan: hits F4 (not A4/B4).
- **E-37 Overlay 5D menu** (`mod_analog_menu.so` + `mod_input_guard.so`, NDK 28): draws on G3 (`menu_g3_1.png`);
  real 5D keys untested.
- **E-38 Native DJI menu** (`mod_menu_inject.so` port): "ODJI" → "Analog" row + native page; crashes found and
  fixed (F-45, F-46); tested with injected keys + in-process screenshots. Snapshot `versoes/2026-12-11c_menu_nativo/`.
- **E-39 Autostart** (owner "sim"): `persist.sh` + `bringup_on.sh` on device; cold boot 425: all up ~55 s after
  `persist.sh`. Fixes: menu Owner thread (video back after BACK), decoder reset after 3 empty bursts, 6 MiB bursts and
  −9/−6/−3 gain steps, "SEM SINAL" snow screen. **v0.1.0** = `versoes/2026-12-11d_partida_automatica/`.
- **E-40 v0.2** (row-band drawing, RAM canvas, view-mod copy, watchdog): see CHANGELOG; cold boot 429 test: receiver
  frozen on purpose 20:33:32, video back 20:34:24 (52 s). **v0.2.0** = `versoes/2026-12-11e_v0.2_linha_a_linha/`,
  tag `v0.2.0`.

## 2026-12-12 — Power-off check, deep analysis, v0.3

- **E-41 Shutdown logging** (approved "go A"): `odji/offlog.sh` captured logcat/kmsg/ps at shutdown
  (`off_logcat.txt` ~2 MB, `off_kmsg.txt`, `off_ps.txt`, still on the goggles). Result F-05.
- **E-42 Boot-chain failure analysis** (from `/blackbox` + `autostart.log`): charger-mode disarm (F-04).
- **E-43 Deep offline analysis** (Fable subagent, read-only): `docs/analysis/2026-12-12_fable_analysis.md`; scripts
  in `tools/an_2026-12-12/` (`hdr.py`, `pz.py`, `pz2.py` header/pause statistics; `sim.py` hook ring simulator;
  `mknoise.py` weak-signal bench; `nscore.py`, `csat.py` scores; `dgain.py` chroma-gain model; `cdel.py` chroma delay;
  `declick.py`; `interl.py`; `spec.py`, `rawpsd.py`, `wall*.py`, `crop*.py`, `mont.py`, `sf2png.py` helpers).
- **E-44 Weak-signal bench, v0.2 vs v0.3 decoder** (Mac). Make noisy copies of the clean recording:
  ```sh
  T=tools/an_2026-12-12; R=resultados/casa2/rec3/centro/f8rec_bw4_a2e.rec   # private input
  for c in 40 20 16 13 11 9 7 5 3; do python3 $T/mknoise.py $R /tmp/n$c.rec $c; done
  cd build/fstream
  L="FPV_STREAM=1 FPV_PH8=1 FPV_F8H=1 FPV_OFF=0 FPV_PHLIN=1 FPV_PHWIDE=1 FPV_PHHOLD=1 FPV_COLOR=1"
  env ${=L} FPV_SF=/tmp/ref.sf ./fpv_host x $R                       # clean v0.3
  env ${=L} FPV_TUNE_V02=1 FPV_SF=/tmp/v02_9.sf ./fpv_host x /tmp/n9.rec   # v0.2 picture
  env ${=L} FPV_SF=/tmp/v03_9.sf ./fpv_host x /tmp/n9.rec              # v0.3 picture
  python3 ../../$T/nscore.py /tmp/ref.sf /tmp/v02_9.sf /tmp/v03_9.sf  # luma PSNR, bad pixels
  python3 ../../$T/csat.py   /tmp/ref.sf /tmp/v02_9.sf /tmp/v03_9.sf  # colour kept / false colour
  ```
  (zsh syntax `${=L}`; in bash use `env $L`.) Results in `docs/CURRENT_STATE.md` §3. Picture
  `docs/analysis/compara_v02_v03.png` (v0.2 vs v0.3 at clean / 16 / 9 dB). Tuning grids explored:
  `FPV_CBETA`, `FPV_CTC`, `FPV_CMOT`, `FPV_CWIDE`, `FPV_NZHI`, `FPV_NZLO` (outputs were in the scratch folder,
  not kept). Expected: more colour and luma in noise, no change when clean. Actual: as expected, plus false colour
  up (clean 3.0 → 4.8). First v0.3 had a lavender cast on bright walls → highlight fade changed to `(244−v)/40`.
- **E-45 Regression of v0.3 against v0.2** (Mac): v0.3 code with `FPV_TUNE_V02=1` vs the old build: max pixel diff
  5, 0.79 % of pixels (integer luma table only). `test.sh` passes; with `FPV_TUNE_V02=1` its key lines are identical
  (hue error 2°, agreement +0.44, 78 fields, corr 0.977). Re-run for this handoff: `test.sh` rc 0, `robust.sh` PASS.
- **E-46 Interlace check** (`interl.py`): field-parity offset ~0.2 rows (control −0.1) → idea dropped (F-37).
- **E-47 Device: v0.3 deploy** (approved "sim", 4 steps): guard read `0x01000100` → permissive; pushed
  `/data/local/tmp/s2_sdr_fpvd.v03` (md5 `369f193964a32dcbc010aa568fd0c17b`), `.v02` (md5
  `8292e520d25861a7ff3dc4921aa32917`), existing `.v01` (md5 `cc1cebe33462acfa9237c2eb73ad45b9`),
  `odji/autostart/{start_rx.sh, versao.sh, bringup_on.sh, persist.sh}`, `/cache/upgrade_test/persist.sh`; md5
  verified; autostart re-armed (SAVED_CMD 60 B, size value `0x3c`); bring-up OK 10:22:05 "receptor ligado: F4 5800
  MHz (v0.3 5800 MHz)", `versao.ativa` = 0.3. Daemon with drone off: `fields=0`, `decode_pct` 90–93, `pf=2`,
  `nz≈36661` (noise only → PF15 chosen, as designed). Note: the `adb shell` command that ran the UI restart +
  bring-up did not return within 180 s (it kept a background child attached); the bring-up itself succeeded.
  **Pending: owner's visual comparison v0.2 ↔ v0.3 with the drone on.**

## 2026-12-12 — Astra R1–R4, offline follow-up to 4c883ee

[Results and reproduction](astra/OFFLINE_RESULTS.md). No device access. Only R1 changes receiver source. Existing packaged binaries remain unchanged.

- **E-48** Long-running colour. The old decoder failed the translated-ring test. The corrected source passes sanitizer and optimized builds through simulated two-hour offsets. Both clean A/B RGB replays match the previous decoder byte for byte.
- **E-49** First draw of PAL rows. Five traces reproduce replacement of good lines before first use. Clock-based boundaries plus expiry removed all replacements in this model, with 29 expired writes across five takes. Two sync conflicts on B remain.
- **E-50** Clock validation. Tested a known gap across counter wrap and 511 independent artificial splits per centred take. With a 15 ms added gap the last field-row index disagreed with explicit gap marking on 43/511 A and 45/511 B.
- **E-51** Radio simulation. Twelve complete bw4 traces, one incomplete prefix excluded from aggregates. Conditioning on measured long intervals reduced mean absolute payload-share error from 4.783 to 0.696 percentage points. Two timing gates failed. No radio changes.
