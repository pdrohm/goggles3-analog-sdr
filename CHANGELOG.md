# Changelog

## v0.2.0 (2026-12-11)

Mais liso e menos atraso (medido no óculos, drone ligado).

- Desenho linha a linha (`--draw-rows`, padrão): atraso dentro do óculos ~30 ms -> ~7 ms.
- Nenhum quadro pulado (antes 1–8 a cada 0,6 s): fila de linhas 512, `--skip-rows 300`.
- Tela em RAM (`/dev/odji/sdr-canvas.bin`), sem escrita no flash.
- `mod_sdr_view`: copia só as linhas novas e não lê a memória da tela de volta (12 ms -> 0,9 ms por cópia).
- Novo `watchdog.sh`: se o rádio para de responder, `bringup_on.sh` roda de novo (vídeo de volta em ~1 min).
- Medidas novas: `lat_ms` no log do receptor, `odji/sdr-view.stats`.
- Teste `test_sdr_view` corrigido (3x tela cheia) + teste de cópia por linhas.
- Correção: o rádio entrega ~33 campos/s (a v0.1 dizia ~45).

## v0.1.0 (2026-12-11)

Primeira versão pública.

- Vídeo analógico com cor no Goggles 3 pelo rádio interno (Sparrow2).
- Menu nativo "Analog" (último item do menu lateral) com banda, canal, busca e fechar vídeo.
- Busca automática com busca fina de 1 MHz (acerta F4 5800 em vez de A4/B4).
- Partida automática a cada boot (`/cache/upgrade_test`), rádio ligado no próprio óculos.
- O vídeo volta quando o menu da DJI fecha (inclusive com VOLTAR).
- Decodificador recomeça sozinho após ~1 s sem imagem (antes travava com o drone perto).
- Ganho mais rápido (rajadas de 0,4 s, passos -9/-6/-3).
- Tela "SEM SINAL" com chuvisco no lugar da tela de depuração.
