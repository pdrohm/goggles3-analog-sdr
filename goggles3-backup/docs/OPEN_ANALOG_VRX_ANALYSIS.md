# Open-source analog VRX for DJI Goggles 3: what it would take

Desk research, 2026-12-04. No device access. No downloaded code was run.
Target: DJI Goggles 3 (ZV902), firmware 01.00.1600 (owner's unit: `ro.dji.build.version`
10.00.67.17, `ro.build.version.incremental` 38460, `ro.build.type` userdebug [C: getprop]).

This file is about using the goggles' **own radio and antennas** to receive 5.8 GHz analog FM
video. It does not cover external receivers. For the external-receiver path, see
`ANALOG_FEASIBILITY.md`.

Tags:

- **[C: source]** = confirmed by that source (the source may itself be a community report).
- **[I]** = inferred (my reasoning, not checked).

Source keys:

| Key | Source |
|---|---|
| `TOZ` | github.com/Twotoz/toz, commit f713300 (cloned 2026-12-04). Files under `research/`. |
| `TOZ-MA` | `TOZ` `research/g3/modem-access.md` |
| `TOZ-F` | `TOZ` `research/g3/findings.md` |
| `TOZ-IQ` | `TOZ` `research/g3/android-iq-path.md` |
| `TOZ-WIFI` | `TOZ` `research/g3/wifi-chip.md`, `research/wifi-sdr.md`, `research/g3/dji-marlin3-image.md` |
| `TOZ-DSP` | `TOZ` `research/dsp/fm-demod.md` |
| `TOZ-VAL` | `TOZ` `research/validation.md` |
| `GG-MLC` | ggurov/dji-goggles3-display-unit `MODEM_LOAD_CHAIN.md` (measured on a rooted G3, 01.00.1300) |
| `GG-ROOT` | same repo, `RETAIL_ROOT.md` (local copy in `docs/sources/`) |
| `OSCAR` | oscarliang.com/dji-goggles-3-visor-analog-hack/ (2026-12-01) |
| `DC1` | dronecamps.com/news/dji-goggles-3-visor-analog-hack (2026-12-01) |
| `DC2` | dronecamps.com/news/visor-dji-goggles-3-osd-hack-guide (2026-12-01) |
| `ORCAS` | orcasfly.com/2026/12/03/dji-goggles-3-analog-mod-sdr-firmware-security/ (shop blog, mostly speculation) |
| `VISOR` | visor.technology homepage (app shell only, no technical text) |
| `getprop`, `mounts`, `cpu` | owner's `device-info/getprop.txt`, `mounts.txt`, `cpu_mem.txt` |

---

## 0. Short answer

1. **TOZ says the native route is blocked on G3** at the modem boundary: the Sparrow2 video modem
   gives the Android host no raw I/Q, and it runs only DJI-signed, encrypted code
   [C: TOZ-MA, GG-MLC].
2. **Visor says it works.** A demo shows analog 5.8 GHz video on a Goggles 3 through its own
   antennas, with a band scan and automatic antenna selection [C: OSCAR, DC1]. No source says
   which chip demodulates, whether raw I/Q is used, the frame rate or the latency
   [C: OSCAR, DC1, DC2].
3. **Both can be true only if Visor has something that TOZ did not find:** a modem-side code
   execution primitive, or a stock modem mode that exports samples (for example a factory/AMT
   or debug mode on an unclaimed USB interface) [I]. Visor has not said which.
4. **The demod and display half is a normal engineering job** (FM discriminator + CVBS sync +
   raw-frame display) once samples or demodulated video come out of the radio [I, based on
   TOZ-DSP and public SDR receivers].
5. **Biggest blocker: the sample source.** No open, documented way exists to get pre-demod
   samples out of Sparrow2 or to run own code on it. Until that changes, an open-source team
   cannot build this. With that primitive, the rest is roughly 4 to 8 person-months [I].

---

## 1. What is known about the radio

### 1.1 Hardware and software map

