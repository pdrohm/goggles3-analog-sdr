#!/system/bin/sh
# Goggles 3 analógico v0.4: troca analógico / digital pelo menu, sem o Mac.
# Roda como root desde a partida (persist.sh).  O menu (mod_menu_inject) só escreve um pedido em odji/modo.req.
#
# Com o motor novo (odji/tg/bin/analog_view, do tinkerglass, AGPL-3.0):
#   analog  -> liga o serviço do motor (analog_view serve), que lê o canal em odji/analog.cmd (o menu escreve)
#   digital -> pede "set-mode digital" ao serviço: o rádio volta ao firmware da DJI, sem reiniciar o óculos
# Sem o motor (pacote antigo):
#   analog  -> bringup_on.sh (gancho na RAM) e o receptor s2_sdr_fpvd
#   digital -> guarda "digital" e reinicia o óculos (o gancho antigo não sai sem reiniciar)
# Só grava em /data/local/tmp/odji.  Log: odji/autostart.log; o do motor: odji/analog-service.log.
D=${MODO_DIR:-/data/local/tmp/odji}
REQ=$D/modo.req
MODE=$D/modo
LOG=$D/autostart.log
PIDF=$D/modo.pid
BRINGUP=${MODO_BRINGUP:-$D/autostart/bringup_on.sh}
UIRESTART=${MODO_UIRESTART:-$D/autostart/ui_restart.sh}
ENGINE=${MODO_ENGINE:-$D/tg/bin/analog_view}
HOOKBIN=${MODO_HOOKBIN:-$D/tg/bin/radio_hook.bin}
SVC_PID=$D/analog-service.pid
SVC_LOG=$D/analog-service.log
ACMD=$D/analog.cmd
BGCONF=$D/bg.conf
TICK=${MODO_TICK:-1}
log() { echo "[$(date +%H:%M:%S)] modo: $*" >> "$LOG"; }
do_reboot() {
  if [ -n "$MODO_REBOOT" ]; then $MODO_REBOOT; return; fi
  /system/bin/reboot || setprop sys.powerctl reboot
}
engine() { [ -x "$ENGINE" ] && [ -f "$HOOKBIN" ]; }
svc_running() { [ -f "$SVC_PID" ] && kill -0 "$(cat "$SVC_PID" 2>/dev/null)" 2>/dev/null; }
# A command for the service, under the lock it shares with the menu and itself (files_lock.h: odji/files.lock)
acmd() {
  ( flock -x 9 2>/dev/null; echo "$1" >> "$ACMD" ) 9>"$D/files.lock"
}
svc_start() {
  [ -f "$SVC_LOG" ] && [ "$(stat -c %s "$SVC_LOG" 2>/dev/null || echo 0)" -gt 1000000 ] && : > "$SVC_LOG"
  ( ulimit -c 0; exec setsid "$ENGINE" serve "$HOOKBIN" ) </dev/null >>"$SVC_LOG" 2>&1 &
  echo $! > "$SVC_PID"
  log "analog: motor ligado (pid $!)"
}

if [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; then exit 0; fi
echo $$ > "$PIDF"
rm -f "$REQ"                       # pedido velho de antes da partida: ignorar
log "start (pid $$, modo $(cat "$MODE" 2>/dev/null || echo analog), motor $(engine && echo novo || echo antigo))"

n=0
while :; do
  sleep "$TICK"
  [ -n "$MODO_MAX_TICKS" ] && { n=$((n+1)); [ "$n" -gt "$MODO_MAX_TICKS" ] && break; }
  [ -s "$REQ" ] || continue
  r=$(head -n 1 "$REQ" | tr -d ' \r\n')
  rm -f "$REQ"
  case "$r" in
    analog)
      # Segurança (do tinkerglass): com um drone O4 conectado e armado (ou até 10 s depois de perder o link), a tela
      # (gui_lease.c) cria odji/flying e o rádio fica com a DJI.
      if [ -e "$D/flying" ]; then log "analog: recusado, drone O4 armado"; continue; fi
      echo analog > "$MODE"
      if engine; then
        # O menu já escreveu o canal em analog.cmd; sem nada lá, o padrão F4 5800.
        [ -s "$ACMD" ] || acmd "set-mode analog band F ch 4 freq 5800"
        if svc_running; then log "analog: motor já ligado"; else svc_start; fi
        continue
      fi
      # Pacote antigo: fundo preto no lugar das fotos da DJI e o receptor antigo.
      if [ ! -s "$BGCONF" ] && [ -f "$D/bg/black.jpg" ] && [ -f "$UIRESTART" ]; then
        printf 'home=%s\nidle=%s\n' "$D/bg/black.jpg" "$D/bg/idle-black.jpg" > "$BGCONF"
        log "analog: fundo preto, reabrindo a tela"
        sh "$UIRESTART" >/dev/null 2>&1 </dev/null
        log "analog: tela rc=$?"
      fi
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
      if engine; then
        if svc_running; then
          acmd "set-mode digital"
          log "digital: motor devolve o rádio à DJI (sem reiniciar)"
        else
          log "digital: motor desligado, nada a fazer"
        fi
        continue
      fi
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
