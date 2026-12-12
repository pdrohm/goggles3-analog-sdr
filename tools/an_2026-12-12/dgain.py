# chroma gain and phase against the luma level, FM video through a +-5.2 MHz filter, tuned as in the live mode (video -5.1 .. -0.1 MHz)
import numpy as np
from scipy.signal import firwin,lfilter,cheby1,butter
fs=61.44e6; N=1<<16; t=np.arange(N)/fs; fsc=4.43361875e6
dev=3.5e6; f_blank=-3.6e6; A=0.15/0.7*0.5   # chroma amplitude as part of the white span (burst-like, 0.107)
def run(filt,name):
    out=[]
    for Y in np.linspace(0,1.0,11):
        fi=f_blank+dev*(Y+A*np.cos(2*np.pi*fsc*t))
        z=np.exp(2j*np.pi*np.cumsum(fi)/fs)
        y=filt(z)[::4]                               # 15.36 MSPS
        d=np.angle(y[1:]*np.conj(y[:-1]))*15.36e6/(2*np.pi)
        d=d[2000:-2000]; n=np.arange(len(d)); c=(d*np.exp(-2j*np.pi*fsc*n/15.36e6)).mean()*2/(dev*A)
        out.append((Y,abs(c),np.degrees(np.angle(c))))
    g0=out[0][1]; p0=out[0][2]
    print(name); print("  luma   chroma gain (burst level = 1)   hue shift deg")
    for Y,g,p in out: print("  %.1f     x%.2f                      %+5.1f"%(Y,g/g0,((p-p0+180)%360)-180))
h=firwin(129,5.2e6/(fs/2)); run(lambda z:lfilter(h,1,z),"linear-phase FIR +-5.2 MHz (sharp)")
b,a=butter(5,5.2e6/(fs/2)); run(lambda z:lfilter(b,a,z),"Butterworth order 5, +-5.2 MHz (analog-like phase)")
b,a=cheby1(5,0.5,5.0e6/(fs/2)); run(lambda z:lfilter(b,a,z),"Chebyshev order 5")
