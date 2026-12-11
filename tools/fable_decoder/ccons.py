#!/usr/bin/env python3
"""ccons.py: is the decoded colour real? Same static scene in 6 captures: real colour repeats, artefacts do not.
Prints the correlation of smoothed U and V between captures and saves the median colour field."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2, col
from scipy import ndimage
from PIL import Image
NF=312; W=P.W
def field(f,**kw):
    o=fd2.decode(f); n=o['img'].shape[0]
    U,V,i=col.decode_color(P.load(f),o['L'],o['ph'],n,**kw); U,V=col.pal_avg(U,V)
    Y=o['img']; rows=(np.arange(n)-o['rv'])%NF
    F=np.full((3,NF,W),np.nan,np.float32); F[0,rows]=Y; F[1,rows]=U; F[2,rows]=V
    return F,i
if __name__=="__main__":
    import cshow
    Fs=[]
    for f in fd2.MID:
        o=fd2.decode(f); n=o['img'].shape[0]; Y=np.clip(o['img']/np.percentile(o['img'],99.7),0,1)
        U,V,i=col.decode_color(P.load(f),o['L'],o['ph'],n); U,V=col.pal_avg(U,V)
        rows=(np.arange(n)-o['rv'])%NF; F=np.full((4,NF,W),np.nan,np.float32); F[0,rows]=o['img']; F[1,rows]=U; F[2,rows]=V; F[3,rows]=i['X']; Fs.append(F)
    with np.errstate(all='ignore'): med=np.nanmean(np.stack(Fs),0)
    np.save('resultados/casa2/ref_yuv.npy',med)
    ref=np.load('resultados/casa1/ref_field.npy'); y=np.nan_to_num(ref); y=np.clip(y/np.nanpercentile(y,99.7),0,1)
    u,v=cshow.clean2(y,np.nan_to_num(med[1]),np.nan_to_num(med[2]),np.nan_to_num(med[3])/1.5)
    print(f"mean field: rms U {u[25:300].std():.3f} V {v[25:300].std():.3f}  mean U {u[25:300].mean():+.3f} V {v[25:300].mean():+.3f}")
    im=np.hstack([np.repeat(y[...,None],3,-1),col.rgb(y,u,v),col.rgb(y,2*u,2*v)])
    Image.fromarray((im*255).astype(np.uint8)).resize((W*3*3//4,NF*2),Image.BICUBIC).save('resultados/casa2/cor_campo_6_capturas.png')
