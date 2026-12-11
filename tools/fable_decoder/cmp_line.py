import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from scipy import signal
ref=np.load('resultados/casa1/ref_field.npy')
R=fd2.R; files=[R+'r4m/p0c_1.iq',R+'r4m/p0c_2.iq',R+'r4m/p0c_3.iq',R+'r4m/p04_2.iq']
rowsel=[60,110,200]
fig,ax=plt.subplots(len(rowsel)*2,len(files),figsize=(6*len(files),3*2*len(rowsel)))
for j,f in enumerate(files):
    o=fd2.decode(f,bw=5.5e6,nt=15,notch=False); s=fd2.score(o['img'],ref,o['vs'],o['rv'])
    n=o['R'].shape[0]; rows=(np.arange(n)+s['off'])%312
    for i,fr in enumerate(rowsel):
        k=np.where(rows==fr)[0]
        if len(k)==0: continue
        k=k[0]
        ax[2*i,j].plot(o['R'][k],lw=.6); ax[2*i,j].set_ylim(-8,8); ax[2*i,j].grid(); ax[2*i,j].set_title(f"{f.split('/')[-1]} field row {fr} freq MHz (5.5MHz lpf)")
        ax[2*i+1,j].plot(o['A'][k],lw=.6); ax[2*i+1,j].grid(); ax[2*i+1,j].set_title('amp')
plt.tight_layout(); plt.savefig('resultados/casa1/cmp_line.png',dpi=60)
