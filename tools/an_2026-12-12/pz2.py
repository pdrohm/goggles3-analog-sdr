import sys,struct,numpy as np
fn=sys.argv[1]
f=open(fn,'rb').read()
p=0;pos=0;ev=[];g=[]
while p+64<=len(f):
    h=struct.unpack('<16I',f[p:p+64])
    if h[0]!=0xf8a55a8f: p+=4; continue
    pos+=h[2]
    for k in (11,13):
        if h[k]!=0xffffffff and h[k+1]: ev.append((pos+h[k],h[k+1]))
    if h[14] and h[13]==0xffffffff: ev.append((pos,h[14]))
    pos+=h[3]+h[12]+h[14]; g.append(h[6]&0xffff)
    p+=64+h[3]
# merge events closer than 2 ms
m=[]
for a,b in ev:
    if m and a-(m[-1][0])<3*15360+m[-1][1]: m[-1][1]+=b
    else: m.append([a,b])
m=np.array(m,dtype=np.int64)
st=m[:,0]/15360.0; ln=m[:,1]/15360.0
print(fn.split('/')[-1],"merged pauses",len(m),"per s %.1f"%(len(m)/(pos/15.36e6)),"total %.1f%%"%(100*m[:,1].sum()/pos), "gain reg",set(g))
print(" len ms hist:",np.unique(np.round(ln),return_counts=True))
d=np.diff(st)
print(" start-to-start intervals ms:",np.round(d[:50],1))
# test grid
for per in np.arange(5,20,0.01):
    pass
best=[]
for per in np.arange(6,30,0.005):
    ph=(st%per)/per; z=abs(np.exp(2j*np.pi*ph).mean()); best.append((z,per))
best.sort(reverse=True); print(" best periodicities (coherence, ms):",[(round(a,2),round(b,3)) for a,b in best[:6]])
