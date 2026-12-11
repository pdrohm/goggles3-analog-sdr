import numpy as np, sys
a = np.fromfile(sys.argv[1], dtype=np.int16); a = a[:len(a)//4*4].reshape(-1,4).astype(float)
for lane in (0,1):
    z = a[:,2*lane]+1j*a[:,2*lane+1]
    st = np.angle(z[1:]*np.conj(z[:-1]))*15.36/(2*np.pi)
    k = np.ones(16)/16
    zl = np.convolve(z[1:]*np.conj(z[:-1]), k, 'same'); fm = np.angle(zl)*15.36/(2*np.pi)
    amp = np.convolve(np.abs(z[1:]), k, 'same')
    seg = slice(len(fm)//8*3, len(fm)//8*5)   # stretch with steady gain
    fm, amp, s2 = fm[seg], amp[seg], st[seg]
    print('lane',lane,'  f(MHz)   share%  mean amp   rms of raw step - smooth (MHz)')
    for lo in np.arange(-7.5,7.5,0.5):
        m = (fm>=lo)&(fm<lo+0.5)
        if m.sum()>50: print('   %5.1f %7.2f %8.1f %8.2f'%(lo, 100*m.mean(), amp[m].mean(), np.sqrt(((s2[m]-fm[m])**2).mean())))
