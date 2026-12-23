# where do the black spots at the right edge of the 20.01.41 Tracking outputs come from (TASK_artus_studio_tracking_fast.md, 2.4)
import numpy as np, os, sys
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_rules as cr, compound_trk as tr
import trk_fast_metrics as tm
for a in sys.argv[1:]:
    if a.startswith('diag:'): tr.DIAG[a[5:]] = True
    if a.startswith('wrel:'): tr.CLAMP_WREL = float(a[5:])
    if a.startswith('bdb:'): tr.BLACK_DB = float(a[4:])
QUIET = 'quiet' in sys.argv[1:]
fr, z0 = tr.load_rec('vivo')
rec = tm.Rec(fr, z0)
diag = {}
res, _ = tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=rec.off[0], off_g=rec.off[1], noise=tm.noise, diag=diag)
sm = lambda g: tm.gb(g.astype(np.float64), 4)
S, B = fr[0][0].shape
tot = 0
for r in res:
    if r is None or r['idx'] < 5 or r['idx'] not in diag: continue
    i = r['idx']
    g = rec.gray(r['Lo']); ref0 = rec.ref(i)[1]
    sp = (sm(g) < 2) & (sm(ref0) >= 10)
    n = int(sp.sum()); tot += n
    if n == 0 or QUIET:
        if not QUIET: print(i, r['key'], 'spots 0')
        continue
    zz, xx = np.nonzero(sp)
    # native pixel of the spot centre
    zi = int(np.median(zz)); xi = int(np.median(xx))
    ni = int(round(rec.ci[zi])); nj = int(round(rec.cj[xi]))
    d = diag[i]
    print('%2d key %+4d spots %d at z %.2f mm x %.2f mm (native %d, %d) gray out %d ref0 %d' % (i, r['key'], n, rec.zg[zi], rec.xg[xi], ni, nj, g[zi, xi], ref0[zi, xi]))
    win = (slice(max(ni - 8, 0), ni + 9), slice(max(nj - 2, 0), min(nj + 3, B)))
    for k, W, Ld, V in zip(d['keys'], d['W'], d['Ldb'], d['V']):
        print('     layer %-5s W %.3f  L %.1f dB  valid %.2f' % (k, float(W[win].mean()), float(Ld[win].mean()), float(V[win].mean())))
    print('     base %.1f dB  detail %+.1f dB  out %.1f dB  0deg raw %.1f dB' % (float(d['base'][win].mean()), float(d['det'][win].mean()),
          float(r['Lo'][win].mean()), float(cr.lev20(fr[max(j for j in range(i + 1) if abs(fr[j][2]) < 1e-6)][0][win].astype(np.float64), 0.5).mean())))
print('total spots', tot)
