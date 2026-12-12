import sys,struct,numpy as np
for fn in sys.argv[1:]:
    f=open(fn,'rb').read()
    p=0;pos=0;ev=[];tot_ns=0;tot_sk=0;tot_pz=0;dts=[];lastc=None;busy=[];n=0;big=0
    while p+64<=len(f):
        h=struct.unpack('<16I',f[p:p+64])
        if h[0]!=0xf8a55a8f: p+=4; continue
        n+=1
        if lastc is not None:
            dt=((h[9]-lastc)%(1<<32))/624e3
            dts.append(dt)
            if h[12]==0 and h[14]==0 and dt<7 and (h[7]-h[10])>20000: busy.append(dt)
        lastc=h[9]
        if h[2]>500000: big+=h[2]
        pos+=h[2]
        for k in (11,13):
            if h[k]!=0xffffffff and h[k+1]: ev.append((pos+h[k],h[k+1]))
        if h[14] and h[13]==0xffffffff: ev.append((pos,h[14]))
        pos+=h[3]+h[12]+h[14]; tot_ns+=h[3]; tot_sk+=h[2]; tot_pz+=h[12]+h[14]
        p+=64+h[3]
    T=sum(dts)
    ev=np.array(ev,dtype=np.int64)
    print(fn.split('/')[-1],"recs",n,"T %.0f ms"%T,"sent %.1f%% skip %.1f%% (big %.1f%%) pause %.1f%%"%(100*tot_ns/pos,100*tot_sk/pos,100*big/pos,100*tot_pz/pos),
          "| busy rec ms med %.2f mean %.2f n=%d"%(np.median(busy),np.mean(busy),len(busy)), "| pauses/s %.1f"%(len(ev)/(pos/15.36e6)))
    if len(ev)>3:
        d=np.diff(ev[:,0])/15360.0
        print("   pause len ms: ",np.round(np.percentile(ev[:,1]/15360.0,[5,50,95]),2),"  interval ms pctl 5/25/50/75/95:",np.round(np.percentile(d,[5,25,50,75,95]),1))
        if '-v' in sys.argv[0:1] or fn.endswith('a2e_b.rec'):
            print("   intervals:",np.round(d[:60],1))
