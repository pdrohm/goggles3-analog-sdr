#!/usr/bin/env python3
"""ccons2.py: is the cleaned colour real? Complex correlation of the colour between captures of the same static scene.
Real colour: high value, angle near 0. Luma cross-talk: angle 0 or 180 at random (it flips every field)."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2, col, cshow
from scipy import ndimage
NF=312; W=P.W
def field(f,vs=4,hs=12,gate=True):
    o=fd2.decode(f); n=o['img'].shape[0]; Y=np.clip(o['img']/np.percentile(o['img'],99.7),0,1)
    U,V,i=col.decode_color(P.load(f),o['L'],o['ph'],n); U,V=col.pal_avg(U,V)
    if gate: u,v=cshow.clean2(Y,U,V,i['X'],vs=vs,hs=hs)
    else: u=ndimage.uniform_filter(U,(vs,hs)); v=ndimage.uniform_filter(V,(vs,hs))
    rows=(np.arange(n)-o['rv'])%NF; F=np.full((NF,W),np.nan,complex); F[rows]=u+1j*v
    # field index of each row inside the capture (0 before the V-sync row, 1 after)
    fi=np.full(NF,-1); fi[rows]=(np.arange(n)>=o['rv']).astype(int)
    return F,fi,i
if __name__=="__main__":
    names=[f.split('/')[-1][:-3] for f in fd2.MID]
    for lab,fdx,kw in (("drift searched in each capture",None,dict(vs=4,gate=True)),("drift fixed 38 Hz",38.0,dict(vs=4,gate=True))):
        col.FD_FIX=fdx; R=[field(f,**kw) for f in fd2.MID]; print(lab); acc=[]
        for a in range(6):
            for b in range(a+1,6):
                for fa in (0,1):
                    for fb in (0,1):
                        m=(R[a][1]==fa)&(R[b][1]==fb); m[:25]=False; m[300:]=False
                        if m.sum()<25: continue
                        x=R[a][0][m][:,30:-30].ravel(); y=R[b][0][m][:,30:-30].ravel()
                        c=(x*np.conj(y)).sum()/np.sqrt((abs(x)**2).sum()*(abs(y)**2).sum()+1e-12)
                        acc.append((c.real,abs(c)))
                        if True: print(f"   {names[a]:7s}f{fa} {names[b]:7s}f{fb} rows {m.sum():3d}: {abs(c):.2f} at {np.degrees(np.angle(c)):+5.0f} deg")
        print(f"   -> mean of real part {np.mean([a for a,_ in acc]):+.2f} (1.0 = same colour everywhere), pairs with the wrong sign {sum(a<0 for a,_ in acc)}/{len(acc)}")
