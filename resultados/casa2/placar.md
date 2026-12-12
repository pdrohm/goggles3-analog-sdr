# Placar do decodificador fstream (loop de testes offline)

Testes: `build/fstream/test.sh` (regressão) e `build/fstream/robust.sh` (robustez).
Regra: uma mudança só fica se nada piora. Pisos: luma MID >= 0,973, HIGH >= 0,877, LOW >= 0,551; hashes de chunk iguais;
cor: 8 pares batem, sinal errado 0, matiz simulada <= 3 graus; custo com cor <= 7,6 ns/amostra (Mac M4).

## Metas
| # | Meta | Estado |
|---|---|---|
| 1 | Robustez: entradas hostis, sem crash, sem NaN (ASan + UBSan) | PASSA (rodada 1) |
| 2 | Azul escuro com saturação >= 0,8 na simulação, em todos os desvios de portadora | FALHA: x0,52 em -4,8 MHz; varia de 0,52 a 1,44 com o desvio |
| 3 | Trava de cor com o apagamento em -5,2 MHz (rajada invertida na simulação) | FALHA: sem trava |
| 4 | Cor também em linhas de ganho alto | não feito |
| 5 | Trava de cor causal no modo contínuo (stream) | não feito |
| 6 | 0 V-sync falso com drone desligado; ruído puro não pode dar linhas "boas" | PASSA (rodada 2): drone desligado = 0 linhas, 0 V-sync. Resto: `burst_then_zero` ainda dá 60 linhas |
| 7 | LOW melhor que 0,551 | 0,618 (rodada 2); piso novo = 0,618 |
| 8 | Custo com cor <= 7,6 ns/amostra | PASSA: 7,5 |

## Rodadas
- **Rodada 1 (2026-12-10):** criado `robust.sh`. 12 entradas hostis x 3 tamanhos de pedaço com ASan/UBSan: sem crash, sem NaN.
  Simulação 6 a 27 dB: trava sempre, matiz <= 3 graus. Achados novos: metas 2, 3 e 6 acima. Rodadas sem ganho seguidas: 0.
- **Rodada 2 (2026-12-10):** `acq_consistent()` em `acquire()`: o sync tem de cair no mesmo lugar na 1a e na 2a metade das linhas.
  Drone desligado: 1497 linhas / 1 V-sync falso -> 0 / 0. Ruído, sinal estourado, 1 antena morta: 0 linhas. LOW 0,551 -> 0,618.
  MID 0,973 e HIGH 0,877 iguais, hashes iguais, cor igual (8 pares, sinal errado 0, matiz 2 graus), 7,4 ns/amostra.
  Custo: no fluxo real `r4m/stream04.bin` as linhas caem de 2130 para 1987 (-7 %, em ganho baixo); V-syncs achados 2 -> 5 (o certo seria ~7).
  Mantida. Rodadas sem ganho seguidas: 0. Próxima: meta 2 (azul) ou meta 5 (cor no modo contínuo).
- **Sessão no óculos (2026-12-10, noite, drone ligado, aprovada pelo Pedro):** gravações novas em `resultados/casa2/rec3/`
  (`n0a36/` e `n0a2c/`: 40 capturas 0c + 8 de 04 + 8 de 08 + 2 fluxos cada; `sweep/`: 6 capturas em 9 sintonias). 426 MB, privadas.
  `n0a36`: campo 312/312, 41 de 56 com trava de cor. `n0a2c` (portadora no centro): rajada 2200 normais / 1 invertida, mas o luma trava mal (caso novo para o loop).
  `s2_sdr_fpvd` no A55: 20–50 ms por captura sem cor (antes 75–158), 35–68 ms com cor (`resultados/casa2/fpvd_oneshot.log`).
  Ao vivo com o `.so` novo (canvas compartilhado): 7,1 capturas/s sem cor, 6,1 com cor (antes 1,5–2,6). Pedro viu ~5 fps.
  Gargalo agora: captura + USB ~100 ms por volta. Decodificação fica lenta (40–50 ms) quando não acha V-sync ou em ganho baixo.
  Lição: matar o daemon derruba o hook; o bringup precisa do `die_probe` no óculos (não apagar antes do fim).
- **Medidas de fluxo no óculos (2026-12-10, mesma sessão):** logs `resultados/casa2/usb_speed.log` e `demods8_speed.log`; gravações `rec3/s8/`.
  USB: 23–26 MB/s sem arquivo (14 com arquivo). `streamraw async` e matar o daemon derrubam o hook (bringup de novo).
  **O anel do DMA grava 8 bytes por amostra mesmo com 1 antena** (`[I,Q,0,0]`): 123 MB/s. O USB leva só 20 %.
  Os blocos que eu chamava de "lixo" na região [0x28000,0xA0000) são I/Q de 1 antena em 4 bytes por amostra (outro produtor).
  Os testes antigos de `stream04.bin` com `FPV_LANES=1` leram o formato errado na maior parte do arquivo: refazer com 8 bytes/amostra.
  `demods8` (FM dentro do rádio, 1 byte por amostra): 4,0 MB/s = 26 % do tempo real (limite do M7).
  Conclusão: 50 campos/s contínuos não saem por este caminho hoje. Próximo passo realista: captura de 1 antena em 4 bytes/amostra
  (campo inteiro por captura, ~1,3 MB) e o hook mandar só a parte boa -> ~10–12 quadros inteiros por segundo.
- **Caminho "igual à Visor" (2026-12-10, noite): rádio faz o FM e manda 1 byte por amostra.** Fontes de teste em `build/hookx/`
  (cópia do hook OpenDJI + `CMD_SYSINFO` 20 e `CMD_RDBENCH` 21; `./build.sh`; o binário sem mudança sai idêntico ao original).
  Bringup com `build/hookx/s2_ap_bringup.py` (usa o hook e o `s2_usb3_ctl` dessa pasta). Logs: `hookx_sysinfo.log`, `hookx_rdbench.log`.
  Medido no óculos: Cortex-M7 r1p2, modo privilegiado, **cache de dados e de instruções DESLIGADOS** (CCR=0x00040200),
  cache L1 de dados 8 KiB (4 vias, linha de 32 bytes). MPU: R0–R12 em uso (todas sem cache), **R13–R15 livres**.
  Leitura de 1 palavra a cada 8 bytes: **104 ns sem cache; 31 ns com cache** (cache ligado só durante o teste, região R13
  0x73200000 de 2 MiB, RASR 0x13030029, invalidando as linhas a cada volta). Tempo real precisa de <= 65 ns por amostra no total.
  O `demods8` atual gasta 250 ns por amostra (leitura 104 + conta com divisão + envio USB que bloqueia).
  **Plano:** `demods8` v2 = anel lido pela região com cache + fase por tabela 2D (sem divisão) + envio USB em outra tarefa
  (ou buffers duplos) para a conta não parar durante o envio. Meta: 15,36 MB/s contínuos, sem buracos.
- **`demodf8` (CMD_IQ_DEMOD_F8 = 22) em `build/hookx/` (2026-12-10, 23h):** FM dentro do rádio, 1 byte por amostra, 256 códigos = 2 pi.
  Anel do DMA em 0x73280000, 1,25 MiB (R13 512 KiB + R15 1 MiB com 2 sub-regiões desligadas), tabela 64x64 + saída em 0x611a0000 (R14, 32 KiB),
  cache de dados ligado só durante o comando; laço de 4 amostras por passo, 1 gravação de 32 bits por 4 saídas.
  Velocidade: 3,9 (original) -> 7,4 -> **12,0 MB/s** (tempo real = 15,36). O rádio responde ao ping depois de cada teste.
  Contadores (2 MiB, 167 ms): envio USB 41–55 ms, conta ~94 ms (~45 ns/amostra), 2–3 voltas perdidas, pausa máxima 6–7 ms.
  Diagnóstico: a tarefa está ~100 % ocupada (conta + envio que bloqueia). **Próximo:** envio USB em uma 2a tarefa (KAL_TASK_CREATE)
  com buffers alternados, janela de trabalho de 128 KiB; limite de volta em 15/16 do anel. Meta: carga ~70 %, zero voltas.
  Falta validar o conteúdo com o drone LIGADO (as gravações `rec3/f8/*.bin` foram feitas com o drone desligado: só ruído).
  Depois: daemon lê o fluxo de fase (fpv precisa de uma entrada "fase em taxa cheia": luma = média de 2 + cor do mesmo fluxo).
- **`demodf8` com 2 tarefas (2026-12-10, 23h15):** envio USB em tarefa própria (`odji_f8tx`), fila de 4 buffers de 16 KiB, janela de trabalho 128 KiB (R14).
  Prioridade: **número maior = prioridade maior**; com 27 (a tarefa principal é 26) a fila quase nunca enche; com 25 ou 26 enche sempre.
  Comando de teste longo: `s2_usb3_ctl f8run <bytes_hex> <ant> <chunk> <prio> [arquivo]`. Log: `hookx_f8run.log`.
  64 MiB: **12,28 MB/s estáveis, 60 voltas perdidas em 5,2 s (uma a cada ~87 ms, ~14 ms cada)**, com a tarefa ociosa no resto do tempo.
  Ou seja: conta e envio já aguentam o tempo real; sobra uma pausa periódica de ~10 ms. Suspeitas: (a) tarefas do firmware original
  tomam o processador a cada ~87–110 ms (ciclo de busca do O4); (b) o ponteiro de escrita do DMA para ou salta nesse ciclo.
  **Próximo:** no momento da volta, guardar o intervalo em ticks desde a última passada e o salto do ponteiro, para separar (a) de (b).
  Se for (a): subir a prioridade da tarefa da conta ou aumentar o anel; se for (b): tratar como buraco conhecido (marcar no fluxo).
  Versão de 1 tarefa guardada em `build/hookx/s2_ap_hook.c.single`. Óculos limpo no fim (hook fica na RAM até desligar).
