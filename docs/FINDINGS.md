# Confirmed findings

Every item here was measured or read in code/config. Hardware/firmware for all items unless said otherwise:
**Goggles 3 `e3t_zv902`, firmware 01.00.1600, build 38460, radio profile `za530_pro`, one unit.**
Transmitter for RF items: one analog VTX, band F channel 4 (5800 MHz nominal), 25 mW, PAL camera.
"placar (N)" = `results/home2/test-log.md` section N (pt-BR). Line numbers are for the files as committed on 2026-12-12.

## A. Device access and boot

**F-01 Root ADB through DUML, temporary.** `goggles3-backup/scripts/duml_adb_enable.py --enable --i-approve`
(toolya DUML `0x07/0x64`) gives `adb` root (`u:r:su:s0`, ADB serial `987654321ABCDEF`) until power-off.
On USB I/O error: `clear_halt` endpoints `0x04`/`0x85` on interface 4. Wait for ≥ 4 USB interfaces and ~30 s of
stable USB after power-on. Evidence: every session log; docs/plans/analog-plan.md Fase A item 3.

**F-02 SELinux permissive in RAM by one guarded byte.** `busybox devmem 0x17B6648 32` reads `0x01000100`
(`selinux_state`); `busybox devmem 0x17B6649 8 0x00` → `0x01000000`, `getenforce` = Permissive, lost at power-off.
Only valid for this kernel (build 38460): the guard read must match exactly. Evidence:
`goggles3-backup/analysis/2026-12-04/FINDINGS.md` §7, `selinux_permissive.txt`; used at every boot by `persist.sh`;
re-done 2026-12-12 (guard read `0x01000100`).

**F-03 Boot hook without touching `/system`.** At each boot `product_debug_config` runs `start_upgrade_test.sh -r &`
→ stock `upgrade_test load_cmd` → `system()` of the command saved in
`/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` (length in `/cache/upgrade_test/upgrade_info`:
`upgrade_tag:client_saved_cmd_size` / `value:0x3c` for our 60-byte command
`/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test`). `upgrade_test` deletes the block after `system()`
returns, so the script must re-arm it. Evidence: OpenGoggles `app/persist.sh` (commit 42fcb01), checked against our
backup's `/system` scripts; cold-boot tests boot 425, 429, and 2026-12-12 (bring-up OK 10:22:05).

**F-04 Charger mode consumes the arm.** If the goggles are powered off while on USB, they boot into a charger mode
(blinking LED, few services; `/blackbox` flight dirs 0397/0398 have no `dji_dsp`/`gls_gfsk` logs). In that mode
the v0.2 `persist.sh` ran (consuming the arm) but did not re-arm (single re-arm at 8 s; the system stops early),
so the next normal boot was stock. Boot 430: "tela com mods morreu" + bring-up FAIL "BootROM 2ca3:0040 never
enumerated"; boot 431: no log; boot 432 (2026-12-12 morning): stock, SELinux enforcing. Fixed in v0.3
`persist.sh` (re-arm 30× every 2 s; skip everything if no `dji_glasses` or `ro.bootmode=charger`).
Not yet re-tested in charger mode.

**F-05 Shutdown is clean; the "late beep" is not a bug.** 2026-12-12 shutdown logging (`odji/offlog.sh`,
`off_logcat.txt`, `off_kmsg.txt`, `off_ps.txt` on the goggles): the beep comes 10–30 ms after each key event;
the ~2.8 s before power-off is DJI's press-and-hold time; the LED blinking after power-off on USB = charging.

**F-06 `/system` is dm-verity protected with `restart_on_corruption`.** Writing it = no boot; there is no known
recovery path without a booting Android + ADB. Evidence: RECOVERY.md, placar (21).

**F-07 No stock init script runs files from `/data` or `/blackbox`**; `dji_glasses.rc` starts without
`LD_PRELOAD`. OpenDJI's N3 boot trick (`/blackbox/system/sys_perf` file name) does not survive a cold reboot (their
own note). Evidence: placar (21), read-only study of the backup.

