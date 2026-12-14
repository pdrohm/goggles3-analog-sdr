#!/usr/bin/env bash
# fpvd: shramko-patched OpenDJI daemon + fable fpv line-by-line decoder (AGPL-3.0-or-later)
# Offline build only.  Nothing here touches the goggles.
set -euo pipefail
cd "$(dirname "$0")"
SRC="s2_sdr_daemon.c cvbs_snap.c fm_cvbs_demod.c analog_routes.c"
COMMON="-ffile-prefix-map=$(pwd)=. -target aarch64-linux-none -O3 -ffreestanding -fno-builtin -fno-math-errno -fno-stack-protector -Wall -Wextra"
zig cc $COMMON -mcpu=cortex_a55 -ffast-math -DFPV_FREESTANDING -c ../fstream/fpv.c -o fpv.o
zig cc $COMMON -mcpu=cortex_a53 -nostdlib -static -o s2_sdr_fpvd $SRC fpv.o
ls -la s2_sdr_fpvd
