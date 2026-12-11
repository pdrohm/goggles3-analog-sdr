# Goggles 3 — read-only findings for an open analog VRX plugin (2026-12-04)

Method: ADB root (temporary, toolya 07/64), read-only shell commands; offline read of `system.img` and
`vendor.img` from the backup with `debugfs` (no device access). Nothing was written to the goggles.
SELinux is enforcing: the root shell runs as `u:r:su:s0` and cannot see DJI processes, `/proc/modules`,
`dmesg`, or `/dev` listing.

## 1. Radio (the key part)

- The radio baseband is an **internal USB 3.0 device**: `2ca3:1020` "DJI C5", on the internal xHCI
  `f9000000.usb` (bus 2, 5 Gbps). It has 11 vendor interfaces (class ff). 4 of them are claimed by user space
  through `usbfs` (DJI daemon). Every byte between radio and AP passes through user space.
- The radio is **Sparrow2** (DJI SDR). Its firmware is **loaded from the AP at each boot**
  from `/vendor/modem_firmware/sparrow2/` (BROM `2ca3:0040` → `brload bootarea.img`, then fastboot
  `18d1:d00d` → `fastboot flash modem-*`; see `system/bin/modem_ddr_load.sh`, written for the older
  "pigeon" path).
- There is one firmware set per air-unit family: `universal`, `wa020`, `wa030`, `wa140`, `wa233`, `wa520`,
  `wa521`, `wa530`, `wm1695`, `za530_lite`, `za530_pro`. `/cali/sdr/nvram/pigeon_current_type` holds the one
  in use.
- **Code images are signed and encrypted**: `ap.img`, `cp.img`, `dsp.img`, `l1c.img`, `scp.img` start with
  `IM*H`, contain `PRAK`/`TBIE` (signature + encryption key IDs), entropy 8.0 bits/byte. They cannot be read
  or changed without DJI keys.
- **Config blobs are plaintext**: `rf_nvram.bin`, `pwr.bin`, `ipc.bin`, `amt.bin`, `cp_nvram.bin`,
  `share_info.bin` start with `SDRH`, low entropy. Signature status unknown.
- **The modem has a text command shell**: `system/bin/sdr_shell` sends `"<text>\r"` via
  `dji_mb_ctrl -S test -R diag -g 14 -t 0 -s 0x9 -c 0x55 00640018<hex>` and prints the reply. `peer` targets the
  air unit's modem (host 9). Not run (it talks to the radio: needs approval).
- Modem states (from `modem_info.sh`): Idle, Pair, Connected, Loss, CP_ERR, DSP_ERR, **AMT** (factory RF
  test mode), SEARCH, RANDOM_ACCESS, CP_HALT, L1C_ERR. Roles: UAV / GND / GLASS.
- Other radio tools present: `dji_amt`, `dji_sdrs_agent`, `dji_wlm`, `dji_gfsk_agent` (a separate GFSK
  radio over SPI, likely the RC/control link), `test_sparrow2_link.sh`, `wlm_share_info_dump`.
  Factory-only: `burn_otp_sparrow2_0.sh`, `pro_sparrow2_0.sh` (never run these — G4).

## 2. Video path inside the goggles

- `/sys/class/video4linux`: 20 `vdev<...>` nodes + 24 subdevs: `snsr_intf0..2`, `mipi_tx`, `vtx`, `vis`,
  `hum_enc`, raw/yuv pipeline blocks. No `/dev/video*` nodes visible to the su shell (SELinux, or not created).
- Platform blocks: `mipi_rx`/`mipi_in`, `dji_video_in.0`, `video_tx`, `lcdc`, `dsi_host0/1`,
  `soc:pxlw,iris` (Iris6 display processor), `vc_dec` + `hantrodec` (hardware video decoder),
  `h264_enc`, `hevc_enc`.
- `switch_to_pigeon_mipi.sh` = `i2cset ... 0x41 0x1 0x1`: a MIPI switch selects the radio as the video
  source. **Inferred:** decoded or raw video from the radio can reach the AP over MIPI-CSI, not only over USB.
- `/vendor/wl_strm/`: many `wl_i_h264_*` / `wl_i_h265_*` sample streams (wireless decoder test inputs).
- Display test tools: `test_disp`, `test_disp_init.sh`, `dji_media_player`, `test_wl_vdec`.

