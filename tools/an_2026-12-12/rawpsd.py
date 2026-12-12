import sys,struct,numpy as np
f=open(sys.argv[1],'rb').read(); p=0; segs=[]
while p+64<=len(f) and len(segs)<200:
    h=struct.unpack('<16I',f[p:p+64])
    if h[0]!=0xf8a55a8f: p+=4; continue
    if h[2]==0 and h[12]==0 and h[14]==0: segs.append(np.frombuffer(f,dtype=np.int8,count=h[3],offset=p+64))
    p+=64+h[3]
N=4096; acc=0; n=0; hist=np.zeros(256)
for s in segs:
    x=((s.astype(np.int16)+32+128)%256-128-32)*0.06   # MHz, unwrapped as the decoder does (PH_ROT)
    hist+=np.bincount((s.astype(np.int16)+128),minlength=256)
    m=len(x)//N; X=x[:m*N].reshape(m,N); X=X-X.mean(1,keepdims=True)
    acc=acc+(np.abs(np.fft.rfft(X*np.hanning(N),axis=1))**2).sum(0); n+=m
P=acc/n; fr=np.fft.rfftfreq(N,1/15.36); db=10*np.log10(P/np.median(P))
print("segments",len(segs)," median-normalised PSD of the full-rate discriminator output")
for lo in np.arange(0,7.68,0.32):
    m=(fr>=lo)&(fr<lo+0.32); i=np.argmax(db[m]); print(" %.2f-%.2f: mean %5.1f dB  peak %5.1f @ %.3f"%(lo,lo+0.32,10*np.log10(P[m].mean()/np.median(P)),db[m][i],fr[m][i]))
c=np.cumsum(hist)/hist.sum(); code=np.arange(-128,128)
print("freq histogram (MHz = code*0.06): p1 %.2f p5 %.2f p50 %.2f p95 %.2f p99 %.2f"%tuple(code[np.searchsorted(c,q)]*0.06 for q in (0.01,0.05,0.5,0.95,0.99)))
