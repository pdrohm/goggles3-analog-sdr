# Goggles 3 Analog

**English** · [Português (Brasil)](README.pt-BR.md)

Analog **5.8 GHz FPV receiver inside the DJI Goggles 3**, using the goggles' own radio (Sparrow2).
No external receiver, no module, no extra antenna: the goggles receive your analog quad by themselves.

**Website:** https://pdrohm.github.io/goggles3-analog-sdr/ · **Install:** [INSTALL.md](INSTALL.md) ·
**Changes:** [CHANGELOG.md](CHANGELOG.md)

![Analog PAL video recorded by the DJI Goggles 3](docs/gallery/dvr-pal-indoor.gif)

**Photos and videos:** [docs/gallery](docs/gallery/README.md), from the first noise to colour video and the
Portuguese console. The goal: make FPV, and the knowledge behind it, open to every pilot, serious or hobby.

## Versions

| Version | State | Highlights |
|---|---|---|
| v0.2 | stable, [release zip](https://github.com/pdrohm/goggles3-analog-sdr/releases/tag/v0.2.0) | color video, ~7 ms drawing, radio watchdog |
| v0.3 | beta, in `build/` | color that holds with a weak signal |
| v0.4 | beta, in `versions/2026-12-12_v0.4_mode_switch/` | switch analog / digital from the menu, no computer |
| **v0.5** | beta, tested on the goggles, [release zip](https://github.com/pdrohm/goggles3-analog-sdr/releases/latest) | the tinkerglass platform: ANALOG in Select Aircraft, four antennas, quick bar, O4-armed guard |

## What works

- Analog video **in color** on the goggles screen (PAL camera tested live; NTSC tested on recordings only).
  The radio delivers ~33 fields/s, and all of them are drawn.
- **Low latency:** the picture is drawn row by row, ~7 ms inside the goggles from radio data to a ready screen.
- **Native "Analog" entry** in the DJI side menu: analog video, band, channel, scan, close video.
- **Automatic scan** of bands A, B, E, F, R and H (band L can be picked by hand), with a 1 MHz fine search to find the exact channel.
- **Autostart:** power the goggles on and analog is ready in about a minute, no computer.
- **Radio watchdog:** if the radio stops answering, it is started again (~1 minute).
- Fast gain control (strong signal up close) and a **"SEM SINAL"** (no signal) snow screen.
- The video pauses while the DJI menu is open and comes back when it closes.
- **v0.4 beta:** turn analog on from the menu in ~15 s; going back to digital restarts the goggles. The
  goggles always start in digital, with the Analog menu ready.

Tested only on **Goggles 3, firmware 01.00.1600 (build 38460)**. The scripts do nothing on any other build.

## Safety

- **Nothing is written to `/system`, `/vendor`, the bootloader or the radio firmware.** The radio hook lives in
  RAM only; powering the goggles off brings the radio back to stock.
- Autostart writes only to `/cache/upgrade_test/` (3 files) and `/data/local/tmp/`. A DJI update or a factory
  reset removes everything.
- Receive only. It never transmits.
- Use at your own risk. Independent project, not affiliated with DJI.

## How it works (short)

1. `goggles3-backup/scripts/duml_adb_enable.py`: turns on root ADB over USB (DUML), until the next power-off.
2. `build/hookx/`: hook (Cortex-M7) loaded into the Sparrow2 RAM through the Little Kernel; sends the FM video
   samples over USB 3.
3. `build/fpvd/` + `build/fstream/`: the `s2_sdr_fpvd` receiver (FM-CVBS decoder with color, no libc).
4. `build/mods3x/`: `LD_PRELOAD` loader in DJI's `dji_glasses` UI, plus mods (native menu, video, keys).
5. `build/autostart/`: `persist.sh` (runs at every boot through the stock `upgrade_test load_cmd`) and
   `bringup_on.sh` (starts the radio and the receiver on the goggles).

Full technical handoff: [AGENTS.md](AGENTS.md) and [docs/](docs/) (architecture, findings, experiments).

## Repository layout

| Path | What |
|---|---|
| `build/` | sources and binaries of every part (hook, receiver, UI mods, autostart) |
| `versions/` | each version that worked, with sources, binaries and `NOTES.md` |
| `docs/` | technical docs; `docs/plans/` has the original plans |
| `results/` | logs, pictures and measurements of every test; `results/home2/test-log.md` is the full test diary |
| `tools/` | offline analysis scripts |
| `goggles3-backup/` | only the public-safe part of the goggles backup: safety rules, recovery notes, ADB script |
| `site/` | the project website (GitHub Pages) |

Raw I/Q recordings and the full device backup are not in the repository. Older lab notes (`NOTES.md`,
`results/home2/test-log.md`, `docs/plans/`) are in Brazilian Portuguese; the `docs/` files are in English.

## Credits

Since v0.5 the analog receiver, its menus and its safety checks are
[tinkerglass](https://github.com/tinkerglass-org/tinkerglass) (Analog FPV by MacieGx). Built on [OpenDJI](https://github.com/LAP87/OpenDJI), [OpenGoggles](https://github.com/morrob955/OpenGoggles),
[shramko-analog-fpv-link](https://github.com/AndriiShramko/shramko-analog-fpv-link) and
[toolya](https://github.com/grom-labs/toolya). See [THIRD-PARTY.md](THIRD-PARTY.md).

## License

AGPL-3.0-or-later (see [LICENSE](LICENSE)). Some parts come from MIT and AGPL projects; see
[THIRD-PARTY.md](THIRD-PARTY.md).
