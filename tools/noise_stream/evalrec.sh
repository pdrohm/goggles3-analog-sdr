#!/bin/bash
S=$SCRATCH
cd ~/Documents/Pedro/goggles3-analog-sdr/build/fstream
FPV_F8H=1 FPV_STREAM=1 FPV_PH8=1 FPV_PHLIN=1 FPV_OFF=0 FPV_SF=$S/pr.sf FPV_ROWS=$S/pr.txt ./fpv_host x $1 | grep fields: | cut -c1-200; ../../tools/.venv/bin/python $S/score.py $S/pr.sf
../../tools/.venv/bin/python - <<PY
import numpy as np
r=np.loadtxt('$S/pr.txt'); v=np.where(r[:,5]==1)[0]; b=r[v-1,2]; b=b[b>=0]
print('unmarked holes:', int((r[:,8]==1).sum()), ' marked:', int((r[:,8]==2).sum()), ' vsyncs', len(v), ' row number right at the vsync: %.0f %% (%d of %d)'%(100*np.isin(b,[312,313,314]).mean(), np.isin(b,[312,313,314]).sum(), len(b)))
w=b[~np.isin(b,[312,313,314])]; print('wrong ones:', w[:30])
PY
