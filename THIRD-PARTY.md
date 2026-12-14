# Third-party work

| Project | License | What we use |
|---|---|---|
| [tinkerglass](https://github.com/tinkerglass-org/tinkerglass) (tinkerglass-org; Analog FPV mod by MacieGx) | AGPL-3.0-or-later | Since v0.5 the release ships the tinkerglass platform (tgd, loader, core.display, core.menu, core.settings, core.hub, core.link) with the mods Analog FPV, Aircraft List, Background, OSD Fonts and Sounds, built from upstream at the commit in `build/tinkerglass/UPSTREAM` with our patches in `build/tinkerglass/patches/` (all paths under `/data/local/tmp/odji/tg`: nothing on `/vendor`). The release zip carries the same in `source/`. tinkerglass in turn uses OpenDJI (MIT) and AnalG3N's HUD |
| [OpenDJI](https://github.com/LAP87/OpenDJI) (LAP87) | MIT | Base of the Sparrow2 daemon (`s2_sdr_daemon`), the AP hook, `die_probe`, `s2_usb3_ctl`, the mod framework (`build/mods3x`, see `build/mods3x/LICENSE` and `NOTICE`) |
| [OpenGoggles](https://github.com/morrob955/OpenGoggles) (morrob955) | MIT | The autostart idea through `upgrade_test` (saved command), the SELinux guard, the base of `bringup_on.sh` |
| [shramko-analog-fpv-link](https://github.com/AndriiShramko/shramko-analog-fpv-link) (Andrii Shramko) | AGPL-3.0 | Daemon patches and decoding work |
| [toolya](https://github.com/grom-labs/toolya) / [natartos](https://github.com/grom-labs/natartos) (grom-labs) | AGPL-3.0 | The DUML protocol to turn on ADB; the mod loader pattern |
| ggurov/dji-goggles3-display-unit | — | Root and DUML documentation (copies in `goggles3-backup/docs/sources/`) |

The MIT license texts still apply to the files that came from these projects.

DJI, Goggles and O4 are trademarks of DJI. This project is not affiliated with DJI. No DJI binary or firmware is
in this repository.
