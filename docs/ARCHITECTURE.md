# Architecture

Status 2026-12-12. Tags: **[C]** confirmed by measurement or by reading code/config; **[I]** inferred from
evidence; **[S]** speculation. Sources are named in brackets; "placar (N)" = `results/home2/test-log.md` section N.

## 1. DJI Goggles 3 hardware and software (as far as known)

| Item | Fact | Tag / source |
|---|---|---|
| Unit | Goggles 3, device `e3t_zv902`, firmware `01.00.1600`, build `38460` (2026-10-19), module 2805 = `10.00.67.17`, active slot 1 | [C] `goggles3-backup/docs/SAFETY_GATES.md`, getprop |
| Host SoC ("AP side" of the goggles, "E3T") | 4× Arm Cortex-A55 (`CPU part 0xd05`), NEON with dot product and fp16; **1.2 GHz** measured | [C] OPEN_ANALOG_VRX_ANALYSIS §1.1; placar (9) |
| Host OS | Linux 5.4.123-rt, "Android NATIVE": no Android framework, no SurfaceFlinger, no zygote. `init` services from `/system/etc/init` and `/vendor/etc/init`. | [C] |
| Host RAM | Linux sees about 450 MB (tmpfs defaults = half). ~120 MB free while running. | [C]/[I] |
| Storage | eMMC, A/B slots, `/system` with dm-verity `restart_on_corruption`, `/cache`, `/data`, `/blackbox` (logs; `flightNNNN` folder per boot) | [C] RECOVERY.md |
| Radio ("modem", "C5", DJI **Sparrow2**) | Separate chip, internal USB 3.0 device on xHCI `f9000000.usb` (bus 2, 5 Gbps). Enumerates as BootROM `2ca3:0040` → LK fastboot `18d1:d00d` (`product:eagle-fpga`) → product `2ca3:1020` (11 vendor bulk interfaces, class ff, 1024 B packets) | [C] FINDINGS 2026-12-04 §1, §7 |
| Radio cores | **AP**: Cortex-M7 r1p2 (privileged, caches OFF in stock: CCR `0x00040200`, D-cache 8 KiB 4-way 32 B lines). **L1C**: second core that runs the physical layer (gain control, receiver scheduling). **DSP** (CEVA class per TOZ, unverified for Sparrow2). **CP**, **SCP**. Hardware blocks **RXDFE** (receive digital front end with a DMA "dump" engine) and **TXDFE** | [C] placar "hookx_sysinfo"; [I] for DSP type |
| Radio firmware | Loaded by the host at every boot from `/vendor/modem_firmware/sparrow2/` (profile dir, here `za530_pro`) + `/cali/sdr/nvram/*`. Code images (`ap.img`, `cp.img`, `dsp.img`, `l1c.img`, `scp.img`) are `IM*H` containers, TBIE-encrypted, RSA-3072 signed. Config blobs (`rf_nvram.bin`, `pwr.bin`, `ipc.bin`, `amt.bin`, `cp_nvram.bin`, `share_info.bin`) are plaintext `SDRH` | [C] |
| Radio front end | 4 receive chains seen live (`ant 0a3b g3`: 4 chains rms 25–37, passo 5); 2 physical antennas used by the hook masks `0x04`/`0x08`/`0x0c` | [C]/[I] |
| Second radio | Unisoc Marlin3 Lite SC2355 Wi-Fi/BT combo over SDIO. Not used. | [C] |
| Display | `/dev/dji_display` owned by `dji_media_server`; UI process `dji_glasses` (Embedded Wizard GUI, `libew_gls.so`) draws 1920×1080 | [C] |
| External USB-C | dual-role (`f9100000.usb`, gadget + xHCI host), kernel has `uvcvideo`. Not used (out of scope). | [C] |

