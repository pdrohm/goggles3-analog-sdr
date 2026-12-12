import sys,numpy as np
from PIL import Image
a=np.fromfile(sys.argv[1],dtype=np.uint8); n=len(a)//(640*288*3); g=a[:n*640*288*3].reshape(n,288,640,3)
k=int(sys.argv[3]) if len(sys.argv)>3 else n//2
Image.fromarray(g[k]).resize((768,576),Image.BILINEAR).save(sys.argv[2]); print(n)