| Item | Fact | Tag |
|---|---|---|
| Host (AP) | E3T SoC, 4x Arm Cortex-A55 (`CPU part 0xd05`), NEON with dot-product (`asimddp`) and fp16. Linux 5.4.123-rt, "Android NATIVE" (no Android framework). | [C: cpu, getprop] |
| Host RAM | `devtmpfs` 224,588 kB and `/mnt` tmpfs 229,928 kB. These defaults are half of RAM, so Linux sees about 450 MB. | [C: mounts] / RAM size [I] |
| Video modem | Sparrow2 ("C5"), a **separate USB device** on the AP's internal bus. States: boot ROM `2ca3:0040` (Unisoc BROM style), LK bootloader `18d1:d00d` (fastboot, `product:eagle-fpga`), product `2ca3:1020` (SuperSpeed, 11 vendor interfaces). | [C: GG-MLC §1] |
| Modem firmware | `/vendor/modem_firmware/sparrow2/` with `ap.img`, `cp.img`, `dsp.img`, `l1c.img` per profile (default + 9 named profiles, e.g. `wa520`, `za530_lite`), plus `ipc.bin`, `amt.bin`, `bootarea.img`. | [C: TOZ-F] |
| Modem signing | Every image is IM\*H, `TBIE`-encrypted, RSA-3072 `PRAK` signature. The TBIE key is inside the modem. The AP's trusted app returns all-zero plaintext. | [C: GG-MLC §3–4] |
| Modem DSP core | TOZ names CEVA XC4500 / X1643 class. For G3 Sparrow2 this is not verified (TOZ itself says "needs independent verification"). G2 Pigeon images have `X164`, `X450`, `X451` chunks. | [C: TOZ-DSP, GG-MLC §4] |
| Modem RF range | DJI 5.8 GHz band is 5725–5850 MHz; max channel bandwidth 40 MHz (O3 spec, used by TOZ as a proxy). | [C: TOZ-DSP] / G3 front-end edges [I] |
| Second radio | Unisoc Marlin3 Lite SC2355 Wi-Fi/BT/GNSS/FM combo over SDIO. 5 GHz to about 5825 MHz (ch 165), cal entries to about 5850. Firmware `/vendor/connectivity/firmware/wcnmodem.bin` (`MARLIN3_20A_W23.53.5_DEBUG`). | [C: TOZ-WIFI] |
| Host DSP | `ss_dsp_manager`, `/dev/dsp_core*`, signed firmware, wired to cameras. No RF link. | [C: TOZ-MA] |
| Services | `dji_sdrs_agent`, `dji_wlm`, `dji_amt`, `dji_gfsk_agent`, `dji_dsp`, `dji_glasses`, `dji_media_server` all running on the owner's unit. | [C: getprop] |

### 1.2 What the host CAN do with the video modem

| Capability | Detail | Tag |
|---|---|---|
| Boot and reset it | GPIO0 reset, `brload` uploads LK, `fastboot` flashes 12 partitions at every boot. | [C: GG-MLC §1, §6] |
| Tune it | `HdvtManager` in `libapp_util.so`: `SetFrequency`, `SetBand`, `SetBandwidth` (5/10/20/40/60 MHz), `hdvt_set_channel`. | [C: TOZ-MA] |
| Read power per frequency | `sdr signal strength report` (`%dth frequence %d signal strength %d`) → `modemSdrSignalStrengthCb`. Magnitude only, no phase. | [C: TOZ-MA, TOZ-IQ] |
| Switch antennas | `dji_wlm` has a GPIO `antenna_ctrl` parser and an `antenna_physical_switch_owner` (WLM or SDR) protocol. No `antenna_ctrl` section in the shipped `wlm_cfg.json`. | [C: TOZ-WIFI] |
| Send diagnostic requests | `modem_info.sh ver/cps`, `sdr_shell` (one text request per call) through `dji_mb_ctrl` → `/bulk/s2` (iface 4). No public example of an accepted `sdr_shell` command. | [C: TOZ-IQ] |
| Load an older signed image | No anti-rollback; a 2023 engineering `cp.img` was accepted. | [C: GG-MLC §4] |
| Skip partition signature checks | If `modem-pub_key` is not flashed in the session, LK accepts edited headers ("fail-open"). A retargeted load address made LK fault at the chosen address. Plaintext containers are still rejected. | [C: GG-MLC §4] |

### 1.3 What the host CANNOT do (per TOZ and ggurov)

| Blocked item | Evidence | Tag |
|---|---|---|
| Read raw RF I/Q | Host-visible channels: `/bulk/e3t_sys-s2_hs` (iface 9, encoded video), `/bulk/s2` (link/telemetry, 10–86 byte records), `/bulk/s2_da` (log), `/bulk/s2_remotefile`, `/bulk/s2_sdrdump` (event crash dump, off by default), WLM `liveview1` (iface 3, compressed video). No raw-sample channel. | [C: TOZ-MA, TOZ-IQ, GG-MLC §8] |
| Ask for a dump | `s2_sdrdump` is pull-only after a modem-side event. Zero bytes at idle with the channel enabled. | [C: GG-MLC §8, TOZ-MA] |
| Read modem memory or partitions | LK has no readback (`oem dump`, `get_staged` → unknown command). | [C: GG-MLC §5] |
| Run custom modem code | ROM verifies LK; TBIE key is modem-side; a plaintext container is rejected. | [C: GG-MLC §3–4] |
| Run custom host-DSP code | Signed, key not public, and not wired to RF anyway. | [C: TOZ-MA] |
| Use the Wi-Fi chip as a continuous SDR | Only RSSI/packets/survey from `iwnpi`; a hardware capture engine exists in `wcnmodem.bin` (64 KiB reservation, `REQ_WIFI_CAP` interrupt) but its signal source is unknown and it looks like a short MAC/debug snapshot (32 KiB ≈ 0.3–1.3 ms at 25 MS/s), not a stream. | [C: TOZ-WIFI] |

