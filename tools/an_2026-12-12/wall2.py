import sys,numpy as np
p=np.fromfile(sys.argv[1]+'.pix',dtype=np.float32).reshape(-1,640); r=np.loadtxt(sys.argv[1]+'.rows')[:len(p)]
sel=(r[:,4]==1)&(r[:,2]>=28)&(r[:,2]<=55)
w=p[sel][:,330:458]; w=w-w.mean(1,keepdims=True)
P=(np.abs(np.fft.rfft(w*np.hanning(128),axis=1))**2).mean(0); f=np.fft.rfftfreq(128,1/12.3077)
tot=(w**2).mean()
sh=lambda a,b: P[(f>=a)&(f<b)].sum()/P.sum()
print("%-10s rows %d wall rms %.3f MHz | rms in 0.3-1: %.3f  1-1.5: %.3f  1.5-2.6: %.3f  2.6+: %.3f"%(sys.argv[1],len(w),np.sqrt(tot),*(np.sqrt(tot*sh(a,b)) for a,b in ((0.3,1),(1,1.5),(1.5,2.6),(2.6,9)))))
