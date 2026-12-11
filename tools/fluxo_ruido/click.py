# prototype: remove FM clicks (one-turn slips) from the raw phase-step stream
import numpy as np, sys
src, dst, thr, W = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
a = np.fromfile(src, dtype=np.int8)
t = (a.astype(np.int16) + 32 + 128) % 256 - 128            # unwrapped step + 32
G = 2
cs = np.concatenate(([0], np.cumsum(t, dtype=np.int64)))
n = len(t); i = np.arange(G+3, n - W - G - 3)
S = cs[i+W] - cs[i]
base = ((cs[i-G] - cs[i-G-3]) + (cs[i+W+G+3] - cs[i+W+G])) / 6.0
dev = S - W*base
big = np.abs(dev) > thr
# local maxima only
ad = np.abs(dev); pk = big & (ad >= np.roll(ad,1)) & (ad >= np.roll(ad,-1)) & (ad >= np.roll(ad,2)) & (ad >= np.roll(ad,-2))
idx = i[pk]; print('clicks', len(idx), 'per 1000 samples %.2f'%(1000*len(idx)/n), ' +:', int((dev[pk]>0).sum()), ' -:', int((dev[pk]<0).sum()))
out = t.copy(); b = np.round(base[pk]).astype(np.int16)
for k in range(W): out[idx+k] = b
(((out - 32 + 128) % 256) - 128).astype(np.int8).tofile(dst)
