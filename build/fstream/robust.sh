#!/usr/bin/env bash
# Robustness test of the fstream decoder (offline, Mac): hostile inputs, noise levels, carrier offsets.
# Pass = no crash, no hang, no NaN, and the colour of the simulated bars stays right.  Run: build/fstream/robust.sh
set -eo pipefail
cd "$(dirname "$0")"; PY=../../tools/.venv/bin/python; FD=../../tools/fable_decoder
T=${CLAUDE_JOB_DIR:-/tmp}/tmp/robust; mkdir -p $T; fail=0
echo "== long chroma clock (sanitizers and fast math)"
cc -O1 -g -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -o "$T/clock_check" fpv.c test_chroma_clock.c
"$T/clock_check"
cc -O3 -ffast-math -fno-math-errno -o "$T/clock_fast" fpv.c test_chroma_clock.c
"$T/clock_fast"
cc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -o $T/fpv_asan fpv.c fpv_host.c
$PY $FD/robust_gen.py $T
echo "== hostile inputs (address + undefined sanitizers, chunk sizes 0/1/777)"
for f in zeros noise_small noise_big clip fullscale dc tone one_lane_dead tiny1 tiny3 tiny700 burst_then_zero; do
  for ch in 0 1 777; do
    if ! FPV_OFF=0 FPV_COLOR=1 FPV_CHUNK=$ch FPV_QUIET=1 perl -e 'alarm 60; exec @ARGV' $T/fpv_asan $T/o $T/$f.iq >$T/log 2>&1; then echo "  FAIL crash/hang: $f chunk=$ch"; tail -3 $T/log; fail=1; fi
    $PY $FD/robust_check.py $T/o $f || fail=1
  done
  FPV_OFF=0 FPV_COLOR=1 ./fpv_host $T/o $T/$f.iq > $T/log 2>&1 || { echo "  FAIL fast build: $f"; fail=1; }
  printf "  %-16s %s\n" $f "$(grep -o 'rows=[0-9]* good=[0-9]*' $T/log | head -1) $(grep -o 'LOCK\|no lock' $T/log | head -1)"
done
echo "== stream mode on hostile inputs"
for f in zeros noise_big fullscale; do FPV_STREAM=1 FPV_COLOR=1 FPV_OFF=0 perl -e 'alarm 60; exec @ARGV' $T/fpv_asan x $T/$f.iq > $T/log 2>&1 || { echo "  FAIL stream $f"; tail -3 $T/log; fail=1; }; done
echo "== simulated colour bars: noise 6..27 dB (lock + hue)"
for snr in 27 18 12 9 6; do
  (cd ../.. && tools/.venv/bin/python tools/fable_decoder/sim_write.py $T/s.iq $snr >/dev/null)
  FPV_OFF=0 FPV_COLOR=1 ./fpv_host $T/sb $T/s.iq > $T/log; $PY $FD/robust_check.py $T/sb s || fail=1
  printf "  snr %2d dB: %s | %s | %s\n" $snr "$(grep -o 'LOCK\|no lock' $T/log)" "$($PY $FD/cbars.py $T/sb_s.uv | grep worst)" "$($PY $FD/cbars.py $T/sb_s.uv | grep blue | grep -o 'sat x[0-9.]*')"
done
echo "== simulated colour bars: carrier offset (blank level MHz)"
for fb in -5.2 -5.0 -4.8 -4.6 -4.4 -4.0; do
  (cd ../.. && tools/.venv/bin/python tools/fable_decoder/sim_write.py $T/s.iq 12 $fb >/dev/null)
  FPV_OFF=0 FPV_COLOR=1 ./fpv_host $T/sb $T/s.iq > $T/log; $PY $FD/robust_check.py $T/sb s || fail=1
  printf "  blank %5s MHz: rows %s | %s | %s | %s\n" $fb "$(grep -o 'good=[0-9]*' $T/log | head -1)" "$(grep -o 'LOCK\|no lock' $T/log)" "$($PY $FD/cbars.py $T/sb_s.uv | grep worst)" "$($PY $FD/cbars.py $T/sb_s.uv | grep blue | grep -o 'sat x[0-9.]*')"
done
[ $fail = 0 ] && echo "ROBUST: PASS" || { echo "ROBUST: FAIL"; exit 1; }