- **`demodf8`, estado no fim de 2026-12-10 (23h30), drone ligado:** conteúdo validado. `rec3/f8on/odji/f8run_1.bin` e `rec3/f8on2/f8run_6.bin`
  (1 byte por amostra, 15,36 MSPS, 256 códigos = 2 pi, 1 antena): campos inteiros limpos em sequência (`resultados/casa2/f8_crude.png`, `f8_crude2.png`).
  Versão atual em `build/hookx/s2_ap_hook.c` (compilar com `HOOK_DEFS="-DHOOK_PRIO=0x1eu" ./build.sh`): tabela de fase no ITCM (`f8_tbl.h`),
  anel 1 MiB em 0x73280000 (R13 + R14), fila de envio 2 x 64 KiB em 0x73380000 (R15), tarefa principal prio 30, envio prio 31, espera dormindo.
  `f8run 0x8000000 0x04 0 31`: **11,9 MB/s = 78 % do tempo real**, 85 voltas em 10,7 s (trechos seguidos de ~100 ms = ~5 campos, buracos de ~20 ms). Rádio estável.
  O que NÃO resolveu os 12 MB/s: fila maior, pedaços de 16/64 KiB, fila na SHARERAM ou na LK SRAM, prioridades 26/27 e 30/31.
  Leitura atual: 1 núcleo M7 sem cache; a conta (~45 ns/amostra = 69 %) e o serviço do USB dividem o processador; juntos passam de 100 %.
  Erros: prio 40 = o hook não sobe (usar <= 31); fila de 48 x 16 KiB em 0x73300000 com anel de 512 KiB derrubou o rádio depois de 4 s (voltou sozinho).
  Cópias: `s2_ap_hook.c.single` (1 tarefa), `.prio26`, `.lkqueue`, `.queue733_crashed`.
  **Próximo (Mac):** entrada "fase 1 byte" no `fpv` (luma + cor do mesmo fluxo, buracos sem marca: detectar pelo salto de fase H) e daemon em fluxo.
  **Próximo (rádio):** cortar a conta para <= 30 ns/amostra (laço em assembly, 8 amostras por passo) ou marcar os buracos no fluxo.
- **Passos 1 e 2 do plano "igual à Visor" feitos no Mac (2026-12-11, madrugada). Nada rodou no óculos.**
  `build/fstream/fpv.c` ganhou a entrada do fluxo do rádio: `fpv_feed_ph8()` (1 byte por amostra = passo de fase, 256 códigos = 2 pi).
  - Luma: fasor unitário por tabela -> meia-banda (7,68 MSPS) -> mesmo filtro e mesmo rastreador de antes.
  - "Amplitude" que não existe no fluxo: quando a portadora some (ponta do sync fora do filtro do rádio, ou sem sinal) o rádio só vê 1–2
    contagens de ruído + DC, e os passos viram 0 ou 1/4 de volta. A parte desses passos faz o papel da queda de amplitude (`PH_TINY`).
  - Buraco sem marca: 4 linhas sem sync -> procura o sync nas 4 linhas seguintes e pula (`resync`). A linha sai com `jump = 1`.
  - Buraco com marca: `fpv_skip(s, n)` (o rádio diz quantas amostras pulou). Volante H e linha do campo continuam certos (`jump = 2`).
    Teste (buraco de 92160 amostras cortado de um trecho limpo): 238 de 238 linhas depois do buraco na linha de campo certa, diferença 0,013 MHz.
  - Fluxo -> campo: `fpv_sfield_row()`. Linhas antes do primeiro V-sync esperam e entram no lugar quando o V-sync chega.
  - Cor causal no fluxo (`sc_row`): mesma conta do `fpv_color_fit`, nos bursts das últimas 64 linhas. Trava em 16 linhas.
  - Opção `cfg.ph_lin = 1` (daemon: `--ph-lin`): filtro direto na frequência, sem atan2. 30 % mais barato. Igual ou melhor nas gravações do rádio,
    mas perde a trava nas barras simuladas (sync dentro do filtro). Padrão = 0.
  **Medidas (Mac M4):**
  | Teste | Resultado |
  |---|---|
  | Mesma captura, fluxo emulado de 1 antena contra I/Q de 2 antenas (`tools/fable_decoder/iq_to_ph8.py`) | corr 0,977, mesmas 169 linhas |
  | Barras simuladas pelo fluxo, cor em lote | matiz <= 1 grau, azul x0,97 (melhor que I/Q: x0,52) |
  | Barras simuladas, modo fluxo, cor causal | matiz <= 2 graus, saturação x0,87–0,92 |
  | Cor: fluxo emulado contra I/Q, captura real | ângulo -0,3 grau; lixo 5x maior (1 antena, 6 bits) |
  | Gravações reais `rec3/f8on*/f8run_*.bin` (2,18 s cada) | 91–96 % das linhas boas; 77–85 campos; 63–67 % das linhas no lugar |
  | Custo no Mac | 4,5 ns/amostra sem cor; 6,1 com cor (`ph_lin`: 3,1 e 4,7) |
  | Bytes aleatórios / zeros / constante / mistura, ASan + UBSan | 0 erros, 0 linhas boas, 0 V-sync |
  | Regressão do modo foto | igual: MID 0,973 HIGH 0,877 LOW 0,618, hashes iguais, ROBUST PASS |
  **O que as gravações mostraram:**
  - Os buracos são de ~94 linhas (6 ms) e vêm a cada 400–560 linhas, não a cada 100 ms. Um terço das linhas se perde porque o buraco chega
    antes do V-sync. Com marca no fluxo (`fpv_skip`) essas linhas voltam.
  - **Ganho alto do rádio estraga o claro.** Em ganho alto o I do rádio satura em +-225 (conferido em `passo7_iq/r4m/p0c_2.iq`). No fluxo as partes
    claras viram chuvisco (passos caóticos e positivos). Não é o hook. O decodificador pinta de branco (`fold`), mas o detalhe se perde. Solução = travar o ganho.
  - Ganho baixo: tudo vira "sem portadora" (linhas ruins). Também pede a trava de ganho.
  - A cena gravada é quase toda branca e cinza. A trava de cor pegou em 55–70 % dos campos, com q baixo (0,2–0,3). Cor real no fluxo ainda **não provada** em cena colorida.
  - As capturas `.iq` feitas com o hookx (`rec3/f8on*/odji/p0c_*.iq`) não decodificam com o `FPV_OFF` antigo (o anel mudou de lugar). Não usar como referência.
  **Daemon:** `build/fpvd/s2_sdr_fpvd --stream [--stream-mib N] [--ph-lin] [--color --sat 150]` (compila, **nunca rodou**). Um comando `CMD_IQ_DEMOD_F8` de 16 MiB por volta,
  decodifica cada pedaço USB que chega e publica o canvas em cada V-sync. Cópia de antes: `s2_sdr_daemon.c.before-stream`.
  **Risco aberto:** velocidade no A55. No modo foto o A55 foi 25–55x mais lento que o Mac. Se valer aqui: 110–330 ns/amostra, e o tempo real pede <= 65. Medir no óculos com e sem `--ph-lin`, com e sem `--color`.
  Imagens: `resultados/casa2/fluxo_campos_pb.png`, `fluxo_campos_cor.png`.
- **2026-12-11 manhã, óculos (sessão da conta pelvtime + esta):** `s2_sdr_fpvd --stream` rodou ao vivo com o drone ligado: 15–22 campos/s na tela,
  mas o decodificador só lia 44–75 % do fluxo (A55 lento: 129 ns/amostra P&B, 183 com cor; o fluxo chega a ~83 ns/amostra).
  Mudanças: leitor do USB em processo separado (memória compartilhada) + filtros em uma passada + reamostragem por tabela + `--ph-lin`.
  Perfil no A55 (`fpv_prof_a55`, `f8run_6.bin`): **57,7 ns/amostra P&B com `ph_lin`** (cabe); **103 ns com cor** (não cabe em 1 núcleo: croma 25 + cb 13 + track 19 a mais).
  Ao vivo depois das mudanças (`resultados/casa2/p3_stream_rapido.log`): P&B lê 11–12 MB/s = todo o fluxo, decodificação em 88 % de um núcleo;
  cor fica em 99 % com fila crescendo. Essas duas medidas foram com o drone DESLIGADO (linhas = 0): falta ver a imagem lisa com o drone ligado.
  **Próximo:** drone ligado -> conferir campos/s em P&B; depois pôr a cor em outro núcleo (processo do croma) ou baratear o croma.
- **2026-12-11 09h, fluxo ao vivo com o drone ligado (`--stream --ph-lin`, P&B):** 27–34 campos/s na tela (modo foto: 6), decodificação em 84–92 % de um núcleo,
  fila pequena. Pedro: "bem mais lisa, ainda tem muito ruído, e a cor não funciona". Imagem: `resultados/casa2/live_fluxo_pb_1.png`.
  Ruído visto: (1) chuvisco branco nas partes claras = ganho alto do rádio (I satura) e o modo `ph_lin` não trata o salto de fase;
  (2) linhas vizinhas deslocadas na horizontal (sync por frequência com jitter); (3) faixa de linhas erradas embaixo (linhas postas no lugar errado depois de um buraco).
  Cor: desligada neste modo (103 ns/amostra não cabe em 1 núcleo).
  **Busca do ganho (inconclusiva):** leituras repetidas de 0x71286000–0x712877ff, 0x71248800, 0x71203000: só 5 palavras mudam.
  `0x71286a9c` (byte alto 0/1) alterna ~50 % = provável troca entre os 2 slots de varredura do firmware; `0x71248f5c` tem 3 valores (0, 0x01000101, 0x02000202);
  `0x71203578` = 0x0a/0x2d; `0x71286028` = 0x01000400/0x01000200. Nenhuma bateu com o rms lendo por fora (atraso entre leitura e medida).
  Próximo teste certo: dentro do hook, guardar essas palavras junto com o rms de cada pedaço do fluxo.
  **Ordem proposta:** (a) ruído no decodificador: tratar salto de fase no modo rápido + média do sync H + não pintar linhas depois de buraco sem V-sync;
  (b) cor em outro núcleo; (c) marca de buraco no fluxo do rádio; (d) travar o ganho / parar a troca de slots.

