# RE of the radio daemons (Goggles 3, offline, 2026-12-04)

Method: static analysis only, of `fs/system` and `fs/vendor` (strings, rabin2/radare2, llvm-objdump). No binary was run. No device access.
Each claim is marked **Confirmed** (file / offset / string evidence) or **Inferred**. No serial numbers or keys are included.

## Summary

| Question | Short answer |
|---|---|
| Q1 USB map | Confirmed from `etc/dji.json`, `etc/latency_first_lvpipe.json`, `etc/secondary_liveview_pipe.json`: if3 (EP 0x84) = main H.265 liveview, if0 (EP 0x81) = second small liveview (both "MA Channel", read by `dji_media_server`); if4 = `/bulk/s2` DUML control (`dji_sys`); if6 = `/bulk/s2_sdrdump` crash dump (off); if7 = `/bulk/s2_da` modem log (`dji_sdrs_agent`); if8 = `/bulk/s2_remotefile`; if9 = `/bulk/e3t_sys-s2_hs` high-speed DUML. if1, if2, if5, if10: no reference anywhere. |
| Q2 capture | No AP-side IQ / ADC / FFT / sweep / test-pattern feature. Coarse per-channel RSSI exists (`0x09/0x1A` subscribe, `0x09/0x1B` report). Probable 4-byte register read `0x09/0x2C`. `dji_amt` has no RF tools. Any capture feature would be inside the encrypted modem firmware, reachable only through the modem shell. |
| Q3 shell address | `-g 14 -t 0` (host `0x0e00`, vt_gnd index 0) is the correct local Sparrow2 address (routed `0x1e07` -> `dji_sys 0x1c01` -> `/bulk/s2` if4). Error -1002 = "Timeout to wait ack". Targets 28/1 and 25/2 in `test_sparrow2_link.sh` are ping payload fields, not shell addresses. Format: cmd_set 0x09, cmd_id 0x55, payload `00 64 00 18 <ascii>`; `0x64` = debug group, `0x0018` = op ID (Inferred). |
| Q4 video/display | Video is USB, not MIPI: if3 -> libusb in `dji_media_server` -> `libwl_codec`/`libduml_vcodec` -> hantro VC8000D -> NV12 -> `libOmxLiveDispSink` -> `/dev/dji_display` plane 4. Display ioctls are `_IOWR('D', nr, 1056)`: 0x60 get plane, 0x61 release, 0x62 push frame, 0x63 pop. `test_disp -p 7` accepts `pushframe <path> <plane> <pixfmt> <w> <h>` on stdin. |

### Most promising lead

The modem text shell (`0x09/0x55`, group `0x64`, op `0x0018`) at host `0x0e00` is the only path that could expose a hidden IQ / spectrum command. The address is right. The earlier no-reply is a timeout (-1002). Inferred causes: this S2 build does not serve op 0x0018, or the reply took longer than the default 6 s.

Safe device-side check (needs owner approval, SELinux permissive in RAM as before):
first a read-only CP-state query that stock `modem_info.sh` uses, to prove the path works end to end:
`dji_mb_ctrl -S test -R diag -o 1000000 -g 14 -t 0 -s 9 -c 0x55 0002`
If that answers, send `help` with a longer timeout:
`dji_mb_ctrl -S test -R diag -o 10000000 -g 14 -t 0 -s 0x9 -c 0x55 0064001868656c700d`
Never send payload `0000` or `0001` (modem reset). A fully passive alternative: read the existing `/blackbox/flight*/sdrs/S2Whole*` and `SDRUART-*` logs, which may list shell command names.

Correction to FINDINGS.md section 7: `0x0e00` is not the "old Pigeon address". Pigeon is `0x0e01` (`dji.json` l.213).


## Q1. Host-to-Sparrow2 USB interface map

Scope: static analysis only of `fs/system` and `fs/vendor` (offline copy). No binary was run.
Paths below are relative to `.../analysis/2026-12-04/fs/`. VID/PID: `11427/4128` decimal = `0x2ca3/0x1020`.
Endpoint addresses in the configs are decimal in the `bulk` and OMX blocks (133 = 0x85) and hex strings in the
`bulk_single` and `usbv2` blocks ("88" = 0x88).

### Summary table

| If | EP OUT/IN | iInterface | Purpose (logical name) | Owner process | Default state | Confidence |
|----|-----------|------------|------------------------|---------------|---------------|------------|
| 0 | 0x01/0x81 | MA Channel | **Secondary liveview video**, H.265, 640x360, `wl_port_id 1` | `dji_media_server` (`libWorkModeLiveview.so` -> OMX `video_reader.wlvdec`) | opened only while the secondary-liveview pipe runs | **Confirmed** (config); runtime use **Inferred** |
| 1 | 0x02/0x82 | HS/SS-Data | no reference found | none | not used | **Confirmed** no reference (negative search) |
| 2 | 0x03/0x83 | HS/SS-Data | no reference found | none | not used | **Confirmed** no reference |
| 3 | 0x04/0x84 | MA Channel | **Main liveview video** (FPV feed from the air unit), H.265, 1920x1080, `wl_port_id 0`; also libwlm `media_server` (0x1c07) `liveview1` data channel | `dji_media_server` | opened only while liveview runs | **Confirmed** (config); runtime use **Inferred** |
| 4 | 0x05/0x85 | HS/SS-Data | **`/bulk/s2`: main DUML (v1) control link**. Carries DUML to the radio itself (`vt_gnd` 0x0e idx 0/1/2) and, over the air link, to all air-side modules (flight, camera, gimbal, esc, battery, ve_air, vt_air, rc, vision, blackbox ...) | `dji_sys` (mb_route, libduml_frwk) | claimed on device | **Confirmed** |
| 5 | 0x06/0x86 | HS/SS-Data | no reference found | none | not used | **Confirmed** no reference |
| 6 | 0x07/0x87 | HS/SS-Data | **`/bulk/s2_sdrdump`: modem crash-dump** (AP/CP/L1C/DSP crash files, `dump_v1` framing) | `dji_sdrs_agent` (sdrs_log) | `"status": 0` (disabled) -> not claimed | **Confirmed** |
| 7 | 0x08/0x88 | HS/SS-Data | **`/bulk/s2_da`: modem "DA" log stream** -> `da_log_store` (DLS log files) | `dji_sdrs_agent` (sdrs_log) | `"status": 1` -> claimed (the 1 fd) | **Confirmed** |
| 8 | 0x09/0x89 | HS/SS-Data | **`/bulk/s2_remotefile`: remote file transfer from the air camera** (camera idx 8 `hp`, idx 9 `v1`) | `dji_sys` | claimed on device | **Confirmed** (config); "playback/download" meaning **Inferred** |
| 9 | 0x0a/0x8a | HS/SS-Data | **`/bulk/e3t_sys-s2_hs`: high-speed DUML side link** (`hs_control: 1`) for `ve_air` idx 2, `bvision` idx 0/1 (`hp` protocol), `s_to_p_air` idx 2 | `dji_sys` | claimed on device | **Confirmed** |
| 10 | 0x0b/0x8b | HS/SS-Data | no Sparrow2 reference. (`wlm_cfg.json` has iface 10 / 0x8b / 0x0a for **PID 0x5002**, a different device used by `lte_service`) | none | not used | **Confirmed** no 0x1020 reference; 5002 link **Inferred** unrelated |

Cross-check with the live device: `dji_sys` holds 3 fds = if4 + if8 + if9 (three distinct `/bulk/*` devs with
2ca3:1020 in `system_service`); `dji_sdrs_agent` holds 1 fd = if7 (only `bulk_single` channel with status 1).
This matches the usbfs claims (if4, if7, if8, if9) exactly. **Confirmed** (config) + **Inferred** (fd attribution).

No code path was found that hardcodes an interface number. Every claim goes through a config struct:
`libusb_claim_interface(handle, *(u32*)arg2)` in `libduml_hal.so` `usbpri_host_claim_interface` (0x579b8: `ldr w1,[x19]`;
0x579bc: `bl libusb_claim_interface`). So the JSON files are the complete map. **Confirmed.**

### Evidence

#### E1. `system/etc/dji.json`, `system_service.mb_route_table.system` (dji_sys DUML router) — **Confirmed**

Unique bulk devices that name 2ca3:1020 (counted with a script over the file):

```
/bulk/s2              49 routes (+1 in whitelist_msg_table)  ep_in 133 ep_out 5  interface 4  protocol v1
/bulk/s2_remotefile    2 routes                              ep_in 137 ep_out 9  interface 8  protocol hp / v1
/bulk/e3t_sys-s2_hs    4 routes                              ep_in 138 ep_out 10 interface 9  protocol v1 / hp, hs_control 1
```

Examples (dji.json):