**Not yet probed (TOZ):** modem USB interfaces **0, 1, 2, 3, 5, 10** are unclaimed by the stock host.
Their function is defined only in encrypted modem firmware [C: TOZ-MA, TOZ-VAL].

### 1.4 TOZ experiments and conclusions

- Static analysis of stock packages 01.00.0900, 1300, 1400 (host readable), N3, RC 2, Integra.
  Strings and Thumb-2/AArch64 decoding. **No hardware run by TOZ** [C: TOZ-VAL].
- Tested the public IMaH keys against 132 G3/RC 2 modem images: no decryption [C: TOZ-F].
- Offline DSP work: Carson-rule bandwidth, packed 4+4-bit LUT discriminator error
  (max 533 Hz with 16-bit phase), x86 micro-benchmark (LUT ≈ 20x faster than `atan2f`)
  [C: TOZ-DSP].
- Wrote probe tools (`modem_usb_inventory.sh`, `usb_ep_read.c`, `probe_modem_usb.sh`,
  `iq_classify.py`). Not run on a device by TOZ [C: TOZ].
- **Conclusion (TOZ):** on G3 the I/Q route "should be treated as closed" unless a hardware
  measurement shows otherwise; remaining leads are the unclaimed USB interfaces, a forced
  `DSP_crash.bin`, and the RSSI response test [C: TOZ-MA, TOZ-VAL].
- Note: TOZ read the 01.00.1300 host. The 01.00.1600 host package is `UFIE`-encrypted
  [C: TOZ-F], so the owner's live unit is the only readable copy of 1600 host files [I].

### 1.5 What Visor's public coverage says

| Topic | Statement | Tag |
|---|---|---|
| Works with own antennas | "reprogrammed that radio to tune into a standard 5.8 GHz analog FPV signal and decode it, working through the antennas already built into the headset" (journalist wording). | [C: DC1] |
| Antenna selection | "demonstrated automatic antenna selection while receiving an analog signal". | [C: OSCAR] |
| Band scan | Menu option "Analogue" starts a band scan; on-screen "Powered by Visor Mod (Experimental Beta)". | [C: DC1] |
| Status | Analog VRX "Demonstrated", price TBC, not released as of 2026-12-01. | [C: OSCAR, DC1] |
| Firmware | Only Goggles 3 v01.00.1600; the installer checks it. | [C: OSCAR, DC1] |
| Install | Visor account + Companion app (Windows / macOS) + DJI Assistant 2 USB drivers + pairing code; per-goggles token; install needs Visor approval. No root/ADB step is mentioned to users. | [C: DC1, DC2, VISOR] |
| Latency, frame rate, resolution | Not measured by anyone. One pilot calls it "flyable" (second-hand). | [C: OSCAR, DC1] |
| Chip / IQ / demod location | Not stated anywhere. | [C: all] |
| Closed source | Paid, per-plugin licence tied to one pair of goggles; source not published. | [C: DC1, DC2] |
| Other Visor plugins | Sim Display (1080p up to 100 fps, Visor bench 5.0 ms median added delay); Native Video Output (~60 Mbps). | [C: DC2] (vendor figures) |
| ORCAS claims (root, no diversity, bootloader weaknesses) | Unsourced speculation; the antenna claim contradicts OSCAR. | [C: ORCAS] / weight: low |

**What the demo implies [I]:**

- The Sparrow2 front end passes a ~20 MHz analog FM carrier at least on some channels. This
  is new information. TOZ never had it.
- "Automatic antenna selection" and "band scan" fit a design where the **modem** keeps its
  normal RF control (AGC, antenna switch, power-per-frequency scan). The scan can be done with
  the stock RSSI path from Section 1.2.
- The Companion + DJI Assistant + USB flow matches the known DUML "engpc" root route on retail
  units [C: GG-ROOT]. So Visor most likely runs as root on the AP [I].
- Visor already pushes 1080p/100 fps into the goggles display with ~5 ms for Sim Display
  [C: DC2]. So they own a low-latency display path. This is the part TOZ called the "key
  unmeasured integration question" [C: TOZ-F].
- Something on the modem side must give them FM-demodulable data. Options in Section 2.

