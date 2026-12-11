#!/usr/bin/env python3
"""sim_write.py out.iq [snr_db] [f_blank_MHz]: write the synthetic colour-bar capture as a 2-lane int16 file (no header) for fpv_host (FPV_OFF=0)."""
import sys, numpy as np
sys.path.insert(0,'tools/fable_decoder'); import sim_color as S
snr=float(sys.argv[2]) if len(sys.argv)>2 else 27; fb=float(sys.argv[3])*1e6 if len(sys.argv)>3 else -4.8e6
lanes,g=S.make(NL=175,snr_db=snr,f_blank=fb)
v=np.empty((len(lanes[0]),4),np.int16)
for i,z in enumerate(lanes): v[:,2*i]=np.round(z.real); v[:,2*i+1]=np.round(z.imag)
v.tofile(sys.argv[1]); print("wrote",sys.argv[1],len(v),"steps")
