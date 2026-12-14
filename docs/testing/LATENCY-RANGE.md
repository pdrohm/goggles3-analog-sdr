# Latency and range measurement (Analog FPV on DJI Goggles 3)

Two parts:

1. A **measurement log** in the goggles (patch `build/tinkerglass/patches/0003-measure.patch`): one CSV row a second
   with the viewer's own latency, dropped frames, fps and signal. Off by default. On only while a flag file exists.
2. **Methods** for tests you cannot do in software: glass-to-glass latency (camera to eye) and a range walk/flight.

Code references are to tinkerglass at the commit in `build/tinkerglass/UPSTREAM`, folder `mods/analog/view/`.

Rules (AGENTS.md): receive only, never transmit. No writes to `/system`, `/vendor` or radio firmware. Each new kind
of step on the goggles needs the owner's approval. Do not publish serial numbers.

## 1. What timing data the viewer has (from the code)

The pipeline (`view.c`, top comment): radio thread (USB samples into a ring, `radio.c`) → cleaning thread (DC offset,
antenna combining, `offset.c`, `mrc4.c`) → main thread (FM and video decoding, `fm_cvbs_demod.c`) → scaler thread
(lines to the panel-sized picture, `picture.c`) → pacing thread (panel refresh kept just behind the lines, `pace.h`) →
VIDEO0 plane (`screen.c`).

| Timestamp / counter | Where | Meaning |
|---|---|---|
| `radio_frame_t.t_us` | `radio.h` | when a USB frame of samples arrived (monotonic µs) |
| `P.sent[]` / `V.sent` | `view.c` `decode()` | when the last decoded line was complete on the air, in the panel's clock, **minus the radio's constant delay** (`skew_ideal()`) |
| `G.sum`, `G.n`, `G.max`, `G.tears` | `view.c` `scaler()` | "chase" mode (normal with a clear picture): time from a line on air to the moment its row is shown on the panel; rows written too late for their refresh |
| `g_out.lat_sum`, `lat_max` | `view.c` `scaler()` | "whole field" mode (weak picture, or `-w`): from the radio frame that ended the field to its push to the display |
| `g_out.late` | `field_begin()` | fields dropped: the decoder had no free slot (scaler too slow) |
| `g_out.no_buffer` | `scaler()` | fields dropped: no screen buffer |
| `screen_stats().dropped/errors` | `screen.c` | the display skipped or refused a buffer |
| `V.fields`, `V.synced` | `field_end()` | fields per second; fields with a clear picture (sync) |
| `g_lost`, `radio_stats()` | `view.c`, `radio.c` | samples lost before the decoder; restarts of the stream |
| `signal_db()` | `view.c` | the frames' peak level less the gain, in dB. **Not an RSSI** (the code says so). Same number as the HUD and `analog.status`. HUD bars: ≥ -55 dB 4 bars, -65 3, -75 2, -85 1 (`hud.c`) |
| `g_antnow[4]` | `clean()` | each antenna's power (all-four mode), smoothed over about 70 ms |

Before the patch these numbers were printed only when the viewer runs by hand without a status file (`report()`, every
2 s, to stdout) or every 10 s into `radio.log` (no latency there). The README measured about 27 ms camera-to-eye with
NTSC (240 fps video), about 6 ms more than a Skyzone 04X Pro with the same camera.

What the viewer's latency **does not** include: the camera (exposure and readout), the VTX, the radio's own constant
delay and USB, and the panel's scan to light. So it is not glass-to-glass. Use section 4 for that.

## 2. The measurement log (patch 0003)

What it changes (small, only `mods/analog/view/` and a test):

- `view/measure.h` (new): the CSV row and the flag check.
- `view/later.h`: one more slot (`LATER_MEASURE`) on the existing file-writing thread.
- `view/view.c`: `measure_tick()` once a second, only when the viewer runs from the service (with a status file).
- `test/measure_test.c`, `test/measure.test.ts` (new): row format, nothing written without the flag, 2 MB rotation.

