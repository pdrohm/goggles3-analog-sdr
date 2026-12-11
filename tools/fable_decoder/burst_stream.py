#!/usr/bin/env python3
"""burst_stream.py: burst phase over 136 ms of continuous signal (stream04.bin + row list from fpv_host FPV_ROWS).
Question: is the burst one continuous crystal with a fixed even/odd swing, across fields and gain states?"""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, col
from scipy import signal
fs=P.fs
rows=np.loadtxt(sys.argv[2]); z=P.load(sys.argv[1],ring=False)[0]
ln=rows[:,0].astype(int); te=rows[:,1]; frow=rows[:,2].astype(int); st=rows[:,3].astype(int); good=rows[:,4].astype(int); vs=rows[:,5].astype(int)
Lr=np.median(np.diff(te)); print(f"lines {len(ln)}, L {Lr:.3f}")
d=col.disc([z]); c=col.chroma_bb(d,0.5e6,41); cx=signal.fftconvolve(d*np.exp(-2j*np.pi*5.4e6/fs*np.arange(len(d))),signal.firwin(41,0.5e6,fs=fs),'same')
ok=(te-Lr>100)&(te<len(c)-10)
# find the burst window: offset from line start with most 4.43 energy relative to control, on mid/high rows
best=None
for off in range(40,200,8):
    i0=(te[ok]-Lr+off).astype(int); e=np.mean([np.abs(c[i:i+24].mean())**2 for i,s in zip(i0,st[ok]) if s>0]); x=np.mean([np.abs(cx[i:i+24].mean())**2 for i,s in zip(i0,st[ok]) if s>0])
    print(f"  off {off:3d}: 4.43 {np.sqrt(e):.3f}  ctl {np.sqrt(x):.3f}  ratio {np.sqrt(e/x):.2f}")
    if best is None or e/x>best[0]: best=(e/x,off)
off=best[1]; print("burst window offset",off)
b=np.zeros(len(ln),complex); b[ok]=[c[int(t-Lr+off):int(t-Lr+off)+28].mean() for t in te[ok]]
t=te/fs
for name,sel in (("mid",st==1),("high",st==2),("low",st==0),("mid+high",st>0)):
    sel=sel&ok
    bestm=(-1,0)
    for fd in np.arange(-300,300,0.5):
        w=b*np.exp(-2j*np.pi*fd*t); e=w[sel&(ln%2==0)].sum(); o=w[sel&(ln%2==1)].sum(); m=abs(e)**2+abs(o)**2
        if m>bestm[0]: bestm=(m,fd,e,o)
    m,fd,e,o=bestm; nn=sel.sum(); noise=np.sqrt(np.mean(np.abs(b[sel])**2))
    print(f"{name:8s} n={nn:4d} drift {fd:6.1f} Hz  coherent fraction {np.sqrt(m/nn)/noise/np.sqrt(nn)*np.sqrt(2)/np.sqrt(2):.2f}  angle(o/e) {np.degrees(np.angle(o*np.conj(e))):+.0f} deg  |e| {abs(e)/max(1,(sel&(ln%2==0)).sum()):.3f} |o| {abs(o)/max(1,(sel&(ln%2==1)).sum()):.3f}")
    if name=="mid+high": FD=fd
w=b*np.exp(-2j*np.pi*FD*t); sel=(st>0)&ok
print("per block of 100 lines (mid+high rows): angle even, angle odd, n")
for k in range(0,len(ln),100):
    s=sel&(ln>=k)&(ln<k+100); e=w[s&(ln%2==0)].sum(); o=w[s&(ln%2==1)].sum()
    vv=np.where(vs[k:k+100])[0]
    print(f"  lines {k:4d}..: n {s.sum():3d} even {np.degrees(np.angle(e)):+5.0f} odd {np.degrees(np.angle(o)):+5.0f} diff {np.degrees(np.angle(o*np.conj(e))):+5.0f}  |e|/n {abs(e)/max(1,(s&(ln%2==0)).sum()):.3f}"+(f"  <- vsync at line {k+vv[0]}" if len(vv) else ""))
