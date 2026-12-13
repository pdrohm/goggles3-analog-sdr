import numpy as np
from paldec import *
R='~/Documents/Pedro/goggles3-analog-sdr/results/step7_iq/r4m/'
lanes=load(R+'p0c_1.iq'); p=0
for z in lanes:
    z=z-z.mean(); p=p+z[1:]*np.conj(z[:-1])
d=np.angle(p)*fs/2/np.pi/1e6
f,P=signal.welch(d,fs=fs,nperseg=4096)
Pd=10*np.log10(P); pk=signal.find_peaks(Pd,prominence=8)[0]; pk=pk[f[pk]>0.3e6]
pk=pk[np.argsort(Pd[pk])[::-1][:10]]
print("video spectrum peaks:",sorted([(round(f[i]/1e6,3),round(Pd[i],1)) for i in pk]))
print("floor by MHz:",[round(Pd[(f>=a*1e6)&(f<(a+1)*1e6)].mean(),1) for a in range(7)])
