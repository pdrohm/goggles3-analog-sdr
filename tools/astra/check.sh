#!/usr/bin/env bash
# Host only. Optional argument: private rec3/centro directory.
set -euo pipefail
if [[ $# -gt 0 ]]; then
    centre=$(cd "$1" && pwd)
fi
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python=${PYTHON:-python3}
"$python" -B -m unittest discover -s tools/astra -p 'test_*.py'
cc -O1 -g -Ibuild/fstream -fsanitize=address,undefined,float-cast-overflow \
    -fno-sanitize-recover=all build/fstream/fpv.c build/fstream/test_chroma_clock.c -o "$tmp/colour"
"$tmp/colour"
cc -O2 -Ibuild/fstream tools/astra/clocks.c build/fstream/fpv.c -o "$tmp/clocks"
"$tmp/clocks"
if [[ $# == 0 ]]; then exit 0; fi
cc -O3 -ffast-math -fno-math-errno build/fstream/fpv.c build/fstream/fpv_host.c -o "$tmp/host"
for take in a2e a2e_b a2c_d1 a2c_d2 a2d_b; do
    file="$centre/f8rec_bw4_$take.rec"
    [[ -r "$file" ]] || { echo "Missing input: $file" >&2; exit 1; }
    "$tmp/clocks" "$file"
    env -i FPV_STREAM=1 FPV_PH8=1 FPV_F8H=1 FPV_OFF=0 FPV_PHLIN=1 FPV_PHWIDE=1 \
        FPV_PHHOLD=1 FPV_COLOR=1 FPV_POST=4 FPV_SAT=1 FPV_ROWS="$tmp/$take.rows" \
        FPV_SF="$tmp/$take.sf" "$tmp/host" "$tmp/out" "$file"
    (cd "$tmp" && shasum -a 256 "$take.sf")
    "$python" -B tools/astra/bands.py "$tmp/$take.rows"
done
for option in '' --guard --free; do
    "$python" -B tools/astra/radio.py ${option:+"$option"} "$centre"/f8rec_bw4_*.rec
done