```
l.~1180  "10": {"status": 0, "target": "camera", "index": 0, "channel": "bulk", "protocol": "v1",
              "route_control": {"auto_switch": 1, "uevent_path": "/sys/bus/usb/devices/2-1", "wl_mode": 0},
              "bulk": {"dev": "/bulk/s2", "host": 1, "reconnect": 1, "ep_in": 133, "ep_out": 5,
                       "vid": 11427, "pid": 4128, "interface": 4, "open_by_device": 1}},
l.1188  "18-dummy": {"status": 0, "target": "camera", "index": 8, "channel": "bulk", "protocol": "hp", ...
              "bulk": {"dev": "/bulk/s2_remotefile", ... "ep_in": 137, "ep_out": 9, ... "interface": 8, "open_by_device": 1}},
l.1191  "19-dummy": {... "target": "camera", "index": 9, ... "protocol": "v1", ... "/bulk/s2_remotefile" ... "interface": 8}
l.1330  "82": {"status": 0, "target": "ve_air", "index": 2, "channel": "bulk", "protocol": "v1",
              "route_control": {"auto_switch": 1, "uevent_path": "/sys/bus/usb/devices/2-1", "hs_control": 1, "wl_mode": 0},
              "bulk": {"dev": "/bulk/e3t_sys-s2_hs", ... "ep_in": 138, "ep_out": 10, ... "interface": 9}},
l.~1550 "120"/"121": target bvision idx 0/1, protocol "hp", hs_control 1 -> /bulk/e3t_sys-s2_hs interface 9
l.~1578 "f2": target s_to_p_air idx 2, hs_control 1 -> /bulk/e3t_sys-s2_hs interface 9
"e0"/"e1"/"e2": target vt_gnd idx 0/1/2 -> /bulk/s2 interface 4   (vt_gnd = host 0x0e = the SDR ground modem)
```

Targets reached through `/bulk/s2` (iface 4): camera 0/1/7, mvision 2..7, bvision 0/1/4, misc 0, blackbox 0/7,
flight 0/5/6, gimbal 0..3, rc 5, network 0, ve_air 0..4/6/7, vt_air 0/1/5/7, battery 0/1, esc 0..3, ve_gnd 5,
vt_gnd 0/1/2, s_to_p_air 0..3. All `protocol v1` (DUML v1). So iface 4 is the DUML control pipe, both for the
local Sparrow2 (vt_gnd) and, through the radio link, for the aircraft. `wl_mode 0` = SDR link mode; other
`wl_mode` values reroute the same targets to `local` (vt_gnd idx 6/7, wifi_gnd), not to USB.

`"status": 0` in the file is not "off": dji_sys turns routes on when the USB device appears
(`auto_switch: 1`, `uevent_path: /sys/bus/usb/devices/2-1`). Code/strings in `system/bin/dji_sys`:
- `.rodata 0x12e3f7` `"/sys/bus/usb/devices/%d-1/uevent"`, `0x12e418` `"sys_check_bulk_device_by_modalias"`,
  `0x12e43a` `"PN: modalias %s is exist, uevent patch:%s."`. Function at ~0x39ce0 loops `%d` = 1.. , `access()`,
  `fopen`, `fgets`, `strstr(modalias)` (0x39d1c..0x39db0).
- `0x12f1f4` `"DEVICE: Enable %s bulk route :%d"`, `0x12f251` `"DEVICE: Disable %s bulk route :%d"`.
The same layout is in `system/etc/dji_bb_dls.json` (47 `/bulk/s2` routes iface 4, 2 `/bulk/e3t_sys-s2_hs` iface 9,
plus a `glass_service.mb_route_table.gls_sdr` block that also uses `/bulk/s2` iface 4).

`/bulk/pc` (also `"interface": 4`) has `vid 0 pid 0` and is the external USB-gadget (FunctionFS) path, not Sparrow2.

#### E2. `system/etc/dji.json`, `sdrs_agent_service.configuration.sdrs_log.channel` (dji_sdrs_agent) — **Confirmed**

```
l.2624 "modem_da_log": {"status": 1, "channel": "bulk_single", "buf_size": 524288, "output": ["da_log_store"],
          "bulk_single":{"dev":"/bulk/s2_da", "reconnect":false, "host": true, "recv":true,
                         "vid":"2CA3","pid":"1020","interface":7,"ep_in":"88","ep_out":"08"}},
       "da_log_out":   {"status": 0, "channel": "socket", ... "socket": {"port": 8902}},
       "da_log_store": {"status": 1, "channel": "dls", ...},
       "dump_store":   {"status": 0, "channel": "dump_v1",
          "dump_v1": {"magic_str": "`~!@#$^&Dump Data: ", "file_info_str": "Name: %s", ... "end_str": "^@@^Dump end\n",
          "output": [{"name": "AP_crash.bin",...}, {"name": "CP_crash.bin",...}, {"name": "L1C_crash.bin",...}, {"name": "DSP_crash.bin",...}]}},
l.2644 "sdr_dump": {"status": 0, "channel": "bulk_single", "buf_size": 524288, "output": ["dump_store"],
          "bulk_single":{"dev":"/bulk/s2_sdrdump", "reconnect":false, "host": true, "recv":true,
                         "vid":"2CA3","pid":"1020","interface":6,"ep_in":"87","ep_out":"07"}}
"uart_log_in": uart /dev/ttyS1 921600 -> uart_log_store   (second modem log path, not USB)
```

Code in `system/bin/dji_sdrs_agent` (symbols not stripped, r2 `aaa`):
- `sym.sdrs_bulk_single_channel_parse` @ 0x82b0: `cJSON_GetObjectItem(...,"bulk_single")` (0x8300), reads `dev`
  (strncpy 0x20, 0x8460), `host`, `reconnect`, then `strtol(..., 16)` (0x8534 `mov w2, 0x10`; 0x853c `bl strtol`)
  for the hex `ep_in`/`ep_out`/`vid`/`pid`. Log string `0x41c5e` `"sdr_log parse  SUCCESS, pid=0x%x, vid=0x%x, in=%d, ep_in=0x%x, ep_out = 0x%x"`.
- `sym.sdrs_bulk_single_channel_read` @ 0x8a98 -> `bl sym.imp.duss_hal_bulk_read` (0x8b04): receive-only log sink.
- Other sdrs_log back ends present but not configured for 2ca3:1020 here: `sdrs_bulkmt_channel_active`
  (`usbpri_host_open_device` 0xa59c, `usbpri_host_claim_interface` 0xa62c), `sdrs_bulk_v2_channel_active`
  (`usbpri2_open` 0x950c), `sdrs_bulkmt_v2_channel_active` (`usbmc_multich_chn_register` 0xb718/0xb780).
  Strings: `0x41a8f "SDRS Log Open bulk, ep_in: 0x%02x, ep_out: 0x%02x, vid: 0x%04x, pid: 0x%04x, interface: 0x%02x"`,
  `0x41a5e "usb:v%04Xp%04X%*33s%02X"` (modalias parse incl. interface number).
- `sa_relay` (`sa_relay_bulk_channel_create` @ 0x19b68 -> `usbpri2_open` 0x19bb8, "stream bulk channel creat success")
  reads a `"relay"` JSON domain (`sa_relay_dev_init` 0x18514). No `relay` domain exists in dji.json, so it is
  inactive on this product. **Confirmed** (absence in config).

Device state matches: if7 claimed (status 1), if6 free (status 0).

#### E3. Liveview pipes (dji_media_server) — **Confirmed** (config + loader chain)

`system/etc/latency_first_lvpipe.json` l.55, node `OMX.dji.video_reader.wlvdec` (role source, 1920x1080, YUV420SP out):
```
"url": "{\"wl_port_id\":0,\"usb_ep_in\":132,\"usb_ep_out\":4,\"usb_vid\":11427,\"usb_pid\":4128,
         \"usb_interface\":3,\"usb_recv_len\":2040,\"input_fmt\":\"h265\",\"vdec_disp_async_mode\":false}"
```
`system/etc/secondary_liveview_pipe.json` l.25, same node type (640x360) -> `iv_renderer.yuv.mdc_sender` `secondary_liveview_chn`:
```
"url": "{\"wl_port_id\":1,\"usb_ep_in\":129,\"usb_ep_out\":1,\"usb_vid\":11427,\"usb_pid\":4128,
         \"usb_interface\":0,\"usb_recv_len\":2040,\"input_fmt\":\"h265\",\"vdec_disp_async_mode\":false}"
