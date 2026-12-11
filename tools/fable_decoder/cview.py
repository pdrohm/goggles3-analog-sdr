#!/usr/bin/env python3
"""cview.py prefix name... -> PNG of the rows of each capture decoded by fpv_host (stacked)"""
import sys, numpy as np
from PIL import Image
pre=sys.argv[1]; out=sys.argv[2]; tiles=[]
for nm in sys.argv[3:]:
    a=np.fromfile(f"{pre}_{nm}.f32",'<f4').reshape(-1,640)
    hi=4.6
    tiles.append((np.clip((a+0.3)/(hi+0.3),0,1)*255).astype(np.uint8))
    tiles.append(np.full((4,640),128,np.uint8))
Image.fromarray(np.vstack(tiles)).save(out)
