import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy import signal
ref=np.load('resultados/casa1/ref_field.npy'); R=fd2.R
files=[R+'r4m/p0c_1.iq',R+'r4m/p0c_3.iq',R+'r4m/p0c_2.iq',R+'r4m/p0c_4.iq']
fr=110
fig,ax=plt.subplots(len(files),2,figsize=(20,4*len(files)))
for j,f in enumerate(files):
    o=fd2.decode(f); s=fd2.score(o['img'],ref,o['vs'],o['rv'])
    n=o['R'].shape[0]; rows=(np.arange(n)+s['off'])%312; k=np.where(rows==fr)[0]
    if len(k)==0: k=[n//2]
    k=k[0]; i0=int(o['ph']+k*o['L'])
    for ln in (0,1):
        z=P.load(f)[ln]; z=z-z.mean(); seg=z[i0:i0+1100]
        if np.abs(seg).max()==0: continue
        f_,t_,S=signal.spectrogram(seg,fs=P.fs/1e6,window='hann',nperseg=48,noverlap=44,nfft=256,return_onesided=False)
        S=np.fft.fftshift(S,axes=0); f_=np.fft.fftshift(f_)
        ax[j,ln].imshow(10*np.log10(S+1e-6),aspect='auto',origin='lower',extent=[0,1100,f_[0],f_[-1]],vmin=10*np.log10(S.max())-35,vmax=10*np.log10(S.max()))
        ax[j,ln].set_title(f"{f.split('/')[-1]} lane{ln} field row {rows[k]} corr={s['corr']:.2f}")
plt.tight_layout(); plt.savefig('resultados/casa1/spec_line.png',dpi=60)
