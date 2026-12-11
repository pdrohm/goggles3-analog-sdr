#!/usr/bin/env python3
"""color_proto.py: first PAL colour test on one capture (offline prototype, not real time).
Chroma from the discriminator output at 15.36 MSPS; burst gives phase, gain and the V switch."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
from scipy import signal
from PIL import Image
fs=P.fs; FSC=4.43361875e6
def run(f,out):
    o=fd2.decode(f); L=o['L']; ph=o['ph']; Y=o['img']; n=Y.shape[0]
    p=0
    for z in P.load(f):
        if np.abs(z).max()==0: continue
        z=z-z.mean(); p=p+z[1:]*np.conj(z[:-1])
    p=signal.filtfilt(signal.firwin(9,6.0e6,fs=fs),1,p); d=np.angle(p)*fs/2/np.pi/1e6
    k=np.arange(len(d)); D=20
    c=signal.lfilter(signal.firwin(2*D+1,0.6e6,fs=fs),1,d*np.exp(-2j*np.pi*FSC/fs*k))[D:]
    st=ph+np.arange(n)*L
    b=np.array([c[int(s+90):int(s+118)].mean() for s in st])            # burst phasor per line
    # reference: -(b_n + b_n-1) points along +U (burst = 180 +- 45 deg); smooth over lines
    ssum=b.copy(); ssum[1:]+=b[:-1]; ssum[0]+=b[1]
    ref=-signal.lfilter(np.ones(8)/8,1,ssum*np.exp(0j)); ref[:8]=ref[8]
    th=np.angle(ref); sw=np.sign(np.imag(b*np.exp(-1j*th)))               # +1: burst at +135 (NTSC line), -1: PAL line
    bamp=np.median(np.abs(b)); g=0.15/(bamp+1e-9)/0.7
    xs=np.linspace(10.2e-6*fs,62.2e-6*fs,768)
    U=np.zeros((n,768)); V=np.zeros((n,768))
    for r in range(n):
        q=c[(st[r]+xs).astype(int)]*np.exp(-1j*th[r])
        U[r]=g*q.real*2; V[r]=g*q.imag*2*sw[r]
    U[1:]=(U[1:]+U[:-1])/2; V[1:]=(V[1:]+V[:-1])/2                         # PAL delay line
    yy=np.clip(Y/np.percentile(Y,99.7),0,1)
    def rgb(u,v): return np.clip(np.stack([yy+1.140*v, yy-0.395*u-0.581*v, yy+2.032*u],-1),0,1)
    sat=float(np.sqrt(U**2+V**2)[20:].mean())
    coh2=abs((b[2:]*np.conj(b[:-2])).mean())/np.abs(b[2:]*np.conj(b[:-2])).mean()
    print(f"{f.split('/')[-1]}: burst amp {bamp:.3f} MHz, lag-2 coherence {coh2:.2f}, V switch alternates in {np.mean(sw[1:]!=sw[:-1])*100:.0f}% of lines, mean saturation {sat:.3f}")
    g3=np.repeat(yy[...,None],3,-1)
    im=np.vstack([np.hstack([g3,rgb(U,V)]),np.hstack([rgb(U,-V),rgb(-U,-V)])])
    Image.fromarray((im*255).astype(np.uint8)).resize((768*2//1,n*4),Image.BICUBIC).save(out)
if __name__=="__main__": run(sys.argv[1],sys.argv[2])
