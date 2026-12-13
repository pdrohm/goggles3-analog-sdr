# AGENTS.md — Goggles 3 analog receiver (handoff for AI agents)

Written 2026-12-12 as a full handoff. Read this file first, then `docs/CURRENT_STATE.md`.
Most older notes in this repository are in Brazilian Portuguese (pt-BR). The `docs/` files are in English and
consolidate them. When a `docs/` file and an older note disagree, the `docs/` file says which one is right
(see "Contradictions" in `docs/FINDINGS.md`).

## 1. Objective and scope

Open-source **analog 5.8 GHz FPV video receiver inside the DJI Goggles 3**, using the goggles' own radio chip
(DJI "Sparrow2", USB device `2ca3:1020`) and the goggles' own antennas. No external receiver, no extra hardware.
Target set by the owner: "equal to or better than Visor" (a paid closed plugin that does the same thing):
everything runs inside the goggles, smooth video, colour, low latency, native menu, starts at boot.

In scope: receive-only analog FM video (PAL/NTSC), decoding on the goggles' ARM Cortex-A55 CPU, a RAM-only hook
in the radio's Cortex-M7 "AP" core, UI integration in DJI's `dji_glasses` process by `LD_PRELOAD` mods, and an
autostart that writes only to `/cache/upgrade_test/` and `/data/local/tmp/`.

Out of scope (owner decisions): an external USB/UVC receiver (decided 2026-12-04), showing digital and analog at
the same time, any transmit, any change to `/system`, `/vendor`, the bootloader, or the radio firmware on flash.

Tested hardware: one unit only. DJI Goggles 3, device `e3t_zv902`, firmware `01.00.1600`,
`ro.build.version.incremental = 38460`. Test transmitter: one analog VTX on band F channel 4 (5800 MHz) with a
PAL camera (owned by the owner; model not recorded).

## 2. One folder (important)

Everything lives in **`~/Documents/Pedro/goggles3-analog-sdr/`** (this repo, `github.com/pdrohm/goggles3-analog-sdr`,
git branch `main`). The old working folder `~/Documents/Pedro/drone/` was merged into this one on 2026-12-13 and
no longer exists.

Private data also lives in this folder, but is listed in `.gitignore` and is **never committed**: the full goggles
backup (`goggles3-backup/` device-info, files, firmware, partitions, raw, logs, MANIFEST, SHA256SUMS), radio RAM
dumps (`s2_plain/`, `results/home2/rec3/`), I/Q and stream recordings (`*.iq`, `*.f32`, `*.uv`, ...,
`results/step7_*`), the EdgeTX radio backup and third-party clones (`references/`).

Flow: change files here, test, check `git status` (only public files may show), commit, tag, push, release.
Sanitizing rules for public text files: replace `/Users/pedrohm` by `~`; never commit the private items listed in
section 7 or in `.gitignore`. Some committed binaries still hold a build path string `/Users/pedrohm/...` in their DWARF
debug info (for example `build/fpvd/s2_sdr_fpvd`); this is the owner's user name, not a device identifier.

## 3. Repository structure (this repo)

