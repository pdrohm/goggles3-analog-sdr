# Partida automática + correções (2026-12-11)

- `persist.sh` vai em `/cache/upgrade_test/persist.sh`. O binário stock `upgrade_test load_cmd`
  roda o comando salvo em `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` a cada partida
  (ideia do OpenGoggles, morrob955, MIT). Ele re-arma sozinho após 8 s.
- `bringup_on.sh` vai em `/data/local/tmp/odji/autostart/`: liga o gancho do rádio (só RAM) e o
  receptor `s2_sdr_fpvd` no canal de `odji/menu-page.state`.
- Desligar a partida: `touch /data/local/tmp/odji/autostart-off`.
- Remover tudo: apagar `persist.sh` e `UP_INFO_BLK_UP_TEST_SAVED_CMD` e esvaziar
  `/cache/upgrade_test/upgrade_info`.
- Testado em partida a frio (boot 425): tudo ligado ~55 s depois do persist.sh.
- menu-inject: thread que lê o Owner (+0x30) do menu principal; Owner = 0 -> menu fechou -> vídeo volta.
- s2_sdr_fpvd: 3 rajadas sem campo -> decodificador recomeça do zero (antes travava quando o VTX chegava perto).
- s2_sdr_fpvd (17:03): sem imagem -> chuvisco cinza animado + "SEM SINAL B4 F MHZ" (antes: tela de depuração com espectro/cascata). Busca mostra "BUSCANDO".
- Ganho mais rápido: rajadas de 6 MiB (~0,4 s, `--stream-mib 6` em bringup_on.sh) e passos maiores ao estourar (-9/-6/-3).
