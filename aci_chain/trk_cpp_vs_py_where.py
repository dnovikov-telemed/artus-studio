# where C++ and Python Tracking outputs differ (one output of a record): rows / beams histogram of |dL| > 0.05 dB
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_trk as tr
name, cname, K = sys.argv[1], sys.argv[2], int(sys.argv[3])
TV = r'C:\rx\aci_chain\test_vectors_compound_rules'
fr, z0 = tr.load_rec(name)
fr = fr[:K + 1]
S, B = fr[0][0].shape
ox = np.fromfile(os.path.join(TV, 'offx_vivo.f64'))[:S]; og = np.fromfile(os.path.join(TV, 'offg_vivo.f64'))[:S]
diag = {}
res, st = tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=ox, off_g=og, dr=68.0, noise=cm.load_noise(cm.NOISE_FILE), z0=z0, diag=diag)
r = res[K]
Lp = r['Lo'].astype(np.float64)
Lc = np.fromfile(os.path.join(r'C:\rx\results\speed\dumps', 'trk_%s_new_%02d.f32' % (cname, K)), np.float32).reshape(S, B).astype(np.float64)
d = np.abs(Lc - Lp); bad = d > 0.05
print('est', {k: (np.round(v, 4).tolist() if isinstance(v, np.ndarray) else v) for k, v in r['est'].items() if k in ('corr', 'px', 'pz', 's', 'mode', 'rc', 'nblk')})
print('slots', r['slots'])
print('bad %d, by row bands of 100:' % bad.sum(), [int(bad[i:i + 100].sum()) for i in range(0, S, 100)])
print('by beam bands of 32:', [int(bad[:, j:j + 32].sum()) for j in range(0, B, 32)])
dg = diag[K]
hole = dg['W'][-1] > 0
print('bad in hole %d of hole px %d; bad not hole %d' % (int((bad & hole).sum()), int(hole.sum()), int((bad & ~hole).sum())))
for i, k in enumerate(dg['keys'][:-1]):
    Wk = dg['W'][i]; part = (Wk > 0.02) & (Wk < 0.98)
    print('layer %s: bad where 0.02 < W < 0.98: %d of %d' % (k, int((bad & part).sum()), int(part.sum())))
print('beams of the last band, bad per beam:', [int(bad[:, j].sum()) for j in range(B - 40, B)])
print('mean signed dL %.4f, mean |dL| %.4f' % (float((Lc - Lp).mean()), float(d.mean())))
