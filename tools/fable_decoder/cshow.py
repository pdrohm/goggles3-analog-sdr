#!/usr/bin/env python3
"""cshow.py: render one capture: gray | colour v2 raw | colour v2 with noise control (what the goggles would show)."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2, col
from scipy import ndimage
from PIL import Image
def clean(Y,U,V,core=0.06,vs=4,hs=12):
    """noise control: vertical+horizontal average, soft coring, no colour in highlights"""
    u=ndimage.uniform_filter(U,(vs,hs)); v=ndimage.uniform_filter(V,(vs,hs))
    m=np.hypot(u,v); k=np.clip((m-core)/(m+1e-6),0,1); u*=k; v*=k
    hl=np.clip((0.92-Y)/0.12,0,1); return u*hl,v*hl
def clean2(Y,U,V,X,beta=1.6,vs=4,hs=12):
    """noise control v2: 4-line vertical average (cancels luma cross-colour), then keep only the part of the chroma
    that is stronger than the junk measured in the control band"""
    u=ndimage.uniform_filter(U,(vs,hs)); v=ndimage.uniform_filter(V,(vs,hs))
    x=np.sqrt(ndimage.uniform_filter(X*X,(vs,hs)))/np.sqrt(vs*hs/6.0)      # junk left after the same averaging (about 6 px correlated)
    m=np.hypot(u,v); k=np.clip((m-beta*x)/(m+1e-6),0,1)
    hl=np.clip((0.92-Y)/0.12,0,1); return u*k*hl,v*k*hl
def run(f,out,sat=1.0):
    o=fd2.decode(f); n=o['img'].shape[0]; Y=np.clip(o['img']/np.percentile(o['img'],99.7),0,1)
    U,V,i=col.decode_color(P.load(f),o['L'],o['ph'],n); U,V=col.pal_avg(U,V)
    u,v=clean2(Y,U,V,i['X'])
    print(f"{f.split('/')[-1]}: burst q {i['q']:.2f} drift {i['drift']:.0f} Hz | raw rms U {U[20:].std():.3f} V {V[20:].std():.3f} | clean rms U {u[20:].std():.3f} V {v[20:].std():.3f}, pixels with colour {np.mean(np.hypot(u,v)[20:]>0.02)*100:.0f}%")
    g3=np.repeat(Y[...,None],3,-1)
    im=np.hstack([g3,col.rgb(Y,U,V),col.rgb(Y,sat*u,sat*v)])
    Image.fromarray((im*255).astype(np.uint8)).resize((P.W*3*3//4,n*2),Image.BICUBIC).save(out)
if __name__=="__main__": run(sys.argv[1],sys.argv[2],float(sys.argv[3]) if len(sys.argv)>3 else 1.0)
