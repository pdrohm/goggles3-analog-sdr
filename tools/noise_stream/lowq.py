# low-gain state: how much does the hook's 6-bit table lose?  Proxy for quality: correlation of the low-passed
# frequency with itself one line later (clean video: near 1).
import numpy as np, sys
def lp(x, n=6): return np.convolve(x, np.ones(n)/n, 'same')
def score(st):                       # st: phase steps in turns/256 (float), unwrapped around -80
    u = (st + 32 + 128) % 256 - 128 - 32
    f = lp(u)
    L = 983; a = f[2000:-2000-L]; b = f[2000+L:-2000]
    return np.corrcoef(a, b)[0,1], np.std(u - lp(u, 12))
def steps(ph): d = np.diff(ph); return (d + 128) % 256 - 128
for fn in sys.argv[1:]:
    x = np.fromfile(fn, dtype=np.int16)[0xA0000//2:]; x = x[:len(x)//4*4].reshape(-1,4).astype(np.int32)
    res = []
    for lane in (0,1):
        I = x[:,2*lane]; Q = x[:,2*lane+1]
        pk = max(np.abs(I[::64]).max(), np.abs(Q[::64]).max()); sh = 0
        while (pk >> sh) > 24 and sh < 10: sh += 1
        ideal = np.arctan2(Q, I)*128/np.pi
        dcr = np.arctan2(Q - Q.mean(), I - I.mean())*128/np.pi
        hook = np.round(np.arctan2(2*(Q>>sh)+1, 2*(I>>sh)+1)*128/np.pi)
        hook0 = np.round(np.arctan2((Q>>sh), (I>>sh))*128/np.pi) if sh == 0 else hook
        res.append((sh, pk, np.std(I+1j*Q), [score(steps(v)) for v in (ideal, dcr, hook, hook0)]))
    I = x[:,0]+x[:,2]; Q = x[:,1]+x[:,3]     # both antennas added (no phase alignment)
    za = x[:,0]+1j*x[:,1]; zb = x[:,2]+1j*x[:,3]
    # differential combining: sum of the per-antenna products z[n] conj(z[n-1])
    pr = za[1:]*np.conj(za[:-1]) + zb[1:]*np.conj(zb[:-1]); comb = np.angle(pr)*128/np.pi
    print(fn.split('/')[-1])
    for lane,(sh,pk,rms,sc) in enumerate(res):
        print('  lane %d sh %d peak %4d rms %6.1f | corr one line later: ideal %.3f  no-DC %.3f  hook %.3f  hook exact table %.3f'%(lane,sh,pk,rms,sc[0][0],sc[1][0],sc[2][0],sc[3][0]))
    print('  two antennas, products added: %.3f'%score(comb)[0])
