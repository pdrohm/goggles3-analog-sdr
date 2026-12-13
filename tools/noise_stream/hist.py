import numpy as np, sys
a = np.fromfile(sys.argv[1], dtype=np.int8)
h = np.bincount(a.astype(np.int16)+128, minlength=256)/len(a)
print('hist (code: per mille), bins of 8')
for b in range(0,256,8): print('%4d..%4d %6.1f %s'%(b-128,b-121,1000*h[b:b+8].sum(),'#'*int(400*h[b:b+8].sum())))
# per 64K chunk: fraction of codes in "white wrap" zone and tiny zone
n=len(a)//65536; c=a[:n*65536].reshape(n,65536).astype(np.int16)
tiny=((np.abs(c)<24)|((c>60)&(c<68))|(c==-128)).mean(1)
pos=(c>24).mean(1); mean=np.where(c>95,c-256,c).mean(1)*0.06
print('chunks',n)
for i in range(0,n,8): print(i,' '.join('%2d/%2d/%4.1f'%(100*tiny[j],100*pos[j],mean[j]) for j in range(i,min(i+8,n))))