## B. The radio and the hook

**F-08 OpenDJI's hook works unchanged on build 38460.** OMC word `0x894` = `0004b95c 0000a625` (same as 32055),
L1C `0x71047084` = `0a8009eb`, the 9 hook functions at the same addresses. Bring-up: hook `usb0bulk10 OPEN OK`,
`2ca3:1020` at 5000 Mbps, PONG before and after `dji_sdrs_agent` restart. Evidence: `s2_plain/` (private dump),
`results/step5_bringup2.log`. Note: OpenDJI calls build 32055 "1400"; shramko calls it "1600" — the build
number is the reliable id.

**F-09 Hook blocks TX; O4 does not link while the hook runs.** Without the hook the O4 links normally.
Evidence: docs/plans/analog-plan.md passo 6.

**F-10 Bring-up must use the `za530_pro` stage dir** although `/cali/sdr/nvram/pigeon_current_type` reads `wa520`.
Evidence: comment and code in `build/autostart/bringup_on.sh` (from OpenGoggles, "verified 2026-12-08").

**F-11 Tuning formula and band.** `nf = MHz − 3186.5`, 1 nf step = 1 MHz; 5800 MHz = `nf 0xa36`.
Tuning tested 5650–5950 MHz. L1C band 4 expanded in RAM to 5470.5–5969.5 MHz. Evidence: passo 5, placar (11)/(12).

**F-12 The received FM video sits ~10 MHz below the tuned channel in `bw 4`.** With nf `a36` (5800) the signal
level was 76–233; with `a2c`/`a2d`/`a2e` (10/9/8 MHz lower) 1300–1450 (+20 dB); frequency histogram centred at
`a2c`; demodulated noise floor 36–37 dB at `a36` vs 17–20 dB centred (~18 dB less noise). Before this, reception
was on the filter skirt. Table: `a36` 6.07 % bad pixels / 5.95 % bad lines; `a2e` 1.43 / 0.48; `a2d` (wide)
1.33 / 0.04; `a2c` (wide) 1.29 / 0.24; `a2a` (wide) 1.33 / 0.07; `a28`, `a30`–`a34` unusable. Evidence: placar (12),
recordings `rec3/centro/` (private). Interpretation (VTX off-frequency vs tuning offset) is open: HYPOTHESES H-1.

**F-13 Radio DC canceller error near 0 Hz → "checker" pattern.** Raw I/Q (`streamraw … 4 1`, `a2c`): the signal
circle centre is offset piecewise (constant for 0.3–3 ms, then jumps): median 31 counts, p90 137, max 231 (signal
~600). It beats with the carrier: tones at |carrier frequency| (1.44 MHz at blank with `a2c`, 3.39 MHz with `a2e`)
+ 2nd harmonic; residue 186/600 ≈ ±0.4 MHz error. Tuning 8 MHz lower (`a2e`) keeps the video below 0 Hz except
white: clean. 7 MHz (`a2f`): wide mode does not lock. Kasa circle fit finds the centre to ±2 counts in 512 samples
but is too costly for the M7. Evidence: placar (13)/(14), `live_centro_4_off8.png`.

**F-14 Radio passband in `bw 4` is ±5.2 MHz;** the analog filter is also narrow (raw ADC ~122.88 MSPS,
`streamraw … 4 2`, tap `0x00123100`: −11 dB at 2.5 MHz). With the old tuning the sync tip fell outside the filter
(carrier vanishes at sync). Evidence: placar (1-noise item 7), (12).

**F-15 Radio M7 core facts.** Cortex-M7 r1p2, privileged; D- and I-cache OFF (CCR `0x00040200`); L1 D-cache 8 KiB,
4-way, 32 B lines; MPU R0–R12 used (no cache), R13–R15 free. Ring read (1 word per 8 bytes): 104 ns uncached, 31 ns
cached (R13 at `0x73200000` 2 MiB, RASR `0x13030029`, lines invalidated each lap). AP CPU clock 624 MHz =
15.36 MSPS × 40.625 (same crystal). Evidence: `hookx_sysinfo.log`, `hookx_rdbench.log`, placar (casa2 intro, (7)).

