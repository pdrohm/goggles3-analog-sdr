# click eliminator prototype on the phase-step stream (offline, numpy)
import sys,struct,numpy as np
from scipy.signal import firwin,lfilter
src,dst=sys.argv[1],sys.argv[2]; W=int(sys.argv[3]); T=float(sys.argv[4])
f=bytearray(open(src,'rb').read()); p=0; ncl=0; ntot=0
lp=firwin(15,2.0/7.68); D=7
while p+64<=len(f):
    hd=struct.unpack('<16I',f[p:p+64])
    if hd[0]!=0xf8a55a8f: p+=4; continue
    n=hd[3]; x=np.frombuffer(f,dtype=np.int8,count=n,offset=p+64).astype(np.int32)
    x=((x+32+128)%256)-128-32                     # unwrap as the decoder does (-160..95)
    xf=x.astype(np.float64)
    med=np.median(np.stack([np.roll(xf,k) for k in range(-6,7,2)]),axis=0)   # robust local frequency (13-sample span)
    e=xf-med
    S=np.convolve(e,np.ones(W),'same')
    a=np.abs(S); pk=(a>T)&(a>=np.roll(a,1))&(a>np.roll(a,-1))
    idx=np.where(pk)[0]; y=x.copy()
    for i in idx:
        lo=max(0,i-W//2); hi=min(n,i+W//2+1); s=np.sign(S[i])
        # put the samples of the window back on the local frequency, keep the rest of the area (S - 256 s)
        rest=(S[i]-256*s)/(hi-lo)
        y[lo:hi]=np.round(med[lo:hi]+rest).astype(np.int32)
    ncl+=len(idx); ntot+=n
    f[p+64:p+64+n]=(((y+128)%256)-128).astype(np.int8).tobytes(); p+=64+n
open(dst,'wb').write(bytes(f)); print(dst,"clicks fixed: %d = %.3f %% of samples"%(ncl,100*ncl/ntot))
