#!/usr/bin/env python3
"""sim_color.py: synthetic PAL colour bars -> FM (6.4 MHz/V) -> radio filter -> noise -> col.decode_color.
Checks hue/saturation of each bar. Tuning "as recorded" (blank at -4.8 MHz) and "centred" (blank at -2.3 MHz)."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, col
from scipy import signal
fs=15.36e6; OS=4; fh=fs*OS; FSC=col.FSC; L=983.04; KV=6.4e6
BARS=[(.75,.75,.75),(.75,.75,0),(0,.75,.75),(0,.75,0),(.75,0,.75),(.75,0,0),(0,0,.75),(.25,.25,.25)]
NAMES=['white','yellow','cyan','green','magenta','red','blue','gray']
def yuv(r,g,b):
    y=.299*r+.587*g+.114*b; return y,0.493*(b-y),0.877*(r-y)
def make(NL=170,f_blank=-4.8e6,bw=5.0e6,snr_db=27,nlanes=2,seed=1,foff=40.0,ph0=1.0,sag=0.0,taps=255):
    rng=np.random.default_rng(seed)
    Lh=L*OS; n=int(NL*Lh); t=np.arange(n)/fh; x=(np.arange(n)%Lh)/fh*1e6; line=(np.arange(n)//Lh).astype(int)
    v=np.zeros(n); v[x<4.7]=-0.3
    w=2*np.pi*(FSC+foff)*t+ph0
    sw=np.where(line%2==0,1.0,-1.0)
    bz=(x>5.6)&(x<7.85); v[bz]+=0.15*np.sin(w[bz]+np.pi-sw[bz]*np.pi/4)        # burst at +135 deg on +V lines, 225 on -V lines
    a0,a1=10.5,62.0; bi=np.clip(((x-a0)/(a1-a0)*8).astype(int),0,7); act=(x>a0)&(x<a1)
    Y=np.zeros(n);U=np.zeros(n);V=np.zeros(n)
    for i,c in enumerate(BARS):
        y,u,vv=yuv(*c); m=act&(bi==i); Y[m]=y;U[m]=u;V[m]=vv
    lp=signal.firwin(61,1.3e6,fs=fh); U=signal.fftconvolve(U,lp,'same'); V=signal.fftconvolve(V,lp,'same')
    v+=0.7*(Y+U*np.sin(w)+sw*V*np.cos(w))
    v=signal.fftconvolve(v,signal.firwin(41,5.5e6,fs=fh),'same')
    # sag: the blank level sinks along the capture (AC coupling of the transmitter), in Hz at the last line
    z=np.exp(2j*np.pi*np.cumsum(f_blank-sag*np.clip((line-NL*0.4)/(NL*0.2),0,1)+KV*v)/fh)
    h=signal.firwin(taps,bw,fs=fh); z=signal.fftconvolve(z,h,'same')[::OS]
    lanes=[60*(z+(rng.standard_normal(len(z))+1j*rng.standard_normal(len(z)))*10**(-snr_db/20)/np.sqrt(2)) for _ in range(nlanes)]
    return lanes,dict(L=L,ph=0.0,n=NL-1)
def check(name,**kw):
    lanes,g=make(**kw); U,V,i=col.decode_color(lanes,g['L'],g['ph'],g['n']); U,V=col.pal_avg(U,V)
    xs=np.linspace(10.2,62.2,P.W); a0,a1=10.5,62.0
    print(f"{name}: drift {i['drift']:.0f} Hz, burst amp {i['amp']:.3f}, q {i['q']:.2f}, ortho {i['ortho']:.2f}, burst lines normal/inverted/unused {i['n_norm']}/{i['n_inv']}/{g['n']-i['n_norm']-i['n_inv']}")
    errs=[]
    for b,(c,nm) in enumerate(zip(BARS,NAMES)):
        lo=a0+(a1-a0)*(b+0.3)/8; hi=a0+(a1-a0)*(b+0.7)/8; m=(xs>lo)&(xs<hi)
        u=U[10:,m]; v=V[10:,m]; y,tu,tv=yuv(*c)
        mu,mv=u.mean(),v.mean(); sat_t=np.hypot(tu,tv); sat=np.hypot(mu,mv)
        dh=np.degrees(np.angle((mu+1j*mv)*np.conj(tu+1j*tv))) if sat_t>0.01 else 0
        if sat_t>0.01: errs.append(abs(dh))
        print(f"   {nm:8s} true U {tu:+.2f} V {tv:+.2f} | got U {mu:+.2f} V {mv:+.2f} | hue err {dh:+5.0f} deg, sat x{sat/(sat_t+1e-9) if sat_t>0.01 else 0:4.2f}, noise rms {np.hypot(u.std(),v.std())/1.414:.3f}")
    print(f"   worst hue error {max(errs):.0f} deg")
if __name__=="__main__":
    check("AS RECORDED (blank -4.8 MHz), 2 lanes, SNR 27 dB")
    check("AS RECORDED, 2 lanes, SNR 12 dB",snr_db=12)
    check("AS RECORDED, 2 lanes, SNR 9 dB",snr_db=9)
    check("AS RECORDED, 1 lane, SNR 9 dB",nlanes=1,snr_db=9)
    check("CENTRED (blank -2.3 MHz), 2 lanes, SNR 9 dB",f_blank=-2.3e6,snr_db=9)
    check("3.3 MHz LOWER (blank -3.3 MHz, white +1.2), 2 lanes, SNR 9 dB",f_blank=-3.3e6,snr_db=9)
    check("SHARP FILTER + SAG 0.3 MHz (burst inverted in the lower lines), 2 lanes, SNR 12 dB",f_blank=-4.85e6,sag=0.3e6,taps=1023,snr_db=12)
    check("same, 1 lane, SNR 9 dB",f_blank=-4.85e6,sag=0.3e6,taps=1023,snr_db=9,nlanes=1)
    check("same, only lower lines (all inverted)",f_blank=-5.15e6,sag=0.0,taps=1023,snr_db=12)
