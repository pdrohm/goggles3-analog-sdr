import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P
from scipy import signal
fs=P.fs; FSC=4.43361875e6
np.set_printoptions(linewidth=250,precision=2,suppress=True)
for f in sys.argv[1:]:
    lanes=P.load(f)
    o=P.decode(f,verbose=False); L=o['L']; ph=o['ph']
    p=0
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=z-z.mean(); p=p+z[1:]*np.conj(z[:-1])
    d=np.angle(p)*fs/2/np.pi/1e6
    t=np.arange(len(d))/fs
    for fc in (FSC,4.0e6):
        bb=d*np.exp(-2j*np.pi*fc*t)
        b=signal.firwin(41,0.6e6,fs=fs); bb=signal.lfilter(b,1,bb)[20:]
        n=int((len(bb)-ph-2)/L)-1; W0=int(L)
        E=np.stack([bb[int(round(ph+r*L)):int(round(ph+r*L))+W0] for r in range(n)])
        for lag in (1,2):
            num=np.abs((E[lag:]*np.conj(E[:-lag])).sum(0)); den=(np.abs(E[lag:])*np.abs(E[:-lag])).sum(0)
            coh=num/den
            k=15  # ~1us bins
            c=coh[:W0//k*k].reshape(-1,k).mean(1)
            print(f.split('/')[-1],'fc=%.2f lag=%d coh per ~1us from 0H:'%(fc/1e6,lag)); print(c[:16]); print('   active mean %.2f max %.2f'%(c[12:60].mean(),c[12:60].max()))
        amp=np.abs(E).mean(0); a=amp[:W0//15*15].reshape(-1,15).mean(1); print('   amp:',a[:16],' active %.3f'%a[12:60].mean())
