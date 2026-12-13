import sys,numpy as np
from paldec import *
R='~/Documents/Pedro/goggles3-analog-sdr/results/step7_iq/r4m/'
for name,row in (('p0c_6',125),('p0c_1',100)):
    lanes=load(R+name+'.iq')
    o=decode(R+name+'.iq',verbose=False)
    L,ph=o['L'],o['ph']
    s=int(ph+row*L)
    for li,z in enumerate(lanes):
        z=z-z.mean()
        seg=z[s:s+983]
        f=np.angle(seg[1:]*np.conj(seg[:-1]))*fs/2/np.pi/1e6
        print(name,'lane',li,'row',row)
        for c in range(0,980,20):
            print(f"  c={c:3d} amp={np.abs(seg[c:c+20]).mean():6.1f} f_med={np.median(f[c:c+20]):+.2f} f_std={f[c:c+20].std():.2f}", end='' if (c//20)%2==0 else '\n')
        print()
