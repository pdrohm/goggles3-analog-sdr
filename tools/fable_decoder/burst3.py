import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
from scipy import signal
fs=P.fs; FSC=4.43361875e6
np.set_printoptions(linewidth=250,precision=3,suppress=True)
for f in sys.argv[1:]:
    o=fd2.decode(f); L=o['L']; ph=o['ph']
    for ln,z in enumerate(P.load(f)):
        if np.abs(z).max()==0: continue
        z=z-z.mean()
        # smooth carrier phase: lowpass the phase trajectory (video below 1.5 MHz)
        p=z[1:]*np.conj(z[:-1]); b=signal.firwin(31,1.5e6,fs=fs); pf=signal.filtfilt(b,1,p)
        dphi=np.angle(pf); phi=np.concatenate([[0],np.cumsum(dphi)])
        r=z*np.exp(-1j*phi)                    # carrier now ~DC, chroma USB at +fsc
        t=np.arange(len(z))
        res=[]
        for fc in (FSC,3.9e6,5.0e6,-FSC):
            c=r*np.exp(-2j*np.pi*fc/fs*t); bl=signal.firwin(63,0.4e6,fs=fs); c=signal.lfilter(bl,1,c)[31:]
            car=signal.lfilter(bl,1,r)[31:]
            n=int((len(c)-ph-2)/L)-1; W0=int(L)
            idx=(ph+np.arange(n)[:,None]*L+np.arange(W0)[None,:]).astype(int)
            C=c[idx]; A=np.abs(car[idx])
            prof=np.median(np.abs(C),0)/np.median(A[:,200:900])
            k=15; pr=prof[:W0//k*k].reshape(-1,k).mean(1)
            res.append((fc,pr,C))
        for fc,pr,C in res: print(f.split('/')[-1],ln,'fc=%+.2f rel amp per ~1us:'%(fc/1e6),pr[:14],'active %.3f'%pr[13:62].mean())
        # burst phasor per line at FSC: window 5.6..7.9us after 0H -> samples 86..121
        C=res[0][2]; bph=C[:,88:120].mean(1)
        d1=bph[1:]*np.conj(bph[:-1]); d2=bph[2:]*np.conj(bph[:-2])
        print('   burst |mean|/mean| lag1 %.2f (ang %.0f)  lag2 %.2f (ang %.0f)   line-to-line angle hist(deg):'%(abs(d1.mean())/np.abs(d1).mean(),np.degrees(np.angle(d1.mean())),abs(d2.mean())/np.abs(d2).mean(),np.degrees(np.angle(d2.mean()))),np.histogram(np.degrees(np.angle(d1)),bins=8,range=(-180,180))[0])
