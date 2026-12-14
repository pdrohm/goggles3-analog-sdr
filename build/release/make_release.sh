#!/usr/bin/env bash
# Build the release zip from the files in build/. Offline: nothing here touches the goggles.
#   build/release/make_release.sh 0.4.0      -> dist/goggles3-analog-v0.4.0.zip
set -euo pipefail
V=${1:?usage: make_release.sh <version, e.g. 0.4.0>}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
NAME=goggles3-analog-v$V
OUT=dist/$NAME
rm -rf "$OUT" "dist/$NAME.zip"
mkdir -p "$OUT/tools"

# v0.5: the tinkerglass platform (AGPL-3.0-or-later; build/tinkerglass: upstream commit + our patches) with Analog FPV,
# Aircraft List, Background, OSD Fonts and Sounds. It replaces our v0.4 receiver and menu.
sh build/tinkerglass/build.sh >/dev/null
mkdir -p "$OUT/tg"
cp -R build/tinkerglass/out/stage/. "$OUT/tg/"
cp build/autostart/persist.sh build/release/install.sh build/release/install-easy.sh build/release/Install.command \
   build/release/uninstall.sh LICENSE THIRD-PARTY.md "$OUT/"
mkdir -p "$OUT/source"
cp build/tinkerglass/UPSTREAM build/tinkerglass/MODS build/tinkerglass/build.sh build/tinkerglass/stage.mts "$OUT/source/"
cp -R build/tinkerglass/patches "$OUT/source/"
cp goggles3-backup/scripts/duml_adb_enable.py "$OUT/tools/"
chmod 755 "$OUT/install.sh" "$OUT/install-easy.sh" "$OUT/Install.command" "$OUT/uninstall.sh"
echo "$V" > "$OUT/VERSION"

cat > "$OUT/README.txt" <<EOF
Goggles 3 Analog v$V
Analog 5.8 GHz FPV receiver inside the DJI Goggles 3. Only firmware 01.00.1600 (build 38460).
Built on tinkerglass (github.com/tinkerglass-org/tinkerglass, AGPL-3.0-or-later): source in source/.

INSTALL, THE EASY WAY (Mac or Linux)
  1. Turn the goggles on. Connect them to the computer with a USB-C data cable. Wait for the normal screen.
  2. Mac: double-click Install.command.
     The first time macOS may say it cannot check the developer: open System Settings > Privacy & Security,
     click "Open Anyway", then double-click Install.command again.
     Linux: open a terminal in this folder and run   ./install-easy.sh
  3. Wait for "DONE". Then power the goggles off and on.
     Select Aircraft has an ANALOG row: pick it. Joystick up over the picture: band, channel and signal.
     Pick your O4 aircraft to go back to digital.
  It finds adb, or downloads it from Google into platform-tools/ here. It turns on root ADB over USB when needed
  (needs uv or Python 3: https://docs.astral.sh/uv/ or https://www.python.org/downloads/). Then it runs install.sh.
  Menus language: follows the goggles (Portuguese, else English). To fix one:   ./install-easy.sh --lang pt   (or en, auto)
  Linux: the first time it may ask to add a USB rule for the goggles (with sudo).

INSTALL BY HAND: with adb and Python 3 installed, run   ./install.sh   (options: --lang auto|en|pt)
REMOVE:   ./uninstall.sh   (a DJI update or a factory reset also removes everything)

WINDOWS: not supported yet. Turning on ADB needs the libusb/WinUSB driver on the goggles' USB interface 4
(installed by hand with Zadig) and install.sh needs a bash shell; this is not tested. Use a Mac or Linux computer.

INSTALAR, DO JEITO FÁCIL (Mac ou Linux)
  1. Ligue o óculos. Conecte no computador com um cabo USB-C de dados. Espere a tela normal.
  2. Mac: clique duas vezes em Install.command.
     Na primeira vez o macOS pode dizer que não consegue verificar o desenvolvedor: abra Ajustes do Sistema >
     Privacidade e Segurança, clique em "Abrir Mesmo Assim" e clique duas vezes em Install.command de novo.
     Linux: abra um terminal nesta pasta e rode   ./install-easy.sh
  3. Espere o "PRONTO". Depois desligue e ligue o óculos.
     Em Select Aircraft aparece a linha ANALOG: escolha ela. Joystick para cima sobre a imagem: banda, canal e sinal.
     Escolha seu drone O4 para voltar ao digital.
  Ele acha o adb, ou baixa do Google para a pasta platform-tools/ aqui. Ele liga o ADB root pelo USB quando precisa
  (precisa do uv ou do Python 3: https://docs.astral.sh/uv/ ou https://www.python.org/downloads/). Depois roda o install.sh.
  Idioma dos menus: segue o óculos (português, senão inglês). Para fixar:   ./install-easy.sh --lang pt   (ou en, auto)
  Linux: na primeira vez ele pode pedir para adicionar uma regra de USB para o óculos (com sudo).

INSTALAR NA MÃO: com adb e Python 3 instalados, rode   ./install.sh   (opções: --lang auto|en|pt)
REMOVER:  ./uninstall.sh   (uma atualização da DJI ou um reset de fábrica também apaga tudo)

WINDOWS: ainda não funciona. Ligar o ADB precisa do driver libusb/WinUSB na interface USB 4 do óculos
(instalado na mão com o Zadig) e o install.sh precisa de um shell bash; isso não foi testado. Use Mac ou Linux.

Guide / Guia: https://github.com/pdrohm/goggles3-analog-sdr/blob/main/INSTALL.md
Receive only. Use at your own risk. Not affiliated with DJI.
EOF

if grep -rl "/Users/" "$OUT" >/dev/null 2>&1; then
  echo "WARNING: a file holds a local path:"; grep -rl "/Users/" "$OUT"
fi
(cd "$OUT" && shasum -a 256 $(find . -type f ! -name SHA256SUMS | sed 's#^\./##' | sort) > SHA256SUMS)
(cd dist && zip -qr -X "$NAME.zip" "$NAME")
ls -la "dist/$NAME.zip"
cat "$OUT/SHA256SUMS"
