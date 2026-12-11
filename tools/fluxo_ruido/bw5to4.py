# 30.72 MSPS phase-step records -> 15.36 MSPS records (sum of each pair of steps = step over 2 samples)
import sys, numpy as np
b=np.fromfile(sys.argv[1],dtype=np.uint8); out=[]; o=0; carry=0
while o+64<=len(b):
    h=b[o:o+64].view('<u4').copy()
    if h[0]!=0xf8a55a8f: break
    ns=int(h[3]); d=b[o+64:o+64+ns]; o+=64+ns
    m=(ns//2)&~3; e=(d[0:2*m:2].astype(np.uint16)+d[1:2*m:2]).astype(np.uint8)
    h[2]=(int(h[2])+(ns-2*m))//2; h[3]=m
    for k in (11,13):
        if h[k]!=0xffffffff: h[k]//=2; h[k+1]//=2
    out.append(h.tobytes()); out.append(e.tobytes())
open(sys.argv[2],'wb').write(b''.join(out))