Relevant stock processes: `dji_sys` (DUML router, holds the radio USB device), `dji_sdrs_agent` (radio service:
loads/monitors Sparrow2; property `dji.sdrs_agent_service`), `dji_glasses` (UI; property
`dji.glasses_service`), `dji_media_server` (display server; must never be stopped), `dji_wlm`, `dji_gfsk_agent`
(separate GFSK radio, likely RC link), `dji_dsp`, `dji_amt` (factory RF test), `upgrade_test` (stock binary
used by our autostart), `dji_camera3`.

## 2. How we get control of the radio (the "hook")

Method from OpenDJI (LAP87), shell port from OpenGoggles (morrob955). The stock radio images are loaded as usual,
then one word of the AP image in RAM is changed so the AP jumps into our code. Nothing is written to flash.

```
host (A55)                                    radio (Sparrow2)
gpio0 low/high pulse  ───────────────────────► reset → BootROM 2ca3:0040
die_probe brload bootarea.img  ──────────────► LK (Little Kernel) 18d1:d00d + UART console /dev/ttyS1 @921600
die_probe fbflash ×12 stock images ──────────► staged in radio RAM (pub_key, scp, info, amt, pwr, cpnvram,
                                                rfnvram, ipc, dsp, l1c, cp, ap)
LK "dw 0x894 8" must show 0000a625 (OMC gate)
die_probe fbdownload s2_ap_hook.bin ─────────► LK download buffer 0x61128000
LK "mc 0x61128000 0x51000 <size>"              copy hook into AP ITCM at 0x00051000
LK "mw 0x898 0x00051001"                       AP vector word → hook entry (Thumb)
if "dw 0x71047084" == 0a8009eb: 8 × mw         L1C band-4 table expanded to 5470.5–5969.5 MHz (RAM)
LK "mb 0x6110bcca..0x6110bcd1 0x06" + fbflash dsp → radio boots stock code + hook
                                               product 2ca3:1020 enumerates; hook opens usb0bulk10 (interface 10)
setprop dji.sdrs_agent_service 1               stock agent comes back
s2_usb3_ctl ping  ◄──────────────────────────► PONG from hook
```

Source: `build/autostart/bringup_on.sh` (on-device, used at boot), `build/hookx/s2_ap_bringup.py` (PC-side).
The hook also **hard-blocks TXDFE** (receive only). While the hook runs, the DJI O4 digital link does not
connect [C] (docs/plans/analog-plan.md passo 6). Power cycle = stock radio.

Address check for build 38460: the OMC word `0x894` = `0004b95c 0000a625`, L1C `0x71047084` = `0a8009eb`, and the
9 functions the hook uses start at the same addresses as in build 32055, the build OpenDJI proved [C]
(decrypted AP ITCM dump `s2_plain/ap_itcm.bin`, private).

## 3. Signal acquisition (inside the radio)

```
antennas → RF front end → ADC (~122.88 MSPS raw, seen with streamraw tap 2)
        → RXDFE: mix to baseband, filter, decimate → 15.36 MSPS complex (bw code 4, passband ±5.2 MHz)
                                                     30.72 MSPS (bw code 5, ~20 MHz) — unusable live, see FAILED_ATTEMPTS
        → DUMP DMA ring in SHARERAM at 0x73280000, 1 MiB, 8 bytes per sample ([I,Q,0,0] with one antenna)
        → hook task "run_iq_demod_f8" (M7, priority 30) reads the ring with the data cache ON for this region
             phase step per sample: 2-D table lookup (64×64, 6-bit I/Q after a shift sh from the block peak)
             → int8 phase step, 256 codes = 2π  ("F8" stream, 1 byte per sample)
             → record = 64-byte header + 65472 samples, written to a send queue at 0x73380000
        → sender task "odji_f8tx" (priority 31) → USB bulk IN, interface 10 → host
```

Key numbers [C]: real time = 15.36 MB/s; the hook computes ~45 ns/sample, a busy record takes 4.9 ms against
4.26 ms of signal (13.36 MSPS); live delivery 10.0–10.7 MB/s (~68 % of real time). Losses: radio firmware
receiver pauses 12–17 % (L1C, not fixable from the hook today), hook drops 7–10 % (ring has only 2.1 ms of
slack), 11–17 ms gap between two USB commands (~2.5 %). Sources: placar (5)–(8), (17); `docs/analysis/2026-12-12_fable_analysis.md` §1.

