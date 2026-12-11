# Goggles 3 analógico (v0.2)

Receptor de vídeo **analógico 5.8 GHz** dentro do **DJI Goggles 3**, usando o próprio rádio do óculos
(Sparrow2). Sem receptor externo, sem módulo extra: o óculos recebe o drone analógico sozinho.

*English below.*

![SEM SINAL](docs/sem_sinal.png)

## O que funciona na v0.2

- Vídeo analógico NTSC/PAL **com cor** na tela do óculos. O rádio entrega ~33 campos/s; todos vão para a tela.
- **Atraso baixo** (v0.2): a imagem vai para a tela linha a linha, ~7 ms dentro do óculos (v0.1: ~30 ms).
- **Vigia do rádio** (v0.2): se o rádio para de responder, ele é ligado de novo sozinho (~1 minuto).
- Linha **"Analog"** no menu lateral da DJI, com página própria: Vídeo analógico, Banda, Canal,
  Buscar canais, Fechar vídeo.
- **Busca automática** de banda e canal (bandas A, B, E, F, R, L), com busca fina de 1 MHz para achar o
  canal certo.
- **Partida automática**: liga o óculos e, em ~1 minuto, o modo analógico sobe sozinho, sem PC.
- Controle de ganho rápido (sinal forte de perto) e tela **"SEM SINAL"** com chuvisco quando o sinal cai.
- O vídeo pausa com o menu da DJI aberto e volta quando o menu fecha.

Testado só no **Goggles 3, firmware 01.00.1600 (build 38460)**.

## Segurança

- **Nada é gravado em `/system`, `/vendor`, partida ou firmware do rádio.** O gancho do rádio fica só na
  RAM; desligar o óculos volta o rádio ao original.
- A partida automática grava só em `/cache/upgrade_test/` (3 arquivos) e `/data/local/tmp/`.
  Uma atualização da DJI ou reset de fábrica apaga tudo.
- Só recebe. Nunca transmite.
- Use por sua conta e risco. Projeto independente, sem ligação com a DJI.

## Como funciona (resumo)

1. `tools/` + `goggles3-backup/scripts/duml_adb_enable.py`: liga ADB root pelo USB (DUML).
2. `build/hookx/`: gancho (Cortex-M7) carregado na RAM do Sparrow2 pelo Little Kernel; entrega o FM do
   vídeo pelo USB 3.
3. `build/fpvd/` + `build/fstream/`: receptor `s2_sdr_fpvd` (decodificador FM-CVBS com cor, sem libc).
4. `build/mods3x/`: loader `LD_PRELOAD` na interface `dji_glasses` + mods (menu nativo, vídeo, teclas).
5. `build/autostart/`: `persist.sh` (roda a cada partida pelo `upgrade_test load_cmd` stock) e
   `bringup_on.sh` (liga o rádio e o receptor no próprio óculos).

A versão pronta está em `versoes/2026-12-11e_v0.2_linha_a_linha/` (fontes + binários + `LEIA.md`).
A v0.1 continua em `versoes/2026-12-11d_partida_automatica/`.

## Documentação e testes

- `resultados/casa2/placar.md`: diário completo de todos os testes (o que funcionou e o que não).
- `PLANO-ANALOGICO.md`, `PLANO-CASA.md`: planos.
- `goggles3-backup/docs/`: segurança, recuperação, análise do óculos.
- `resultados/`: logs, imagens e medições dos testes. As gravações brutas (I/Q) não estão no repositório.
- `versoes/`: cada versão que funcionou, com notas.

## Licença

AGPL-3.0-or-later (veja `LICENSE`). Partes vêm de projetos MIT/AGPL; veja `THIRD-PARTY.md`.

---

## English

Analog 5.8 GHz FPV receiver **inside DJI Goggles 3**, using the goggles' own Sparrow2 radio. No external
receiver. v0.2: colour NTSC/PAL video (~33 fields/s from the radio, all drawn), drawn row by row
(~7 ms inside the goggles), a watchdog that restarts a radio that stops answering, native "Analog" entry in the DJI side menu, automatic
band/channel scan with 1 MHz fine search, boot autostart (no PC), fast gain control and a "SEM SINAL"
(no signal) snow screen. Tested only on Goggles 3 firmware 01.00.1600 (build 38460).

Nothing is written to `/system`, `/vendor`, the bootloader or the radio firmware; the radio hook lives in
RAM only. Autostart writes 3 files to `/cache/upgrade_test/` and files in `/data/local/tmp/`. Receive
only. Use at your own risk. Not affiliated with DJI. Docs are mostly in Brazilian Portuguese.