**F-16 Hook task priority: higher number = higher priority; > 31 does not start** (40 failed). Send task 31 / main 30
works; 25/26 makes the queue always full. Evidence: placar ("demodf8 com 2 tarefas").

**F-17 DMA ring format.** The dump ring stores **8 bytes per sample even with one antenna** (`[I,Q,0,0]`, 123 MB/s).
The region `[0x28000, 0xA0000)` of the old capture ring is 1-antenna I/Q at 4 bytes/sample from another producer
(not junk). Old `stream04.bin` tests with `FPV_LANES=1` read the wrong format for most of the file.
Evidence: placar (Medidas de fluxo), `usb_speed.log`.

**F-18 Throughput limits.** Internal USB: 23–26 MB/s without file write (14 with file). `streamraw` (raw I/Q):
8.7 MB/s ours, 15.8–25.5 shramko (with holes). Original `CMD_IQ_DEMOD_S8`: 3.9–4.1 MB/s (250 ns/sample).
Our `CMD_IQ_DEMOD_F8`: 7.4 → 12.0 → 12.28 MB/s (2 tasks), 11.9 MB/s with prio 30/31 = 78 % of real time in
`f8run`; live (daemon, 6 MiB commands) 10.0–10.7 MB/s. `f8_block` = 39 instructions per 4 samples, no stack use;
compute ~45 ns/sample; record busy time 4.9 ms vs 4.26 ms real (13.36 MSPS). Evidence: placar; Fable analysis §1.

**F-19 Crash-prone hook configurations** (radio hangs or hook does not start; recover by bring-up): priority 40;
a 48 × 16 KiB queue at `0x73300000` with a 512 KiB ring (radio fell after 4 s, came back by itself); killing the
snapshot-mode daemon or `streamraw … async` (hook dropped, re-run bring-up); live `--bw5` (hook stopped
answering, "AP hook ping failed"). Evidence: placar.

**F-20 Stock coarse AGC cycles 3 gains without a DJI link.** Levels −20 / +10 / +45 dB (bytes `0xEC`/`0x0A`/`0x2D`;
also `0x29`/`0x2B` = +41/+43), ~28–35 blocks of 64 KiB (~170 ms) each, cycle ~0.5 s, with or without the drone.
In I/Q photos: low ~4–5 ADC steps (27 % of photos), mid ~90, high ~150–240 (I saturates at ±225 in high gain).
Low gain = "snow" (below the FM threshold); high = clipped whites. Evidence: placar (1-noise), (2), `hookx_f8log_*.log`.

**F-21 Gain table and state addresses (L1C RAM).** Bytes `EC 0A 2D` in 24 structures of `0x13C` bytes from
`0x7127746a` to `0x712790da` (4 of them `EC 0A 28`), neighbours `d8 f6 19 d8 00 19 | ec 0a 2d | 1e 12 06`.
Current gain, 1 byte per antenna: `0x71249580`/`0x71249584`; same value also in `0x7124b420/24`, `0x71259d08`,
a table at `0x71216xxx`, 30 words from `0x71277388`. Firmware text `agc_corse_flag` (AP image). The gain decision
code is in the L1C core, not the AP (`s2_plain/ap_itcm.bin` has no reference). Writing the 24 structs (48 `w32`)
locks the gain: `gain_mid.sh` → `0x71249580/84` = `0x00000a0a` in 19 of 20 reads. RAM only; **reset by every
bring-up**. Evidence: placar (2)/(3), `build/hookx/gain_*.sh`, `hookx_gain_mid.log`, `hookx_scan1.txt`.

**F-22 Old candidate words are not the gain.** `0x71248f5c` (values 0, `0x01000101`, `0x02000202`),
`0x71203578` (`0x0a`/`0x2d`), `0x71286028`, `0x71286a9c` do not follow the gain level. `0x71286a9c` changes every
ms (it is not the scan slot). Evidence: placar (1), (2), (7).

