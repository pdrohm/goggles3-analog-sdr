import sys, numpy as np
f, fs = sys.argv[1], float(sys.argv[2])
v = np.fromfile(f, '<i2').astype(float).reshape(-1, 4)
N = 4096
for lane in (0, 1):
    z = v[:, 2*lane] + 1j*v[:, 2*lane+1]
    segs = z[:len(z)//N*N].reshape(-1, N) * np.hanning(N)
    P = (np.abs(np.fft.fftshift(np.fft.fft(segs, axis=1), axes=1))**2).mean(0)
    fr = np.fft.fftshift(np.fft.fftfreq(N, 1/fs)) / 1e6
    Pdb = 10*np.log10(P/P.max())
    # power share: |f|<4 MHz (FM video occupies ~ +-4..6 MHz), negative vs positive halves
    tot = P.sum()
    print(f"lane {lane}: DC bin {Pdb[N//2]:.1f} dB | power f<0 {P[fr<0].sum()/tot*100:.0f}% f>0 {P[fr>0].sum()/tot*100:.0f}% | mean freq {np.sum(fr*P)/tot:+.2f} MHz")
    top = np.argsort(Pdb)[::-1]
    peaks = []
    for i in top:
        if all(abs(i-j) > 20 for j in peaks): peaks.append(i)
        if len(peaks) == 5: break
    print("   top peaks (MHz, dB):", ", ".join(f"{fr[i]:+.2f} {Pdb[i]:.1f}" for i in peaks))
    # mirror check: power at +f vs -f
    pos = P[N//2+1:][:N//2-1]; neg = P[1:N//2][::-1]
    print(f"   image ratio (sum min(P+,P-)/sum max): {np.minimum(pos,neg).sum()/np.maximum(pos,neg).sum():.2f}")
