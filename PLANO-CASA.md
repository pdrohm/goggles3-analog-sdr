# Plano de casa: receptor analógico aberto no Goggles 3

Data: 2026-12-10. Continua o `PLANO-ANALOGICO.md`. Meta: fazer igual à Visor.
"Sem TX" = dá para fazer sem transmissor. "Com TX" = precisa de um VTX analógico ligado.

## 1. Onde estamos

- Vídeo analógico ao vivo na tela do G3, decodificado no próprio óculos. PAL, limpo, preto e branco.
- Lento: 1,5–2,6 quadros por segundo. Só ~40 % das capturas servem (padrão OK / RHO / NOSIG).
- Cada captura é uma "foto" de 16 ms do rádio (2 MB). Só 10,9 ms servem = 166 linhas = meio campo.
- O decodificador `fabled` gasta 75–158 ms por captura no A55. Isso é 7–14× mais lento que o tempo real.
- Para 25+ fps: captura sem parar ("fluxo") + decodificador linha a linha. O shramko já tem a base.

## 2. Fases (nesta ordem)

### Fase 1 — Por que perdemos 60 % das capturas
**Meta:** achar a causa do padrão OK / RHO / NOSIG e passar de 40 % para 90 %+ de capturas boas.

**Já medido hoje nas gravações (primeira medida, falta confirmar):**
- O rádio troca de **ganho** sozinho. Ganho = quanto ele amplifica o sinal. São 3 estados, cada um dura ~100–300 ms.
- Com o drone DESLIGADO (`rec/`) o padrão continua: ruído com rms ~2–3 ou rms ~61–67. Diferença de ~28 dB.
- Com o drone ligado (`r4m/`): baixo = rms ~3 (NOSIG; o vídeo está lá, mas fraco demais);
  médio = rms ~37, rho 0,01 (OK); alto = rms 125–215, pico até 2047 = teto do conversor (RHO: o sinal estoura).
- As duas antenas mudam juntas. Então **não é** troca de antena, nem tempo do anel/DMA, nem defeito I/Q fixo.
  O "rho alto" é efeito do sinal estourado no ganho alto. `r4m/stream04.bin` mostra os 3 níveis em sequência.
- Hipótese: o AGC (controle automático de ganho) do firmware fica "caçando" porque não acha sinal DJI.
  Pode estar ligado aos 2 "scan slots" que o hook usa para sintonizar (`tune_5g_sync` em `s2_ap_hook.c`).

**Tarefas sem TX, sem óculos (gravações):**
1. Script `tools/gain_states.py`: para cada arquivo de `r4m/`, `raw/`, `r2m/`, `r2mb/`, `rec/` dar rms, pico, rho,
   espectro e o estado (baixo/médio/alto). Usar só os bytes depois de `0xA0000` (o começo do anel é lixo).
2. Linha do tempo em `r4m/stream04.bin`, `rec/stream04.bin`, `rec/stream08.bin`: quanto dura cada estado.
3. Tentar decodificar os estados ruins no `paldec.py`: no baixo, filtro estreito em volta da portadora; no alto,
   filtro só do lado da portadora (corta a imagem espelhada). Se der imagem, ganhamos capturas sem mexer no rádio.
4. Refazer a conta do teste `0a34`/`0a33` (`r2mb/`) separando por estado de ganho. O "ficou pior" pode ter sido o ganho.
5. Procurar o AGC no dump privado `s2_plain/` (tabela de ganho, registrador do estado). Lista de endereços candidatos.

**Tarefas com óculos, sem TX** (o ruído já mostra o estado: rms 2 ou 61):
6. Ler os candidatos com `s2_usb3_ctl r32` enquanto captura. Achar o registrador que acompanha o rms.
7. Travar o ganho com `w32` (só RAM, some ao desligar). **Precisa do OK do Pedro**: é escrita em registrador do rádio.

**Com TX:** confirmar a 2 m e a 10+ m (longe, o estado bom muda: o "alto" vira o certo).
**Passa se:** 100 capturas seguidas, ≥ 90 boas, nas duas distâncias. **Falha se:** ganho não trava e o item 3 não dá imagem.
**Esforço:** itens 1–5: 1–2 sessões. Itens 6–7: 1 sessão no óculos.

