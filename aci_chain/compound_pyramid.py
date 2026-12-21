# Pyramid fusion of compound subframes = CScanConverter2D::FinishScanConversion (C:\rx\usgfw2_src\Usgfw2_Modules\Usgfw2_Modules\Source\
# ScanConverter2\ScanConverter2D.cpp, l. 947-1922), numpy only (Claude, 22.12.2026; TASK_artus_studio_compound_rules.md).
# Started from the prototype recordings\COMP1\analysis_20261221_three_rules\pyr.py; where pyr.py and the C++ file differ, the C++ file
# is followed (line numbers of ScanConverter2D.cpp):
#  - motion detector (SdkGate, step A2, l. 1409-1594): block valid if 2 n >= area of the block clipped by the frame (pyr.py: n >= B^2 / 2);
#    gain = clip(sc / sj, 0.7, 1.4) only if sj > 1, else 1 (l. 1485-1489); applied only where g < 0.999 (l. 1588);
#    only for an odd number of subframes >= 2 (l. 1412); block size clip(int(1.5 / pix + 0.5), 2, 32) (l. 1417-1418);
#  - reconstruction: levels / pixels with den <= 1e-6 are skipped (l. 1785, 1790), residual F = 0 there (pyr.py: den clamped to 1e-6);
#  - mx: kept only for k < K-1 and SEL_T > 0 (l. 1188) - the same values as pyr.py.
# The same file is the reference of the C++ port in ArtUs Studio (AciCompound.cpp, AciPyramid).
import numpy as np

SG = [.30, .40, .45, .60, 1, 1, 1, 1]          # SMALL_GAIN
CT = [18, 15, 12, 8, 0, 0, 0, 0]               # CORE_T
ST = [70, 55, 40, 28, 0, 0, 0, 0]              # SEL_T
QB = [0, 0, 0, 0, 1.5, 1.5, 0, 0]              # Q_BASE
EG = [1, 1, 1, 1, 1.6, 1.4, 1, 1]              # EDGE_GAIN
DLO, DHI, DP = 15.0, 45.0, 0.5                 # DARK_LO, DARK_HI, DARK_PROTECT
SPECKLE, EDGE, SEL = 0.20, 1.0, 1.0            # SPECKLE_STRENGTH, EDGE_STRENGTH, SELECT_STRENGTH
MAX_LEVELS = 7
ACT_EPS = 1.0
K5 = np.array([1, 4, 6, 4, 1], np.float64) / 16
# motion detector
M_BLOCK_MM, M_T, M_FLOOR, M_RELEASE = 1.5, 0.25, 10.0, 0.25


def _filt1(a, axis):
    n = a.shape[axis]
    idx = np.arange(n)
    out = np.zeros_like(a)
    for t, w in zip(range(-2, 3), K5):
        out += w * np.take(a, np.clip(idx + t, 0, n - 1), axis=axis)
    return out


def reduce(a):
    """[1 4 6 4 1]/16 along rows then columns, edges clamped, every 2nd sample: ((h+1)//2, (w+1)//2)"""
    b = _filt1(_filt1(a, 1), 0)
    return b[::2, ::2]


def expand(b, h, w):
    """even positions copy, odd 0.5 (left + right), the last one duplicated; cropped to (h, w)"""
    h2, w2 = b.shape
    bx = np.concatenate([b, b[:, -1:]], 1)
    r = np.empty((h2, 2 * w2)); r[:, 0::2] = b; r[:, 1::2] = 0.5 * (bx[:, :-1] + bx[:, 1:]); r = r[:, :w]
    ry = np.concatenate([r, r[-1:]], 0)
    o = np.empty((2 * h2, w)); o[0::2] = r; o[1::2] = 0.5 * (ry[:-1] + ry[1:])
    return o[:h]


def lerp(row, r):
    r = max(0.0, min(7.0, r)); i = int(r); j = min(i + 1, 7)
    return row[i] + (row[j] - row[i]) * (r - i)


