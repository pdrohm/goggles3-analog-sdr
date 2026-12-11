import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
ref=np.load('resultados/casa1/ref_field.npy'); R=fd2.R
HIGH=[R+'r4m/'+n+'.iq' for n in ['p0c_2','p0c_3','p0c_6','p04_2','p04_3','p08_3']]+[R+'raw/r_04_2.iq',R+'raw/r_0c_2.iq']
MID=fd2.MID
LOW=[R+'r4m/'+n+'.iq' for n in ['p0c_4','p0c_7','p0c_8','p08_1']]+[R+'raw/r_08_1.iq',R+'raw/r_08_2.iq']
variants={
 'base':dict(),
 'neg41 -6.5..-0.2':dict(pre=fd2.cfir(41,-6.5e6,-0.2e6)),
 'neg41 -6.5..+0.3':dict(pre=fd2.cfir(41,-6.5e6,0.3e6)),
 'neg41 -6.5..+1.0':dict(pre=fd2.cfir(41,-6.5e6,1.0e6)),
 'neg63 -6.5..+0.3':dict(pre=fd2.cfir(63,-6.5e6,0.3e6)),
 'neg21 -6.5..+0.3':dict(pre=fd2.cfir(21,-6.5e6,0.3e6)),
 'neg41 -5.5..+0.0':dict(pre=fd2.cfir(41,-5.5e6,0.0e6)),
}
for name,kw in variants.items():
    out=[]
    for grp in (MID,HIGH,LOW):
        sn=[];ok=[]
        for f in grp:
            try:
                o=fd2.decode(f,**kw); s=fd2.score(o['img'],ref,o['vs'],o['rv']); sn.append(s['snr']); ok.append(s['ok'])
            except Exception as e: sn.append(-99); ok.append(0)
        out.append('snr '+' '.join('%5.1f'%x for x in sn)+' | ok %.2f'%np.mean(ok))
    print(f"{name:18s} MID {out[0]}\n{'':18s} HIGH {out[1]}\n{'':18s} LOW {out[2]}")