### Fase 2 — Decodificador linha a linha (sai do modelo de "foto")
**Meta:** decodificar em fluxo: cada linha sai pronta assim que chega, sem esperar a captura inteira.
**Base:** `referencias/shramko-handoff/wip/stream-lanes/stream/cvbs_stream.c` (23,6–27,9 ns/amostra no A55;
o limite do tempo real é 65). Ele mantém a contagem de linhas mesmo sem V-sync (resolve o "1 em 3 sem V-sync").
**Tarefas (tudo sem TX, sem óculos):**
1. `tools/iq_to_ph.py` nas capturas boas de `r4m/` → rodar no `cvbs_stream` em modo PAL. Ver se trava o H-sync.
2. Problema conhecido: a portadora está ~3 MHz fora do centro e o filtro corta o sync. O `paldec` usa a queda de
   amplitude. O fluxo do shramko manda só fase (1 byte por amostra), sem amplitude. Saídas: sintonizar para o
   sync caber no filtro (ver Fase 1, item 4), ou detectar o sync pelo "ruído de fase" quando a portadora some.
3. Levar o que o `paldec.c` faz melhor (PAL, sync por amplitude, auto PAL/NTSC) para o `cvbs_stream`.
4. Costurar várias capturas em um fluxo falso com buracos e conferir a contagem de linhas.
**Passa se:** mesmas linhas do `paldec.py` (PSNR ≥ 35 dB, medida de "quão igual" duas imagens são), saída igual
com qualquer tamanho de pedaço, ≤ 40 ns/amostra no A55. **Esforço:** 2–3 sessões.

### Fase 3 — Captura contínua (25+ fps)
**Meta:** o rádio manda amostras sem parar e sem buracos. PAL = 15.625 linhas/s, 50 campos/s.
**Números de USB (15,36 milhões de amostras/s):**
| Formato | Precisa | Medido hoje |
|---|---|---|
| I/Q bruto, 2 antenas | 122,9 MB/s | — |
| I/Q bruto, 1 antena | 61,4 MB/s | 8,7 MB/s nosso (`streamraw`), 15,8–25,5 shramko, com buracos |
| Fase 1 byte/amostra (FM já feito no rádio) | 15,4 MB/s | 4,1 MB/s (`CMD_IQ_DEMOD_S8` antigo) |
O cabo interno é USB 3.0 (5000 Mbps): sobra. **O gargalo é o código do hook no núcleo M7 do rádio**, não o USB.
**O que o hook precisa fazer** (faixa B do shramko, `CMD_IQ_STREAM_PH` 16): FM no M7 com tabela (sem divisão),
pedaços de 1 ms com cabeçalho e índice de amostra (buraco vira salto de índice), escolher a melhor antena por
pedaço, parar com qualquer comando novo. No A55: `s2_sdr_daemon --stream` (faixa D), leitura assíncrona.
**Sem TX, sem óculos:** compilar faixas A–D no Mac, rodar os testes de host, ler `ap_STATUS.md` e `HANDOFF.md`
(a revisão da rodada 2 não rodou). Conferir os endereços do hook novo contra o nosso build 38460.
**Com óculos, sem TX:** `bench`, vetor de teste, 60 s de ruído sem buracos. **Com TX:** imagem ao vivo.
**Passa se:** 60 s a ≥ 15,4 MB/s, 0 buracos; depois ≥ 25 fps na tela. **Esforço:** 3–5 sessões (a parte mais difícil).

### Fase 4 — Direto na tela + medir latência
**Meta:** escrever as linhas direto no buffer da tela e medir o atraso de verdade.
- Hoje: `sdr-canvas.bin` em arquivo + `mod_sdr_view` redesenha a 10 Hz. Isso sozinho limita a 10 fps.
- Passo curto: canvas em memória compartilhada (tmpfs) e redesenho a cada quadro novo, no `build/mods3x/.../sdr_view.c`.
- Passo final: faixa C do shramko (`stream/plane/sdr_plane_out.c`), plano VIDEO0 com ordem 2. Defeitos abertos
  C1–C5 em `FINDINGS-hw-2026-12-08.md` (trava em 50 Hz, imagem rasgada, crash ao sair, core no `/blackbox`).
