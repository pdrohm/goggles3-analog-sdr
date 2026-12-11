# Candidate paths to the Sparrow2 radio for analog video (Goggles 3, fw 01.00.1600, offline, 2026-12-04)

Method: static analysis only of `analysis/2026-12-04/fs/` (system + vendor) and of the modem logs already copied to
`radio_logs/`. Tools: strings, xxd, python3 -I, objdump, radare2. No binary was run. No device access.
Each claim is marked **Confirmed** (file / address / string evidence) or **Inferred**. No serial numbers or keys.
Builds on FINDINGS.md (sections 1, 7, 9) and RE_RADIO_DAEMONS.md. Those results are not repeated.

Short names: `S2` = Sparrow2 modem at DUML host `0x0e00`. `sdrs_agent` = `system/bin/dji_sdrs_agent`.
`app_util` = `system/lib64/libapp_util.so` (loaded only by `dji_glasses`, DUML host `0x1c00`, `glass_service` in `dji.json` l.1034-1037). Work files: `/private/tmp/claude-501/s/020520739215/scratchpad/mp/`.

## Summary

| Q | Short answer |
|---|---|
| A | The profile is selected by `sdrs_agent` (`sa_multi_type_*`, config `dji.json` l.2594-2615). The modem is always loaded from the **root** of `/vendor/modem_firmware/sparrow2/` plus 4 nvram files from `/cali/sdr/nvram/`. To switch, `sdrs_agent` remounts `/vendor` read-write, re-links the root files to `<profile>/`, copies nvram into `/cali`, and writes `pigeon_current_type`. **Every stock switch path is persistent (writes /vendor and /cali). Forbidden for us.** All profiles are DJI digital-link builds for different aircraft. No profile is a relay, watch, test or analog mode. |
| B | Channel, band, bandwidth and mode are one command: `0x09/0x0D` "set HDVT config" to `0x0e00`, a list of 3-byte items `{id, u16 value}`. id 1 = channel NF, 2 = band, 3 = mode (0 MANUAL, 1 AUTO), 4 = bandwidth, 0x0A = racing. RSSI: subscribe `0x09/0x1A` payload `01 02 00` (on, 200 ms), stop `00 xx xx`; report `0x09/0x1B` = 65 bytes, up to 16 x {u16 freq, u16 strength}. The modem tunes 2300-2600, 5150-5350 and 5470-5850 MHz (AP-side NF table). No command for CW, tone, IQ, FFT or ADC dump. |
| C | if1, if2, if5, if10: still no reference anywhere. No generic usbfs code for 2ca3:1020. `DAFCP / DAFL1C / DAFDSP` = modem "DA" debug-trace forward channels (CP, L1C, DSP to host, on if7). `DA2CP` = host to CP. `sdrs_agent` has a **disabled TCP bridge** (`da_log_out`, port 8902) that writes host data into if7 OUT. The traces seen today are small binary PHY records, not samples. |
| D | Best leads: (1) the DA channel (if7, bidirectional, DJI engineering path), (2) the unused bulk interfaces if1/if2/if5/if10. Both are Inferred. The RSSI scan (`0x1A/0x1B`) is Confirmed but gives only coarse power per frequency, not video. Profile switch and text shell are closed. |

## A. Modem firmware profiles

### A.1 Who selects the profile, and how the modem is loaded

