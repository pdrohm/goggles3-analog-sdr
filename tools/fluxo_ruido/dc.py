import numpy as np, sys
for f in sys.argv[1:]:
    a = np.fromfile(f, dtype=np.int16); a = a[:len(a)//4*4].reshape(-1,4).astype(float)
    n = len(a); seg = n//8
    print(f.split('rec3/')[-1], 'samples', n)
    for k in range(8):
        x = a[k*seg:(k+1)*seg]
        za = x[:,0]+1j*x[:,1]; zb = x[:,2]+1j*x[:,3]
        print('  seg %d  A: dc %6.1f%+6.1fj |dc| %5.1f rms_ac %6.1f   B: dc %6.1f%+6.1fj |dc| %5.1f rms_ac %6.1f'%(k, za.mean().real, za.mean().imag, abs(za.mean()), np.std(za), zb.mean().real, zb.mean().imag, abs(zb.mean()), np.std(zb)))
