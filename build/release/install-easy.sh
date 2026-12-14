#!/usr/bin/env bash
# Goggles 3 Analog: easy installer for macOS and Linux (Install.command runs this on a double-click).
#   ./install-easy.sh [--lang auto|en|pt]
# It finds adb (or downloads Google's platform-tools into ./platform-tools), turns on root ADB over USB when
# needed (tools/duml_adb_enable.py, through uv or a local Python venv), waits for the goggles, then runs
# ./install.sh with the same options. Nothing else is installed on this computer.
set -uo pipefail
cd "$(dirname "$0")" || exit 1
HERE=$PWD
TMP=${TMPDIR:-/tmp}
LOG="$TMP/g3a-easy.log"
: > "$LOG"

host_lang() {
  local l=""
  command -v defaults >/dev/null 2>&1 && l=$(defaults read -g AppleLocale 2>/dev/null || true)
  [ -n "$l" ] || l=${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}
  case $l in pt|pt_*|pt-*|pt.*|*_BR|*_BR.*|*-BR) echo pt;; *) echo en;; esac
}
# messages: the language of --lang if given, else of this computer
ML=$(host_lang)
prev=""
for a in "$@"; do
  case $prev in --lang) ML=$a;; esac
  case $a in --lang=*) ML=${a#--lang=};; esac
  prev=$a
done
case $ML in pt|en) ;; *) ML=$(host_lang);; esac

t() { if [ "$ML" = pt ]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi; }
step() { printf '\n>> %s\n' "$(t "$1" "$2")"; }
fail() { printf '\n%s\n' "$(t "STOPPED: $1" "PAROU: $2")" >&2; exit 1; }

OS=$(uname -s)

# ---------- 1. adb ----------
ADB=""
find_adb() {
  if command -v adb >/dev/null 2>&1; then ADB=$(command -v adb)
  elif [ -x "$HERE/platform-tools/adb" ]; then ADB="$HERE/platform-tools/adb"
  else return 1; fi
}
download_adb() {
  local os url w
  case $OS in
    Darwin) os=darwin;;
    Linux)
      case $(uname -m) in x86_64|amd64) os=linux;;
        *) fail "Google's adb is only for x86_64 Linux. Install adb from your system (for example: sudo apt install adb) and run this again." \
                "o adb do Google é só para Linux x86_64. Instale o adb do seu sistema (por exemplo: sudo apt install adb) e rode de novo.";;
      esac;;
    *) fail "this system ($OS) is not supported. Use a Mac or Linux." "este sistema ($OS) não é suportado. Use Mac ou Linux.";;
  esac
  url="https://dl.google.com/android/repository/platform-tools-latest-$os.zip"
  step "Downloading adb from Google (Android platform-tools, about 15 MB)" "Baixando o adb do Google (Android platform-tools, uns 15 MB)"
  echo "$url"
  w=$(mktemp -d "$TMP/g3a-pt.XXXXXX") || fail "no temp folder" "sem pasta temporária"
  if command -v curl >/dev/null 2>&1; then curl -fL --retry 2 -o "$w/pt.zip" "$url"
  elif command -v wget >/dev/null 2>&1; then wget -O "$w/pt.zip" "$url"
  else false; fi || { rm -rf "$w"; fail "could not download adb. Check the internet." "não deu para baixar o adb. Confira a internet."; }
  mkdir "$w/x"
  if command -v unzip >/dev/null 2>&1; then unzip -q "$w/pt.zip" -d "$w/x"
  elif command -v python3 >/dev/null 2>&1; then python3 -I -m zipfile -e "$w/pt.zip" "$w/x" && chmod 755 "$w/x/platform-tools/adb"
  else false; fi || { rm -rf "$w"; fail "could not unzip adb (install unzip)." "não deu para descompactar o adb (instale o unzip)."; }
  [ -x "$w/x/platform-tools/adb" ] || { rm -rf "$w"; fail "the adb download has no adb inside." "o download do adb veio sem o adb."; }
  rm -rf "$HERE/platform-tools" && mv "$w/x/platform-tools" "$HERE/platform-tools"
  rm -rf "$w"
  ADB="$HERE/platform-tools/adb"
}
find_adb || download_adb
"$ADB" version >/dev/null 2>&1 || fail "adb does not run: $ADB" "o adb não roda: $ADB"
PATH="$(dirname "$ADB"):$PATH"; export PATH
"$ADB" start-server >/dev/null 2>&1

