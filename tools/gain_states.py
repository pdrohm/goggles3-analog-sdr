#!/usr/bin/env python3
"""gain_states.py: for each Sparrow2 ring dump give rms, peak, clip %, rho (I/Q impropriety),
carrier offset, occupied band and the gain state (low / mid / high).
usage: gain_states.py file.iq ...        (ring dumps: 4 x int16 per step, skip 0xA0000 bytes)
       gain_states.py --stream f.bin     (1 lane, 2 x int16 per step: timeline, 1 ms blocks)
"""
import sys, numpy as np
fs=15.36e6
def stats(z):
    z0=z-z.mean()
    pw=(np.abs(z0)**2).mean(); rms=np.sqrt(pw)
    pk=max(np.abs(z.real).max(),np.abs(z.imag).max())
    clip=((np.abs(z.real)>=2040)|(np.abs(z.imag)>=2040)).mean()*100
    rho=abs((z0*z0).mean())/pw if pw>0 else 0
    p=z0[1:]*np.conj(z0[:-1]); fc=np.angle(p.sum())*fs/2/np.pi/1e6
    n=1<<14; m=len(z0)//n
    S=(np.abs(np.fft.fftshift(np.fft.fft(z0[:m*n].reshape(m,n)*np.hanning(n),axis=1),axes=1))**2).mean(0)
    f=np.fft.fftshift(np.fft.fftfreq(n,1/fs))/1e6
    c=np.cumsum(S)/S.sum(); lo=f[np.searchsorted(c,0.05)]; hi=f[np.searchsorted(c,0.95)]
    return rms,pk,clip,rho,fc,lo,hi
def state(rms):
    return 'low' if rms<12 else ('mid' if rms<90 else 'high')
if __name__=="__main__":
    a=sys.argv[1:]
    if a and a[0]=='--stream':
        for f in a[1:]:
            v=np.fromfile(f,'<i2').astype(np.float32).reshape(-1,2); z=v[:,0]+1j*v[:,1]
            B=15360; nb=len(z)//B
            r=np.array([np.sqrt((np.abs(z[i*B:(i+1)*B]-z[i*B:(i+1)*B].mean())**2).mean()) for i in range(nb)])
            st=np.array([state(x) for x in r]); print(f, 'blocks(1ms)=',nb)
            i=0
            while i<nb:
                j=i
                while j<nb and st[j]==st[i]: j+=1
                print(f"  {i:4d}..{j-1:4d} ms  {st[i]:4s} dur={j-i:4d} ms  rms med={np.median(r[i:j]):7.1f}")
                i=j
        sys.exit()
    print(f"{'file':28s} lane   rms    peak clip%   rho   fc(MHz)  band5-95%(MHz)  state")
    for f in a:
        v=np.fromfile(f,'<i2').astype(np.float32)
        if len(v)%4 or len(v)*2<0xA0000+1000: continue
        v=v.reshape(-1,4)[0xA0000//8:]
        for ln in (0,1):
            z=v[:,2*ln]+1j*v[:,2*ln+1]
            if np.abs(z).max()==0: continue
            rms,pk,clip,rho,fc,lo,hi=stats(z)
            print(f"{'/'.join(f.split('/')[-2:]):28s} {ln}  {rms:7.1f} {pk:6.0f} {clip:5.2f} {rho:6.3f} {fc:7.2f}  {lo:6.2f}..{hi:5.2f}   {state(rms)}")
