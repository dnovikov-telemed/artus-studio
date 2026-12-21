"""Diagnostic: where are the 'black points' of Tracking (gray 0) compared to Sharp, in the saved vivo frames;
mean gray by depth band (rows of 104 = ~5 mm) sharp vs tracking."""
import sys, glob, os
import numpy as np
d = sys.argv[1]
for f in sorted(glob.glob(os.path.join(d, '*.npy'))):
    a = np.load(f)
    sdk, sh, sm, tr = [x.astype(np.float64) for x in a]
    b = (a[3] == 0) & (a[1] >= 10)
    rows = []
    for r0 in range(0, 1248, 156):
        s = slice(r0, r0 + 156)
        rows.append('%.1f/%.1f' % (sh[s].mean(), tr[s].mean()))
    print(os.path.basename(f), 'black', int(b.sum()), 'sharp/tracking mean gray by depth:', ' '.join(rows))
