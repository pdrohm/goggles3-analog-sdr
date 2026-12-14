#!/bin/sh
# Mac test for v0.4 mode switch: modo.sh and persist.sh with fake device commands.  Nothing touches the goggles.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
W=${TMPDIR:-/tmp}/odji_modo_test.$$
fail=0
ok()  { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=1; }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }

setup() {
  rm -rf "$W"; mkdir -p "$W/odji/autostart" "$W/bin" "$W/cache" "$W/ui/mods"
  D=$W/odji
  : > "$W/calls"
  # fake commands: each one records its call
  for c in setprop getenforce reboot pkill sync flock; do
    printf '#!/bin/sh\necho "%s $*" >> "%s/calls"\n' "$c" "$W" > "$W/bin/$c"
  done
  printf '#!/bin/sh\nexec /bin/sleep 0.05\n' > "$W/bin/sleep"
  printf '#!/bin/sh\n[ -f "%s/fake_%s" ] && cat "%s/fake_%s" || exit 1\n' "$W" '$1' "$W" '$1' > "$W/bin/pidof"
  printf '#!/bin/sh\ncase "$1" in ro.product.device) echo e3t_zv902;; ro.build.version.incremental) echo 38460;; ro.bootmode) echo normal;; *) echo 1;; esac\n' > "$W/bin/getprop"
  printf '#!/bin/sh\ncase "$1" in wc) shift; exec wc "$@";; devmem) [ $# = 3 ] && echo 0x01000100;; esac\n' > "$W/bin/busybox"
  printf '#!/bin/sh\nexec "$@"\n' > "$W/bin/setsid"
  printf '#!/bin/sh\necho "bringup" >> "%s/calls"\n' "$W" > "$D/autostart/bringup_on.sh"
  printf '#!/bin/sh\necho "uirestart" >> "%s/calls"\n' "$W" > "$D/autostart/ui_restart.sh"
  printf '#!/bin/sh\necho "dji_glasses $*" >> "%s/calls"\nexec /bin/sleep 3\n' "$W" > "$W/bin/dji_glasses"
  chmod +x "$W"/bin/*
  export PATH="$W/bin:/usr/bin:/bin" MODO_DIR="$D" MODO_TICK=0 MODO_REBOOT="reboot"
}

run_modo() { MODO_MAX_TICKS=${1:-3} sh "$HERE/modo.sh"; }

# 1) analog request, radio off -> bring-up once, modo=analog
setup; echo analog > "$D/modo.req.later"
( /bin/sleep 0.2; mv "$D/modo.req.later" "$D/modo.req" ) & MODO_TICK=0.1 run_modo 10; wait
check "analog: bring-up called once" '[ "$(grep -c ^bringup "$W/calls")" = 1 ]'
check "analog: modo saved" '[ "$(cat "$D/modo")" = analog ]'
check "analog: request removed" '[ ! -e "$D/modo.req" ]'
check "analog: no reboot" '! grep -q ^reboot "$W/calls"'
check "analog, no black picture: screen not restarted" '! grep -q ^uirestart "$W/calls" && [ ! -e "$D/bg.conf" ]'

# 1b) analog request with the black picture -> bg.conf written, screen restarted once, then bring-up
setup; mkdir -p "$D/bg"; : > "$D/bg/black.jpg"
( /bin/sleep 0.2; echo analog > "$D/modo.req"; /bin/sleep 0.5; echo analog > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 14; wait
check "analog+bg: bg.conf points to black" 'grep -q "^home=$D/bg/black.jpg" "$D/bg.conf" && grep -q "^idle=$D/bg/idle-black.jpg" "$D/bg.conf"'
check "analog+bg: screen restarted once" '[ "$(grep -c ^uirestart "$W/calls")" = 1 ]'
check "analog+bg: screen before radio" '[ "$(grep -E "^(uirestart|bringup)" "$W/calls" | head -1)" = uirestart ]'

# 1c) new engine: analog -> default channel when the menu wrote none, service started once; digital -> no reboot
engine_setup() {
  setup
  mkdir -p "$D/tg/bin"
  printf '#!/bin/sh\necho "engine $*" >> "%s/calls"\nexec /bin/sleep 5\n' "$W" > "$D/tg/bin/analog_view"
  chmod +x "$D/tg/bin/analog_view"; : > "$D/tg/bin/radio_hook.bin"
}
engine_setup
( /bin/sleep 0.2; echo analog > "$D/modo.req"; /bin/sleep 0.4; echo analog > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 12; wait
check "engine analog: default channel" 'grep -q "^set-mode analog band F ch 4 freq 5800$" "$D/analog.cmd"'
check "engine analog: service started once" '[ "$(grep -c "^engine serve $D/tg/bin/radio_hook.bin" "$W/calls")" = 1 ]'
check "engine analog: old receiver not used" '! grep -q ^bringup "$W/calls"'
check "engine analog: second request logged" 'grep -q "motor já ligado" "$D/autostart.log"'
( /bin/sleep 0.2; echo digital > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 6; wait
check "engine digital: set-mode digital sent" 'grep -q "^set-mode digital$" "$D/analog.cmd"'
check "engine digital: no reboot" '! grep -q ^reboot "$W/calls"'
kill "$(cat "$D/analog-service.pid")" 2>/dev/null
engine_setup; echo "set-mode analog band R ch 1 freq 5658" > "$D/analog.cmd"
( /bin/sleep 0.2; echo analog > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 6; wait
check "engine analog: menu channel kept" '[ "$(cat "$D/analog.cmd")" = "set-mode analog band R ch 1 freq 5658" ]'
kill "$(cat "$D/analog-service.pid")" 2>/dev/null
engine_setup; : > "$D/flying"
( /bin/sleep 0.2; echo analog > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 6; wait
check "O4 armed: analog refused" '! grep -q "^engine" "$W/calls" && [ ! -e "$D/analog.cmd" ] && grep -q "drone O4 armado" "$D/autostart.log"'
engine_setup
( /bin/sleep 0.2; echo digital > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 6; wait
check "engine digital, service off: no reboot, no command" '! grep -q ^reboot "$W/calls" && [ ! -e "$D/analog.cmd" ]'

# 2) analog request, receiver already running -> nothing
setup; echo 123 > "$W/fake_s2_sdr_fpvd"
( /bin/sleep 0.2; echo analog > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 10; wait
check "analog+running: no bring-up" '! grep -q ^bringup "$W/calls"'

# 3) digital request -> modo=digital, receiver stopped, reboot
setup; echo 123 > "$W/fake_s2_sdr_fpvd"
( /bin/sleep 0.2; echo digital > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 10; wait
check "digital: modo saved" '[ "$(cat "$D/modo")" = digital ]'
check "digital: receiver stopped" 'grep -q "^pkill -x s2_sdr_fpvd" "$W/calls"'
check "digital: reboot called" 'grep -q ^reboot "$W/calls"'
check "digital: no bring-up" '! grep -q ^bringup "$W/calls"'

# 4) stale request from before boot is ignored; junk request ignored
setup; echo digital > "$D/modo.req"; run_modo 3
check "stale request ignored (no reboot)" '! grep -q ^reboot "$W/calls"'
setup; ( /bin/sleep 0.2; echo 'rm -rf /' > "$D/modo.req" ) & MODO_TICK=0.1 run_modo 10; wait
check "junk request: nothing done" '! grep -qE "^(reboot|bringup)" "$W/calls" && [ ! -e "$D/modo" ]'
check "junk request: logged" 'grep -q "pedido desconhecido" "$D/autostart.log"'

# 5) single instance
setup; /bin/sleep 5 & SP=$!; echo $SP > "$D/modo.pid"; run_modo 3
check "second copy exits at once" '! grep -q "modo: start" "$D/autostart.log" 2>/dev/null'
kill $SP 2>/dev/null

# 6) persist.sh boot: digital -> no bring-up, video-stop set, helper started; analog -> bring-up
boot() { # $1 = modo file content or "none"
  setup
  [ "$1" = none ] || echo "$1" > "$D/modo"
  mkdir -p "$D/ui/mods"; : > "$D/ui/libodji_loader.so"; : > "$D/ui/mods/mod_menu_inject.so"
  echo 77 > "$W/fake_dji_glasses"
  cp "$HERE/modo.sh" "$D/autostart/modo.sh"
  sed -e "s#^D=.*#D=$D#" -e "s#^T=.*#T=$W#" -e "s#^C=.*#C=$W/cache#" \
      -e "s#/system/bin/sh #sh #g" -e "s#/system/bin/dji_glasses#$W/bin/dji_glasses#" \
      -e 's#kill \$(pidof dji_glasses)#true#' -e 's#kill -9 \$(pidof dji_glasses)#true#' \
      "$HERE/persist.sh" > "$W/persist.sh"
  rm -f "$W/fake_dji_glasses.gone"
  MODO_MAX_TICKS=2 sh "$W/persist.sh"
  # persist forks its work: wait for its log lines
  i=0; while [ $i -lt 100 ]; do grep -qE "modo digital|bringup rc" "$D/autostart.log" 2>/dev/null && break; /bin/sleep 0.1; i=$((i+1)); done
  /bin/sleep 3   # let the re-arm loop (30 x fake sleep) end before the next setup
}
boot digital
check "boot digital: no bring-up" '! grep -q ^bringup "$W/calls"'
check "boot digital: video-stop set" '[ -e "$D/video-stop" ]'
check "boot digital: analog view off (sdr-view-off)" '[ -e "$D/sdr-view-off" ]'
check "boot digital: logged" 'grep -q "modo digital" "$D/autostart.log"'
check "boot digital: helper started" 'grep -q "modo: start" "$D/autostart.log"'
boot none
check "boot no file: digital, no bring-up" '! grep -q ^bringup "$W/calls" && [ -e "$D/video-stop" ]'
boot analog
check "boot after analog: still digital, no bring-up" '! grep -q ^bringup "$W/calls" && [ -e "$D/sdr-view-off" ]'
check "boot after analog: modo reset to digital" '[ "$(cat "$D/modo")" = digital ]'
setup; echo "home=/x" > "$D/bg.conf"; echo analog > "$D/modo"; echo 77 > "$W/fake_dji_glasses"
sed -e "s#^D=.*#D=$D#" -e "s#^T=.*#T=$W#" -e "s#^C=.*#C=$W/cache#" -e "s#/system/bin/sh #sh #g" \
    -e "s#/system/bin/dji_glasses#$W/bin/dji_glasses#" -e 's#kill \$(pidof dji_glasses)#true#' \
    -e 's#kill -9 \$(pidof dji_glasses)#true#' "$HERE/persist.sh" > "$W/persist.sh"
MODO_MAX_TICKS=2 sh "$W/persist.sh"
i=0; while [ $i -lt 100 ]; do grep -q "modo digital" "$D/autostart.log" 2>/dev/null && break; /bin/sleep 0.1; i=$((i+1)); done
check "boot: bg.conf removed (stock pictures in digital)" '[ ! -e "$D/bg.conf" ]'
/bin/sleep 3
setup; touch "$D/autostart-off"; echo analog > "$D/modo"
sed -e "s#^D=.*#D=$D#" -e "s#^T=.*#T=$W#" -e "s#^C=.*#C=$W/cache#" "$HERE/persist.sh" > "$W/persist.sh"
sh "$W/persist.sh"; /bin/sleep 2
check "autostart-off: nothing started" '! grep -qE "^(bringup|dji_glasses)" "$W/calls"'

/bin/sleep 3; rm -rf "$W"
[ $fail = 0 ] && echo "MODO: PASS" || { echo "MODO: FAIL"; exit 1; }
