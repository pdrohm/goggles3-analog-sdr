import sys,numpy as np
from raster import *
for f in sys.argv[1:]:
    d,a=fmdemod(load_ring(f)); x=d-d.mean()
    for m in (1,10):
        ks=np.arange(int(m*960),int(m*1000)); ac=np.array([np.dot(x[:-k],x[k:]) for k in ks])/np.dot(x,x)
        top=np.argsort(ac)[::-1][:4]
        print(f.split('/')[-1],m,[(round(ks[i]/m,2),round(ac[i],3)) for i in top])
