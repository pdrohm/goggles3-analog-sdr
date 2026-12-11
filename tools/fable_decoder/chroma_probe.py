import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P
from scipy import signal
fs=P.fs
for f in sys.argv[1:]:
    lanes=P.load(f)
    p=0
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=z-z.mean(); p=p+z[1:]*np.conj(z[:-1])
    d=np.angle(p)*fs/2/np.pi/1e6
    # spectrum of raw demod
    n=1<<15; m=len(d)//n
    S=(np.abs(np.fft.rfft((d[:m*n].reshape(m,n)-d.mean())*np.hanning(n),axis=1))**2).mean(0)
    fr=np.fft.rfftfreq(n,1/fs)/1e6
    def band(a,b): return 10*np.log10(S[(fr>=a)&(fr<b)].mean())
    print(f.split('/')[-1],'dB: 0.1-1:%.1f 1-2:%.1f 2-3:%.1f 3-4:%.1f 4.2-4.3:%.1f 4.38-4.48:%.1f 4.6-4.7:%.1f 5-6:%.1f 6-7.5:%.1f'%(
        band(.1,1),band(1,2),band(2,3),band(3,4),band(4.2,4.3),band(4.38,4.48),band(4.6,4.7),band(5,6),band(6,7.5)))
    pk=np.argsort(S[fr>1.5])[-6:]; print('   peaks MHz:',np.round(fr[fr>1.5][pk],4), np.round(10*np.log10(S[fr>1.5][pk]),1))
