import numpy as np, sys
a = np.fromfile(sys.argv[1], dtype=np.int8).astype(np.int16)
rows = np.loadtxt(sys.argv[2]); pix = np.fromfile(sys.argv[3], dtype=np.float32).reshape(-1,640)
L2 = 2*983.04
vs = np.where(rows[:,5]==1)[0]
def show(field, frow, x0=380, n=48):
    lo, hi = vs[field], vs[field+1]
    idx = [i for i in range(lo,hi) if rows[i,2]==frow]
    if not idx: print('field',field,'row',frow,'missing'); return
    i = idx[0]; t = rows[i,1]-L2 + 10.2*15.36 + x0*52*15.36/639
    t = int(t); c = a[t:t+n]
    print('field %d frow %d chunk %d  blank %.2f  pix[x0:x0+38:1] mean %.2f sd %.2f'%(field, frow, t//65536, rows[i,6], pix[i,x0:x0+38].mean(), pix[i,x0:x0+38].std()))
    print('   pix: '+' '.join('%5.1f'%v for v in pix[i,x0:x0+38:3]))
    print('   raw: '+' '.join('%4d'%v for v in c))
for f in (10,11,12,40,41,42): 
    for r in (210, 211): show(f, r)
print('----')
for r in (70, 95, 100, 105): show(41, r, 200, 64)
t0 = int(rows[vs[41],1]); 
# per-64K-chunk boundaries inside field 41
print('field 41 starts at sample', t0, 'chunk', t0/65536.0, ' row 87 at chunk', [rows[i,1]/65536.0 for i in range(vs[41],vs[42]) if rows[i,2]==87], 'row 112', [rows[i,1]/65536.0 for i in range(vs[41],vs[42]) if rows[i,2]==112])