### MPU / memory map used by the hook [C] (`build/hookx/s2_ap_hook.c` ~line 870)

| Region | Address | Use |
|---|---|---|
| AP ITCM | `0x00051000` | hook code (13788 bytes in the deployed version) |
| LK download buffer | `0x61128000` | staging copy of the hook |
| Hook data | `0x611818b8` `g_scan_base`, `0x611818c4` `g_scan_tbl`, `0x611818c0` `g_f8_pz` (pause log; addresses of this specific build of the hook) | |
| Phase table + output (older version) | `0x611a0000` (MPU R14, 32 KiB) | |
| DMA ring | `0x73280000`–`0x7337ffff` (1 MiB), MPU R13 RASR `0x13030025` (cached) | |
| Send queue | `0x73380000` (SHARERAM; USB sends from here at 25 MB/s, from LK SRAM only 12 MB/s) | |
| Other producer | window `0x73200000..0x73278000` written by another firmware producer (1-antenna I/Q, 4 B/sample) | |
| L1C RAM | `0x7120xxxx`–`0x7128xxxx`: gain table, gain state, scan-slot words (see FINDINGS) | |
| Free MPU regions | R13, R14, R15 (R0–R12 used by stock firmware) | |

### Hook command protocol (USB interface 10, request struct `cmd, a0..a3`)

| ID | Name | Arguments / meaning |
|---|---|---|
| 1 | `CMD_PING` | reply PONG |
| 2 / 3 | `CMD_R32` / `CMD_W32` | read / write one 32-bit word of radio memory (RAM) |
| 4 | `CMD_READ_MEM` | read a memory block |
| 5 | `CMD_IQ_CAPTURE` | one snapshot of the DMA ring (old "photo" mode, ~2 MB) |
| 6 | `CMD_BENCH_TX` | USB speed test |
| 7 | `CMD_IQ_ARM_ONLY` | arm dump only |
| 8 | `CMD_W32_BATCH` | several writes |
| 9 | `CMD_TUNE_5G` | tune; `nf = MHz − 3186.5` (1 nf step = 1 MHz) |
| 10 | `CMD_SET_BW` | bw code 3 = 7.68 MSPS, 4 = 15.36 MSPS, 5 = 30.72 MSPS (the hook allows only 4 and 5) |
| 11 | `CMD_SCAN_CH` | channel power scan |
| 12 | `CMD_IQ_STREAM_I8` | int8 I/Q stream |
| 13 | `CMD_IQ_STREAM_RAW` | a0 bytes, a1 antenna mask (4/8/0xc), a2 bw, a3 tap (0/1 post filter, 2 ADC) |
| 14 | `CMD_RESTORE_DIGITAL` | restore tuning only (does not reload the radio) |
| 15 | `CMD_IQ_DEMOD_S8` | original OpenDJI on-radio FM (4 MB/s) |
| 20 | `CMD_SYSINFO` | ours: CONTROL, CPUID, CCR, CTR, CLIDR, CCSIDR, MPU_TYPE/CTRL, 16 × (RBAR, RASR) |
| 21 | `CMD_RDBENCH` | ours: ring read speed test (cached / uncached) |
| 22 | `CMD_IQ_DEMOD_F8` | ours: the live stream. a0 bytes, a1 antenna mask, a2 bw, a3 chunk samples; **bit 24 of a3 = records with header** (`s2_usb3_ctl f8run … 287` = prio 31 + 256) |
| 23 | `CMD_F8_STAT` | counters of the last F8 run |
| 24 | `CMD_F8_LOG` | per-chunk log of the last F8 run (peak, sh, tick, 4 candidate words) |

### F8 record header (64 bytes, 16 little-endian words) [C] (`s2_ap_hook.c` ~line 1160, `fpv_feed_f8rec`)

