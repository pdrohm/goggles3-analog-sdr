# Plano: vídeo analógico aberto no DJI Goggles 3

Data: 2026-12-09. Óculos: Goggles 3, firmware `01.00.1600` (backup completo em `goggles3-backup/`).

Objetivo: um projeto open source que mostra vídeo analógico 5.8 GHz no Goggles 3, tão bom quanto o
plugin pago da Visor, e que qualquer pessoa pode usar.

## 1. O que existe (referências em `referencias/`)

| Projeto | Caminho | Estado | Licença |
|---|---|---|---|
| `LAP87/OpenDJI` (não clonado) | Rádio do próprio óculos, decodificação no óculos | Vídeo ao vivo; testado em G3 fw 1400 | MIT |
| `shramko-analog-fpv-link` | Mesmo método do OpenDJI + decodificador melhor (2 antenas) | Imagem boa, 4–7 fps, ~215–340 ms (modelo) | AGPL-3.0 |
| `goggles3-analog` | Dongle Wi-Fi TP-Link T3U Plus no Mac → óculos por USB | 60 fps, ~47 ms medido, precisa de cabo e Mac | AGPL-3.0 |
| `OpenG3` | Plataforma de mods (instalador, persistência) | Sem analógico | AGPL-3.0 |

Escolha: **caminho do rádio interno** (igual à Visor, sem peça extra). Plano B: **dongle externo**
(já funciona, serve para comparar a latência).

## 2. Feito hoje

- [x] Ler os 3 repositórios.
- [x] Compilar o decodificador `cvbs_snap` no Mac (clang) e rodar nas 5 gravações reais do shramko.
      Resultado igual ao README deles: `s8_1+s8_6` = 240/240 linhas, imagem limpa com OSD legível.
      Saída: `resultados/s8.png`, `resultados/t.png`.
- [x] Confirmar o firmware: `01.00.1600`, o mesmo que o shramko usa.

## 3. Fases

### Fase A — Decodificador no PC (sem óculos, sem drone, sem risco)
O maior problema hoje é a latência. Isto é só processamento de sinal.
1. [x] Decodificador **em fluxo**: já existe no branch `wip/stream-lanes-handoff` do shramko
   (checkout em `referencias/shramko-handoff/`). No óculos eles mediram 27–28 ns/amostra (2,2× tempo real) e
   idade da linha p50 0,76 ms.
2. [x] Rodado no Mac: 29 de 29 testes passam; stream sintético difícil (1/3 sem V-sync, cliques, 3 buracos):
   125/125 quadros certos.
3. [x] Otimização do render (item aberto deles): notch 1× por amostra + 1 interpolação por pixel, atrás de
   `-DCVS_RENDER_FIR=1`. Patch: `patches/cvbs_stream-render-fir.patch`.
   No Mac: decodificador 1,82 → 1,46 ns/amostra (−20 %). Imagem vs antiga: PSNR 41,5–57,7 dB (regra ≥ 35).
   29/29 testes, UBSan+ASan limpo, compila freestanding para A55 sem símbolos externos.
   **No óculos (A55, CPU2, 1,2 GHz, 2026-12-09):** só decodificador 26,6 → 23,6 ns/amostra (−11 %,
   2,4× → 2,8× tempo real); com o harness deles 31,0 → 27,9. Saída bit a bit igual ao Mac. Tudo apagado depois.
   Nota: usa 8 KB de pilha por linha.

   Nota de USB: na 1ª tentativa o script de ADB deu I/O error; `clear_halt` nos endpoints 0x04/0x85 resolveu.