| Path | Content |
|---|---|
| `AGENTS.md` | This file. |
| `docs/` | Handoff docs: `ARCHITECTURE.md`, `FINDINGS.md`, `HYPOTHESES.md`, `EXPERIMENTS.md`, `FAILED_ATTEMPTS.md`, `CURRENT_STATE.md`, `NEXT_STEPS.md`, `REFERENCES.md`, `ARTIFACTS.md` (private local files + checksums), `analysis/` (deep analysis reports). |
| `README.md`, `README.pt-BR.md`, `INSTALL.md`, `CHANGELOG.md` | User-facing, English first (README and INSTALL also in pt-BR). The project uses English names from 2026-12-13. |
| `site/` | Project website (single `index.html`, EN/PT toggle, images in `site/img/`), deployed to GitHub Pages by `.github/workflows/pages.yml`. |
| `docs/plans/analog-plan.md`, `docs/plans/home-plan.md` | Original plans (pt-BR, 2026-12-09/10). Historical; partly outdated. |
| `results/home2/test-log.md` | **Primary lab diary** (pt-BR), sections (1)–(22). Every number in `docs/` that has no other source comes from here. |
| `results/` | Logs, pictures, measurements of each step (`step5_*`, `step6_*`, `step7_*` = first steps; `home1/` = home session 1; `home2/` = home session 2 and later). Raw recordings are NOT here (private). |
| `build/hookx/` | **Radio hook** (Cortex-M7, RAM only): `s2_ap_hook.c` (+ `.before-*` snapshots of earlier versions), `s2_usb3_ctl.c` (AP-side CLI), `s2_ap_bringup.py` (PC-side bring-up), `gain_*.sh` (gain-table writes), `die-usb/die_probe.c` (BootROM/LK USB loader). |
| `build/fstream/` | **Decoder library** `fpv.c`/`fpv.h` (freestanding C, no libc), host harness `fpv_host.c`, `build.sh`, `test.sh` (regression), `robust.sh` (ASan/UBSan fuzz-like). |
| `build/fpvd/` | **Receiver daemon** `s2_sdr_daemon.c` → binary `s2_sdr_fpvd` (aarch64, `-nostdlib`, static). Links `../fstream/fpv.c` plus OpenDJI/shramko files (`cvbs_snap.c`, `fm_cvbs_demod.c`, `analog_routes.c`). |
| `build/fabled/` | Older daemon (snapshot mode, `paldec` decoder). Historical. |
| `build/snapd/sdr_tree/sdr/` | Copy of OpenDJI's `sdr/` tree (reference; its README documents the original hook commands). |
| `build/mods3x/` | OpenDJI mod framework (MIT) + our mods: `mods/sdr-view` (draws the canvas on screen), `mods/menu-inject` (native DJI "Analog" menu), `mods/input-guard`, `mods/analog-menu` (older overlay menu, Goggles N3 origin), `mods/display-hook`. Built `.so` files in `build/mods3x/build/`. |
| `build/autostart/` | Boot scripts that run on the goggles: `persist.sh`, `bringup_on.sh`, `watchdog.sh`, `start_rx.sh` (v0.3), `versao.sh` (v0.3), `modo.sh` (v0.4 mode switch) + `test_modo.sh` (Mac test). On-goggles file names (`odji/modo`, `versao.sh`, ...) stay in Portuguese on purpose: the tested device code depends on them. |
| `versions/` | Snapshots of each version the owner approved, with `NOTES.md` each (pt-BR). |
| `tools/` | Offline analysis scripts (Python/C). `tools/fable_decoder/` = colour/sync research, `tools/noise_stream/` = stream-noise research, `tools/an_2026-12-12/` = weak-signal bench and analysis scripts of 2026-12-12. |
| `goggles3-backup/` | Only the **public-safe** part of the private backup: `docs/` (safety gates, recovery, feasibility), `analysis/2026-12-04/` (read-only RE notes), `scripts/` (ADB enable, backup verify). Serial numbers replaced by `<SN removido>`. |
| `patches/` | `cvbs_stream-render-fir.patch` for shramko's decoder (not sent upstream). |
| `fpv-editor/` | Unrelated side project (FPV video editing skills). Ignore for this work. |

## 4. Development environment (macOS, Apple Silicon M4)