| Word | Content |
|---|---|
| 0 | magic `0xf8a55a8f` |
| 1 | sequence number |
| 2 | samples skipped before this record (hook drops + rearm time) |
| 3 | `ns`, samples in this record (≤ 65472; decoder accepts 1…65536) |
| 4 | `peak & 0xffff` \| `sh << 16` |
| 5 | tick |
| 6 | gain |
| 7 | `prod` (DMA write counter) |
| 8 | total skipped |
| 9 | CPU cycle counter (DWT); AP CPU = 624 MHz = 15.36 MSPS × 40.625, so bytes = cycles × 64 / 325 |
| 10 | consumed counter |
| 11–14 | two pause events (offset, samples) |
| 15 | `rearms` (non-zero only when the DMA writer is stuck) |

## 4. Host pipeline (goggles A55): `s2_sdr_fpvd`

One binary, freestanding (`-nostdlib`, static, no libc), 4 processes sharing one `mmap` area (`struct mc_shared`):

```mermaid
flowchart LR
  R[USB reader process<br/>bulk IN iface 10<br/>~24% of a core] -->|shared ring| D
  D[Decoder process<br/>fpv_feed_f8rec → front end<br/>→ do_line / track<br/>~62%] -->|frequency blocks<br/>cq_* queue 128| C
  D -->|rows<br/>mc row queue 512| P
  C[Colour process<br/>fpv_chroma_poll<br/>band-pass at 4.43 MHz<br/>~32%] -->|chroma ring<br/>FPV_CRING 32768| P
  P[Picture process<br/>sc_row burst lock<br/>fpv_sfield_row / sfield_put<br/>blit 640×360<br/>~48%] -->|/dev/odji/sdr-canvas.bin<br/>mmap, commit counter| V
  V[mod_sdr_view.so<br/>inside dji_glasses<br/>3× copy to 1920×1080] --> S[/dev/dji_display<br/>dji_media_server]
```

CPU numbers are v0.1/v0.2 measurements (placar (10)); total ~1.7 of 4 cores, plus `dji_glasses`,
`dji_media_server` (60–67 % in the first minutes after boot, ~14 % later).

### Decoder (`build/fstream/fpv.c`, ~2100 lines)

| Stage | Function(s) | What it does |
|---|---|---|
| Record parse | `fpv_feed_f8rec` (~1380) | reads records in any chunk size, applies `skipped` (`fpv_skip`), pause events (`fpv_pause`), radio-clock gaps between commands (`fpv_rec_gap`), peaks for AGC (`rec_pk_sum/n/clip`) |
| Phase input | `fpv_feed_ph8`, `ph_pairs`, `ph_block`, `ph_clean` | int8 phase steps → with `ph_lin` (live): direct frequency path, no atan2 |
| Front end | `fe_block`, `fe_run`, `fe_post` (~1238), `fe_convert` | half-band + decimate by 2 (7.68 MSPS), final low-pass (PF15/PF26/PF30 = 1.5/2.6/3.0 MHz; `post=4` in v0.3 chooses by noise), notch at 2.066 MHz (`notch=1`) |
| Line buffer | `lb_append` (~671), `lb_compact` | gate/"amplitude" proxy from tiny phase steps, `ph_hold` (repeat last good value where the carrier vanishes), v0.3 raw copy `nz_r` for the noise measure |
| Sync | `acquire`, `acq_consistent`, `track`, `do_line` (~404), `sync_peek`, `resync`, `frow_clock` | H-sync by frequency (`ph_wide` with `--centre`), flywheel, V-sync accepted only ±3 lines of a whole number of fields from the last one; field row from the radio clock (field = 312.5 lines) |
| Pause handling | `fpv_pause`, `pause_expire`, `hold_out` | uses the exact pause length to keep the field row |
| Colour front end | `ch_run`, `ch_hp` (30 kHz high-pass), `ch_bp` (5.4 MHz control band), `ch_rot`, `ch_lp`, `ch_disc`, `ch_back`, `fpv_chroma_poll` | demodulates chroma from the full-rate discriminator |
| Burst lock | `sc_row` (~1709), `sc_sums` | causal PAL burst fit over the last 48–64 bursts, 3 drift candidates; burst amplitude filter rises fast (0.05) and falls slow (0.0003); inverted-burst handling (`bump`) |
| Field assembly | `fpv_sfield_row`, `sfield_put` (~1779; v0.3 chroma field average) | rows → field 640×288 |
| Draw | `color_planes_rng` (~1889; soft gate v0.3), `yw_table` (~1947; v0.3 chroma gain vs luma), `fpv_field_blit_color_rows` (~1996), `fpv_field_ready_y` | draws bands of ≥ 12 rows as they arrive (`--draw-rows`) |

