import sys,numpy as np
from paldec import *
R='~/Documents/Pedro/goggles3-analog-sdr/results/step7_iq/r4m/'
name='p0c_6'
lanes=load(R+name+'.iq'); o=decode(R+name+'.iq',verbose=False)
for li in (0,1):
  z=lanes[li]
  for row in (125,130):
    s=int(o['ph']+row*o['L'])+760; n=160
    seg=z[s:s+n]; P=np.abs(np.fft.fftshift(np.fft.fft(seg*np.hanning(n),512)))**2
    fr=np.fft.fftshift(np.fft.fftfreq(512,1/fs))/1e6
    pk=signal.find_peaks(10*np.log10(P),prominence=6)[0]
    pk=pk[np.argsort(P[pk])[::-1][:8]]
    print(li,row,"peaks:",", ".join(f"{fr[i]:+.2f}MHz {10*np.log10(P[i]):.0f}dB" for i in pk), "| mean IQ",seg.mean().round(1))
