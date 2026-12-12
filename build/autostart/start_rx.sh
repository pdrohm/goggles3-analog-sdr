#!/system/bin/sh
# Goggles 3 analógico: liga o receptor da versão escolhida.  Uso: start_rx.sh <MHz>
# Versão: arquivo odji/versao com 0.1, 0.2 ou 0.3 (sem arquivo = a mais nova).  Cada versão tem o seu binário
# /data/local/tmp/s2_sdr_fpvd.v01/.v02/.v03; ele é copiado para s2_sdr_fpvd (o nome do processo não muda).
# odji/box43-on: imagem 4:3 com faixas pretas (sem o arquivo: esticada para 16:9, como antes).
ODJI=/data/local/tmp/odji
T=/data/local/tmp
FREQ=${1:-5800}
VER=$(cat "$ODJI/versao" 2>/dev/null)
case "$VER" in 0.1|0.2|0.3) ;; *) VER=0.3 ;; esac
BIN="$T/s2_sdr_fpvd.v0${VER#0.}"
if [ -x "$BIN" ] && ! cmp -s "$BIN" "$T/s2_sdr_fpvd"; then cp -f "$BIN" "$T/s2_sdr_fpvd"; chmod 755 "$T/s2_sdr_fpvd"; fi
case "$VER" in
  0.1) X="--sat 130"; rm -f /dev/odji/sdr-canvas.bin ;;   # v0.1 escreve a tela em /data: a tela em RAM sai
  0.2) X="--sat 130 --draw-rows" ;;
  *)   X="--sat 100 --draw-rows" ;;                      # v0.3: cor no sinal fraco, filtro que segue o ruído
esac
[ -f "$ODJI/box43-on" ] && X="$X --box43"
echo "$VER" > "$ODJI/versao.ativa"
: > "$ODJI/st_boot.log"
cd "$T"
setsid ./s2_sdr_fpvd --daemon --live "$FREQ" --stream --stream-hdr --ph-lin --color --centre --agc --stream-mib 6 $X --verbose \
  >> "$ODJI/st_boot.log" 2>&1 < /dev/null &
echo "v$VER $FREQ MHz"
