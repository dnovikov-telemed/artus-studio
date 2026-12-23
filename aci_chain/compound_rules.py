# ACI compound: choice of the rule of the sum of subframes (Claude, 22.12.2026; TASK_artus_studio_compound_rules.md). numpy only.
# Reference of AciCompound (C++) for rule = mean | sdk_pyramid | pyramid_db, gate_target = center | newest, gate_max.
# Common to all rules (as compound_motion.py): geometry (corrected / naive), offsets and level correction of steered subframes,
# motion detector m (block correlation of one angle with its previous subframe, fill, edge) on the 0 deg grid.
#
#  gate_target = newest (as on 21-22.12): P_out = (1 - m) P_rule + m P_newest   (rule = mean: the gate_fill output bit for bit)
#  gate_target = center: every steered subframe goes to the newest 0 deg one where it moves:
#      P_j' = (1 - m) P_j + m P_0 where the steered subframe j covers the pixel; P_0 - the last 0 deg subframe; then the rule on P_j'.
#  gate_max (0..1): m = min(m, gate_max).
#  rule = mean: P = sum(P_j') / n (n - subframes covering the pixel), L = 20 lg(sqrt(P) + floor).
#  rule = sdk_pyramid (CScanConverter2D::FinishScanConversion, Usgfw2 ScanConverter2D.cpp, port pyr.py; see sdk_pyramid()):
#      subframes P_j (no common m: its own motion detector) in gray levels at the current Gain / DR / TGC:
#      g_j = clip(floor(68.5 + 256 / DR (L_j + off_g(z)) + 0.5), 0, 255), off_g = -P_use + T + (G - 46) + TGC(z);
#      pyramid fusion on the isotropic 0.08 mm grid, output gray = (weighted mean of g_j with the edge weights) + up(F - fill),
#      clipped 0..255 (not rounded) and turned back into L: L = (gray - 68.5) DR / 256 - off_g(z).
#  rule = pyramid_db: subframes P_j' (common m) in a fixed scale independent of Gain / DR:
#      u_j = 68.5 + 256 / 60 * max(L_j + off_x(z), -32), off_x = -P_use + T  (x = L - P_cal + T);
#      the same pyramid constants, no own motion detector; L = 20 lg(sqrt(sum e_j P_j' / sum e_j) + floor) + up(F - fill) * 60 / 256.
#  Pyramid grid (both pyramid rules): isotropic 0.08 x 0.08 mm, area mean of the native pixels (dz x beam step cells);
#      fill / F of the pyramid are bilinear-upsampled to the native 0 deg grid (cell centres).
#  Edge weights: 0 outside the coverage of a subframe, inside clip(d / 1.28 mm, 0.3, 1) (ramp of 32 points of 0.04 mm, minimum 0.3),
#      d - distance (mm) to the coverage edge of the steered subframe (lateral beam edges and the last sample); the frame border of the
#      0 deg image is not an edge (the 0 deg subframe has weight 1 everywhere).
import numpy as np
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
from compound import warp

RULES = ('mean', 'sdk_pyramid', 'pyramid_db')
TARGETS = ('center', 'newest')
DEFAULTS = dict(rule='pyramid_db', gate_target='center', gate_max=1.0)
PYR_MM = 0.08
RAMP_MM = 32 * 0.04
W_MIN = 0.3
PIVOT = 68.5
U_DR = 60.0
U_XMIN = -32.0


