# Goggles 3 Analog

[English](README.md) · **Português (Brasil)**

Receptor de vídeo **analógico 5,8 GHz dentro do DJI Goggles 3**, usando o próprio rádio do óculos (Sparrow2).
Sem receptor externo, sem módulo, sem antena extra: o óculos recebe o seu drone analógico sozinho.

**Site:** https://pdrohm.github.io/goggles3-analog-sdr/ · **Instalar:** [INSTALL.md](INSTALL.md#português) ·
**Mudanças:** [CHANGELOG.md](CHANGELOG.md)

![Vídeo analógico PAL gravado pelo DJI Goggles 3](docs/gallery/dvr-pal-indoor.gif)

**Fotos e vídeos:** [docs/gallery](docs/gallery/README.md#português), do primeiro ruído até o vídeo com cor e o console
em português. A ideia: abrir o FPV, e o conhecimento por trás dele, para todo piloto, sério ou de hobby.

## Versões

| Versão | Estado | Destaques |
|---|---|---|
| v0.2 | estável, [zip da versão](https://github.com/pdrohm/goggles3-analog-sdr/releases/tag/v0.2.0) | vídeo com cor, desenho em ~7 ms, vigia do rádio |
| v0.3 | beta, em `build/` | cor que aguenta sinal fraco |
| v0.4 | beta, em `versions/2026-12-12_v0.4_mode_switch/` | troca analógico / digital pelo menu, sem computador |
| **v0.5** | beta, testada no óculos, [zip da versão](https://github.com/pdrohm/goggles3-analog-sdr/releases/latest) | a plataforma tinkerglass: ANALOG em Select Aircraft, quatro antenas, barra rápida, menus em português |

## O que funciona

- Vídeo analógico **com cor** na tela do óculos (câmera PAL testada ao vivo; NTSC testado só em gravações).
  O rádio entrega ~33 campos/s, e todos vão para a tela.
- **Atraso baixo:** a imagem vai para a tela linha a linha, ~7 ms dentro do óculos (dos dados do rádio até a
  tela pronta).
- **Linha "Analog" nativa** no menu lateral da DJI: vídeo analógico, banda, canal, buscar canais, fechar vídeo.
- **Busca automática** nas bandas A, B, E, F, R e H (a banda L pode ser escolhida à mão), com busca fina de 1 MHz para achar o canal exato.
- **Partida automática:** ligue o óculos e em cerca de um minuto o analógico está pronto, sem computador.
- **Vigia do rádio:** se o rádio para de responder, ele é ligado de novo (~1 minuto).
- Controle de ganho rápido (sinal forte de perto) e tela **"SEM SINAL"** com chuvisco.
- O vídeo pausa com o menu da DJI aberto e volta quando o menu fecha.
- **v0.4 beta:** liga o analógico pelo menu em ~15 s; voltar ao digital reinicia o óculos. O óculos
  sempre liga no digital, com o menu Analog pronto.

Testado só no **Goggles 3, firmware 01.00.1600 (build 38460)**. Em outro build os scripts não fazem nada.

## Segurança

- **Nada é gravado em `/system`, `/vendor`, na partida ou no firmware do rádio.** O gancho do rádio fica só na
  RAM; desligar o óculos volta o rádio ao original.
- A partida automática grava só em `/cache/upgrade_test/` (3 arquivos) e `/data/local/tmp/`. Uma atualização
  da DJI ou um reset de fábrica apaga tudo.
- Só recebe. Nunca transmite.
- Use por sua conta e risco. Projeto independente, sem ligação com a DJI.

## Como funciona (resumo)

1. `goggles3-backup/scripts/duml_adb_enable.py`: liga o ADB root pelo USB (DUML), até desligar o óculos.
2. `build/hookx/`: gancho (Cortex-M7) carregado na RAM do Sparrow2 pelo Little Kernel; manda as amostras FM do
   vídeo pelo USB 3.
3. `build/fpvd/` + `build/fstream/`: receptor `s2_sdr_fpvd` (decodificador FM-CVBS com cor, sem libc).
4. `build/mods3x/`: carregador `LD_PRELOAD` na interface `dji_glasses` da DJI, mais os mods (menu nativo, vídeo,
   teclas).
5. `build/autostart/`: `persist.sh` (roda a cada partida pelo `upgrade_test load_cmd` original) e
   `bringup_on.sh` (liga o rádio e o receptor no próprio óculos).

Documentação técnica completa: [AGENTS.md](AGENTS.md) e [docs/](docs/) (em inglês).

## Pastas

| Pasta | O que tem |
|---|---|
| `build/` | fontes e binários de cada parte (gancho, receptor, mods da interface, partida automática) |
| `versions/` | cada versão que funcionou, com fontes, binários e `NOTES.md` |
| `docs/` | documentação técnica; `docs/plans/` tem os planos originais |
| `results/` | logs, imagens e medições de cada teste; `results/home2/test-log.md` é o diário completo dos testes |
| `tools/` | scripts de análise no computador |
| `goggles3-backup/` | só a parte segura do backup do óculos: regras de segurança, recuperação, script do ADB |
| `site/` | o site do projeto (GitHub Pages) |

As gravações brutas (I/Q) e o backup completo do óculos não estão no repositório.

## Créditos

Desde a v0.5 o receptor analógico, os menus e as travas de segurança são o
[tinkerglass](https://github.com/tinkerglass-org/tinkerglass) (Analog FPV, do MacieGx). Feito sobre o [OpenDJI](https://github.com/LAP87/OpenDJI), o [OpenGoggles](https://github.com/morrob955/OpenGoggles),
o [shramko-analog-fpv-link](https://github.com/AndriiShramko/shramko-analog-fpv-link) e o
[toolya](https://github.com/grom-labs/toolya). Veja o [THIRD-PARTY.md](THIRD-PARTY.md).

## Licença

AGPL-3.0-or-later (veja a [LICENSE](LICENSE)). Algumas partes vêm de projetos MIT e AGPL; veja o
[THIRD-PARTY.md](THIRD-PARTY.md).
