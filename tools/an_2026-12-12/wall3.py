import sys,numpy as np
p=np.fromfile('base.pix',dtype=np.float32).reshape(-1,640); r=np.loadtxt('base.rows')[:len(p)]
sel=np.where((r[:,4]==1)&(r[:,2]>=28)&(r[:,2]<=50))[0]
w=p[sel][:,200:456]; w=w-w.mean(1,keepdims=True)
F=np.fft.rfft(w*np.hanning(256),axis=1); P=(abs(F)**2).mean(0); f=np.fft.rfftfreq(256,1/12.3077)
m=(f>0.8)&(f<2.6); idx=np.where(m)[0]
top=idx[np.argsort(P[idx])[::-1][:10]]
print("top bins 0.8-2.6 MHz:",[(round(f[i],3),round(10*np.log10(P[i]/np.median(P[idx])),1)) for i in sorted(top)])
# consecutive lines only
cons=np.where(np.diff(r[sel,0])==1)[0]
for fq in (1.0,1.1,1.18,1.25,1.3,1.4,1.65,2.07,2.37):
    k=np.argmin(abs(f-fq)); z=F[cons+1,k]*np.conj(F[cons,k]); print("  %.2f MHz: line-to-line coherence %.2f angle %4.0f deg"%(f[k],abs(z.sum())/abs(z).sum(),np.degrees(np.angle(z.sum()))))
