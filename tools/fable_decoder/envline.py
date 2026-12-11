#!/usr/bin/env python3
"""envline.py: where along the TV line is there energy at 2.067 / 4.434 / 6.5 MHz? (mean power, folded on the line)"""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2, col
from scipy import signal
fs=P.fs
for f in fd2.MID:
    o=fd2.decode(f); L=o['L']; ph=o['ph']; d=col.disc(P.load(f)); k=np.arange(len(d)); n=int((len(d)-ph-300)/L)
    amp=np.sqrt(sum(np.abs(z[:-1]-z.mean())**2 for z in P.load(f)))
    print(f.split('/')[-1])
    xs=np.arange(0,960,40)
    print("   x (samples)  "+" ".join(f"{x:5d}" for x in xs))
    for nm,f0 in (("2.0672",2.0672e6),("4.4336",4.43361875e6),("6.50",6.5e6),("3.3ctl",3.3e6)):
        c=signal.fftconvolve(d*np.exp(-2j*np.pi*f0/fs*k),signal.firwin(41,0.3e6,fs=fs),'same')
        R=np.array([[np.mean(np.abs(c[int(ph+i*L+x):int(ph+i*L+x+40)])**2) for x in xs] for i in range(n)])
        print(f"   {nm:7s} rms  "+" ".join(f"{v:5.3f}" for v in np.sqrt(np.median(R,0))))
    lp=signal.fftconvolve(d,signal.firwin(41,0.5e6,fs=fs),'same')
    R=np.array([[np.mean(lp[int(ph+i*L+x):int(ph+i*L+x+40)]) for x in xs] for i in range(n)]); print("   fc MHz       "+" ".join(f"{v:5.1f}" for v in np.median(R,0)))
    R=np.array([[np.mean(amp[int(ph+i*L+x):int(ph+i*L+x+40)]) for x in xs] for i in range(n)]); print("   amplitude    "+" ".join(f"{v:5.0f}" for v in np.median(R,0)))
