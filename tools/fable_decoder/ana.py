import sys, numpy as np
fs=15.36e6
def spec(z,name,N=4096):
    segs=z[:len(z)//N*N].reshape(-1,N)*np.hanning(N)
    P=(np.abs(np.fft.fftshift(np.fft.fft(segs,axis=1),axes=1))**2).mean(0)
    fr=np.fft.fftshift(np.fft.fftfreq(N,1/fs))/1e6
    # coarse 0.5MHz bins
    out=[]
    for f0 in np.arange(-7.5,7.6,0.5):
        m=(fr>=f0-0.25)&(fr<f0+0.25)
        out.append(10*np.log10(P[m].mean()))
    out=np.array(out)
    print(f"{name}: n={len(z)} mean=({z.real.mean():.1f},{z.imag.mean():.1f}) rms={np.sqrt((np.abs(z-z.mean())**2).mean()):.1f} max={np.abs(z.real).max():.0f} DCbin={10*np.log10(P[N//2]):.1f} cen={np.sum(fr*P)/P.sum():+.2f}MHz")
    print("   ", " ".join(f"{x:.0f}" for x in out))
for f in sys.argv[1:]:
    v=np.fromfile(f,'<i2').astype(np.float32).reshape(-1,4)
    if 'stream' in f or len(v)<=0: sl=slice(None)
    else: sl=slice(0xA0000//8,None)
    v=v[sl]
    for lane in (0,1):
        z=v[:,2*lane]+1j*v[:,2*lane+1]
        if np.abs(z).max()==0: continue
        spec(z,f.split('/')[-1]+f" L{lane}")