| Claim | Status | Evidence |
|---|---|---|
| The modem is booted by `sdrs_agent` (bootctrl): BROM PID `0040` -> `brload bootarea.img`, then fastboot PID `d00d` -> `fastboot flash <gpt> <file>` for 12 images | **Confirmed** | `dji.json` l.2560-2580 (`bootctrl`), `etc/s2_fastboot.json`; `sdrs_agent` strings `fastboot flash %s %s -B %d -P %d -T %d`, `fastboot_file` |
| The fastboot list uses fixed paths: code + `pwr.bin` + `ipc.bin` from the **root** `/vendor/modem_firmware/sparrow2/`; `share_info.bin`, `amt.bin`, `cp_nvram.bin`, `rf_nvram.bin` from `/cali/sdr/nvram/` | **Confirmed** | `dji.json` l.2567-2578; `s2_fastboot.json` |
| The "flash" goes to the modem's RAM partitions at each boot (the modem has no own firmware store) | **Inferred** | FINDINGS §1 (loaded at each boot); gpt names `modem-sparrow-*` |
| `system/bin/modem_ddr_load.sh` is the old "pigeon" loader (`/vendor/modem_firmware/pigeon/`, not present). Not used for Sparrow2 | **Confirmed** (paths) / **Inferred** (unused) | script text; no `pigeon/` folder in vendor |
| Profile table: `multi_type_compatibility` (`status 1`, `switch_ap_mask 0`, `pair_auto_switch 0`, `multi_type_default "wa520"`, 9 entries `drone_type / sdr_id / firmware_fold / nvram_fold`) | **Confirmed** | `dji.json` l.2594-2615 (same in `dji_bb_dls.json` l.2405) |
| Current type is read from file `pigeon_current_type` in the nvram folder (`/cali/sdr/nvram/`). If missing, `sdrs_agent` writes the default type to it | **Confirmed** (strings `pigeon_current_type`, `write default type %s to %s success`, `read multi type: %s`, `nvram_default: /cali/sdr/nvram/`) / exact path join **Inferred** |
| Switch flow `sa_switch_multi_firmware` (0x24c30): `system("mount -o remount,rw <dir>")` -> step 1 `sa_copy_fw_to_pigeon_default` (link root files to `<fold>/`, `sa_mulit_type_link_file`, md5 check) -> step 2 `sa_check_nvram_integrity` -> step 3 `sa_copy_nvram_to_cali_default` -> `mount -o remount,ro` | **Confirmed** | `sdrs_agent` strings 0x4a4da-0x4aa4c; call to `system` at 0x24d28, `sa_mulit_type_link_file` 0x2513c, `sa_copy_nvram_to_cali_default` 0x25220 |
| In the extracted vendor image, the root files are plain files equal to `za530_lite/` (same sha256), not `wa520` | **Confirmed** | hash table below. (debugfs copy; on the device they can be links) |

### A.2 DUML commands that touch the profile (all handled by `sdrs_agent`, host `0x0e04`, `-g 14 -t 4`)

| cmd | Handler (address) | What it does | Persistent? |
|---|---|---|---|
| `0x06/0x76` | `sa_event_multi_type_req` (0x22c3c) | byte0 = opt_code 0..3: get drone_type, get status, get support_list, **switch tar_type** (opt order **Inferred** from log strings 0x48f13-0x492c4) | opt 0-2 read only. opt 3 -> switch flow -> **writes /vendor + /cali** |
| `0x06/0x79` | `sa_event_multi_type_get_fw_info` (0x25608) | returns fw list and `cur_type` | read only |
| `0x06/0x7A` | `sa_event_aircraft_type_switch` (0x228cc) | "app notify drone_type" | can lead to switch -> **persistent** (**Inferred**) |
| `0x06/0x81` | `sa_event_multi_type_switch_fw` (0x25a68) | switch to `tar_type` | **persistent** |
| `0x06/0x83` | `sa_event_multi_type_switch_fw_from_cp` (0x25ea0) | modem says "pair fail fw_type"; auto switch | **persistent**; `pair_auto_switch: 0` in config (**Confirmed**) |
| `0x00/0x41` | `sa_event_multi_type_update_ctrl` | stop upgrade push | no file write found |
| `0x00/0x2A` | `sa_event_amt_nvram_rw` | read/write modem NVRAM files | write = **persistent** (/cali). Forbidden |

