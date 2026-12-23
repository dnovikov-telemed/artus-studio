# Metrics of TASK_artus_studio_tracking_fast.md (section 4) on output sequences L [S][B] (Python or C++ dumps); the same code as
# compound_mc_check.py / speed_trk_metrics.py, plus z0 (start depth) and the change between outputs after alignment.
#   lag    - lateral shift of the output against the newest subframe warped onto the 0 deg grid (2..25 mm, structures band), mm;
#   detail - high-pass sd of the output / of the 0 deg image (2..35 mm, -13..13 mm);
#   sway   - lower (24..44 mm) minus upper (3..18 mm) lateral shift between consecutive outputs, sd, mm;
#   change - rms of the gray difference of consecutive outputs after alignment (output k+1 moved back by its shift against k,
#            shift = pkz 3..35 mm), region 2..35 mm x -13..13 mm without 1 mm at its border, gray levels;
#   black  - black spots: output smoothed (sigma 0.16 mm) < 2 gray where the 0 deg image smoothed >= 10, plus points without data.
# Depths are relative to the first sample (z0 is used only for the geometry of the warp and the row offsets).
import numpy as np, os, sys
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr
from compound import warp

GAIN, DR, PX, Q = 52.0, 68.0, 0.04, 4
noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
gb = lambda z, s: nd.gaussian_filter(z, s, mode='mirror', truncate=4.0)
bandp = lambda z: gb(z, 2) - gb(z, 14)
g2 = lambda g: (lambda a: a[:a.shape[0] // Q * Q, :a.shape[1] // Q * Q].reshape(a.shape[0] // Q, Q, a.shape[1] // Q, Q).mean(axis=(1, 3)))(g.astype(np.float64))


def ccoeff(a, t):
    th, tw = t.shape
    tz = t - t.mean(); tt = np.sqrt((tz * tz).sum())
    win = np.lib.stride_tricks.sliding_window_view(a, (th, tw)); n = th * tw
    s1 = win.sum(axis=(2, 3)); s2 = np.einsum('abij,abij->ab', win, win); num = np.einsum('abij,ij->ab', win, tz)
    return num / (np.sqrt(np.maximum(s2 - s1 * s1 / n, 1e-12)) * tt)


def pkz(A, B, za, zb, sx=3., sz=.8):
    """shift (dx, dz, corr) of B relative to A (B = A moved by +d), structures, depth za..zb"""
    c = PX * Q; a, b = bandp(A), bandp(B); w2 = b.shape[1]
    X, Z = int(sx / c), int(sz / c); i0, i1 = max(int(za / c), Z), min(int(zb / c), b.shape[0] - Z)
    R = ccoeff(a[i0 - Z:i1 + Z], b[i0:i1, X:w2 - X])
    j = np.unravel_index(R.argmax(), R.shape); f = lambda l, m, r: 0 if l - 2 * m + r == 0 else .5 * (l - r) / (l - 2 * m + r)
    dx = f(R[j[0], j[1] - 1], R[j], R[j[0], j[1] + 1]) if 0 < j[1] < R.shape[1] - 1 else 0
    dz = f(R[j[0] - 1, j[1]], R[j], R[j[0] + 1, j[1]]) if 0 < j[0] < R.shape[0] - 1 else 0
    return (X - j[1] - dx) * c, (Z - j[0] - dz) * c, R.max()


class Rec:
    """gray conversion and the reference (newest warped) of one record: frames (P, bx, th, t), z0"""
    def __init__(self, frames, z0=0.0):
        self.fr = frames; self.z0 = z0
        S, B = frames[0][0].shape; self.S, self.B = S, B
        self.off = cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, GAIN, z0=z0)
        bx0 = frames[0][1]; step = (bx0[-1] - bx0[0]) / (B - 1)
        self.zg = np.arange(0, int(S * cm.DZ / PX) // 4 * 4) * PX
        self.xg = bx0.min() + np.arange(int((bx0.max() - bx0.min()) / PX) // 4 * 4) * PX
        self.ci, self.cj = self.zg / cm.DZ, (self.xg - bx0[0]) / step
        self.mesh = np.meshgrid(self.ci, self.cj, indexing='ij')
        ixs = lambda x: int(round((x - self.xg[0]) / PX)); izs = lambda z: int(round((z - self.zg[0]) / PX))
        self.ixs, self.izs = ixs, izs
        self.sl = (slice(izs(2), izs(35)), slice(ixs(-13), ixs(13)))
        self.sl_in = (slice(izs(3), izs(34)), slice(ixs(-12), ixs(12)))

    def gray(self, L):
        Lg = nd.map_coordinates(L.astype(np.float64), self.mesh, order=1, mode='nearest')
        ox = np.interp(self.ci, np.arange(len(self.off[0])), self.off[0])[:, None]
        return np.clip(np.floor(68.5 + 256.0 / DR * (Lg + ox + GAIN - 46.0) + 0.5), 0, 255).astype(np.uint8)

    def valid_on(self, v):
        return nd.map_coordinates(v.astype(np.float64), self.mesh, order=1, mode='constant', cval=0) > 0.99

    def warped(self, idx):
        P_, bx, th, _ = self.fr[idx]
        j0 = max(i for i in range(idx + 1) if abs(self.fr[i][2]) < 1e-6)
        xg = self.fr[j0][1]; S, B = P_.shape; zz = self.z0 + np.arange(S) * cm.DZ
        if abs(th) < 1e-6: return P_.astype(np.float64), np.ones((S, B), bool)
        d = cm.OFFSETS.get(round(np.degrees(th), 1), 0.0)
        W, v = warp(P_, bx, th, cm.DZ, xg, zz, d, 'corrected', self.z0)
        return W.astype(np.float64) * (10.0 ** ((0.417 + 0.05657 * zz) / 10.0))[:, None], v

    def ref(self, idx):
        Wn, vn = self.warped(idx); v = self.valid_on(vn)
        j0 = max(j for j in range(idx + 1) if abs(self.fr[j][2]) < 1e-6)
        return self.gray(cr.lev20(Wn, 0.5)) * v, self.gray(cr.lev20(self.fr[j0][0].astype(np.float64), 0.5))


hp = lambda g: gb(g.astype(np.float64), 1.5) - gb(g.astype(np.float64), 12)


def metrics(rec, seq, refs=None):
    """seq: list of (idx, L); returns dict and per-output lags"""
    refs = refs or {}
    gs = []
    for i, L in seq:
        if i not in refs: refs[i] = rec.ref(i)
        gs.append((i, rec.gray(L)))
    lg = [pkz(g2(g), g2(refs[i][0]), 2, 25, 4., 1.)[0] for i, g in gs]
    det = [hp(g)[rec.sl].std() / hp(refs[i][1])[rec.sl].std() for i, g in gs]
    sw = []; ch = []
    for k in range(len(gs) - 1):
        a, b = gs[k][1], gs[k + 1][1]
        A, B_ = g2(a), g2(b)
        sw.append(pkz(A, B_, 24, 44, 5.)[0] - pkz(A, B_, 3, 18, 5.)[0])
        dx, dz, _ = pkz(A, B_, 3, 35, 5., 1.)
        bal = nd.shift(b.astype(np.float64), (-dz / PX, -dx / PX), order=1, mode='nearest')
        ch.append(float(np.sqrt(np.mean((bal[rec.sl_in] - a[rec.sl_in].astype(np.float64)) ** 2))))
    sm = lambda g: gb(g.astype(np.float64), 4)
    blk = 0; spots = 0; nodata = 0; right3 = 0
    for (i, g), (_, L) in zip(gs, seq):
        sp_ = (sm(g) < 2) & (sm(refs[i][1]) >= 10)
        spots += int(sp_.sum()); nodata += int((L <= 20 * np.log10(0.5) + 1e-3).sum())
        right3 += int(sp_[:, rec.ixs(rec.xg[-1] - 3):].sum())
    blk = spots + nodata
    return dict(lag_mean=float(np.mean(np.abs(lg))), lag_max=float(np.max(np.abs(lg))), detail=float(np.mean(det)),
                sway_sd=float(np.std(sw)) if sw else 0.0, change=float(np.mean(ch)) if ch else 0.0, black=blk, n=len(gs),
                black_spots=spots, black_nodata=nodata, black_spots_right3mm=right3,
                det_list=[round(float(x), 3) for x in det], ch_list=[round(x, 2) for x in ch], sw_list=[round(float(x), 3) for x in sw]), lg, refs