```
Loader chain:
- `system/bin/dji_media_server` string `0x20ad3 "libWorkModeLiveview.so"` (dlopen list, with "Library: %s, dlopen success").
- `system/lib64/libWorkModeLiveview.so` strings `0x43470 "/system/etc/latency_first_lvpipe.json"`,
  `0x43496 "/system/etc/secondary_liveview_pipe.json"`; class `dji::LiveviewObjectSecondary`.
- `system/lib64/libOmxWlVdecSource.so` parses `wl_port_id`, `usb_ep_in`, `usb_ep_out`, `usb_vid`, `usb_pid`, `usb_interface`,
  `usb_recv_len`; log `0x1614e "port %d ep_in %d ep_out %d vid %d pid %d interface %d wl_md_enable %d usb_recv_len %d input_fmt %d ..."`;
  imports `duss_wl_recv`, `duss_wl_recv_on`, `duss_wl_recv_off` (exported by `libduml_frwk.so`, which also exports
  `wl_prot_usb_create`, `wl_prot_usb_multi_chn_create`).

`system/etc/wlm_cfg.json` l.511-514, `wl_manager_library.modules."0x1c07"` (`module_name: media_server`):
```
{"type": "usbv2", "host": true, "ion": false, "vid": "2ca3", "pid": "1020", "interface": 3, "ep_in": "84", "ep_out": "3", "reconnect": true, "reinit_times": 100},
"data0": {"header_type": "6D", "fusion_version": "v2", "wl_data_type": "liveview1", "link_sdr": {"enable": true, "input": 0}, ...}
```
`libwlm.so` (`libwlm_usbv2_channel_*`) registers it through `usbmc_multich_chn_register`
(`0x3efb5 "usbmc_multich_chn_register send SUCCESS, PIDVID:0x%X,0x%X, if:%d, port:0x%X,0x%X, ch:%d ..."`): the interface
is a multi-channel (usbmc) stream pipe, framed with DJI wireless headers (`6D`, `video_6d_header_check` in `libwlm_liveview.so`).

**Inferred:** if0/if3 were not claimed in the on-device snapshot because no liveview pipe was running (no air unit
linked / no liveview mode). They are opened by `dji_media_server`, which did not hold `/dev/bus/usb/002/002`.

#### E4. Negative search for if1, if2, if5, if10 — **Confirmed** (no reference)

- `grep` over all of `system/` and `vendor/` for `"interface": 1|2|5|10`, `usb_interface`, `ep_in` = 130/131/134/139 or
  "82"/"83"/"86"/"8b": the only hit is `wlm_cfg.json` l.601 (`lte_service` 0x0e06):
  `{"type": "usbv2", ..., "vid": "2ca3", "pid": "5002", "interface": 10, "ep_in": "8b", "ep_out": "0a", ...}`.
  PID 0x5002 is not the Sparrow2 PID (0x1020) and is not on the bus (`usb_bus.txt`: only 2ca3:1020 on 2-1).
- Files that contain `2ca3`/`1020`/`4128` with an interface: only `dji.json`, `dji_bb_dls.json`, `wlm_cfg.json`,
  `latency_first_lvpipe.json`, `secondary_liveview_pipe.json`. No binary embeds a Sparrow2 interface number.
- `test.json` `/bulk/e1e` uses `"pid": 31, "interface": 4` (a different DJI device, test config), not Sparrow2.
- **Inferred:** if1/if2/if5/if10 are spare/reserved data pipes in the Sparrow2 USB composite (same "HS/SS-Data"
  class), maybe used by other products that share the modem firmware (`multi_type_list` lists 9 air-unit types) or
  by factory/AMT modes. Nothing in this AP image opens them.

#### E5. What "MA" means — **Inferred only**

- The string "MA Channel" is not in any AP file (it is the USB string descriptor from the modem firmware).
  The Sparrow2 images (`vendor/modem_firmware/sparrow2/*.img`, magic `IM*H`) do not contain it in clear (ASCII or
  UTF-16), so they are compressed or encrypted.
- Both "MA Channel" interfaces (0 and 3) are exactly the two that the AP uses as **wireless video ports**
  (`wl_port_id` 1 and 0, H.265). All DUML/log/dump/file pipes are on "HS/SS-Data Channel" interfaces.
- `libwlm.so` has a separate channel type `ma` (`libwlm_ma_channel_create/read/write`, "CHANNEL_MA: ma, get tx pkg",
  "mmap fail", "release pkt") that opens a char device and exchanges mmap'd packets, used for liveview data on other
  products. No `"type": "ma"` channel is configured here and no `/dev/ma*` exists in the file_contexts.
- Best reading: **MA = the modem's media (liveview stream) access port**, a packet/stream class optimised for
  video, as opposed to generic "HS/SS-Data" bulk pipes. Alternative readings ("MAC-layer channel", "main") cannot be
  ruled out. No string spells it out.

#### E6. Related, not Sparrow2

- `usb_bulk_raw` services (`init.e3t.usb.rc`) and `/dev/usb-ffs/bulk*` = external USB gadget, not the radio.
- `libewbsp_usbeng.so`, `lib_usb_transfer.so` (`usb_bulk_host_*`, `usb_bulk_slave_*`): generic bulk helpers; no
  Sparrow2 interface numbers inside.
- `test_sparrow2_link.sh`: DUML ping to target 28 idx 1 ("S2_USB0") and target 25 idx 2 ("S2_UART1") through
  `dji_mb_ctrl`. **Inferred:** "S2_USB0" is the DUML path over `/bulk/s2` (iface 4).

## Q2. Capture, scan, AMT and debug features

Scope: static read only (strings, rabin2, llvm-objdump, xz-decoded `.gnu_debugdata` MiniDebugInfo symbol tables). No binary was run.
Root `fs/` = `~/Documents/Pedro/goggles3-analog-sdr/goggles3-backup/analysis/2026-12-04/fs`.
Work files: `/private/tmp/claude-501/s/020520739215/scratchpad/q2s/` (string dumps, disassembly, extracted symbol ELFs).

### 0. Short answer

- **No** AP-side string, symbol, config key or script names IQ capture, ADC dump, FFT, sweep, CW/tone TX, test pattern or RF loopback. Searched: `dji_amt`, `amt_test_cmd`, `libamt_util.so`, `dji_wlm`, `libwlm*.so`, `dji_sdrs_agent`, `dji_sys`, `dji_mb_ctrl`, `wlm_share_info_dump`, `wlm_mid_info_dump`, `duss_shell`, `sdr_shell`, all `libduml_*.so`, `libapp_util.so`, `dji_glasses`, all `system/bin/*.sh`, the SDRH blobs. **Confirmed (negative)**. Any such feature would be in the encrypted modem firmware (`cp.img`/`dsp.img`/`l1c.img`), which is out of reach.
- The closest real features: (a) a **per-frequency signal-strength report** (coarse RSSI "spectrum") from the modem, (b) the **modem text shell**, (c) a **modem register/memory read** command, (d) **modem-to-AP file/dump channels**, (e) the **AMT state** of the modem.

### 1. Addressing used below (Confirmed)

`dji_mb_ctrl -R diag -g <host_type> -t <host_index> -s <cmd_set> -c <cmd_id> <hex payload>` (usage string at `dji_mb_ctrl` 0x3519, getopt `hirb:g:t:S:s:J:R:c:a:q:01:2:3:4:5:6:7:8:o:m:` at 0x336f).
From `system/etc/wlm_cfg.json` lines 10-22: `sdr_agent_host_id 0x0e00` (modem itself = `-g 14 -t 0`), `sdrs_agent_host_id 0x0e04` (`-g 14 -t 4`), `local_wlm_host_id 0x0e07` (`-g 14 -t 7`), `peer_wlm_host_id 0x0907` (air unit). `sdr_shell peer` uses `-g 9` (air side).

### 2. Leads ranked by promise for raw IQ / spectrum

| Rank | Lead | What it gives | Status |
|---|---|---|---|
| 1 | Modem text shell `0x09/0x55` sub `0x0064 0x0018` (`sdr_shell`) | Unknown command list inside modem; only place a hidden capture command could live | Path **Confirmed**, content unknown |
| 2 | SDR signal-strength subscribe `0x09/0x1A` + report `0x09/0x1B` | List of (frequency, signal strength) = coarse RSSI per channel | **Confirmed** |
| 3 | Modem register read `0x09/0x2C` | 32-bit read at an address (peek) | Use **Confirmed**, meaning **Inferred** |
| 4 | Modem-to-AP file and dump channels (`0x00/0x23`, `0x00/0x1F`, USB if6/if7/if8) | Transport for big blobs from modem | **Confirmed** transport, use for IQ **Inferred/none** |
| 5 | Modem AMT state (CPS = 0x06) + `amt.bin` | Factory RF mode exists in modem | **Confirmed** state, commands unknown |
| 6 | Other HDLink pushes (`0x09/0x40` chnl stat, `0x09/0x08`, `0x09/0xA6` scan, `0x09/0xB9`) | Link-quality / DJI-transmitter scan, not spectrum | **Confirmed** |

### 3. Evidence per lead

#### 3.1 Modem text shell (rank 1)
- `system/bin/sdr_shell` (sh script): `v1_sender -g $host -t 0 -s 0x9 -c 0x55 00640018$data`, `data = hex("<text>\r")`, reply hex after line `Resp message`. `peer` -> host 9. **Confirmed**.
- `cmd_set 0x09 / cmd_id 0x55` is a multiplexed "autotest" command. Known sub-commands (first 2 bytes of payload), all **Confirmed** from scripts:
  - `0000` reset modem reverse mode, `0001` reboot modem, `0002` get CP state (`modem_info.sh`).
  - `004302` temperature, `004303` VDD_CORE/DBB current (`modem_info.sh`).
  - `0064 0005 <idx<<5|target> <set> <id>` forward a v1 ping to S2 sub-targets `S2_USB0` (28/1) and `S2_UART1` (25/2) (`test_sparrow2_link.sh`).
  - `0064 0018 <text>\r` text shell (`sdr_shell`).
  - `006E 0001` / `006E 0000` handled by `dji_sdrs_agent` (`-t 4`), not the modem: `sa_event_autotest` only accepts sub-cmd `0x6E` (`cmp w22,#0x6e` at 0x1cd70, else resp_err 0xE3) and logs `[autotest] set disable_heartbeat %d` (str 0x471ad). Used by `wlm_cfg.json` lines 487/492 around liveview tests. **Confirmed**.
- The modem's shell command list is not in any AP file. Earlier attempt (`sdr_shell_help.txt`) returned `cmd help no response` because SELinux blocked the tool. **Inferred**: a `help` reply is the only way to learn whether a capture/dump command exists.
- Handler name for `0x09/0x55` in `dji_sdrs_agent` is `sa_event_autotest` (fn 0x1ccbc; table slot 0x73408, see 4.2). **Confirmed**.

#### 3.2 Per-frequency signal strength (rank 2, best "spectrum" today)
- `libapp_util.so` `HdvtManager::subscribeSignalStrengthReport(bool, unsigned short)` at 0x210b3c: `mov w8,#0x1a; movk w8,#0x9,lsl #16` -> msg id `0x0009001A` (cmd_set 0x09, cmd_id 0x1A), target `orr w9,wzr,#0xe00` (modem 0x0e00), 3-byte payload `{1, interval_lo, interval_hi}` then `duss_event_send` (0x210d58). Log: `HdvtManager:to subscribe sdr signal strength report with interval %dms, %s, %dMbps, %s` (0x30148b), mode strings `AUTO`/`MANUAL`, band strings `5.8G`/`2.4G`/`DUAL`. **Confirmed**.
- Report handler `HdvtCmd::handleCmdReq` (0x20cf10) switches on cmd_id: `0x1B` -> `HdvtManager::modemSdrSignalStrengthCb` (0x2117a8). Logs: `got sdr signal strength report, num %d` (0x2fd77d), `%dth frequence %d signal strength %d` (0x2fd7c7), `auto mode, sdr signal strength report dropped` (0x2fd65a), and `not got ack of v1 command 0x09 0x0D, and 0x09 0x1B cannot be credible ...` (0x2fd6fa). **Confirmed**.
- Meaning: the modem can measure power per channel/frequency and push a list. This is a coarse RSSI scan, not IQ, and only over the modem's own channel plan (only shown in MANUAL mode). **Inferred**: it cannot demodulate analog FM, but it could show if an analog VTX is on a channel.
- Related: `modemSetChannel(unsigned short)` 0x219b88 (`vt_config set chnl_nf %u`), `modemSetBand`, `modemSetBandwidth`, `configHamFrequency` (reads `/factory_data/ham_cfg_support` or `/mnt/media_rw/sdcard0/ham_cfg_support`). **Confirmed** strings.

#### 3.3 Modem register read (rank 3)
- `system/bin/test_sparrow2_hw_ver.sh` and `test_sparrow2_link.sh`: `dji_mb_ctrl -S test -R diag -g 14 -t 0 -s 9 -c 0x2c 544D190500000000`; the script reads 4 reply bytes (`$9..$12`) as board id. **Confirmed**.
- Payload as little-endian = address `0x05194D54` + `0x00000000`. **Inferred**: `0x09/0x2C` is a generic 32-bit register/memory peek (the "mem_read" you asked about). Unknown if other addresses are allowed or if a write twin exists. Bandwidth (4 bytes per DUML round trip) is far too low for live IQ, but it could read status/ADC registers.

#### 3.4 Modem-to-AP file and dump channels (rank 4)
- USB interface map (`modem_usb_interfaces.txt` + `system/etc/dji.json` 2600-2650 + liveview pipe JSONs), **Confirmed**:
  - if0 "MA Channel" ep 0x81/0x01: secondary liveview, `input_fmt h265` (`system/etc/secondary_liveview_pipe.json:25`).
  - if3 "MA Channel" ep 0x84/0x03: main liveview, `input_fmt h265` (`latency_first_lvpipe.json:55`, `wlm_cfg.json:514` module 0x1c07 media_server).
  - if4 `/bulk/s2` v1 commands; if6 `/bulk/s2_sdrdump` (`sdr_dump`, `"status": 0` = disabled, format `dump_v1`, magic ``"`~!@#$^&Dump Data: "``, end `"^@@^Dump end\n"`, files `AP_crash.bin`, `CP_crash.bin`, `L1C_crash.bin`, `DSP_crash.bin`); if7 `/bulk/s2_da` modem debug log -> `/blackbox/.../sdrs/S2Whole*` (active); if8 `/bulk/s2_remotefile`; if9 `/bulk/e3t_sys-s2_hs`.
  - "MA Channel" = the video stream ports (encoded H.265), **not** memory access. `libwlm.so` also has an unused `libwlm_chnl_ma.c` channel type (mmap tx/rx packets on a char device, strings 0x3e677-0x3e93c); no config on this device uses it. **Confirmed** (config), meaning of "MA" **Inferred** (media).
- `dji_sdrs_agent` file pull: `0x00/0x23 sa_event_file_recv_req` writes `/data/<name>.<timestamp>` (str 0x46fe5, 0x47011); `0x00/0x1F sa_event_get_file_data_resp` (`sa_file send to 0x%x masg 0x001f fail`, 0x46c09). **Confirmed**. **Inferred**: this is how a modem-side capture file would reach the AP, if the modem can make one.
- `0x00/0x2A sa_event_amt_nvram_rw`: `R/W: %d name: %d-%d %d@%d offset: 0x%x len: %d` (0x46749); reads/writes modem NVRAM files (rf_nvram, cp_nvram). **Confirmed**.

#### 3.5 AMT (factory) mode (rank 5)
- Modem CP state `06` = `AMT` (`modem_info.sh parse_cps`, reply of `-s 9 -c 0x55 0002`). Modem mp_state from version reply byte 14: `00` engineering, `80` factory, `c0` product (`modem_info.sh get_version`). **Confirmed**. How to enter modem AMT: not found on AP side. **Inferred**: a modem-internal command, maybe via the shell.
- `vendor/modem_firmware/sparrow2/amt.bin`: SDRH, section type 0x21, load addr `0x73005000`, size `0x68800`, entropy ~0 (almost all zeros, only a small table at the start); no strings. `pwr.bin` 0x22 @0x73000000, `rf_nvram.bin` 0x20 @0x73002800, `ipc.bin` 0x1e @0x61000000, `cp_nvram.bin` 0x1d @0x61000800. **Confirmed** header values. **Inferred**: amt.bin is an AMT parameter/work area, not code.
- AP-side `dji_amt` (service `dji_amt`, started by `setprop dji.amt_service 1`, `system/etc/init/dji_amt.rc`) is a **factory script runner + SN/OTP/secure-debug tool**, not an RF tool. Gating: `/proc/cmdline mp_state=engineering|factory|production` (str 0xe5d8-0xe640), files `/data/dji/cfg/in_factory`, `/data/dji/cfg/in_factory_oneshot`, `/data/sysmode_factory`. Script whitelist `AMT_E3T_ZV902_WHITELIST_CONFIG` (`script_whitelist` @0x33098) holds only board tests (`test_sparrow2_link.sh`, `test_sparrow2_hw_ver.sh`, `test_reset_s2_link.sh`, `gfsk_info.sh`, `test_wifi.sh` ...); no RF capture script. **Confirmed**.
- `dji_amt` handler table (cmd_set 0, table base 0x30240, 0x18-byte entries, from relocs + MiniDebugInfo): `0x01 sys_amt_ver_get`, `0x23 sys_amt_file_recv_req_proc`, `0x24 sys_amt_file_send_proc`, `0x25 sys_amt_file_trans_result_proc`, `0x32 sys_amt_onetime_verify_command_general`, `0x36 sys_amt_security`, `0x44 sys_amt_factory_mode_handle`, `0x50 sys_amt_set_serial_number`, `0x51 sys_amt_get_serial_number`, `0x90 sys_amt_audio_factory_test`, `0xE0 ..secure_debug_internal_notify`, `0xE1 ..generate_auth_msg`, `0xE2 ..check_securedebug_auth`, `0xF4 sys_amt_task_start`, `0xF5 _stop`, `0xF6 _get_result`, `0xF7 _rst`, `0xF8 _get_log`, `0xFE hms_event_cb_set_subscriber`. IDs **Confirmed** by offsets and cross-checks (`0x24:`/`0x25:` log strings, `security command(0x36)` string, `test_audio_factory.sh` uses `-s 0 -c 90`); cmd_set 0 **Inferred**. A second table at 0x31a28 repeats 0x32/0x36/0x44/0x50/0x51/0xE0-E2. `amt_data_trans.sh` builds the 0xF4 payload: 512-byte script name, length, task id, u32 timeout, params.
- `amt_test_cmd`/`libamt_util.so`: efuse/rpmb/key derivation only (`amt_efuse_bit_rw`, `usage: amt_test_cmd rpmb_rw <iter_num>`). **Confirmed** negative for RF.

#### 3.6 Other modem pushes handled on the AP (rank 6)
`HdvtCmd::handleCmdReq` (`libapp_util.so` 0x20cf10), cmd_set 0x09 (**Inferred** set; IDs **Confirmed** from compares):
`0x08 handleModemVTSignalQualityCB`, `0x1B modemSdrSignalStrengthCb` / `modemWM170SdrSignalStrengthCb`, `0x36 codecRatePush`, `0x40 modemSdrChnlStatPush` (`cmd sdr_chnl_stat, msg_len %d is incorrect`), `0x43 handleSDRRole`, `0x86` (sub-type <= 3), `0xA6 modemPushAudienceScanData` (`got %d channels after scan`, `channel %d: ssid 0x%x ... signal_power_level %d` = scan for DJI transmitters, "watch/audience mode"), `0xB9 RCConnectionHandler::handleMultiDevSignalQualityPush`, `0xF8 handleRelayFuncStatusPush`.

#### 3.7 Handler tables in services (for reference)
- `dji_sdrs_agent` (`duss_event_create_client` at 0x1bd90, per-cmd_set table pointers on stack): set 0x00 base 0x70048: `0x00 sa_event_ping`, `0x01 get_device_version`, `0x0B sysreboot` (matches `modem_info.sh sysreboot: -t 4 -s 0 -c 0x0B`), `0x1F get_file_data_resp`, `0x23 file_recv_req`, `0x2A amt_nvram_rw`, `0x41 multi_type_update_ctrl`, `0xFF common_query_device_info`; set 0x06 base 0x71848: `0x76 multi_type_req`, `0x79 multi_type_get_fw_info`, `0x7A aircraft_type_switch`, `0x81 multi_type_switch_fw`, `0x83 ..switch_fw_from_cp`; set 0x07 base 0x724a8: `0x30 set_wireless_country_code`; set 0x51 base 0x72940: `0x1D wlm_pwr_ctrl_set`; set 0x09 base 0x72c10: `0x55 sa_event_autotest`, `0x8F sa_event_inner_msg`. **Confirmed** (two IDs cross-checked against scripts).
- `dji_wlm` (`duss_event_create_client_more_config` at 0x7ea98, 0xEF sets): set 0x51 base 0x181a40 (0x52 entries): `0x01 process_forward_pkt`, `0x02 link_mode_sw_trigger`, `0x03 link_status_report`, `0x06 link_sw_res_sync`, `0x08 link_sw_nego_res_proc`, `0x09 link_switch_test`, `0x0A link_mode_query`, `0x0D receive_debug_control` (only forwards to LTE), `0x0F route_switch_req`, `0x10 get_video_unsmoothy_level`, `0x15 select_target_dev`, `0x18 receive_video_status`, `0x19 modem_onoff_control`, `0x1A service_mode_switch_req`, `0x1B power_ctrl_agt_rpt`, `0x1E rm_recv_local_freq_info`, `0x20 receive_product_conn_sta`, `0x21 test_callback`, `0x22 bind_status_changed`, `0x23 query_status`, `0x27 rtt_stat_anls`. `test_wlm.sh` confirms `0x51/0x02` and `0x51/0x09`. **Confirmed**. All are link-management or throughput tests; none is RF capture. `wlm_lk_ctrl_set_sdr_param` can tell the modem to "silence sdr 5.8G / 2.4G" (str 0x133ac1, 0x1339c6). **Confirmed**.

### 4. False positives (keyword hits that are not RF)
- `libduml_disp_iq.so`, `DUSS_HAL_VENC_MODE_IQ_EVALUATION`, `system/etc/iq/` = display/camera image quality.
- `duss_shell ... capture` = DUML message capture. `dji_mb_ctrl` "Camera Capture" = camera.
- `iwnpi` `cwmin/cwmax` = Wi-Fi contention window.
- `dump_reg.sh` = AP `busybox devmem` reader (AP registers only, not the modem).
- `dji_sdrs_agent` `Capture USB device uevent` = USB hotplug.
- "MA Channel" = video stream USB ports (see 3.4).

### 5. What would settle the open points (needs owner approval, touches the radio)
1. `sdr_shell help` (and `sdr_shell peer help`) once the SELinux block is solved: shows if the modem shell has capture/dump/AMT commands.
2. `0x09/0x1A` subscribe in MANUAL mode and log `0x09/0x1B`: shows frequency grid and RSSI units.
3. Read existing `/blackbox/flight*/sdrs/S2Whole*` and `SDRUART-*` logs (read only): modem debug text may list shell command names.

## Q3. DUML address and format of the Sparrow2 shell

Root: `analysis/2026-12-04/fs`. Static reading only. No binary was run.

### Short answer

- **The address in `sdr_shell` is already the right one.** `-g 14 -t 0` = host `0x0e00` = type 14 `vt_gnd`, index 0.
  This is the local Sparrow2 (S2). The stock tools use this same address for many other S2 commands (version,
  CP state, boot-pin test). The `-1002` error was not a wrong address.
- **`-1002` means "no ack before the timeout".** The message was routed and sent out. The S2 did not answer within
  6 s.
- **`28/1` and `25/2` are not S2 addresses.** They are peers that the S2 is told to *ping* (dji_sys `0x1c01` over the
  S2's USB0 link, and `0x1902` over the S2's UART1). So they must not be used as the shell target.
- Message format: DUML v1, cmd_set `0x09`, cmd_id `0x55`. This is one "S2 debug" command with a sub-command in
  the payload. `00 64` = sub-command 0x64 (forward/debug), then a 16-bit operation code: `00 18` = shell text,
  `00 05` = link probe. **`0x0018` is not a length** (the text is 6 bytes). It is an operation id (Inferred).

### Evidence

#### A. Host addressing

| Claim | Status | Evidence |
|---|---|---|
| `-g` = receiver type, `-t` = receiver index, `-s` = cmd_set, `-c` = cmd_id, `-o` = timeout, `-S/-R` = service/role in dji.json | **Confirmed** | `system/bin/dji_mb_ctrl` usage string @0x3519: `[-S service_in_json] [-R role_in_service][-m target_machine] [-g target_type] [-t target_idx] ... [-s cmd_set] [-c cmd_id] [-a attrib] ... [long_hex_data] [-o timeout]`; getopt string @0x336f `hirb:g:t:S:s:J:R:c:a:q:01:2:3:4:5:6:7:8:o:m:` |
| Host id printed by dji_mb_ctrl = `type<<8 \| index` (16 bit), msg_id = `cmd_set<<16 \| cmd_id` | **Confirmed** | `send_one_msg` printf @0x2b6c, format @0x3a23 `...to machine %#x host %04x, msg_id: %08x`; device log (FINDINGS §7): `-g 14 -t 0 -s 9 -c 0x55` → `host 0e00`, `msg 00090055` |
| Sender for `-S test -R diag` = host `0x1e07` (type 30 `test`, index 7); machine 0x900 | **Confirmed** | dji.json line 2219 `"diag": {"host": "test", "index": 7`; dji.json line 207 `"machine_id": 2304` (0x900); flock name `/tmp/dji_mb_ctrl_0x9001e07.flock` (machine<<16 \| host, `bfi w21,w24,0x10,0x10` @0x1aec) in sdr_shell_help_direct.txt |
| On-wire v1 address byte = `type \| index<<5` (0x0e00 → 0x0e; 0x1e07 → 0xfe) | **Inferred** (standard DUML v1). The script form is **Confirmed**: test_sparrow2_link.sh line 17 `$((${index[$i]}<<5 \|${target[$i]}))` |
| Type names: 9 = `vt_air`, 14 = `vt_gnd`, 25 (0x19) = `imu`, 28 (0x1c) = `glass`, 30 (0x1e) = `test` | **Confirmed** | dji.json route keys are `<type hex><index hex>`: `"e0": {"target": "vt_gnd", "index": 0` (l.1458), `"90": "vt_air"` (l.1364), `"192": "imu"` (l.1603), `"1c1": "glass"` (l.1146), `"1e7": "test"` (l.1110) |