**Answer: there is no stock runtime-only profile switch.** Every switch path remounts `/vendor` rw and writes `/cali`
(**Confirmed** from the flow above). A non-stock idea (bind-mount a RAM copy over `/vendor/modem_firmware/sparrow2/`,
then reset the modem with `0x00/0x0B` to `0x0e04`) would be RAM-only, but it loads a different DJI-signed modem build,
which the owner rules treat as a firmware change, and no profile is an analog or test mode. **Not recommended. Inferred.**

### A.3 Profile comparison (sha256, first 12 hex)

`.` = root of `sparrow2/`. Build date = BCD field after `TBLD` in the `IM*H` header (offset 0x68).

| file | . | universal | wa020 | wa030 | wa140 | wa233 | wa520 | wa521 | wa530 | wm1695 | za530_lite | za530_pro |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| ap.img | 499e998e3620 | f4cb5fb52e40 | b7fae0fbbfcb | 4c3374671437 | e92c15391b62 | ff15d37550c9 | 385aea2e0216 | 27db38cfc9a0 | fde7e39be2ce | 10d395df5e0a | 499e998e3620 | 58b074006d34 |
| cp.img | a51b5095dea6 | 43c1590788c1 | 795afaacccac | ce00a89636a9 | 58b8d635b5dc | 30cc60fbe4ac | 25af2c8a828a | 1553c48729cd | 741e8f0b214f | 8c77e6cf3b7e | a51b5095dea6 | 2b223dfd407b |
| dsp.img | 196be2753f95 | f2e1e00178bb | 1e70c2f348b3 | 5a2bc511b7c8 | 30e16fc2c8f4 | 2946efddb3a7 | 04c6b8207edf | a604b6660a6b | 68a0b58158d2 | a2271c247b96 | 196be2753f95 | aa2d3781522e |
| l1c.img | a8a8a2e369b0 | 7cb6b48c214e | 01f6fc88c810 | 7bbbe8ccb6a5 | efa4c472ec3a | 7286a18551cd | 79e2ef25fda7 | ca7fdcdd3490 | 23f2898c0430 | 859142d55e43 | a8a8a2e369b0 | 05563b6cd118 |
| scp.img | 3c6ed317fc31 | 37a68cbe9441 | 8fe792cc1539 | 8c66d2cd534c | 065e10d717a6 | 8a61a6602166 | 5b7491355363 | 8ea074da4703 | 3983386e261a | 4fdcf96ee4e5 | 3c6ed317fc31 | 0d657898803c |
| ipc.bin | 48062f16d7ca | 9177a8060a39 | 0db397dbf8c8 | 9177a8060a39 | 525f185084fd | 525f185084fd | 525f185084fd | 525f185084fd | 80a1b2a88392 | 525f185084fd | 48062f16d7ca | 48062f16d7ca |
| pwr.bin | e23b9980a5d4 | 014516e6facc | 014516e6facc | 014516e6facc | e34a4ffd25e8 | e34a4ffd25e8 | 0ebf50c67554 | e23b9980a5d4 | 014516e6facc | 3b64346e821d | e23b9980a5d4 | e23b9980a5d4 |
| cp_nvram.bin | 04993c92ed3c (same in all) | | | | | | | | | | | |
| rf_nvram.bin | c9e59a112d25 (same in all) | | | | | | | | | | | |
| share_info.bin | 15b4f6d6b296 (same in all) | | | | | | | | | | | |
| amt.bin, bootarea.img | root only | | | | | | | | | | | |
| build date | 2026-04-01 | 2026-07-29 | 2025-11-27 | 2026-09-03 | 2024-03-25 | 2024-03-25 | 2024-10-16 | 2024-10-14 | 2026-09-07 | 2024-10-12 | 2026-04-01 | 2026-04-01 |

