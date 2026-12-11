#!/usr/bin/env python3
"""tones.py: exact frequency of the fixed tones in the discriminator output (per mid-gain capture)."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2, col
fs=P.fs
def peak(d,f0,span=30e3):
    n=len(d); w=np.hanning(n); N=1<<21; S=np.abs(np.fft.rfft(d*w,N)); fr=np.fft.rfftfreq(N,1/fs)
    m=(fr>f0-span)&(fr<f0+span); i=np.argmax(S[m]); med=np.median(S[(fr>f0-200e3)&(fr<f0+200e3)])
    return fr[m][i], S[m][i]/med, S[m][i]/n*4
for f in fd2.MID:
    d=col.disc(P.load(f))
    r=[peak(d,x) for x in (2.066e6,4.43361875e6,6.5e6,6.0e6)]
    print(f"{f.split('/')[-1]:10s} "+" | ".join(f"{a/1e6:.5f} MHz x{b:5.1f} amp {c:.3f}" for a,b,c in r), f"| 6.5-2.066 = {(r[2][0]-r[0][0])/1e6:.5f}")
