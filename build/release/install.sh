#!/usr/bin/env bash
# Goggles 3 Analog installer. Run it on a Mac or Linux computer, with the goggles on and connected by USB.
#   ./install.sh [--lang en|pt]
# --lang: language of the goggles' menus (file odji/tg/config/lang). Without it: keep the language that is there,
# else take it from this computer's locale (pt_* or a Brazil region such as en_BR -> pt, else en).
# Only for DJI Goggles 3, firmware 01.00.1600 (build 38460). Writes only to /data/local/tmp and
# /cache/upgrade_test on the goggles. Nothing in /system, /vendor, the bootloader or the radio firmware.
set -euo pipefail
cd "$(dirname "$0")"

VERSION=$(cat VERSION 2>/dev/null || echo "?")
T=/data/local/tmp
D=$T/odji
C=/cache/upgrade_test
TMP=${TMPDIR:-/tmp}

say() { printf '\n== %s\n' "$*"; }
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }
usage() { sed -n '2,7p' install.sh | sed 's/^# \{0,1\}//'; }
# pt when this computer's locale is Portuguese, else en. macOS: the system locale; else LC_ALL / LC_MESSAGES / LANG.
host_lang() {
  local l=""
  command -v defaults >/dev/null 2>&1 && l=$(defaults read -g AppleLocale 2>/dev/null || true)
  [ -n "$l" ] || l=${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}
  case $l in pt|pt_*|pt-*|pt.*|*_BR|*_BR.*|*-BR) echo pt;; *) echo en;; esac
}
lmd5() { if command -v md5sum >/dev/null 2>&1; then md5sum "$1" | cut -d' ' -f1; else md5 -q "$1"; fi; }

GLANG=""
while [ $# -gt 0 ]; do
  case $1 in
    --lang) [ $# -ge 2 ] || die "--lang needs en or pt"; GLANG=$2; shift 2;;
    --lang=*) GLANG=${1#--lang=}; shift;;
    -h|--help) usage; exit 0;;
    *) die "unknown option: $1 (see ./install.sh --help)";;
  esac
done
case $GLANG in ""|en|pt) ;; *) die "--lang must be en or pt, not '$GLANG'";; esac

# adb that Install.command / install-easy.sh downloaded next to this script
[ -x platform-tools/adb ] && ! command -v adb >/dev/null 2>&1 && PATH="$PWD/platform-tools:$PATH"
command -v adb >/dev/null 2>&1 || die "adb not found. macOS: brew install android-platform-tools  Linux: install android-tools / adb"

# The goggles are the adb device whose ro.product.device is e3t_zv902 (another phone may be connected too).
find_goggles() {
  local s
  for s in $(adb devices 2>/dev/null | awk 'NR > 1 && $2 == "device" { print $1 }'); do
    if [ "$(adb -s "$s" shell getprop ro.product.device 2>/dev/null | tr -d '\r')" = "e3t_zv902" ]; then
      echo "$s"; return 0
    fi
  done
  return 1
}

say "Goggles 3 Analog $VERSION installer"

SER=$(find_goggles || true)
if [ -z "$SER" ]; then
  say "Turning on root ADB over USB (it lasts until the next power-off)"
  command -v python3 >/dev/null 2>&1 || die "python3 not found"
  VENV="$TMP/g3a-venv"
  [ -x "$VENV/bin/python" ] || python3 -m venv "$VENV"
  "$VENV/bin/pip" -q install pyusb libusb-package
  "$VENV/bin/python" -I tools/duml_adb_enable.py --enable --i-approve --out "$TMP/g3a_adb" \
    || die "could not turn on ADB. Are the goggles on, connected by USB, and showing the normal screen?"
  for _ in $(seq 1 30); do
    sleep 2
    SER=$(find_goggles || true)
    [ -n "$SER" ] && break
  done
  [ -n "$SER" ] || die "the goggles did not show up in adb. Unplug, plug again and run ./install.sh again."
fi
A() { adb -s "$SER" "$@"; }

BUILD=$(A shell getprop ro.build.version.incremental | tr -d '\r')
[ "$BUILD" = "38460" ] || die "firmware build $BUILD is not supported. This mod needs firmware 01.00.1600 (build 38460)."
A shell id | tr -d '\r' | grep -q 'uid=0' || die "adb is not root. Power the goggles off and on, then run ./install.sh again."
# SELinux blocks root ADB from our folders until the autostart has run once: set it to permissive in RAM
# (until the next power-off), with the same guard as persist.sh (only the exact value of this kernel).
A shell 'V=$(busybox devmem 0x17B6648 32); [ "$V" = "0x01000100" ] && busybox devmem 0x17B6649 8 0x00; true'
A shell getenforce 2>/dev/null | tr -d '\r' | grep -q Permissive || die "could not prepare the goggles (SELinux). Power them off and on, then try again."
echo "goggles: $SER, build $BUILD, root adb ok"