## 3. External USB-C port

- `f9100000.usb` has **both** a gadget (`udc`) and an xHCI host (`xhci-hcd.2.auto`), plus
  `f910c000.typecotg`. **The port hardware is dual-role.**
- The kernel has the **`uvcvideo`** driver, plus `usb-storage`, `usbhid`, `cdc_*`, `rndis_host`,
  `snd-usb-audio`.
- So "USB UVC analog receiver plugged into the goggles" is **technically possible in the kernel**. Still open:
  how to switch the role to host at runtime (typec/OTG trigger, VBUS supply for the receiver), and whether
  DJI's software keeps the port in device mode.

## 4. Display

- `/dev/dji_display` and `dji_disp_consumer` exist. No SurfaceFlinger, no zygote ("Android NATIVE").
  A plugin must draw through DJI's display interface or the decoder path. `test_disp` is the reference tool.

## 5. What this means for an open-source analog VRX

Two separate projects:

**A. Native (goggles antenna), like Visor.** It needs one of these:
1. A radio mode that outputs raw IQ samples (FM video ~ 20 MHz wide needs ≥ ~20–40 MS/s complex) to the AP
   over USB 3.0 (5 Gbps is enough), then FM demod + sync + display on the AP (4x A55: heavy, maybe with NEON).
2. Or a radio mode where the modem DSP itself demodulates. Impossible for us without DJI keys
   (encrypted DSP code).

The next question is whether option 1 exists. The tools to answer it are `sdr_shell` (help / command list),
the `AMT` factory mode, and reverse engineering of `dji_wlm` / `dji_sdrs_agent` / `libs` for capture or
debug commands. All of these touch the radio, so they need approval first. Changes to the radio firmware are
impossible (signed and encrypted) and also forbidden.

**B. External USB receiver (UVC). OUT OF SCOPE (owner decision 2026-12-04: internal radio and antennas only).** Kept only as a note. It is much more realistic: the kernel already has `uvcvideo`, and the port
is dual-role. It needs: a runtime host-mode switch, power for the receiver, and a display path.
Latency is worse than native analog.

## 6. Radio shell attempt (approved: `help` only)

- `sdr_shell help` and the direct form
  `dji_mb_ctrl -S test -R diag -g 14 -t 0 -s 0x9 -c 0x55 0064001868656c700d0a` both stopped **before sending**.
  SELinux (enforcing) denies the `u:r:su:s0` shell file creation in `/tmp` (`/tmp/sdr_shell.tmp`,
  `/tmp/dji_mb_ctrl_0x9001e07.flock`). `dji_mb_ctrl` exits 255 at `lock_client`. Nothing reached the radio.
- Result: with SELinux enforcing (an owner rule for this phase), the radio shell cannot be used from the ADB shell.
  To go further, one of these is needed: a runtime-only SELinux permissive switch (toolya `selinux permissive`,
  lost on reboot; it is a SELinux change, so it needs an explicit owner decision), or to find a path that the DJI
  domains already allow.
- Desk research on TOZ and Visor: `docs/OPEN_ANALOG_VRX_ANALYSIS.md`. TOZ found no raw IQ path from the modem to the
  AP. Visor's method is unknown. The open lead is the modem USB interfaces 0/1/2/3/5/10, which the stock software
  does not use.

## 7. With SELinux permissive (RAM only, owner-approved, 10:16)

- Set by `busybox devmem 0x17b6649 8 0x00` after a read showed `0x17b6648 = 0x01000100` (selinux_state). After:
  `0x01000000`, `getenforce` = Permissive. Reverts at power-off.
- `sdr_shell help` was sent: `dji_mb_ctrl` → machine 0 host `0e00`, msg `00090055`, data `00 64 00 18 68 65 6c 70 0d 0a`.
  Result: `duss_event_send_sync_v2() error: -1002`: no reply. **Corrected by RE_RADIO_DAEMONS.md:** `0x0e00` is
  the correct Sparrow2 address (Pigeon is `0x0e01`); -1002 = "Timeout to wait ack" (default timeout too short).
  The 28/1 and 25/2 values below are ping fields, not shell addresses. Old text: `test_sparrow2_link.sh` addresses Sparrow2 as target 28 / index 1 (S2_USB0) and target 25 / index 2
  (S2_UART1). No other address was tried (no command guessing).
