#!/usr/bin/env bash
# Goggles 3 Analog uninstaller. Removes every file the installer put on the goggles.
#   ./uninstall.sh
# A DJI firmware update or a factory reset also removes everything.
set -euo pipefail
cd "$(dirname "$0")"

T=/data/local/tmp
C=/cache/upgrade_test
TMP=${TMPDIR:-/tmp}

say() { printf '\n== %s\n' "$*"; }
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

# adb that Install.command / install-easy.sh downloaded next to this script
[ -x platform-tools/adb ] && ! command -v adb >/dev/null 2>&1 && PATH="$PWD/platform-tools:$PATH"
command -v adb >/dev/null 2>&1 || die "adb not found. macOS: brew install android-platform-tools"

find_goggles() {
  local s
  for s in $(adb devices 2>/dev/null | awk 'NR > 1 && $2 == "device" { print $1 }'); do
    if [ "$(adb -s "$s" shell getprop ro.product.device 2>/dev/null | tr -d '\r')" = "e3t_zv902" ]; then
      echo "$s"; return 0
    fi
  done
  return 1
}

SER=$(find_goggles || true)
if [ -z "$SER" ]; then
  say "Turning on root ADB over USB (it lasts until the next power-off)"
  command -v python3 >/dev/null 2>&1 || die "python3 not found"
  VENV="$TMP/g3a-venv"
  [ -x "$VENV/bin/python" ] || python3 -m venv "$VENV"
  "$VENV/bin/pip" -q install pyusb libusb-package
  "$VENV/bin/python" -I tools/duml_adb_enable.py --enable --i-approve --out "$TMP/g3a_adb" \
    || die "could not turn on ADB. Are the goggles on and connected by USB?"
  for _ in $(seq 1 30); do sleep 2; SER=$(find_goggles || true); [ -n "$SER" ] && break; done
  [ -n "$SER" ] || die "the goggles did not show up in adb"
fi
A() { adb -s "$SER" "$@"; }
A shell id | tr -d '\r' | grep -q 'uid=0' || die "adb is not root. Power the goggles off and on, then try again."
# SELinux blocks root ADB from our folders until the autostart has run once: set it to permissive in RAM
# (until the next power-off), with the same guard as persist.sh (only the exact value of this kernel).
A shell 'V=$(busybox devmem 0x17B6648 32); [ "$V" = "0x01000100" ] && busybox devmem 0x17B6649 8 0x00; true'
A shell getenforce 2>/dev/null | tr -d '\r' | grep -q Permissive || die "could not prepare the goggles (SELinux). Power them off and on, then try again."

say "Stopping the mods and giving the radio back to DJI"
# v0.5: tgd stop ends the session (the analog service gives the radio and the 2.4 GHz link back when it stops) and
# the stock UI comes back. If analog still owns the radio in this boot, analog_view stock loads DJI's radio firmware.
# v0.4: the old menu's service is stopped the same way.
A shell "D=$T/odji; V=\$D/tg/vendor/current; \
  [ -x \$V/bin/tgd ] && \$V/bin/tgd stop >/dev/null 2>&1; \
  P=\$(cat \$D/analog-service.pid 2>/dev/null); [ -n \"\$P\" ] && kill \$P 2>/dev/null && sleep 3; \
  B=\$(cat /proc/sys/kernel/random/boot_id); \
  for r in \$D/tg/data/analog/radio \$D/radio; do \
    if [ \"\$(cat \$r 2>/dev/null)\" = \"\$B\" ]; then \
      for e in \$V/mods/analog/bin/analog_view \$D/tg/bin/analog_view; do [ -x \$e ] && { \$e stock >/dev/null 2>&1; break; }; done; \
    fi; done; true"

say "Removing Goggles 3 Analog"
A shell "rm -f $C/persist.sh $C/UP_INFO_BLK_UP_TEST_SAVED_CMD; : > $C/upgrade_info; \
  rm -rf $T/odji; rm -f $T/s2_sdr_fpvd $T/s2_sdr_fpvd.v01 $T/s2_sdr_fpvd.v02 $T/s2_sdr_fpvd.v03 \
  $T/s2_usb3_ctl $T/die_probe $T/s2_ap_hook.bin; sync"
LEFT=$(A shell "ls $C/persist.sh $T/odji $T/s2_sdr_fpvd 2>/dev/null; true" | tr -d '\r')
[ -z "$LEFT" ] || die "some files are still there: $LEFT"

cat <<EOF

Done. The files are removed.
Power the goggles OFF and ON: the goggles start stock, with no mods.
EOF