Cost when off: once a second a few counters are read and reset on the main thread (no text is made), plus one
`access()` of the flag on the writer thread (it already reads the settings file every second). No flash access on the picture's threads. Cost when on: one row (about 200
bytes) a second, appended by the writer thread.

Files on the goggles:

| File | Use |
|---|---|
| `/data/local/tmp/odji/tg/run/analog-measure` | flag. Exists = logging on. Seen within about 1 s. Check it is still there after a reboot or reinstall (`--on` again). |
| `/data/local/tmp/odji/tg/run/analog-measure.csv` | the rows, with a header line. Past 2 MB (about 3 h) it is renamed to `.csv.1` and a new file starts. |

Columns:

| Column | Meaning |
|---|---|
| `wall_s` | Unix time (goggles' clock), for matching with a GPS track or a video |
| `t_s` | seconds since the picture started |
| `mhz`, `standard`, `colour`, `video` | channel, PAL/NTSC, colour burst locked (1/0), the status file's video verdict (1/0) |
| `fields_per_s`, `synced_pct`, `shown_per_s` | fields decoded, % with a clear picture, fields shown |
| `mode` | `chase` (rows to the panel as they come) or `field` (whole fields) |
| `lat_ms`, `lat_max_ms` | mean and max latency in the viewer for that second (see section 1). Empty: nothing shown |
| `late_rows_pct` | chase: % of rows written too late for their refresh |
| `dropped`, `no_buffer`, `display_skipped`, `display_errors` | dropped fields in that second (see section 1) |
| `lost_pct`, `restarts` | samples lost before the decoder; stream restarts |
| `signal_db`, `gain`, `noise_pct` | signal (not RSSI), receive gain, phase-noise % |
| `ant0_db` .. `ant3_db` | all-four mode: each antenna's level (signal_db + its power against the strongest); empty in other modes |

### Build and install

`build/tinkerglass/build.sh` applies every `patches/*.patch` in name order (0001, 0002, 0003). Patch 0003 touches
no file of 0001 or 0002. To build without it, move it out of `patches/`.

### Use (host script)

`tools/measure/pull_stats.py` (Python 3, stdlib only; PNG plot only if matplotlib is installed, e.g.
`tools/.venv/bin/python`):

```sh
cd ~/Documents/Pedro/goggles3-analog-sdr
python3 tools/measure/pull_stats.py --serial <serial> --on      # flag on (adb shell touch)
# ... fly / walk / test ...
python3 tools/measure/pull_stats.py --serial <serial>           # pull to results/measure/, summary, PNG
python3 tools/measure/pull_stats.py --serial <serial> --off     # flag off
python3 tools/measure/pull_stats.py --file results/measure/analog-measure-*.csv --from 60 --to 600 --no-png
```

`--clear` deletes the CSV on the goggles after the pull. The serial can also come from `ANDROID_SERIAL`.
The summary prints: duration, standard/mode counts, seconds without video or colour, min/avg/p50/p95/max of each
number, totals of dropped fields, a histogram of `signal_db` and of `lat_ms`, and a "sync by signal" table (5 dB
bins: seconds, mean synced %, seconds with synced < 90 %). That last table is the range result.

Each `adb` command is a step on the goggles. Ask the owner first (AGENTS.md section 6).

## 3. Latency in the viewer: test procedure

1. Flag on. VTX at 1 to 3 m, clear picture, 2 minutes.
2. Repeat for each setting you want to compare: `bandwidth` 10/20 MHz, `antennas` one/two/four, `picture_shape`,
   NTSC/PAL. Note the time of each change (or pull and clear between runs).
3. Pull and summarise. Compare `lat_ms` p50/p95, `late_rows_pct`, `dropped`, `fields_per_s`.
4. Expected (from `docs/safety.md` upstream, NTSC): line to panel about 1.8 to 2.0 ms in chase mode.

## 4. Glass-to-glass latency (camera to eye)

This is the number pilots feel. Do it with a camera and a phone.

What you need: the analog camera + VTX, the goggles, a phone that films at 240 fps (or more), and a light source that
changes fast: a bright LED driven by a button or a microcontroller (best), or a ms stopwatch on a screen (simpler, but
the screen adds its own lag).

**LED method (best)**

1. Put the LED in front of the analog camera, 10 to 20 cm away, in the centre of the image.
2. Put the phone so that **one** video shows both the real LED and one goggles lens (the panel). Use a phone holder.
   Darken the room a little.
3. Film at 240 fps. Switch the LED on and off about 40 times, 1 s apart.
4. On the PC, step frame by frame. For each flash: frame where the real LED turns on (A), frame where it shows on the
   panel (B). Latency = (B − A) / fps. At 240 fps one frame is 4.2 ms: the error of one flash is ± 4 ms; the mean of
   40 flashes is good to about 1 ms.
5. Report the mean, min, max. Also note where in the image the LED was: the panel is written top to bottom, so a
   lower position shows later (about 16 to 20 ms from top to bottom of a field).
6. Repeat with a reference receiver (for example a Skyzone or another analog goggle) and the same camera, if you have
   one. The README's number: 27 ms camera to eye (43 flashes, NTSC), about 6 ms more than a Skyzone 04X Pro.

**Stopwatch method (simple)**

1. Show a ms stopwatch on a phone or PC screen. Film it with the analog camera.
2. Take one photo (or 240 fps video) that shows the real stopwatch and the goggles' panel together.
3. Latency = real time − time on the panel. Do it 20 times and take the mean. The screen's own lag and refresh
   (16 ms at 60 Hz) add error: use the LED method for final numbers.

**Same run, both numbers:** keep the measurement flag on during the glass-to-glass test. Then glass-to-glass minus the
viewer's `lat_ms` is the part outside the viewer (camera, VTX, radio, USB, panel).

Record: camera, standard, bandwidth, antennas, position of the LED in the image, fps of the phone, flashes, mean,
min, max.

## 5. Range test (walk or fly)

Goal: the signal level and distance at which the picture fails, for this receiver, and the same for a reference
receiver if you have one.

### Safety and rules

- The goggles only **receive**. The analog mod never transmits (hook blocks TX). Only your VTX transmits.
- Follow your local radio rules for the VTX: allowed band and channel, power limit, licence (in many places 5.8 GHz
  FPV above 25 mW needs a ham licence). Brazil: follow ANATEL rules for the band and power.
- Follow local drone rules (in Brazil ANAC/DECEA/ANATEL; elsewhere the local authority). Keep line of sight. Use a
  spotter. Do not fly over people.
- Prefer a **walk test** first: the VTX on a pole or held by a helper, the pilot walks away with the goggles. No
  aircraft, no risk.
- In flight, keep a safe return plan (failsafe, Return to Home on a GPS craft, or a spotter). Analog breaks up without
  warning at the edge. Turn back when `synced_pct` falls (HUD turns amber/red) — do not push to total loss.
- Never put the VTX on without an antenna. Use the same VTX power for every run and write it down.

### Procedure

1. Choose a clear, flat place with line of sight. Note the place, weather and the VTX antenna height.
2. Set the VTX power and channel. Note them. Note the goggles' settings (`bandwidth`, `antennas`, filters).
3. Flag on (`pull_stats.py --on`). Check the clock: note the phone/GPS time and the goggles' time once, to match
   `wall_s`.
4. Walk test: start at 5 m. Walk away in a straight line at slow walking speed. Every 50 m (or at marks you measured
   before), stop 10 s and write down the time and distance. Keep the goggles pointing at the VTX in the same way.
   Go until the picture is gone for good, then walk back.
5. Flight test: record a GPS track (flight controller blackbox, a GPS logger, or a phone app on the aircraft). Fly out
   and back on one line at constant height.
6. Pull the CSV. Match distance to time (from your notes or the GPS track, by `wall_s`).
7. Read the summary: the "sync by signal" table gives the dB level where `synced_pct` drops below 90 % and where
   `video` goes to 0. With distances: the distance of the first second with `synced_pct` < 90 and of the last second
   with `video` = 1.
8. Repeat with other settings (all four antennas vs one, 10 vs 20 MHz) and, if possible, with a reference receiver at
   the same place and VTX power. Change one thing per run.

### Range results table

| Run | Date | Place | VTX / power / channel | Goggles settings | Standard | dB at sync < 90 % | dB at video lost | Distance at sync < 90 % | Distance at video lost | Notes |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | | | | | | | | | | |
| 2 | | | | | | | | | | |

### Latency results table

| Run | Method (viewer / LED / stopwatch) | Camera / standard | Settings | Samples | Mean ms | Min ms | Max ms | Notes |
|---|---|---|---|---|---|---|---|---|
| 1 | | | | | | | | |
| 2 | | | | | | | | |

---

# Medição de latência e alcance (pt-BR)

Duas partes: (1) um **log de medição** nos óculos (patch `0003-measure.patch`), uma linha CSV por segundo, só com um
arquivo-bandeira; (2) **métodos** para latência de vidro a vidro e teste de alcance.

## O log de medição

- Ligar: crie `/data/local/tmp/odji/tg/run/analog-measure` (`tools/measure/pull_stats.py --serial <serial> --on`).
- Desligar: apague o arquivo (`--off`).
- Dados: `/data/local/tmp/odji/tg/run/analog-measure.csv`. Passou de 2 MB (cerca de 3 h), vira `.csv.1`.
- Puxar e resumir: `python3 tools/measure/pull_stats.py --serial <serial>`. Salva em `results/measure/`, mostra
  mín/méd/máx, histogramas e a tabela "sync por sinal". Gera PNG se tiver matplotlib.
- Desligado, o custo é quase zero: um `access()` por segundo na thread que já grava arquivos. Nada de flash nas
  threads da imagem.
- `lat_ms` é a latência **dentro do visualizador** (linha no ar até a linha na tela). Não inclui câmera, VTX, o
  atraso fixo do rádio, USB nem a tela. Para o número real use o método do LED.
- `signal_db` **não é RSSI**: é o pico das amostras menos o ganho (o mesmo número do HUD).
- Cada comando `adb` é um passo nos óculos: peça aprovação ao dono antes.

## Latência de vidro a vidro

1. LED a 10–20 cm da câmera, no centro da imagem.
2. Celular filma a 240 fps o LED real e a lente dos óculos no mesmo vídeo.
3. Acenda e apague o LED cerca de 40 vezes.
4. Quadro a quadro: (quadro na tela − quadro do LED real) / fps. Um quadro = 4,2 ms. Faça a média.
5. Anote a posição do LED na imagem (embaixo aparece mais tarde).
6. Referência: o README mediu cerca de 27 ms (NTSC), 6 ms a mais que um Skyzone 04X Pro.

## Teste de alcance

Segurança:
- Os óculos só **recebem**. Só o seu VTX transmite.
- Siga as regras locais do VTX (canal, potência, licença; no Brasil, ANATEL) e de drone (ANAC/DECEA). Linha de
  visada, observador, nada sobre pessoas.
- Comece **a pé**: VTX num poste ou com um ajudante, você se afasta com os óculos.
- Em voo, volte quando o HUD ficar âmbar/vermelho. Não vá até perder tudo.
- Nunca ligue o VTX sem antena. Mesma potência em todas as rodadas.

Passos:
1. Lugar aberto, com visada. Anote lugar, clima, altura da antena.
2. Anote potência, canal e ajustes dos óculos.
3. Ligue o log. Anote a hora do celular/GPS e a dos óculos uma vez.
4. A pé: a cada 50 m pare 10 s e anote hora e distância. Vá até perder a imagem, depois volte.
5. Em voo: grave a trilha GPS. Ida e volta numa linha, altura fixa.
6. Puxe o CSV. Case distância e hora (`wall_s`).
7. Na tabela "sync por sinal": o dB onde `synced_pct` cai abaixo de 90 % e onde `video` vai a 0.
8. Repita mudando uma coisa por vez (4 antenas × 1, 10 × 20 MHz, outro receptor de referência).

Use as tabelas de resultados da parte em inglês acima.