- Latência "glass-to-glass" (da lente da câmera até a tela): LED na frente da câmera do VTX + celular em câmera
  lenta 240 fps na lente do óculos (precisão ~4 ms). Sem TX: medir só a idade de cada linha com replay.
**Passa se:** ≤ 50 ms no primeiro alvo; depois ≤ 20 ms (Visor ~20 ms). **Precisa de TX** para o número final.
**Esforço:** 2–3 sessões.

### Fase 5 — Cor (PAL, subportadora de 4,43 MHz)
**Meta:** imagem colorida. Tudo offline, sem TX.
1. Tirar o passa-baixa de 3 MHz do `paldec.py` e medir a energia em 4,43 MHz e o "burst" (rajada de cor no começo
   de cada linha) nas capturas boas de `r4m/`.
2. Risco: o filtro do rádio passa só ~±5,5 MHz e a portadora está fora do centro. A cor pode estar cortada.
   Se estiver: testar `bw 5` (mais largo) em uma sessão com TX.
3. Se o burst existe: decodificador PAL com linha de atraso (média de 2 linhas), primeiro em Python, depois em C.
**Passa se:** barras de cor ou cena com cores certas em uma gravação. **Falha honesta:** sem burst = sem cor nesta largura.
**Esforço:** 1 sessão para saber se dá; 2–3 para fazer.

### Fase 6 — Busca de canais e PAL/NTSC automático
- Tabela das bandas A, B, E, F, R (Raceband) e mais as que a Visor lista (56 canais). `nf = MHz − 3186,5`.
  Conferir até onde o rádio sintoniza (testado: 5650–5950 MHz).
- A busca tem de medir em estado de ganho conhecido (Fase 1). Senão o canal certo parece vazio 2 de 3 vezes.
- Critério de "tem vídeo": pico de linha (15.625 Hz PAL / 15.734 Hz NTSC), não só força do sinal (Wi-Fi engana).
- PAL/NTSC: `detect_std` do `paldec` já faz. O daemon antigo errou (disse NTSC). Testar com `r4m/` (PAL) e as
  gravações `s8` do shramko (NTSC).
**Sem TX:** lógica e testes com gravações; `rec/` deve dar "sem vídeo". **Com TX:** achar o canal em < 10 s.
**Esforço:** 1–2 sessões.

### Fase 7 — Uso igual ao da Visor
1. **Um clique no Mac:** script `g3 analog on|off`. Junta: `verify_backup.sh` → ADB → `s2_ap_bringup.py` →
   checagem do devmem → `dji_glasses` com os mods → `s2_sdr_fabled --daemon --live`. Sem TX para escrever; com óculos para testar.
2. **Voltar ao digital sem desligar:** o hook bloqueia o TX, então o O4 não conecta. `CMD_RESTORE_DIGITAL` só
   repõe a sintonia. Estudar no `s2_ap_bringup.py` como recarregar as imagens originais do rádio (reset só do rádio).
3. **Menu no óculos:** mods `analog-menu` / `menu-inject` do OpenDJI (já compilados). Banda, canal, busca, voltar.
4. **Carga no boot (por último, decidir com o Pedro):** só arquivos em `/data`. Nunca `/system`, `/vendor`, rádio.
   - Risco do SELinux permissive: é uma escrita na memória do kernel (`devmem 0x17b6649`). Só vale para o build
     38460. Em outro firmware o endereço muda e pode travar o óculos. Manter a checagem `0x17b6648 = 0x01000100`.
   - Com permissive o óculos fica menos protegido até desligar.
   - No boot, um erro pode repetir a cada ligada. Exigir: trava de segurança (botão ou arquivo que desliga a carga)
     e auto-desligar se o boot anterior não terminou. 3 crashes do `dji_glasses` = modo seguro da DJI.
**Passa se:** digital → analógico → digital sem desligar, 10 vezes seguidas. **Esforço:** 3–4 sessões.

