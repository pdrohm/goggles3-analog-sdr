import sys,numpy as np
from PIL import Image
a=np.fromfile(sys.argv[1],dtype=np.uint8); n=len(a)//(640*288*3); g=a[:n*640*288*3].reshape(n,288,640,3)
k=int(sys.argv[3]); x0,y0,w,h=[int(v) for v in sys.argv[4:8]]
im=Image.fromarray(g[k][y0:y0+h,x0:x0+w]); im=im.resize((w*3,int(h*3*1.25)),Image.NEAREST); im.save(sys.argv[2])
