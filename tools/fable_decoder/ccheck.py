#!/usr/bin/env python3
"""ccheck.py prefix name1 name2 ...: colour of the C decoder (fpv_host FPV_COLOR=1). Same static scene in each capture:
the smoothed colour of the same field rows must agree (value near +1, never negative)."""
import sys, numpy as np
from scipy import ndimage
CW=128; pre=sys.argv[1]; R={}
for nm in sys.argv[2:]:
    uv=np.fromfile(f"{pre}_{nm}.uv",np.float32).reshape(-1,3,CW); L=open(f"{pre}_{nm}.meta").read().split('\n'); h=L[0].split(); n=int(h[0]); vs=int(h[1])
    if vs<=-1000 or not uv[:,0].any(): continue
    c=ndimage.uniform_filter(uv[:,0],(4,3))+1j*ndimage.uniform_filter(uv[:,1],(4,3)); x=np.sqrt(ndimage.uniform_filter(uv[:,2],(4,3))/8)
    m=np.abs(c); c=c*np.clip((m-1.6*x)/(m+1e-6),0,1)
    F=np.full((312,CW),np.nan,complex); F[(np.arange(n)-vs)%312]=c; R[nm]=F
ks=list(R); acc=[]
for i,a in enumerate(ks):
    for b in ks[i+1:]:
        m=np.isfinite(R[a][:,0])&np.isfinite(R[b][:,0]); m[:25]=False; m[300:]=False
        if m.sum()<25: continue
        x=R[a][m][:,6:-6].ravel(); y=R[b][m][:,6:-6].ravel(); c=(x*np.conj(y)).sum()/np.sqrt((abs(x)**2).sum()*(abs(y)**2).sum()+1e-12); acc.append(c.real)
        print(f"   {a:8s} {b:8s} rows {m.sum():3d}: {abs(c):.2f} at {np.degrees(np.angle(c)):+5.0f} deg")
print(f"pairs {len(acc)}, mean agreement {np.mean(acc):+.2f}, wrong sign {sum(a<0 for a in acc)}")
