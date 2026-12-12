#!/system/bin/sh
# Troca a versão do receptor sem reiniciar o rádio.  Uso: versao.sh 0.1|0.2|0.3   (sem nada: mostra a ativa)
ODJI=/data/local/tmp/odji
if [ -z "$1" ]; then echo "ativa: $(cat $ODJI/versao.ativa 2>/dev/null)"; exit 0; fi
case "$1" in 0.1|0.2|0.3) ;; *) echo "use 0.1, 0.2 ou 0.3"; exit 1 ;; esac
P=$(pidof s2_sdr_fpvd | cut -d' ' -f1)
FREQ=5800
if [ -n "$P" ]; then
  F=$(tr '\0' '\n' < /proc/$P/cmdline | grep -A1 -x -- --live | tail -1)
  case "$F" in [0-9][0-9][0-9][0-9]) FREQ=$F ;; esac
fi
echo "$1" > "$ODJI/versao"
touch "$ODJI/watchdog-off"                 # o vigia não deve agir durante a troca
pkill -x s2_sdr_fpvd 2>/dev/null
i=0; while pidof s2_sdr_fpvd >/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
pidof s2_sdr_fpvd >/dev/null && { pkill -9 -x s2_sdr_fpvd; sleep 1; }
sh "$ODJI/autostart/start_rx.sh" "$FREQ"
sleep 3; rm -f "$ODJI/watchdog-off"