# ------------------------------------------------------------------ grid 0.08 mm
class LoGrid:
    """isotropic grid of h mm over the native grid S x B (dz, step): area mean down, bilinear up (cell centres)"""
    def __init__(self, S, B, dz, step, h=PYR_MM):
        self.S, self.B, self.dz, self.step, self.h = S, B, dz, abs(step), h
        self.nz = int(np.floor(S * dz / h + 1e-6)); self.nx = int(np.floor(B * self.step / h + 1e-6))
        self.Az = self._ov(S, dz, self.nz, h); self.Ax = self._ov(B, self.step, self.nx, h)
        self.Az1 = self.Az.sum(1); self.Ax1 = self.Ax.sum(1)
        # up: fractional lo index of every native pixel centre, clamped
        self.fz = np.clip((np.arange(S) + 0.5) * dz / h - 0.5, 0, self.nz - 1)
        self.fx = np.clip((np.arange(B) + 0.5) * self.step / h - 0.5, 0, self.nx - 1)

    @staticmethod
    def _ov(n, p, nl, h):
        """overlap (in native pixel units) of lo cell k = [k h, (k+1) h) with native cell i = [i p, (i+1) p)"""
        A = np.zeros((nl, n))
        for k in range(nl):
            a, b = k * h / p, (k + 1) * h / p
            i0, i1 = int(np.floor(a)), min(int(np.ceil(b)), n)
            for i in range(i0, i1):
                o = min(b, i + 1) - max(a, i)
                if o > 0: A[k, i] = o
        return A

    def down_valid(self, a, v):
        """area mean over the valid pixels; returns (mean, has any valid)"""
        s = self.Az @ (a * v) @ self.Ax.T; n = self.Az @ v.astype(np.float64) @ self.Ax.T
        return (s / np.maximum(n, 1e-12)).astype(np.float32), n > 0

    def down(self, a):
        """area mean over all pixels"""
        return (self.Az @ a @ self.Ax.T / np.outer(self.Az1, self.Ax1)).astype(np.float32)

    def up(self, a):
        return bilin_up(a, self.fz, self.fx)


def bilin_up(a, fz, fx):
    nz, nx = a.shape
    i0 = np.minimum(np.floor(fz).astype(np.int64), max(nz - 2, 0)); ti = (fz - i0)[:, None]; i1 = np.minimum(i0 + 1, nz - 1)
    j0 = np.minimum(np.floor(fx).astype(np.int64), max(nx - 2, 0)); tj = (fx - j0)[None, :]; j1 = np.minimum(j0 + 1, nx - 1)
    a = a.astype(np.float64)
    return (a[i0][:, j0] * (1 - ti) * (1 - tj) + a[i1][:, j0] * ti * (1 - tj) + a[i0][:, j1] * (1 - ti) * tj + a[i1][:, j1] * ti * tj)


def edge_weight(xb, th, dz, xg, zg, d, geom, S, B, z0=0.0):
    """edge weight of a steered subframe on the 0 deg grid: 0 outside, clip(d / RAMP_MM, W_MIN, 1) inside
    (23.12: z0 - start depth of the RF window, zg absolute; 0 - as before)"""
    Z = zg[:, None].astype(np.float64); X = xg[None, :].astype(np.float64)
    if geom == 'corrected':
        r = Z / np.cos(th); xo = X - Z * np.tan(th) + d; cl = np.cos(th); cr = np.cos(th)
    else:
        r = Z + 0 * X; xo = X - Z * np.sin(th); cl = 1.0 / np.sqrt(1.0 + np.sin(th) ** 2); cr = 1.0
    ci = (r - z0) / dz if z0 else r / dz
    step = (xb[-1] - xb[0]) / (len(xb) - 1)
    cj = (xo - xb[0]) / step
    valid = (ci >= 0) & (ci <= S - 1) & (cj >= 0) & (cj <= B - 1)
    dist = np.minimum(np.minimum(cj, (B - 1) - cj) * abs(step) * cl, ((S - 1) - ci) * dz * cr)
    return np.where(valid, np.clip(dist / RAMP_MM, W_MIN, 1.0), 0.0)


def lev20(P, floor):
    return 20.0 * np.log10(np.sqrt(np.maximum(P, 0.0)) + floor)


# ------------------------------------------------------------------ pyramid (filled in below)
from compound_pyramid import fuse, SdkGate   # noqa: E402


