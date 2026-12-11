# test data: cut a phase stream into hookx records (64-byte header + 65472 samples), dropping samples between
# records like the radio does.  mkrec.py in.bin out_marked.rec out_unmarked.bin [seed]
import sys, numpy as np, struct
a = np.fromfile(sys.argv[1], dtype=np.uint8); rng = np.random.default_rng(int(sys.argv[4]) if len(sys.argv) > 4 else 1)
NS = 65472; o = 0; seq = 0; rec = []; raw = []
while o + NS <= len(a):
    sk = 0
    if seq % 3 == 2: sk = int(rng.integers(30000, 60000)) & ~3
    o += sk
    if o + NS > len(a): break
    h = struct.pack('<16I', 0xf8a55a8f, seq, sk, NS, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    rec.append(h); rec.append(a[o:o+NS].tobytes()); raw.append(a[o:o+NS].tobytes()); o += NS; seq += 1
open(sys.argv[2], 'wb').write(b''.join(rec)); open(sys.argv[3], 'wb').write(b''.join(raw)); print('records', seq)