---

## 2. Architecture options

### Background: analog FM video numbers

| Quantity | Value | Tag |
|---|---|---|
| Modulation | FM of composite video (CVBS, NTSC or PAL), usually plus 6.0/6.5 MHz audio subcarrier | [C: TOZ-DSP] |
| Occupied bandwidth | Carson: 2·(Δf + f_m) ≈ 2·(4 + 6.5) ≈ 21 MHz; real VTXs commonly 18–27 MHz; channel spacing ~37 MHz (Raceband) | [C: TOZ-DSP] |
| Complex sample rate for capture | ≥ occupied BW. 20 MS/s works with small loss (HackRF users), **24–27 MS/s** with margin. 40 MS/s is more than needed. | [C: TOZ-DSP; fpv-drone-analog-rs as cited there] |
| Post-demod video rate | Luma to ~4.2 MHz (NTSC) / 5 MHz (PAL). Resample to **13.5 MS/s** (ITU-R BT.601) or ~10 MS/s minimum. | [C: TOZ-DSP] / minimum [I] |
| Line / field timing | NTSC 63.56 µs lines, 525 lines, 59.94 fields/s. PAL 64 µs, 625 lines, 50 fields/s. Hsync 4.7 µs, vsync serrations. | [I: standard values] |
| Channels inside DJI 5725–5850 MHz | A8 5725, R3 5732, F1 5740, F2 5760, R4 5769, F4 5800, R5 5806, R6 5843 (edge). R7 5880, R8 5917 and most of bands E/A above 5850 likely blocked by the preselector. | [C: TOZ-DSP] / filter edges [I] |
| Data rates (25 MS/s) | 4+4 bit: 25 MB/s; 8+8: 50 MB/s; 16+16: 100 MB/s | [C: TOZ-WIFI arithmetic] |

**Processing chain:** channel filter + decimate → FM discriminator (`arg(x[n]·conj(x[n-1]))`)
→ de-emphasis → lowpass + resample to 13.5 MS/s → sync-tip clamp and AGC → H-sync PLL and
V-sync detector → line-to-frame write (deinterlace or field-double) → optional colour decode
(NTSC/PAL chroma at 3.58/4.43 MHz) → scale to the 1920x1080 panel → present at 50/60 Hz
(panel up to 100 Hz). Weak-signal work: click (spike) suppression, sync flywheel, noise
blanking [I; TOZ-DSP lists click suppression as a candidate].

**Compute cost on the AP (4x Cortex-A55) [I, estimate, not measured]:**

| Stage at 25 MS/s complex input | Ops/sample | Rate |
|---|---|---|
| Channel FIR (16–24 taps, int16, complex) + decimate | 30–50 | 0.8–1.3 G ops/s |
| Discriminator (conj product + polynomial `atan2`, NEON) | 10–15 | 0.25–0.4 G ops/s |
| Video LPF + resample to 13.5 MS/s | 10–20 (at 13.5 MS/s) | 0.15–0.3 G ops/s |
| Sync, clamp, line write | small | < 0.1 G ops/s |
| Scale/convert to display format | per output pixel | 0.1–0.3 G ops/s (or a hardware scaler, if reachable) |
| **Total** | | **~1.5–2.5 G ops/s** |

A Cortex-A55 core with 128-bit NEON gives roughly 2–4 G useful int16 ops/s at typical
mobile clocks (exact E3T clock not known). So the job needs about 1 to 2 of the 4 cores,
while `dji_glasses`, `dji_media_server` and other services also run. Feasible, but tight;
heat and battery cost are real. Memory traffic (~50–100 MB/s in) is fine. RAM (~450 MB) is
enough for ring buffers of a few MB [I]. Moving 50 MB/s over the modem's SuperSpeed link is
fine; over a High-Speed (480 Mb/s) path only 4+4 bit would fit [C: TOZ-IQ budget].

**Compute cost on the modem DSP [I]:** a vector DSP built for 40–60 MHz OFDM (FFT, channel
estimation, LDPC support) does far more work per sample than an FM discriminator. FM demod +
decimation is a small load for it. Output after demod is real video at 13.5 MS/s × 8 bit =
13.5 MB/s, or line-packed frames (720×480×2 B × 30 = ~21 MB/s). This fits easily through the
existing `/bulk/e3t_sys-s2_hs` or `liveview1` class of USB channels.

### Option (a): modem DSP demodulates, sends video or demod samples to the AP

