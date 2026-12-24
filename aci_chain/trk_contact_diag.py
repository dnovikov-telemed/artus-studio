# Diagnostics: C++ vs Python per output of one scenario (TASK_artus_studio_tracking_contact.md)
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
name = sys.argv[1]
sys.argv = [sys.argv[0], 'diag_only']
import trk_contact_checks as tc
import compound_motion as cm, compound_trk as tr, trk_synth as ts
bld, ax, dl, ps = tc.SC[name]
subs = bld()
fr, z0, dz = ts.frames_of(subs, ax)
ox, og = tc.offsets_for(subs[0].I.shape[0], ax)
meta = tc.load_meta(name, ax)
rows = []
tr.run(fr, dz, cm.OFFSETS, noise=tc.noise, z0=z0, off_x=ox, off_g=og, dr=68.0, cb=lambda o: rows.append(o))
for o in rows:
    k = o['idx']; m = meta[k]
    Lc = tc.load_L(name, ax, k, m)
    d = np.abs(Lc.astype(np.float64) - o['Lo'].astype(np.float64))
    bad = d > 0.05
    if bad.any():
        ii, jj = np.nonzero(bad)
        print('%3d step %d mc %s: bad %d (%.3f %%), max %.3f; rows %d..%d, beams %d..%d' % (k, m['step'], o['mc'], bad.sum(), 100 * bad.mean(), d.max(), ii.min(), ii.max(), jj.min(), jj.max()))
    else:
        print('%3d step %d mc %s: ok, max %.4f' % (k, m['step'], o['mc'], d.max()))
