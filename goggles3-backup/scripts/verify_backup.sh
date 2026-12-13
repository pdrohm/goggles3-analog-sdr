#!/bin/bash
# Offline check: every file listed in SHA256SUMS exists, has the right hash.
# Expected sizes are checked against MANIFEST.tsv. Reads the Mac only, never the goggles.
cd ~/Documents/Pedro/goggles3-analog-sdr/goggles3-backup || exit 1
fail=0
shasum -a 256 -c SHA256SUMS --quiet || fail=1
while IFS=$'\t' read -r file expected rest; do
  [ "$file" = file ] && continue; [ "$expected" = - ] && continue
  got=$(stat -f %z "$file" 2>/dev/null || echo missing)
  [ "$got" = "$expected" ] || { echo "SIZE FAIL $file expected=$expected got=$got"; fail=1; }
done < MANIFEST.tsv
[ $fail = 0 ] && echo "ALL OK" || echo "FAILED"
exit $fail