4. [~] "Herringbone" / antena ruim — testado offline em `t_a0c` e `b5_0c` (2026-12-09):
   - Correção I/Q de 1 tap (global ou por blocos de 256–16384): rho 0,41 → 0, mas a antena ruim fica com
     0–10 linhas. **Descartado** como causa.
   - Espectro (`tools/iq_spectrum.py`): na antena ruim, o pico em 0 Hz (vazamento do LO) fica 8–9 dB ACIMA do
     vídeo; na antena boa de `b5_0c` fica 9 dB abaixo.
   - Passa-alta de DC (`tools/iq_dc_highpass.py`, janela 976): DC −30 dB, o blank da antena ruim vai de −0,27
     para −0,56 rad (a boa: −0,70). Explica a escala achatada, mas a antena ruim continua com 38 ‰ de cliques e
     0 linhas. MRC: 142 → 144 linhas (ganho pequeno).
   - Conclusão: o DC é parte do problema, não tudo. Próximo: ver o ganho/AGC do RF por antena no óculos (o
     verificador deles suspeitou do "gain state"), ou compensador widely-linear multi-tap.
5. [ ] Enviar como PR para o shramko (AGPL) — assim todo mundo ganha.

Ferramentas nossas em `tools/`: `iq_to_ph.py` (gravação → formato de fluxo), `bench_stream.c` (velocidade só
do decodificador), `psnr_pgm.py` (compara duas imagens).

### Fase B — Plano B no Mac (dongle externo)
1. Comprar um TP-Link Archer T3U Plus (~€15).
2. Seguir o README de `goggles3-analog`. Usa tinkerglass no óculos (roda da partição de dados).
3. Medir a latência com o teste de loop deles. Esse número é a nossa régua.

### Fase C — No óculos (rádio interno)
Revisão do OpenDJI (2026-12-09, `referencias/OpenDJI`, commit f528130):
- `s2_ap_bringup.py`: carrega as imagens de rádio originais do `/vendor` na RAM do rádio, confere 1 palavra
  (`0x894` = `0000a625`), troca 1 palavra (`0x898` → hook em `0x51000`), amplia a banda 5.8 GHz na RAM (só se
  `0x71047084` = `0a8009eb`), reinicia o serviço de rádio. Em erro: devolve o serviço. Nada em flash.
- O hook usa ~10 endereços fixos do firmware de rádio 1400. Comparação offline com o nosso backup (`vendor`,
  slot ativo): `ap` BLLK 316.716 e `l1c` BLLK 313.984 = iguais ao 1400; `scp` checksum igual; `cp` +12 bytes
  (o patch não usa o `cp`). Hashes dos arquivos diferem dos do shramko (cifra por build).
- Compilado no Mac (arm-none-eabi-gcc 16.2 + zig): `s2_ap_hook_g3.bin` (entrada `0x51000`), `s2_usb3_ctl`,
  `s2_sdr_daemon`, `die_probe`.
- **Build:** o hook foi provado no build `32055` (`ro.build.version.incremental`; OpenDJI chama de "1400", o
  shramko de "1600"). O nosso é `38460` (2026-10-19). `ap.img` do nosso: mesmo tamanho, hash diferente do shramko.
  Na `vendor` só há o 1600 (variantes `za530_lite` = ativa, `za530_pro`); nenhuma cópia do 32055
  (`tools/carve_imh.py`). Mirror DDD: lista só via JS, não confirmado.
- **Plano B (necessário):** sessão no óculos só até o LK: carregar as imagens originais na RAM do rádio, ler
  o `ap` decifrado (sem patch, sem hook), desligar. Offline: conferir `0x894` e os ~10 endereços do hook;
  se mudaram, criar perfil `TARGET_G3_38460` no `s2_ap_hook.c` e no `s2_ap_bringup.py`.
  **Feito (2026-12-09):** `0x894` = `0004b95c 0000a625` (igual ao 32055); L1C `0x71047084` = `0a8009eb`;
  as 9 funções do hook começam nos mesmos endereços. Sem ajuste. Dump em `s2_plain/` (PRIVADO).
