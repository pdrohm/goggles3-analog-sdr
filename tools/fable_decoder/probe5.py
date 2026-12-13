import sys,numpy as np
from paldec import *
R='~/Documents/Pedro/goggles3-analog-sdr/results/step7_iq/r4m/'
for name in ('p0c_6','p0c_3'):
  lanes=load(R+name+'.iq')
  for li in (0,1):
    z=lanes[li]; y=z-ndimage.uniform_filter1d(z.real,257)-1j*ndimage.uniform_filter1d(z.imag,257)
    print(name,li,"I rms %.1f Q rms %.1f IQcorr %.3f"%(y.real.std(),y.imag.std(),np.corrcoef(y.real,y.imag)[0,1]), "kurt I %.2f Q %.2f"%( (y.real**4).mean()/y.real.var()**2,(y.imag**4).mean()/y.imag.var()**2))
    res=[]
    for c in np.arange(-0.4,0.41,0.1):
        w=y-c*np.conj(y); f=np.angle(w[1:]*np.conj(w[:-1]))
        res.append((round(c,1),round(np.mean(np.abs(np.diff(f,2)))*fs/2/np.pi/1e6,2)))
    print("   ",res)
    # image by band: power at +f vs coherence with conj at -f
    n=256; segs=y[:len(y)//n*n].reshape(-1,n)*np.hanning(n); F=np.fft.fft(segs,axis=1)
    k=np.arange(1,n//2)
    num=(F[:,k]*F[:,-k]).mean(0); pp=(np.abs(F[:,k])**2).mean(0); pm=(np.abs(F[:,-k])**2).mean(0)
    coh=np.abs(num)/np.sqrt(pp*pm)
    for kk in range(8,128,16): print(f"    f=±{kk*fs/n/1e6:.1f}MHz P+={10*np.log10(pp[kk-8:kk+8].mean()):.0f} P-={10*np.log10(pm[kk-8:kk+8].mean()):.0f} coh={coh[kk-8:kk+8].mean():.2f}")
