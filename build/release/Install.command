#!/bin/bash
# Goggles 3 Analog: double-click this file on a Mac (or run it on Linux) to install.
# Goggles 3 Analog: clique duas vezes neste arquivo no Mac (ou rode no Linux) para instalar.
cd "$(dirname "$0")" || exit 1
bash ./install-easy.sh "$@"
rc=$?
if [ -t 0 ]; then
  echo
  read -r -p "Press Enter to close / Aperte Enter para fechar " _
fi
exit $rc
