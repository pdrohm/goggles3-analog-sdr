# weak-signal test bench: add band-limited complex noise to a phase-stream recording (constant-envelope FM assumed)
import sys,struct,numpy as np
from scipy.signal import firwin,lfilter
src,dst,cnr=sys.argv[1],sys.argv[2],float(sys.argv[3]); nrec=int(sys.argv[4]) if len(sys.argv)>4 else 10**9
f=bytearray(open(src,'rb').read()); rng=np.random.default_rng(1)
h=firwin(41,5.2/7.68)             # radio filter model: +-5.2 MHz
sig=10**(-cnr/20)                 # noise rms (both quadratures together) relative to carrier 1, inside the filter
gain=np.sqrt((h**2).sum())
p=0;k=0;zi=np.zeros(40,complex)
while p+64<=len(f) and k<nrec:
    hd=struct.unpack('<16I',f[p:p+64])
    if hd[0]!=0xf8a55a8f: p+=4; continue
    n=hd[3]; x=np.frombuffer(f,dtype=np.int8,count=n,offset=p+64).astype(np.float64)
    ph=np.cumsum(x)*(2*np.pi/256); z=np.exp(1j*ph)
    w=(rng.standard_normal(n)+1j*rng.standard_normal(n))/np.sqrt(2)
    w,zi=lfilter(h,1,w,zi=zi); w*=sig/gain
    y=z+w; y=np.concatenate([[y[0]*np.exp(-1j*x[0]*2*np.pi/256)],y])
    d=np.angle(y[1:]*np.conj(y[:-1]))*(256/(2*np.pi))
    c=np.round(d).astype(np.int64); c=((c+128)%256-128).astype(np.int8)
    f[p+64:p+64+n]=c.tobytes(); p+=64+n; k+=1
open(dst,'wb').write(bytes(f[:p]))
