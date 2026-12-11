#!/usr/bin/env python3
"""burst_disc.py: burst detector on the discriminator output (does not need the carrier phase).
Compares the simulation (burst yes / no, tuning as recorded) with the real captures."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2, sim_burst as S
from scipy import signal
fs=P.fs; FSC=S.FSC
def coh(z,L,ph):
    p=z[1:]*np.conj(z[:-1]); p=signal.filtfilt(signal.firwin(9,6.0e6,fs=fs),1,p); d=np.angle(p)
    k=np.arange(len(d)); out=[]
    for fc in (FSC,4.0e6):
        c=signal.lfilter(signal.firwin(41,0.6e6,fs=fs),1,d*np.exp(-2j*np.pi*fc/fs*k))[20:]
        n=int((len(c)-ph-200)/L); b=np.array([c[int(ph+i*L+90):int(ph+i*L+118)].mean() for i in range(n)])
        d2=b[2:]*np.conj(b[:-2]); d1=b[1:]*np.conj(b[:-1])
        out.append((abs(d2.mean())/np.abs(d2).mean(),abs(d1.mean())/np.abs(d1).mean()))
    return out
def sim(burst):
    import types
    # reuse the generator of sim_burst (as recorded), return z
    n=int(S.NL*S.L); t=np.arange(n)/S.fh; x=(np.arange(n)%S.L)/S.fh*1e6; line=(np.arange(n)//S.L).astype(int)
    v=np.zeros(n); v[x<4.7]=-0.3; act=(x>10.5)&(x<62); v[act]=0.35+0.1*np.sin(2*np.pi*0.3e6*t[act])
    sw=np.where(line%2==0,135.0,-135.0)*np.pi/180; bz=(x>5.6)&(x<7.85); v[bz]+=burst*np.sin(2*np.pi*FSC*t[bz]+sw[bz])
    v=signal.lfilter(signal.firwin(41,5.5e6,fs=S.fh),1,v)
    z=np.exp(2j*np.pi*np.cumsum(-4.8e6+S.KV*v)/S.fh); z=signal.lfilter(signal.firwin(255,5.0e6,fs=S.fh),1,z)[::S.OS]
    return z+(np.random.randn(len(z))+1j*np.random.randn(len(z)))*10**(-27/20)/np.sqrt(2)
np.random.seed(2)
for b in (0.15,0.0):
    r=coh(sim(b),983.04,(255//2)//S.OS+5); print(f"SIM as recorded, burst={'yes' if b else 'no '}: 4.43 MHz lag2 {r[0][0]:.2f} lag1 {r[0][1]:.2f} | control 4.0 MHz lag2 {r[1][0]:.2f} lag1 {r[1][1]:.2f}")
for f in fd2.MID:
    o=fd2.decode(f); z=sum(zz-zz.mean() for zz in P.load(f) if np.abs(zz).max()>0)
    r=coh(P.load(f)[0]-P.load(f)[0].mean(),o['L'],o['ph']); print(f"REAL {f.split('/')[-1]:10s}: 4.43 MHz lag2 {r[0][0]:.2f} lag1 {r[0][1]:.2f} | control 4.0 MHz lag2 {r[1][0]:.2f} lag1 {r[1][1]:.2f}")