| | |
|---|---|
| How | Custom code on the Sparrow2 DSP/CP: hold RX on one channel (no TX, no TDD gaps), 40 MHz mode, AGC on, antenna selection kept, FM demod + decimation, send demod baseband or ready lines over a USB channel. AP does sync, frame build and display. |
| Proven | Nothing public. TOZ shows that this is the natural location ("the modem's PHY-to-DSP receive path is the candidate") [C: TOZ-F]. |
| TOZ says blocked | Yes, hard blocker: signed `TBIE` + `PRAK`, modem-side key, ROM-verified LK, no plaintext loading [C: TOZ-F, TOZ-MA, GG-MLC]. |
| Visor demo implies | Strong match: "reprogrammed that radio", antenna selection kept, low data rate to AP [C: DC1, OSCAR]. Most likely option **if** Visor has modem code execution [I]. |
| Needs | Modem code execution; DSP ISA + toolchain (CEVA tools are commercial); RF/PHY register map (tuning, AGC freeze, filters, TX disable); a host-side protocol. |

### Option (b): modem streams raw I/Q, AP demodulates

| | |
|---|---|
| How | A modem mode that exports ADC/DFE samples (for example a factory calibration/AMT capture, a debug interface on an unclaimed USB interface, or a patched CP). AP does everything else on NEON. |
| Proven | Nothing on DJI modems. TOZ's static search found no producer string or stock command [C: TOZ-MA]. AMT (`dji_amt` service, CP state "AMT", `amt.bin`) exists [C: getprop, TOZ-IQ, TOZ-F]. |
| TOZ says blocked | "No continuous raw RF I/Q export", host channels are logs/dump/encoded video. Unclaimed interfaces 0/1/2/3/5/10 are the one unprobed lead (TOZ: low probability) [C: TOZ-MA]. |
| Visor demo implies | Possible, but less likely. A 25–50 MB/s stream and a full NEON demod are heavy for an "experimental beta" that already runs on the same CPU as the DJI UI [I]. |
| Needs | The sample mode, its format and rate, continuous RX (no TDD gaps), then the open AP demod. |

### Option (c): other

| Sub-option | Verdict |
|---|---|
| (c1) Hybrid: modem gives filtered/decimated I/Q (e.g. 13.5–20 MS/s, 8+8) or discriminator output; AP does the rest | Same blocker as (a). Good design if code execution is found [I]. |
| (c2) Reuse the stock OFDM receiver output | Not usable. After sync/CP removal/FFT the continuous time waveform is gone [C: TOZ-DSP]. |
| (c3) RSSI-only "AM" picture | Power-per-frequency reports are slow scalar values. No video [C: TOZ-MA] / [I]. |
| (c4) Unisoc SC2355 Wi-Fi capture engine | 5745–5825 MHz only, 32–64 KiB snapshots, source unknown, OFDM-tuned filters. At best a test probe, not a VRX [C: TOZ-WIFI] / [I]. |
| (c5) Older signed DJI image with a debug feature | No anti-rollback [C: GG-MLC]. If an older or engineering-build modem image has a capture or memory-peek command, it could be loaded without breaking signatures. Not known to exist [I]. |
| (c6) LK "fail-open" + load-address retarget as an exploit | LK loaded a signed chunk to a host-chosen address and faulted [C: GG-MLC §4]. This is a memory-write primitive with **encrypted** data. Turning it into code execution needs known plaintext or a lucky overwrite. Research-grade, unproven [I]. |
| (c7) External receiver | Works, but is not "own radio". See `ANALOG_FEASIBILITY.md`. |

---

## 3. Work breakdown for an open-source implementation

Effort = person-months for one skilled hobby developer [I, rough].

