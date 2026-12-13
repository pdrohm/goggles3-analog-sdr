#!/bin/bash
# Read-only full eMMC dump in 256 MiB chunks. Retries a chunk on short read or hang (120 s).
B=~/Documents/Pedro/goggles3-analog-sdr/goggles3-backup; C=$B/raw/chunks; L=$B/logs/04_raw_chunks.log
mkdir -p $C; TOTAL=7456; CH=256
for ((i=0; i*CH<TOTAL; i++)); do
  skip=$((i*CH)); cnt=$CH; [ $((skip+cnt)) -gt $TOTAL ] && cnt=$((TOTAL-skip)); want=$((cnt*1048576))
  f=$(printf "$C/chunk_%02d.bin" $i)
  [ -f $f ] && [ "$(stat -f %z $f)" = $want ] && continue
  for try in 1 2 3; do
    perl -e 'alarm 120; exec @ARGV' adb exec-out "dd if=/dev/block/mmcblk0 bs=1048576 skip=$skip count=$cnt 2>/dev/null" > $f
    got=$(stat -f %z $f); [ "$got" = $want ] && break
    echo "chunk $i try $try short ($got/$want), retry" | tee -a $L
    adb shell 'pkill -x dd' >/dev/null 2>&1; sleep 3
  done
  hs=$(shasum -a 256 $f | cut -d' ' -f1)
  hd=$(adb shell "dd if=/dev/block/mmcblk0 bs=1048576 skip=$skip count=$cnt 2>/dev/null | sha256sum" | cut -d' ' -f1 | tr -d '\r')
  echo -e "chunk_$i\tskip=$skip\tcount=$cnt\tsize=$got/$want\t$hs\t$([ "$hs" = "$hd" ] && echo MATCH || echo DIFF)" | tee -a $L
done
echo DONE | tee -a $L
