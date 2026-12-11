#!/usr/bin/env python3
"""col.py: PAL colour decoder prototype v2 (offline).
 - I/Q image correction per lane (kills the 2*fc beat that lands in the chroma band)
 - burst lock over the whole capture (crystal: phase = p0 + drift*line), not line by line
 - chroma low-pass 0.35 MHz, PAL line averaging, chroma off in highlights
Returns Y,U,V on the 640 px grid plus lock quality."""
import sys, os, numpy as np
sys.path.insert(0,os.path.dirname(__file__)); import paldec as P, fd2
from scipy import signal
fs=P.fs; FSC=4.43361875e6
def iqfix(z):
    al=(z*z).mean()/(2*(np.abs(z)**2).mean()); return z-al*np.conj(z)
def dchp(z,fc=100e3):
    """one-pole high-pass: removes the slow-moving DC spur of the radio (its beat with the carrier lands at |fc| = 3..5 MHz)"""
    if not fc: return z
    k=1-np.exp(-2*np.pi*fc/fs); return z-signal.lfilter([k],[1,-(1-k)],z)
DCHP=100e3
FCTL=5.4e6
BUMP_LO=0.25; BUMP_HI=0.6
FD_FIX=None      # Hz: known offset of the camera crystal (learned over many captures); None = search in each capture
def disc(lanes,iq=False):
    p=0
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=dchp(z-z.mean(),DCHP)
        if iq: z=iqfix(z)
        p=p+z[1:]*np.conj(z[:-1])
    p=signal.filtfilt(signal.firwin(9,6.0e6,fs=fs),1,p)
    return np.angle(p)*fs/2/np.pi/1e6
def chroma_bb(d,bw=0.35e6,nt=61):
    k=np.arange(len(d)); h=signal.firwin(nt,bw,fs=fs)
    return signal.fftconvolve(d*np.exp(-2j*np.pi*FSC/fs*k),h,'same')
def burst_lock(c,L,ph,n,lp=None,b0=90,b1=118,fmax=150.0):
    """Burst lock over the whole capture (crystal: phase = p0 + drift*line).
    lp = low-passed frequency (MHz). When the carrier on the back porch is weaker than the burst sideband
    (porch on the filter skirt) the discriminator is captured by the sideband: the mean frequency in the burst
    window jumps up and the burst comes out INVERTED. Such lines are used with the sign changed; lines in between
    are not used."""
    b=np.array([c[int(ph+i*L+b0):int(ph+i*L+b1)].mean() for i in range(n)]); i=np.arange(n)
    w=np.ones(n)
    if lp is not None:
        bump=np.array([lp[int(ph+i_*L+b0):int(ph+i_*L+b1)].mean()-lp[int(ph+i_*L+125):int(ph+i_*L+140)].mean() for i_ in range(n)])
        gb=np.abs(bump)<=3.0
        bump=signal.medfilt(np.where(gb,bump,0),9)   # the inversion changes slowly down the field
        w=np.where(bump<BUMP_LO,1.0,np.where(bump>BUMP_HI,-1.0,0.0))
        w[~gb]=0                                    # V-sync lines and other garbage
    bw_=b*w; best=(-1,)
    for fd in (np.arange(-fmax,fmax+1,2.0) if FD_FIX is None else [FD_FIX]):
        r=np.exp(-2j*np.pi*fd*64e-6*i); e=(bw_*r)[0::2].sum(); o=(bw_*r)[1::2].sum()
        m=abs(e)**2+abs(o)**2
        if m>best[0]: best=(m,fd,e,o)
    m,fd,e,o=best
    s=1 if np.imag(o*np.conj(e))>0 else -1          # o leads e by 90 -> odd lines carry the -V burst, even lines +V
    eb=e/(abs(e)+1e-12); ob=o/(abs(o)+1e-12); mid=eb+ob; mid/=abs(mid)+1e-12
    th0=np.angle(-mid)                               # +U axis at line 0 (in LO phase)
    th=th0+2*np.pi*fd*64e-6*i
    sw=np.where(i%2==0,s,-s).astype(float)           # +1 on lines with burst at +135
    nu=max(1,int((w!=0).sum())); amp=(abs(e)+abs(o))/nu
    # amplitude from the normal (not inverted) lines only: the inverted ones are not linear
    good=w>0
    if good.sum()>=8:
        r=np.exp(-2j*np.pi*fd*64e-6*i); amp=(abs((b*r)[good&(i%2==0)].sum())+abs((b*r)[good&(i%2==1)].sum()))/good.sum()
    noise=np.sqrt(np.mean(np.abs(b[w!=0])**2)) if nu>1 else 1.0
    q=np.sqrt(m/nu)/(noise*np.sqrt(nu)+1e-12)
    ortho=abs(np.sin(np.angle(o*np.conj(e))))
    return th,sw,dict(drift=fd,amp=amp,q=q,ortho=ortho,b=b,w=w,n_norm=int((w>0).sum()),n_inv=int((w<0).sum()))
def decode_color(lanes,L,ph,n,iq=False,bw=0.35e6,x0=None):
    d=disc(lanes,iq); c=chroma_bb(d,bw)
    lp=signal.fftconvolve(d,signal.firwin(31,1.0e6,fs=fs),'same')
    th,sw,info=burst_lock(c,L,ph,n,lp)
    xs=np.linspace(10.2e-6*fs,62.2e-6*fs,P.W) if x0 is None else x0
    g=0.15/0.7/(info['amp']+1e-9)                   # burst = 0.15 V, white = 0.7 V
    U=np.zeros((n,P.W),np.float32); V=np.zeros((n,P.W),np.float32)
    for r in range(n):
        q=c[(ph+r*L+xs).astype(int)]*np.exp(-1j*th[r])*g
        U[r]=q.real; V[r]=q.imag*sw[r]
    info['d']=d
    # control band (no chroma there): same filter at 5.4 MHz. Tells how much broadband junk (noise, edges) is in the chroma band
    k=np.arange(len(d)); cx=signal.fftconvolve(d*np.exp(-2j*np.pi*FCTL/fs*k),signal.firwin(61,bw,fs=fs),'same')
    X=np.zeros((n,P.W),np.float32)
    for r in range(n): X[r]=np.abs(cx[(ph+r*L+xs).astype(int)])*g
    info['X']=X
    return U,V,info
def pal_avg(U,V):
    U=U.copy(); V=V.copy(); U[1:]=(U[1:]+U[:-1])/2; V[1:]=(V[1:]+V[:-1])/2; return U,V
def rgb(y,u,v):
    return np.clip(np.stack([y+1.140*v, y-0.395*u-0.581*v, y+2.032*u],-1),0,1)
if __name__=="__main__":
    for f in fd2.MID:
        o=fd2.decode(f); n=o['img'].shape[0]
        for iq in (False,):
            U,V,i=decode_color(P.load(f),o['L'],o['ph'],n,iq=iq)
            print(f"{f.split('/')[-1]:10s} iq={int(iq)} drift {i['drift']:5.0f} Hz amp {i['amp']:.3f} q {i['q']:.2f} ortho {i['ortho']:.2f} lines normal/inverted {i['n_norm']}/{i['n_inv']} | mean U {U[20:].mean():+.3f} V {V[20:].mean():+.3f} | rms U {U[20:].std():.3f} V {V[20:].std():.3f}")
