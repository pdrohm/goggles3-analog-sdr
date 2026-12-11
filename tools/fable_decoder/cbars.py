#!/usr/bin/env python3
"""cbars.py prefix_name.uv: check the colour bars decoded by fpv_host (C) from the synthetic capture."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import sim_color as S
CW=128; a=np.fromfile(sys.argv[1],np.float32).reshape(-1,3,CW); U=a[:,0]; V=a[:,1]
xs=10.2+52.0*np.arange(CW)/(CW-1); a0,a1=10.5,62.0; errs=[]
for b,(c,nm) in enumerate(zip(S.BARS,S.NAMES)):
    lo=a0+(a1-a0)*(b+0.3)/8; hi=a0+(a1-a0)*(b+0.7)/8; m=(xs>lo)&(xs<hi)
    u=U[20:-5,m]; v=V[20:-5,m]; y,tu,tv=S.yuv(*c); mu,mv=u.mean(),v.mean(); st=np.hypot(tu,tv)
    dh=np.degrees(np.angle((mu+1j*mv)*np.conj(tu+1j*tv))) if st>0.01 else 0
    if st>0.01: errs.append(abs(dh))
    print(f"   {nm:8s} true U {tu:+.2f} V {tv:+.2f} | C got U {mu:+.2f} V {mv:+.2f} | hue err {dh:+5.0f} deg, sat x{np.hypot(mu,mv)/st if st>0.01 else 0:4.2f}, noise {np.hypot(u.std(),v.std())/1.414:.3f}")
print(f"   worst hue error {max(errs):.0f} deg")
# edge position: yellow->cyan and red->blue transitions in V
