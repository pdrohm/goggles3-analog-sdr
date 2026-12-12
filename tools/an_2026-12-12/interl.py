import sys,numpy as np
a=np.fromfile(sys.argv[1],dtype=np.uint8); n=len(a)//(640*288*3); g=a[:n*640*288*3].reshape(n,288,640,3).astype(np.float32)
y=(0.299*g[...,0]+0.587*g[...,1]+0.114*g[...,2])[:,40:240,60:580]
def shift(k,j):
    # vertical shift (rows) of field j against field k by a least-squares fit on the vertical gradient
    A=y[k]; B=y[j]; gy=np.gradient(0.5*(A+B),axis=0); d=B-A; m=abs(gy)>4
    return -(d[m]*gy[m]).sum()/(gy[m]**2).sum()
s1=[shift(k,k+1) for k in range(20,n-2)]; s2=[shift(k,k+2) for k in range(20,n-2)]
s1=np.array(s1); s2=np.array(s2)
print("vertical shift between fields k and k+1 (rows): median |s| %.2f   signs alternate: %.0f %%"%(np.median(abs(s1)),100*np.mean(np.sign(s1[1:])!=np.sign(s1[:-1]))))
print("between fields k and k+2: median |s| %.2f"%np.median(abs(s2)))
print("first values k,k+1:",np.round(s1[:16],2))
