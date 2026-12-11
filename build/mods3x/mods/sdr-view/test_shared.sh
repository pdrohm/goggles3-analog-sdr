#!/bin/sh
# Host test of the shared canvas protocol.  Offline, no goggles.
set -eu
cd "$(dirname "$0")"
D="${TMPDIR:-/tmp}/sv_test_$$"; mkdir -p "$D"
cc -O2 -Wall -Wextra -Wno-unused-function -Wno-unused-variable -I../.. -DSV_DIR="\"$D\"" test_shared_canvas.c -o "$D/t"
"$D/t"; rm -rf "$D"