All **Confirmed** (computed). Facts from it:
- Code images (`ap/cp/dsp/l1c/scp`) differ in every profile. They are signed + encrypted (FINDINGS §1).
- `rf_nvram`, `cp_nvram`, `share_info` are the same in all profiles; and the modem gets these from `/cali`, not from the profile.
- `wa030` has a folder but is **not** in `multi_type_list` (only in `products.json` l.336, `sdr_type 144`, `unique_bin 1`). `universal` is not a list entry either; it is the fallback bin ("universal bin, fw_type %#x matches app_notify, peer %#06x needs upgrade", `sa_convert_sdr_id_2_drone_type_ignore_universal`). **Confirmed** strings.

SDRH config blobs (outer header `SDRH`, type `0xfe`, total length; inner header `SDRH`, section type, load address, size; then `55 cc 03 01 ...`). **Confirmed**:

| file | file size | section type | load addr | payload size | variants |
|---|---|---|---|---|---|
| ipc.bin | 608 / 816 / 864 | 0x1e | 0x61000000 | 0x200 / 0x2d0 / 0x300 | 5 |
| cp_nvram.bin | 1120 | 0x1d | 0x61000800 | 0x400 | 1 |
| rf_nvram.bin | 10336 | 0x20 | 0x73002800 | 0x2800 | 1 |
| pwr.bin | 123248 | 0x22 | 0x73000000 | 0x1e000 | 5 |
| amt.bin (root) | 428128 | 0x21 | 0x73005000 | 0x68800 | 1 |
| share_info.bin | 80 | 0x06 | 0x0 | 0x20 (inner magic `SBHJ`) | 1 |

**Is any profile a different radio mode?** No evidence. Every folder name is an aircraft code (`products.json`: wa140, wa233, wa520, za530 ...).
`universal` is a pairing fallback, not a test or relay mode. Relay is a runtime feature (`0x09/0xF9`, `0xFA`, `0xB3`, below), not a profile.
Watch/audience is a runtime feature too (`0x09/0xA3..0xA7`). **Inferred** (names + code), with no counter-evidence.

## B. Frequency, band, bandwidth, mode and measurement commands

All senders below are in `app_util` (`dji_glasses`, source host `0x1c00`). Event layout used by the raw `duss_event_send`
calls: `+0x00` msg id (`cmd_set<<16 | cmd_id`), `+0x06` u16 receiver host, `+0x10` payload length, `+0x14` payload.
`utilSendEventAsync(recv_type, recv_idx, cmd_set, cmd_id, data, len, need_ack, ...)`. Addresses are in `libapp_util.so`.

### B.1 Table

