import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import paldec as P, fd2
from PIL import Image
ref=np.load('resultados/casa1/ref_field.npy'); R=fd2.R
tiles=[]
for f in [R+'r4m/p0c_1.iq',R+'r4m/p0c_3.iq',R+'r4m/p0c_2.iq',R+'r4m/p04_2.iq']:
    for kw in (dict(),dict(pre=fd2.cfir(41,-6.5e6,0.3e6))):
        o=fd2.decode(f,**kw); s=fd2.score(o['img'],ref,o['vs'],o['rv'])
        img=o['img']; print(f.split('/')[-1],'pre' if kw else 'base','gain %.2f snr %.1f blank %.2f p1 %.2f p50 %.2f p99 %.2f'%(s['gain'],s['snr'],o['blank'],*np.percentile(img,[1,50,99])))
        u=(np.clip((img[:168]+0.3)/5.3,0,1)*255).astype(np.uint8); tiles.append(u)
rows=[np.hstack(tiles[i:i+2]) for i in range(0,len(tiles),2)]
Image.fromarray(np.vstack(rows)).save('resultados/casa1/exp2.png')