**F-23 Receiver pauses by the radio firmware.** The DMA writer stops for **6.000 ms (exactly 92160 samples)**,
sometimes 9 or 15 ms; not periodic. Share of time: drone on, `bw 4`: 9–20 % (most 12–17 %, 15 recordings); drone
off ~5 %; `bw 5` 2.6–2.8 % (9 ms, ~3/s). Each 6 ms pause arrives as 2 events (small + large, ~7400 samples apart).
During pauses L1C state words change (`0x71240954` 4→3, `0x71251164` 1→0, `0x7126e5a0` `0x040f0f04`→`0x04000000` =
RX path off). Zeroing the slot-1 flag `0x71286ab8` (`0x0a360001` → `0x0a360000`) did not change the pauses
(restored). Evidence: placar (6)/(7), `hookx_scan2_pausa.txt`, Fable analysis §1.

**F-24 Where samples are lost today (recording `centro/f8rec_bw4_a2e.rec`, live settings):** sent 75.5 %, dropped by
the hook 8.2 %, radio pause 16.3 %. 15 `bw 4` recordings: pauses 9–20 %, hook drops 7–10 %. The hook is fast enough
on average (13.36 MSPS vs 12.9 MSPS written); it drops because it waits for a full record
(`s2_ap_hook.c` line 1116 `if (lag < (ns << bsh) + 64u)`) and drops above 3/4 of the ring (line 1135): only
33k samples = 2.1 ms of slack. A simulator (`tools/an_2026-12-12/sim.py`) reproduces 74.9 % / 8.7 % vs real
75.5 / 8.2. Evidence: Fable analysis §1 (`docs/analysis/2026-12-12_fable_analysis.md`).

**F-25 Radio-side delay ~6–9 ms.** Ring lag median 3.6 ms, p90 4.7 ms, plus up to 4.9 ms until a record is full,
plus USB. (Placar (22) had estimated 1–6 ms.) Evidence: Fable analysis §1 (header clocks).

**F-26 `bw 5` (20 MHz) is much better in recordings but stops live.** In `bw 5` the video needs nf `a2c` too
(see F-12; the earlier reading "bw 5 moves the video 5 MHz" was wrong). Recording `rec3/bw5/f8rec_bw5dec_a2c.rec`
(hook takes 1 sample of 2): bad pixels 1.2 % vs 4.5 %, bad lines 0.09 % vs 2.6 %, colour lock 75/77 vs 80/103
fields. Live: reception stops for 0.4/0.5/1/1.5/2/>3 s every 0.03–4 s; DMA pointer freezes while `DUMP_CTL`
stays armed (`0x00040101`); re-arming (214 times in one stop) does not bring it back; slot combinations
(slot0 bw5 + slot1 bw4 and reverse) and words `0x71286aa0/aa4/aa8/aac/ac0/adc` change nothing. `bw 4` never stops.
Evidence: placar (11)/(12), `hookx_bringup_bw5*.log`.

**F-27 Radio "deaf" state.** After ~2 h idle (and at least twice more: afternoon of 2026-12-11 `st_live42`, 18:27)
the radio delivered data (11 MB/s, peak ~80 at gain 30) but saw no drone; after stopping the daemon the writer
did not restart (`f8run` 0 bytes, 214 rearms). A new bring-up always fixed it. Cause unknown (HYPOTHESES H-6).
Mitigation: `watchdog.sh` (v0.2), tested by freezing the receiver: video back in 52 s.

**F-28 Radio text shell is closed** on this production firmware: op `0x18` → `autotest cmd 0x18 isn't in list`
(radio log `SDRUART-0353-04.log`); CP state query (`-c 0x55 0002` → `00 01 07`) works through `dji_sys` → if4.
Radio address `0x0e00` (Pigeon `0x0e01`); `-1002` = ack timeout. Evidence: backup analysis FINDINGS §9.

