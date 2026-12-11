#!/usr/bin/env bash
# fabled: shramko-patched OpenDJI daemon + fable paldec decoder (AGPL-3.0-or-later)
set -euo pipefail
cd "$(dirname "$0")"
SRC="s2_sdr_daemon.c cvbs_snap.c fm_cvbs_demod.c analog_routes.c paldec.c"
zig cc -target aarch64-linux-none -mcpu=cortex_a53 -O3 -ffreestanding -fno-builtin -fno-math-errno \
    -fno-stack-protector -nostdlib -static -Wall -Wextra -o s2_sdr_fabled $SRC
ls -la s2_sdr_fabled
cc -O3 -fno-math-errno -Wall -Wextra -o paldec_host paldec.c paldec_host.c
