#!/usr/bin/env bash
# hookx: test version of the Sparrow2 AP hook (RAM only) + control tool.  Offline build.
set -euo pipefail
cd "$(dirname "$0")"
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -DTARGET_G3_1400 ${HOOK_DEFS:-} -T s2_ap_hook.ld s2_ap_hook.c -o s2_ap_hook_g3.elf
arm-none-eabi-objcopy -O binary s2_ap_hook_g3.elf s2_ap_hook_g3.bin
zig cc -target aarch64-linux-none -mcpu=cortex_a53 -O2 -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -o s2_usb3_ctl s2_usb3_ctl.c
ls -la s2_ap_hook_g3.bin s2_usb3_ctl
arm-none-eabi-nm s2_ap_hook_g3.elf | grep -E "odji_omc_hook|__bss_end"
