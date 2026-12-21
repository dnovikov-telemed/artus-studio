"""Diagnostic picture: sharp | tracking with black spots (smoothed sigma 0.16 mm: tracking < 2 where sharp >= 10) in red,
for one saved vivo frame; prints the counts per saved frame."""
import sys, glob, os
import numpy as np
from scipy import ndimage as nd
from PIL import Image
sm = lambda g: nd.gaussian_filter(g.astype(np.float64), 4, mode='mirror', truncate=4.0)
d = sys.argv[1]
for f in sorted(glob.glob(os.path.join(d, '*.npy'))):
    a = np.load(f)
    sh, tr = a[1], a[3]
    b = (sm(tr) < 2) & (sm(sh) >= 10)
    zz, xx = np.nonzero(b)
    print(os.path.basename(f), 'spots', int(b.sum()), ('rows %d..%d cols %d..%d' % (zz.min(), zz.max(), xx.min(), xx.max())) if b.any() else '')
    if os.path.basename(f) == sys.argv[2]:
        rgb = np.stack([tr, tr, tr], -1).copy(); rgb[b] = (255, 0, 0)
        both = np.concatenate([np.stack([sh, sh, sh], -1), rgb], 1)
        Image.fromarray(both[::2, ::2]).save(sys.argv[3])