## 2026-12-11 manhã — item 1 (ruído do fluxo), só no Mac, com as gravações `rec3/f8on*/f8run_{1,5,6}.bin`

Estado antes de mexer: `build/fstream/test.sh` e `robust.sh` passam (MID 0.973, HIGH 0.877, LOW 0.618, hashes iguais, ROBUST PASS).
Ferramentas novas em `tools/fluxo_ruido/` (score.py, mosaic.py, hist.py, peek3.py, rowsdump.py, lowq.py, click.py, dc.py, psd.py, ampf.py).
Figuras: `ruido_4_campos.png` (4 campos ampliados), `ruido_16_campos_antes.png` (16 campos seguidos).

**O que os dados mostram (medido, não é palpite):**
1. O rádio roda um ciclo fixo de 3 níveis de ganho, sem parar, com o drone ligado ou não. Cada nível dura ~33 blocos de 64 KiB
   (~170 ms reais); o ciclo todo ~0,5 s. Nas fotos I/Q (`rec3/n0a36/p0c_*.iq`) o nível do sinal é: baixo ~4–5 degraus do conversor
   (27 % das fotos), médio ~90, alto ~150–240.
2. **O chuvisco vem do nível baixo.** Com 1–2 degraus por componente o sinal está abaixo do limiar do FM: os códigos do fluxo viram
   só -128/-64/0/+64 e a fase escorrega. `hist.py` mostra: blocos do nível alto têm 5 % de passos "sem portadora", médio 8–10 %, baixo 13 % + 4 % positivos.
3. **Não é culpa do hook.** `lowq.py` compara, na mesma foto, a conta ideal (atan2 em ponto flutuante) com a tabela de 6 bits do hook:
   qualidade igual em todos os níveis (baixo 0.64 = 0.64; médio 0.83; alto 0.85; medida = correlação da linha com a linha seguinte).
   Tirar o DC também não muda (DC = 0,5 degrau no nível baixo, 6 no médio). No nível baixo a 2ª antena não serve (0.13).
4. **Somar as duas antenas ajuda no nível alto:** 0.84 -> 0.92 (produtos z[n]·conj(z[n-1]) somados). Guardar a ideia; hoje o M7 não tem folga.
5. No nível baixo a frequência medida fica comprimida para perto de 0: o nível de preto medido vai de -5,1 MHz para ~-3 MHz (1/3 das linhas).
6. **Faixa de lixo** (1 por ciclo): começa exatamente na borda de um bloco de 64 KiB, logo depois de o ganho subir. Códigos limpos com 1 pico falso
   (+90 a +125) a cada ~7 amostras = os campos de 6 bits do hook deram a volta, porque o `sh` vem do pico do bloco anterior.
   Conserto certo é no hook: medir o pico ANTES de converter o mesmo bloco (barato: 1 amostra em 64).
7. O espectro da foto fraca mostra o filtro do rádio: passa de -5,2 a +5,2 MHz. A ponta do sincronismo fica fora (por isso some a portadora no sincronismo).

**Testes de conserto no decodificador:**
| teste | resultado |
|---|---|
| filtro de pico de 1 amostra (mediana de 3, `cfg.ph_imp`, env `FPV_PHIMP`) limites 48/72/100 | tira os picos, mas a faixa de lixo vira campo preto; nota geral não melhora. Fica no código, **desligado** (padrão 0) |
| removedor de "cliques" de 1 volta (protótipo `click.py`, janelas 4–5, limites 150–190) | acha 1,8 % das amostras, metade para cada lado; a imagem não melhora. Não entrou |
| passa-baixa mais forte no fluxo todo (`FPV_POST=2`) | o chuvisco continua (os pontos são grandes demais). Não entrou |
| nível de preto: 5 linhas boas seguidas e iguais, longe do nível em uso -> adota na hora (só no fluxo de fase) | pixels ruins: run_1 22,6 -> 21,7 %, run_6 10,1 -> 9,8 %, run_5 13,2 -> 12,3 %. **Entrou** |

Nota: "pixels ruins" = pixel a mais de 48/255 da mediana de todos os campos (cena parada). A nota é instável (muda com o lugar dos V-syncs); serve só para diferença grande.
Custo no Mac igual (17–19 ns/amostra com a escrita dos quadros). Regressão depois das mudanças: tudo igual ao de antes; fluxo de fase dá o mesmo hash com blocos de 2, 7, 1024 e 4097.

**Conclusão:** o decodificador não recupera o que o conversor do rádio não mediu. O ruído que sobra pede conserto no rádio, nesta ordem:
(a) travar o ganho no nível médio/alto (acaba com o chuvisco, 1/3 do tempo); pista forte: `0x71248f5c` tem exatamente 3 valores (0, 0x01000101, 0x02000202);
(b) hook: pico antes do bloco (acaba com a faixa de lixo); (c) hook: marcar os buracos (acaba com linhas no lugar errado).

## 2026-12-11 manhã (2) — óculos, drone desligado: hook de teste novo e caça ao ganho

Hook `build/hookx` (cópia de antes: `s2_ap_hook.c.before-peakfix`, `s2_usb3_ctl.c.before-peakfix`), 11808 bytes, prioridade 0x1e:
- **Pico antes do bloco:** o `sh` agora sai do pico das mesmas amostras (era o do bloco anterior). Conserta a faixa de lixo. Falta ver com o drone ligado.
- **Registro por bloco** (`CMD_F8_LOG` = 24, impresso pelo `f8run` como linhas `LOG`): pico, `sh`, tick e 4 palavras candidatas, 256 blocos.
- **Busca na memória:** `g_scan_base` (0x611818b8, escrever com `w32`) e `g_scan_tbl` (0x611818c4, ler com `read ... a000`). Em cada bloco o hook
  guarda, para 2048 palavras da RAM, o valor mais comum em cada um de 4 níveis de pico (<8, <32, <128, >=128). `tools/fluxo_ruido/scan_show.py` lista as que mudam com o nível.

Medidas (logs `hookx_f8log_1.log` sem sintonia, `hookx_f8log_2.log` em 5800, `hookx_scan1.txt`; dados privados em `rec3/scan1/` e `rec3/ram1/`):
1. O ciclo de ganho roda também sem drone: trechos de ~28–31 blocos com pico ~5, ~14–27, ~140–280. As 4 candidatas antigas (0x71248f5c etc.) NÃO acompanham.
2. **Achado: o ganho em dB.** `0x71249580/84`, `0x7124b420/24`, `0x71259d08`, tabela em `0x71216xxx` e 30 palavras em `0x71277388...`:
   nível baixo = 0xEC (-20 dB), médio = 0x0A (+10 dB), alto = 0x29/0x2B/0x2D (+41/43/45 dB). 1 byte por antena.
3. **Achado: a tabela dos 3 ganhos.** Bytes `EC 0A 2D` (-20, +10, +45) em 24 estruturas de 0x13C bytes, de `0x7127746a` até `0x712790da`
   (4 delas com `EC 0A 28`). Vizinhos: `d8 f6 19 d8 00 19 | ec 0a 2d | 1e 12 06`. É a busca grossa do AGC (texto `agc_corse_flag` no firmware AP).
   Sem achar o sinal digital da DJI, o rádio roda os 3 ganhos sem parar.
4. O código que decide o ganho não está no núcleo AP (`s2_plain/ap_itcm.bin` não aponta para essa RAM). Está no núcleo L1C.

**Próximo teste (PARADO: pede aprovação do Pedro, é tipo novo de passo):** escrever os 3 bytes iguais nas 24 estruturas (ex.: +10/+10/+10) com `w32`,
só na RAM (some ao desligar), e ler o `LOG` do `f8run`. Se o nível ficar fixo, o chuvisco some. Depois escolher o valor (+10 perto, +45 longe) ou fazer um AGC nosso.

Estado do óculos no fim: hook de teste novo na RAM do rádio; `s2_sdr_fpvd` novo (com o ajuste do nível de preto) rodando `--live 5800 --stream --ph-lin`
(log `odji/st_live4.log`, 11,6–11,9 MB/s, decode_pct 88–89); pastas `odji/scan` e `odji/ram` apagadas. Falta a limpeza geral no fim da sessão.

## 2026-12-11 manhã (3) — trava do ganho: FUNCIONOU (Pedro aprovou o passo; drone desligado)

Scripts `build/hookx/gain_{mid,high,g25,stock}.sh` (gerados do dump; 48 `w32` cada; `stock` devolve os valores de fábrica). No óculos em `odji/`.
- Antes (`hookx_gain_before.log`): trechos longos de pico alto (33–35 blocos, pico 170–290) no ciclo.
- Depois de `gain_mid.sh` (+10/+10/+10 nas 24 estruturas, `hookx_gain_mid.log`): os trechos de ganho alto somem.
  `0x71249580` e `0x71249584` lidos 20 vezes: 19 x `0x00000a0a`, 1 x 0. **O ganho fica em +10 dB nas duas antenas.** Rádio vivo (PONG), fluxo a 12,2 MB/s.
- Só RAM: some ao desligar o óculos. Precisa rodar de novo depois de cada bringup.
- Falta: ver a imagem com o drone ligado; escolher o valor (+10 perto; mais alto longe); depois um AGC nosso (lento, pelo pico que o hook já mede).
Óculos: `s2_sdr_fpvd --live 5800 --stream --ph-lin` rodando com o ganho travado (log `odji/st_live5.log`).

## 2026-12-11 manhã (4) — ganho travado em +10 dB, DRONE LIGADO

