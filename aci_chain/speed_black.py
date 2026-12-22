# Black points of the Tracking compound (TASK_artus_studio_speed.md, section 4): the measure of compound_mc_check.py (3) on the C++ outputs
# dumped by tools\speed (mode black): black spots = output smoothed (sigma 0.16 mm) < 2 gray where the 0 deg image smoothed >= 10,
# plus points without data (L at the floor). Configurations: sharp, tracking, mean, mean_mc (mean rule + motion compensation),
# tracking_norefine. Where the spots are (depth, lateral) and in which outputs.
# py speed_black.py [dumps dir] [out file]
import numpy as np, os, sys
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr

D = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\speed\dumps'
OUT = sys.argv[2] if len(sys.argv) > 2 else r'C:\rx\results\speed\black.txt'
VIVO = r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin'
GAIN, DR, PX, FIRST = 52.0, 68.0, 0.04, 5
rep = open(OUT, 'w', encoding='utf-8')


def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()


noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
fr = cm.load_rf5(VIVO)
S, B = fr[0][0].shape
off = cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, GAIN)
bx0 = fr[0][1]; step = (bx0[-1] - bx0[0]) / (B - 1)
zg = np.arange(0, int(S * cm.DZ / PX) // 4 * 4) * PX
xg = bx0.min() + np.arange(int((bx0.max() - bx0.min()) / PX) // 4 * 4) * PX
ci, cj = zg / cm.DZ, (xg - bx0[0]) / step


def to_gray(L):
    Lg = nd.map_coordinates(L.astype(np.float64), np.meshgrid(ci, cj, indexing='ij'), order=1, mode='nearest')
    ox = np.interp(ci, np.arange(len(off[0])), off[0])[:, None]
    return np.clip(np.floor(68.5 + 256.0 / DR * (Lg + ox + GAIN - 46.0) + 0.5), 0, 255).astype(np.uint8)


sm = lambda g: nd.gaussian_filter(g.astype(np.float64), 4, mode='mirror', truncate=4.0)
CFG = ['sharp', 'tracking', 'mean', 'mean_mc', 'tracking_norefine']
P('black points (measure of compound_mc_check.py 3): C++ outputs of the current code, COMP1 20.01.41, outputs %d..%d, Gain %g, DR %g' % (FIRST, len(fr) - 1, GAIN, DR))
P('xg %.2f..%.2f mm (beam x), zg 0..%.1f mm' % (xg[0], xg[-1], zg[-1]))
tot = {}
where = {}
for c in CFG:
    mcf = {}
    fn = os.path.join(D, 'blk_%s_mc.txt' % c)
    if os.path.exists(fn):
        for ln in open(fn):
            a = ln.split(); mcf[int(a[0])] = int(a[1])
    n = 0; per = []; zs = []; xs = []
    for i in range(FIRST, len(fr)):
        f = os.path.join(D, 'blk_%s_%02d.f32' % (c, i))
        if not os.path.exists(f): continue
        Lo = np.fromfile(f, np.float32).reshape(S, B)
        j0 = max(j for j in range(i + 1) if abs(fr[j][2]) < 1e-6)
        g0 = to_gray(cr.lev20(fr[j0][0].astype(np.float64), 0.5))
        g = to_gray(Lo)
        m = (sm(g) < 2) & (sm(g0) >= 10)
        nd_ = int((Lo <= 20 * np.log10(0.5) + 1e-3).sum())
        k = int(m.sum()) + nd_
        n += k; per.append((i, k, nd_, mcf.get(i, 0)))
        if m.any():
            iz, ix = np.nonzero(m); zs += list(zg[iz]); xs += list(xg[ix])
    tot[c] = n; where[c] = (np.array(zs), np.array(xs))
    P('\n%-18s black points %6d; per output (k: points, of them no data, compensated): %s' % (c, n, ' '.join('%d:%d/%d/%d' % t for t in per if t[1])))
    if zs:
        z, x = where[c]
        P('   depth %.1f..%.1f mm (median %.1f), lateral %.2f..%.2f mm (median %.2f); right of x = %.1f (last 3 mm): %.0f %%' % (
            z.min(), z.max(), np.median(z), x.min(), x.max(), np.median(x), xg[-1] - 3, 100.0 * (x > xg[-1] - 3).mean()))
P('\nsummary: ' + ', '.join('%s %d' % (c, tot[c]) for c in CFG))
rep.close()
