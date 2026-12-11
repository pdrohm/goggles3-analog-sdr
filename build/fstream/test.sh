#!/usr/bin/env bash
# Regression test of the fstream decoder on the 2026-12-10 recordings (offline, Mac).
# Shows: speed, chunk invariance, score per gain state, stream decode.  Run: build/fstream/test.sh
set -eo pipefail
cd "$(dirname "$0")"; ./build.sh
R=../../resultados/passo7_iq; O=../../resultados/casa1/c1; PY=../../tools/.venv/bin/python; mkdir -p $O
echo "== speed + field (20 captures, all gain states)"
FPV_QUIET=1 FPV_REPS=30 ./fpv_host $O/c $R/r4m/*.iq $R/raw/r_*.iq
echo "== score against the reference scene (corr 1.0 = same picture)"
$PY ../../tools/fable_decoder/cscore.py $O/c | cut -c1-52
echo "== chunk invariance (all hashes must be equal)"
for ch in 0 1 7 4096; do FPV_CHUNK=$ch FPV_QUIET=1 ./fpv_host $O/k $R/r4m/p0c_1.iq $R/r4m/p0c_3.iq $R/r4m/p0c_4.iq >/dev/null; echo "chunk=$ch $(cat $O/k_p0c_1.f32 $O/k_p0c_3.f32 $O/k_p0c_4.f32 | md5 -q)"; done; rm -f $O/k_*
echo "== continuous stream (1 lane, 136 ms)"
FPV_STREAM=1 FPV_LANES=1 FPV_OFF=0 FPV_REPS=10 ./fpv_host x $R/r4m/stream04.bin
echo "== drone off (must not find V-sync)"
FPV_STREAM=1 FPV_LANES=1 FPV_OFF=0 ./fpv_host x $R/rec/stream04.bin
echo "== colour: synthetic PAL colour bars through the radio model (hue error must be small)"
T=${CLAUDE_JOB_DIR:-/tmp}/tmp; mkdir -p $T
(cd ../.. && tools/.venv/bin/python tools/fable_decoder/sim_write.py $T/simbars.iq 12 >/dev/null)
FPV_OFF=0 FPV_COLOR=1 ./fpv_host $T/sb $T/simbars.iq | grep colour
$PY ../../tools/fable_decoder/cbars.py $T/sb_simbars.uv | grep -v "white\|gray"
echo "== colour: real captures, same scene (all pairs must agree: angle near 0, wrong sign 0)"
C=../../resultados/casa2/c2; mkdir -p $C
FPV_COLOR=1 FPV_SAT=1.5 FPV_REPS=20 ./fpv_host $C/c $R/r4m/*.iq $R/raw/r_*.iq | grep "LOCK\|field\|blit" | cut -c1-110
$PY ../../tools/fable_decoder/ccheck.py $C/c p0c_1 p0c_5 p04_1 p08_2 r_04_1 r_0c_1 | tail -1
$PY -c "from PIL import Image; Image.open('$C/c_canvas43.ppm').crop((80,0,560,360)).resize((960,720),Image.BICUBIC).save('../../resultados/casa2/cor_C_20_capturas.png')"
echo "== phase stream (radio makes the FM, 1 byte per sample): real recording with holes, colour"
F=../../resultados/casa2/rec3/f8on2/f8run_6.bin
if [ -f $F ]; then FPV_STREAM=1 FPV_PH8=1 FPV_COLOR=1 FPV_OFF=0 FPV_REPS=3 ./fpv_host x $F | cut -c1-200; fi
echo "== phase stream: simulated colour bars, causal colour lock (hue error must be small)"
$PY ../../tools/fable_decoder/iq_to_ph8.py $T/simbars.iq $T/simbars.ph8 0 0 2 0 0
FPV_STREAM=1 FPV_PH8=1 FPV_COLOR=1 FPV_OFF=0 FPV_SFUV=$T/ss.uv ./fpv_host x $T/simbars.ph8 | grep "colour"
$PY ../../tools/fable_decoder/cbars.py $T/ss.uv | grep "worst\|blue"
echo "== phase stream against I/Q, same capture (corr must be >= 0.97)"
$PY ../../tools/fable_decoder/iq_to_ph8.py $R/r4m/p0c_1.iq $T/e_a.ph8 0
./fpv_host $T/iq $R/r4m/p0c_1.iq >/dev/null; FPV_OFF=0 FPV_PH8=1 ./fpv_host $T/ph $T/e_a.ph8 >/dev/null
$PY -c "import numpy as np; a=np.fromfile('$T/iq_p0c_1.f32',dtype=np.float32).reshape(-1,640); b=np.fromfile('$T/ph_e_a.f32',dtype=np.float32).reshape(-1,640); m=min(len(a),len(b))-5; print('rows',len(a),len(b),'corr %.3f'%np.corrcoef(a[20:m].ravel(),b[20:m].ravel())[0,1])"
echo "== aarch64 object: undefined symbols (must be none or only mem*)"
nm -u fpv_a55.o || true