- Ao vivo (`odji/st_live5.log`): campos por linha de log 23–39 -> **50–62**; linhas 6–10 mil -> **13–15,6 mil**; 32–44 campos/s. `decode_pct` 95–99 (no limite de 1 núcleo).
- Quadro da tela: `live_ganho_travado_1.png`. O chuvisco nas paredes sumiu.
- Gravação nova `rec3/f8gain/f8run_g10.bin` (32 MiB, privada). No Mac: pixels ruins **4,0 %** (antes 10–23 %), linhas colocadas 86 % (antes 57–65 %),
  108 campos em 2,18 s (antes 73–81), linhas por campo 316,9 (certo: 312,5). Todos os blocos no mesmo nível (5–8 % de passos "sem portadora").
- Sobra: (1) faixas escuras/rasgadas nos buracos do fluxo (rádio perde ~25 % das amostras); (2) branco estourado vira padrão xadrez;
  (3) trama fina diagonal = subportadora de cor (some com a cor ligada ou um filtro); (4) decodificador no limite do núcleo.

## 2026-12-11 manhã (5) — buracos do fluxo: o rádio agora conta e avisa (drone ligado, ganho +10 dB)

Pedro viu a imagem com o ganho travado: "ficou bom, ainda cinza, com chuviscos, mas BEM mais lisa".
- **Hook** (cópia de antes: `s2_ap_hook.c.before-holes`, 11932 bytes): conta exata do que o DMA escreveu (`prod`) e do que usamos (`cons`), consulta a cada 8192 amostras.
  Quando o atraso passa de 3/4 do anel, pula de propósito entre dois registros e diz quantas amostras pulou.
  Modo com cabeçalho = bit 24 do argumento a3 (no `f8run`: prioridade + 256, ex. `f8run 0x2000000 0x04 0 287 arquivo`).
  Registro = 64 bytes (magic 0xf8a55a8f, seq, puladas, amostras, pico|sh, tick, ganho, prod, total pulado) + 65472 amostras.
- **Decodificador:** `fpv_feed_f8rec()` em `fpv.c` (lê os registros em qualquer tamanho de bloco, chama `fpv_skip`). Host: `FPV_F8H=1`. Daemon: `--stream-hdr`.
- **Teste no Mac com buracos simulados** (`tools/fluxo_ruido/mkrec.py`): linhas colocadas 52,3 % -> 72,5 %; pixels ruins 7,0 % -> 3,9 %; mesmo hash com blocos de 1024 e 4097.
- **Gravação real** `rec3/f8rec/f8rec_g10.rec` (log `hookx_f8rec_1.log`): 512 registros, 6,53 M amostras puladas e marcadas em 78 pulos.
  Mas o decodificador ainda acha 77 buracos NÃO marcados. Causa medida: o DMA do rádio só escreve 12,7 M amostras/s (devia 15,36): o próprio rádio
  para de gravar ~17 % do tempo (~24 pausas/s de ~7 ms). Suspeita: troca entre os 2 slots de varredura do firmware. A investigar.
- **Ao vivo, mesmo hook:** com cabeçalho 13,2–15,7 mil linhas por log e ~2,5 mil perdidas; sem cabeçalho 10,9–11,9 mil e ~5,5 mil perdidas. Fica o modo com cabeçalho.
- Depois de cada bringup a tabela de ganho volta ao de fábrica: rodar `odji/gain_mid.sh` de novo.
Óculos agora: `s2_sdr_fpvd --daemon --live 5800 --stream --stream-hdr --ph-lin --verbose` (log `odji/st_live9.log`).

## 2026-12-11 manhã (6) — pausas do gravador do rádio (drone ligado)

Hook com registro de pausas (`g_f8_pz` em 0x611818c0, ler com `read 611818c0 500`; 12340 bytes). Log `hookx_bringup_pz.log`.
- 37 pausas em 1,4 s; duração típica 6 ms (3 a 14); intervalo mediano 28 ms. `cur_nf` não muda (0x00040a36).
- Na maioria das pausas a palavra `0x71286a9c` passa de 0 para 0x01000000 = troca para o slot 1 da varredura.
- Teste: zerar a "flag" do slot 1 (`0x71286ab8` = 0x0a360000): **não mudou** (31 pausas, 219 ms em 1,4 s). Valor de fábrica devolvido (0x0a360001).
- Próxima ideia: achar com a busca por nível (`g_scan_tbl`, classe = "em pausa" ou não) o que mais muda na pausa; ou o contador/tempo dos slots perto de 0x71286a9c.
Pergunta do Pedro sobre os núcleos: o óculos tem 4 núcleos A55; hoje usamos 2 (leitor USB + decodificador a 96–98 %).

## 2026-12-11 manhã (7) — pausas do gravador: entendidas e marcadas (drone desligado nesta parte)

- Busca "em pausa x gravando" na RAM do rádio (`hookx_scan2_pausa.txt`, dados em `rec3/scan2/`): há máquinas de estado do L1C que mudam na pausa
  (ex.: `0x71240954` 4->3, `0x71251164` 1->0, `0x7126e5a0` 0x040f0f04->0x04000000 = caminho de RX desligado). `0x71286a9c` muda a cada ms (não é o slot).
  O código do L1C não está na RAM visível do AP (`rec3/ram2/`: 0x70200000 e 0x72000000 só têm dados). Não achei um parâmetro para desligar a pausa.
- **Relógio exato.** CPU do AP = 624 MHz = 15,36 MSPS x 40,625 (mesmo cristal). Bytes do gravador = ciclos x 64 / 325. Sem pausa, o erro por registro é de 0 a 4 amostras.
- **A perda real do gravador é só ~5 %** (1,1 M de 20,6 M amostras). O resto da perda (15–25 %) é o hook atrasado, que já é marcado amostra a amostra.
- **Hook** (cópia de antes: `s2_ap_hook.c.before-pausemark`; 12932 bytes): contador de ciclos (DWT) lido junto com o ponteiro do DMA em cada consulta;
  quando faltam mais de 64 amostras, cria um evento (posição, amostras). Cabeçalho do registro: palavras 11–14 = 2 eventos (offset, amostras), 9 = ciclos, 10 = consumidas.
  Eventos que caem num trecho pulado entram na conta do pulo.
- **Decodificador:** `fpv_pause()` + `resync()` usa a contagem para manter a linha do campo (salto marcado = `jump 2`); `pause_expire()` se o sincronismo não se perdeu.
- Teste no Mac com pausas simuladas (`tools/fluxo_ruido/mkrec2.py`): linhas colocadas 28,8 % -> 67,6 %; 83 % das linhas comparáveis no número certo
  (os erros vêm dos buracos não marcados que já existiam na gravação de base). A nota de "pixels ruins" piora nesse teste por causa desses blocos fora do lugar.
- Rodada real sem drone (`hookx_bringup_pm.log`): 16 eventos de pausa entregues (0,50 M amostras) + 74 pulos (2,84 M). Sobra ~0,55 M sem dono na conta: a conferir.
- FALTA: medir com o drone ligado (buracos não marcados que sobram, linhas colocadas, imagem).
Óculos: daemon novo com `--stream-hdr` rodando (`odji/st_live11.log`), ganho +10 dB.

## 2026-12-11 manhã (8) — pausas marcadas, DRONE LIGADO: funcionou

- 1ª tentativa (`rec3/f8rec/f8rec_pausas.rec`): buracos sem marca 77 -> 11, mas só 67 % dos campos com a linha certa no V-sync.
  Causa: uma pausa de 6 ms gerava um evento por consulta (7–10 eventos) e a fila de 8 estourava. Conserto no hook: eventos com a mesma posição somam (13144 bytes).
  Também: pausa pendente + pulo no registro seguinte agora somam no `fpv_skip` (decodificador).
- 2ª tentativa (`rec3/f8rec/f8rec_pausas2.rec`, log `hookx_bringup_pm2.log`), no Mac:
  | medida | hook antigo (`f8run_g10.bin`) | com marcas de pulo e pausa |
  |---|---|---|
  | linhas colocadas | 86 % | **98 %** |
  | linhas perdidas antes de um V-sync | 4033 | **0** |
  | buracos sem marca | 129 | **1** (+161 marcados) |
  | campos com a linha certa no V-sync | — | 90 % (92 de 102) |
  Os 10 errados: 5 com V-sync duplo (linha 3/4) e 5 com erro de ~94 ou ~216 linhas (alguma pausa ainda escapa). A ver.
- Ao vivo (`odji/st_live13.log`): 16,6–17,1 mil linhas por log (antes 13–15,7 mil); linhas perdidas por log ~0–5 (antes ~2,5 mil); 29–38 campos/s; decode_pct 95–97.
- Tela: `live_pausas_marcadas_1.png`. Imagem inteira, sem faixas rasgadas grandes. Sobra: 1–3 linhas pretas/brancas soltas por campo (linhas logo depois de um salto),
  trama diagonal da cor, branco estourado com xadrez.
- Ferramenta de nota: script `evalrec.sh` (no scratchpad; resumo: decodifica com `FPV_F8H=1`, conta saltos `jump 1/2` e a linha antes de cada V-sync).
Depois de cada bringup: `sh odji/gain_mid.sh`. Óculos: `--live 5800 --stream --stream-hdr --ph-lin`.

## 2026-12-11 manhã (9) — relógio de campo, linhas tortas depois da pausa, traços brancos, decodificador mais rápido

Tudo medido no Mac em `rec3/f8rec/f8rec_pausas2.rec` (gravação com drone ligado), depois ao vivo. Hook do rádio NÃO mudou (13144 B).

**O que eu entendi**
- O tempo entre V-syncs na gravação é exato: 312,5 linhas (ou múltiplo) em 99 de 99 campos. As marcas de pulo e pausa do hook fecham a conta.
- Os 10 campos "errados" de (8) tinham duas causas: (a) V-sync perdido dentro de um buraco e a contagem dava a volta com erro de 1–2 linhas;
  (b) V-sync falso no meio do campo (linhas ~219), depois que o fluxo voltava no meio de um V-sync e o sincronismo de linha pegava o pulso de meia linha.
