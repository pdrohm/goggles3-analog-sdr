import sys, numpy as np
from scipy import signal
fs=15.36e6
def load(f,lane=0,cut=True):
    v=np.fromfile(f,'<i2').astype(np.float32).reshape(-1,4)
    if cut: v=v[0xA0000//8:]
    return v[:,2*lane]+1j*v[:,2*lane+1]
def demod(z):
    z=z-z.mean()
    d=np.angle(z[1:]*np.conj(z[:-1]))*fs/(2*np.pi)/1e6
    return d
for a in sys.argv[1:]:
    f,lane=a.split(':'); lane=int(lane)
    if f.endswith('s8_1.iq') or 'data/' in f:
        v=np.fromfile(f,'<i2').astype(np.float32); 
        if 'single' in a or '/s' in f: z=v[0::2]+1j*v[1::2]
        else:
            v=v.reshape(-1,4); z=v[:,2*lane]+1j*v[:,2*lane+1]
    else: z=load(f,lane)
    d=demod(z)
    b=signal.firwin(31,1.0e6,fs=fs)
    dl=signal.lfilter(b,1,d)[31:]
    h,e=np.histogram(dl,bins=np.arange(-7.75,7.76,0.5))
    print(f.split('/')[-1],lane,"amp rms",np.abs(z).std()/np.abs(z).mean().round(2), "freq pct 1,5,25,50,75,95,99:",np.percentile(dl,[1,5,25,50,75,95,99]).round(2))
    print("   hist(-7.5..7.5 step .5) %:"," ".join(f"{x*100/len(dl):.0f}" for x in h))
    # line period autocorr
    x=dl-dl.mean(); 
    ac=[np.dot(x[:-k],x[k:])/np.dot(x,x) for k in (488,976,977,1952,1953)]
    print("   autocorr @488,976,977,1952,1953:",np.round(ac,3))