# ------------------------------------------------------------------ rolling run
def run(frames, dz, offsets, rule='pyramid_db', gate_target='center', gate_max=1.0, off_x=None, off_g=None, dr=68.0,
        level=(0.417, 0.05657), floor=0.5, gate_p=None, noise=None, geom='corrected', gate=True, keep=None, cb=None,
        speckle=None, edge=None, sel=None, detail=1.0, hook_pre=None, hook_out=None, z0=0.0):
    # 22.12d (TASK_artus_studio_compound_panel.md): speckle / edge / sel (None - constants of compound_pyramid), detail - weight of
    # up(F - fill); the defaults give the 22.12b result bit for bit
    # 23.12 (TASK_artus_studio_tracking_fast.md): z0 - start depth of the RF window, mm (0: as before, bit for bit); the output of one
    # subframe is rules_output (also called by compound_trk.py for its fallback with the map m of its own detector)
    """frames: list of (P [S,B], bx [B] mm, th rad, t_s). off_x [S]: -P_use + T per native row (pyramid_db);
    off_g [S]: -P_use + T + (G - 46) + TGC per native row (sdk_pyramid), dr - DR (sdk_pyramid).
    Returns list of per-subframe dicts (None until the set is complete); outputs with keep carry L."""
    assert rule in RULES and gate_target in TARGETS
    fkw = {k: v for k, v in (('speckle', speckle), ('edge', edge), ('sel', sel)) if v is not None}
    gm = cm.MotionGate(gate_p, noise)
    sg = SdkGate()
    slots = {}; setk = None
    res = []
    lo = [None]
    for idx, (P, bx, th, t) in enumerate(frames):
        key = int(np.floor(np.degrees(th) * 10 + 0.5)) if th >= 0 else -int(np.floor(-np.degrees(th) * 10 + 0.5))
        if setk is None and key in slots:
            setk = sorted(slots.keys())
        slots[key] = (P, np.asarray(bx, np.float64), th, t)
        # 22.12d hooks of compound_mc.py (None: the 22.12b path): hook_pre may replace gm.prevL[key] (moved previous subframe) and
        # the thresholds before the gate update (returns the gate parameters to restore); hook_out may give the output
        rp = hook_pre(idx, key, setk, slots, gm) if hook_pre else None
        if setk is not None and gate:
            ref = slots.get(0)
            ref_bx = ref[1] if ref else np.asarray(bx, np.float64)
            dd = offsets.get(round(np.degrees(th), 1), 0.0) if geom == 'corrected' else 0.0
            gm.update(key, th, P, np.asarray(bx, np.float64), ref_bx, dz, dd, len(setk), geom, z0)
        elif gate:
            gm.prevL[key] = cm.level10(P)
        if rp: gm.p.update(rp)
        if setk is None or len(slots) < len(setk) or 0 not in slots:
            res.append(None); continue
        S, B = P.shape
        if hook_out:
            ho = hook_out(idx, key, slots, gm)
            if ho is not None:
                if cb: cb(ho)
                res.append(ho); continue
        if gate:
            m = gm.pixel_map(S, B).astype(np.float64)
            if gate_max < 1.0: m = np.minimum(m, gate_max)
        else:
            m = np.zeros((S, B))
        em = gm.p.get('edge_mm', 0.0) if gate else 0.0
        Lo = rules_output(slots, dz, offsets, rule, gate_target, m, gate, em, off_x, off_g, dr, level, floor, geom, lo, sg, fkw, detail, z0)
        out = dict(idx=idx, key=key, t=t, m_mean=float(m.mean()))
        if keep is None or idx in keep:
            out.update(Lo=Lo, m=m.astype(np.float32), P0=slots[0][0])
        if cb: cb(out)
        res.append(out)
    return res, gm


