#!/bin/bash
# Read-only dump of every eMMC area via ADB. Only reads on the device (dd if=... to stdout).
set -u
B=~/Documents/Pedro/goggles3-analog-sdr/goggles3-backup; P=$B/partitions; L=$B/logs/03_partitions.log
adb shell 'which sha256sum toybox busybox' >> $L 2>&1
parts="mmcblk0boot0 mmcblk0boot1"
for n in $(adb shell 'ls /dev/block/by-name/' | tr -d '\r'); do parts="$parts by-name/$n"; done
for p in $parts; do
  name=${p#by-name/}; f=$P/$name.img
  dev=/dev/block/$p
  exp=$(adb shell "blockdev --getsize64 \$(readlink -f $dev) 2>/dev/null || echo NA" | tr -d '\r')
  adb exec-out "dd if=$dev bs=1048576 2>/dev/null" > $f
  got=$(stat -f %z $f); hs=$(shasum -a 256 $f | cut -d' ' -f1)
  hd=$(adb shell "sha256sum $dev" | cut -d' ' -f1 | tr -d '\r')
  [ "$hs" = "$hd" ] && m=MATCH || m=DIFF
  echo -e "$name\t$(adb shell readlink -f $dev | tr -d '\r')\texpected=$exp\tgot=$got\thost=$hs\tdevice=$hd\t$m" | tee -a $L
done
