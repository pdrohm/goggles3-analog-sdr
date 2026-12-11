#!/usr/bin/env python3
"""robust_gen.py outdir: hostile inputs for fpv_host (2 lanes int16, FPV_OFF=0)."""
import sys, numpy as np
d=sys.argv[1]; r=np.random.default_rng(7); N=168000
def w(name,a): np.asarray(a,np.int16).tofile(f"{d}/{name}.iq")
w("zeros",np.zeros((N,4)))
w("noise_small",r.normal(0,3,(N,4)))
w("noise_big",r.normal(0,60,(N,4)))
w("clip",np.clip(r.normal(0,3000,(N,4)),-2047,2047))
w("fullscale",r.choice([-32768,32767],(N,4)))
w("dc",np.full((N,4),1500))
w("tone",np.round(800*np.stack([np.cos(2*np.pi*0.13*np.arange(N)),np.sin(2*np.pi*0.13*np.arange(N))]*2,1)))
w("one_lane_dead",np.concatenate([r.normal(0,40,(N,2)),np.zeros((N,2))],1))
w("tiny1",r.normal(0,40,(1,4))); w("tiny3",r.normal(0,40,(3,4))); w("tiny700",r.normal(0,40,(700,4)))
w("burst_then_zero",np.concatenate([r.normal(0,40,(N//2,4)),np.zeros((N//2,4))]))