| Function (address) | cmd | Target | Payload | Reply / push goes to | Status |
|---|---|---|---|---|---|
| `modemSetHdvtConfig` (0x218d90) | **0x09/0x0D** | `0x0e00` (S2). `0x0900` (air) if product 0x3d | n x 3 bytes `{u8 id, u16 LE value}` (len = 3n), ack wanted | ack to `0x1c00`, cb `modemSetHdvtConfigCb` | **Confirmed** |
| `modemSetChannel(u16)` (0x219b88) | 0x09/0x0D | 0x0e00 | `01 <nf lo> <nf hi>` (skipped if nf = 0) | same | **Confirmed** |
| `modemSetBand` (0x21963c) | 0x09/0x0D | 0x0e00 | `02 <band> 00`. Band: 0 DUAL, 1 2.4G, 2 5.8G (log table 0x2f0328-0x2f0332) | same | **Confirmed** ids; band values **Inferred** from log strings |
| `modemSetMode` (0x219258) | 0x09/0x0D | 0x0e00 | MANUAL: `03 00 00`. AUTO: `03 01 00 02 00 00` (mode 1 + band 0 = dual) | same | **Confirmed** bytes; 0 = MANUAL from `subscribe` log (`csel` MANUAL if mode byte = 0) |
| `modemSetBandwidth` (0x2198cc) | 0x09/0x0D | 0x0e00 | `04 <bw> 00`. Modem bw index -> MHz table 0x31b110: 0=20, 1=10, 2=40, 3=5, 4=60 | same | **Confirmed** |
| `modemSetRacingMode` (0x2194fc) | 0x09/0x0D | 0x0e00 | `0a <on> 00` | same | **Confirmed** id |
| `modemGetVTConfig` (0x20fa28) | **0x09/0x21** | 0x0e00 | none | reply to `0x1c00`: `wl_mode, wl_bandwidth, wl_chnl_nf, wl_band, wl_dual_support, racing_mode` (log 0x2f0242). byte1 = mode | **Confirmed** cmd; field order **Inferred** |
| `subscribeSignalStrengthReport(bool, u16)` (0x210b3c) | **0x09/0x1A** | 0x0e00 | 3 bytes: `{enable, interval_lo, interval_hi}`; interval unit = 100 ms (log prints value x 100) | no ack asked (`duss_event_send`) | **Confirmed** |
| `modemSdrSignalStrengthCb` (0x2117a8) | **0x09/0x1B** (push) | from S2 to `0x1c00` | len must be > 64. 65 bytes: `u8 num` + 16 x `{u16 freq, u16 strength}` | `dji_glasses` -> GUI `VTPlayerFreqInfo` | **Confirmed** layout; push target = subscriber **Inferred** |
| `modemRequestWatchmodeScan(u8,u8)` (0x2132a8) | **0x09/0xA5** | 0x0e00 | 2 bytes (2 args) | ack cb `modemRequestWatchmodeScanCb` | **Confirmed** |
| `modemPushAudienceScanData` (0x214070) | **0x09/0xA6** (push) | S2 -> `0x1c00` | > 88 bytes; per channel `ssid, name[2], signal_power_level, type` | GUI | **Confirmed** (DJI transmitters only) |
| `modemSelectChannelRequest(u32)` (0x2135dc) | **0x09/0xA7** | 0x0e00 | 22 bytes, starts with the watched ssid | cb `modemSelectChannelRequestCb` | **Confirmed** cmd/len; content **Inferred** |
| `modemGetGndWatchModeConfig` | 0x09/0xA4 | 0x0e00 | none | reply | **Confirmed**. The modem log shows it: `cmd 0x09a4 route to cp ret 0` (SDRUART-0353-04) |
| `modemSet/GetUavWatchModeConfig` | 0x09/0xA3, 0xA4 | `0x0900` (air) | 1 byte | | **Confirmed** |
| `configHamFrequency` (0x20e760) | **0x09/0x76** | `0x0900` (air) and `0x0300` (flight) | 6 bytes, contains `01 f0` + HAM flag | sync ack | **Confirmed**. Runs at init if `/factory_data/ham_cfg_support` or `/mnt/media_rw/sdcard0/ham_cfg_support` exists. It targets the **air unit**, not the goggles modem |
| `triggerRelay` / `setRelayFunc` / `switchRelayUav` | 0x09/0xF9, 0xFA, 0xB3 | 0x0e00 | 2 / 3 / 4 bytes | | **Confirmed** |
| `modemPairingControl` | 0x06/0x2F | 0x0e00 | 1 byte | | **Confirmed** |
| `modemResetGlsParams` | 0x09/0xEE | 0x0e00 | 5 bytes | | **Confirmed**. Do not send (resets settings) |
| `wlm_lk_ctrl_set_sdr_param` ("silence sdr 2.4G / 5.8G") | in `dji_wlm` | air side | 2 bytes `msg[0], msg[1]` | | **Confirmed** strings; "gnd dev don't need to set sdr param" (0x133984): **not used on goggles** |

Channel NF to frequency, `modemWlNfToFreq` (0x209ed0), float constants at 0x316c8c (**Confirmed**):
- NF 901..1200 -> f = NF - 1001 + 2400.5 MHz (2300.5 - 2599.5)
- NF 2084..2283 -> f = NF - 2084 + 5150.5 MHz (5150.5 - 5349.5)
- NF 2284..2663 -> f = NF - 2284 + 5470.5 MHz (5470.5 - 5849.5)

