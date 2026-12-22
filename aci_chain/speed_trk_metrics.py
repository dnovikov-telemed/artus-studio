# Tracking metrics on the C++ outputs (TASK_artus_studio_speed.md, section 4): old code 727adb9 (dumps trk_<rec>_ref_<k>.f32) and the
# current code (trk_<rec>_new_<k>.f32), dumped by tools\speed (mode cmp). Metrics as compound_mc_check.py (3):
#   lag - lateral shift of the output against the newest subframe warped onto the 0 deg grid (2..25 mm, structures band);
#   detail - high-pass sd of the output / of the 0 deg image (2..35 mm, -13..13 mm); sway - lower (24..44) minus upper (3..18) lateral
#   shift between consecutive outputs, sd.
# Records: vivo = COMP1 20.01.41 (point 4, 36 ms), hilb = HILB1 19.52.13 neck "20 frames comp" (point 3 -> pc_hilbert.to_iq shift 3, 22.2 ms).
# py speed_trk_metrics.py [dumps dir] [out file]
import numpy as np, os, sys
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr
import compound_mc as mc
import pc_hilbert as ph
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
from rf5 import read_rf5

D = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\speed\dumps'
OUT = sys.argv[2] if len(sys.argv) > 2 else r'C:\rx\results\speed\trk_metrics.txt'
REC = {'vivo': (r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin', 0.036),
       'hilb': (r'C:\rx\recordings\HILB1\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin', 0.0222)}
GAIN, DR, PX, Q, FIRST = 52.0, 68.0, 0.04, 4, 5
rep = open(OUT, 'w', encoding='utf-8')


def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()


noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)


def load(path, dt):
    out = []
    for k, (h, I, Qr) in enumerate(read_rf5(path)):
        if h['src'] == 3:
            I, Qr = ph.to_iq(I, 3)
        Pw = I.astype(np.float32) ** 2 + Qr.astype(np.float32) ** 2
        out.append((Pw, h['beam_x_um'] / 100.0, float(h['angle'][0]), dt * k))
    return out


gb = lambda z, s: nd.gaussian_filter(z, s, mode='mirror', truncate=4.0)
bandp = lambda z: gb(z, 2) - gb(z, 14)
g2 = lambda g: mc.down_n(g.astype(np.float64), Q)


def ccoeff(a, t):
    th, tw = t.shape
    tz = t - t.mean(); tt = np.sqrt((tz * tz).sum())
    win = np.lib.stride_tricks.sliding_window_view(a, (th, tw)); n = th * tw
    s1 = win.sum(axis=(2, 3)); s2 = np.einsum('abij,abij->ab', win, win); num = np.einsum('abij,ij->ab', win, tz)
    return num / (np.sqrt(np.maximum(s2 - s1 * s1 / n, 1e-12)) * tt)


def pkz(A, B, za, zb, sx=3., sz=.8):
    c = PX * Q; a, b = bandp(A), bandp(B); w2 = b.shape[1]
    X, Z = int(sx / c), int(sz / c); i0, i1 = max(int(za / c), Z), min(int(zb / c), b.shape[0] - Z)
    R = ccoeff(a[i0 - Z:i1 + Z], b[i0:i1, X:w2 - X])
    j = np.unravel_index(R.argmax(), R.shape); f = lambda l, m, r: 0 if l - 2 * m + r == 0 else .5 * (l - r) / (l - 2 * m + r)
    dx = f(R[j[0], j[1] - 1], R[j], R[j[0], j[1] + 1]) if 0 < j[1] < R.shape[1] - 1 else 0
    dz = f(R[j[0] - 1, j[1]], R[j], R[j[0] + 1, j[1]]) if 0 < j[0] < R.shape[0] - 1 else 0
    return (X - j[1] - dx) * c, (Z - j[0] - dz) * c, R.max()