#### B. Routing of `0x0e00` (the S2)

| Claim | Status | Evidence |
|---|---|---|
| `test/diag` (dji_mb_ctrl) sends `e0` to dji_sys (glass index 1) | **Confirmed** | dji.json l.2232-2233 `"e0": {"target": "vt_gnd", "index": 0, "channel": "local", ... "local": {"direct_host": "glass", "index": 1}}` |
| dji_sys (`system_service`, host glass/1 = `0x1c01`) sends `e0`, `e1`, `e2` over USB bulk `/bulk/s2`, radio USB `2ca3:1020` interface 4, ep_in 0x85, ep_out 0x05 | **Confirmed** | dji.json l.1178 `"host": "glass", "index": 1`; l.1458-1460 `"e0": {"status": 0, "target": "vt_gnd", "index": 0, "channel": "bulk", "protocol": "v1", "route_control": {"auto_switch": 1, "uevent_path": "/sys/bus/usb/devices/2-1"}, "bulk": {"dev": "/bulk/s2", ..., "ep_in": 133, "ep_out": 5, "vid": 11427, "pid": 4128, "interface": 4}}`. Matches FINDINGS §7 (if4 claimed by dji_sys). |
| The reply path back to `0x1e07` exists in dji_sys | **Confirmed** | dji.json l.1633 `"1e7": {"target": "test", "index": 7, ... "direct_host": "test", "index": 7}` (system_service table) |
| `0x0e00` answers stock commands, so it is the live S2 | **Confirmed** (by script use) | test_reset_s2_link.sh l.5: `dji_mb_ctrl -R diag -o 1000000 -g 14 -t 0 -s 0 -c 01` → "Abnormal, S2 not running" if no reply; modem_info.sh `get_version` `-g 14 -t 0 -s 0 -c 1` (AP/CP version), `cps` `-g 14 -t 0 -s 9 -c 0x55 0002`, `ping gnd` `-g 14 -t 0 -s 0 -c 1 -0` |
| `peer` in sdr_shell = `-g 9` = `vt_air` index 0 = air-unit modem, over the radio link | **Confirmed** (script) / route via `/bulk/s2` **Confirmed** dji.json l.1364 `"90" ... "bulk": {"dev": "/bulk/s2"` |
| "pigeon" = host 14 index 1 (`0x0e01`), used for time sync and heartbeat, not for the shell | **Confirmed** | dji.json l.213 `{"name": "pigeon", "host": 14, "index": 1}`; l.2649 `"heartbeat": {... "rec_type": 14, "rec_index": 1}` |