So the AP can ask the modem for any 1 MHz step in 5470-5850 MHz. Analog channels above 5850 MHz (part of Raceband, F and E bands) are outside this table. **Inferred**: the RF front end may tune further, but no AP code asks for it.

### B.2 The 0x09/0x1A RSSI subscribe, in detail

- Exact payload (stock): `01 02 00` = on, interval 2 x 100 ms = 200 ms. Stop: `00 02 00` (enable = 0; the code sends the same 3 bytes with byte 0 = 0). **Confirmed** (0x210d34-0x210d4c, 0x210c64).
- Who sends it: `handleVTConfig` (0x2101a4) and `modemGetWM170VTConfigCb` (0x21bbc4) call `subscribe(true, 2)` only when the VT config reply says mode byte = 0 (MANUAL). **Confirmed**. The stock code never sends the stop form (no `subscribe(false, ...)` call found). **Confirmed** (caller map).
- Does the modem need MANUAL first? The only MANUAL check found is on the AP side: `modemSdrSignalStrengthCb` drops 0x1B when mode = AUTO ("auto mode, sdr signal strength report dropped") and also needs a good ack of `0x09/0x0D` (flag `+0x16a`, "not got ack of v1 command 0x09 0x0D, and 0x09 0x1B cannot be credible"). Whether the modem itself refuses 0x1A in AUTO is **unknown** (modem code is encrypted).
- How MANUAL is set: `0x09/0x0D` to `0x0e00` with `03 00 00` (and then a channel `01 <nf>`). This is the same as choosing "Manual" in the goggles menu. It is a normal user setting, it changes the link channel, and it is undone by `03 01 00 02 00 00`. **Confirmed** bytes; persistence inside the modem/air unit **Inferred** (user setting).
- Who receives 0x1B: the modem pushes to the subscriber. With stock software that is `dji_glasses` (`0x1c00`). If another host (for example `dji_mb_ctrl` as `0x1e07`) subscribes, the push should go to that host, but `dji_mb_ctrl` exits after the ack and has no listen mode (usage string has no receive option). **Inferred**.
- Passive way to see 0x1B without sending anything: `dji_glasses` logs every entry (`%dth frequence %d signal strength %d`, module 0x70 = logcat tag `DUSS70`). The running logcat writes `DUSS70:I` to `/blackbox/system/system.log` (`ps.txt` l.243). The per-entry line may be below level I. Also `duss_shell ... capture --add module=1c00 mode=2 msg_id=0009001b` exists (usage string in `system/bin/duss_shell`); it is a RAM-only DUML capture. **Confirmed** options; output location **Inferred**.

### B.3 Non-DJI signal or low-level measurement?

- No AP command makes the modem send CW, a tone, a test pattern, or a non-DJI waveform. No IQ, ADC, FFT or "spectrum" command. **Confirmed (negative)** over `app_util`, `dji_wlm`, `sdrs_agent`, `dji_sys` sends and strings (see RE_RADIO_DAEMONS.md Q2 for the full list of searched files).
- Low-level measurements that exist: `0x09/0x1B` (power per frequency, max 16), `0x09/0x40` chnl stat push, `0x09/0x08` signal quality, `0x09/0xA6` scan (DJI only). **Confirmed**.
- The modem DA trace (section C) already carries PHY numbers: trace id `0x326085` has values like -51, -42, -43, -53 and -85, -97 (they look like per-antenna RSSI and noise in dBm). **Confirmed** values; meaning **Inferred**.

## C. Unused USB interfaces and the DA channels

### C.1 if1, if2, if5, if10

