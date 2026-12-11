import sys, numpy as np
from scipy import signal
from PIL import Image
fs=15.36e6
def load_ring(f):
    v=np.fromfile(f,'<i2').astype(np.float32).reshape(-1,4)[0xA0000//8:]
    return [v[:,0]+1j*v[:,1], v[:,2]+1j*v[:,3]]
def fmdemod(lanes, bw=2.5e6):
    p=0
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=z-z.mean()
        p=p+z[1:]*np.conj(z[:-1])
    b=signal.firwin(15,bw,fs=fs)
    p=signal.filtfilt(b,1,p)
    return np.angle(p)*fs/(2*np.pi)/1e6, np.abs(p)
def est_L(d):
    x=d-d.mean(); n=len(x); best=None
    k0=int(40*976.2); ks=np.arange(k0-60,k0+60)
    ac=np.array([np.dot(x[:-k],x[k:]) for k in ks]); i=ac.argmax()
    if 0<i<len(ac)-1:
        y0,y1,y2=ac[i-1:i+2]; off=0.5*(y0-y2)/(y0-2*y1+y2)
    else: off=0
    return (ks[i]+off)/40
def raster(d,L,W=976):
    n=int((len(d)-2)/L); out=np.empty((n,W),np.float32); xi=np.arange(len(d))
    for r in range(n):
        out[r]=np.interp(r*L+np.arange(W)*L/W, xi, d)
    return out
if __name__=="__main__":
    f=sys.argv[1]; lane=sys.argv[2]; out=sys.argv[3]
    lanes=load_ring(f)
    if lane!='mrc': lanes=[lanes[int(lane)]]
    d,a=fmdemod(lanes)
    L=est_L(d); print("L=",L)
    R=raster(d,L); A=raster(a,L)
    lo,hi=np.percentile(R,[2,99.5])
    img=np.clip((R-lo)/(hi-lo),0,1)*255
    A=np.clip(A/np.percentile(A,99),0,1)*255
    Image.fromarray(np.vstack([img,A]).astype(np.uint8)).save(out)
