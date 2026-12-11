import numpy as np, sys
for f in sys.argv[1:]:
    a = np.fromfile(f, dtype=np.int16); a = a[:len(a)//4*4].reshape(-1,4).astype(float)
    z = (a[:,0]+1j*a[:,1])[len(a)//8*3:len(a)//8*5]
    n = 1024; m = len(z)//n; Z = np.fft.fftshift(np.abs(np.fft.fft(z[:m*n].reshape(m,n)*np.hanning(n),axis=1))**2,axes=1).mean(0)
    P = 10*np.log10(Z.reshape(32,32).mean(1)+1e-9); P -= P.max()
    print(f.split('rec3/')[-1]); print('  MHz: '+' '.join('%5.1f'%x for x in (np.arange(32)-16+0.5)*15.36/32)); print('  dB : '+' '.join('%5.0f'%x for x in P))