**F-29 Radio USB interfaces.** 11 bulk interfaces; `if0`, `if3` named "MA Channel", the others "HS/SS-Data
Channel"; stock claims `if4`, `if7`, `if8`, `if9`; unused `if0,1,2,3,5,6,10`; the hook uses **if10**.
Holders of `/dev/bus/usb/002/002`: `dji_sys` (3 fds), `dji_sdrs_agent` (1). Evidence: backup analysis §7.

## C. The analog signal

**F-30 Test camera is PAL:** 983.04 samples/line at 15.36 MSPS, 312/313 lines per field (312.5 average), 50 fields/s.
The first daemon (`--analog`) wrongly said NTSC. Evidence: passo 7, `paldec.py`.

**F-31 VTX FM numbers.** Deviation ~6.4 MHz/V; with old tuning: blank −4.8 MHz, white −0.3 MHz, sync tip outside
the ±5 MHz filter. With `--centre`: sync tip −5.10, p50 −2.52, white 0.00 MHz (p1/p50/p99 of the stream). Audio
carrier at 6.501 MHz (+21–24 dB over the floor at full rate; removed by HB4 by 55 dB). Evidence: casa1 notes,
placar (13), Fable analysis §5/§checks.

**F-32 PAL colour is recoverable from the FM discriminator at full rate only.** Burst coherence lag-2 0.84, V switch
alternates in 90 % of lines (capture p0c_1). The chroma side band sits in the other half of the band, so the
half-rate path loses it. Camera crystal offset +38…44 Hz (lock per capture, memory valid across captures).
Evidence: memory notes casa1/casa2, `tools/fable_decoder/burst_disc.py`, `test.sh` (drift 34–44 Hz).

**F-33 Inverted burst.** At the bottom of the field the blank level drops 0.1–0.2 MHz to the filter edge (−5 MHz);
the carrier gets weaker than a side band, the discriminator is captured and the burst sign flips. Detect: mean
frequency in the burst window > 0.6 MHz above the rest of the porch ("bump"); use those lines with inverted sign.
Without it half the captures had colour turned 180°. Evidence: casa2 notes; `test.sh` lists normal/inverted counts.

**F-34 Radio DC residue beats with the carrier at |fc| = 3…5 MHz:** a 30 kHz high-pass is needed in the chroma path;
wider kills colour of pixels with carrier at −4.43 MHz. Junk gate: control band at 5.4 MHz (no chroma) measures
noise/edges. Evidence: casa2 notes.

**F-35 Burst amplitude read low when lines are missing** (sum less coherent): `c_amp` 0.04–0.157 field to field
(colour gain 2–4×, "strong-weak" flicker). Fix in `sc_row`: rise 0.05, fall 0.0003 → burst 0.140–0.164.
Evidence: placar (15), `FPV_CDBG=1`.

**F-36 Chroma gain depends on brightness (single side band).** With `--centre` the lower chroma side band
(carrier − 4.43 MHz) is outside the ±5.2 MHz filter for dark/mid pixels and comes back for bright pixels (carrier
above about −0.8 MHz): chroma gain ×1.00 (L 0–0.6), ×1.13 (0.7), ×1.46 (0.8), ×1.82 (0.9), ×1.98 (1.0) with a
sharp FIR model; hue also turns with real filters (−10…−27°). The burst (at blank) sets the gain, so highlights get
too much colour = the blue/cyan halo. Chroma delay `c_delay = 32` verified correct (not a timing error).
Evidence: simulation `tools/an_2026-12-12/dgain.py`, `cdel.py`; Fable analysis idea 5. **Model-based**; a
measured table (colour bars into a VTX) does not exist yet.

**F-37 Interlace exists but the shift is small.** V-sync spacing alternates 312 / 312.5 / 313 lines (32/28/33
cases in `f8rec_bw4_a2e.rec`). Measured picture offset between field parities: ~0.2 rows (control −0.1);
Fable's first estimate was ~0.4 (noisy). Conclusion: not worth a half-row shift (idea 8 skipped). Evidence:
`tools/an_2026-12-12/interl.py`, session 2026-12-12.