def rules_output(slots, dz, offsets, rule, gate_target, m, gate, em, off_x, off_g, dr, level, floor, geom, lo, sg, fkw, detail, z0=0.0):
    """output of one subframe of run (22.12b..22.12d code, moved here 23.12 without changes): slots {key: (P, bx, th, t)},
    m - pixel map of the motion gate (gate_max applied), em - edge_mm of P_newest; lo - [LoGrid or None] (cache); sg - SdkGate."""
    if True:
        P0, xb0, _, t0 = slots[0]
        S, B = P0.shape
        zg = (z0 + np.arange(S) * dz) if z0 else np.arange(S) * dz; xg = xb0
        P0d = P0.astype(np.float64)
        acc = P0d.copy(); n = np.ones((S, B), np.float64)
        newest = P0d.copy()
        st = sorted([(v[3], k) for k, v in slots.items() if k != 0])
        subs = []      # steered: (key, W, valid, edge weight)
        for tk, k in st:
            Pk, xbk, thk, _ = slots[k]
            d = offsets.get(round(np.degrees(thk), 1), 0.0) if geom == 'corrected' else 0.0
            W, v = warp(Pk, xbk, thk, dz, xg, zg, d, geom, z0)
            W = W.astype(np.float64)
            if geom == 'corrected' and level is not None:
                W = W * (10.0 ** ((level[0] + level[1] * zg) / 10.0))[:, None]
            acc += W; n += v
            if tk > t0:
                if em > 0:
                    wgt = cm.edge_weight(xbk, thk, dz, xg, zg, d, geom, S, B, em, z0)
                    newest = newest + wgt * (W - newest)
                else:
                    newest = np.where(v, W, newest)
            subs.append((k, W, v, edge_weight(xbk, thk, dz, xg, zg, d, geom, S, B, z0)))
        center = gate and gate_target == 'center' and rule != 'sdk_pyramid'
        # P_j' (center) or P_j (newest)
        Pg = [(k, np.where(v, (1 - m) * W + m * P0d, 0.0) if center else W, v, e) for k, W, v, e in subs]
        if rule == 'mean':
            if center:
                Pr = (P0d + sum(a for _, a, _, _ in Pg)) / np.maximum(n, 1)
            else:
                Pr = acc / np.maximum(n, 1)
            Lr = None
        else:
            if lo[0] is None or lo[0].S != S or lo[0].B != B:
                lo[0] = LoGrid(S, B, dz, (xb0[-1] - xb0[0]) / (B - 1))
            lo_ = lo[0]
            E = [np.ones((S, B))] + [e for _, _, _, e in Pg]
            V = [np.ones((S, B), bool)] + [v for _, _, v, _ in Pg]
            Wt = [lo_.down(e) for e in E]
            if rule == 'pyramid_db':
                Ps = [P0d] + [a for _, a, _, _ in Pg]
                se = sum(E); base = sum(e * a for e, a in zip(E, Ps)) / se
                U = [PIVOT + 256.0 / U_DR * np.maximum(lev20(a, floor) + off_x[:, None], U_XMIN) for a in Ps]
                los = [lo_.down_valid(u, v)[0] for u, v in zip(U, V)]
                F, fill = fuse(los, Wt, PYR_MM, **fkw)
                Lr = lev20(base, floor) + lo_.up(F - fill) * (U_DR / 256.0 * detail)
            else:   # sdk_pyramid: ungated subframes in display gray, its own detector
                Ps = [P0d] + [W for _, W, _, _ in subs]
                G = [np.where(v, np.clip(np.floor(PIVOT + 256.0 / dr * (lev20(a, floor) + off_g[:, None]) + 0.5), 0, 255), 0.0) for a, v in zip(Ps, V)]
                se = sum(E); base = sum(e * g for e, g in zip(E, G)) / se
                los = []; vls = []
                for g, v in zip(G, V):
                    a, b = lo_.down_valid(g, v); los.append(a); vls.append(b)
                keys = [0] + [k for k, _, _, _ in subs]
                los = sg.apply(los, vls, keys, 0, PYR_MM)
                F, fill = fuse(los, Wt, PYR_MM, **fkw)
                gout = np.clip(base + lo_.up(F - fill) * detail, 0, 255)
                Lr = (gout - PIVOT) * dr / 256.0 - off_g[:, None]
            Pr = None
        # output (sdk_pyramid: its own detector only, the common m is not used)
        if gate and not center and rule != 'sdk_pyramid':
            if Pr is None:
                Pr = np.maximum(10.0 ** (Lr / 20.0) - floor, 0.0) ** 2
            Pout = (1 - m) * Pr + m * newest
            Lo = lev20(Pout, floor)
        elif Pr is not None:
            Lo = lev20(Pr, floor)
        else:
            Lo = Lr
        return Lo.astype(np.float32)


# ------------------------------------------------------------------ row offsets of the ACI chain
def row_offsets(S, dz, calib, target, noise=None, margin_db=10.0, gain=52.0, tgc=None, z0=0.0):
    """off_x = -P_use + T, off_g = off_x + (G - 46) + TGC (TGC: array per native row or None = 0) on native rows z = z0 + i dz"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import aci_chain as ac
    if noise is not None and margin_db and margin_db > 0:
        calib = ac.noise_floor(calib, noise, margin_db)[0]
    z = (z0 + np.arange(S) * dz) if z0 else np.arange(S) * dz
    off_x = -np.interp(z, *calib) + np.interp(z, *target)
    off_g = off_x + (gain - 46.0) + (0.0 if tgc is None else np.asarray(tgc))
    return off_x, off_g


CALIB_FILE = r'C:\rx\calib\L15-7H40-A5\9X-015\20261221_192213\calib_L15-7H40-A5_10MHz_P0_F18_High.csv'
TARGET_FILE = r'C:\rx\aci_chain\target_reference_F8-11.csv'