### Fase 8 — Devolver para o shramko / OpenDJI
Candidatos: patch do render (`patches/cvbs_stream-render-fir.patch`), a descoberta do ganho (Fase 1), PAL + sync
por amplitude, perfil do build 38460. **É público: só com o OK do Pedro.** Antes: tirar número de série, nada de
`goggles3-backup/` nem `s2_plain/`. Código AGPL-3.0 (OpenDJI é MIT). **Esforço:** 1 sessão por PR.

## 3. O que comprar

- **Câmera + VTX analógico em uma peça só (AIO, "tudo em um"), tipo whoop.** Procurar nas especificações:
  5.8 GHz; potência **25 mW** (se for ajustável, que tenha 25 mW); 40 ou 48 canais **com Raceband**;
  chave ou menu **PAL/NTSC**; antena já soldada; mostrador ou LED de canal; entrada 3,3–5,5 V (1S) ou 5 V.
  Custa em geral US$ 15–25. Conferir tudo isso no anúncio antes de comprar.
- **Energia:** bateria 1S (300–450 mAh) com o mesmo conector da peça + carregador 1S. Ou cabo USB 5 V,
  só se o anúncio disser que aceita 5 V.
- O Meteor75 do Pedro é digital (O4). Ele **não** serve de transmissor analógico.
- Opcional: mini ventilador USB (o VTX esquenta parado). Para a Fase 4: celular com câmera lenta 240 fps e um LED.

## 4. Regras de segurança

- Antes de cada sessão: `goggles3-backup/scripts/verify_backup.sh` deve dizer `ALL OK`.
- Só coisas voláteis (somem ao desligar) ou com desfazer testado.
- Nunca escrever em `/system`, `/vendor`, bootloader ou firmware do rádio.
- Só recepção. Nunca transmitir.
- O Pedro aprova cada passo no óculos.
- Drone/VTX a **1,5–2 m ou mais** do óculos. Perto demais o sinal estoura o receptor.
- **VTX nunca ligado sem antena** (queima o amplificador).
- VTX na bancada esquenta: sessões curtas, ventilador, desligar se estiver quente ao toque.
- Em todo binário nosso no óculos: `ulimit -c 0` (não encher o `/blackbox` com cores). Nunca matar o `dji_glasses`.
- Não atualizar o firmware do óculos. `goggles3-backup/` e `s2_plain/` são privados: nunca subir.
- **Desfazer tudo = desligar e ligar o óculos.** O hook, o permissive e os mods vivem só na RAM.

## 5. Primeiras 3 tarefas da próxima sessão (sem óculos, sem TX)

1. Escrever `tools/gain_states.py` e rodar em todas as pastas de `resultados/passo7_iq/`. Saída: tabela
   arquivo → rms, pico, rho, estado. Conferir se todo NOSIG = ganho baixo e todo RHO = ganho alto.
   Medir a duração de cada estado nos 3 `stream0*.bin`.
2. No `paldec.py`: tentar tirar imagem de `r4m/p0c_4.iq` (ganho baixo) e `r4m/p0c_2.iq` (ganho alto) com os
   filtros da Fase 1, item 3. Contar linhas boas. Comparar com `r4m/p0c_1.iq` (bom).
3. Converter `r4m/p0c_1.iq` e `r4m/p0c_5.iq` com `tools/iq_to_ph.py` e rodar no `cvbs_stream` em PAL.
   Anotar: travou o H-sync? Quantas linhas? Isso decide o caminho da Fase 2.

---

## PRÓXIMOS PASSOS (escrito em 2026-12-10, 23h40) — rumo "igual ou melhor que a Visor"

**Decisão do Pedro:** tudo dentro do óculos, embarcado, vídeo liso com cor. Largar as melhoras pequenas do modo "foto".

**Onde estamos:**
- Modo "foto" ao vivo no óculos: 6–7 imagens por segundo, com cor (`s2_sdr_fpvd --daemon --live 5800 --color --sat 300`; `--sat` é em %).
- Modo novo "fluxo": o chip de rádio faz o FM e manda 1 byte por amostra (`demodf8`, em `build/hookx/`).
  11,9 MB/s = 78 % do tempo real. Imagem conferida: campos inteiros limpos em sequência (`resultados/casa2/f8_crude2.png`).
