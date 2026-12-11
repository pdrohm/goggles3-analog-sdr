import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
from PIL import Image
ref=np.load('resultados/casa1/ref_field.npy'); R=fd2.R
LOW=[R+'r4m/'+n+'.iq' for n in ['p0c_4','p0c_7','p0c_8','p08_1']]+[R+'raw/r_08_1.iq',R+'raw/r_08_2.iq']
tiles=[]
for pre_name,pre in [('none',None),('neg -5.5..0',fd2.cfir(41,-5.5e6,0)),('neg -5.5..-1',fd2.cfir(41,-5.5e6,-1e6))]:
    for bw,nt in [(3e6,21),(1.5e6,41),(0.8e6,81),(0.4e6,161)]:
        sn=[];co=[]
        for f in LOW:
            o=fd2.decode(f,pre=pre,bw=bw,nt=nt,notch=False); s=fd2.score(o['img'],ref,o['vs'],o['rv']); sn.append(s['snr']); co.append(s['corr'])
            if pre_name=='neg -5.5..-1' and bw in(0.8e6,) and f.endswith(('p0c_4.iq','p0c_8.iq','r_08_1.iq')): tiles.append((np.clip((o['img'][:168]+0.3)/3.5,0,1)*255).astype(np.uint8))
        print(f"{pre_name:13s} bw={bw/1e6:.1f} corr "+' '.join('%5.2f'%x for x in co)+'  snr '+' '.join('%5.1f'%x for x in sn))
Image.fromarray(np.vstack(tiles)).save('resultados/casa1/exp4.png')