- As "linhas soltas" eram as 4 linhas logo depois de uma pausa do rádio: decodificadas fora do lugar e pintadas como boas (47 % das pausas).
- Cada pausa de 6 ms chega em 2 avisos (um pequeno, um grande, ~7400 amostras depois). O lugar do sincronismo depois da pausa é previsível a 1–2 amostras (pausa = 92160 amostras exatas).
- Traços brancos curtos: portadora some por um instante, o rádio dá passo 0 = "mais que branco".
- Núcleo A55 do óculos roda a 1,2 GHz. Perfil medido NO ÓCULOS (`fpv_host` com `-DFPV_PROF`, musl estático): 69,5 ns por amostra só no decodificador;
  o resto do tempo do núcleo era desenhar a tela (histograma do branco + blit 640x360 por campo).

**O que mudou no decodificador (`build/fstream/fpv.c`, `fpv.h`)**
1. `frow_clock()`: a linha do campo vem do relógio (posição desde o último V-sync, campo = 312,5 linhas). Usado em pulo, pausa e na volta da contagem.
2. V-sync só vale se cair a ±3 linhas de um número inteiro de campos depois do último. Dois recusados seguidos que combinam entre si = aceita (o sinal mudou). Contador `vs_rej`.
3. Pausa pendente: testa o sincronismo ANTES de decodificar a linha (`sync_peek`); sem sincronismo -> procura logo (não espera 4 linhas ruins).
   Só aceita o lugar novo se bater com o tamanho da pausa (±12 amostras); senão espera o 2º aviso. A linha onde a pausa caiu sai marcada como ruim (uma linha fica "em espera", `hold`).
4. Sincronismo de linha perdido com o relógio dizendo "estamos no V-sync" (modo registros): mantém a linha do campo pelo relógio (antes: esperava o próximo V-sync).
5. `cfg.ph_hold` (daemon: ligado; `--no-ph-hold` desliga; host: `FPV_PHHOLD=1`): onde a portadora some (a < 0,6) repete o último valor bom; metade errada do espectro conta como ruído.
6. Velocidade: NEON à mão em 3 laços (conversão int8->float, porta/"amplitude", reamostragem cúbica dos 640 pixels, 4 por vez). Saída igual à do C (dif. máx 1e-6).
7. Tela: caminho rápido em cinza (640 de largura, sem tabela) e nível de branco 1 campo em cada 8 (`s2_sdr_daemon.c`).

**Números (mesma gravação)**
| medida | antes (8) | agora |
|---|---|---|
| campos com a linha certa no V-sync | 90 % (92/102) | **100 % (99/99)** |
| linhas boas com imagem errada (erro > 0,5) | 2,76 % | **0,85 %** |
| pixels ruins / linhas ruins (score.py) | 7,1 % / 9,6 % | **4,5 % / 3,1 %** |
| linhas colocadas | 98,0 % | 97,4 % (as linhas tortas agora ficam de fora) |
| buracos sem marca | 1 | 1 |

**Velocidade no óculos (A55 1,2 GHz), ns por amostra de entrada**
| etapa | antes | agora |
|---|---|---|
| conversão | 5,3 | 4,0 |
| meia-banda (+ média do indicador) | 11,6 | 11,4 |
| filtro final | 6,0 | 5,8 |
| porta + notch + hold (`lb_append`) | 23,9 | 13,5 |
| linhas (`track`) | 21,2 | 11,7 |
| **total** | **69,5** | **48,5** |
(o perfil soma ~6 ns de relógio; notch IIR sozinho = ~6 ns; hold = ~3 ns)

**Ao vivo, drone ligado (`odji/st_live19.log`)**
- `decode_pct` 95–99 -> **67–78**; fila máxima (`backlog_kB`) 600–3000 -> **100–450** (menos atraso); 16–17,5 mil linhas por log; 40–53 campos/s.
- Linhas perdidas esperando V-sync: ~90 por log (0,5 %).
- Telas: `live_relogio_campo_1.png` (só relógio), `_2_hold.png`, `_4_final.png`, `_5_rapido.png`; antes/depois do hold no Mac: `ruido_segura_valor_antes_depois.png`.

**Testes**: `build/fstream/test.sh` rc 0, `robust.sh` PASS (MID 0,973, HIGH 0,877, LOW 0,618 iguais); blocos 1024/4097 dão o mesmo hash em modo registros.
O hash do teste de blocos mudou (NEON arredonda diferente), igual entre os tamanhos de bloco. Teste de fluxo antigo: 81 -> 78 campos (V-syncs falsos recusados).

**Sobra**
- 1–3 linhas pontilhadas por quadro em alguns quadros (linha com ruído; a fração de portadora sumida NÃO separa essas linhas, medi).
- Gravação antiga sem aviso de pausa (`f8rec_g10.rec`): 90 campos, 6,4 % pixels ruins (era 3,7 %). Formato antigo, não usado mais; mostra que uma pausa sem aviso ainda custa.
- Trama diagonal (cor desligada; sem o notch de 2,066 MHz fica pior: 4,5 -> 5,3 % pixels ruins) e faixas escuras leves.
- Rádio: ainda entrega ~11 de 15,36 MSPS (núcleo M7 lento).
- Ideias de velocidade ainda não feitas: frente toda em int16 NEON (conversão + meia-banda + filtro final: ~21 -> ~7 ns), notch em 4 cadeias (6 -> 2 ns), desenho da tela em outro núcleo.
- Ferramentas novas: `tools/fluxo_ruido/nearjump.py` (linhas perto de saltos contra a mediana do campo), `evalrec.sh`.

## 2026-12-11 manhã (10) — COR ao vivo no óculos, em 3 processos (drone ligado)

**Medida que decidiu**: perfil no óculos com cor = 95,5 ns/amostra em 1 núcleo (croma 24,8; `sc_row` 15; resto 55,7), e cabem 90 (11 MSPS). Um núcleo não dá.

**Divisão** (`--color --stream --ph-lin` liga sozinho; `--no-split` volta a 1 processo):
- decodificador (pai): frente de luma + linhas; manda blocos de frequência para a cor e linhas para a imagem;
- cor (filho 1): `fpv_chroma_poll()` — passa-faixa na subportadora, anel de croma;
- imagem (filho 2): `fpv_row_color()` (cor de cada linha tirada do anel), campo, trava do burst, desenho da tela.
- Tudo numa área `mmap` compartilhada (`struct mc_shared`: o `fpv_t`, fila de 256 linhas, contadores). Filas sem trava (1 escritor, 1 leitor).
- `fpv.c/.h`: `cfg.ch_async`, fila `cq_*` (128 blocos), `ch_reset()` (reinícios vão pela fila, em ordem), `ch_base`, `epoch`/`ch_epoch` (cada rajada de 1,1 s
  recomeça o índice do anel; linha de rajada antiga = sem cor, na hora), `FPV_CRING` 8192 -> 32768 (17 ms de folga para a imagem pegar a cor).
- Host: `FPV_ASYNC=1` (mesma lógica numa thread só, resultado ≈ igual ao normal: 24714 x 24814 linhas com cor) e `FPV_ASYNC=2` (2 threads de verdade).

**Erros achados ao vivo e consertados**
1. Tela sem imagem no 1º teste: o drone estava desligado (eu tinha liberado). Não era bug.
2. Travamentos de 1 s e fila de 13 MB: a cada rajada o índice do anel volta a 0 e as linhas da rajada anterior esperavam 8,6 ms CADA por uma cor que não vinha. Conserto: `epoch`.
3. Desenho colorido levava 21 ms por campo (o processo da imagem não acompanhava). Caminho rápido (croma para 640 amostras + um laço sem tabela): 13 ms.
   Se a fila de linhas passa de 40, pula o desenho daquele campo (`skip_draw`).
- `nanosleep(100 us)` no óculos dura 216 us (medido).

**Ao vivo agora (`odji/st_live26.log`)**: 10,2–10,6 MB/s estável; 41–51 campos por rajada, 37–38 com trava de cor; `decode_pct` 73–84; fila 120–320 kB;
desenho 12–14 ms (27–38 quadros/s na tela); CPU por processo: decodificador 62 %, cor 32 %, imagem 48 %, leitor USB 24 % (soma ~1,7 núcleo de 4).
Telas: `live_cor_2_tres_nucleos.png`, `live_cor_3_estavel.png`. Gravação nova com a cena de agora: `rec3/f8rec/f8rec_cor1.rec` (privada):
103 campos, 100 % com a linha certa, 80 com trava de cor, 4,5 % pixels ruins.

**Testes**: `test.sh` rc 0, `robust.sh` PASS, sem diferença nos números contra a rodada (9).

**Opinião do Pedro (ao vivo)**: "esta melhor, mas ainda tem umas faixas cinzas e mto mto ruido, o do visor por algum motivo eh superior".

**Por que o visor é melhor (o que eu sei e o que eu acho)**
- Medido: o que aparece ao vivo é igual ao que a gravação dá no Mac. O limite agora é o que o rádio entrega, não o óculos.
- Medido: o filtro do rádio é ±5,2 MHz; sincronismo cai fora dele; branco forte chega perto de 0 MHz, onde o decodificador acha que "não tem portadora" -> parede branca pontilhada.
- Medido: o rádio entrega ~70 % das amostras (núcleo M7 lento), 1 antena, fase em 6 bits, ganho fixo em +10 dB.
- Minha leitura (não medido): a croma (4,43 MHz) fica na borda do filtro, por isso a cor é fraca e some em faixas.

**Sobra / ideias**
- Rádio: largura de banda maior (existe `CMD_SET_BW`; não sei se o rádio aceita 20 MHz neste modo), ligar os caches do M7, somar as 2 antenas, mandar 1 bit de "sinal fraco" junto da fase para poder centrar o vídeo no filtro.
- Óculos: desenho ainda 13 ms; faixas sem cor (linha sem cor recente fica cinza); ruído temporal (média entre campos).

## 2026-12-11 (11) — filtro de 20 MHz (`bw 5`): imagem MUITO melhor na gravação; ao vivo ainda NÃO (rádio entrega em rajadas e trava)