So the FINDINGS §7 guess "sdr_shell targets the old Pigeon address" is **not supported**: `0x0e00` is the
address that all current S2 tools use. (Pigeon is `0x0e01`.)

#### C. What `-1002` means

| Claim | Status | Evidence |
|---|---|---|
| `-1002` (`-0x3ea`) = timeout waiting for the ack, after a successful send | **Confirmed** | `libduml_frwk.so` `duss_event_send_sync_v2`: after `duss_event_sync_ack_wait_identify` @0x10e8b0, `cmn w21, 0x3ea` @0x10e8e8 → log string @0x1fc0d7 `[LINK_DEBUG-EVENT_SEND-WAIT_LIST] Timeout to wait ack. Detail: seq_id=%d message=0x%08x ...`, then `mov w21, -0x3ea` @0x10e94c. Other errors use different codes (-0x3e9, -0x3eb, -0x3ee). |
| Default timeout = 6 s when `-o` is not given | **Confirmed** | main @0x15f0 `mov w8,-1; str w8,[var_5ch]` (default); one getopt case does `atoi(optarg)` → `[var_5ch]` @0x180c; `send_one_msg` @0x2c50-0x2c5c `cmp w21,0; mov w8,0x5b8d80; csel w2,w8,w21,lt` → 6 000 000 µs if negative |
| Unit of `-o` = µs | **Inferred** (6 000 000 default; scripts use `-o 1000000` for ~1 s) |
| Why no ack: the S2 firmware did not reply to sub-op `0x64/0x18`. Possible causes: the shell handler is not in this product build (modem_info.sh `mp_state` engineering/factory/product), or it needs a mode, or it is only for "peer" | **Inferred**. The handler is inside the S2 `ap.img`/`cp.img`, which are signed and encrypted (FINDINGS §1), so it cannot be read. No AP-side binary (dji_sys, dji_sdrs_agent, dji_wlm, dji_amt, libs) has a string for a shell/CLI handler for 0x09/0x55; dji_sys only routes by address (dji.json). `grep -rla "sdr_shell"` finds only `system/bin/sdr_shell`. |