def box3(a):
    """3 x 3 mean, edges clamped"""
    return _box1(_box1(a, 1), 0) / 9.0


def _box1(a, axis):
    n = a.shape[axis]; idx = np.arange(n)
    return sum(np.take(a, np.clip(idx + t, 0, n - 1), axis=axis) for t in (-1, 0, 1))


def levels_of(H, W):
    sz = []; h, w = H, W
    while len(sz) < MAX_LEVELS:
        sz.append((h, w))
        if w < 16 or h < 16: break
        w = (w + 1) // 2; h = (h + 1) // 2
    return sz


def fuse(sub, Wt, pixf, speckle=SPECKLE, edge=EDGE, sel=SEL):
    """sub: list of images on the fusion grid (gate applied), Wt: their weights (mean of max(mask, 0.3), 0 outside) on that grid.
    Returns F (fused) and fill (weighted mean), float64.
    22.12d (TASK_artus_studio_compound_panel.md): speckle / edge / sel - SPECKLE_STRENGTH / EDGE_STRENGTH / SELECT_STRENGTH
    (Compound tab: Smoothing / Edges / Reflectors); the defaults give the 22.12b result bit for bit."""
    SPECKLE, EDGE, SEL = speckle, edge, sel
    ss = float(np.clip(np.log2(pixf / 0.06), -2, 2))
    H, W = sub[0].shape
    sz = levels_of(H, W); K = len(sz)
    WP = []
    for w0 in Wt:
        p = [w0.astype(np.float64)]
        for k in range(K - 1): p.append(reduce(p[-1]))
        WP.append(p)
    s0 = sum(p[0] for p in WP)
    inv0 = np.where(s0 > 1e-6, 1.0 / np.maximum(s0, 1e-6), 0.0)
    fill = sum(p[0] * a for p, a in zip(WP, sub)) * inv0
    num = [0.0] * K; den = [0.0] * K; mx = [0.0] * K
    for a, wp in zip(sub, WP):
        G = [np.where(wp[0] > 0, a, fill).astype(np.float64)]
        for k in range(K - 1): G.append(reduce(G[-1]))
        for k in range(K):
            if k == K - 1:
                num[k] = num[k] + wp[k] * G[k]; den[k] = den[k] + wp[k]; continue
            L = G[k] - expand(G[k + 1], *G[k].shape)
            q = EDGE * lerp(QB, k + ss)
            wf = wp[k]
            if q > 0: wf = wf * (np.sqrt(box3(L * L)) + ACT_EPS) ** q
            num[k] = num[k] + wf * L; den[k] = den[k] + wf
            if lerp(ST, k + ss) > 0:
                mx[k] = np.maximum(mx[k], np.where((wp[k] > .05) & (L > 0), L, 0.0))
    dK = den[K - 1]
    F = np.where(dK > 1e-6, num[K - 1] / np.where(dK > 1e-6, dK, 1.0), 0.0)
    for k in range(K - 2, -1, -1):
        F = expand(F, *sz[k]); r = k + ss
        ok = den[k] > 1e-6
        v = np.where(ok, num[k] / np.where(ok, den[k], 1.0), 0.0)
        gS = 1 + SPECKLE * (lerp(SG, r) - 1); gE = 1 + EDGE * (lerp(EG, r) - 1); T2 = lerp(CT, r) ** 2; TS = lerp(ST, r)
        d = np.clip((DHI - F) / (DHI - DLO), 0, 1) * DP
        g = gE
        if T2 > 0:
            Tv = np.where(v > 0, T2 * (1 + 8 * d), T2); s = v * v / (v * v + Tv); sm = np.where(v < 0, gS + (1 - gS) * d, gS); g = sm + (gE - sm) * s
        o = g * v
        if TS > 0:
            m = mx[k]; TS2 = TS * TS * (1 + 8 * d); m4 = m ** 4
            o = np.where((m > 0) & (m > o), o + (m - o) * SEL * m4 / (m4 + TS2 * TS2), o)
        F = F + np.where(ok, o, 0.0)
    return F, fill