Pedro liberou ("faca oq voce achar melhoir, faca os testes ai q precisa"). Tudo só na RAM do rádio. Drone ligado.

**Achados (medidos)**
- O hook aceita `bw 5` no fluxo de fase: o anel passa a 30,72 MSPS (bloco de 65472 amostras + 88128 puladas com o hook antigo).
- Em `bw 5` o vídeo fica ~5 MHz mais para baixo que em `bw 4`. Sintonia nf: 1 passo = 1 MHz. Histograma da frequência por nf (5800 = `0xa36`):
  `a36`: pico em −10..−7 (borda do filtro); `a30`: sino limpo −8..−2; `a2e`: −6..0; **`a2c` (−10 MHz): −4..+2, centrado.** Para cima (`a3b`) piora.
- Com `a2c` o sinal inteiro cabe: sem pico em 0, sem amontoado na borda, ponta do sincronismo dentro do filtro.
- Gravação `rec3/bw5/f8rec_bw5dec_a2c.rec` (hook pegando 1 amostra de 2), decodificada no Mac com `FPV_PHWIDE=1 FPV_COLOR=1`:
  | medida | 10 MHz (`f8rec_cor1.rec`) | 20 MHz |
  |---|---|---|
  | pixels ruins | 4,5 % | **1,2 %** |
  | linhas ruins | 2,6 % | **0,09 %** |
  | campos com trava de cor | 80 de 103 | **75 de 77** |
  | linha certa no V-sync | 100 % | 100 % |
  Imagens: `filtro20MHz_gravacao_cor.png` contra `filtro10MHz_gravacao_cor.png`. Sem chuvisco, sem parede pontilhada, cor cheia.
- MAS a entrega em `bw 5` é ruim e varia: 3,4 a 8,5 MB/s (em `bw 4`: 10–11), `waits` altos (o hook espera o gravador), e várias vezes
  `bulk IN rc=-110` (5 s sem dados). Conta: enviado + pulado = 44 a 74 % do tempo real -> o gravador DMA do rádio trabalha em rajadas nesse modo.
- Teste ao vivo `--bw5` (20 s): 4 rajadas, 31–38 de 34–43 campos com cor, depois parou; o hook deixou de responder ("AP hook ping failed").
  Recuperado com novo bringup + `gain_mid.sh`. `bw 4` continua normal com o hook novo (10,2–10,6 MB/s).

**Código**
- Hook `build/hookx/s2_ap_hook.c` (13540 B; cópia antes: `.before-bw5dec`): `bw_code == 5` -> `ds = 1`: `f8_block2` (1 amostra de 2), contas em 16 bytes por amostra,
  relógio x128/325, 2 registros de 32704 amostras por pacote USB (o registro tem de caber em meio anel). `bw 4` igual a antes.
  Duas tentativas que NÃO deram certo (removidas): esperar dentro do registro com atraso de 1 tick (lento, contas estouraram); girar em espera ativa (matou o USB).
- `s2_usb3_ctl f8run ... <arquivo> <bw>` (7º argumento, padrão 4).
- Decodificador: `cfg.ph_wide` (host `FPV_PHWIDE=1`): sem porta de portadora, sincronismo pela frequência (`use_freq`). Conserto: 1ª linha depois da trava usava
  `blank` = 1e9 no teste de "linha sem portadora" e nunca virava boa (agora usa o nível do próprio pórtico). `cfg.ch_async` não era zerado em `fpv_cfg_default` (consertado).
- Daemon: `--bw5` (pede `bw 5`, sintoniza 10 MHz abaixo, `ph_wide`). Existe, mas NÃO usar ao vivo ainda (trava o hook).
- Ferramentas: `tools/fluxo_ruido/bw5hist.py`, `bw5to4.py`.

**Próximo (para a outra sessão)**: entender por que o gravador para em `bw 5` (palavras de slot `G3_SCAN_SLOT*`: o estoque é `bw 5` com 2 slots; em `bw 4` o hook
mexe nos slots) e fazer o hook nunca ficar preso num `-110`. Se o gravador ficar contínuo em `bw 5`, a imagem ao vivo fica como a da gravação.

**Estado no fim**: óculos com hook novo (RAM), ganho +10, `s2_sdr_fpvd --daemon --live 5800 --stream --stream-hdr --ph-lin --color --verbose` (log `odji/st_live29.log`), estável.

## 2026-12-11 (12) — o vídeo estava 10 MHz FORA do centro: `--centre` (10 MHz, nf −10) dá a imagem limpa ao vivo

Só RAM do rádio. Drone desligado na 1ª parte, ligado na 2ª.

**20 MHz (`bw 5`): por que para (drone desligado)**
- Cabeçalhos das gravações: o gravador NÃO trabalha em rajadas. Pausa normal de 9 ms a cada ~169 ms (5 %). O problema: de tempos em tempos (a cada 0,03–4 s)
  a recepção para 0,4 / 0,5 / 1 / 1,5 / 2 / >3 s. O ponteiro do DMA congela, `DUMP_CTL` continua armado (0x00040101).
- Vigia no hook (13788 B; cópia antes: `s2_ap_hook.c.before-rearm`): 14 ms sem byte novo -> arma o dump de novo (`f8_arm`), tempo perdido vai como `skipped`,
  `h[15]` = nº de rearmes, `g_f8_stat[8..14]`. Disparou 214 vezes numa parada: rearmar NÃO traz o rádio de volta. Fica no hook (inofensivo; `bw 4`: 0 rearmes em 8+ rodadas).
- Não mudou nada: slot0 `bw 5` + slot1 `bw 4` e o contrário (param igual); palavras `0x71286aa0/aa4/aa8/aac/ac0/adc` (pausas iguais, ~12/s em `bw 4`). Todas devolvidas.
- `bw 4`: nunca para. Registro de texto do rádio: `/blackbox/flight*/sdrs/SDRUART-*.log` (estado, `CPLOG phy_arg_1/2` a cada 0,3 s); não mostra nada na hora da parada.
- Saída crua do ADC (`streamraw ... 4 2`, `0x00123100`) em `bw 4`: ~122,88 MSPS, senoide limpa, MAS a amplitude cai 11 dB em 2,5 MHz -> o filtro analógico também é estreito. Sem ganho.

**O achado (drone ligado)**: em `bw 4`, nf `a36` (5800), o nível do sinal era 76–233; em `a2c`/`a2d`/`a2e` é 1300–1450 (**+20 dB**). Histograma da frequência anda 1 MHz por nf
e fica centrado em `a2c`. Ou seja: o vídeo está em ~5790 MHz, e desde o começo a gente recebia na saia do filtro. (No (11) eu li isso errado como "em `bw 5` o vídeo fica 5 MHz mais baixo".)

| gravação `rec3/centro/` (`bw 4`, `FPV_COLOR=1`) | campos | linhas colocadas | pixels ruins | linhas ruins |
|---|---|---|---|---|
| `a36` (como era), decodificador normal | 90 | 95,8 % | 6,07 % | 5,95 % |
| `a2e`, normal | 93 | 94,9 % | 1,43 % | 0,48 % |
| `a2d`, `FPV_PHWIDE=1` | 93 | 98,2 % | 1,33 % | 0,04 % |
| `a2c`, `FPV_PHWIDE=1` | 89 | 97,0 % | 1,29 % | 0,24 % |
| `a2a`, `FPV_PHWIDE=1` | 97 | 96,3 % | 1,33 % | 0,07 % |
No centro o decodificador normal (porta de portadora) não trava; o modo largo (`ph_wide`) trava. `a28`, `a30`–`a34`: não servem.

**Ao vivo**: daemon com `--centre` (fica em `bw 4`, sintoniza 10 MHz abaixo, `ph_wide`). `st_live30.log`: 50–55 campos por rajada, 47–50 com cor (antes 27–45),
10,0–10,7 MB/s, decode_pct 75–83. Tela: `live_centro_1.png` (sem chuvisco, cor cheia; sobra um pouco de "dot crawl" e 1–2 linhas).

**Próximo**: achar o canal real do VTX (5790?) e tirar o "−10" fixo; afinar o modo normal (porta + segura-valor) para o sinal centrado; `--bw5` fica só para estudo.

## 2026-12-11 (13) — sinal centrado saturava o rádio; ganho 0; padrão "xadrez" ainda aberto

Drone ligado. Pedro (com `--centre` e ganho +10): "melhor, mas ainda falha mto, chuvisca, perde imagem, a cor ta mto saturada, nao ta 100%".
- Causa das falhas: com o sinal no centro (+20 dB) o pico chega a 2047 = fundo de escala (`peak 2047 sh 7` nos cabeçalhos). Nos trechos saturados a frequência
  medida abre de −2,9..+2,1 para −4,5..+5 MHz e o decodificador perde linhas (rajadas ao vivo com 38 a 9000 linhas em vez de 16500).
- Ganho: `odji/gain_g0.sh` (0/0/0, pico ~900) e `gain_g5.sh` (+5, pico ~1400). Com g0 ao vivo (`st_live31.log`): 16000–17700 linhas em TODAS as rajadas,
  ~100 linhas perdidas por rajada, campos com cor = quase todos (45/46, 54/54, 60/60). O nível sobe com o tempo (937 -> 1943 em minutos): falta um controle
  automático de ganho nosso (o daemon já recebe o pico em cada cabeçalho).
- Espectro do vídeo demodulado: em `a36` o piso de ruído era plano em 36–37 dB; no centro é 17–20 dB (**~18 dB menos ruído**).
- Sobra na imagem (`live_centro_2_ganho0.png`, igual no Mac): padrão "xadrez" nas áreas escuras, brancos estourados, manchas de cor. Medido: nas áreas escuras
  há um componente largo em ~2,88 MHz (+5 dB), outro em ~1,52 e ~5,76 MHz. Não é o som (6,501 MHz, 21 dB acima do piso; filtro novo `cfg.notch & 2` em 1,179 MHz
  não mudou o padrão; fica desligado, padrão `notch = 1`). Não é a quantização de 6 bits do hook (simulada no Mac a partir de I/Q cru: igual ao ideal com sh=5/6).
  Causa ainda NÃO achada. Próximo: decodificar o I/Q cru (`streamraw ... 4 1`, atenção: há amostras-lixo de ±32768 nas emendas) e comparar com a mesma cena.
