import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
from scipy import signal, ndimage
fs=P.fs; FSC=4.43361875e6
np.set_printoptions(linewidth=250,precision=3,suppress=True)
for f in sys.argv[1:]:
    o=fd2.decode(f); L=o['L']; ph=o['ph']
    acc={}
    for ln,z in enumerate(P.load(f)):
        if np.abs(z).max()==0: continue
        z=z-z.mean()
        dc=ndimage.uniform_filter1d(z.real,301)+1j*ndimage.uniform_filter1d(z.imag,301)
        print('  lane',ln,'dc residual rms %.2f  vs signal rms %.1f'%(np.abs(dc).std(),np.abs(z).std()))
        z=z-dc
        p=z[1:]*np.conj(z[:-1]); b=signal.firwin(31,1.5e6,fs=fs); pf=signal.filtfilt(b,1,p)
        phi=np.concatenate([[0],np.cumsum(np.angle(pf))]); r=z*np.exp(-1j*phi); t=np.arange(len(z))
        for fc in (FSC,4.0e6,4.9e6):
            c=r*np.exp(-2j*np.pi*fc/fs*t); bl=signal.firwin(127,0.25e6,fs=fs); c=signal.lfilter(bl,1,c)[63:]
            n=int((len(c)-ph-2)/L)-1; W0=int(L)
            idx=(ph+np.arange(n)[:,None]*L+np.arange(W0)[None,:]).astype(int); C=c[idx]
            bph=C[:,92:116].mean(1)
            d1=bph[1:]*np.conj(bph[:-1]); d2=bph[2:]*np.conj(bph[:-2])
            # active-area lag1/lag2 coherence (static scene)
            a1=(C[1:,200:900]*np.conj(C[:-1,200:900])); a2=(C[2:,200:900]*np.conj(C[:-2,200:900]))
            print(f.split('/')[-1],ln,'fc=%.2f burst amp %.4f lag1 coh %.2f ang %4.0f | lag2 coh %.2f ang %4.0f || active amp %.4f lag1 coh %.2f ang %4.0f lag2 coh %.2f ang %4.0f'%(fc/1e6,np.abs(bph).mean(),abs(d1.mean())/np.abs(d1).mean(),np.degrees(np.angle(d1.mean())),abs(d2.mean())/np.abs(d2).mean(),np.degrees(np.angle(d2.mean())),
              np.abs(C[:,200:900]).mean(),abs(a1.mean())/np.abs(a1).mean(),np.degrees(np.angle(a1.mean())),abs(a2.mean())/np.abs(a2).mean(),np.degrees(np.angle(a2.mean()))))
