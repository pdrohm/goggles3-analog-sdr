import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
from scipy import signal
from PIL import Image
fs=P.fs
ref=np.load('resultados/casa1/ref_field.npy'); R=fd2.R
def fe_fold(lanes,nt=41,edge=0.0,bw=3.0e6,wpos=1.0,possign=-1):
    hn=fd2.cfir(nt,-6.5e6,edge); hp=np.conj(hn)   # mirror filter: -edge..+6.5
    p=0
    for z in lanes:
        if np.abs(z).max()==0: continue
        z=z-z.mean()
        N=np.convolve(z,hn,'same'); Pp=np.convolve(z,hp,'same')
        pn=N[1:]*np.conj(N[:-1]); pp=Pp[1:]*np.conj(Pp[:-1])
        p=p+pn+wpos*(np.conj(pp) if possign<0 else pp)
    b=signal.firwin(21,bw,fs=fs); p=signal.filtfilt(b,1,p)
    d=np.angle(p)*fs/(2*np.pi)/1e6
    bn,an=signal.iirnotch(2.066e6,12,fs=fs); d=signal.filtfilt(bn,an,d)
    return d.astype(np.float32), np.sqrt(np.abs(p)).astype(np.float32)
def dec(f,fe,**kw):
    lanes=P.load(f); d,a=fe(lanes,**kw); S=P.STD['PAL']
    L,ph,c=P.hsync_fit(a,S['L']); ph=(ph-36)%L; W0=int(round(L))
    o=dict(std='PAL',S=S,L=L,ph=ph,R=P.raster(d,L,ph,W0),A=P.raster(a,L,ph,W0),d=d,a=a,mode='amp')
    sc,rv=P.find_vsync_row(o); img,blank=P.active(o); o.update(vs=sc,rv=rv,img=img,blank=blank); return o
G={'MID':fd2.MID,'HIGH':[R+'r4m/'+n+'.iq' for n in ['p0c_2','p0c_3','p0c_6','p04_2','p04_3','p08_3']]+[R+'raw/r_04_2.iq',R+'raw/r_0c_2.iq'],
   'LOW':[R+'r4m/'+n+'.iq' for n in ['p0c_4','p0c_7','p0c_8','p08_1']]+[R+'raw/r_08_1.iq',R+'raw/r_08_2.iq']}
V={'fold e=0':dict(edge=0.0),'fold e=-0.3':dict(edge=-0.3e6),'fold e=+0.3':dict(edge=0.3e6),'posonly':dict(edge=0.0,wpos=1e6),'fold nt21':dict(nt=21),'fold nt63':dict(nt=63)}
tiles=[]
for name,kw in V.items():
    for g,fl in G.items():
        sn=[];ok=[];gn=[]
        for f in fl:
            o=dec(f,fe_fold,**kw); s=fd2.score(o['img'],ref,o['vs'],o['rv']); sn.append(s['snr']); ok.append(s['ok']); gn.append(s['gain'])
            if name=='fold e=0' and f.split('/')[-1] in('p0c_3.iq','p0c_2.iq','p04_2.iq','p0c_4.iq','p0c_8.iq'): tiles.append((np.clip((o['img'][:168]+0.3)/5.3,0,1)*255).astype(np.uint8))
        print(f"{name:12s} {g:4s} snr "+' '.join('%5.1f'%x for x in sn)+' | ok %.2f gain %.2f'%(np.mean(ok),np.median(gn)))
Image.fromarray(np.vstack(tiles)).save('resultados/casa1/exp3.png')
