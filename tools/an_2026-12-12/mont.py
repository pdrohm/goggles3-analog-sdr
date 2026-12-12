import sys,numpy as np
from PIL import Image
k=int(sys.argv[2]); ims=[]
for fn in sys.argv[3:]:
    a=np.fromfile(fn,dtype=np.uint8); n=len(a)//(640*288*3); g=a[:n*640*288*3].reshape(n,288,640,3)
    ims.append(Image.fromarray(g[min(k,n-1)]).resize((640,480),Image.BILINEAR))
W=Image.new('RGB',(640*len(ims),480))
for i,im in enumerate(ims): W.paste(im,(640*i,0))
W.save(sys.argv[1])
