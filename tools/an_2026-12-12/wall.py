import sys,numpy as np
p=np.fromfile('base.pix',dtype=np.float32).reshape(-1,640); r=np.loadtxt('base.rows')[:len(p)]
# rows of field rows 30..60 (top of the picture: wall), columns 380..500
sel=(r[:,4]==1)&(r[:,2]>=28)&(r[:,2]<=55)
w=p[sel][:,330:458]; w=w-w.mean(1,keepdims=True)
print("rows",len(w),"rms MHz %.3f"%w.std())
P=(np.abs(np.fft.rfft(w*np.hanning(128),axis=1))**2).mean(0); f=np.fft.rfftfreq(128,1/12.3077)
for i in np.argsort(P[3:])[::-1][:8]+3: print(" %.2f MHz  %.1f dB"%(f[i],10*np.log10(P[i]/P[3:].max())))
tot=P[3:].sum(); print("power share: <1MHz %.2f  1-1.9 %.2f  1.9-2.6 %.2f  2.6-3.6 %.2f >3.6 %.2f"%tuple(P[3:][(f[3:]>=a)&(f[3:]<b)].sum()/tot for a,b in ((0,1),(1,1.9),(1.9,2.6),(2.6,3.6),(3.6,9))))
# line-to-line relation of the 2-2.4 MHz component
F=np.fft.rfft(w*np.hanning(128),axis=1); k=np.argmin(abs(f-2.2)); ph=np.angle(F[1:,k]*np.conj(F[:-1,k])); print("phase step line to line at %.2f MHz: mean vec %.2f ang %.0f deg"%(f[k],abs(np.exp(1j*ph).mean()),np.degrees(np.angle(np.exp(1j*ph).mean()))))
for fq in (1.2,1.65,2.07,2.2,2.4,3.25):
    k=np.argmin(abs(f-fq)); ph=np.angle(F[1:,k]*np.conj(F[:-1,k])); print("  %.2f: coh %.2f ang %.0f"%(f[k],abs(np.exp(1j*ph).mean()),np.degrees(np.angle(np.exp(1j*ph).mean()))))
