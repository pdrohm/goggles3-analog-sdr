#!/usr/bin/env python3
"""cdiag.py: colour diagnostics on mid-gain captures: subcarrier drift, I/Q image, tones vs carrier frequency."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
from scipy import signal
fs=P.fs; FSC=4.43361875e6
for f in fd2.MID:
    o=fd2.decode(f); L=o['L']; ph=o['ph']; lanes=[z-z.mean() for z in P.load(f) if np.abs(z).max()>0]
    out=[]
    for z in lanes:
        al=(z*z).mean()/(np.abs(z)**2).mean()
        out.append(f"alpha {abs(al):.3f}<{np.degrees(np.angle(al)):.0f} rmsI/rmsQ {z.real.std()/z.imag.std():.3f}")
    p=sum(z[1:]*np.conj(z[:-1]) for z in lanes)
    d=np.angle(signal.filtfilt(signal.firwin(9,6.0e6,fs=fs),1,p))*fs/2/np.pi/1e6
    k=np.arange(len(d)); c=signal.lfilter(signal.firwin(41,0.6e6,fs=fs),1,d*np.exp(-2j*np.pi*FSC/fs*k))[20:]
    n=int((len(c)-ph-200)/L); b=np.array([c[int(ph+i*L+90):int(ph+i*L+118)].mean() for i in range(n)])
    d2=b[2:]*np.conj(b[:-2]); dr=np.angle(d2.mean())/2
    print(f"{f.split('/')[-1]:10s} lanes {len(lanes)} | {' | '.join(out)} | burst drift {np.degrees(dr):6.1f} deg/line = {dr/2/np.pi/64e-6:7.0f} Hz, coh {abs(d2.mean())/np.abs(d2).mean():.2f}")
    # tone power in the chroma band of d versus the local carrier frequency (luma level)
    lp=signal.filtfilt(signal.firwin(31,1.0e6,fs=fs),1,d)
    ca=np.abs(c); m=np.zeros(len(ca),bool)
    for i in range(n):
        s=int(ph+i*L); m[s+170:s+940]=True
    m&=np.arange(len(ca))<len(lp)-20
    bins=np.arange(-5.5,0.6,0.5); idx=np.digitize(lp[:len(ca)][m],bins)
    print("   fc bin:   "+" ".join(f"{x:5.1f}" for x in bins[:-1]))
    print("   |c| med:  "+" ".join(f"{np.median(ca[m][idx==j+1]) if (idx==j+1).sum()>50 else np.nan:5.3f}" for j in range(len(bins)-1)))
    print("   count:    "+" ".join(f"{(idx==j+1).sum():5d}" for j in range(len(bins)-1)))
