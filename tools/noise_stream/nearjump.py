import numpy as np,sys
S=sys.argv[1]
r=np.loadtxt(S+'/pr.txt'); n=len(r)
px=np.fromfile(S+'/pr.pix',dtype=np.float32).reshape(n,640)[:,20:620].reshape(n,60,10).mean(2)
fr=r[:,2].astype(int); ok=(fr>=24)&(fr<310)&(r[:,4]==1)
ref=np.zeros((320,60))
for f in range(24,310):
    s=px[ok&(fr==f)]
    if len(s)>3: ref[f]=np.median(s,0)
err=np.abs(px-ref[np.clip(fr,0,319)]).mean(1); err[~((fr>=24)&(fr<310))]=np.nan
g=r[:,4]==1
print('good rows with err>0.5: %d of %d (%.2f %%)'%(np.nansum((err>0.5)&g),g.sum(),100*np.nansum((err>0.5)&g)/g.sum()))
J=np.where(r[:,8]>0)[0]; J=J[(J>60)&(J<n-60)]
for o in range(-4,4):
    e=err[J+o]; gg=r[J+o,4]==1; print('off %+3d  median err %.3f  frac good&err>0.5: %.2f  good %.2f'%(o,np.nanmedian(e),np.nanmean((e>0.5)&gg),gg.mean()))
b=np.where((err>0.5)&g)[0]; d=np.array([np.min(np.abs(J-i)) for i in b]); print('bad good rows: within 6 of a jump %d, far %d'%((d<=6).sum(),(d>6).sum()))
np.save(S+'/far.npy',b[d>6])