- **Passo 5 FEITO (2026-12-09), build 38460:** `s2_ap_bringup.py` com `ODJI_PRODUCT=e3t_zv902` → hook
  `usb0bulk10 OPEN OK`, `2ca3:1020` a 5000 Mbps, `PONG` antes e depois do `dji_sdrs_agent`. Log:
  `resultados/passo5_bringup2.log`. 1ª tentativa: queda USB do adb no boot do LK (`Broken pipe`); a 2ª passou.
  Scan 5650–5950 MHz (`resultados/passo5_scan.log`): ruído rms ~2–4; picos ~60–120 que mudam de canal a cada
  leitura (rajadas Wi-Fi, não vídeo). `ant 0a3b g3`: 4 cadeias vivas (rms 25–37). `nf = MHz − 3186.5`.
  Arquivos removidos do óculos; hook fica na RAM até desligar.
- **Passo 6 (2026-12-09):** O4 não visto. Ruído de fundo ~3 igual com drone on/off (`resultados/passo6_scan*.log`).
  Picos do `scan` seguem ritmo de tempo (1 a cada 3 leituras; `1884` repetido = leitura velha), não frequência.
  Com hook ativo o O4 NÃO conecta (hook bloqueia TX); sem hook, conecta normal. Teste de sinal real: esperar VTX
  analógico (transmite sem parar). Ideia: o `scan` mede só 1 ms; para sinais em rajada usar `stream` longo.
- **Passo 7 (marcado 2026-12-10, casa de um amigo com drone analógico):** 1º teste real. Levar: óculos
  carregado, cabo USB-C de dados, Mac carregado. Saber: banda/canal do VTX (MHz) e NTSC ou PAL.
  Ordem: ADB → `die_probe` → `s2_ap_bringup.py` → `scan` no canal do VTX → `s2_sdr_daemon --analog <MHz>` → limpar.
- **Passo 7 FEITO em parte (2026-12-10, casa do amigo, VTX F4 5800 MHz, 25 mW, 1–2 m):** ADB ok (venv do
  `duml_adb_enable.py` recriado), bringup na 1ª tentativa (PONG). Scan: sinal largo 5780–5805, ruído ~3 fora.
  `s2_sdr_daemon --analog 5800 --frames 4 --ppm` → `ANALOG RX OK sig=-34dBm hsync=165 vsync=4 cvbs=1`, NTSC.
  1ª imagem real: `resultados/passo7_a5800.png` — formas da cena visíveis, mas sincronismo horizontal ruim e
  metade de baixo com ruído colorido. 5795: -50 dBm, cvbs=0. Logs `resultados/passo7_*`.
- **Passo 7 RESULTADO (2026-12-10, 4 m):** gravações brutas `resultados/passo7_iq/r4m/` (+ `raw/`). Decodificador novo do
  Fable (offline, Python): `tools/fable_decoder/paldec.py` → **imagem limpa**, 288/288 linhas:
  `resultados/passo7_fable/r4m_field.png`. Descobertas: a câmera é **PAL** (983,04 amostras/linha, 312 linhas), não NTSC;
  SNR ~30 dB (nível baixo não importa); portadora ~2–3 MHz fora do centro, o filtro corta o sync (Fable usa a queda de
  amplitude como H-sync). Algumas capturas fortes têm distorção I/Q sem causa achada (rho>0,08, descartadas).
  Sem comando de ganho/AGC no OpenDJI. Próximo: `tune 0a34` (5798,5) ou `bw 5`; costurar `stream04.bin`; portar
  para C no óculos e pôr na tela (mods OpenDJI já compilados em `referencias/OpenDJI/mods/build/`).
- **Teste 2 MHz mais baixo (2026-12-10):** `tune 0a34`/`0a33`, gravações `resultados/passo7_iq/r2mb/`. Sync trava
  (freq), mas a imagem fica PIOR: muito chuvisco perto do centro (a distorção I/Q que o Fable viu). Montagem de vários
  quadros falha (0/312 linhas, alinhamento V). Melhor: ficar em `0a36` (portadora fora do centro) + truque do Fable.
  Muitas capturas vêm sem portadora (amp ~2) mesmo com o drone ligado: causa não achada.
