import sys,numpy as np
from paldec import *
R='~/Documents/Pedro/goggles3-analog-sdr/results/step7_iq/r4m/'
name,row='p0c_6',125
lanes=load(R+name+'.iq'); o=decode(R+name+'.iq',verbose=False)
s=int(o['ph']+row*o['L'])
z=lanes[1]; z=z-z.mean()
for c0 in (740,840,500):
    seg=z[s+c0:s+c0+49]; f=np.angle(seg[1:]*np.conj(seg[:-1]))*fs/2/np.pi/1e6
    print(c0,"f:"," ".join(f"{x:+.1f}" for x in f)); print("   a:"," ".join(f"{abs(x):.0f}" for x in seg))
# spectrum of bright region segments vs gray
def sp(c0,n=128):
    P=0
    for r in range(110,160):
        s=int(o['ph']+r*o['L'])+c0; seg=z[s:s+n]*np.hanning(n); P=P+np.abs(np.fft.fftshift(np.fft.fft(seg)))**2
    fr=np.fft.fftshift(np.fft.fftfreq(n,1/fs))/1e6
    print(c0," ".join(f"{10*np.log10(P[i:i+8].mean()):.0f}" for i in range(0,n,8)))
print("spectrum bins of 0.96MHz from -7.68:")
sp(760); sp(840); sp(450)
