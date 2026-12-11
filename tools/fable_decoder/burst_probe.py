import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P
from scipy import signal
fs=P.fs; FSC=4.43361875e6
for f in sys.argv[1:]:
    lanes=P.load(f)
    o=P.decode(f,verbose=False); L=o['L']; ph=o['ph']
    p=0
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=z-z.mean(); p=p+z[1:]*np.conj(z[:-1])
    d=np.angle(p)*fs/2/np.pi/1e6
    for fc in (FSC, 3.9e6, 5.0e6, 3.579545e6):
        t=np.arange(len(d))/fs
        bb=d*np.exp(-2j*np.pi*fc*t)
        b=signal.firwin(63,0.5e6,fs=fs); bb=signal.lfilter(b,1,bb)[31:]
        e=np.abs(bb)
        n=int((len(e)-ph-2)/L); W0=int(L)
        E=np.stack([e[int(ph+r*L):int(ph+r*L)+W0] for r in range(n)])
        prof=np.median(E,0)
        us=np.arange(W0)/fs*1e6
        seg=lambda a,b: prof[(us>=a)&(us<b)].mean()
        print(f.split('/')[-1],'fc=%.3f'%(fc/1e6),' sync(1-4us)=%.3f burst(5.6-7.8)=%.3f porch(8.3-9.8)=%.3f active(12-60)=%.3f'%(seg(1,4),seg(5.6,7.8),seg(8.3,9.8),seg(12,60)))
    np.save('resultados/casa1/prof_'+f.split('/')[-1]+'.npy',prof)
