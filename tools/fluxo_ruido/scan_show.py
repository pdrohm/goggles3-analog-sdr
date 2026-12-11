# show RAM words whose majority value changes with the signal level (hookx g_scan_tbl dumps)
import sys, numpy as np, os
for fn in sys.argv[1:]:
    base = int(os.path.basename(fn).split('_')[1].split('.')[0], 16)
    t = np.fromfile(fn, dtype=np.uint32).reshape(-1, 5)
    for i, r in enumerate(t):
        cnt = [(int(r[4]) >> (8*c)) & 255 for c in range(4)]
        vals = [(c, int(r[c])) for c in range(4) if cnt[c] >= 6]
        if len(vals) >= 2 and len(set(v for _, v in vals)) > 1:
            print('0x%08x  '%(base + 4*i) + '  '.join('L%d=%08x(n%d)'%(c, v, cnt[c]) for c, v in vals))