say "Copying files"
# The tinkerglass platform (tgd, loader, core parts, Analog FPV and the other mods) goes to $D/tg/vendor/<version>,
# the folder their installer writes on /vendor; here it stays in /data/local/tmp. The link "current" names the version
# the next session runs. A running session keeps its own folder: the new one is used after the next power-on.
# Everything goes to a staging folder first and is checked (sha256), then renamed into place.
DIR=$(cat tg/dir)
STAGE=$T/g3a-stage
V=$D/tg/vendor
A shell "rm -rf $STAGE; mkdir -p $STAGE $V $D/tg/data/analog $C"
A push "tg/$DIR" "$STAGE/" >/dev/null
A push tg/files persist.sh "$STAGE/" >/dev/null
# every file: its sha256, then its mode
A shell "cd $STAGE/$DIR && while read -r mode sum path; do \
    [ \"\$(sha256sum \"\$path\" | cut -d' ' -f1)\" = \"\$sum\" ] || { echo \"BAD \$path\"; exit 1; }; \
    chmod \"\$mode\" \"\$path\"; done < $STAGE/files; echo ALLOK" | tr -d '\r' | grep -q ALLOK \
  || die "copy check failed (tinkerglass files)"
[ "$(lmd5 persist.sh)" = "$(A shell md5sum $STAGE/persist.sh | tr -d '\r' | cut -d' ' -f1)" ] || die "copy check failed for persist.sh"
# Into place: the version folder (the same id is the same content: keep the one there), the link, persist.sh.
# Old version folders: the one that ran last stays (a running session may still use it), older ones go.
# Old files that must not stay: a receiver version pin, a paused autostart, the loader's crash guard, the
# black-background setting of v0.4, the engine files of the v0.5 test builds.
A shell "set -e; [ -d $V/$DIR ] || mv $STAGE/$DIR $V/$DIR; \
  PREV=\$(readlink $V/current 2>/dev/null || true); \
  cp -f $STAGE/files $V/$DIR/.files; ln -sfn $DIR $V/current; \
  for d in $V/v*; do n=\${d##*/}; [ \"\$n\" = $DIR ] || [ \"\$n\" = \"\$PREV\" ] || rm -rf \"\$d\"; done; \
  cp -f $STAGE/persist.sh $C/persist.sh.new; mv -f $C/persist.sh.new $C/persist.sh; chmod 755 $C/persist.sh; \
  rm -rf $STAGE $D/tg/bin $D/tg/config/analog.conf; \
  rm -f $D/versao $D/autostart-off $D/DISABLED $D/state $D/bg.conf; sync"

say "Checking the files in place"
OUT=$(A shell "cd $V/current && while read -r mode sum path; do \
    [ \"\$(sha256sum \"\$path\" | cut -d' ' -f1)\" = \"\$sum\" ] || { echo \"BAD \$path\"; exit 1; }; \
    done < .files && echo ALLOK" | tr -d '\r')
echo "$OUT" | grep -q ALLOK || die "files in place: $OUT"
[ "$(A shell readlink $V/current | tr -d '\r')" = "$DIR" ] || die "the link to the new version is wrong"
[ "$(lmd5 persist.sh)" = "$(A shell md5sum $C/persist.sh | tr -d '\r' | cut -d' ' -f1)" ] || die "copy check failed for $C/persist.sh"
echo "all files ok ($DIR)"

say "Language"
# The menus read odji/tg/config/lang (en or pt). --lang wins; else a valid file stays; else this computer's locale.
CFG=$D/tg/config
if [ -n "$GLANG" ]; then
  L=$GLANG; WHY="--lang"
else
  L=$(A shell "cat $CFG/lang 2>/dev/null; true" | tr -d '\r\n\t ')
  case $L in en|pt) WHY="kept";; *) L=$(host_lang); WHY="from this computer";; esac
fi
[ "$WHY" = kept ] || A shell "mkdir -p $CFG && printf %s $L > $CFG/lang.new && mv -f $CFG/lang.new $CFG/lang && sync"
[ "$(A shell cat $CFG/lang | tr -d '\r\n\t ')" = "$L" ] || die "could not write the language file $CFG/lang"
echo "language: $L ($WHY)"

say "Turning on the autostart"
A shell 'C=/cache/upgrade_test; CMD="/system/bin/sh $C/persist.sh # upgrade_test"; printf "%s" "$CMD" > $C/UP_INFO_BLK_UP_TEST_SAVED_CMD; printf "upgrade_tag:client_saved_cmd_size\nvalue:0x%x\n" ${#CMD} > $C/upgrade_info; sync'
SAVED=$(A shell cat "$C/UP_INFO_BLK_UP_TEST_SAVED_CMD" | tr -d '\r')
[ "$SAVED" = "/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test" ] || die "the autostart command was not saved"
echo "autostart ok"

cat <<EOF

Done. Goggles 3 Analog $VERSION is installed.

Now power the goggles OFF and ON. They start in digital, as always. After about a minute the mods are on.
Analog: open Select Aircraft and pick ANALOG (the last row). The first time, it searches the band and lists
the active channels: pick yours. Push the joystick up over the analog picture for the quick bar (band, channel,
signal). To go back to digital, pick your O4 aircraft in Select Aircraft. Analog is refused while an O4 aircraft
is armed.
Settings: More > tinkerglass.

To remove it later: ./uninstall.sh
EOF