- **MARCO (2026-12-10 ~20:07): vídeo analógico AO VIVO na tela do G3, decodificado no próprio óculos.** Limpo, PAL,
  ~1,5–2,6 fps. Receita: SELinux permissive na RAM (`busybox devmem 0x17b6649 8 0x00`, só se `0x17b6648`=`0x01000100`)
  → `setprop dji.glasses_service 0` → `runcon u:r:dji_services:s0` + `LD_PRELOAD=ui/libodji_loader.so:ui/mods/mod_display_hook.so
  ODJI_MODS_DIR=ui/mods setsid dji_glasses -g -f` (em `/data/local/tmp/odji/ui/`); `mod_sdr_view` modificado em
  `build/mods3x/` (3× tela cheia, redesenha a 10 Hz para cobrir a "baleia" da DJI). Decodificador: `build/fabled/s2_sdr_fabled
  --daemon --live 5800` (porte em C do paldec, ~75–150 ms/captura no A55). Só ~40 % das capturas servem (padrão
  OK/RHO/NOSIG que se repete). Limite de fps: captura em instantâneos de 2 MB por USB + metade do quadro por captura.
  Para 25+ fps: caminho em fluxo (shramko `wip/stream-lanes`).
- Passo 5 mínimo: só `s2_ap_bringup.py` + `s2_usb3_ctl ping/scan`. SEM os mods de UI (`odji_analog_start.sh`
  injeta mods no `dji_glasses`; fica para depois). Desfazer: desligar o óculos.

Seguir os passos documentados pelos próprios projetos (OpenDJI e shramko). Regras:
- Antes de cada sessão: `goggles3-backup/scripts/verify_backup.sh` deve dizer `ALL OK`.
- Só coisas voláteis (somem ao desligar) ou com desfazer testado.
- Nunca escrever em `/system`, `/vendor`, bootloader ou firmware do rádio.
- Só recepção. Nunca transmitir.
- O Pedro aprova cada passo no óculos.

### Fase D — Teste de verdade
1. Drone analógico (Meteor75 Pro?) no R1 ou R8.
2. Medir glass-to-glass: LED na frente da câmera do drone, câmera lenta (240 fps) na lente do óculos.
3. Comparar: rádio interno vs dongle externo vs óculos analógico comum (~15–25 ms).

### Fase E — Produto aberto
Instalador de um clique, menu no óculos, troca digital ↔ analógico. Usar as ideias do OpenG3
(instalador, desinstalar com um clique).

**Meta decidida pelo Pedro (2026-12-09): fazer igual à Visor.** Como a Visor funciona (Oscar Liang, 2026-12-04,
https://oscarliang.com/dji-goggles-3-visor-analog-review/): instala 1 vez pelo PC; carrega sozinho ~10–20 s após
ligar; troca no menu do óculos (`Status → Switch` → Analog), ~10–20 s, sem desligar o óculos; 1 modo por vez
(digital OU analógico); 56 canais (Raceband), DVR 50/60 fps, 4:3/16:9, ~20 ms; sem sinal = tela de chuvisco.
Dois ao mesmo tempo: fora do escopo (1 rádio só). Ordem: (1) imagem analógica funcionando; (2) botão de um clique
pelo Mac/celular, com volta ao digital resetando só o rádio (sem desligar o óculos); (3) menu no óculos + carga
no boot. A carga no boot exige algo persistente no óculos: decidir com o Pedro como fazer isso com segurança
(nunca escrever em `/system`, `/vendor` ou no firmware do rádio).

## 4. Atenção

- **Backup privado:** `goggles3-backup/` tem chave privada e número de série. Nunca subir para git
  nem para nenhum site.
- **Licença:** usando código AGPL, o nosso projeto também é AGPL.
- **Garantia:** mexer no óculos pode afetar a garantia DJI. O risco é do dono.
- **Firmware:** não atualizar o óculos até a Fase C dar certo.

## 5. Próximo passo

Fase A, passo 4: herringbone (correção I/Q e DC por antena), offline nas gravações.
Depois: medir o patch do render no A55 e abrir PR no shramko (precisa do OK do Pedro: é público).