#### D. Payload of cmd 0x09/0x55

All uses found (every caller is a shell script; `-s 9`/`-s 0x09` + `-c 0x55`, receiver `14/0` or `9/0`):

| Script / line | Payload | Meaning in script |
|---|---|---|
| modem_info.sh `reverse` | `00 00` | "reset modem as reverse mode" (write, do not send) |
| modem_info.sh `reboot` | `00 01` | "reset modem as normal mode" (write, do not send) |
| modem_info.sh `cps` | `00 02` | get CP state; reply byte 0 = ret code, 1 = role (UAV/GND/GLASS), 2 = state |
| modem_info.sh `temperature` | `00 43 02` | VDD_CORE temperature (read) |
| modem_info.sh `leakage` | `00 43 03` | VDD_CORE/DBB current (read) |
| test_sparrow2_link.sh l.17 | `00 64 00 05 <addr> <cmd_set> <cmd_id>` with addr `0x3c` (28\|1<<5) and `0x59` (25\|2<<5), cmd `00/01` | "S2_USB0 / S2_UART1 link test" |
| sdr_shell l.17 | `00 64 00 18 <ASCII text>` | shell command, reply = ASCII |

Reading (all **Inferred**, the S2 side is encrypted):

- Byte 0 is always `00`. Byte 1 is the sub-command (`00`,`01`,`02`,`43`,`64`). So `0x0064` = sub-command 0x64 =
  "debug / pass-through" group.
- Bytes 2-3 (`00 05`, `00 18`) = 16-bit big-endian operation id inside group 0x64. They are not lengths:
  `0x0005` is followed by 3 bytes, `0x0018` (24) is followed by 6 bytes (`help\r\n`). They are not a target id
  either: the target is in the DUML header (`0x0e00`), and op `0x0005` carries its own target byte after it.
- Op `0x0005`: the S2 sends a DUML `cmd_set/cmd_id` (here 00/01 = get version) to the address byte that follows,
  through one of its own links. `0x1c01` (glass 1 = dji_sys, reached over S2 USB0) and `0x1902` (imu 2, the MCU,
  reached over S2 UART1). So `S2_USB0` / `S2_UART1` are names of S2 *links*, and 28/1, 25/2 are the far ends,
  not the S2.
- Op `0x0018`: text to the S2 debug console; the reply payload is ASCII (`xxd -r -p` in sdr_shell).
- Text tail: the script comment says "add \r as cmd tail", but `echo "$@\r" | xxd -p` also adds `\n`, so the
  sent bytes were `68 65 6c 70 0d 0a` (**Confirmed**, sdr_shell_help.txt). The intended form is probably `...0d`
  only (**Inferred**).
- Small script bug: in sdr_shell the `peer` branch sets `cmd="$@\r"` but never uses it (**Confirmed**, sdr_shell l.13).

#### E. Other S2 paths seen

- S2 UART0 console/log: `/dev/ttyS1`, 921600 8N1, read by dji_sdrs_agent into `SDRUART-*` files
  (**Confirmed**, dji.json l.2619-2620 `"uart_log_in": {"channel": "uart", ... "uart": {"interface": "/dev/ttyS1", "baudrate": 921600`;
  test_sparrow2_link.sh "S2_UART0 link test" checks `SDRUART-*` size). If the S2 has an interactive console, it is
  most likely on this UART (**Inferred**); it is held open by dji_sdrs_agent.
- S2 DA log: USB if7 (ep 0x88/0x08) `/bulk/s2_da`; S2 dump: if6 (0x87/0x07); remote file: if8 (0x89/0x09); HS
  data: if9 (0x8a/0x0a) `/bulk/e3t_sys-s2_hs` (**Confirmed**, dji.json l.2625, 2645, 1190, 1579).

### Proposed next step (do not run without owner approval)

1. Prove the path first with a read-only command that stock tools use (CP state):
   `dji_mb_ctrl -S test -R diag -o 1000000 -g 14 -t 0 -s 9 -c 0x55 0002`
   If this also gives `-1002`, the problem is the path/permissions, not the shell op.
2. Then the shell `help`, same address, `\r` tail only, longer timeout:

```
dji_mb_ctrl -S test -R diag -o 10000000 -g 14 -t 0 -s 0x9 -c 0x55 0064001868656c700d
```

If step 1 works and step 2 still times out, the S2 build does not serve op `0x64/0x0018` (or needs a mode that is
not known). Do not try other sub-commands: `0000`/`0001` reset the modem.

