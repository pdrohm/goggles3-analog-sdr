# PAL test plan (Analog FPV on DJI Goggles 3)

Status: the Analog FPV mod decodes NTSC and PAL. NTSC was tested live (bench and flight). PAL was tested only with
synthetic signals on the goggles (2026-12-08: 8 of 8 starts, 11 of 11 PAL/NTSC switches). No real PAL camera was
tested. Source: tinkerglass `docs/safety.md` (rows "Analog: PAL, with the panel at 50 Hz" and "PAL colour with a weak
burst") and `mods/analog/README.md` ("PAL is tested with synthetic signals only").

Code references are to tinkerglass at the commit in `build/tinkerglass/UPSTREAM`, folder `mods/analog/`.

Rules (AGENTS.md): receive only. Do not write `/system`, `/vendor` or radio firmware. Get the owner's approval before
each new kind of step on the goggles. Do not publish serial numbers in logs or screenshots.

## 1. How the mod chooses PAL or NTSC (from the code)

- There is **no setting** for the standard. Detection is automatic. `fm_cvbs_init()` starts in NTSC
  (`view/fm_cvbs_demod.c`: `force_std = CVBS_STD_AUTO`, `detected_std = CVBS_STD_NTSC`, `out_h = 240`).
- The decoder counts the lines between two field syncs. A field of more than 285 lines (and between 200 and 350)
  votes PAL. Fewer votes NTSC (`std_vote()` and the V-sync code in `view/fm_cvbs_demod.c`).
- The standard changes only after **4 fields in a row** vote for the other one (`STD_FIELDS 4`). So one lost
  V-sync in noise does not switch it. At 50 fields/s a switch to PAL takes about 80 ms plus lock time.
- PAL then uses: 15625 Hz lines, 288 active lines per field (first active line 23), 4.433619 MHz colour
  subcarrier, the PAL V switch and a line delay (comb) for colour (`fm_cvbs_demod.h`, `decode_scanline()`).
- Only line count is used. So **PAL-M and PAL-N are not supported**: PAL-M (525 lines) is taken as NTSC and gets
  no correct colour. SECAM is not supported. Use plain PAL (PAL-B/G/I, 625 lines, 50 Hz).
- When the standard changes, the viewer forgets the camera's measured rate and sets the panel again
  (`camera_rate()` in `view/view.c`: `pace_new`). The panel is set to the camera's field rate: 50 Hz for PAL
  (`view/pace.h`: `pace_pal()`; `view/screen.c` accepts a 50 Hz timing). Expect the panel to blink once or a few
  times 3 to 4 s after the picture starts (`README.md`, "Limits").
- The standard is written to the status file `/data/local/tmp/odji/tg/data/analog/analog.status` as
  `standard=PAL` or `standard=NTSC` (`status()` in `view/view.c`). The quick bar shows it as `SIGNAL · PAL`
  (`quickbar.c`). The recorder reads it (`record.c`).
- Recording: with NTSC the mod sets DJI's recorder to 59.94 fps. With PAL it **does not change** the recorder:
  "PAL's 25 frames already fit the grid of 50" (`record.c`, header comment and `record_rate()`). After a recording
  the file's frame times are made even (`movtime.c`). PAL recording was **not tested** (`docs/safety.md`).
- Picture shape: `picture_shape` (4:3 or 16:9) is the same for both standards. The signal does not say the shape
  (`README.md`, Settings). 288 or 240 lines are both scaled to the 1080 rows of the panel (`view/picture.c`).
- Note: AGENTS.md says the owner's own test camera (VTX on F4, 5800 MHz) is a PAL camera. Check this first (test 1).
  If the quick bar shows PAL with it, that camera is already a PAL source.

## 2. What to buy or use

| Item | Need | Notes |
|---|---|---|
| PAL camera | one of: a PAL-only analog FPV camera, or a camera with a PAL/NTSC switch (menu via OSD joystick or a solder pad/wire) | Most Caddx, Foxeer, RunCam micro cameras have the switch in their OSD menu. A switchable camera is best: it tests the PAL to NTSC switch too. |
| Analog VTX | 5.8 GHz, on a channel between 5470 and 5969 MHz (band A, B, E, F, R; not L, X, D, U, H8) | Lowest power setting (25 mW or pit mode) for bench tests. Always with an antenna on it. |
| OSD source | a flight controller with Betaflight/INAV OSD, or the camera's own OSD | To test OSD text in PAL. Set the FC OSD to PAL or AUTO. |
| Timer | phone or PC screen with a ms stopwatch, or the LED rig in `LATENCY-RANGE.md` | For recording length and latency. |
| Colour target | a colour chart, or a screen showing colour bars | For colour checks. Also a grey/white sheet. |
| Power | a bench supply or a LiPo with a smoke stopper | |
| A Mac with adb and the `tg` tool | for logs and screenshots | Only after approval of each new step. |

## 3. Before you start

1. Install the build that you will test (with or without patch 0003). Write the version in the results table.
2. Optional: turn the measurement log on (`tools/measure/pull_stats.py --on`, see `LATENCY-RANGE.md`). It logs
   `standard`, `colour`, fields/s, sync and latency each second.
3. Note the camera model, its standard setting, the VTX, band/channel, power, and the FC OSD setting.
4. Keep the owner's drone (VTX) **ON** only for the tests that need a signal. Say this before each step.

## 4. Test plan

Do each test with the VTX at 1 to 3 m from the goggles first (strong signal).

| # | Test | Steps | Pass when |
|---|---|---|---|
| 1 | Auto-detect | Camera in PAL. Select ANALOG, tune the channel. Push the joystick up (quick bar). | Quick bar shows `SIGNAL · PAL`. `analog.status` has `standard=PAL`. The picture is not rolling or split. |
| 2 | Picture stable | Watch 2 minutes. Move the camera. | No vertical roll, no horizontal tearing, no jumps by rows. In `analog.status`: `sync` near 100, `video=1`. In the measure CSV: `fields_per_s` about 50.0, `synced_pct` near 100. |
| 3 | Panel rate | Find the line `panel: ...` in the viewer's log: `adb -s <serial> shell cat /data/local/tmp/odji/tg/run/analog/service.log` (emptied at each start; also `tg logs --mod=analog`). | It says about `50.00 Hz`. One or a few blinks 3 to 4 s after start are normal. No blink after that. |
| 4 | Colour | Show the colour chart and a white sheet. | Colours are right (red is red, skin is not green or purple). No colour flicker line by line (Hanover bars). White has no colour cast. Measure CSV `colour=1`. |
| 5 | Colour on weak signal | Move away or lower VTX power until the picture gets noisy. | Colour goes to grey (colour killer) before it shows wrong colours. It comes back when the signal is strong again. |
| 6 | Aspect | Show a circle (a plate, a coin) in the middle of the image. Try `picture_shape` 4:3 and 16:9. | The circle is round with the setting that matches the camera's sensor shape. |
| 7 | Full frame | Show a frame with marks at the edges (a sheet with a border). | No missing lines at top or bottom (PAL has 288 lines, NTSC 240). No black band. |
| 8 | OSD | FC OSD in PAL (or AUTO). Look at text at all 4 corners. | Text is sharp, not doubled, not cut at the bottom. All rows are visible (PAL OSD has 16 rows, NTSC 13). |
| 9 | Recording | Film the ms timer for exactly 60 s (start/stop by the timer). Play it in the Album, then on a PC. | The file plays. Its length is 60 s within 0.1 s. Motion is smooth (25 frames/s of camera content). The Album time matches. |
| 10 | Switch PAL to NTSC | While the picture is on, switch the camera to NTSC (OSD menu), then back to PAL. Repeat 5 times. | Each time, the quick bar shows the new standard within about 1 s. The picture comes back without a restart of the mod. Note how long it took and any blink. |
| 11 | Cold start PAL | Power off the camera/VTX, wait 10 s, power on. Do it 5 times. | PAL picture each time. |
| 12 | Weak signal | Walk away (or lower power, or turn the VTX antenna) until the picture breaks. Come back. | Same behaviour as NTSC at the same signal level: picture holds with noise; it does not jump between PAL and NTSC; it comes back by itself. Compare `signal_db` where `synced_pct` drops below 90 with the NTSC run. |
| 13 | Weak signal: no false switch | At the edge of range, watch the quick bar for 2 minutes. | The standard stays `PAL`. (It needs 4 fields in a row of the other length to switch.) |
| 14 | Back to O4 | Select the O4 aircraft. | O4 works. Then ANALOG again: PAL comes back. |

## 5. What to log and capture

| What | How | Where on the goggles |
|---|---|---|
| tinkerglass log | `tg logs --since=session > pal-tinkerglass.log` | `/data/local/tmp/odji/tg/log/tinkerglass.log` |
| Viewer log (`panel:` lines, errors) | `adb -s <serial> pull /data/local/tmp/odji/tg/run/analog/service.log` | emptied at each start of the mod: pull it before a restart |
| Analog status | `adb -s <serial> shell cat /data/local/tmp/odji/tg/data/analog/analog.status` | has `standard=`, `sync=`, `signal_db=`, `video=` |
| Radio/flight log | `adb -s <serial> pull /data/local/tmp/odji/tg/data/analog/radio.log` | every 10 s: fields/s, synced %, noise, signal, gain, lost samples |
| Measure CSV (patch 0003) | `tools/measure/pull_stats.py --serial <serial>` | `/data/local/tmp/odji/tg/run/analog-measure.csv` |
| Screenshots | `tg dev snap pal-01.png` (full panel: video and UI). Quick bar with the standard: `tg dev key UP --snap=pal-qb.png` (presses UP, then takes the screenshot; or push the joystick up by hand and run `tg dev snap`). | saved on the Mac |
| Video | Phone video through the goggles' lens, and the goggles' own recording (SD card) | |

Name files `pal-<test#>-<what>.<ext>`. Do not include the goggles' serial number in file names or text you publish.
Replace it with `<serial>`.

## 6. Results table (fill in)

Build / version: ________  Date: ________  Camera: ________  Camera standard setting: ________
VTX and power: ________  Band/channel/MHz: ________  Bandwidth / antennas setting: ________  FC OSD: ________

| # | Test | Result (pass / fail / note) | Detected standard | fields/s | synced % | colour | signal_db | Files |
|---|---|---|---|---|---|---|---|---|
| 1 | Auto-detect | | | | | | | |
| 2 | Picture stable | | | | | | | |
| 3 | Panel rate (Hz from log) | | | | | | | |
| 4 | Colour | | | | | | | |
| 5 | Colour on weak signal | | | | | | | |
| 6 | Aspect (4:3 / 16:9) | | | | | | | |
| 7 | Full frame | | | | | | | |
| 8 | OSD | | | | | | | |
| 9 | Recording (file length for 60 s) | | | | | | | |
| 10 | Switch PAL/NTSC (time, x5) | | | | | | | |
| 11 | Cold start (x5) | | | | | | | |
| 12 | Weak signal (dB where sync < 90 %) | | | | | | | |
| 13 | No false switch | | | | | | | |
| 14 | Back to O4 | | | | | | | |

After the tests: update tinkerglass `docs/safety.md` rows for PAL (upstream) and this repo's `docs/FINDINGS.md` /
`docs/EXPERIMENTS.md`.

---

# Plano de teste PAL (pt-BR)

Situação: o mod Analog FPV decodifica NTSC e PAL. NTSC foi testado ao vivo (bancada e voo). PAL foi testado só com
sinal sintético nos óculos (2026-12-08: 8 de 8 partidas, 11 de 11 trocas PAL/NTSC). Nenhuma câmera PAL real foi
testada. Fonte: `docs/safety.md` e `mods/analog/README.md` do tinkerglass.

Regras (AGENTS.md): só receber. Não escrever em `/system`, `/vendor` nem no firmware do rádio. Pedir aprovação do
dono antes de cada tipo novo de passo nos óculos. Não publicar número de série.

## 1. Como o mod escolhe PAL ou NTSC (pelo código)

- **Não há ajuste** de padrão. A detecção é automática. Começa em NTSC (`view/fm_cvbs_demod.c`).
- O decodificador conta as linhas entre dois sincronismos de campo. Mais de 285 linhas = voto PAL. Menos = NTSC.
- Só troca depois de **4 campos seguidos** com o outro padrão (`STD_FIELDS 4`). Um sincronismo perdido no ruído não
  troca o padrão.
- Em PAL: linha de 15625 Hz, 288 linhas ativas por campo, subportadora de cor 4,433619 MHz, chave V do PAL e linha
  de atraso para a cor.
- Só a contagem de linhas é usada. **PAL-M e PAL-N não funcionam** (PAL-M é lido como NTSC, cor errada). SECAM não
  funciona. Use PAL comum (625 linhas, 50 Hz).
- Na troca de padrão, a tela é ajustada de novo para a taxa da câmera: 50 Hz em PAL (`view/pace.h`,
  `view/screen.c`). A tela pode piscar 3 a 4 s depois que a imagem começa. Isso é normal.
- O padrão vai para `/data/local/tmp/odji/tg/data/analog/analog.status` (`standard=PAL`). A barra rápida mostra
  `SIGNAL · PAL`.
- Gravação: em NTSC o mod põe o gravador da DJI em 59,94 fps. Em PAL **não muda nada** (25 quadros cabem na grade
  de 50, `record.c`). Gravação em PAL **não foi testada**.
- Formato da imagem: `picture_shape` (4:3 ou 16:9) vale para os dois padrões.
- Atenção: o AGENTS.md diz que a câmera de teste do dono (VTX no F4, 5800 MHz) é PAL. Faça o teste 1 com ela
  primeiro. Se a barra rápida mostrar PAL, essa câmera já serve como fonte PAL.

## 2. O que comprar ou usar

- **Câmera PAL**: só PAL, ou com chave PAL/NTSC (no menu OSD da câmera). Com chave é melhor: testa a troca também.
- **VTX analógico** 5,8 GHz, canal entre 5470 e 5969 MHz (bandas A, B, E, F, R). Potência mínima na bancada.
  Sempre com antena.
- **OSD**: controladora com Betaflight/INAV (OSD em PAL ou AUTO), ou o OSD da câmera.
- **Cronômetro** em ms (celular ou PC), ou o LED de `LATENCY-RANGE.md`.
- **Alvo de cor**: cartela de cores ou barras de cor numa tela. Uma folha branca.
- **Mac com adb e `tg`** para logs e capturas de tela (só com aprovação).

## 3. Antes de começar

1. Instale a versão a testar. Anote a versão.
2. Opcional: ligue o log de medição (`tools/measure/pull_stats.py --on`).
3. Anote câmera, ajuste de padrão, VTX, canal, potência e OSD.
4. Avise antes de cada passo se o drone (VTX) deve estar **LIGADO** ou **DESLIGADO**.

## 4. Testes

Faça primeiro com o VTX a 1 a 3 m dos óculos.

1. **Detecção**: câmera em PAL, escolha ANALOG, sintonize. A barra rápida deve mostrar `SIGNAL · PAL`.
2. **Imagem estável**: 2 minutos. Sem rolar, sem rasgar. `fields_per_s` perto de 50, `synced_pct` perto de 100.
3. **Taxa da tela**: em `/data/local/tmp/odji/tg/run/analog/service.log`, a linha `panel:` deve dizer cerca de `50.00 Hz`.
4. **Cor**: cartela e folha branca. Cores certas, sem tremer linha a linha, branco sem tom de cor.
5. **Cor com sinal fraco**: afaste. A cor deve sumir (cinza) antes de ficar errada, e voltar depois.
6. **Proporção**: um círculo no meio. Deve ficar redondo com o `picture_shape` certo.
7. **Quadro inteiro**: marcas nas bordas. Nenhuma linha faltando em cima ou embaixo.
8. **OSD**: texto nos 4 cantos, nítido, sem cortar embaixo (OSD PAL tem 16 linhas).
9. **Gravação**: grave 60 s do cronômetro. O arquivo deve ter 60 s (± 0,1 s) e tocar liso.
10. **Troca PAL ↔ NTSC**: troque na câmera com imagem no ar, 5 vezes. O padrão novo deve aparecer em cerca de 1 s.
11. **Partida a frio**: desligue e ligue câmera/VTX 5 vezes. PAL toda vez.
12. **Sinal fraco**: afaste até a imagem quebrar e volte. Compare o `signal_db` onde `synced_pct` cai abaixo de 90
    com o teste em NTSC.
13. **Sem troca falsa**: no limite do alcance, por 2 minutos, o padrão fica `PAL`.
14. **Volta ao O4**: escolha o drone O4. Depois ANALOG de novo.

## 5. O que registrar

- Log do tinkerglass: `/data/local/tmp/odji/tg/log/tinkerglass.log` (`tg logs --since=session`).
- Log do visualizador: `/data/local/tmp/odji/tg/run/analog/service.log` (zera a cada partida).
- Status: `/data/local/tmp/odji/tg/data/analog/analog.status`.
- Log do rádio: `/data/local/tmp/odji/tg/data/analog/radio.log`.
- CSV de medição: `/data/local/tmp/odji/tg/run/analog-measure.csv` (`tools/measure/pull_stats.py`).
- Capturas de tela: `tg dev snap pal-01.png`. Barra rápida: `tg dev key UP --snap=pal-qb.png`.
- Vídeo pelo celular através da lente, e a gravação dos próprios óculos.
- Nomes: `pal-<teste>-<o-que>.<ext>`. Nunca o número de série; use `<serial>`.

## 6. Tabela de resultados

Use a tabela da seção 6 em inglês acima (mesmas colunas).