- Second search (2026-12-04, this report): `grep` over all of `system/` and `vendor/` for files that use `libusb_claim_interface`, `usbdevfs` or `/dev/bus/usb`: `libusb.so`, `libduml_hal.so`, `lib_usb_transfer.so`, `libduml_frwk.so`, `libpcap.so`, `brload`, `adb`, `fastboot`, `strace`, `tcpdump`, `sadc`, `dji_cht`. None has the strings `2ca3`, `1020`, `11427` or `4128`. **Confirmed**. So the only 2ca3:1020 users are the JSON-configured pipes (RE_RADIO_DAEMONS.md Q1) and no code opens if1/if2/if5/if10 or their endpoints (0x02/0x82, 0x03/0x83, 0x06/0x86, 0x0b/0x8b). **Confirmed (negative)**.
- `sdrs_agent` has unused generic back ends (`bulk`, `bulk_v2`, `bulkmt`, `bulkmt_v2`, each with `_read` and `_write`) that can open any VID/PID/interface from JSON. **Confirmed** symbols (0x7dd0-0xbe20). **Inferred**: DJI can point a log channel at another interface with only a JSON change.
- The modem's own forward table (SDRUART log `[FWD]` and `FLOW_CTRL` lines) names these streams: `MA1..MA4`, `HS1`, `HS2`, `UP1`, `DL_DATA`, `SDR_LOG`, `DOWNLOAD`, `UPGRADE`, `DAFCP`, `DAFL1C`, `DAFDSP`, `DA2CP`, and the table `RRC, MA1, MA2, DAT, RPD`. **Confirmed** (log). **Inferred**: MA3/MA4, HS2, DL_DATA, UPGRADE map to some of the unused interfaces. None is named like a sample or IQ stream.

### C.2 Raw samples or dump from if6 / if7 / if8

- if6 `/bulk/s2_sdrdump`: crash dump only (`dump_v1`, files `AP/CP/L1C/DSP_crash.bin`), `status 0`. **Confirmed** (`dji.json` l.2632-2645).
- if8 `/bulk/s2_remotefile`: camera file transfer from the air unit. **Confirmed** (config).
- if7 `/bulk/s2_da`: the DA stream. **Confirmed**. Format found in `radio_logs/S2Whole-0353-2{2,3}.log`: records start with `f6 64`, u16 total length, u32 counter, u32 `0xb4800000`, u32 trace id. 1.34 M records in the 105 MB file; lengths 24-86 bytes; top ids `0x325063`, `0x3a6041`, `0x326085` (~32 % each), `0x3e1020`. No large blocks. **Confirmed** (parser output). So today it carries PHY/L1C/DSP trace numbers, **not** IQ samples.

### C.3 DAFCP / DAFL1C / DAFDSP / DA2CP

| Name | Meaning | Evidence | Status |
|---|---|---|---|
| DAFCP | DA forward from the CP core to the host | `[T=forward]tx_cnt_DAFCP=3 tx_size_DAFCP=12222` per 3 s | **Confirmed** counters; meaning **Inferred** from name |
| DAFL1C | DA forward from the L1C (layer-1 controller) core | `tx_cnt_DAFL1C=169 tx_size_DAFL1C=685692 tx_DAFL1C=228564` (about 228 KB/s) | same |
| DAFDSP | DA forward from the DSP core | `tx_size_DAFDSP` about 4 KB per 3 s | same |
| DA2CP | DA from the host to the CP core (command/config path) | always 0 | same |

- They are only in the modem firmware; no AP file has these names. **Confirmed (negative grep)**.
- All three forward streams end in if7 -> `sdrs_agent` `modem_da_log` -> `da_log_store` -> `/blackbox/.../sdrs/S2Whole-*`. **Confirmed** config + matching rates.
- How the host talks back (DA2CP): `dji.json` l.2627-2628 has `"da_log_out": {"status": 0, "channel": "socket", ..., "output": ["modem_da_log"], "socket": {"port": 8902}}`. `sdrs_agent` has `sdrs_socket_channel_read/write` (0xd374/0xd274, "SDRS LOG socket listen at port %d") and `sdrs_bulk_single_channel_write` -> `duss_hal_bulk_write` (0x89ec). So with `status 1`, a TCP client on port 8902 can send bytes into if7 EP OUT 0x08 (= DA2CP). **Confirmed** code; that the modem accepts commands on it in this production build: **unknown**.
- How it is enabled: only by `dji.json` (persistent file in `/system`). A RAM-only way is a bind mount of an edited copy over `/system/etc/dji.json` and a restart of `dji_sdrs_agent`. **Inferred**, not tested, needs owner approval (G-rules: no write to /system; a bind mount from RAM is not a write).
- What it carries: binary trace records (C.2). The command set of the DA protocol is not on the AP side (DJI PC tool). **Inferred**: the DA path is DJI's engineering "data analyzer" link to CP/L1C/DSP; if any sample or memory capture exists in production firmware, this is the most likely transport.