res = {}
for name, (path, dt) in REC.items():
    fr = load(path, dt)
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

    def valid_on(v):
        return nd.map_coordinates(v.astype(np.float64), np.meshgrid(ci, cj, indexing='ij'), order=1, mode='constant', cval=0) > 0.99

    def warped(idx):
        P_, bx, th, _ = fr[idx]
        j0 = max(i for i in range(idx + 1) if abs(fr[i][2]) < 1e-6)
        xgr = fr[j0][1]; zz = np.arange(S) * cm.DZ
        if abs(th) < 1e-6: return P_.astype(np.float64), np.ones((S, B), bool)
        d = cm.OFFSETS.get(round(np.degrees(th), 1), 0.0)
        W, v = mc.warp(P_, bx, th, cm.DZ, xgr, zz, d, 'corrected')
        return W.astype(np.float64) * (10.0 ** ((0.417 + 0.05657 * zz) / 10.0))[:, None], v

    ixs = lambda x: int(round((x - xg[0]) / PX)); izs = lambda z: int(round((z - zg[0]) / PX))
    sl = (slice(izs(2), izs(35)), slice(ixs(-13), ixs(13)))
    hp = lambda g: gb(g.astype(np.float64), 1.5) - gb(g.astype(np.float64), 12)
    P('\n== %s: %s, %d subframes %d x %d, %.1f ms apart' % (name, os.path.basename(path), len(fr), S, B, dt * 1000))
    refs = {}
    for i in range(FIRST, len(fr)):
        Wn, vn = warped(i); v = valid_on(vn)
        j0 = max(j for j in range(i + 1) if abs(fr[j][2]) < 1e-6)
        refs[i] = (to_gray(cr.lev20(Wn, 0.5)) * v, to_gray(cr.lev20(fr[j0][0].astype(np.float64), 0.5)))
    res[name] = {}
    for code in ('ref', 'new'):
        seq = []
        for i in range(FIRST, len(fr)):
            f = os.path.join(D, 'trk_%s_%s_%02d.f32' % (name, code, i))
            if os.path.exists(f): seq.append((i, to_gray(np.fromfile(f, np.float32).reshape(S, B))))
        if not seq: P('   %s: no dumps' % code); continue
        lg = [pkz(g2(g), g2(refs[i][0]), 2, 25, 4., 1.)[0] for i, g in seq]
        det = [hp(g)[sl].std() / hp(refs[i][1])[sl].std() for i, g in seq]
        sw = [pkz(g2(seq[k][1]), g2(seq[k + 1][1]), 24, 44, 5.)[0] - pkz(g2(seq[k][1]), g2(seq[k + 1][1]), 3, 18, 5.)[0] for k in range(len(seq) - 1)]
        m = dict(lag_mean=float(np.mean(np.abs(lg))), lag_max=float(np.max(np.abs(lg))), detail=float(np.mean(det)), sway_sd=float(np.std(sw)), n=len(seq))
        res[name][code] = m
        P('   %-3s outputs %2d: lag from the newest subframe mean %.3f max %.3f mm | detail of 0 deg %.3f | sway sd %.3f mm' % (code, m['n'], m['lag_mean'], m['lag_max'], m['detail'], m['sway_sd']))
        P('       lag per output (mm): ' + ' '.join('%d:%+.3f' % (i, l) for (i, _), l in zip(seq, lg)))
P('\nrequirements (task, section 4): lag mean <= 0.10, max <= 0.20 mm; detail >= before - 0.03; sway <= 0.15 mm')
for name, r in res.items():
    if 'new' in r and 'ref' in r:
        n, o = r['new'], r['ref']
        P('   %s: lag %.3f/%.3f mm (%s), detail %.3f vs before %.3f (%s), sway %.3f mm (%s)' % (
            name, n['lag_mean'], n['lag_max'], 'OK' if n['lag_mean'] <= 0.10 and n['lag_max'] <= 0.20 else 'FAILED',
            n['detail'], o['detail'], 'OK' if n['detail'] >= o['detail'] - 0.03 else 'FAILED', n['sway_sd'], 'OK' if n['sway_sd'] <= 0.15 else 'FAILED'))
rep.close()
