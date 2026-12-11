#!/system/bin/sh
# v0.2 watchdog for the analog receiver (Goggles 3).
# The radio can stop answering ("deaf radio"): the receiver then only retries and writes no log line.
# Each 5 s: if the receiver runs but its log did not change for 30 s, start the radio again (bringup_on.sh, RAM only).
# Off switch: touch /data/local/tmp/odji/watchdog-off.  Log: odji/autostart.log.  Keeps st_boot.log under 4 MB.
ODJI=/data/local/tmp/odji
LOG=$ODJI/autostart.log
ST=$ODJI/st_boot.log
PIDF=$ODJI/watchdog.pid
log() { echo "[$(date +%H:%M:%S)] watchdog: $*" >> "$LOG"; }
if [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; then exit 0; fi
echo $$ > "$PIDF"
log "start (pid $$)"
last_fix=0
while :; do
  sleep 5
  [ -f "$ODJI/watchdog-off" ] && continue
  [ -f "$ST" ] || continue
  pidof s2_sdr_fpvd >/dev/null || continue
  now=$(date +%s)
  mt=$(stat -c %Y "$ST" 2>/dev/null || echo "$now")
  sz=$(stat -c %s "$ST" 2>/dev/null || echo 0)
  [ "$sz" -gt 4000000 ] && { : > "$ST"; log "st_boot.log trimmed"; }
  age=$((now - mt))
  if [ "$age" -ge 30 ] && [ $((now - last_fix)) -ge 90 ]; then
    log "receiver log still for ${age}s: radio again (bringup_on.sh)"
    last_fix=$now
    sh "$ODJI/autostart/bringup_on.sh" >/dev/null 2>&1
    log "bringup rc=$?"
  fi
done