| # | Work package | Content | Knowledge gaps | Access needed | Difficulty | Effort |
|---|---|---|---|---|---|---|
| W0 | Access and safety base | RAM-only runtime on AP via public DUML root (ggurov / toolya); recovery runbook; no `/vendor` writes. | 1600-specific details. | AP root, runtime only. | Low (exists) | 0.5 |
| W1 | Front-end response test | Analog VTX on R5 5806 / F4 5800 with air unit off; watch stock RSSI/channel scan. Repeat at band edges and 5880. Proves the front end passes analog and maps usable channels. | Preselector edges; does stock scan work with no air unit. | Stock UI only (read logs). | Low | 0.25 |
| W2 | **Sample/demod source (the crux)** | (i) Map unclaimed USB interfaces 0/1/2/3/5/10. (ii) Study AMT mode and `sdr_shell` command set. (iii) Force and inspect a `DSP_crash.bin` (would give decrypted modem RAM → plaintext firmware). (iv) If plaintext is obtained: reverse CP/DSP code, find PHY/DFE capture, RX hold, TX disable. (v) Look for a code-exec bug (LK fail-open, modem command parsers over DUML). (vi) Possibly hardware: UART/JTAG/SWD on the modem, fault injection on ROM verify. | Everything inside Sparrow2: ISA, memory map, PHY registers, IPC protocol. No public docs, no public plaintext. | AP root **plus** modem-side access. Writes to the modem = high risk (AP panic seen) [C: GG-MLC]. | **Very high** | 6–24+, may fail |
| W3 | Modem-side demod (if option a/c1) | Write FM demod/decimate for the DSP, RX-only state, antenna diversity, packetize to a USB channel. | DSP toolchain (CEVA SDK is commercial), DSP ISA, real-time constraints. | Modem code exec. | Very high | 4–8 |
| W4 | AP demod + CVBS decoder | NEON C or Rust: filter, discriminator, sync PLL, frame builder, PAL/NTSC, B&W first, colour later, weak-signal handling. Validate offline on public HackRF captures (Zenodo analog-FPV dataset). | None big; well-known DSP. Benchmark on A55. | AP root, `/tmp` exec. | Medium | 2–3 |
| W5 | Low-latency display | Present raw YUV/RGB frames on a plane (own `/dev/dji_display` client, or overlay hook, or reverse Visor-like path) at 50/60 Hz, frame-rate matched, no re-encode. | `/dev/dji_display` ioctls; coexistence with `dji_glasses`. | AP root, maybe stop/start DJI services. | Medium–high | 1.5–3 |
| W6 | Control + UX | Band/channel scan with stock RSSI, channel select, antenna choice, switch back to digital, OSD for RSSI. | `HdvtManager`/WLM call protocol; antenna owner protocol. | AP root; sends commands to modem (stock API). | Medium | 1–2 |
| W7 | Test and measure | Latency (240 fps phone, LED clock), dropouts, range vs a reference analog VRX, thermal, battery. | — | Device + VTX. | Low–medium | 1 |
| W8 | Packaging and legal | Installer that keeps nothing permanent, ships no DJI files/keys, clean-room notes, licence. | Legal review. | — | Low–medium | 0.5–1 |

**Without W2, W3–W6 have no input.** W4 and W5 can start now (offline captures, display
reverse engineering), and they are also useful for the external-receiver route.

**Hardware and tools:**

