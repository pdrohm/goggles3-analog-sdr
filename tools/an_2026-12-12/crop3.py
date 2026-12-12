import sys,numpy as np
from PIL import Image
ims=[]
x0,y0,w,h=[int(v) for v in sys.argv[2:6]]
for fn in sys.argv[6:]:
    a=np.fromfile(fn,dtype=np.uint8); n=len(a)//(640*288*3); g=a[:n*640*288*3].reshape(n,288,640,3)
    m=np.median(g[20:60],axis=0).astype(np.uint8)
    ims.append(Image.fromarray(m[y0:y0+h,x0:x0+w]).resize((w*2,int(h*2.5)),Image.NEAREST))
W=Image.new('RGB',(sum(i.width for i in ims)+8*len(ims),ims[0].height),(255,0,255)); x=0
for im in ims: W.paste(im,(x,0)); x+=im.width+8
W.save(sys.argv[1])
