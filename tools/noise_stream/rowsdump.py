import numpy as np, sys
rows = np.loadtxt(sys.argv[1]); pix = np.fromfile(sys.argv[2], dtype=np.float32).reshape(-1,640)
vs = np.where(rows[:,5]==1)[0]; f = int(sys.argv[3]); r0=int(sys.argv[4]); r1=int(sys.argv[5])
print('line_no t_end frow good blank amp jump | sync_ok bad gone paref e run | pix mean sd  dt_lines')
prev=None
for i in range(vs[f], vs[f+1]):
    r = rows[i]
    if r0 <= r[2] <= r1 or r[2] < 0:
        dt = (r[1]-prev)/1966.08 if prev else 0
        print('%6d %10d %4d %d %6.2f %5.2f %d | %d %3d %.2f %.2f %6.2f %d | %5.2f %5.2f  %.3f'%(r[0],r[1],r[2],r[4],r[6],r[7],r[8],r[9],r[10],r[11],r[12],r[13],r[14],pix[i].mean(),pix[i].std(),dt))
    prev = r[1]
