# test data with writer pauses: records (64-byte header + 65472 samples).  In 2 of 3 records a pause of ~92K samples
# is cut out at a random place; the header says (offset up to 12K samples before the place, count).
# mkrec2.py in.bin out_marked.rec out_unmarked.rec [seed]   (unmarked: same data, events blanked)
import sys, numpy as np, struct
a = np.fromfile(sys.argv[1], dtype=np.uint8); rng = np.random.default_rng(int(sys.argv[4]) if len(sys.argv) > 4 else 1)
NS = 65472; o = 0; seq = 0; A = []; B = []
while o + NS + 200000 <= len(a):
    ev_off, ev_m = 0xffffffff, 0
    if seq % 3 != 0:
        place = int(rng.integers(13000, NS - 2000)); m = int(rng.integers(80000, 100000))
        body = a[o:o+place].tobytes() + a[o+place+m:o+m+NS].tobytes(); o += m
        ev_off, ev_m = place - int(rng.integers(0, 12000)), m
    else: body = a[o:o+NS].tobytes()
    o += NS
    A.append(struct.pack('<16I', 0xf8a55a8f, seq, 0, NS, 0,0,0,0,0,0,0, ev_off, ev_m, 0xffffffff, 0, 0) + body)
    B.append(struct.pack('<16I', 0xf8a55a8f, seq, 0, NS, 0,0,0,0,0,0,0, 0xffffffff, 0, 0xffffffff, 0, 0) + body); seq += 1
open(sys.argv[2], 'wb').write(b''.join(A)); open(sys.argv[3], 'wb').write(b''.join(B)); print('records', seq)
