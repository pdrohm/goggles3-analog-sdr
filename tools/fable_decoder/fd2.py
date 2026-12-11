#!/usr/bin/env python3
"""fd2: test bench. Decode captures with different front-ends and score each against the
reference field (median of the good mid-gain captures; the scene is static)."""
import sys, os, numpy as np
sys.path.insert(0,os.path.dirname(__file__)); import paldec as P
from scipy import signal
fs=P.fs; W=P.W; NF=312
R='resultados/passo7_iq/'
MID=[R+'r4m/p0c_1.iq',R+'r4m/p0c_5.iq',R+'r4m/p04_1.iq',R+'r4m/p08_2.iq',R+'raw/r_04_1.iq',R+'raw/r_0c_1.iq']
def cfir(nt,f_lo,f_hi):
    """complex band-pass f_lo..f_hi (Hz)"""
    h=signal.firwin(nt,(f_hi-f_lo)/2,fs=fs); k=np.arange(nt)-(nt-1)/2
    return h*np.exp(2j*np.pi*(f_lo+f_hi)/2/fs*k)
def frontend(lanes,pre=None,bw=3.0e6,nt=21,notch=True,iqc=False,limit=False):
    p=0
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=z-z.mean()
        if iqc:
            al=(z*z).mean()/(2*(np.abs(z)**2).mean()); z=z-al*np.conj(z)
        if pre is not None: z=np.convolve(z,pre,'same')
        pp=z[1:]*np.conj(z[:-1])
        if limit: pp=pp/(np.abs(pp)+1e-3)*np.sqrt(np.abs(pp)).mean()
        p=p+pp
    if bw:
        b=signal.firwin(nt,bw,fs=fs); p=signal.filtfilt(b,1,p)
    d=np.angle(p)*fs/(2*np.pi)/1e6
    if notch:
        bn,an=signal.iirnotch(2.066e6,12,fs=fs); d=signal.filtfilt(bn,an,d)
    return d.astype(np.float32), np.sqrt(np.abs(p)).astype(np.float32)
def decode(f,lane='mrc',**kw):
    lanes=P.load(f)
    if lane!='mrc': lanes=[lanes[int(lane)]]
    d,a=frontend(lanes,**kw)
    S=P.STD['PAL']
    L,ph,c=P.hsync_fit(a,S['L']); mode='amp'
    ph=(ph-36)%L
    W0=int(round(L)); Rr=P.raster(d,L,ph,W0); A=P.raster(a,L,ph,W0)
    o=dict(std='PAL',S=S,L=L,ph=ph,R=Rr,A=A,d=d,a=a,mode=mode,c=c/np.median(a))
    sc,rv=P.find_vsync_row(o); img,blank=P.active(o)
    o.update(vs=sc,rv=rv,img=img,blank=blank)
    return o
def build_ref(**kw):
    cube=np.full((len(MID),NF,W),np.nan,np.float32)
    for i,f in enumerate(MID):
        o=decode(f,**kw)
        assert o['vs']>0.5,(f,o['vs'])
        rows=(np.arange(o['img'].shape[0])-o['rv'])%NF; cube[i,rows]=o['img']; cube[i,0]=np.nan
    with np.errstate(all='ignore'): med=np.nanmedian(cube,0)
    return med
def score(img,ref,vs=None,rv=None):
    """align rows (vsync or correlation), return dict(corr, snr_db, off, n)"""
    n=img.shape[0]; have=np.isfinite(ref[:,0]); refz=np.nan_to_num(ref)
    best=(-2,0)
    offs=[(-rv)%NF] if (vs is not None and vs>0.5) else range(NF)
    for off in offs:
        rows=(np.arange(n)+off)%NF; m=have[rows]
        if m.sum()<30: continue
        a=img[m][:,::4]; b=refz[rows[m]][:,::4]
        a=a-a.mean(1,keepdims=True); b=b-b.mean(1,keepdims=True)
        c=(a*b).sum()/np.sqrt((a*a).sum()*(b*b).sum()+1e-9)
        if c>best[0]: best=(c,off)
    off=best[1]; rows=(np.arange(n)+off)%NF; m=have[rows]&(rows>22)&(rows<308)
    a=img[m][:,8:-8].ravel(); b=refz[rows[m]][:,8:-8].ravel()
    A=np.stack([b,np.ones_like(b)],1); g,o0=np.linalg.lstsq(A,a,rcond=None)[0]
    res=a-(g*b+o0); snr=10*np.log10((g*g*b.var())/res.var()) if g>0 else -99
    # robust: fraction of pixels within 15% of white range
    rng=np.percentile(b,99)-np.percentile(b,1)
    ok=(np.abs(res/g) < 0.15*rng).mean() if g>0 else 0
    return dict(corr=np.corrcoef(a,b)[0,1],snr=snr,off=off,n=int(m.sum()),gain=g,ok=ok)
if __name__=="__main__":
    ref=build_ref(); np.save('resultados/casa1/ref_field.npy',ref)
    files=sys.argv[1:]
    for f in files:
        o=decode(f); s=score(o['img'],ref,o['vs'],o['rv'])
        print(f"{'/'.join(f.split('/')[-2:]):22s} c={o['c']:.2f} vs={o['vs']:.2f} corr={s['corr']:.3f} snr={s['snr']:5.1f}dB ok={s['ok']:.2f} gain={s['gain']:.2f} rows={s['n']}")
