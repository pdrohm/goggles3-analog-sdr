#!/usr/bin/env python3
"""sim_burst.py: does the radio filter (+-5 MHz) kill the PAL colour burst?
Synthetic PAL lines with burst -> FM (6.4 MHz/V) -> filter -> same burst detector as burst4.py.
Prints the line-to-line (lag 2) coherence of the burst: ~1 = burst seen, ~0.1 = not seen."""
import numpy as np
from scipy import signal
fs=15.36e6; OS=4; fh=fs*OS; FSC=4.43361875e6; L=983.04*OS; NL=160; KV=6.4e6
def run(f_blank,bw,snr_db,burst=0.15):
    n=int(NL*L); t=np.arange(n)/fh; x=(np.arange(n)%L)/fh*1e6   # us in line
    line=(np.arange(n)//L).astype(int)
    v=np.zeros(n); v[x<4.7]=-0.3
    act=(x>10.5)&(x<62); v[act]=0.35+0.1*np.sin(2*np.pi*0.3e6*t[act])
    sw=np.where(line%2==0,135.0,-135.0)*np.pi/180
    bz=(x>5.6)&(x<7.85); v[bz]+=burst*np.sin(2*np.pi*FSC*t[bz]+sw[bz])
    v=signal.lfilter(signal.firwin(41,5.5e6,fs=fh),1,v)
    z=np.exp(2j*np.pi*np.cumsum(f_blank+KV*v)/fh)
    z=signal.lfilter(signal.firwin(255,bw,fs=fh),1,z)[::OS]
    z=z+(np.random.randn(len(z))+1j*np.random.randn(len(z)))*10**(-snr_db/20)/np.sqrt(2)
    p=z[1:]*np.conj(z[:-1]); pf=signal.filtfilt(signal.firwin(31,1.5e6,fs=fs),1,p)
    phi=np.concatenate([[0],np.cumsum(np.angle(pf))]); r=z*np.exp(-1j*phi); k=np.arange(len(z))
    c=signal.lfilter(signal.firwin(127,0.25e6,fs=fs),1,r*np.exp(-2j*np.pi*FSC/fs*k))[63:]
    Ld=983.04; d0=(255//2)//OS
    b=np.array([c[int(d0+i*Ld+92):int(d0+i*Ld+116)].mean() for i in range(2,NL-3)])
    d2=b[2:]*np.conj(b[:-2]); return abs(d2.mean())/np.abs(d2).mean(), np.abs(b).mean()
np.random.seed(1)
for name,fb,bw in (("as recorded: blank -4.8 MHz, filter +-5",-4.8e6,5.0e6),("centred: blank -2.2 MHz, filter +-5",-2.2e6,5.0e6),("wide filter +-10 (bw 5?), blank -4.8",-4.8e6,10.0e6)):
    for burst in (0.15,0.0):
        coh,amp=run(fb,bw,27,burst); print(f"{name:42s} burst={'yes' if burst else 'no ':3s} lag-2 coherence {coh:.2f}  amp {amp:.3f}")
