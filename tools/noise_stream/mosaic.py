import sys, numpy as np
from PIL import Image
src, out = sys.argv[1], sys.argv[2]; start = int(sys.argv[3]) if len(sys.argv)>3 else 8
a = np.fromfile(src, dtype=np.uint8); n = len(a)//(640*288*3); a = a[:n*640*288*3].reshape(n,288,640,3)
sh = Image.new('RGB', (400*4, 288*4))
for k in range(16):
    i = start + k
    if i < n: sh.paste(Image.fromarray(a[i]).resize((400,288),Image.BILINEAR), (400*(k%4), 288*(k//4)))
sh.save(out)