# ---------- 2. goggles ----------
# The goggles are the adb device with ro.product.device = e3t_zv902 (another phone may be connected too).
find_goggles() {
  local s
  for s in $("$ADB" devices 2>/dev/null | awk 'NR > 1 && $2 == "device" { print $1 }'); do
    if [ "$("$ADB" -s "$s" shell getprop ro.product.device 2>/dev/null | tr -d '\r')" = "e3t_zv902" ]; then
      echo "$s"; return 0
    fi
  done
  return 1
}
# A DJI USB device (vendor 2ca3) on this computer?
dji_usb() {
  case $OS in
    Darwin) ioreg -p IOUSB -l -w0 2>/dev/null | grep -q '"idVendor" = 11427';;
    Linux) grep -qsx 2ca3 /sys/bus/usb/devices/*/idVendor;;
    *) return 0;;
  esac
}
# Linux: a normal user can use the USB device only with a udev rule. Offer to add it (asks first, needs sudo).
linux_usb_access() {
  [ "$OS" = Linux ] || return 0
  local f bus dev ok=1
  for f in /sys/bus/usb/devices/*/idVendor; do
    [ "$(cat "$f" 2>/dev/null)" = 2ca3 ] || continue
    bus=$(cat "${f%/idVendor}/busnum"); dev=$(cat "${f%/idVendor}/devnum")
    [ -w "$(printf '/dev/bus/usb/%03d/%03d' "$bus" "$dev")" ] || ok=0
  done
  [ $ok = 1 ] && return 0
  local rule='SUBSYSTEM=="usb", ATTR{idVendor}=="2ca3", MODE="0666"'
  t "This user cannot open the goggles' USB. Linux needs this rule (one time):" \
    "Este usuário não consegue abrir o USB do óculos. O Linux precisa desta regra (uma vez só):"
  echo "  /etc/udev/rules.d/51-dji-goggles.rules:  $rule"
  if [ -t 0 ]; then
    printf '%s ' "$(t "Add it now with sudo? [y/N]" "Adicionar agora com sudo? [s/N]")"
    read -r ans
    case $ans in y|Y|s|S|yes|sim)
      if ! { echo "$rule" | sudo tee /etc/udev/rules.d/51-dji-goggles.rules >/dev/null \
             && sudo udevadm control --reload-rules && sudo udevadm trigger; }; then
        fail "could not add the rule." "não deu para adicionar a regra."
      fi
      t "Rule added. Unplug the goggles, plug them again, then run this again." \
        "Regra adicionada. Desconecte o óculos, conecte de novo e rode de novo."
      exit 1;;
    esac
  fi
  fail "add the rule above, unplug and plug the goggles, then run this again." \
       "adicione a regra acima, desconecte e conecte o óculos, e rode de novo."
}