class SdkGate:
    """motion detector of the SDK pyramid (step A2): block means of each subframe vs the centre one, per angle state"""
    def __init__(self):
        self.g = {}; self.shape = None

    def apply(self, sub, val, keys, jc, pixf):
        n = len(sub)
        if not (n >= 2 and n % 2 == 1): return list(sub)
        Bk = int(min(32, max(2, int(1.5 / max(pixf, 1e-3) + 0.5))))
        H, W = sub[0].shape; hb, wb = -(-H // Bk), -(-W // Bk)
        if self.shape != (hb, wb, n): self.g = {}; self.shape = (hb, wb, n)
        ez = [min(k * Bk, H) for k in range(hb + 1)]; ex = [min(k * Bk, W) for k in range(wb + 1)]
        area = np.outer(np.diff(ez), np.diff(ex)).astype(np.float64)

        def blk(a, v):
            vv = v.astype(np.float64)
            s = np.add.reduceat(np.add.reduceat(a * vv, ez[:-1], 0), ex[:-1], 1)
            c = np.add.reduceat(np.add.reduceat(vv, ez[:-1], 0), ex[:-1], 1)
            return s / np.maximum(c, 1), 2 * c >= area
        Ac, Cc = blk(sub[jc].astype(np.float64), val[jc])
        out = [a.astype(np.float64) for a in sub]
        for j in range(n):
            if j == jc: continue
            Aj, Cj = blk(sub[j].astype(np.float64), val[j]); ok = Cj & Cc
            sc, sj = Ac[ok].sum(), Aj[ok].sum()
            gain = float(np.clip(sc / sj, .7, 1.4)) if sj > 1.0 else 1.0
            a = gain * Aj
            R = np.where(ok, np.abs(a - Ac) / (.5 * (a + Ac) + M_FLOOR), 0.0)
            okf = ok.astype(np.float64)
            nn = _box1c(_box1c(okf, 1), 0); rs = _box1c(_box1c(R * okf, 1), 0)
            r = rs / np.maximum(nn, 1) / M_T
            raw = np.where(nn > 0, 1 / (1 + r ** 4), 1.0)
            gp = self.g.get(keys[j], np.ones_like(raw))
            gg = np.where(raw < gp, raw, gp + M_RELEASE * (raw - gp)); self.g[keys[j]] = gg
            G = _bilin_blocks(gg, H, W, Bk)
            app = val[j] & val[jc] & (G < 0.999)
            out[j] = np.where(app, out[jc] + G * (out[j] - out[jc]), out[j])
        return out


def _box1c(a, axis):
    """3-sum along an axis, nothing outside (constant 0)"""
    n = a.shape[axis]
    pad = [(0, 0)] * a.ndim; pad[axis] = (1, 1)
    p = np.pad(a, pad)
    return np.take(p, np.arange(0, n), axis) + np.take(p, np.arange(1, n + 1), axis) + np.take(p, np.arange(2, n + 2), axis)


def _bilin_blocks(g, H, W, Bk):
    hb, wb = g.shape
    fy = np.clip((np.arange(H) + 0.5) / Bk - 0.5, 0, hb - 1); fx = np.clip((np.arange(W) + 0.5) / Bk - 0.5, 0, wb - 1)
    y0 = np.minimum(np.floor(fy).astype(int), max(hb - 2, 0)); ty = (fy - y0)[:, None]; y1 = np.minimum(y0 + 1, hb - 1)
    x0 = np.minimum(np.floor(fx).astype(int), max(wb - 2, 0)); tx = (fx - x0)[None, :]; x1 = np.minimum(x0 + 1, wb - 1)
    return g[y0][:, x0] * (1 - ty) * (1 - tx) + g[y1][:, x0] * ty * (1 - tx) + g[y0][:, x1] * (1 - ty) * tx + g[y1][:, x1] * ty * tx
