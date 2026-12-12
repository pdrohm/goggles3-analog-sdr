import sys,numpy as np
def load(fn):
    a=np.fromfile(fn,dtype=np.uint8); n=len(a)//(640*288*3); return a[:n*640*288*3].reshape(n,288,640,3).astype(np.float32)
ref=load(sys.argv[1]); refm=np.median(ref[10:],axis=0)
Y=lambda g:0.299*g[...,0]+0.587*g[...,1]+0.114*g[...,2]
ry=Y(refm)
for fn in sys.argv[2:]:
    g=load(fn)
    if len(g)<8: print("%-14s fields %d (too few)"%(fn,len(g))); continue
    g=g[6:]; e=Y(g)-ry; mse=(e**2).mean(); ec=((g-refm)**2).mean()
    print("%-16s fields %3d  luma PSNR %5.1f dB  RGB PSNR %5.1f dB  bad px(>48) %5.2f %%"%(fn,len(g)+6,10*np.log10(255**2/mse),10*np.log10(255**2/ec),100*(abs(e)>48).mean()))