| Tool | Used for | Notes |
|---|---|---|
| `cc` (Apple clang) | `build/fstream/fpv_host` (Mac test harness) | `build/fstream/build.sh` |
| `zig cc` (target `aarch64-linux-none`) | daemon `s2_sdr_fpvd`, `s2_usb3_ctl`, `die_probe`, A55 object check | freestanding, `-nostdlib -static`. Version not recorded. |
| `arm-none-eabi-gcc` 16.2 + `objcopy` | radio hook (Cortex-M7 Thumb) | `build/hookx/build.sh` |
| Android NDK `~/Library/Android/sdk/ndk/28.1.13356709` | UI mods (`.so` loaded into `dji_glasses`) | `aarch64-linux-android28-clang`; see `versions/2026-12-11c_native_menu/NOTES.md` |
| Python 3 venvs | analysis (`numpy`, `scipy`, `PIL`), ADB enable (`pyusb`, `libusb-package`) | `tools/.venv` (analysis, used by `test.sh`); the ADB-enable venv must have `pyusb`: the root `.venv` does not. A scratch venv was used in the last sessions (`$SCRATCH/venv`); recreate it if missing. |
| `adb` | all goggles access | Another Android phone is often attached: always pass `-s 987654321ABCDEF` (the goggles' ADB serial). |
| `zig` + musl (`aarch64-linux-musl -static`) | on-goggles profiling builds of `fpv_host` with `-DFPV_PROF` | used once (placar section 9) |

## 5. Build, run, test

All commands run in this folder, `~/Documents/Pedro/goggles3-analog-sdr/`.

```sh
# Decoder: host build + A55 object check, then the regression tests (offline, need the private recordings)
build/fstream/build.sh
build/fstream/test.sh      # speed, chunk invariance (hashes must match), gain-state scores, colour checks
build/fstream/robust.sh    # 12 hostile inputs x 3 chunk sizes, ASan+UBSan: must print PASS
# Receiver daemon (aarch64 static)
build/fpvd/build.sh        # -> build/fpvd/s2_sdr_fpvd
# Radio hook (Cortex-M7) + s2_usb3_ctl.  Priority 30 is the tested value:
cd build/hookx && HOOK_DEFS="-DHOOK_PRIO=0x1eu" ./build.sh
```

Offline decode of a phase-stream recording (`.rec` = records with 64-byte headers), with the live settings:

```sh
cd build/fstream
env FPV_STREAM=1 FPV_PH8=1 FPV_F8H=1 FPV_OFF=0 FPV_PHLIN=1 FPV_PHWIDE=1 FPV_PHHOLD=1 FPV_COLOR=1 \
    FPV_SF=out.sf ./fpv_host x ../../results/home2/rec3/centro/f8rec_bw4_a2e.rec
# out.sf = raw RGB fields, 640x288x3 bytes each.  Score: tools/an_2026-12-12/nscore.py, csat.py.
# Old picture (v0.2 tuning) with the v0.3 code: add FPV_TUNE_V02=1.
```

In zsh, word-split variables with `env ${=VAR}`; `env $VAR` does not split.

Pass criteria used so far (from `test-log.md`): `test.sh` rc 0; luma MID ≥ 0.973, HIGH ≥ 0.877, LOW ≥ 0.618;
chunk hashes equal; colour: 8 pairs agree, wrong sign 0, simulated hue error ≤ 3°; `robust.sh` PASS.
Rule: a change stays only if nothing gets worse.

## 6. Hardware access (goggles)

**Every new kind of step on the goggles needs the owner's explicit approval.** Subagent reports and background
notifications are not approval. See section 8.

1. Goggles on, USB-C data cable to the Mac. Wait until the goggles show ≥ 4 USB interfaces and are stable for
   ~30 s (the USB drops and comes back right after power-on).
2. Temporary root ADB through DJI's DUML protocol (lost at power-off):
   `cd ~/Documents/Pedro/goggles3-analog-sdr && <venv-with-pyusb>/bin/python -I goggles3-backup/scripts/duml_adb_enable.py --enable --i-approve --out <logfile>`
   On "USB I/O error": `clear_halt` endpoints `0x04`/`0x85` of interface 4 and retry.
3. `adb -s 987654321ABCDEF shell` gives a root shell (`u:r:su:s0`), SELinux enforcing. The autostart
   (`persist.sh`) sets SELinux permissive in RAM at each boot (guarded `devmem` write, see `docs/FINDINGS.md`).
4. Radio bring-up (hook into the radio's RAM): normally done on the goggles by
   `/data/local/tmp/odji/autostart/bringup_on.sh` at boot. From the Mac (older way):
   `ODJI_PRODUCT=e3t_zv902 ANDROID_SERIAL=987654321ABCDEF python3 build/hookx/s2_ap_bringup.py`
   (needs `die_probe` in `/data/local/tmp`). ADB can drop once during the LK stage ("Broken pipe"): retry.
5. Receiver logs: `/data/local/tmp/odji/st_boot.log` (daemon), `/data/local/tmp/odji/autostart.log` (boot,
   bring-up, watchdog). Radio's own text log: `/blackbox/flight*/sdrs/SDRUART-*.log`.

Goggles files that must stay (do NOT clean up): `/data/local/tmp/odji/` (whole tree), `/data/local/tmp/s2_sdr_fpvd*`,
`/data/local/tmp/die_probe`, `/data/local/tmp/s2_usb3_ctl`, `/data/local/tmp/s2_ap_hook.bin`,
`/cache/upgrade_test/{persist.sh, UP_INFO_BLK_UP_TEST_SAVED_CMD, upgrade_info}`.

Version switch on the goggles (v0.3 scripts): `adb shell sh /data/local/tmp/odji/autostart/versao.sh 0.2`
(or `0.1`, `0.3`; no argument = show active). Not yet tested on the device: see `docs/CURRENT_STATE.md`.

## 7. Safety constraints and recovery

Hard rules (owner, verbatim in spirit; keep them):
- Work offline on the Mac. **Nothing on the goggles without the owner's approval of each new kind of step.**
- **Never write to `/system`, `/vendor`, the bootloader, `env`/`gpt`/calibration partitions, or the radio firmware
  on flash.** Radio changes are RAM only (lost at power-off). `/system` has dm-verity with `restart_on_corruption`:
  a write there = goggles that do not boot, and **there is no known recovery** if Android does not boot to ADB
  (no fastboot, no mass storage, no DJI unbrick tool). See `goggles3-backup/docs/RECOVERY.md`, `SAFETY_GATES.md`.
- **Receive only. Never transmit.** The hook hard-blocks the radio's TX path.
- **Never commit, push or upload** the private items: `goggles3-backup/` except the already-public
  `docs/`, `analysis/2026-12-04/*.md|*.txt`, `scripts/`; `s2_plain/` (decrypted radio RAM dump);
  recordings (`*.rec`, `*.iq`, `*.bin` captures, `*.f32`, `*.uv`, `*.sf`, `*.npy`, `*.s8`); `results/home2/rec3/`;
  `libew_gls.so` or any DJI binary/firmware; `radio-backup-*`, `references/`, `meteor75prov2/`.
  Device secrets in the backup: `device.p12` (device certificate + private key), serial numbers, `wifi_key`.
- Push / release only when the owner says so. Commit messages: no AI attribution lines.
- Stop every process you start (adb shells, servers). Do not kill `dji_glasses` without the documented
  restart recipe; never stop `dji_media_server` (it owns `/dev/dji_display`).
- On the goggles: `ulimit -c 0` for our binaries (do not fill `/blackbox` with core files).
- `pkill -f` inside `adb shell` kills the adb shell itself; use `pkill -x`. `grep` inside `adb shell "..."`
  failed silently on the goggles: filter on the Mac.
- The owner exceptions already granted (each was approved once, explicitly): SELinux permissive in RAM by the
  guarded `devmem` write; files in `/cache/upgrade_test/` for the autostart; RAM writes to the radio (hook,
  gain table, band expansion). They are exceptions to `goggles3-backup/docs/SAFETY_GATES.md` (written earlier,
  which lists `/cache` writes as G3 and SELinux changes as G4). Any other G3/G4 item needs a new approval.

Recovery:
- **Undo all RAM changes = power the goggles off and on.** Hook, gain table, SELinux permissive and UI mods are lost.
- Disable the autostart without deleting it: `touch /data/local/tmp/odji/autostart-off` (it then only re-arms).
- Remove the autostart: delete `/cache/upgrade_test/persist.sh` and `UP_INFO_BLK_UP_TEST_SAVED_CMD`, empty
  `/cache/upgrade_test/upgrade_info`. A DJI firmware update or factory reset also removes `/cache` content.
- Radio hook stuck ("AP hook ping failed", bulk `-110`): run the bring-up again (`bringup_on.sh`); the watchdog
  does this automatically after the daemon log is still for 30 s.
- Modded UI crashes: `persist.sh` falls back to the stock UI (`setprop dji.glasses_service 1`) if `dji_glasses`
  dies within 10 s. Many UI restarts < 30 s apart trigger the loader's guard (`odji/DISABLED`): delete
  `odji/DISABLED` and `odji/state`.
- Before any persistent step: `goggles3-backup/scripts/verify_backup.sh` must print `ALL OK` (the backup data is local only, in `.gitignore`).

## 8. Instructions for future AI agents

1. Read in this order: `docs/CURRENT_STATE.md` → `docs/ARCHITECTURE.md` → `docs/FINDINGS.md` →
   `docs/FAILED_ATTEMPTS.md` (do not repeat those) → `docs/NEXT_STEPS.md`. Use `results/home2/test-log.md` for raw detail.
2. Treat every "finding" as reproducible evidence, not truth: each one lists its source. `docs/HYPOTHESES.md` lists
   what is NOT proven. Challenge the reasoning in "Decisions" in `docs/ARCHITECTURE.md`.
3. Measure before and after every change. The offline benches (`build/fstream/test.sh`, the weak-signal bench in
   `tools/an_2026-12-12/`) exist so that most decoder work needs no hardware.
4. On-device steps: propose the exact command, the files it touches, how to undo it; wait for approval. Say
   every time whether the owner's drone (the analog transmitter) must be ON or OFF.
5. Owner communication preferences: pt-BR, very short simple sentences (ASD-STE100 style), at most 2 options with a
   recommendation, exact paths and commands, run commands yourself (never ask the owner to paste commands),
   put an approval question alone in the last paragraph and name each action and its target.
6. Version everything the owner tests (v0.1, v0.2, v0.3, …) so versions can be compared on the device
   (`start_rx.sh` / `versao.sh` pattern: one binary per version, `/data/local/tmp/s2_sdr_fpvd.v0N`).
7. Keep `docs/` current: when you confirm or refute something, move it between `HYPOTHESES.md` and `FINDINGS.md`
   and add the experiment to `EXPERIMENTS.md`.