- Testes: `test.sh` rc 0, `robust.sh` PASS (v10) depois da mudança em `fpv.c`/`fpv.h` (`nz3/nz4`, `nz_init` por bit).
- Estado: daemon `--centre`, ganho g0, log `odji/st_live32.log`. Depois de cada bringup agora: `sh odji/gain_g0.sh` (não mais `gain_mid.sh`).

## 2026-12-11 (14) — o "xadrez" era o cancelador de DC do rádio; `--centre` = 8 MHz abaixo; ganho automático

- I/Q cru (`streamraw ... 4 1`, a2c, drone ligado): o centro do círculo do sinal NÃO fica em 0. Fica deslocado por pedaços (constante por 0,3–3 ms, depois pula):
  mediana 31 contagens, p90 137, até 231 (sinal ~600). É o cancelador de DC do rádio: quando a portadora de FM fica parada perto de 0 Hz (cinza médio com o vídeo
  centrado), a média do bloco não é zero e ele "corrige" errado. Esse resto bate com a portadora: tom em |frequência da portadora| (1,44 MHz no apagamento com a2c,
  3,39 MHz com a2e) + 2ª harmônica. Com resto de 186/600 dá ±0,4 MHz de erro = o xadrez em faixas.
- Ajuste de círculo (Kasa) no Mac acha o centro a ±2 contagens em 512 amostras (128 pontos), mas é caro para o M7. NÃO feito no hook.
- Solução usada: sintonizar 8 MHz abaixo (nf `a2e`) em vez de 10: o vídeo fica todo abaixo de 0 Hz (só o branco chega perto). Luma limpa, sem xadrez
  (`live_centro_4_off8.png`). 7 MHz (`a2f`): o modo largo não trava. 12 (`a2a`, erro meu de sinal): xadrez fraco e brancos cortados.
- Ganho automático no daemon (`--agc`): `fpv_t.rec_pk_sum/n/clip` (pico dos cabeçalhos), 1 passo por rajada: pico > 1250 ou 2 % dos registros >= 1900 -> −3 dB
  (−6 se > 1700), < 600 -> +3 (+6 se < 250), limites −10..+30; escreve as 24 estruturas da tabela com `CMD_W32`. Ao vivo: ganho 3–6, pico 600–990, estável.
- Cor: com 8 MHz a cor sai mais fraca (uma faixa lateral da cor fica fora do filtro); `--sat 150` exagera halos perto de luz forte. Em uso: `--sat 120`. A afinar.
- Testes: `test.sh` rc 0, `robust.sh` PASS (v11).
- Em uso: `s2_sdr_fpvd --daemon --live 5800 --stream --stream-hdr --ph-lin --color --centre --agc --sat 120 --verbose` (log `odji/st_live36.log`).

## 2026-12-11 (15) — cor "forte, fraca, forte": nível do burst oscilava

Pedro: "bem melhor, mas a cor tá muito saturada... FORTE fraco FORTE fraco, oscila demais".
- Medido (`FPV_CDBG=1` no `fpv_host`, `a2e_b.rec`): `sf->c_amp` (nível do burst, divide a cor) ia de 0,04 a 0,157 de campo para campo -> ganho da cor 2–4x;
  croma RMS por campo 0,08 a 0,30. Causa: o ajuste lê BAIXO quando faltam linhas (soma menos coerente) e o filtro seguia com constante de 50 linhas.
- Conserto (`sc_row`): sobe rápido (0,05), desce muito devagar (0,0003). Agora burst 0,140–0,164 e croma RMS 0,079–0,101 (`a2e_b`), 0,077–0,104 (`a2e`).
- `test.sh` rc 0, `robust.sh` PASS (v12). Ao vivo com `--sat 130` (`st_live37.log`, `live_centro_5_cor_firme.png`). Sobra: halo azul/ciano perto de luz forte.

## 2026-12-11 (16) — versão guardada; rádio "surdo" depois de 2 h
- Depois de ~2 h sem drone o daemon rodava (11 MB/s, pico 83, ganho 30) mas não via o drone religado; ao parar o daemon o gravador não partiu mais
  (`f8run` 0 bytes, 214 rearmes). Novo bringup resolveu (`hookx_bringup_tarde.log`). Causa não conhecida. Falta: recuperação automática.
- Pedro (drone ligado, `st_live38.log`, ganho 12–15): "esta BEM BEM melhor, mto bom, salva isso, ainda da umas piscadas e perde as vezes".
- Cópia do estado: `versoes/2026-12-11_centro8_agc_cor_firme/` (fontes, binários, `LEIA.md`). O projeto não é um repositório git.
- Piscadas: cada rajada de 1,1 s (16 MiB) recomeça a trava: 41–55 campos de 55 possíveis. Com `--stream-mib 64` (4,4 s, `st_live39.log`): 206–221 campos de 218,
  194–203 com cor, 66,5–66,8 mil linhas por rajada. Custo: o ganho automático e a troca de canal só agem a cada 4,4 s; o buffer usa 64 MiB (óculos com ~120 MB livres).
  Em uso agora. Ideal depois: fluxo sem fim no hook, com comando de parada e ganho automático dentro do hook.

## 2026-12-11 (17) — piscadas: faixa escura e recomeço a cada comando
- Medido ao vivo (`gap_ms=` no log): entre dois comandos do rádio passam só 11–17 ms; as rajadas de 1,1 s já entregavam 97 % das linhas. "fields=" baixo era V-sync
  não visto, não perda.
- 60 telas seguidas (`cat sdr-canvas.bin` a cada ~100 ms): 1 tela com as 86 linhas de baixo escuras (cor "sem dado" 0x101418) = a piscada. Causa exata não achada.
- Consertos: (a) `fpv_field_blit_color`: linha sem dado não é pintada de escuro, fica o que já estava na tela; (b) `fpv_rec_gap()` + relógio do rádio nos cabeçalhos
  (`cyc`, `prod`, `cons`): o decodificador NÃO zera mais a cada comando, pula o tempo exato entre os dois (`fpv_skip`); só zera depois de 2 s parado.
  Teste no Mac (`FPV_GAP=início,corte,modo`): mesmas linhas colocadas que com o zerar.
- Ao vivo com rajadas de 1,1 s de novo (`st_live41.log`): `lost=0` em todas as rajadas (antes subia), campos com cor = quase todos (55/55, 51/51, 46/46),
  ganho automático age a cada 1,1 s. 90 telas seguidas: nenhuma faixa escura; as mudanças grandes eram movimento real na cena.
- `test.sh` rc 0, `robust.sh` PASS (v13). Cópia: `versoes/2026-12-11b_sem_piscar/`.
- Comando em uso: `s2_sdr_fpvd --daemon --live 5800 --stream --stream-hdr --ph-lin --color --centre --agc --sat 130 --verbose` (sem `--stream-mib`).
- Não feito: fluxo sem fim dentro do hook (não foi preciso por enquanto).

## 2026-12-11 (18) — scan de canais: o que já existe e o que falta
- O daemon já tem o scan (`run_live_scan`, `CMD_SCAN_CH`, 48 canais "common" ou 88 "all") e lê `odji/analog.cmd` entre as rajadas. Testado no modo de fluxo
  com `echo 'search common' >> odji/analog.cmd` (drone desligado, `st_live42.log`): `SCAN DONE: ch=47 hits=0`, `odji/scan-results.txt` escrito, fluxo voltou sozinho.
- Mudança: durante o scan o ganho do rádio fica fixo em 10 (igual para todos os canais); depois o `--agc` volta.
- O menu com botão 5D também já existe em fonte: `build/mods3x/mods/analog-menu/analog_menu.c` (lê `/dev/input/event0` e `event3`: 103 cima, 108 baixo, 105 esq,
  106 dir, 28 OK, 158 voltar; escreve `analog.cmd`; mostra os canais achados de `analog.status`), mais `input-guard` (cala as teclas da UI de fábrica enquanto o
  menu está aberto) e `menu-inject`. Foi provado no Goggles N3, NÃO no Goggles 3. No óculos agora só estão carregados `mod_display_hook.so` e `mod_sdr_view.so`.
- Falta (precisa do OK do Pedro: tipo novo de passo): compilar e carregar `mod_analog_menu.so` + `mod_input_guard.so` na UI do óculos (RAM, `/data/local/tmp`),
  reiniciando a UI modificada; conferir os códigos do 5D no Goggles 3; testar o scan com o drone ligado.

## 2026-12-11 (19) — menu com 5D carregado no Goggles 3 (Pedro aprovou: "sim pode")
- Compilado com o NDK 28 do Mac (`~/Library/Android/sdk/ndk/28.1.13356709/.../bin` no PATH + `mods/analog-menu/build.sh`, `mods/input-guard/build.sh`):
  `build/mods3x/build/mod_analog_menu.so` (76960 B), `mod_input_guard.so` (13920 B). No óculos: `odji/ui/mods/` + temas em `odji/themes/`.
- UI reiniciada (pid novo 15609), mesma receita, com o guard no preload:
  `cd /data/local/tmp/odji/ui; runcon u:r:dji_services:s0 env LD_PRELOAD=$D/ui/libodji_loader.so:$D/ui/mods/mod_display_hook.so:$D/ui/mods/mod_input_guard.so ODJI_MODS_DIR=$D/ui/mods setsid /system/bin/dji_glasses -g -f`
  `odji/mods.list`: analog-menu 0.4.0, display-hook, input-guard 0.2.0, sdr-view.
