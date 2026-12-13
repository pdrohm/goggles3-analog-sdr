import sys, numpy as np
b=np.fromfile(sys.argv[1],dtype=np.uint8); rate=float(sys.argv[2]) if len(sys.argv)>2 else 30.72
recs=[];o=0
while o+64<=len(b):
    h=b[o:o+64].view('<u4')
    if h[0]!=0xf8a55a8f: break
    ns=int(h[3]); recs.append(b[o+64:o+64+ns].view(np.int8)); o+=64+ns
x=np.concatenate(recs[2:40]).astype(int); hist=np.bincount(x+128,minlength=256); mhz=(np.arange(256)-128)*rate/256
row=[]
for lo in range(-15,15,1):
    m=(mhz>=lo)&(mhz<lo+1); row.append('%2.0f'%(100*hist[m].sum()/len(x)))
print(sys.argv[1].split('/')[-1],'share % per 1 MHz bin from -15 to +15:',' '.join(row))
