#!/usr/bin/env python3
"""fable_decoder: robust offline FM-CVBS (PAL/NTSC) decoder for Sparrow2 ring dumps.
usage: paldec.py out_prefix file.iq[:lane] ...   (lane = mrc|0|1, default mrc)
"""
import sys, numpy as np
from scipy import signal, ndimage
from PIL import Image
fs=15.36e6
STD={'PAL':dict(L=fs*64e-6,nl=625,act=288,f1=23,f2=336,v2=313),
     'NTSC':dict(L=fs/15734.264,nl=525,act=240,f1=21,f2=284,v2=263)}
W=768
def load(f,ring=True):
    v=np.fromfile(f,'<i2').astype(np.float32)
    if ring:
        v=v.reshape(-1,4)[0xA0000//8:]
        return [v[:,0]+1j*v[:,1], v[:,2]+1j*v[:,3]]
    v=v.reshape(-1,2); return [v[:,0]+1j*v[:,1]]
def fmdemod(lanes,bw=3.0e6,nt=21):
    p=0
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=z-z.mean()
        p=p+z[1:]*np.conj(z[:-1])
    b=signal.firwin(nt,bw,fs=fs)
    p=signal.filtfilt(b,1,p)
    d=np.angle(p)*fs/(2*np.pi)/1e6
    for fn in NOTCH:
        bn,an=signal.iirnotch(fn,12,fs=fs); d=signal.filtfilt(bn,an,d)
    return d.astype(np.float32), np.sqrt(np.abs(p)).astype(np.float32)
NOTCH=[2.066e6]
def improper(lanes):
    r=[]
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=z-z.mean(); r.append(abs((z*z).sum())/(np.abs(z)**2).sum())
    return max(r)
def detect_std(d):
    x=d-d.mean(); best=None
    for name,s in STD.items():
        k=int(round(s['L'])); c=np.dot(x[:-k],x[k:])
        if best is None or c>best[0]: best=(c,name)
    return best[1]
def hsync_fit(a,L0):
    """find line period and phase from the amplitude dip at sync tip (carrier leaves the passband)
    and/or the frequency minimum. returns L, phase (sample index of sync centre of line 0)"""
    best=None
    n=len(a)
    for L in np.arange(L0-0.6,L0+0.6,0.02):
        nl=int(n/L)-1
        idx=(np.arange(nl)[:,None]*L+np.arange(0,int(L0),4)[None,:]).astype(np.int64)
        prof=a[idx].mean(0)
        prof=ndimage.uniform_filter1d(prof,18,mode='wrap')   # 72 samples = 4.7us
        c=prof.max()-prof.min() if False else (np.median(prof)-prof.min())
        if best is None or c>best[0]: best=(c,L,prof.argmin()*4.0,prof)
    return best[1],best[2],best[0]
def raster(d,L,ph,W0):
    n=int((len(d)-2-ph)/L); xi=np.arange(len(d)); out=np.empty((n,W0),np.float32)
    for r in range(n): out[r]=np.interp(ph+r*L+np.arange(W0)*L/W0,xi,d)
    return out
def decode(f,lane='mrc',std=None,ring=True,verbose=True):
    lanes=load(f,ring)
    if lane!='mrc': lanes=[lanes[int(lane)]]
    d,a=fmdemod(lanes)
    if std is None: std=detect_std(d)
    S=STD[std]
    # sync metric: low amplitude OR low frequency. use sync-ness = -(d) clipped combined with amp
    L,ph,c=hsync_fit(a,S['L']); mode='amp'
    if c/np.median(a)<0.3:
        L,ph,c=hsync_fit(d,S['L']); mode='freq'
    L2=ph2=c2=0
    if verbose: print(f"  {std} amp-fit L={L:.2f} ph={ph:.0f} c={c:.2f} | freq-fit L={L2:.2f} ph={ph2:.0f} c={c2:.2f}")
    ph=(ph-36-0.5*L)%L   # start each row half a line before... no: start at 0H
    ph=(ph+0.5*L)%L
    W0=int(round(L))
    R=raster(d,L,ph,W0); A=raster(a,L,ph,W0)
    return dict(std=std,S=S,L=L,ph=ph,R=R,A=A,d=d,a=a,mode=mode,rho=improper(lanes))
def find_vsync(o):
    A=o['A']; n,W0=A.shape; h=W0//2
    # half-line amplitude, skipping the normal sync/porch zone at the start of each half
    hl=np.stack([A[:,int(0.12*W0):h-8].mean(1),A[:,h+int(0.12*W0):W0-8].mean(1)],1).reshape(-1)
    ref=np.median(hl)
    best=None
    for k in range(6,len(hl)-11):
        low=hl[k:k+5].mean(); hi=min(hl[k-5:k].mean(),hl[k+5:k+10].mean())
        sc=(hi-low)/ref
        if best is None or sc>best[0]: best=(sc,k)
    return best if best else (0,None)
def place(o,k0):
    """return list of (row_index, frame_row) for active lines"""
    S=o['S']; n=o['R'].shape[0]; out=[]
    if k0%2==0: r0=k0//2; l0=1
    else: r0=(k0-1)//2; l0=S['v2']
    for r in range(n):
        line=(l0+r-r0-1)%S['nl']+1
        if S['f1']<=line<S['f1']+S['act']: out.append((r,2*(line-S['f1'])))
        elif S['f2']<=line<S['f2']+S['act']: out.append((r,2*(line-S['f2'])+1))
    return out
def active(o):
    R=o['R']; W0=R.shape[1]; L=o['L']
    x0=10.2e-6*fs; x1=x0+52.0e-6*fs
    xs=np.linspace(x0,x1,W)*W0/L
    out=np.empty((R.shape[0],W),np.float32)
    for r in range(R.shape[0]): out[r]=np.interp(xs,np.arange(W0),R[r])
    bp=R[:,int(6.0e-6*fs):int(9.5e-6*fs)]
    blank=np.median(bp)
    return out-blank, blank
def to_png(img,path,lo,hi,scale_y=1):
    u=(np.clip((img-lo)/(hi-lo),0,1)*255).astype(np.uint8)
    im=Image.fromarray(u)
    if scale_y!=1: im=im.resize((im.width,im.height*scale_y),Image.BICUBIC)
    im.save(path)

def find_vsync_row(o):
    """progressive-style cameras: vsync = ~1 line where the carrier is gone for most of the line"""
    A=o['A']; W0=A.shape[1]
    m=A[:,int(0.12*W0):int(0.95*W0)]
    if o['mode']=='freq': m=o['R'][:,int(0.12*W0):int(0.95*W0)]; m=m-m.min()
    rowamp=np.median(m,1)          # normal lines: median = picture amp ; vsync: near 0
    ref=np.median(rowamp); r=int(rowamp.argmin())
    return (ref-rowamp[r])/ref, r
NF=312
def rowcorr(a,b):
    a=a-a.mean(1,keepdims=True); b=b-b.mean(1,keepdims=True)
    return (a*b).sum()/np.sqrt((a*a).sum()*(b*b).sum()+1e-9)
if __name__=="__main__":
    pre=sys.argv[1]; stack=[]; pending=[]; NF=None
    RHO=float(__import__('os').environ.get('RHO_MAX','0.08'))
    for arg in sys.argv[2:]:
        f,_,lane=arg.partition(':'); lane=lane or 'mrc'
        name=f.split('/')[-1].replace('.iq','')
        o=decode(f,lane,ring='/data/' not in f,verbose=False)
        if NF is None: NF=o['S']['nl']//2
        sc,rv=find_vsync_row(o)
        img,blank=active(o)
        print(f"{name}:{lane} {o['std']} sync={o['mode']} L={o['L']:.2f} lines={o['R'].shape[0]} vsync score={sc:.2f} row={rv} blank={blank:.2f}MHz amp={np.median(o['A']):.1f} rho={o['rho']:.3f}")
        if o['mode']=='amp' and blank>-3: print("   no carrier, skipped"); continue
        to_png(img,f"{pre}_{name}_{lane}.png",-0.3,np.percentile(img,99.8),2)
        if o['rho']>RHO: print("   I/Q distorted capture (rho high), left out of the composite"); continue
        if sc>0.5: stack.append((name,(np.arange(img.shape[0])-rv)%NF,img))
        else: pending.append((name,img))
    def combine():
        cube=np.full((len(stack),NF,W),np.nan,np.float32)
        for i,(n,rows,img) in enumerate(stack): cube[i,rows]=img
        cnt=np.isfinite(cube[:,:,0]).sum(0)
        with np.errstate(all='ignore'): med=np.nanmedian(cube,0)
        return np.nan_to_num(med),cnt
    for name,img in pending:
        mean,cnt=combine(); have=cnt>0; best=(-1,0); n=img.shape[0]
        for off in range(NF):
            rows=(np.arange(n)+off)%NF; m=have[rows]
            if m.sum()<30: continue
            c=rowcorr(img[m][:,::4],mean[rows[m]][:,::4])
            if c>best[0]: best=(c,off)
        print(f"{name}: no vsync, aligned by correlation off={best[1]} corr={best[0]:.2f}")
        if best[0]>0.6: stack.append((name,(np.arange(n)+best[1])%NF,img))
    out,cnt=combine()
    print("field rows filled:",int((cnt>0).sum()),"/",NF," captures per row min/median/max:",cnt.min(),int(np.median(cnt)),cnt.max())
    lo,hi=-0.2,np.percentile(out[cnt>0],99.9)
    v0=21 if NF==312 else 18
    to_png(out[v0:NF-3],pre+"_field.png",lo,hi,2)
    print("wrote",pre+"_field.png")