- `touch odji/analog-on` abre o menu (cria `overlay-on`); `rm` fecha. Captura: `touch odji/analog-shot` -> `odji/analog-shot.ppm`. Tela: `menu_g3_1.png`
  (abas GOGGLE / ANALOG / AIR, desenha certo em 1920x1080).
- NÃO testado ainda: botões 5D de verdade no Goggles 3 (códigos 103/108/105/106/28/158 vêm do N3), toque longo no VOLTAR (>1,2 s) para abrir, busca com drone ligado.

## (20) Menu nativo da DJI no Goggles 3 — 2026-12-11

- Jeito 1: `mod_menu_inject.so` portado para o G3 (build 38460). Acha tudo por nome exportado de `libew_gls.so`;
  confere vtables (magia 0x434c4153, classe pai), slots 55/57/59/60 e tamanhos; se algo não bate, não faz nada.
  Linha "ODJI" aparece no topo do menu lateral (foto `menu_nativo_g3.png`).
- Leitura (probe só leitura): Transmissão, Configurações e Mais usam `MxMenuDefinitionMenuItem_subMenuAction`, que faz
  `PopUp(MxBindableMenuItem__Menu(sender), menuDef+0x78, LoadMenuDataSource(menuDef))`.
- Jeito 2 (página nativa): mesma chamada com a classe `DuThemedControlsLevel2Menu` (a de Configurações; a de Transmissão
  traz abas Piloto/Observador) e um `MxMenuDefinitionabstractMenuDataSource` próprio (`AppendItem`), linhas
  `MxBindableMenuItemData` + `MxBindableMenuItemActionValue` criadas por `EwNewObjectIndirect`. Tipo da linha +0x90 = 18 (ação);
  0 = rótulo (com 0 a interface caiu em `MxBindableLabelMenuItem_InitializeWithData`).
- Queda 2: coletor de lixo (`EwReclaimMemory`) caiu porque o "objeto" da ação era um int estático e a linha ODJI era
  uma cópia falsa em memória estática. Conserto: objetos reais, `EwLockObject` na linha ODJI, e o objeto da ação é o próprio valor.
- Testado por tecla injetada + captura das telas 1920x1080 dentro do processo (`ui-shot`): abrir página, lista de bandas,
  lista de canais (F4 5800 enviado ao receptor), escolha salva em `menu-page.state` e volta após reiniciar a interface.
- Vídeo analógico pausa com o menu da DJI aberto e volta quando ele fecha (`sdr-view-off`, hook do Dismiss).
- Com sendevent, 103 desce e 108 sobe nesta página (contrário do esperado); no 5D real ainda não testado.
- Versão: `versoes/2026-12-11c_menu_nativo/`.
- Atualização: linha renomeada para "Analog", última posição, ícone `DuImageQuickBarWifiScreen`
  (carregado com `EwLoadResource(&recurso, __vmt_ResourcesBitmap)`; ícones coloridos como `DuImageRadio` não ficam bons).
- Pedro: "abre o menu, vejo os canais e nada aparece". Duas causas: (1) rádio surdo de novo (st_live42: fields=0 a tarde toda,
  pk≈80 com ganho 30) → novo bringup + daemon (st_live43): fields≈50, cor ok; (2) o vídeo pausado (`sdr-view-off`) não voltava
  ao fechar o menu com VOLTAR (o Dismiss do menu principal não é chamado nesse caminho). Conserto: "Vídeo analógico" fecha a página
  e o menu e liga o vídeo na hora (foto `menu_nativo_video.png`). Falta: recuperação automática do rádio surdo.

## (21) Partida automática: estudo só leitura (2026-12-11)
- Lido só no backup (Mac). Nada gravado no óculos.
- O ADB root vem do comando DUML e some ao desligar (duml_adb_enable.py: "until the next power cycle").
- Nenhum script de partida (start_dji_system.sh, product_config.sh, dji_e3t_platform_config.sh, rc em /system/etc/init) roda arquivo de /data ou /blackbox. dji_glasses.rc liga sem LD_PRELOAD.
- /system tem dm-verity com restart_on_corruption: gravar lá = óculos não liga. Proibido.
- OpenDJI (N3): gancho por nome de arquivo em /blackbox/system/sys_perf (falha de injeção). Eles mesmos dizem que não sobrevive a desligar e ligar ("cold reboot"). Não usar.
- Conclusão: sem gravar /system, cada partida precisa de um gatilho externo por USB (Mac, celular ou placa pequena).
- Plano proposto: script único no Mac `tools/ligar_analog.sh` (ADB DUML + push + bringup + daemon + UI com mods), ~1-2 min. Depois, o mesmo num celular/placa ligada no USB.
- ATUALIZAÇÃO (21b): achado um caminho real no GitHub: morrob955/OpenGoggles (fw 1600 build 38460 = o nosso) e instant-picture/GogglesRoot-OpenDJI (fw 1400).
  - A cada partida, product_debug_config roda `start_upgrade_test.sh -r &` → `upgrade_test load_cmd` (binário stock) → executa o comando salvo em `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` (+ `upgrade_info`). Conferido no nosso backup.
  - Comando: `/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test`. O loader apaga o bloco depois; persist.sh re-arma após 8 s.
  - persist.sh: SELinux permissive por devmem com guarda (0x17B6648 == 0x01000100 → byte 0x17B6649 = 0), depois troca a UI pela UI com mods (volta à stock se morrer em 10 s), depois bringup no próprio óculos.
  - Grava só em /cache (apagado por reset de fábrica ou update) e /data/local/tmp. Nada em /system, /vendor, boot ou rádio.
  - Cópia para leitura: scratchpad/gh/og e scratchpad/gh/gr (não rodado).
- (21c) Partida automática testada a frio: persist.sh rodou, re-armou, UI com mods e rádio ligados sozinhos (~1 min). Problemas do Pedro: (1) menu ficava por cima do vídeo: BACK não chama Dismiss → nova thread lê Owner do menu (+0x30), testada com teclas: vídeo volta só ao fechar o menu todo; (2) travou perto do drone: decodificador preso (fields=0 com pk alto), só a busca (gap > 2 s) destravava → reset automático após 3 rajadas vazias + reset ao trocar canal. Scan fino agora acerta F4 (FINE SCAN -> F4, 2 vezes). Versão em versoes/2026-12-11d_partida_automatica.
- (21d) Teste do Pedro: perto ainda caía 3-5 s (ganho lento: 1 passo de 3-6 dB por rajada de 1,1 s); longe aparecia a tela de depuração (espectro/cascata). Correção: rajadas de 6 MiB + passos -9/-6/-3; tela "SEM SINAL" com chuvisco (sem_sinal.png). Taxa igual (~45 campos/s com cor).
- APROVADO pelo Pedro ("esta bom, mto bom"). Versão salva em versoes/2026-12-11d_partida_automatica (fontes + binários).

## (22) v0.2 — linha a linha, tela em RAM, vigia do rádio (2026-12-11 noite)
- Base v0.1 medida no óculos: 18–38 quadros/s na tela, `skip_draw` 1–8 por rajada, desenho 12–18 ms, CPU ~3,5 de 4 núcleos
  (`dji_media_server` 60–67 % logo depois de ligar).
- Causa dos quadros pulados: depois de cada desenho (13 ms = ~200 linhas) a fila passava de 40 linhas e o campo seguinte era pulado.
- Mudanças: fila 512 + `--skip-rows 300`; `--draw-rows` (faixas de >= 12 linhas enquanto o campo chega); tela em `/dev/odji` (RAM);
  `mod_sdr_view` copia só as linhas novas e não lê a memória da tela de volta (12 ms -> 0,9 ms); `lat_ms` no log; `sdr-view.stats`.
- Quadro inteiro (v0.2 sem `--draw-rows`): `skip_draw` 0, fps 39–41, `lat_ms` 15, idade na tela 14 ms (~30 ms no total).
- Linha a linha: `lat_ms` 4–10, idade na tela 1,7–3,6 ms (~7 ms no total), fps 31–41. Pedro: "Liso e bom". Vira o padrão.
- O rádio entrega ~33 campos/s (10,4 MB/s de 15,36): esse é o limite de lisura agora, não o desenho.
- Rádio surdo de novo às 18:27 (receptor preso tentando o USB, sem log). Novo `watchdog.sh`: log parado 30 s -> `bringup_on.sh`.
  Teste a frio (boot 429): partida automática com `--draw-rows` e vigia; receptor congelado de propósito às 20:33:32, vídeo de volta 20:34:24.
- `dji_media_server` é o servidor da tela (`/dev/dji_display`): não pode parar. ~14 % depois dos primeiros minutos.
- Pausa entre rajadas 11–14 ms: sem mudança (exige mudar o gancho do rádio).
- Teste antigo `test_sdr_view` falhava desde a troca 2x -> 3x: corrigido, mais teste de cópia por linhas. `fstream/test.sh` igual.
- Versão: `versoes/2026-12-11e_v0.2_linha_a_linha/`.
- Atraso total (VTX -> olho), por partes. Os 7 ms da v0.2 são só "dados do rádio no processador -> tela pronta":

  | Parte | Atraso | Medido? |
  |---|---|---|
  | Ar (VTX -> antena do óculos) | ~0 ms | — |
  | Rádio do óculos guarda e envia pelo USB | ~1–6 ms (estimado: registros de ~1 ms + atraso do anel) | não |
  | Decodificar e desenhar (`lat_ms`) | ~5 ms | sim |
  | Cópia para a tela (`sdr-view.stats` age_us) | ~2 ms | sim |
  | Painel mostrar a imagem | ~5–16 ms (estimado) | não |
  | **Total do óculos** | **~15–30 ms (estimado)** | não |

  A câmera do drone soma o atraso dela (igual em qualquer receptor). Na v0.1 o mesmo total era ~25 ms maior.
  Medida real pendente: cronômetro de celular na frente da câmera + outro celular em câmera lenta (240 fps) filmando
  o cronômetro e a tela do óculos juntos; a diferença = atraso total (câmera + VTX + óculos).