- Radio USB (`2-1`, `2ca3:1020`): 11 bulk interfaces, class ff/43/01, each 1 OUT + 1 IN, 1024 B max packet.
  `if0` and `if3` are named **"MA Channel"**. The others are "HS/SS-Data Channel".
  Claimed: `if4`, `if7`, `if8`, `if9` (usbfs). **Unused: `if0`, `if1`, `if2`, `if3`, `if5`, `if6`, `if10`.**
- Holders of `/dev/bus/usb/002/002` (radio): `dji_sys` (3 fds), `dji_sdrs_agent` (1 fd).
  Holders of `/dev/dji_display`: `dji_media_server` (8), `dji_glasses` (1), `dji_arhome` (1).
  `dji_camera3` holds the V4L2 pipeline (`video1/3/4/9/12/17/20`, many subdevs).
- `usb_bulk_raw` (×5) serves the external USB gadget FunctionFS (`/dev/usb-ffs/bulk*`), not the radio.

## 8. Next research steps (each needs an owner decision)

1. Offline (no device): reverse engineer `dji_sys` and `dji_sdrs_agent` (from `fs/system/bin`) to learn which
   radio interface carries what, and whether any code path opens the "MA Channel" interfaces or asks for sample capture.
2. Device, read-only: passive read on an unused IN endpoint (needs a host tool on the goggles; it claims an
   interface that DJI does not use; G1).
3. External UVC receiver path (independent of the radio): test the runtime USB host role switch on `f9100000.usb`.

## 9. Radio shell test (owner-approved, 12:25, SELinux permissive in RAM, nothing written)

- `dji_mb_ctrl -S test -R diag -o 1000000 -g 14 -t 0 -s 9 -c 0x55 0002` → reply `00 01 07` (CP state query works; path
  AP → `dji_sys` → if4 → Sparrow2 is proven). Saved: `radio_cp_state.txt`.
- `... -o 10000000 ... -c 0x55 0064001868656c700d` (`help`) → -1002 (no ack) on the AP. Saved: `radio_shell_help.txt`.
- The radio's own log (`/blackbox/flight0353/sdrs/SDRUART-0353-04.log`, copy in `radio_logs/`) explains it:
  `auto test aciton: 0064 from 1e07` → `s2 autotest cmd req case 24` → **`autotest cmd 0x18 isn't in list`**.
  **Confirmed: the text shell (op 0x18) is not in the allowed list of this production modem firmware.** The modem
  drops it and sends no ack. Lead 1 of RE_RADIO_DAEMONS.md is closed for this firmware.
- Side facts from the same log: modem mode `GND`, `cps0=7` (link0 search), `sdr state=6`, MA1/MA2 = video
  stream channels (0 fps, no drone linked), periodic per-channel `CPLOG phy_arg_*` lines, chip and PA temperatures.
- Remaining internal leads (no shell): RSSI subscribe `0x09/0x1A` (coarse per-channel power only, not video);
  `0x09/0x2C` register read (meaning unknown); the AMT factory state (no known entry from AP).
  None of these gives demodulated analog video or raw IQ.

## 10. Status at pause (2026-12-04, afternoon)

- Reports: `RE_RADIO_DAEMONS.md` (USB map, shell address, display ioctls), `RE_MODEM_PATHS.md` (profiles,
  0x09/0x0D channel/band/mode, 0x09/0x1A RSSI, DA channels, ranking). Visor desk research:
  `../../docs/OPEN_ANALOG_VRX_ANALYSIS.md` (update section).
- Closed: modem text shell (fw rejects op 0x18); profile switch (writes /cali and /vendor: G4).
- Next, when the owner continues (each needs a new "sim"):
  1. RSSI, zero custom commands: owner sets Channel Mode = Manual in the goggles menu (router 5 GHz on ch 149–161
     if possible), then read `logcat` for "signal strength" / "frequence" lines from dji_glasses.
  2. Unused modem interface if5: small host tool in /data/local/tmp (RAM only), claim if5, one bulk IN read,
     never write OUT.
  3. DA debug channel if7: compare S2Whole trace logs with and without a 5.8 GHz signal.
