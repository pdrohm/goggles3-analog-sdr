import sys,numpy as np
from raster import *
f,out=sys.argv[1],sys.argv[2]; L=float(sys.argv[3]) if len(sys.argv)>3 else 983.04
d,a=fmdemod(load_ring(f))
R=raster(d,L,983); A=raster(a,L,983)
lo,hi=np.percentile(R,[2,99.5])
img=np.clip((R-lo)/(hi-lo),0,1)*255
A=np.clip(A/np.percentile(A,99),0,1)*255
Image.fromarray(np.vstack([img,A]).astype(np.uint8)).save(out)
