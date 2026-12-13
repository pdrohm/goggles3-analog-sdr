#!/system/bin/sh
# Goggles 3 analógico v0.4: troca analógico / digital pelo menu, sem o Mac.
# Roda como root desde a partida (persist.sh).  O menu (mod_menu_inject) só escreve um pedido em odji/modo.req:
#   analog  -> liga o gancho do rádio e o receptor agora (bringup_on.sh, só RAM), se ainda não estão ligados
#   digital -> guarda "digital" em odji/modo e reinicia o óculos (o gancho não sai sem reiniciar)
# odji/modo guarda a escolha para a próxima partida (sem o arquivo = analog, como antes).
# Só grava em /data/local/tmp/odji.  Log: odji/autostart.log.
D=${MODO_DIR:-/data/local/tmp/odji}
REQ=$D/modo.req
MODE=$D/modo
LOG=$D/autostart.log
PIDF=$D/modo.pid
BRINGUP=${MODO_BRINGUP:-$D/autostart/bringup_on.sh}
TICK=${MODO_TICK:-1}
log() { echo "[$(date +%H:%M:%S)] modo: $*" >> "$LOG"; }
do_reboot() {
  if [ -n "$MODO_REBOOT" ]; then $MODO_REBOOT; return; fi
  /system/bin/reboot || setprop sys.powerctl reboot
}

if [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; then exit 0; fi
echo $$ > "$PIDF"
rm -f "$REQ"                       # pedido velho de antes da partida: ignorar
log "start (pid $$, modo $(cat "$MODE" 2>/dev/null || echo analog))"

n=0
while :; do
  sleep "$TICK"
  [ -n "$MODO_MAX_TICKS" ] && { n=$((n+1)); [ "$n" -gt "$MODO_MAX_TICKS" ] && break; }
  [ -s "$REQ" ] || continue
  r=$(head -n 1 "$REQ" | tr -d ' \r\n')
  rm -f "$REQ"
  case "$r" in
    analog)
      echo analog > "$MODE"
      if pidof s2_sdr_fpvd >/dev/null; then
        log "analog: receptor já ligado"
      elif [ -f "$D/bringup-on.pid" ] && kill -0 "$(cat "$D/bringup-on.pid" 2>/dev/null)" 2>/dev/null; then
        log "analog: bring-up já rodando"
      else
        log "analog: ligando o rádio (bringup_on.sh)"
        sh "$BRINGUP" >/dev/null 2>&1 </dev/null
        log "analog: bringup rc=$?"
      fi
      ;;
    digital)
      echo digital > "$MODE"
      sync
      log "digital: reiniciando o óculos"
      pkill -x s2_sdr_fpvd 2>/dev/null   # o vigia só age com o receptor rodando
      sleep 1
      sync
      do_reboot
      ;;
    *) log "pedido desconhecido: '$r' (ignorado)" ;;
  esac
done
rm -f "$PIDF"