**F-38 Line/field lock is robust to white noise.** Weak-signal bench: 97.9 % of rows placed down to 5 dB CNR,
97.5 % at 3 dB. Evidence: Fable analysis idea 4 (`tools/an_2026-12-12/mknoise.py`).

**F-39 Porch noise as a CNR meter.** Variance of the pre-filter frequency (`nz_r`) over 8.2–9.6 µs of the back porch,
in PF26 units, live settings: clean .0045, n40 .0046, n20 .0116, n16 .0224, n13 .0408, n11 .063, n9 .102,
n5 .487 (monotonic). Measuring after the filter was not monotonic (PF15 smears edges). Evidence: v0.3 work,
`FPV_NZLOG=1` in `fpv_host`.

**F-40 Luma filter choice vs noise** (luma PSNR, fixed filters, no `ph_wide`): PF15 (1.5 MHz) beats PF26 from 13 dB
CNR down (13: 23.9 vs 23.6; 11: 24.0 vs 22.8; 9: 23.4 vs 21.6). PF30 (3.0 MHz) is worse already at 16 dB.
`cfg.ph_imp` (1-sample impulse filter) is worse at every noise level. A real click remover (`declick.py`) helps
only below 7 dB (+1.7 dB at 5 dB) and is too costly for the A55 as written. Evidence: v0.3 bench; Fable idea 4.

**F-41 The colour gate threw colour away in weak signal.** Hard gate `g = (m − 1.6·sqrt(junk))/m`: true colour kept
0.32 at 20 dB, 0.13 at 16 dB, 0.06 at 13 dB, 0.03 at 9 dB; it also removed ~37 % of true colour on a clean signal
(why `--sat 130` was needed). Evidence: Fable idea 3, `csat.py`.

## D. Goggles-side performance

**F-42 A55 decoder cost per input sample (1.2 GHz),** v0.1/v0.2: conversion 4.0, half-band 11.4, final filter 5.8,
`lb_append` 13.5, `track` 11.7 = **48.5 ns** (was 69.5 before hand NEON); with colour on one core 95.5 ns (chroma 24.8,
`sc_row` 15, rest 55.7) vs budget ~90 (11 MSPS) → split into 3 processes. Mac M4: 3.6–7.5 ns/sample. A55 is
25–55× slower than the M4 for the snapshot decoder. `nanosleep(100 µs)` lasts 216 µs. Evidence: placar (9)/(10).

**F-43 Drawing and display.** Colour blit 21 → 13 ms per field (fast path); v0.2 row-band drawing: `lat_ms` 4–10,
screen age 1.7–3.6 ms (~7 ms radio-bytes-to-screen); view copy 12 → 0.9 ms. `dji_media_server` uses 60–67 % of a
core for minutes after boot, ~14 % later. Evidence: placar (10), (22).

**F-44 The radio delivers ~33 fields/s live** (10.4 MB/s of 15.36); this, not drawing, limits smoothness in v0.2.
Gap between two radio commands 11–17 ms; with clock-based gap handling (`fpv_rec_gap`) the decoder keeps its place
across commands (`lost=0`). Evidence: placar (17), (22).

## E. UI / Embedded Wizard (DJI `dji_glasses`, build 38460)

