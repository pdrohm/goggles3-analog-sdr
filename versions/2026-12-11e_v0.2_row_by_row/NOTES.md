# v0.2 — linha a linha (2026-12-11)

Mais liso e menos atraso. Tudo medido no óculos (drone ligado, F4 5800).

| | v0.1 | v0.2 |
|---|---|---|
| quadros desenhados por segundo | 18–38 | 31–41 (o rádio entrega ~33 campos/s) |
| quadros pulados (`skip_draw` por rajada de 0,6 s) | 1–8 | 0 |
| atraso dentro do óculos (bytes do rádio -> tela) | ~30 ms | ~7 ms (4–10) |
| cópia para a tela (`dji_glasses`) | 12 ms | 0,9 ms |

## O que mudou
- `s2_sdr_fpvd --draw-rows`: a imagem vai para a tela em faixas de >= 12 linhas (~1 ms) enquanto o campo chega
  (`fpv_field_blit_color_rows`, `fpv_field_ready_y` em `fpv.c`). Mesma imagem que o desenho inteiro (teste no Mac).
- Fila de linhas 256 -> 512 e `--skip-rows 300` (antes 40): o desenho não pula mais o campo seguinte.
- Tela em RAM: `/dev/odji/sdr-canvas.bin` (antes arquivo em /data: escrita no flash e faltas de página).
  `--canvas-data` volta ao lugar antigo.
- `mod_sdr_view.so`: copia só as linhas novas (`hdr.reserved[2]` = campo << 16 | linhas prontas) e nunca lê a
  memória da tela de volta (linha larga num buffer comum + 3 cópias). Arquivo `odji/sdr-view.stats` a cada 2 s.
- Log do receptor: `lat_ms=média/máx` (bytes do rádio -> tela pronta).
- `watchdog.sh` (novo): se o log do receptor fica parado 30 s ("rádio surdo"), roda `bringup_on.sh` de novo.
  Teste: receptor congelado de propósito, vídeo de volta em 52 s. Desligar: `touch odji/watchdog-off`.
- `bringup_on.sh`: `--draw-rows`, força a parada de um receptor preso, liga o vigia, log com `>>` (o vigia corta acima de 4 MB).

## Não mudou (e por quê)
- Pausa entre rajadas (11–14 ms a cada 0,6 s): o decodificador já guarda o lugar; tirar exige mudar o gancho do rádio.
- `dji_media_server`: é o servidor da tela (`/dev/dji_display`), não pode parar. Usa ~60 % nos primeiros minutos
  depois de ligar e ~14 % depois.

## Instalar (óculos com a v0.1 e partida automática)
    adb push s2_sdr_fpvd /data/local/tmp/s2_sdr_fpvd
    adb push mod_sdr_view.so /data/local/tmp/odji/ui/mods/mod_sdr_view.so
    adb push bringup_on.sh watchdog.sh /data/local/tmp/odji/autostart/
    (depois desligar e ligar o óculos)
Volta para a v0.1 no óculos: `s2_sdr_fpvd.v01`, `odji/ui/mod_sdr_view.so.v01`, `odji/autostart/bringup_on.sh.v01`.
