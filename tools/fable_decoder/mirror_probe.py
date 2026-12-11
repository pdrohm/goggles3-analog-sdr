import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P
from scipy import signal
fs=P.fs
np.set_printoptions(linewidth=200,precision=3,suppress=True)
h=signal.firwin(101,2.2e6,fs=fs); k=np.arange(101)-50
hn=h*np.exp(-2j*np.pi*3.3e6/fs*k); hp=h*np.exp(+2j*np.pi*3.3e6/fs*k)
for f in sys.argv[1:]:
    for ln,z in enumerate(P.load(f)):
        if np.abs(z).max()==0: continue
        z=z-z.mean()
        N=np.convolve(z,hn,'same'); Pp=np.convolve(z,hp,'same')
        g=(Pp*N).sum()/np.sqrt((np.abs(Pp)**2).sum()*(np.abs(N)**2).sum())
        al=(Pp*N).sum()/(np.abs(N)**2).sum()
        B=8192; nb=len(z)//B
        ab=[(Pp[i*B:(i+1)*B]*N[i*B:(i+1)*B]).sum()/(np.abs(N[i*B:(i+1)*B])**2).sum() for i in range(nb)]
        # amplitude dependence
        a=np.abs(N); q=np.quantile(a,[.25,.5,.75]); 
        ad=[]
        for lo,hi in [(0,q[0]),(q[0],q[1]),(q[1],q[2]),(q[2],1e9)]:
            m=(a>=lo)&(a<hi); ad.append(abs((Pp[m]*N[m]).sum()/(np.abs(N[m])**2).sum()))
        print(f.split('/')[-1],ln,'P/N power dB %.1f'%(10*np.log10((np.abs(Pp)**2).sum()/(np.abs(N)**2).sum())),'coh |g|=%.3f alpha=%.3f ang %.0f'%(abs(g),abs(al),np.degrees(np.angle(al))),'| per-block |a|:',np.abs(ab)[:8],'ang',np.degrees(np.angle(ab))[:8].round(0),'| by amp quartile',np.array(ad))