# Root ADB through DJI's DUML protocol, with uv (no install) or a local venv.
enable_adb() {
  local script="$HERE/tools/duml_adb_enable.py" out="$TMP/g3a_adb" py=""
  [ -f "$script" ] || fail "tools/duml_adb_enable.py is missing. Unzip the whole release again." \
                          "falta tools/duml_adb_enable.py. Descompacte a pasta inteira de novo."
  local uvb=""
  for c in "$(command -v uv 2>/dev/null)" "$HOME/.local/bin/uv" "$HOME/.cargo/bin/uv"; do
    [ -n "$c" ] && [ -x "$c" ] && { uvb=$c; break; }
  done
  if [ -z "$uvb" ]; then
    if command -v python3 >/dev/null 2>&1 && python3 -c 'import sys' >/dev/null 2>&1; then
      py="$HERE/python-venv/bin/python"
      if ! "$py" -c 'import usb.core, libusb_package' >/dev/null 2>&1; then
        step "Preparing Python (one time)" "Preparando o Python (uma vez só)"
        { python3 -m venv "$HERE/python-venv" && "$HERE/python-venv/bin/pip" -q install pyusb libusb-package; } >>"$LOG" 2>&1 \
          || fail "could not prepare Python (venv + pip install pyusb libusb-package). Linux: sudo apt install python3-venv. Details: $LOG" \
                  "não deu para preparar o Python (venv + pip install pyusb libusb-package). Linux: sudo apt install python3-venv. Detalhes: $LOG"
      fi
    else
      fail "this needs Python 3 or uv, and neither is here. Install one, then run this again:
  uv:     https://docs.astral.sh/uv/getting-started/installation/
  Python: https://www.python.org/downloads/" \
           "precisa do Python 3 ou do uv, e não tem nenhum dos dois. Instale um e rode de novo:
  uv:     https://docs.astral.sh/uv/getting-started/installation/
  Python: https://www.python.org/downloads/"
    fi
  fi
  for _ in 1 2; do
    if [ -n "$uvb" ]; then
      "$uvb" run --no-project --with pyusb --with libusb-package python -I "$script" --enable --i-approve --out "$out" >>"$LOG" 2>&1
    else
      "$py" -I "$script" --enable --i-approve --out "$out" >>"$LOG" 2>&1
    fi && return 0
    sleep 5
  done
  return 1
}

step "Looking for the goggles" "Procurando o óculos"
SER=$(find_goggles || true)
if [ -z "$SER" ]; then
  if ! dji_usb; then
    t "Turn the goggles on and connect them by USB-C. Waiting (up to 2 minutes)..." \
      "Ligue o óculos e conecte pelo USB-C. Esperando (até 2 minutos)..."
    for _ in $(seq 1 60); do dji_usb && break; sleep 2; done
    dji_usb || fail "no goggles on USB. Use a data cable (not a charge-only cable) and wait for the normal screen." \
                    "o óculos não apareceu no USB. Use um cabo de dados (não só de carga) e espere a tela normal."
    t "Found. Waiting 30 seconds for the USB to settle..." "Achei. Esperando 30 segundos o USB estabilizar..."
    sleep 30
  fi
  SER=$(find_goggles || true)
fi
if [ -z "$SER" ]; then
  linux_usb_access
  step "Turning on ADB (it lasts until the goggles power off)" "Ligando o ADB (dura até desligar o óculos)"
  enable_adb || fail "could not turn on ADB. Close DJI Assistant if it is open, unplug and plug the goggles, wait for the normal screen and try again. Details: $LOG" \
                     "não deu para ligar o ADB. Feche o DJI Assistant se estiver aberto, desconecte e conecte o óculos, espere a tela normal e tente de novo. Detalhes: $LOG"
  t "Waiting for the goggles to come back..." "Esperando o óculos voltar..."
  for _ in $(seq 1 45); do
    SER=$(find_goggles || true); [ -n "$SER" ] && break; sleep 2
  done
  [ -n "$SER" ] || fail "the goggles did not show up in adb. Unplug, plug again and try again." \
                        "o óculos não apareceu no adb. Desconecte, conecte de novo e tente de novo."
fi
t "Goggles found." "Óculos encontrado."

# ---------- 3. install ----------
step "Installing" "Instalando"
if ! ./install.sh "$@"; then
  fail "the install did not finish. Read the ERROR line above." \
       "a instalação não terminou. Leia a linha ERROR acima."
fi

printf '\n%s\n' "$(t "DONE. Now power the goggles OFF and ON.
After about a minute: Select Aircraft > ANALOG (the last row).
To remove it: ./uninstall.sh" \
"PRONTO. Agora desligue e ligue o óculos.
Depois de cerca de um minuto: Select Aircraft > ANALOG (a última linha).
Para remover: ./uninstall.sh")"
