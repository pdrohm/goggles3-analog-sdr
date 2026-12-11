# noise score of a decoded stream (static scene): each field against the per-pixel median of all fields
import sys, numpy as np
for src in sys.argv[1:]:
    a = np.fromfile(src, dtype=np.uint8); n = len(a)//(640*288*3)
    g = a[:n*640*288*3].reshape(n,288,640,3)[:,:,:,1].astype(np.int16)[4:]
    ref = np.median(g, axis=0)
    e = np.abs(g - ref)
    rowbad = (e.mean(2) > 30).mean()
    print('%-28s fields %3d  mean err %5.2f  bad pixels(>48) %5.2f %%  bad rows %5.2f %%' % (src.split('/')[-1], n, e.mean(), 100*(e>48).mean(), 100*rowbad))