Live daemon command (v0.3, from `build/autostart/start_rx.sh`):

```
s2_sdr_fpvd --daemon --live <MHz> --stream --stream-hdr --ph-lin --color --centre --agc --stream-mib 6 \
            --sat 100 --draw-rows [--box43] --verbose      # v0.2: --sat 130; v0.1: --sat 130, no --draw-rows
```

| Flag | Meaning |
|---|---|
| `--stream` / `--stream-hdr` | F8 phase stream, with record headers |
| `--stream-mib 6` | one radio command = 6 MiB (~0.4–0.58 s); gain control acts once per command |
| `--ph-lin` | linear frequency path (no atan2), 30 % cheaper |
| `--centre` | tune 8 MHz below the channel (`nf 0xa2e` for 5800) + wide decoder mode `ph_wide` (see FINDINGS F-12/F-13) |
| `--agc` | our gain control: from record peaks; 1 step per command; peak > 1250 or 2 % of records ≥ 1900 → −3 dB (−6 if > 1700; v0.1 added −9/−6/−3 steps), < 600 → +3 (+6 if < 250); range −10…+30; writes the 24 gain-table structs with `CMD_W32` |
| `--color`, `--sat N` | PAL colour; saturation in **percent** (100 = normal) |
| `--draw-rows` | draw bands of rows as the field arrives (v0.2) |
| `--box43` | 4:3 with black bars (default: stretched to 16:9) |
| v0.3 only | `--pic-v02` (all v0.3 picture changes off), `--post 0..4`, `--no-cavg`, `--no-ygain`, `--cbeta N` (×100) |
| Other | `--no-split` (1 process), `--no-ph-hold`, `--skip-rows N` (default 300), `--canvas-data` (canvas file in /data), `--file-canvas`, `--bw5` (do not use live), `--centre-off N` |

Log line (every command) in `odji/st_boot.log`: `fields=`, `color_fields=`, `lat_ms=avg/max`, `decode_pct=`,
`kBps`, `gap_ms=`, `lost=`, gain, peak, and in v0.3 `pf=` (luma filter: 0 = PF30, 1 = PF26, 2 = PF15) and
`nz=` (porch noise × 10000).

Control files in `/data/local/tmp/odji/`: `analog.cmd` (append-only command file, e.g. `set-mode analog band F ch 3
freq 5800`, `search common`), `scan-results.txt`, `analog.status`, `menu-page.state` (`band=`, `channel=`),
`sdr-view-off`, `video-stop`, `fpvd.stop`, `autostart-off`, `watchdog-off`, `box43-on`, `versao`, `versao.ativa`.

## 5. Rendering

- Canvas: `/dev/odji/sdr-canvas.bin` (tmpfs, 640×360 RGB + header; `hdr.reserved[0]` = commit counter, odd = drawing;
  `hdr.reserved[2]` = `field << 16 | rows ready`). Field 288 rows is scaled ×1.25 to 360 rows.
- `mod_sdr_view.so` (`build/mods3x/mods/sdr-view/sdr_view.c`) runs inside `dji_glasses`: 4 ms tick, copies only
  the new rows, each pixel 3×3 to the 1920×1080 frame, never reads the frame back (12 ms → 0.9 ms per copy).
  Stats in `odji/sdr-view.stats` every 2 s. Pauses while the DJI menu is open (`odji/sdr-view-off`).