## Q4. Video path radio -> display, and drawing to /dev/dji_display

Static analysis only. No binary was run. Root: `analysis/2026-12-04/fs/system`.
Helper outputs: `scratchpad/r2/hal_ioctl_decoded.txt` (all 201 `ioctl` call sites in `libduml_hal.so`, decoded).

### Q4.A Radio (Sparrow2, USB 2ca3:1020) -> display

**Answer: USB bulk, read inside `dji_media_server`. Not MIPI-CSI.**

1. **Confirmed** - Main liveview graph = `/system/etc/latency_first_lvpipe.json` (named in `lib64/libWorkModeLiveview.so` strings). Node 0 =
   `OMX.dji.video_reader.wlvdec`, url:
   `{"wl_port_id":0,"usb_ep_in":132,"usb_ep_out":4,"usb_vid":11427,"usb_pid":4128,"usb_interface":3,"usb_recv_len":2040,"input_fmt":"h265","vdec_disp_async_mode":false}`.
   11427 = 0x2ca3, 4128 = 0x1020, ep_in 132 = 0x84. So video = **H.265 over bulk interface 3 (one of the "MA Channel" interfaces), EP 0x84 IN / 0x04 OUT**.
2. **Confirmed** - Second stream (`secondary_liveview_pipe.json`): same component, `wl_port_id 1`, `usb_interface 0`, ep_in 129 (0x81) / ep_out 1, H.265, 640x360. It goes to mdc channel `secondary_liveview_chn`, then into the display sink port 1 (small picture-in-picture).
3. **Confirmed** - Graph edges (latency_first_lvpipe.json): `0 wlvdec -> 1 OMX.dji.video_splitter.yuv`; splitter port1 -> `3 OMX.dji.iv_renderer.yuv.extra_blending` (display sink, NV12 1920x1080, `bufferCount 7`, url has `config_file:/etc/display_frame_rate_map.json`); port2 -> `4 camera_2d.lazymode -> 5 mdc_sender "zv900_liveview_pigeon_chn"`; port3 -> `7 mdc_sender "liveview_wlvdec_chn"` (used by `virtual_front_liveview_pipe.json` for the AR/virtual view). `8 mdc "secondary_liveview_chn" -> 3 port1`. Nodes 2 (gdc) and 6 (mctf) have no edges.
4. **Confirmed** - Who reads the USB:
   - `OMX.dji.video_reader.wlvdec` is in `lib64/libOmxWlVdecSource.so` (strings `OMX.dji.video_reader.wlvdec`, `usb_ep_in`, `usb_interface`, log `WlVdecSource::setChlCfg: usb`). It imports `duss_wl_create_channel / duss_wl_channel_create_codec / duss_wl_recv*`.
   - Those are exported by `lib64/libduml_frwk.so` (`wl_prot_vdec_*`). It links `libusb.so` and imports `libusb_open_device_with_vid_pid`, `libusb_claim_interface`, `libusb_bulk_transfer[_ion|_sg]`, `libusb_bulk_async_transfer*`. Log: `[wl_prot_vdec] create: setup to stream receive, prot_type %d, ep_in %d, ep_out %d, vid %d, pid %d, interface %d; recv_len %d`, plus `usb_recv_task`, `strm_to_vdec_task`.
   - The OMX graph runs in `dji_media_server` (it links `libMediaServerCommon.so`, which has `liveview_controller`, `duss_wl_create_channel`, `usbmc_multich_glb_init`; `libWorkModeLiveview.so` links `libOmxGraph/libMediaPipeBuilder`).
   - **Inferred** - At capture time `if3` was not claimed and `dji_media_server` had no fd on `/dev/bus/usb/002/002`. Best explanation: no drone was linked, so the liveview pipe was not started. Expect `dji_media_server` to claim if0 and if3 when the link is up.
5. **Confirmed** - `dji_sys` uses the same USB device for control/data, not video: `etc/dji.json` lines ~1183-1335: `/bulk/s2` = if4 (ep 0x85/0x05), `/bulk/s2_remotefile` = if8 (0x89/0x09), `/bulk/e3t_sys-s2_hs` = if9 (0x8a/0x0a). This matches the claimed if4/if8/if9 in FINDINGS section 7.
6. Decoder chain:
   - **Confirmed** - `libduml_frwk.so` imports `wl_codec_vdec_create_api / wl_codec_vdec_recv_api` from `libwl_codec.so`. That lib imports `duss_hal_vdec_decstrm`, exported by `libduml_vcodec.so` (`vdec_open/vdec_start/...`). That links `lib_vc_decoder.so` (strings "VC8000D driver", imports `open/ioctl/mmap/ion_open`). `/dev/hantrodec` is in the `lib_vc_decoder.so` strings. DT node `vc_dec@f3c08000`.
   - **Confirmed** - `libwl_codec.so` also names `/dev/wl_vdec`, `/dev/wl_venc`, `/dev/wl_ion` (DT `wl_dev`), and has the skip-display logic (`skip_disp reason1..4`, GDR/On-demand-I handling).
   - **Inferred** - Hardware decode = VC8000D (hantrodec). Output = NV12 (`YUV420SP`) in ion buffers.
7. **Confirmed** - Display sink: `OMX.dji.iv_renderer.yuv.extra_blending` (also `.yuv.liveview`, `.gfx.liveview`) is in `libOmxLiveDispSink.so`. It imports `duss_hal_display_open / aquire_plane / push_frame / register_vsync_callback / timing_set_sync / output_ctrl`. Logs: `aquire video plane.`, `Disp[%u] push buffer %p, pts %lld`, `Format frame buf(nv12) to black`, plus a "Vsync Ctrl" that locks the panel timing to the drone fps through `display_frame_rate_map.json` (e.g. 59.94 -> `DUSS_DISP_RES_1920X1080_59_9412394HZ`, 50 -> `..._99_946325HZ`, 100.16 -> `..._100_1608644HZ`). `libOmxDispSink.so` = `OMX.dji.iv_renderer.{yuv,rgb}.overlay` (playback, not liveview).
8. **Confirmed** - `/proc/display/plane` has a per-VOP, per-plane `frame cnt:`. DJI's `bin/test_wl_codec.sh liveview 1 <sec> <fps>` reads it to measure "liveview vdec to disp" fps. This is a good read-only check.
9. MIPI path:
   - **Confirmed** - `bin/switch_to_pigeon_mipi.sh` = `busybox i2cset -f -y 1 0x41 0x1 0x1 w`. Nothing in system/ or vendor/ calls it.
   - **Confirmed** - `bin/lib_test_cases.sh` has `linked_to_pigeon_mipi() { mipi_link_test_e2_p1.sh }`, but that script is not in the image. `/dev/dji_video_in` is only attached in `etc/dji.json:282` (`duss_hal_attach_video_in`). The ioctls exist in `libduml_hal.so` (`ioctl_video_in_*`, type 'I', size 432). No liveview pipe json uses a MIPI-RX source, and `libOmxMipiRxSource.so` is in omx_config.json but **not in the image**.
   - **Inferred** - The MIPI path is a factory/legacy leftover (Pigeon/E2 era). The `*_pigeon_chn` names are legacy names. Video from Sparrow2 is USB only.

Summary path: **Sparrow2 -> USB2 bulk if3 EP0x84 (H.265) -> libusb in dji_media_server (libduml_frwk wl_prot_vdec) -> libwl_codec -> libduml_vcodec -> lib_vc_decoder (VC8000D, /dev/hantrodec) -> NV12 ion buffers -> OMX splitter -> libOmxLiveDispSink -> duss_hal_display_push_frame -> ioctl 'D' 0x62 on /dev/dji_display -> LCDC VIDEO0 plane -> DSI -> panels.**

### Q4.B Drawing to /dev/dji_display

**Confirmed** - Every user (test_disp, libdisp_eng.so, libOmxLiveDispSink.so, libOmxDispSink.so, libWorkModeLiveview.so, dji_glasses through libdisp_eng/EW) calls `duss_hal_display_*` in `lib64/libduml_hal.so`. That lib has symbol names `ioctl_disp_*` (`/dev/dji_display` string). `libew_display_test.so` has no display imports.

#### ioctl table (libduml_hal.so, constant loaded into w1 before `bl ioctl`)
All of them are `_IOWR('D', nr, 1056)` = `0xC420_44nn`: one 0x420-byte union argument, memset to 0 before each call. **Confirmed** (r2 `axt sym.imp.ioctl`; call-site addresses in parentheses).

