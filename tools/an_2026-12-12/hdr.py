import sys,struct,numpy as np
f=open(sys.argv[1],'rb').read()
recs=[];p=0
RL=65536
while p+64<=len(f):
    h=struct.unpack('<16I',f[p:p+64])
    if h[0]!=0xf8a55a8f:
        p+=4; continue
    recs.append(h); p+=64+h[3]
print("records",len(recs),"ns",set(r[3] for r in recs))
seq=np.array([r[1] for r in recs]);sk=np.array([r[2] for r in recs],dtype=np.int64);ns=np.array([r[3] for r in recs],dtype=np.int64)
tick=np.array([r[5] for r in recs]);prod=np.array([r[7] for r in recs],dtype=np.int64);cyc=np.array([r[9] for r in recs],dtype=np.int64);cons=np.array([r[10] for r in recs],dtype=np.int64)
pk=np.array([r[4]&0xffff for r in recs]);sh=np.array([(r[4]>>16)&0xff for r in recs])
pz=np.array([r[12]+r[14] for r in recs],dtype=np.int64)
dc=(np.diff(cyc))%(1<<32); dt=dc/624e6*1e3
T=dt.sum()
print("wall ms",T," samples sent",ns.sum()," rate MSPS",ns.sum()/T*1e-3)
print("skipped",sk.sum(),"(%.1f%% of sent+skipped)"%(100*sk.sum()/(sk.sum()+ns.sum()))," nskips",(sk>0).sum()," pause samples",pz.sum(), "npz", (pz>0).sum())
print("real time samples in wall:",T*15360, " sent+skipped:",ns.sum()+sk.sum())
print("dt per record ms: min %.2f p10 %.2f med %.2f p90 %.2f p99 %.2f max %.2f  (real time = %.2f)"%(dt.min(),*np.percentile(dt,[10,50,90,99]),dt.max(),65472/15360))
lag=(prod-cons)
print("lag samples: med",np.median(lag),"p90",np.percentile(lag,90),"max",lag.max(), " (ring 131072)")
print("peak med",np.median(pk),"sh",np.bincount(sh))
# histogram of dt
h,e=np.histogram(dt,bins=[0,3,4,4.5,5,5.5,6,6.5,7,8,10,15,20,50,1000])
for a,b,c in zip(e[:-1],e[1:],h): print(" dt %5.1f-%5.1f ms: %d"%(a,b,c))
# skip sizes
s=sk[sk>0]
if len(s): print("skip size samples: med",np.median(s),"min",s.min(),"max",s.max()," lines med",np.median(s)/983.04)
# time lost between records where no skip, relation
print("first 40 records: seq skip dt lag pk pause")
for i in range(1,min(60,len(recs))): print(seq[i],sk[i],"%.2f"%dt[i-1],lag[i],pk[i],pz[i], tick[i])