- O decodificador do óculos ainda NÃO lê o fluxo. Por isso o fluxo ainda não aparece na tela.
- Medidas e detalhes: `resultados/casa2/placar.md`. Gravações: `resultados/casa2/rec3/` (privadas).

### Passo 1 — Decodificador lê o fluxo (Mac, sem óculos)
- Entrada nova no `build/fstream/fpv.c`: fase de 1 byte, 15,36 MSPS, 256 códigos = 2 pi, 1 antena.
- Luma: filtro + decimação a partir da fase. Sync por frequência (não há amplitude neste fluxo).
- Buracos não têm marca: achar pelo salto do sync horizontal e ressincronizar em poucas linhas.
- Teste: `rec3/f8on/odji/f8run_1.bin` e `rec3/f8on2/f8run_6.bin`. **Passa se:** >= 90 % das linhas dos trechos sem buraco saem boas
  e os campos montam sozinhos pelo V-sync.

### Passo 2 — Cor no fluxo (Mac)
- A cor já sai do discriminador em taxa cheia; o fluxo é exatamente isso. Ligar o caminho de cor na entrada nova.
- Trava de cor causal (linha a linha, com memória do cristal), porque não há mais "captura inteira".
- **Passa se:** as cores batem com as das fotos da mesma cena (`rec3/f8on2/odji/p0c_*.iq`). **Risco:** 6 bits de I/Q na tabela podem sujar a cor.

### Passo 3 — Daemon em fluxo no óculos (precisa do óculos + drone, 5 min)
- `s2_sdr_fpvd --stream`: lê o `demodf8` sem parar, decodifica linha a linha, publica o canvas a cada V-sync.
- Medir: campos por segundo na tela, atraso, uso do A55. **Meta:** >= 35 campos por segundo com cor.

### Passo 4 — Fechar os 22 % que faltam no rádio (óculos + drone)
- Conta mais barata (meta <= 30 ns por amostra): laço em assembly, 8 amostras por passo.
- Marcar os buracos no fluxo (contador de amostras por pedaço), para o decodificador não ter de adivinhar.
- Achar quem toma o processador por 5–9 ms (16 vezes por segundo).
- **Passa se:** 15,36 MB/s por 60 s com zero voltas perdidas.

### Passo 5 — Ganho do rádio
- Um terço do tempo o rádio fica em ganho baixo (imagem borrada). Achar o registrador do AGC e travar no ganho médio.

### Passo 6 — Embarcar (decidir com o Pedro antes)
- Ligar sozinho ao iniciar, sem o Mac. Menu no óculos para trocar digital / analógico, sem desligar.
- Precisa de algo gravado no óculos. Nunca em `/system`, `/vendor`, bootloader ou firmware do rádio. Ter desinstalar de um clique.
- Lista de canais (bandas A, B, E, F, R), busca automática, DVR.

### Regras que continuam
- Tudo volátil até o Passo 6. Só recepção. O Pedro aprova cada tipo novo de passo no óculos.
- Limpar `/data/local/tmp` no fim. Sem commit, push ou upload.
- Pegadinhas do rádio: prioridade do hook <= 31; não usar 0x73300000 como fila grande; o bringup precisa do `die_probe` no óculos.

---

## ESTADO (2026-12-11, madrugada) — passos 1 e 2 feitos no Mac

- **Passo 1: FEITO.** O `fpv.c` lê o fluxo (`fpv_feed_ph8`). 91–96 % das linhas boas nas 6 gravações; os campos montam sozinhos pelo V-sync.
- **Passo 2: FEITO na simulação, NÃO provado em cena real.** Cor causal: matiz <= 2 graus nas barras. A cena gravada não tem cor forte e o rádio estava em ganho alto.
- **Passo 3: PREPARADO, não testado.** `build/fpvd/s2_sdr_fpvd --stream`. Detalhes e números em `resultados/casa2/placar.md` (fim).

