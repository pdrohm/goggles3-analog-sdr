#!/usr/bin/env bash
# Runs install.sh and uninstall.sh from the release folder against a fake adb whose device is a folder on this
# computer (every /data, /cache, /proc path is moved under it). Offline: no goggles needed.
#   build/release/test_install.sh dist/goggles3-analog-v0.5.0
set -uo pipefail
REL=$(cd "${1:?usage: test_install.sh <release folder>}" && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
F=$W/dev; BIN=$W/bin; mkdir -p "$F/data/local/tmp" "$F/cache/upgrade_test" "$F/proc/sys/kernel/random" "$BIN"
echo 1111-boot > "$F/proc/sys/kernel/random/boot_id"
fails=0
check() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fails=$((fails+1)); fi; }

# tools the goggles have and macOS names differently
cat > "$BIN/sha256sum" <<'EOF'
#!/bin/sh
shasum -a 256 "$@"
EOF
cat > "$BIN/md5sum" <<'EOF'
#!/bin/sh
for f; do echo "$(md5 -q "$f")  $f"; done
EOF
cat > "$BIN/getprop" <<'EOF'
#!/bin/sh
case $1 in ro.product.device) echo e3t_zv902;; ro.build.version.incremental) echo 38460;; esac
EOF
# the macOS locale: $FAKE_LOCALE, or "not set" when it is empty
cat > "$BIN/defaults" <<'EOF'
#!/bin/sh
[ -n "${FAKE_LOCALE:-}" ] || exit 1
echo "$FAKE_LOCALE"
EOF
printf '#!/bin/sh\necho 0x01000100\n' > "$BIN/busybox"
printf '#!/bin/sh\necho Permissive\n' > "$BIN/getenforce"
chmod 755 "$BIN"/*

# adb: devices, push, shell; device paths are rewritten into $F
cat > "$BIN/adb" <<EOF
#!/bin/bash
F=$F; BIN=$BIN
EOF
cat >> "$BIN/adb" <<'EOF'
map() { sed -E "s#(^|[^A-Za-z0-9_./-])/(data|cache|proc)/#\1$F/\2/#g"; }
[ "$1" = -s ] && shift 2
case $1 in
  devices) printf 'List of devices attached\n'; [ -e "$F/../adb_off" ] || printf 'FAKE\tdevice\n';;
  push) shift; dst=$(printf %s "${@: -1}" | map); set -- "${@:1:$#-1}"; cp -R "$@" "$dst";;
  shell) shift; cmd=$(printf %s "$*" | map)
    [ "$cmd" = id ] && { echo "uid=0(root)"; exit 0; }
    PATH=$BIN:$PATH sh -c "$cmd" | sed "s#$F##g"; exit ${PIPESTATUS[0]};;
esac
EOF
chmod 755 "$BIN/adb"
export PATH=$BIN:$PATH
D=$F/data/local/tmp/odji; V=$D/tg/vendor; C=$F/cache/upgrade_test
DIR=$(cat "$REL/tg/dir")

export FAKE_LOCALE=pt_BR
# 1) a v0.4 install was there: its files stay (fallback), its pins go
mkdir -p "$D/ui/mods" "$D/tg/bin" && touch "$D/ui/libodji_loader.so" "$D/bg.conf" "$D/tg/bin/analog_view"
out=$(cd "$REL" && ./install.sh 2>&1); rc=$?
check "install: exit 0" '[ $rc = 0 ] || { echo "$out" | tail -5; false; }'
check "install: current -> $DIR" '[ "$(readlink "$V/current")" = "$DIR" ]'
check "install: tgd is executable" '[ -x "$V/current/bin/tgd" ]'
check "install: index in place" 'head -1 "$V/current/index" | grep -q "^tinkerglass-index 1"'
check "install: every file matches" '(cd "$V/current" && while read -r m s p; do [ "$(shasum -a 256 "$p" | cut -d" " -f1)" = "$s" ] || exit 1; done < .files)'
check "install: persist.sh armed" 'grep -q "persist.sh # upgrade_test" "$C/UP_INFO_BLK_UP_TEST_SAVED_CMD" && [ -x "$C/persist.sh" ]'
check "install: v0.4 pins removed" '[ ! -e "$D/bg.conf" ] && [ ! -e "$D/tg/bin" ]'
check "install: v0.4 UI kept" '[ -e "$D/ui/libodji_loader.so" ]'
check "install: no staging left" '[ ! -e "$F/data/local/tmp/g3a-stage" ]'
check "install: nothing outside data and cache" '[ -z "$(cd "$F" && find . -type f ! -path "./data/*" ! -path "./cache/*" ! -path "./proc/*")" ]'

# 2) install again (same version): the folder stays, a broken file is caught
out=$(cd "$REL" && ./install.sh 2>&1); rc=$?
check "reinstall: exit 0" '[ $rc = 0 ]'
mkdir -p "$V/v0.0.1-old" "$V/v0.0.2-prev"; ln -sfn v0.0.2-prev "$V/current"
out=$(cd "$REL" && ./install.sh 2>&1); rc=$?
check "update: old version removed, the one that ran last kept" '[ ! -e "$V/v0.0.1-old" ] && [ -d "$V/v0.0.2-prev" ] && [ "$(readlink "$V/current")" = "$DIR" ]'
echo x >> "$V/$DIR/lib/loader.so"
out=$(cd "$REL" && ./install.sh 2>&1); rc=$?
check "broken file in place: install fails" '[ $rc != 0 ] && echo "$out" | grep -q "files in place"'
rm -rf "$V/$DIR"; out=$(cd "$REL" && ./install.sh 2>&1); rc=$?
check "install after a broken folder was removed" '[ $rc = 0 ] || { echo "$out" | tail -6; false; }'

# 3) language file odji/tg/config/lang
LF=$D/tg/config/lang
check "lang: first install takes the Mac locale (pt_BR -> pt)" '[ "$(cat "$LF")" = pt ]'
export FAKE_LOCALE=en_US
out=$(cd "$REL" && ./install.sh 2>&1); rc=$?
check "lang: no --lang keeps the file there (pt, locale en_US)" '[ $rc = 0 ] && [ "$(cat "$LF")" = pt ] && echo "$out" | grep -q "language: pt (kept)"'
out=$(cd "$REL" && ./install.sh --lang en 2>&1); rc=$?
check "lang: --lang en" '[ $rc = 0 ] && [ "$(cat "$LF")" = en ]'
out=$(cd "$REL" && ./install.sh --lang=pt 2>&1); rc=$?
check "lang: --lang=pt" '[ $rc = 0 ] && [ "$(cat "$LF")" = pt ]'
out=$(cd "$REL" && ./install.sh --lang fr 2>&1); rc=$?
check "lang: --lang fr refused, file unchanged" '[ $rc != 0 ] && [ "$(cat "$LF")" = pt ]'
out=$(cd "$REL" && ./install.sh --lang 2>&1); rc=$?
check "lang: --lang without a value refused" '[ $rc != 0 ]'
rm -f "$LF"; out=$(cd "$REL" && FAKE_LOCALE='' LC_ALL='' LC_MESSAGES='' LANG=pt_PT.UTF-8 ./install.sh 2>&1); rc=$?
check "lang: no Mac locale, LANG=pt_PT.UTF-8 -> pt" '[ $rc = 0 ] && [ "$(cat "$LF")" = pt ]'
rm -f "$LF"; out=$(cd "$REL" && FAKE_LOCALE='' LC_ALL='' LC_MESSAGES='' LANG=C ./install.sh 2>&1); rc=$?
check "lang: no Mac locale, LANG=C -> en" '[ $rc = 0 ] && [ "$(cat "$LF")" = en ]'
rm -f "$LF"; out=$(cd "$REL" && FAKE_LOCALE=en_BR ./install.sh 2>&1); rc=$?
check "lang: Mac locale en_BR (Brazil region) -> pt" '[ $rc = 0 ] && [ "$(cat "$LF")" = pt ]'
printf 'xx' > "$LF"; out=$(cd "$REL" && FAKE_LOCALE=pt_BR ./install.sh 2>&1); rc=$?
check "lang: a bad file is replaced from the locale" '[ $rc = 0 ] && [ "$(cat "$LF")" = pt ]'
check "lang: the file holds only the code (no newline)" '[ "$(wc -c < "$LF" | tr -d " ")" = 2 ]'

# 4) easy installer, on a copy of the release: adb is off and the DJI USB device is there -> ADB on -> install.sh
if [ -x "$REL/install-easy.sh" ] && [ "$(uname -s)" = Darwin ]; then
  E=$W/rel; cp -R "$REL" "$E"
  printf '#!/bin/sh\necho %s\n' "'    \"idVendor\" = 11427'" > "$BIN/ioreg"
  printf '#!/bin/sh\necho "uv $*" >> %s/enable_calls; rm -f %s/adb_off\n' "$W" "$W" > "$BIN/uv"
  chmod 755 "$BIN/ioreg" "$BIN/uv"
  touch "$W/adb_off"; rm -f "$LF"
  out=$(cd "$E" && FAKE_LOCALE=pt_BR ./install-easy.sh --lang en 2>&1); rc=$?
  check "easy: exit 0" '[ $rc = 0 ] || { echo "$out" | tail -8; false; }'
  check "easy: ADB turned on with uv" 'grep -q "^uv run --no-project --with pyusb --with libusb-package python -I $E/tools/duml_adb_enable.py --enable --i-approve --out " "$W/enable_calls"'
  check "easy: --lang goes to install.sh" '[ "$(cat "$LF")" = en ]'
  check "easy: English messages with --lang en" 'echo "$out" | grep -q "^DONE. Now power the goggles OFF and ON"'
  out=$(cd "$E" && FAKE_LOCALE=pt_BR ./install-easy.sh 2>&1); rc=$?
  check "easy: adb already on -> no enable; Portuguese messages" '[ $rc = 0 ] && [ "$(wc -l < "$W/enable_calls" | tr -d " ")" = 1 ] && echo "$out" | grep -q "^PRONTO. Agora desligue e ligue"'
  # no uv: a local venv (a fake python3 makes it)
  rm -f "$BIN/uv"; mkdir -p "$W/py" "$W/home"
  {
    echo '#!/bin/sh'
    echo 'case "$1" in -c) exit 0;; -m) d=$3; mkdir -p "$d/bin"'
    echo '  printf "#!/bin/sh\nexit 0\n" > "$d/bin/pip"'
    printf '  printf "#!/bin/sh\\n[ \\"\\$1\\" = -c ] \\&\\& exit 0\\necho \\"venv \\$*\\" >> %s/enable_calls; rm -f %s/adb_off\\n" > "$d/bin/python"\n' "$W" "$W"
    echo '  chmod 755 "$d/bin/pip" "$d/bin/python";; esac'
  } > "$W/py/python3"
  chmod 755 "$W/py/python3"
  touch "$W/adb_off"
  out=$(cd "$E" && PATH="$BIN:$W/py:/usr/bin:/bin:/usr/sbin" HOME=$W/home FAKE_LOCALE=en_US ./install-easy.sh 2>&1); rc=$?
  check "easy: no uv -> local venv" '[ $rc = 0 ] && grep -q "^venv -I $E/tools/duml_adb_enable.py --enable --i-approve" "$W/enable_calls" && [ -x "$E/python-venv/bin/python" ] || { echo "$out" | tail -8; false; }'
  # the DJI USB device never shows up: a clear stop (a fake sleep cuts the 2-minute wait)
  printf '#!/bin/sh\nexit 1\n' > "$BIN/ioreg"; printf '#!/bin/sh\n:\n' > "$BIN/sleep"; chmod 755 "$BIN/ioreg" "$BIN/sleep"
  touch "$W/adb_off"
  out=$(cd "$E" && FAKE_LOCALE=en_US ./install-easy.sh 2>&1); rc=$?
  check "easy: no goggles on USB -> clear stop" '[ $rc != 0 ] && echo "$out" | grep -q "STOPPED: no goggles on USB"'
  rm -f "$BIN/sleep" "$BIN/ioreg" "$W/adb_off"
else
  echo "skip: easy installer tests (no install-easy.sh, or not macOS)"
fi

# 5) uninstall: the radio is ours in this boot -> analog_view stock; everything goes
cp "$F/proc/sys/kernel/random/boot_id" "$D/tg/data/analog/radio"
cat > "$V/current/bin/tgd" <<EOF
#!/bin/sh
echo "tgd \$*" >> $W/calls
EOF
cat > "$V/current/mods/analog/bin/analog_view" <<EOF
#!/bin/sh
echo "analog_view \$*" >> $W/calls
EOF
out=$(cd "$REL" && ./uninstall.sh 2>&1); rc=$?
check "uninstall: exit 0" '[ $rc = 0 ] || { echo "$out" | tail -8; false; }'
check "uninstall: tgd stop, then analog_view stock" '[ "$(cat "$W/calls" 2>/dev/null)" = "$(printf "tgd stop\nanalog_view stock")" ] || { cat "$W/calls"; false; }'
check "uninstall: all removed" '[ ! -e "$D" ] && [ ! -e "$C/persist.sh" ] && [ ! -s "$C/upgrade_info" ]'

[ $fails = 0 ] && echo "INSTALL: PASS" || { echo "INSTALL: $fails FAILED"; exit 1; }
