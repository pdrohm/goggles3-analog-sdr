import sys,numpy as np
p=np.fromfile(sys.argv[1],dtype=np.float32).reshape(-1,640)
r=np.loadtxt(sys.argv[2])
ok=(r[:,4]==1)&(r[:,2]>40)&(r[:,2]<300)
p=p[:len(r)][ok]
print("rows",len(p),"pix stats MHz: p1 %.2f p50 %.2f p99 %.2f"%tuple(np.percentile(p,[1,50,99])))
w=np.hanning(640); P=(np.abs(np.fft.rfft((p-p.mean(1,keepdims=True))*w,axis=1))**2).mean(0)
f=np.fft.rfftfreq(640,1/12.3077)
db=10*np.log10(P/P.max())
for lo in np.arange(0,6.1,0.25):
    m=(f>=lo)&(f<lo+0.25); i=np.argmax(db[m]); print("%.2f-%.2f MHz: mean %.1f dB  peak %.1f dB @ %.3f"%(lo,lo+0.25,10*np.log10(P[m].mean()/P.max()),db[m][i],f[m][i]))