### Teste do passo 3 no óculos (5 min, óculos + drone, pedir OK ao Pedro)
1. Bringup com `build/hookx/s2_ap_bringup.py` (hook compilado com `HOOK_DEFS="-DHOOK_PRIO=0x1eu" ./build.sh`), `die_probe` no óculos.
2. `s2_sdr_fpvd --daemon --live 5800 --stream --verbose` (sem cor). Ler no log: `kBps` (tempo real = 15360), `fields`, `decode_pct`, `fps_x10`.
3. O mesmo com `--ph-lin`, depois com `--color --sat 150`. Anotar os 4 casos.
4. Conferir a sintonia: o nível de apagamento tem de ficar perto de -5 MHz (portadora no lado negativo). Se não, o fluxo não trava.
5. Limpar `/data/local/tmp`.
**Se `decode_pct` passar de ~80:** o A55 não aguenta em 1 núcleo. Opções: `--ph-lin`, cor em outro processo/núcleo, ou cor a cada 2 linhas.

### Mudanças na ordem dos passos (pelo que as gravações mostraram)
- **Passo 5 (travar o ganho) sobe para logo depois do passo 3.** Em ganho alto o claro vira chuvisco e a cor não presta; em ganho baixo não há imagem.
  Sem a trava, o fluxo liso não fica bonito. Pista: o daemon do OpenGoggles registra `gain_word` do AGC a cada quadro.
- **Passo 4, item novo: marcar os buracos.** O hook põe um cabeçalho em cada pedaço USB (contador + amostras puladas antes dele) e o daemon chama
  `fpv_skip()`. Isso devolve o terço das linhas que hoje se perde. O decodificador já está pronto e testado para isso.
- **Passo 4, item novo: tirar o DC antes da tabela** (uma subtração por amostra). O DC do rádio bate com a portadora e suja a cor dos pixels escuros.

### OpenGoggles (github.com/morrob955/OpenGoggles, MIT, olhado em 2026-12-11; só leitura, nada executado)
Mesmo óculos, mesmo firmware (v01.00.1600, build 38460), mesma origem (OpenDJI). Clone de estudo fora do projeto.
**O que eles têm e nós não:**
| O quê | Onde | Para qual passo nosso | Dificuldade / risco |
|---|---|---|---|
| Bringup do rádio rodando no próprio óculos, em shell | `analog_bundle/bringup_on.sh` | 6 (sem Mac) | média; é o nosso `s2_ap_bringup.py` em shell |
| Ligar sozinho no boot pelo gancho de fábrica `upgrade_test`, só em `/cache/upgrade_test/` e `/data/local/tmp/odji/` | `app/persist.sh` | 6 | média; usa `devmem` em endereço fixo do SELinux (só serve no build 38460) |
| Desinstalar em um clique | `app/analog_feature.py`, função `unroot()` | 6 | fácil |
| Menu dentro do óculos: canais, bandas A B E F R L D U O H X, 4900–6000 MHz, busca automática, DVR, temas, voltar ao digital | `analog_bundle/mods/mod_opengoggles.so` (só binário) | 6 | fácil de usar, difícil de mudar (não há fonte) |
| ADB root sem o DJI Assistant (DUML 0x07/0x64) | `app/enable_adb.py` (Windows) | 6 | fácil de portar para o Mac |
| Telemetria do AGC (`gain_ok`, `gain_word`, `gain_b3`) | strings do `s2_sdr_daemon` | 5 | pista, não solução; não achei trava de ganho neles |
**O que nós temos e eles não:** fluxo contínuo com FM dentro do rádio (`demodf8`), cache ligado no M7, decodificador linha a linha, cor causal, medidas.
O README deles não dá fps nem atraso.
**Cuidados:** nada deles grava em `/system`, `/vendor` ou no firmware do rádio (igual à nossa regra). Mas o boot automático refaz o bringup do rádio
sozinho a cada ligada; se falhar, o rádio fica parado no carregador até desligar e ligar. O `/cache` some com reset de fábrica ou atualização.
**Proposta:** no passo 6, usar o método deles de boot (`upgrade_test` + `/cache`) e o `unroot()`, com o nosso daemon e o nosso hook. Decidir com o Pedro antes.