| nr | cmd | HAL function |
|---|---|---|
| 0x00 | 0xc4204400 | ioctl_disp_init (0x77b88) |
| 0x01 | 0xc4204401 | ioctl_disp_close |
| 0x03 | 0xc4204403 | ioctl_disp_get_feature |
| 0x10/0x11 | 0xc4204410/11 | vop_open / vop_close (0x784f4 / 0x7888c) |
| 0x15 | 0xc4204415 | vop_get_vsync |
| 0x16 | 0xc4204416 | vop_set_bkg |
| 0x17 | 0xc4204417 | vop_set_metadata |
| 0x20 | 0xc4204420 | vop_timing_gen |
| 0x21/0x22 | 0xc4204421/22 | vop_s_timing / vop_g_timing |
| 0x23/0x24/0x25 | ... | s_timing_detail / g_timing_detail / s_timing_sync |
| 0x34/0x35/0x36 | ... | port_wait_hpd / mipi_lane_set / mipi_lane_get |
| 0x40-0x48 | ... | panel get_info / set_power / set_brightness / get_brightness / get_power / set_sleep / set_bist / set_high_brightness / get_high_brightness |
| 0x52 | 0xc4204452 | vop_output_src_set |
| 0x54/0x55/0x56 | ... | vop_set_clip / set_rotate / set_pattern |
| **0x60** | 0xc4204460 | **vop_aquire_plane** (0x7a42c) |
| **0x61** | 0xc4204461 | **vop_release_plane** (0x7a698) |
| **0x62** | 0xc4204462 | **vop_push_frame** (0x79f64) |
| 0x63 | 0xc4204463 | vop_pop_frame (0x7a07c) |
| 0x64 | 0xc4204464 | vop_plane_src_set |
| 0x65 | 0xc4204465 | vop_peek_displaying_frame |
| 0x70/0x71 | ... | set_disp_win / set_osd_color |
| 0x72-0x7b | ... | plane crop / blending(0x73) / dimming / peaking / scale(0x76) / tdlut / zebra / hist / fcolor / proc_area |
| 0x7c/0x7d/0x7e/0x7f | ... | set_property / get_property / aod_operation / plane_dither_set |

`ioctl_disp_port_enable` (0x79360) and `ioctl_disp_vop_output_ctrl` (0x7c944): w1 is not a simple constant at the call site (the parser read 0x3 = a register value). Not resolved.
Other drivers in the same HAL (for reference): `/dev/dji_video_in` 'I' size 432 (nr 0x01,0x02,0x10,0x30-0x33). `/dev/dji_vtx` 'V' (nr 0-4). `/dev/dji_v2d` 'V' 0x02 size 5544. `/dev/dji_c2d` 'C'. ion custom `0xc0104906`.

#### push_frame argument (0x420 bytes): **Inferred** from `ioctl_disp_vop_push_frame` (0x79ac8)
Function args: `(ctx, int8 vop_id, int8 plane_id, duss_frame *f, cfg *c)`.
- +0x00 int vop_id. +0x10 int plane_id.
- +0x20 buffer size (`duss_hal_mem_get_size(f->mem @+0x20)`). +0x28 physical address (`duss_hal_mem_get_phys_addr`). +0x98 share handle / dmabuf fd (`duss_hal_mem_share`).
- +0x38 / +0x40 <- f+0x38 / f+0x30 (width/height or the reverse). +0x48 <- f+0xb0.
- +0x4c..+0x80 <- f+0x40,0x4c,0x5c,0x68,0x78,0x84,0x94 (per-plane offset/stride pairs for Y and UV). +0x84/+0x88 <- f+0xa0/f+0xa4.
- +0x8c kernel pixfmt = `get_kapi_fmt_define(f->pixfmt @+0x28)`. +0x90 = f pointer (cookie that comes back on pop/frame-cycle). +0xa0 = "new fmt" flag (pixfmt in 30000..32004).
- So buffers are **ion (physical + shared fd)**, allocated with `duss_hal_mem_alloc` / `fb_mem_alloc_with_info` (libduml_fb). This is not a dmabuf-heap API.

#### IDs and formats (**Confirmed**, test_disp help strings + `etc/disp_auto_test.json` + `etc/gui/*.json`)
- VOP: 0 = LCDC, 1 = LCDC1, 2 = LCDC2. Ports: HDMI, BT, CSI, DSI (+ `DUSS_DISP_PORT_DSI2DSI` used by the GUI). DJI's own tests use **port 7** (`test_disp_init.sh: test_disp -p 7`, disp_auto_test `port_enable "7"`).
- Planes: OSD0..3 = 0..3, **VIDEO0 = 4** (NV12 liveview), **GRAPH0 = 5** (GUI ARGB, `zv90x_gui_disp.json`, blending order 2), **GRAPH1 = 6** (AR home, `zv90x_ar_disp.json`), WRB = 7 (write-back), NBLD = 8. The auto test uses plane 4 = `0_1920_1080_..._nv12` and planes 5/6 = `6_1920_1080_..._argb`.
- Pixfmt (DUSS): 0 YUV8_SP420 (NV12), 2 SP422, 6 RGBA8888, 9 RGB8888, 10 BGR888_I32, 11 ABGR8_I32, 12 RGBA8_I32, 13 BGRA8_I32, 14 RGB565, ..., 40-49 tiled/FBC. The GUI uses `DUSS_PIXFMT_ARGB8_I32`.
- Panel timing: 1920x1080, 59.94 / 100 Hz family (`display_frame_rate_map.json`).

#### Holders (from FINDINGS section 7) and the conflict
`dji_media_server` (8 fds, liveview VIDEO0), `dji_glasses` (GUI GRAPH0), `dji_arhome` (GRAPH1). **Inferred**: `aquire_plane` for a plane that a daemon already holds will fail. So to use VIDEO0, liveview must be stopped first (`setprop dji.media_server 0` stops the service, see `etc/init/dji_media_server.rc`), or another plane must be used.

#### test_disp interactive protocol (**Confirmed**, bin/test_disp strings + main @0x1f6xx)
`Usage: -h, -p/--port_id, -v/--vop_id, -a/-d/-n (auto test v1), -t/-s (auto test v2)`. Main flow:
duss_hal_initialize -> device_open("/dev/dji_display") -> get_feature -> display_open(vop) -> timing_get. **Only if the timing is unset (-1)** does it set 640x480p60 (0x1fe34 / 0x200b4). Then aquire_plane(video) -> register frame-cycle callbacks for planes 0..N -> vsync callback -> **port_enable(port)** -> a loop that reads commands from **stdin** with `fgets`. `test_disp_init.sh` does `test_disp -p 7 < /data/disp_fifo &`, so commands are written as text lines into that FIFO.
Commands (help text): `pushframe $path $plane_id $pixfmt $width $height` - "push frame to a specific plane". `show $color <$pixfmt>` - "show color frame video plane" (colors 0 default, 1 red, 2 green, 3 blue, 4 black, 5 white, 6 pink, 7 yellow, 8 cyan, 9 grey). `stream [PATH] [PIXFMT] [WIDTH] [HEIGHT]` (raw stream, "stream size is not 128 aligned" check). Also `planectrl $plane 0/1`, `enableplane`, `blending ...`, `setorder ...`, `dispwin $plane x y`, `bkg $en r g b`, `showdispframe $plane`, `timing ...`, `exit`.
`test_wl_vdec` / `test_vdec` decode H.264/H.265 **to a YUV file** (usage: `test_vdec -i x.h264 -o out.yuv -f <fmt>`; `test_wl_vdec -i input_strm_file -t null -w 1920 -h 1080 -C yuv420`). Their output is not drawn on the display. Sample streams are in `/vendor/wl_strm/`.

### Simplest offline-derived recipe (NOT run; needs owner OK; it is reversible because a reboot restores everything)
1. Make a test frame on the Mac: NV12 1920x1080 = 3,110,400 bytes (Y plane 1920x1080, then interleaved UV 1920x540). Example: `ffmpeg -f lavfi -i testsrc2=s=1920x1080 -frames:v 1 -pix_fmt nv12 -f rawvideo test.nv12`. Push it to `/data/test.nv12`.
2. Free the video plane: `setprop dji.media_server 0` (liveview stops; GUI on GRAPH0 stays).
3. `mkfifo /data/disp_fifo; test_disp -p 7 < /data/disp_fifo &` (same as DJI's `test_disp_init.sh`). Keep a writer open: `exec 3>/data/disp_fifo`.
4. `echo "show 1" >&3` -> solid red on VIDEO0 (the simplest check). Then `echo "pushframe /data/test.nv12 4 0 1920 1080" >&3` -> our frame on plane 4 (VIDEO0, pixfmt 0 = NV12).
   ARGB variant (over the GUI): plane 6 (GRAPH1), pixfmt 11 or 6, 1920x1080x4 bytes. `dji_arhome` may hold that plane.
5. Check: `cat /proc/display/plane` (the frame cnt goes up). Stop: `echo exit >&3`, then `setprop dji.media_server 1`.
Risks (**Inferred**): if `aquire_plane` fails, a daemon still holds the plane. test_disp does not change the timing when one is already set. Exact `show` defaults (size and pixfmt when you omit it) are not decoded.
