# Changelog

## v0.5.0 beta (2026-12-13): the tinkerglass platform and its Analog FPV

Not tested on the goggles yet. Zip: `build/release/make_release.sh 0.5.0`.

The release now ships [tinkerglass](https://github.com/tinkerglass-org/tinkerglass) (AGPL-3.0-or-later): its
launcher (`tgd`), loader and core parts, with the mods Analog FPV, Aircraft List, Background, OSD Fonts and Sounds.
It replaces our receiver and our Analog menu. Built from upstream with our patches (`build/tinkerglass/`).

- Picture: all four antennas combined, fast gain in the radio, filters for a weak link, the video on its own plane
  under DJI's menus (no DJI wallpaper shows through), the panel paced to the camera.
- Safety: analog is refused while an O4 aircraft is armed (and for 10 s after its link went); the 2.4 GHz link to
  DJI's remotes is off while analog is on; going back to O4 reloads DJI's radio firmware without a restart; a UI that
  does not come up healthy falls back to the stock UI.
- Use: ANALOG in Select Aircraft, a band search that lists the active channels, the quick bar (joystick up: band,
  channel, signal), a reception HUD, recording to the SD card and the Album, no sleep while analog is on.
- Settings: More > tinkerglass.
- Where: everything in `/data/local/tmp/odji/tg` (their `/vendor/tinkerglass` tree moved there; tgd never commits,
  never remounts). Our `persist.sh` keeps the autostart and starts the session with `tgd start` (always digital).
  Not shipped: Network and Screen Cast (they turn on Wi-Fi, and this mod only receives), PC Display.
- Install and uninstall: `install.sh` checks every file (sha256) in place; `uninstall.sh` stops the session, gives
  the radio back and removes everything. Test on the Mac: `build/release/test_install.sh dist/goggles3-analog-v0.5.0`.

## v0.4 beta (2026-12-12): analog / digital switch from the menu

No zip and no tag yet. Files in `versions/2026-12-12_v0.4_mode_switch/` and `build/`. Uses the v0.3 receiver.

- Menu Analog > "Vídeo analógico" (analog video): if the radio is in digital mode, analog comes on right away
  (~15 s, RAM only, no computer). While it starts, the screen shows "Ligando o analógico... aguarde uns 20 s"
  (turning analog on, wait about 20 s).
- Menu Analog > "Voltar ao digital (reinicia)" (back to digital, restarts) > "Sim" (yes): saves the digital mode
  and restarts the goggles.
- The goggles always start in digital, with the Analog menu ready; analog comes on only from the menu.
  `odji/autostart-off` still turns everything off.
- The autostart re-arms in its own session and checks every 0.5 s, so a power-off on the USB cable
  (charger mode) no longer loses it.
- The menu only writes `odji/modo.req`; the new `autostart/modo.sh` (root, started by `persist.sh`) does the work.
- Receiver: the screen header is written also with no picture. Before, a receiver started with no drone on left
  the screen empty instead of showing snow.
- Test on the Mac: `sh build/autostart/test_modo.sh` (21 checks, with fake goggles commands).
- Not tested on the goggles yet: the screen with mods during a digital flight, the restart command and the
  confirmation page.

## v0.3 beta (2026-12-12): color with a weak signal

No zip and no tag yet. Only the decoder changed; the radio hook is the same as v0.2.

- Color that holds with a weak signal: soft color gate, color averaged over fields (follows motion) and wide
  smoothing on noisy rows.
- The brightness filter follows the noise: normal with a good signal, stronger with a bad one.
- Color gain set by brightness, with less halo near bright light.
- Saturation 100 (v0.2: 130).
- `persist.sh`: starts nothing in charger mode (goggles off on the USB cable) and arms the autostart again many
  times.
- `start_rx.sh` / `versao.sh`: switch between the v0.2 and v0.3 receivers on the goggles.
- Fix: the color index overflowed after ~18.6 min of video (regression test included).
- Bench (recording + white noise): at 13 dB CNR, the color kept goes from 6 % (v0.2) to 78 %; at 5 dB, bad pixels
  go from 13.3 % to 5.0 %. Live test with the drone still to do.

## v0.2.0 (2026-12-11)

Smoother and less latency (measured on the goggles, drone on).

- Row-by-row drawing (`--draw-rows`, default): latency inside the goggles ~30 ms -> ~7 ms.
- No skipped frames (before: 1–8 every 0.6 s): row queue 512, `--skip-rows 300`.
- Screen buffer in RAM (`/dev/odji/sdr-canvas.bin`), no flash writes.
- `mod_sdr_view`: copies only the new rows and never reads the screen memory back (12 ms -> 0.9 ms per copy).
- New `watchdog.sh`: if the radio stops answering, `bringup_on.sh` runs again (video back in ~1 min).
- New measurements: `lat_ms` in the receiver log, `odji/sdr-view.stats`.
- Test `test_sdr_view` fixed (3x full screen) + a row-copy test.
- Correction: the radio delivers ~33 fields/s (v0.1 said ~45).

## v0.1.0 (2026-12-11)

First public version.

- Analog color video on the Goggles 3 through the internal radio (Sparrow2).
- Native "Analog" menu (last item of the side menu) with band, channel, scan and close video.
- Automatic scan with a 1 MHz fine search (finds F4 5800 instead of A4/B4).
- Autostart at every boot (`/cache/upgrade_test`), radio started on the goggles themselves.
- The video comes back when the DJI menu closes (also with BACK).
- The decoder restarts by itself after ~1 s with no picture (before, it froze with the drone close).
- Faster gain (0.4 s bursts, steps -9/-6/-3).
- "SEM SINAL" (no signal) screen with snow instead of the debug screen.
