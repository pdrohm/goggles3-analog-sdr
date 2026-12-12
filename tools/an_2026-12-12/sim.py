import sys,struct,numpy as np
def pauses(fn):
    f=open(fn,'rb').read(); p=0;pos=0;ev=[]
    while p+64<=len(f):
        h=struct.unpack('<16I',f[p:p+64])
        if h[0]!=0xf8a55a8f: p+=4; continue
        if h[2]>500000: h=list(h); h[2]=40000   # ignore the rare giant stall
        pos+=h[2]
        for k in (11,13):
            if h[k]!=0xffffffff and h[k+1]: ev.append([pos+h[k],h[k+1]])
        if h[14] and h[13]==0xffffffff: ev.append([pos,h[14]])
        pos+=h[3]+h[12]+h[14]; p+=64+h[3]
    m=[]
    for a,b in sorted(ev):
        if m and a<m[-1][0]+m[-1][1]+3*15360: m[-1][1]+=b
        else: m.append([a,b])
    return m,pos
FS=15.36e6
def sim(pz,T,rate,policy,ring=131072,rec=65472,part=8192,thr=None):
    # time unit: samples of real time. prod(t)= t - paused time before t
    st=np.array([a for a,b in pz],float); ln=np.array([b for a,b in pz],float); en=st+ln; cum=np.concatenate([[0],np.cumsum(ln)])
    def prod(t):
        i=np.searchsorted(st,t,side='right')
        p=t-cum[i]
        if i>0 and t<en[i-1]: p+= (en[i-1]-t)
        return p
    t=0.0; cons=0.0; sent=0; skipped=0; nsk=0; tick=FS/1000
    need = rec if policy=='cur' else part
    if thr is None: thr = ring*3/4 if policy=='cur' else ring*15/16
    k = rate/FS   # samples consumed per sample-time
    while t<T:
        lag=prod(t)-cons
        if lag<need+8: t+=tick; continue
        if lag>thr:
            sk = lag-(need+512) if policy=='cur' else lag-ring/2
            cons+=sk; skipped+=sk; nsk+=1
        # overflow check during processing is approximated at block boundaries
        t+=need/k; cons+=need; sent+=need
    return sent/T, skipped/T, nsk/(T/FS)
for fn in sys.argv[1:]:
    pz,T=pauses(fn); pf=sum(b for a,b in pz)/T
    print(fn.split('/')[-1],"pause %.1f%%"%(100*pf))
    for rate in (13.36e6,14.0e6,14.7e6,15.4e6,16.5e6):
        for pol,kw in (('cur',{}),('part',{}),('part',{'ring':163840})):
            s,k,n=sim(pz,T,rate,pol,**kw)
            print("   hook %.2f MSPS %-5s ring %-7d: sent %.1f%% skip %.1f%% skips/s %.0f"%(rate/1e6,pol,kw.get('ring',131072),100*s,100*k,n))
