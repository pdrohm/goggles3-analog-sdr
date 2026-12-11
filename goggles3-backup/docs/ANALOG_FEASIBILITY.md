# Analog 5.8 GHz video in DJI Goggles 3: feasibility study

Desk study, 2026-12-04. No device access was used. Safety classes (G0 to G4) are from
`docs/SAFETY_GATES.md`.

Every claim has a tag:

- **[C: source]** = confirmed, with the source.
- **[I]** = inferred (my reasoning, not yet checked on the device).

Source keys:

| Key | Source |
|---|---|
| `getprop` | `device-info/getprop.txt` (owner's unit) |
| `mounts` | `device-info/mounts.txt` (owner's unit) |
| `hostview` | `device-info/usb-host-view.txt` (Mac view of the owner's unit, before ADB was enabled) |
| `cpu` | `device-info/cpu_mem.txt` |
| `GG-LIVE` | ggurov/dji-goggles3-display-unit, `LIVEVIEW_CAPTURE.md` (commit 26b6ea1, 2026-11-28) |
| `GG-AGENTS` | same repo, `AGENTS.md` §7 (local copy in `docs/sources/`) |
| `GG-ROOT` | same repo, `RETAIL_ROOT.md` (local copy in `docs/sources/`) |
| `GG-FW` | same repo, `FIRMWARE_CONTAINERS_AND_DUML.md` (local copy) |
| `NAT` | grom-labs/natartos README and `mods/stream/README.md` |
| `TOOLYA` | grom-labs/toolya README (local copy) |
| `MOONLIGHT` | github.com/fpv-wtf/dji-moonlight-shim README |
| `TINYVIEW` | github.com/t-asano/tinyviewplus README |
| `DJI-FAQ` | dji.com/support/product/goggles-3 FAQ, dji.com/goggles-2/faq, dji.com/fpv/faq |
| `DJI-SPEC` | dji.com/goggles-3/specs |
| `UTS` | unmannedtechshop.co.uk ROTG02 review |
| `FORUM` | forum.dji.com thread-196186, intofpv.com thread-25098 (anecdotes) |

---

## 0. Short answer

- The goggles have **no analog receiver and no AV or HDMI input**. DJI says Goggles 3 does not
  support analog video [C: DJI-FAQ]. So any path needs an external 5.8 GHz receiver.
- **Best path: keep the goggles as a USB *device*, and push frames to them over the ADB link
  that the owner already has.** An external analog receiver feeds a small computer (Mac,
  Raspberry Pi or phone). The computer encodes frames and sends them over USB. A small receiver
  program in `/tmp` (RAM) on the goggles puts the frames on the display. This needs no USB host
  mode, no kernel driver and no permanent change. The transport is proven: natartos "PC Stream"
  already sends JPEG frames from a PC to the Goggles 3 display over ADB [C: NAT].
- The **open problem is the display step**. The only display methods that are proven on the
  Goggles 3 either write `/vendor` (natartos hook, G3, blocked on the active slot) or show a
  single still frame (`test_disp`) [C: GG-AGENTS, NAT]. A RAM-only, fast display method is not
  yet proven. That is the first thing to test.
- **UVC dongle straight into the goggles (USB OTG host) is unlikely.** Everything in the
  owner's data shows a device-only USB port (gadget/configfs, FunctionFS, `sys.usb.controller`
  = a UDC) [C: getprop, mounts]. No sign of host mode, V4L2 or `uvcvideo` is in the data [I].
  It must be checked read-only before anyone buys hardware.
- **Latency:** all USB/network paths add a capture + encode + decode chain. Estimate 60 to
  200 ms glass to glass [I], against about 10 to 30 ms for dedicated analog goggles [I] and
  24 ms for DJI's own digital link at 1080p/100 [C: DJI-SPEC]. **Use it for viewing, a
  spotter view or slow line-of-sight-assisted flight. Not for racing or freestyle.**

---

## 1. Video input options

### 1(a) USB-C OTG host + UVC analog receiver or capture dongle

**Hardware that would be used.** UVC analog receivers (Eachine ROTG01, ROTG01 Pro, ROTG02,
Skydroid UVC receivers) are standard USB Video Class devices. They work on macOS and Windows
with no extra driver [C: TINYVIEW lists ROTG01/01 Pro/02 as "UVC compatible FPV receivers"
on PC and macOS]. Generic USB composite-video (CVBS) capture dongles are also UVC [I]. A UVC
device needs a USB **host** on the other side.

**What the owner's data says about host / OTG support:**

| Evidence | What it shows | Tag |
|---|---|---|
| `sys.usb.controller = f9100000.usb` | The port controller is registered as a gadget UDC (device side). | [C: getprop] |
| `sys.usb.config = acm,adb`, `persist.sys.usb.config = adb`, `sys.usb.ffs.ready = 1` | Android gadget configs only. | [C: getprop] |
| `/config` and `/sys/kernel/config` configfs, FunctionFS mounts `adb`, `bulk`, `bulk1`, `bulk4..6` | Gadget (device) functions. | [C: mounts] |
| Before ADB: Mac saw RNDIS (class 0xE0/1/3 + CDC data), mass storage (8/6/80) and five vendor interfaces (0xFF/0x43) at 480 Mb/s | The stock retail gadget is `rndis,mass_storage,bulk,acm`. | [C: hostview; GG-ROOT §5.1] |
| No property about OTG, `usb_host`, typec role, `vold` host storage (`vold.has_adoptable=0`) | No sign that the product ever uses the port as host. | [C: getprop] / meaning [I] |
| Gadget PID `0x0021` = the goggles acting as a UVC **camera** (gadget `uvc.usb0`) | UVC exists only on the device side. It does not mean the goggles can *read* a UVC camera. | [C: GG-FW, GG-LIVE §2] |
| DJI documents the goggles only as a USB device of a phone, PC or RC Pro | Host role is not a product feature. | [C: DJI-FAQ] |
| `/proc/config.gz` does not exist and `/proc/kallsyms` is empty on this kernel (5.4.123-rt, reported on another G3) | Kernel options must be found by other means. | [C: GG-ROOT §4] |

Many phone SoCs have a dual-role (OTG) controller even when the product does not use host
mode [I]. So host mode is *possible in silicon* but unproven. Even with a dual-role
controller, the product needs: (1) a role switch path (ID pin, Type-C controller or
`usb_role` class), (2) VBUS output (5 V boost) to power the dongle, (3) the host stack in the
kernel (`usbcore`, a host controller driver), and (4) either `uvcvideo` + V4L2 or a user-space
UVC driver (libuvc over `/dev/bus/usb`, which needs only `usbfs`) [I].

**Kernel features needed and how to check them read-only:** see §4 stage 0 (block B). In short:
`/dev/video*`, `/sys/class/video4linux`, `/sys/module/uvcvideo`, `/sys/bus/usb/drivers/`
(`hub`, `usb`, `uvcvideo`), `/sys/bus/usb/devices/usb*` (a root hub = a host controller is
registered), `/sys/class/usb_role`, `/sys/class/typec`, device-tree `dr_mode` [I].

**One more practical problem.** ADB runs over the same USB-C port. If the port becomes host,
the ADB link (and RNDIS) is gone during the test [I]. If the goggles' battery also feeds that
port, a power-pass-through OTG adapter would be needed [I, open question Q2].

**Verdict:** low probability. Check read-only first. If no host controller or role switch is
present, this path is **dead** (adding one means a kernel or device-tree change, which is
**blocked by owner's safety rules**).

### 1(b) Existing AV or HDMI input

- None. "Does DJI Goggles 3 support analog video transmission? No." and there is no HDMI
  port [C: DJI-FAQ; dronexl.co guide]. Goggles 2 also: no analog [C: DJI-FAQ goggles-2].
- Precedent: the older DJI FPV Goggles V1/V2 had a 3.5 mm **AV-IN** jack for an external
  analog receiver [C: DJI-FAQ fpv]. Users reported its latency as higher than analog goggles,
  "sometimes unflyable" on weak signal [C: FORUM, anecdote only, no measurement].

### 1(c) Network path: external receiver + encoder, sent over USB network or ADB

Chain: analog VTX → 5.8 GHz receiver (any cheap VRX with CVBS out, or a UVC receiver) →
capture on a Mac / Raspberry Pi / Android phone → encode (MJPEG or H.264) → USB → receiver
program on the goggles → display.

Transports on the goggles side:

| Transport | Status | Tag |
|---|---|---|
| **ADB stdin pipe** (`adb exec-in` / `adb shell` stdin) | Works today with `acm,adb`. natartos "PC Stream" sends `[u32 size][JPEG]` frames this way. ADB pull reached 25.9 MB/s on a G3. | [C: NAT; GG-LIVE §1] |
| **RNDIS** (goggles `192.168.60.2`, no DHCP) | In the stock config, but stock has no ADB. To get RNDIS **and** ADB together, the documented retail method runs `setprop` as `init` after SELinux was made permissive through `/dev/mem`. | [C: GG-ROOT §5; hostview] |
| **Vendor bulk FunctionFS** (`/dev/usb-ffs/bulk*`) | Present, but DJI services (`usb_bulk_raw*`) own them. On V1/V2 goggles, dji-moonlight-shim read video from the bulk endpoint. | [C: mounts, getprop; MOONLIGHT] |
| **Wi-Fi** | The goggles have Wi-Fi for live sharing; client mode / an open socket is unknown. | [C: DJI-FAQ] / rest [I] |
| **DJI's own UDP 9003 video protocol** (CosmoViewer) | Goes goggles → PC (out, not in). | [C: GG-LIVE §3] |

The ADB pipe is the best choice. It needs nothing new on the device. RNDIS + ADB needs the
SELinux change → **blocked by owner's safety rules**. Taking over the bulk endpoints means
stopping DJI services (G1) and is not needed.

### 1(d) Hardware mod (note only)

A CVBS-to-MIPI CSI bridge (for example an ADV7280-M class decoder) wired into the
pass-through ("real-time view") camera interface could give a low-latency path, like the
analog module bays of HDZero / Walksnail goggles [I]. It needs: opening the goggles, a
matching camera connector, and a sensor driver / device-tree change so `dji_camera3` accepts
the new source [I]. **Blocked by owner's safety rules** (hardware change + kernel/firmware
change). Not studied further.

---

## 2. Display options

### What is known about DJI's display stack

| Fact | Tag |
|---|---|
| The build is "Android NATIVE": no `zygote`, no `surfaceflinger`, no `system_server` in the running service list. Only native DJI daemons (`dji_glasses`, `dji_media_server`, `dji_arhome`, ...). | [C: getprop: `ro.product.model`, `init.svc.*` list] |
| So **no APK / Android app path** and `dumpsys SurfaceFlinger` will most likely fail. | [I] |
| Display: Pixelworks Iris6 bridge; custom DJI display HAL at `/dev/dji_display`; **no fbdev, no DRM**. Planes 5/6 = ARGB UI, plane 4 = video NV12. 1920x1080. | [C: GG-AGENTS §7] |
| `/proc/display/plane` lists planes; `/proc/display/testcmd` can `dumpframe` the live video plane (NV12 1440x1152) without disturbing it. | [C: GG-LIVE §1] |
| `test_disp` (on the device) can show a raw 1920x1080 BGRA frame (8,294,400 B) after `stop dji_arhome; stop dji_glasses`. Used for color bars. | [C: GG-AGENTS "Custom display"] |
| natartos `hook_overlay.so` (LD_PRELOAD into `dji_glasses`) writes a shared frame into the UI DMA-buf at 60 Hz. Doom and PC Stream run this way. Install writes `/vendor` (remount rw). | [C: NAT] |
| Decoded live video uses hardware decode via OMX in `dji_media_server` (`dji.omx.*` props). | [C: getprop] / exact API [I] |
| Panel up to 100 Hz. | [C: DJI-SPEC] |
| Precedent: on V1/V2 goggles, dji-moonlight-shim piped Annex-B H.264 straight into DJI's decoder, 7–14 ms PC→display latency. | [C: MOONLIGHT] |

### Display methods, ranked

| # | Method | Speed | Permanent change? | Status |
|---|---|---|---|---|
| D1 | **Own static binary in `/tmp` that talks to `/dev/dji_display` directly** (same ioctls `test_disp` uses), shows frames on a GFX plane while `dji_glasses` is stopped. | Good, if the ioctls allow page flips. | No (G1: stop/start services, files in tmpfs). | Needs offline reverse engineering of `test_disp` / display HAL from the backup (G0). **Main research item.** |
| D2 | `test_disp` in a loop, one frame per call | Very slow (process start + 8 MB file per frame) [I] | No (G1) | Good for a first "can I show a frame from `/tmp`" check. |
| D3 | **Feed H.264 into the video plane (4)** through DJI's own decoder (ggurov's idea: `dji_mb_ctrl` simulator mode) | Best: hardware decode, like moonlight-shim [I] | No, if a stock tool can do it from `/tmp` input (G1) | Unproven on G3 [C: GG-AGENTS §8 item 7, listed as open]. |
| D4 | natartos overlay hook (proven 60 Hz) | Good | **Yes: writes `/vendor`** → G3, only on the inactive slot | **Blocked by owner's safety rules** on the active slot. A RAM-only variant (start `dji_glasses` by hand with `LD_PRELOAD=/tmp/...`) might work, but SELinux exec rules from tmpfs are unknown [I]. |
| D5 | Android app / SurfaceFlinger | — | — | Not possible: no Android framework [C: getprop]. |

**Where the files live (RAM only):** `/tmp` is tmpfs, 32 MB, rw, and has **no `noexec`**
flag, so a static binary can run from there [C: mounts]. The SD card
(`/mnt/media_rw/sdcard0`) and `/mnt` tmpfs are mounted **`noexec`** [C: mounts], so the SD
card can hold data files (test frames, recordings) but **cannot run programs** [I from the
mount flags]. `/data/local/tmp` is persistent user data (G2), not needed.

---

## 3. Latency estimates

All numbers below except the DJI spec are **[I]** (estimates from typical component delays),
not measurements on this unit.

| Path | Main delays | Estimate glass-to-glass | Use |
|---|---|---|---|
| Dedicated analog goggles (reference) | Receiver + 1 display refresh | ~10–30 ms [I] | Flying, racing |
| DJI digital (reference) | — | 24 ms at 1080p/100 [C: DJI-SPEC] | Flying |
| V1/V2 AV-IN (precedent) | Goggle-side digitize + compose | "about 20–30 ms vs half on analog goggles", "sometimes unflyable" [C: FORUM, anecdotal] | Marginal |
| 1(a) UVC receiver → goggles host (if it ever worked) | Dongle digitize + MJPEG (vendor claims ~100 ms on phones [C: UTS]), CPU MJPEG decode on 4x Cortex-A55 [C: cpu], display compose | 60–150 ms | Viewing |
| 1(c) receiver → Mac/Pi → **MJPEG over ADB** → D1/D4 display | Capture 1–2 fields/frames (17–40 ms), JPEG encode 5–15 ms, USB 2–5 ms, software decode 5–15 ms, plane flip 10–17 ms | 60–120 ms (good case), up to 200 ms | Viewing, spotter, gentle flight with a safety pilot |
| 1(c) with **H.264 into hardware decoder** (D3) | Capture + low-latency encode + HW decode (moonlight-shim shows the transport/decoder can be ~7–14 ms [C: MOONLIGHT]) | 50–100 ms | Same; best of the software paths |
| 1(d) CVBS→MIPI hardware mod | Decoder + ISP + 1–2 frames | ~20–40 ms | Flying (but blocked) |

Other effects: analog NTSC/PAL is interlaced 50/60 fields per second, the panel runs up to
100 Hz → expect judder or tearing unless the frame rate is matched [I]. The capture step
(not USB) dominates; the ADB/USB link is not the limit at 640x480 MJPEG (~3–6 MB/s needed vs
25.9 MB/s measured) [I using C: GG-LIVE numbers].

**Conclusion:** every path that the owner's safety rules allow lands at roughly 3x to 8x the
latency of analog goggles. **Viewing only**, or very gentle flight with line of sight / a
spotter. Not for normal FPV flying.

---

## 4. Staged test plan

Rules for every stage: log each command; one change at a time; stop on any surprise
[C: SAFETY_GATES]. Battery above 50 %.

### Stage 0: read-only checks (G0)

Run each as `adb shell '<command>'`. Save output to the Mac. Remove serial numbers before you
share any output.

**A. Kernel and identity**
```sh
uname -a; cat /proc/version
ls -l /proc/config.gz                 # expected: missing [C: GG-ROOT]
cat /proc/modules                     # = lsmod
lsmod 2>/dev/null
ls /system/lib/modules /vendor/lib/modules /lib/modules 2>/dev/null
cat /proc/cmdline
id; id -Z; getenforce; cat /proc/self/attr/current   # what context the adb shell has
```

**B. V4L2 / UVC / USB host stack**
```sh
ls -l /dev/video* /dev/v4l* /dev/media* /dev/bus/usb 2>/dev/null
ls /sys/class/video4linux 2>/dev/null
ls /sys/module | grep -iE 'uvc|videodev|v4l|videobuf|usb|hcd|dwc|musb'
cat /proc/devices | grep -iE 'video|v4l|media|usb'    # char 81 = video4linux, 189 = usb_device
ls /sys/bus/usb/drivers/ 2>/dev/null                  # look for: hub, usb, uvcvideo, usbfs
ls /sys/bus/usb/devices/ 2>/dev/null                  # usb1, usb2 ... = host root hubs exist
cat /proc/filesystems | grep -i usb
```

**C. USB controller role**
```sh
ls /sys/class/udc; for f in /sys/class/udc/*/state /sys/class/udc/*/current_speed /sys/class/udc/*/is_otg; do echo "$f: $(cat $f 2>/dev/null)"; done
ls /sys/class/usb_role /sys/class/typec /sys/class/extcon /sys/class/dual_role_usb 2>/dev/null
cat /sys/class/usb_role/*/role 2>/dev/null
ls -l /sys/bus/platform/devices/f9100000.usb/ ; readlink /sys/bus/platform/devices/f9100000.usb/driver
ls /sys/bus/platform/devices | grep -iE 'usb|dwc|musb|xhci|ehci|ohci|otg|phy'
cat /sys/bus/platform/devices/f9100000.usb/of_node/compatible 2>/dev/null; echo
find /proc/device-tree -name dr_mode -exec sh -c 'echo "$1: $(cat $1)"' _ {} \; 2>/dev/null
find /proc/device-tree -iname '*usb*' 2>/dev/null | head -40
ls /sys/class/power_supply; cat /sys/class/power_supply/*/type 2>/dev/null
dmesg | grep -iE 'usb|otg|vbus|typec|role|dwc|musb|xhci|ehci|hub|uvc|v4l' | head -100
ls /sys/kernel/debug/usb 2>/dev/null; ls /sys/kernel/debug | grep -iE 'usb|dwc|musb'
```

**D. Display stack**
```sh
ls -l /dev/dji_display /dev/fb* /dev/dri /dev/graphics 2>/dev/null
ls /proc/display; cat /proc/display/plane
ps -A | grep -iE 'dji_glasses|dji_media|dji_arhome|surfaceflinger|zygote|hwcomposer'
getprop | grep -iE 'surfaceflinger|zygote|hwcomposer|gralloc'
service list 2>/dev/null | head -50
dumpsys -l 2>/dev/null; dumpsys SurfaceFlinger 2>&1 | head   # expected to fail: no SurfaceFlinger
ls /system/bin /vendor/bin | grep -iE 'test_disp|mb_ctrl|disp|omx|decod|vsp|cst'
ls /system/lib64 /vendor/lib64 | grep -iE 'omx|vsp|codec|display|disp|gralloc|hwc|iris'
ls /dev | grep -iE 'vsp|jpg|vpu|ion|dma_heap|dji'
find /system /vendor -name 'dji_media_service.json' 2>/dev/null
```

**E. Where code can run, and links**
```sh
mount | grep -E ' /tmp | /data | /mnt | sdcard'
df -h /tmp
ip addr; ip route
netstat -lntu 2>/dev/null || ss -lntu       # is adbd on 5555? (service.adb.tcp.port=5555 in getprop)
cat /proc/meminfo | head -5
```

**F. Offline on the Mac (G0, no device):** from the backup system/vendor images, extract
`test_disp`, `dji_mb_ctrl`, the display HAL libraries and `dji_media_server`; list
`strings`, imported symbols and ioctl numbers. Goal: learn how `test_disp` sets a plane, and
whether `dji_mb_ctrl` has a "feed H.264 from file" mode.

**Go / no-go after stage 0:**

| Result | Decision |
|---|---|
| `/tmp` exec allowed, adb shell context can run a static binary | Go for stage 1. |
| A host controller / root hub, a role switch and (`uvcvideo` **or** `usbfs`) exist | Go for stage 3 (OTG probe). Else **1(a) is dead**. |
| No host stack in kernel | 1(a) dead. Adding it = kernel change → **blocked by owner's safety rules**. |
| `/dev/dji_display` ioctls found offline | Go for D1 in stage 1. |

### Stage 1: non-persistent display tests (G1, explicit "yes" each session)

Everything lives in `/tmp` (RAM). A reboot removes all of it.

1. **Still frame from RAM.** Push one 1920x1080 BGRA test frame (8.3 MB, fits in the 32 MB
   `/tmp`) to `/tmp`. `stop dji_arhome; stop dji_glasses`, run `test_disp` with the frame in
   `/tmp`, look, then `start dji_glasses; start dji_arhome`.
   *Go:* image visible, UI comes back. *No-go:* error or UI does not return → reboot, stop.
2. **Frame rate of D2.** Loop 30 frames with `test_disp`; time it. Expect it to be slow.
3. **D1 prototype.** Static aarch64 binary in `/tmp` that opens `/dev/dji_display` and flips
   frames read from stdin (only after stage 0-F found the ioctls).
   *Go:* ≥ 25 fps at 640x480 scaled. *No-go:* < 10 fps or any display lock-up.
4. **D3 probe.** If `dji_mb_ctrl` (or another stock tool) can decode an H.264 file into
   plane 4, test it with a short file in `/tmp`, no drone linked.
   *Go:* video shows on the video plane.

### Stage 2: end-to-end analog test over ADB (G1)

1. Hardware: cheap analog VTX + camera on the bench; a UVC receiver (ROTG01/02) **or** any VRX
   with CVBS out + a USB composite capture dongle, plugged into the **Mac** (or a Raspberry Pi
   / Android phone).
2. Mac side: `ffmpeg -f avfoundation -i <device> -vf scale=... -q:v 5 -f mjpeg -` (or a
   low-latency H.264 for D3), framed as `[u32le size][data]`, piped into
   `adb exec-in /tmp/fb_rx`.
3. Goggles side: `/tmp/fb_rx` decodes and shows frames with the method that passed stage 1.
4. **Measure latency:** a running millisecond clock (or blinking LED) in front of the analog
   camera; film the clock and the goggles lens together with a phone at 240 fps; count frames.
   Also measure a cheap analog monitor as the reference.
   *Go for "viewing":* stable ≥ 25 fps, < 150 ms. *Go for "gentle flight":* < 80 ms, no
   freezes over 10 minutes. Else: viewing only.
5. On exit: kill `fb_rx`, `start dji_glasses`, `rm /tmp/*`. Power cycle at the end of the
   session to prove nothing stays.

### Stage 3: OTG host probe (G1, only if stage 0 found a host controller and a role switch)

ADB is lost while the port is host, so the test must run by itself:

1. Push a script to `/tmp` that, in its own session (`setsid`), waits 5 s, writes `host` to the
   role switch, waits 20 s, saves `ls /sys/bus/usb/devices`, `dmesg | tail -100` and
   `ls /dev/video* /dev/bus/usb` to `/tmp/otg.log`, then writes `device` back.
2. Plug the UVC receiver (through a powered OTG adapter) during the 20 s.
3. Reconnect ADB, read `/tmp/otg.log`. If USB does not come back, a power cycle restores the
   stock state (nothing was written to flash) [I; ggurov saw "USB stays off until reboot"
   after a failed switch, C: GG-ROOT §5.2].
   *Go:* the dongle enumerates and a `/dev/video*` node or a usbfs node appears.
   *No-go:* no enumeration, no VBUS → 1(a) dead.
4. Only after a "go": capture with `v4l2` or libuvc from `/tmp`, show with the stage-1 method.

### Blocked by owner's safety rules (do not run)

- Making SELinux permissive through `/dev/mem` (needed for RNDIS + ADB together) — SELinux
  change, G4.
- natartos install (remounts and writes `/vendor`) — G3 on the active slot.
- Loading a self-built kernel module (`uvcvideo.ko`) or any kernel / device-tree change to add
  host mode — kernel change, needs DJI kernel source that is not public [I]; treat as G4.
- Any `persist.*` property, `.rc` change, firmware flash, slot change.
- The CVBS-to-MIPI hardware mod.

---

## 5. Main blockers and open questions

**Blockers**

1. **No proven RAM-only, fast display method.** `test_disp` shows still frames; the fast
   natartos hook writes `/vendor` [C: GG-AGENTS, NAT]. D1 (own `/dev/dji_display` client) or
   D3 (stock decoder feed) must be reverse engineered first.
2. **USB host mode is not shown anywhere** [C: getprop, mounts, DJI-FAQ]. If the kernel lacks a
   host stack, the UVC-dongle-in-goggles path is closed by the safety rules.
3. **Latency**: every allowed path is ~60–200 ms [I]. Viewing only.
4. **RNDIS + ADB together needs a SELinux change** on retail units [C: GG-ROOT §5]. Use the ADB
   pipe instead.

**Open questions**

- Q1. Is `f9100000.usb` a dual-role controller (DWC3 / MUSB) with `dr_mode = otg`? Stage 0-C.
- Q2. Does the goggles' USB-C port also carry battery power? If yes, can it supply VBUS to a
  dongle while powered? (DJI's spec page lists the power input in a way that does not settle
  this [C: DJI-SPEC].) Check physically and in `/sys/class/power_supply`.
- Q3. What SELinux context does the root adb shell get (`id -Z`), and can it exec from `/tmp`
  and open `/dev/dji_display` while enforcing? Stage 0-A/E.
- Q4. Which ioctls does `test_disp` use, and can a plane be page-flipped at 30–60 fps?
- Q5. Does `dji_mb_ctrl` have a usable "simulator / file feed" mode for plane 4?
- Q6. Does adbd listen on TCP 5555 (`service.adb.tcp.port=5555` [C: getprop]) on any
  interface? Useful to keep a shell during the OTG probe. ggurov saw 5555 refused on a stock
  retail unit [C: GG-AGENTS].
- Q7. Real latency of the chosen UVC receiver (only vendor claims of ~100 ms exist
  [C: UTS]); measure it on the Mac first, before any goggles work.

## Sources

- ggurov/dji-goggles3-display-unit: https://github.com/ggurov/dji-goggles3-display-unit
  (`LIVEVIEW_CAPTURE.md`, `AGENTS.md`, `RETAIL_ROOT.md`, `FIRMWARE_CONTAINERS_AND_DUML.md`)
- grom-labs/toolya and grom-labs/natartos (READMEs, `mods/stream/README.md`)
- fpv-wtf/dji-moonlight-shim: https://github.com/fpv-wtf/dji-moonlight-shim
- t-asano/tinyviewplus: https://github.com/t-asano/tinyviewplus
- DJI Goggles 3 FAQ / support: https://www.dji.com/support/product/goggles-3
- DJI Goggles 3 specs: https://www.dji.com/goggles-3/specs
- DJI Goggles 2 FAQ: https://dji.com/goggles-2/faq ; DJI FPV FAQ: https://dji.com/fpv/faq
- ROTG02 review: https://www.unmannedtechshop.co.uk/blogs/knowledge-base/eachine-rotg02-android-fpv-receiver-setup-review
- AV-IN anecdotes: https://forum.dji.com/thread-196186-1-1.html , https://intofpv.com/archive/index.php/thread-25098.html
- DronXL Goggles 3 guide: https://dronexl.co/guides/dji-goggles-3/
