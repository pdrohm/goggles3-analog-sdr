import sys,numpy as np
def load(fn):
    a=np.fromfile(fn,dtype=np.uint8); n=len(a)//(640*288*3); return a[:n*640*288*3].reshape(n,288,640,3).astype(np.float32)
for fn in sys.argv[1:]:
    g=np.median(load(fn)[10:],axis=0)
    y=0.299*g[...,0]+0.587*g[...,1]+0.114*g[...,2]; u=0.492*(g[...,2]-y); v=0.877*(g[...,0]-y)
    # smooth luma to the chroma bandwidth, then compare signed gradients of luma with gradients of u and v
    k=np.hanning(13); k/=k.sum(); ys=np.apply_along_axis(lambda r:np.convolve(r,k,'same'),1,y)
    gy=np.gradient(ys,axis=1)[20:270,40:600]; res=[]
    for name,c in (("U",u),("V",v)):
        gc=np.gradient(np.apply_along_axis(lambda r:np.convolve(r,k,'same'),1,c),axis=1)[20:270,:]
        cc=[]
        for lag in range(-16,17):
            cc.append(abs((gy*gc[:,40+lag:600+lag]).sum())/np.sqrt((gy**2).sum()*(gc[:,40+lag:600+lag]**2).sum()))
        cc=np.array(cc); i=cc.argmax(); res.append("%s: best lag %+d px (corr %.2f; at 0: %.2f)"%(name,i-16,cc[i],cc[16]))
    print(fn,"|"," | ".join(res),"  (1 px = 81 ns; + = chroma is to the right of luma)")
