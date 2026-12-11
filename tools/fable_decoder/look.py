import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
fs=P.fs; fl=sys.argv[2:]
fig,ax=plt.subplots(len(fl),4,figsize=(22,3.6*len(fl)))
for i,f in enumerate(fl):
    z=P.load(f)[0 if ':' not in f else 0]
    n=1<<13; m=len(z)//n
    S=(np.abs(np.fft.fftshift(np.fft.fft(z[:m*n].reshape(m,n)*np.hanning(n),axis=1),axes=1))**2).mean(0)
    fr=np.fft.fftshift(np.fft.fftfreq(n,1/fs))/1e6
    ax[i,0].plot(fr,10*np.log10(S+1e-9)); ax[i,0].set_title(f.split('/')[-1]+' spectrum lane0'); ax[i,0].grid()
    s=slice(60000,60000+3000); ax[i,1].plot(z.real[s],lw=.6); ax[i,1].plot(z.imag[s],lw=.6); ax[i,1].plot(np.abs(z[s]),lw=.6); ax[i,1].set_title('I,Q,|z| 3000 samples (3 lines)')
    ax[i,2].hist(z.real,bins=200,log=True); ax[i,2].set_title('hist I')
    d=np.angle(z[1:]*np.conj(z[:-1]))*fs/2/np.pi/1e6
    ax[i,3].plot(d[s],lw=.5); ax[i,3].set_title('inst freq MHz'); ax[i,3].grid()
plt.tight_layout(); plt.savefig(sys.argv[1],dpi=70)
