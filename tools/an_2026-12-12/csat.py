import sys,numpy as np
def load(fn):
    a=np.fromfile(fn,dtype=np.uint8); n=len(a)//(640*288*3); return a[:n*640*288*3].reshape(n,288,640,3).astype(np.float32)
def uv(g):
    y=0.299*g[...,0]+0.587*g[...,1]+0.114*g[...,2]; return y,0.492*(g[...,2]-y),0.877*(g[...,0]-y)
ref=load(sys.argv[1]); rm=np.median(ref[10:],axis=0); ry,ru,rv=uv(rm); rs=np.hypot(ru,rv); m=rs>8   # coloured pixels of the clean picture
print("coloured pixels in the clean picture: %.1f %%, mean saturation %.1f"%(100*m.mean(),rs[m].mean()))
for fn in sys.argv[2:]:
    g=load(fn)[10:]; y,u,v=uv(g); 
    proj=(u*ru+v*rv)[:,m].mean()/(rs[m]**2).mean()      # how much of the true colour is left (1 = all)
    junk=np.sqrt(((u-ru)**2+(v-rv)**2)[:,~m].mean())    # false colour where the clean picture is gray
    print("%-12s true colour kept x%.2f   false colour rms in gray areas %.1f"%(fn,proj,junk))
