#!/usr/bin/env python3
"""cscore.py prefix [ref.npy] : score the rows that fpv_host wrote (prefix_<name>.f32/.meta).
Reference = median of the mid-gain captures with V-sync (static scene), or ref.npy (312 x 640).
Prints per state: correlation and SNR (dB) of each capture against the reference."""
import sys, glob, os, numpy as np
pre=sys.argv[1]; NF=312; W=640
caps={}
for mf in sorted(glob.glob(pre+'_*.meta')):
    nm=os.path.basename(mf)[len(os.path.basename(pre))+1:-5]
    h=open(mf).readline().split(); n,vs,st=int(h[0]),int(h[1]),int(h[2])
    if n<8: continue
    caps[nm]=dict(img=np.fromfile(mf[:-5]+'.f32','<f4').reshape(-1,W)[:n],vs=vs,st=st,meta=np.loadtxt(mf,skiprows=1))
if len(sys.argv)>2: ref=np.load(sys.argv[2])
else:
    mids=[c for c in caps.values() if c['st']==1 and c['vs']>-1000]
    cube=np.full((len(mids),NF,W),np.nan,np.float32)
    for i,c in enumerate(mids):
        rows=(np.arange(len(c['img']))-c['vs'])%NF; g=c['meta'][:,1]>0; cube[i,rows[g]]=c['img'][g]
    with np.errstate(all='ignore'):
        import warnings; warnings.simplefilter('ignore'); ref=np.nanmedian(cube,0)
    np.save(pre+'_ref.npy',ref)
have=np.isfinite(ref[:,0]); refz=np.nan_to_num(ref)
def score(c):
    img=c['img']; n=len(img); best=(-2,0,0)
    offs=[(-c['vs'])%NF] if c['vs']>-1000 else range(NF)
    for off in offs:
        for dv in ((-1,0,1) if c['vs']>-1000 else (0,)):
            rows=(np.arange(n)+off+dv)%NF; m=have[rows]&(rows>24)&(rows<306)
            if m.sum()<30: continue
            a=img[m][:,8:-8:4]; b=refz[rows[m]][:,8:-8:4]
            a=a-a.mean(1,keepdims=True); b=b-b.mean(1,keepdims=True)
            cc=(a*b).sum()/np.sqrt((a*a).sum()*(b*b).sum()+1e-9)
            if cc>best[0]: best=(cc,off+dv,dv)
    rows=(np.arange(n)+best[1])%NF; m=have[rows]&(rows>24)&(rows<306)
    a=img[m][:,8:-8].ravel(); b=refz[rows[m]][:,8:-8].ravel()
    g,o0=np.polyfit(b,a,1); res=a-(g*b+o0)
    snr=10*np.log10(g*g*b.var()/res.var()) if g>0 else -99
    return best[0],snr,g,best[2]
out={0:[],1:[],2:[]}
for nm,c in caps.items():
    cc,snr,g,dv=score(c); out[c['st']].append((nm,cc,snr,g,dv,c['vs']>-1000))
for st,name in ((1,'MID'),(2,'HIGH'),(0,'LOW')):
    if not out[st]: continue
    print(f"{name:4s} n={len(out[st]):2d} corr mean {np.mean([x[1] for x in out[st]]):.3f}  snr mean {np.mean([max(x[2],-20) for x in out[st]]):5.1f} dB | "+' '.join(f"{x[0]}:{x[1]:.2f}/{x[2]:.0f}{'' if x[5] else '*'}{'' if x[4]==0 else 'v%+d'%x[4]}" for x in out[st]))