- Loader: `libodji_loader.so` (OpenDJI framework) preloaded into `dji_glasses`; mods in `odji/ui/mods/`:
  `mod_display_hook.so`, `mod_input_guard.so`, `mod_menu_inject.so`, `mod_sdr_view.so`.
- Native menu: `mod_menu_inject.so` adds an "Analog" row (last, icon `DuImageQuickBarWifiScreen`) to DJI's side
  menu and a native page (`DuThemedControlsLevel2Menu`): Vídeo analógico, Banda, Canal, Buscar canais, Fechar vídeo.

## 6. Boot (autostart) chain

```mermaid
sequenceDiagram
  participant init as init/product_debug_config
  participant ut as upgrade_test load_cmd (stock)
  participant p as /cache/upgrade_test/persist.sh
  participant b as odji/autostart/bringup_on.sh
  participant w as watchdog.sh
  init->>ut: start_upgrade_test.sh -r & (every boot)
  ut->>p: system("/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test")
  ut-->>ut: deletes UP_INFO_BLK_UP_TEST_SAVED_CMD after system() returns
  p->>p: gate device e3t_zv902 + build 38460; SELinux permissive (guarded devmem)
  p->>p: background: re-arm SAVED_CMD + upgrade_info (v0.3: 30 tries, every 2 s)
  p->>p: wait for dji_glasses (≤90 s); exit if none or ro.bootmode=charger (v0.3)
  p->>p: +15 s: restart dji_glasses with LD_PRELOAD mods (fallback to stock if it dies in 10 s)
  p->>b: +5 s: radio bring-up (hook in RAM)
  b->>b: start receiver via start_rx.sh (version from odji/versao)
  b->>w: start watchdog (log still 30 s → bring-up again)
```

Time from `persist.sh` start to video: ~55 s (boot 425 test), ~1 min typical.

## 7. Communication protocols

| Protocol | Use here |
|---|---|
| DUML (DJI's message bus) over the goggles' USB gadget | `duml_adb_enable.py`: commands `0x07/0x64` (toolya method) enable root ADB until power-off. Radio diag path `dji_mb_ctrl -S test -R diag -g 14 -t 0 -s 0x9 -c 0x55` to Sparrow2 host `0x0e00` (Pigeon is `0x0e01`) |
| Fastboot (LK) over internal USB | `die_probe brload/fbflash/fbdownload` |
| LK UART console `/dev/ttyS1` 921600 raw | `dw`, `mw`, `mb`, `mc` memory commands |
| usbfs bulk, radio interface 10 (`usb0bulk10`) | our hook protocol (section 3) |
| Shared memory / files on tmpfs | daemon ↔ view mod ↔ menu mod |

## 8. Decisions and their reasons (challenge these)

| Decision | Reason at the time | Open doubt |
|---|---|---|
| FM demod in the radio (1 byte/sample) instead of raw I/Q to the host | raw I/Q 2 antennas = 122.9 MB/s; 1 antenna 61.4 MB/s; measured `streamraw` 8.7 MB/s; F8 reached 12 MB/s | an I/Q path with 4 B/sample from the "other producer" exists and was never tried as a stream |
| `bw 4` (15.36 MSPS, ±5.2 MHz) | `bw 5` (20 MHz) gives a much better picture in recordings but the radio stops 0.4–3 s at random | cause of the stops unknown |
| `--centre` = 8 MHz below | exact centre (10 below) gives a checker pattern (DC canceller); 7 below does not lock | the "10 MHz offset" may be a tuning-formula offset, not the VTX (see HYPOTHESES H-1) |
| Gain via table writes (`--agc`) | stock coarse AGC cycles 3 gains when no DJI link | gain logic is in L1C; only the table is changed |
| Decoder split in 3 processes | colour costs 95.5 ns/sample on one core; budget 90 | CPU cuts (NEXT_STEPS) could make 1–2 processes enough |
| Autostart through `upgrade_test` + `/cache` | no other boot hook without writing `/system` | depends on build 38460 and the SELinux address |
