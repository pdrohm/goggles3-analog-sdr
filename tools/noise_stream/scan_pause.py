# words whose majority value differs between "writer runs" (class 0) and "writer paused" (class 1); hookx f8_scan_poll dumps (1024 words)
import sys, numpy as np, os
for fn in sys.argv[1:]:
    base = int(os.path.basename(fn).split('_')[1].split('.')[0], 16)
    t = np.fromfile(fn, dtype=np.uint32).reshape(-1, 5)
    for i, r in enumerate(t):
        c0, c1 = int(r[4]) & 255, (int(r[4]) >> 8) & 255
        if c0 >= 20 and c1 >= 8 and r[0] != r[1]:
            print('0x%08x run=%08x(n%d) pause=%08x(n%d) changes_while_running=%d' % (base + 4*i, r[0], c0, r[1], c1, r[3]))