## D. Ranked candidate paths for analog FM video or raw IQ from the internal radio

| Rank | Path | What is Confirmed | What is Inferred | Rate fit for video |
|---|---|---|---|---|
| 1 | **DA channel on if7** (DAF* out, DA2CP in, port-8902 bridge) | if7 is bidirectional, OUT write code exists, DA2CP channel exists in modem, L1C stream already ~228 KB/s | A DA command could start a DSP/L1C capture or memory dump; unknown if production firmware accepts DA2CP | USB 3 bulk is enough; the DA rate today is far too low |
| 2 | **Unused bulk interfaces if1, if2, if5, if10** ("HS/SS-Data") | Present on the bus, endpoints known, never opened by the AP | Modem may stream something (MA3/MA4, HS2, DL_DATA, UPGRADE) or a raw path that Visor uses | Yes (5 Gbps) |
| 3 | RSSI scan `0x09/0x1A` -> `0x09/0x1B` in MANUAL | Full payload and parser | Can show an analog VTX as power on a frequency | No (16 values / 200 ms) |
| 4 | Register peek `0x09/0x2C` | Used by stock scripts for one address | Generic 32-bit read | No (4 B per round trip) |
| 5 | Profile switch | Mechanism fully known | No analog profile exists | n/a, persistent writes, forbidden |
| 6 | Modem text shell `0x09/0x55` op 0x18 | Rejected ("isn't in list") | | closed |
| 7 | AMT mode | State exists | No AP entry | closed for now |

Nothing found here shows how Visor does it. Leads 1 and 2 are the only paths with enough bandwidth that the AP side does
not already explain. **Inferred**.

### Safest device-side checks (do not run without owner approval)

Rules kept: no `0x09/0x55` payload `0000` or `0001`, no write to `/cali`, `/factory`, env, gpt, boot0/1, no modem firmware change.

**Check for lead 2 (unused interfaces), read-only, no claim:**
```
cat /sys/bus/usb/devices/2-1/2-1:1.1/ep_82/* /sys/bus/usb/devices/2-1/2-1:1.5/ep_86/* 2>/dev/null
cat /sys/kernel/debug/usb/devices 2>/dev/null | sed -n '/Vendor=2ca3/,/^$/p'
```
This only proves the endpoints and their type/interval. The next step (needs a decision, G1) is a pure IN read:
claim if5 only, submit one bulk IN of 16 KB with a 2 s timeout, never send OUT, release. A runtime-only test tool;
no DJI process uses if5, so nothing is disturbed. If data comes without any OUT, the modem pushes something there.

**Check for lead 1 (DA channel), read-only:**
Read the DA traffic that already exists, with the link in MANUAL and an analog VTX on near the chosen frequency, and
compare trace-id counts and payloads with VTX on and off (offline, on the Mac, from `/blackbox/.../sdrs/S2Whole-*`).
If a trace id changes with the analog carrier (for example `0x326085` values), the DSP/L1C traces see the analog
signal. Copying blackbox files is read-only.

**Check for lead 3 (free, uses the stock UI):** select Manual channel mode in the goggles menu, then read
`logcat -d -s DUSS70` (or `/blackbox/system/system.log`) for `got sdr signal strength report` and
`%dth frequence %d signal strength %d`. This gives the real frequency grid and strength units with no custom command.
Undo: select Auto again.
