#!/usr/bin/env bash
# fstream: streaming FM-CVBS decoder. Host test build (Mac) + aarch64 object check.
set -eo pipefail
cd "$(dirname "$0")"
FLAGS="-O3 -ffast-math -fno-math-errno -Wall -Wextra"
cc $FLAGS -o fpv_host fpv.c fpv_host.c
zig cc -target aarch64-linux-none -mcpu=cortex_a55 $FLAGS -ffreestanding -fno-builtin -fno-stack-protector -DFPV_FREESTANDING -c fpv.c -o fpv_a55.o
