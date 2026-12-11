import sys, numpy as np
def rd(p):
    b = open(p, 'rb').read()
    parts = b.split(maxsplit=4)
    w, h = int(parts[1]), int(parts[2])
    return np.frombuffer(parts[4][:w*h], np.uint8).reshape(h, w).astype(float)
for base in sys.argv[1:]:
    for f in ('f0', 'f1'):
        a, b = rd(f'{base}_old_{f}.pgm'), rd(f'{base}_fir_{f}.pgm')
        rows = (a.sum(1) > 0) | (b.sum(1) > 0)
        if not rows.any(): continue
        d = a[rows] - b[rows]; mse = (d**2).mean()
        print(f'{base} {f}: rows {rows.sum()} max|diff| {abs(d).max():.0f} mean|diff| {abs(d).mean():.3f} PSNR {"inf" if mse==0 else f"{10*np.log10(255**2/mse):.1f} dB"}')
