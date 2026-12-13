import sys,numpy as np
from paldec import *
R='~/Documents/Pedro/goggles3-analog-sdr/results/step7_iq/r4m/'
for name in ('p0c_6','p0c_1','p0c_3'):
  lanes=load(R+name+'.iq'); o=decode(R+name+'.iq',verbose=False)
  for li in (0,1):
    z=lanes[li]
    for N in (0,129,513):
        y=z-z.mean() if N==0 else z-ndimage.uniform_filter1d(z.real,N)-1j*ndimage.uniform_filter1d(z.imag,N)
        beta=(y*y).mean()/(2*(np.abs(y)**2).mean())
        # per-frequency-band image check: correlate band-passed at +f with conj of -f
        y2=y-beta*np.conj(y)
        def q(w):
            p=w[1:]*np.conj(w[:-1]); f=np.angle(p)
            # local roughness: median abs second difference of freq
            return np.median(np.abs(np.diff(f,2)))*fs/2/np.pi/1e6, np.mean(np.abs(np.diff(f,2)))*fs/2/np.pi/1e6
        print(name,li,"N",N,"beta",np.round(beta,3),"rough(med,mean) raw",np.round(q(y),3),"iqcorr",np.round(q(y2),3))