- Spare Goggles 3 for risky modem work (separate from the owner's unit) [I].
- Analog VTX + camera at 25 mW, attenuators/dummy load for bench work.
- A reference SDR (HackRF One, PlutoSDR or bladeRF) to record the same signal and compare.
- USB-C cable, Linux or macOS host, Android NDK (aarch64 static builds), Ghidra/IDA (Thumb-2,
  AArch64). No public Ghidra module for CEVA DSPs is known [I].
- UART adapter, logic analyzer; for hardware attacks: JTAG/SWD probe, fault-injection rig
  (e.g. ChipWhisperer class), hot-air rework.
- 240 fps camera for latency; optional spectrum analyzer.

---

## 4. Read-only checks on the live goggles

Run from the Mac as `adb shell '<command>'` on an already authorized root ADB session. Save
output to the Mac. **Remove serial numbers and any device-unique keys before you share
output.** Nothing below writes to flash, changes services, or sends data to the modem.

### 4.1 Identity and processes

```sh
getprop ro.dji.build.version; getprop ro.build.version.incremental; uname -a; id -Z
ps -A -o PID,PPID,USER,NAME,ARGS | grep -iE 'sdrs|wlm|amt|gfsk|dsp|glasses|media|network|bulk'
for p in dji_sdrs_agent dji_wlm dji_amt dji_gfsk_agent dji_glasses; do
  pid=$(pidof $p); echo "== $p $pid"; cat /proc/$pid/cmdline | tr '\0' ' '; echo
  ls -l /proc/$pid/fd 2>/dev/null | grep -vE 'pipe|anon_inode|null'
  grep -oE '/[^ ]+\.so' /proc/$pid/maps | sort -u
done
```

Answers: which daemon owns which `/dev/bus/usb/*` file, socket and device node; which libs
hold the modem protocol on 1600.

### 4.2 Modem USB topology (sysfs only, no endpoint is opened)

```sh
for d in /sys/bus/usb/devices/*; do
  [ -f $d/idVendor ] || continue
  echo "== $d $(cat $d/idVendor):$(cat $d/idProduct) speed=$(cat $d/speed) ifs=$(cat $d/bNumInterfaces 2>/dev/null)"
done
for i in /sys/bus/usb/devices/*:*; do
  [ -f $i/bInterfaceNumber ] || continue
  echo "-- $i if=$(cat $i/bInterfaceNumber) cls=$(cat $i/bInterfaceClass)/$(cat $i/bInterfaceSubClass)/$(cat $i/bInterfaceProtocol) drv=$(basename $(readlink $i/driver) 2>/dev/null)"
  for e in $i/ep_*; do [ -d $e ] && echo "   $(basename $e) $(cat $e/type) $(cat $e/direction) mps=$(cat $e/wMaxPacketSize) intv=$(cat $e/interval)"; done
done
ls -l /proc/*/fd 2>/dev/null | grep '/dev/bus/usb'
cat /sys/kernel/debug/usb/devices 2>/dev/null | head -200
```

Answers: on 1600, are interfaces 0/1/2/3/5/10 still unclaimed; their endpoint types (bulk IN
with large max packet = candidate data path; interrupt-only = control); link speed of
`2ca3:1020`.

### 4.3 Device nodes, drivers, debugfs (listing only)

```sh
ls -l /dev | grep -iE 'dmi|icc|wl_|wlm|modem|sdiag|dsp|bulk|gpio|sprd|wcn|mdbg|slog|ttyS'
cat /proc/modules; ls /vendor/lib/modules /system/lib/modules 2>/dev/null
cat /proc/devices
mount | grep -E 'debugfs|tracefs'
ls /sys/kernel/debug 2>/dev/null
cat /sys/kernel/debug/gpio 2>/dev/null          # antenna/RF switch lines, read-only
ls /sys/class/gpio
```

### 4.4 Modem firmware files and active profile

```sh
ls -lR /vendor/modem_firmware/sparrow2/ | head -200
cd /vendor/modem_firmware/sparrow2 && sha256sum *.img *.bin 2>/dev/null
for d in */; do echo "$d $(sha256sum $d/cp.img 2>/dev/null | cut -c1-16)"; done
for f in *.img ipc.bin amt.bin; do echo "$f: $(head -c 16 $f | xxd -p)"; done
ls -l /cali/sdr /cali/sdr/nvram 2>/dev/null      # list only; calibration is unit-unique, do not share contents
ls -l /vendor/connectivity/firmware/
```

Answers: which personality is active (top-level hash = which profile), whether 1600 added a
new profile or file, size changes vs 01.00.1300.

### 4.5 Configuration and binaries to copy to the Mac (read on device, analyse offline)

```sh
for f in /system/etc/dji.json /system/etc/dji_bb_dls.json /system/etc/s2_fastboot.json \
         /system/etc/wlm_cfg.json /system/etc/wms.json /system/etc/dji_media_service.json; do
  [ -r $f ] && echo "$f $(sha256sum $f | cut -c1-16)"; done
ls -l /system/bin | grep -iE 'sdr|modem|amt|mb_ctrl|brload|fastboot|iwnpi|mdbg|test_rf|disp'
```

Then on the Mac: `adb pull` those files plus `dji_sdrs_agent`, `dji_wlm`, `dji_amt`,
`dji_mb_ctrl`, `sdr_shell`, `modem_info.sh`, `test_rf.sh`, `libapp_util.so`, `libwlm.so`,
`libduml_*.so`. Diff against 01.00.1300 and search strings for `analog`, `fm`, `cvbs`, `iq`,
`capture`, `amt`, `shell`, `peek`, `poke`, `md `, `mw `, `dump`. The 1600 host is encrypted
in public packages [C: TOZ-F], so this is new data [I].

### 4.6 Logs (read only)

```sh
ls /blackbox/ | tail; ls /blackbox/flight*/sdrs/ 2>/dev/null | tail -20
f=$(ls -t /blackbox/flight*/sdrs/SDRUART-* 2>/dev/null | head -1); head -100 "$f"
grep -aiE 'amt|shell|cmd|help|capture|iq|dump|antenna|ant_|agc|bandwidth|freq' "$f" | head -100
dmesg | grep -iE 'sdr|sparrow|s2|modem|wcn|sprd|usb 2-|usb 1-' | tail -80
logcat -d 2>/dev/null | grep -iE 'hdvt|signal strength|sdr|antenna|channel' | tail -100
```

The SDRUART log is the modem's own console [C: GG-MLC §3]. It can show the modem's command
names, boot messages and antenna/AGC behaviour.

### 4.7 Passive RF test (stock UI only)

With the air unit **off**, power a 25 mW analog VTX on 5806 MHz (R5) at 1–2 m. Use only the
stock goggles menu (channel/scan screen). Read the signal-strength value in the UI and in
`logcat`/SDRUART (4.6). Turn the VTX off and on. Repeat at 5740, 5843 and 5880 MHz.
Answers W1: does the front end see analog energy, and where are the band edges.

### 4.8 Not allowed in this phase (writes to device or radio)

| Action | Why |
|---|---|
| `modem_info.sh`, `sdr_shell`, `dji_mb_ctrl`, any DUML/`hdvt_*` command from the shell | Sends commands to the modem. |
| Opening or reading the unclaimed USB endpoints (TOZ `usb_ep_read` / `probe_modem_usb.sh`) | Claims interfaces on a live modem; may disturb `dji_sdrs_agent`. |
| `stop`/`start dji_sdrs_agent`, GPIO0 reset, `brload`, `fastboot` | Resets or flashes the modem; AP panic was seen [C: GG-MLC]. |
| Editing `dji.json` / enabling `s2_sdrdump`, forcing a crash dump | Writes `/system` or `/vendor`, changes modem behaviour. |
| Profile (personality) switch | Remounts `/vendor` rw and copies images [C: GG-MLC §7]. |
| `iwnpi` set/tx commands, `mdbg` writes, writing Wi-Fi debugfs | Can transmit or change the Wi-Fi chip. |
| `setenforce`, `/dev/mem` writes, `cmpu_*`, `burn_otp_*`, `amt_test_cmd` | Trust-state or one-time changes. Never. |

---

## 5. Legal and regulatory note (not legal advice)

- **Receiving** 5.8 GHz analog FPV is generally allowed in most countries (US, EU, Brazil):
  it is a receive-only use of an unlicensed/amateur band [I]. Using an analog **transmitter**
  has its own rules (power limits; in some countries an amateur licence above low power). This
  project does not change any transmit setting.
- **Risk: the modem also transmits.** Any modem-side change must keep TX off or stock while in
  analog mode. A bug that makes the goggles transmit out of spec would break the radio's
  certification (FCC Part 15, EU RED, ANATEL) [I]. An open project should test TX behaviour
  with a spectrum analyzer before release [I].
- **Firmware modification:** voids warranty (Visor's own terms say so [C: DC2]). DMCA §1201
  (US) and EU software-directive interoperability rules are relevant to bypassing encryption;
  publish only own code; never redistribute DJI firmware, decrypted images or keys [I].
- **Do not copy Visor's code.** Reverse engineering a paid, licence-bound plugin creates
  provenance problems for an open-source project. Use clean-room methods [I].

---

## 6. Verdict

- **Is it feasible for a hobby open-source team today? No, not with the public knowledge
  available.** [I]
- **Biggest blocker:** getting pre-demod data out of, or own code into, the Sparrow2 modem.
  The modem is signed (RSA-3072), encrypted with a modem-side key, write-only from the AP, and
  has no documented sample export [C: GG-MLC, TOZ-MA].
- **Why it is not hopeless:** Visor's demo, if genuine, proves that the hardware can do it and
  that the barrier was crossed once [C: OSCAR, DC1] / [I]. Concrete leads exist: unclaimed
  USB interfaces, AMT mode, a forced `DSP_crash.bin` (plaintext modem RAM), no anti-rollback,
  and the LK fail-open load-address primitive [C: TOZ-MA, GG-MLC].
- **If a primitive is found and published:** the open part (AP demod, CVBS decode, display,
  UI) is about 4–8 person-months for a skilled hobby developer, and the latency could be close
  to analog goggles if the display path avoids re-encoding [I].
- **Suggested order:** (1) read-only checks of Section 4 and the passive RF test; (2) build the
  AP demod and display parts offline on public HackRF captures (also useful for an external
  receiver); (3) only then, on a spare unit, the modem research of W2.

## Update 2026-12-04 (desk research, after the radio shell test)

- Visor Analog VRX: "Demonstrated", experimental beta, not on sale, no price, no measured latency (Oscar Liang,
  Drone Camps, Orcasfly, 1–3 Dec 2026). Demo by pilot PizzaDaddy FPV: whoop at a desk, "Analogue" mode, band scan,
  automatic antenna selection. No technical detail of the radio path is public. No source code.
- **Visor supports only DJI firmware v01.00.1600, the same as our unit.** So whatever Visor does works on this exact
  firmware. On this firmware the modem text shell (`0x09/0x55` op `0x18`) is rejected (`autotest cmd 0x18 isn't in
  list`, FINDINGS §9). **Inferred: Visor does not use the text shell.** The method is somewhere else: other DUML
  commands to the modem, a different modem profile from `/vendor/modem_firmware/sparrow2/`, or a direct USB
  interface (if1/if2/if5/if10 are unused by DJI code).
- Visor install: a Companion app over USB + DJI Assistant 2. No teardown.
Sources: oscarliang.com/dji-goggles-3-visor-analog-hack/, dronecamps.com/news/dji-goggles-3-visor-analog-hack,
dronecamps.com/news/visor-dji-goggles-3-osd-hack-guide, orcasfly.com/2026/12/03/dji-goggles-3-analog-mod-sdr-firmware-security/
