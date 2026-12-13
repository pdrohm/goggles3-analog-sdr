# References

## Code and research repositories (revisions as cloned locally)

| Project | URL | Revision used | Licence | Use |
|---|---|---|---|---|
| OpenDJI (LAP87) | https://github.com/LAP87/OpenDJI | `f528130dc5ad69bf0d23b08bde37c053aa842fe1` (2026-12-08) | MIT | radio hook, `s2_usb3_ctl`, `die_probe`, `s2_ap_bringup.py`, daemon base, mod framework (`build/mods3x`, `build/snapd`). Its `findings/sdr/*.md` (sparrow2-architecture, rxdfe-and-iq-streaming, analog-fm-cvbs-and-ui) were read; local clone `references/OpenDJI` (private, in `.gitignore`) |
| OpenGoggles (morrob955) | https://github.com/morrob955/OpenGoggles | `42fcb01fe2073ce33e8176ec297f002c785f20fe` (2026-12-08) | MIT | `upgrade_test` autostart, SELinux guard, `bringup_on.sh` base, `unroot()` idea; same build 38460 |
| GogglesRoot-OpenDJI (instant-picture) | https://github.com/instant-picture/GogglesRoot-OpenDJI | `e8fb39340a3243ca475a358b03c8f1f1b6c8fe31` (2026-12-11) | — | read only (fw 1400) |
| shramko-analog-fpv-link | https://github.com/AndriiShramko/shramko-analog-fpv-link | `main` `12cfdb6ae3b88e36ec012806f264e990b07eccb3`; `wip/stream-lanes-handoff` `accec395e75c9e3efdf5d5228585d2cb6724f1f8` (2026-12-08) | AGPL-3.0 | decoder ideas, daemon patches, NTSC recordings, stream lanes A–D, `FINDINGS-hw-2026-12-08.md` |
| goggles3-analog (juliensnz) | https://github.com/juliensnz/goggles3-analog | `45129c358f4a3e908a0efc7e637a5506f576c60d` (2026-11-30) | AGPL-3.0 | plan B (Wi-Fi dongle via Mac, ~47 ms), not used |
| OpenG3 (LeZed97) | https://github.com/LeZed97/OpenG3 | `d2660cdddc95fb0a9857e6e72572a0cba6fa1bc2` (0.1.0) | AGPL-3.0 | installer/persistence ideas |
| toolya / natartos (grom-labs) | https://github.com/grom-labs/toolya, https://github.com/grom-labs/natartos | toolya `62ad6ab50431ee711fc8c3356bfe6cfcd58458cf` (2026-11-18) | AGPL-3.0 | DUML `0x07/0x64` ADB enable, mod loader pattern |
| dji-goggles3-display-unit (ggurov) | https://github.com/ggurov/dji-goggles3-display-unit | `26b6ea1b81ffdfce2b9c8462d5cf160228d5f8db` (2026-11-28) | — | root/DUML/modem load chain docs (copies in `goggles3-backup/docs/sources/`) |
| TOZ (Twotoz) | github.com/Twotoz/toz | `f713300` (2026-12-04) | — | G3 modem research (`research/g3/*`) summarised in `goggles3-backup/docs/OPEN_ANALOG_VRX_ANALYSIS.md` |
| dji-moonlight-shim, tinyviewplus | https://github.com/fpv-wtf/dji-moonlight-shim, https://github.com/t-asano/tinyviewplus | not recorded | — | cited in the feasibility study only |

## Articles and docs

- Oscar Liang, "DJI Goggles 3 Visor analog review" (2026-12-04): https://oscarliang.com/dji-goggles-3-visor-analog-review/ — Visor behaviour (load 10–20 s, switch in menu, 56 channels, DVR, ~20 ms claimed).
- DJI Goggles 3 specs/support: https://www.dji.com/goggles-3/specs, https://www.dji.com/support/product/goggles-3
- Others cited in `goggles3-backup/docs/*.md`: dronexl guide, DJI forum thread 196186, intofpv thread 25098, Eachine ROTG02 review.

## Tools

Apple clang (Xcode), zig (version not recorded), arm-none-eabi-gcc 16.2, Android NDK 28.1.13356709, Python 3 with
numpy/scipy/Pillow/pyusb/libusb-package, adb. Exact versions of zig/Python packages were not recorded.

## Information that could not be recovered

- VTX/camera model of the test transmitter; exact zig version; the venv package versions.
- Whether the deployed hook binary was built with priority `0x1e` (see CURRENT_STATE §5.7).
- Output files of the 2026-12-12 tuning grids (scratch folder; numbers kept in EXPERIMENTS/CURRENT_STATE).