**F-45 Native menu integration.** All symbols found by exported name in `libew_gls.so`; vtables checked (magic
`0x434c4153` "CLAS", parent class), slots 55/57/59/60 and sizes. Settings/Transmission/More rows use
`MxMenuDefinitionMenuItem_subMenuAction` → `PopUp(MxBindableMenuItem__Menu(sender), menuDef+0x78,
LoadMenuDataSource(menuDef))`. Our page: class `DuThemedControlsLevel2Menu`, own
`MxMenuDefinitionabstractMenuDataSource` (`AppendItem`), rows `MxBindableMenuItemData` +
`MxBindableMenuItemActionValue` made by `EwNewObjectIndirect`; row kind at +0x90 = 18 (action; 0 = label crashes in
`MxBindableLabelMenuItem_InitializeWithData`). Menu owner at +0x30 (0 = closed; BACK does not call Dismiss).
Icon via `EwLoadResource(&res, __vmt_ResourcesBitmap)`, `DuImageQuickBarWifiScreen`. Evidence: placar (20),
`build/mods3x/mods/menu-inject/menu_inject.c`, `versions/2026-12-11c_native_menu/`.

**F-46 Fake/static EW objects crash the garbage collector** (`EwReclaimMemory`): use real objects + `EwLockObject`.
**F-47** Screen capture works only in-process (dmabuf copy, `ui-shot`); `/proc/<pid>/mem` cannot read dmabufs.
**F-48** With `sendevent`, key 103 moves down and 108 up on our page (inverse of expectation); real 5D buttons not
tested. **F-49** Restarting the modded UI many times < 30 s apart trips the loader guard (`odji/DISABLED`).

## Contradictions and outdated statements found during this handoff

| Statement | Where | Status |
|---|---|---|
| "Run custom modem code: impossible" | `goggles3-backup/docs/OPEN_ANALOG_VRX_ANALYSIS.md` §1.3, backup FINDINGS §5 | **Outdated**: OpenDJI's RAM hook (stock signed images + one patched word) runs our code on the AP core (F-08). |
| "No raw-sample channel" | same §1.3 (TOZ) | **Outdated** for the hooked radio: the hook reads the RXDFE dump ring. |
| `/cache` writes = G3, SELinux changes = G4 | `goggles3-backup/docs/SAFETY_GATES.md` | Superseded by explicit owner approvals (autostart, permissive). Still valid for everything else. |
| "~45 fields/s" (v0.1) | old v0.1 text | Wrong: the radio delivers ~33 fields/s (CHANGELOG v0.2). Placar (9) "40–53 fields/s" counted per-log fields incl. partial. |
| "bw 5 moves the video 5 MHz lower" | placar (11) | Wrong, corrected in placar (12): the video is ~10 MHz low in both modes (F-12). |
| "Radio-side delay 1–6 ms (estimate)" | placar (22) | Measured 6–9 ms (F-25). |
| "Interlace offset ~0.4 rows" | Fable analysis idea 8 | Re-measured ~0.2 rows (F-37). |
| "Hook proven only on 32055 = '1400'" vs shramko "1600" | docs/plans/analog-plan.md | Naming conflict only; see F-08. |
| README image `docs/no_signal.png` | `README.md` line 8 | File was missing; added in this handoff (copy of `versions/2026-12-11d_v0.1_autostart/sem_sinal.png`). |
| `results/home2/cor_C_20_capturas.png`, `results/home2/c2/c_canvas43.ppm` | `build/fstream/test.sh` regenerates them | The committed copies are v0.2-era outputs; running `test.sh` with v0.3 defaults rewrites them (working-folder copies are newer). |

## F. Astra offline follow-up (2026-12-12)

- **F-50 (E-48).** Absolute chroma interpolation indices exceeded signed 32-bit range near 1118.48 s without full reset. The source now subtracts whole ring turns after absolute validity checks. Deployed binaries were not updated.
- **F-51 (E-49).** F-38 counts accepted rows relative to received bytes. It cannot establish picture freshness. Between detected syncs an ideal replay of the current cursor replaced 8,042 and 8,860 good writes before first use on A/B.
- **F-52 (E-50).** F-25 is a model. The command bridge overcounts a synthetic initial skip and an in-record pause. The bw5 producer and payload counters use different units. No optical latency was measured.
- **F-53 (E-51).** F-24's simulator clips large skips. Keeping elapsed time and modelling recorded stalls fits these clips substantially better, without proving the cause or forecasting stalls. See [offline results](astra/OFFLINE_RESULTS.md).
