#!/usr/bin/env python3
"""robust_check.py prefix name...: outputs of fpv_host must be finite."""
import sys, os, numpy as np
bad=0
for n in sys.argv[2:]:
    for ext in ("f32","uv"):
        p=f"{sys.argv[1]}_{n}.{ext}"
        if not os.path.exists(p): continue
        a=np.fromfile(p,np.float32)
        if a.size and (not np.isfinite(a).all() or np.abs(a).max()>1e6): print("  NOT FINITE / huge:",p); bad+=1
fp=f"{sys.argv[1]}_field.f32"
if os.path.exists(fp):
    a=np.fromfile(fp,np.float32)
    if not np.isfinite(a).all(): print("  field not finite"); bad+=1
sys.exit(1 if bad else 0)
