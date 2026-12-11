import sys, numpy as np
from numpy.lib.stride_tricks import sliding_window_view
inp, out, win = sys.argv[1], sys.argv[2], int(sys.argv[3])
v = np.fromfile(inp, '<i2').astype(float).reshape(-1, 4)
N = 4096
def dcdb(z, fs=1):
    segs = z[:len(z)//N*N].reshape(-1, N) * np.hanning(N)
    P = (np.abs(np.fft.fftshift(np.fft.fft(segs, axis=1), axes=1))**2).mean(0)
    Pdb = 10*np.log10(P/P.max()); c = N//2
    return Pdb[c], np.argmax(P) - c
for lane in (0, 1):
    z = v[:, 2*lane] + 1j*v[:, 2*lane+1]
    b = dcdb(z)
    # moving-average DC estimate (centred, win samples), subtracted: a high-pass with corner ~fs/win
    pad = np.pad(z, (win//2, win - win//2 - 1), mode='edge')
    ma = sliding_window_view(pad.real, win).mean(1) + 1j*sliding_window_view(pad.imag, win).mean(1)
    y = z - ma
    a = dcdb(y)
    print(f"lane {lane} win {win}: DC bin {b[0]:.1f} dB (peak bin {b[1]:+d}) -> {a[0]:.1f} dB (peak bin {a[1]:+d})")
    v[:, 2*lane], v[:, 2*lane+1] = y.real, y.imag
np.clip(np.rint(v), -32768, 32767).astype('<i2').tofile(out)
