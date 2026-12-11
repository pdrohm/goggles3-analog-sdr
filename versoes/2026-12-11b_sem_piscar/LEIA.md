# Versão de 2026-12-11 (tarde, 2): sem recomeço entre comandos do rádio

Pedro: "esta BEM BEM melhor, mto bom, salva isso, ainda da umas piscadas e perde as vezes, mas esta mto bom."

O que tem: sintonia 8 MHz abaixo (`--centre`, nf 0xa2e para 5800), modo de 10 MHz (`bw 4`), decodificador largo (`ph_wide`),
ganho automático (`--agc`), nível do burst firme, cor 130 %. Hook do rádio 13788 B (com vigia de rearme).

## Como ligar (tudo só na RAM do rádio)
1. `ODJI_PRODUCT=e3t_zv902 ANDROID_SERIAL=987654321ABCDEF python3 build/hookx/s2_ap_bringup.py`
2. No óculos, em `/data/local/tmp`:
   `./s2_sdr_fpvd --daemon --live 5800 --stream --stream-hdr --ph-lin --color --centre --agc --sat 130 --verbose > odji/st_live.log 2>&1 &`
3. Parar: `touch /data/local/tmp/odji/fpvd.stop`, esperar 3 s, apagar o arquivo.

## Arquivos
Fontes e binários copiados de `build/fstream`, `build/fpvd`, `build/hookx` neste estado. Detalhes: `resultados/casa2/placar.md`, seções (12) a (15).

## Falta
Piscadas / perda de imagem às vezes; halo azul perto de luz forte; o rádio parou de ver o sinal depois de ~2 h parado (voltou com novo bringup).
