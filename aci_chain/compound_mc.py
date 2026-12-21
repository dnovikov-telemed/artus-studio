# ACI compound with motion compensation (Claude, 22.12.2026; TASK_artus_studio_compound_panel.md, section 2). numpy only.
# Reference of AciCompound (C++) for motion_comp = 1; motion_comp = 0 -> compound_rules.run (TASK_artus_studio_compound_rules) as it is.
# Prototype: recordings\COMP1\analysis_20261221_three_rules\mc.py, output MC5 (function zoned, zones ((2, 20),), 18, 28) - OpenCV there,
# here the same ideas with operations that C++ repeats exactly (box-Gaussians, block search instead of the DIS optical flow).
#
# Grids: native grid of the 0 deg subframe S x B (dz, beam step); motion grid h = 0.16 mm (LoGrid: area mean of the native pixels).
# Every subframe on arrival: warp onto the 0 deg grid (geometry + level correction, as compound_rules), P_m = area mean over the coverage
# on the motion grid, L_m = 10 lg(P_m + 1), coverage vm = (covered fraction of the cell > 0.999);
#   b1 = band(L_m, 1, 8)  (for the same-angle estimate),  b2 = band(L_m, 2, 14)  (structures: registration to the newest, misregistration);
#   band(a, s1, s2) = nblur(a, s1) - nblur(a, s2) inside vm, 0 outside; nblur = G(a vm) / G(vm), G = 3 box passes (sum, zero outside)
#   per axis, box radius r = floor((sqrt(4 s^2 + 1) - 1) / 2 + 0.5) (variance of 3 boxes ~ s^2), s in motion grid points.
# 1) Same-angle estimate (new subframe vs the previous one of its angle, interval dt from the time stamps):
#    global: 15 templates 8 x 12 mm of b1_new (z0 = 2, 8, 14 mm; x0 = k (nx - tw) / 4, k = 0..4), normalized correlation without the mean
#    sum(T A) / sqrt(sum T^2 sum A^2) with b1_prev, mean over the templates; search +-mc_search_mm lateral, +-mc_search_mm/4 axial:
#    coarse on the 4x area-mean grid (0.64 mm), then +-4 points on the motion grid; sub-point: parabola on both axes. corr = that mean.
#    local: blocks of 19 points (3 mm), search +-6 points (1 mm) around the global shift, parabola; weight clip(c, 0, 1)^2 if the block is
#    10 dB above the noise (10 lg mean P_m - N(z)), the template inside vm_new and the search window inside vm_prev (no strip where the new
#    part has not been yet), peak not on the window border.
#    model (rev. 4): dx, dz = p0 + p1 zn + p2 zn^2 + p3 xn (zn, xn = -1..1 over the motion grid), robust weighted fit (6 iterations,
#    w / (1 + (res / lim)^2)^2, lim 0.96 mm then 0.32 mm, ridge diag(1e-3, .02, .05, .02) * blocks towards (global, 0, 0, 0)).
#    s = median |d| over the block centres (mm per cycle dt); act = clip((s - 0.1) / 0.3, 0, 1); act0 = clip((s - 0.05) / 0.1, 0, 1).
#    corr < mc_min_corr (or no estimate) -> the output of compound_rules (ordinary gate), bit for bit.
# 2) Output at the time t of the newest subframe: every subframe j moved by D_j = V (t - t_j) act0 (V = d / dt),
#    refinement (mc_refine, act > 0): b2 of the moved subframe vs b2 of the newest, depth 2..20 mm, search +-4 mm lateral, +-1 mm axial
#    (coarse 2x, then +-2 points), parabola; c >= 0.5 -> D_j += (dx, dz) act (one shift for the whole frame);
#    surface: D_j *= clip((z - 0.8) / 1.7, 0, 1). Output pixel (z, x) takes subframe j at the source point (z - D_z, x - D_x): one bilinear
#    from the subframe itself (steered: r = z_s / cos th, x_beam = x_s - z_s tan th + d; level correction at z_s; 0 deg: beam index
#    j - D_x / step), coverage, rule edge weight and lateral edge distance computed there analytically (no double interpolation).
# 3) Weights: C_j = ((1 - act) E_rule + act E_mc) inside the shifted coverage; E_rule - edge weight of the rule (pyramid: clip(d / 1.28, 0.3, 1);
#    mean: 1), E_mc = clip(d_lat / 3 mm, 0, 1) (steered: lateral distance to the beam edge; 0 deg: distance to the frame side the data
#    moved in from, the ramp width grows with the shift over 0.5 mm). Misregistration (rev. 4) of a moved subframe vs the newest:
#    c2 = local correlation (box 4 mm, with the mean) of b2 moved and b2 newest, mz = Gauss2mm(clip((c_hi - c2) / (c_hi - c_lo))) act,
#    c_hi = 0.75 + sens, c_lo = 0.30 + sens; W_j = C_j (1 - mz_j C_newest gate_max fade(z)), fade = 1 to 18 mm, 0 from 28 mm; W_newest = C_newest.
#    Holes: tot = sum W, the last 0 deg subframe NOT moved with weight clip(0.35 - tot, 0) / 0.35 (no black wedges).
# 4) Rule on the moved subframes with the weights W (mean: sum W P / sum W; pyramid_db / sdk_pyramid: the compound_rules pyramid with
#    lo = area mean over the moved coverage, Wt = area mean of W, base = sum W x / sum W); detail and pyramid strengths as compound_rules.
import numpy as np
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr
from compound import warp
from compound_pyramid import fuse, SdkGate

MC_H = 0.16
DEFAULTS = dict(motion_comp=1, mc_search_mm=10.0, mc_min_corr=0.35, mc_refine=1)
TUNE_DEFAULTS = dict(sens=50.0, speckle=0.20, edge=1.0, sel=1.0, detail=1.0)
C_HI, C_LO = 0.75, 0.30
FADE0, FADE1 = 18.0, 28.0
TOP0, TOP1 = 0.8, 2.5
EPS_HOLE = 0.35
RAMP_MC = 3.0
EDGE_GROW = 0.5


# ------------------------------------------------------------------ filters on the motion grid
def box_r(s):
    return int(np.floor((np.sqrt(4.0 * s * s + 1.0) - 1.0) / 2.0 + 0.5))


def box_sum(a, r, axis):
    """sum over [i - r, i + r], zero outside"""
    if r <= 0: return a.copy()
    n = a.shape[axis]
    pad = [(0, 0)] * a.ndim; pad[axis] = (r + 1, r)
    c = np.cumsum(np.pad(a, pad), axis=axis)
    hi = np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis)
    lo = np.take(c, np.arange(0, n), axis=axis)
    return hi - lo


def g3(a, s):
    r = box_r(s); o = a.astype(np.float64)
    for ax in (0, 1):
        for _ in range(3): o = box_sum(o, r, ax)
    return o


def nblur(a, v, s):
    vv = v.astype(np.float64)
    num = g3(a * vv, s); den = g3(vv, s)
    return np.where(den > 1e-9, num / np.where(den > 1e-9, den, 1.0), 0.0)


def band(a, v, s1, s2):
    return np.where(v, nblur(a, v, s1) - nblur(a, v, s2), 0.0)


def boxmean(a, k):
    r = k // 2
    s = box_sum(box_sum(a, r, 0), r, 1); n = box_sum(box_sum(np.ones_like(a), r, 0), r, 1)
    return s / n


def corrblk(a, b, k):
    ma, mb = boxmean(a, k), boxmean(b, k)
    va = boxmean(a * a, k) - ma * ma; vb = boxmean(b * b, k) - mb * mb
    return (boxmean(a * b, k) - ma * mb) / np.sqrt(np.maximum(va * vb, 1e-3))


def down_n(a, n):
    h, w = a.shape[0] // n * n, a.shape[1] // n * n
    return a[:h, :w].reshape(h // n, n, w // n, n).mean(axis=(1, 3))


def parab(l, m, r):
    d = l - 2 * m + r
    return 0.0 if d == 0 else 0.5 * (l - r) / d


# ------------------------------------------------------------------ correlation search (template in B, searched in A)
def scores(Ts, A, Rz, Rx, cz=0, cx=0):
    """Ts: list of (z0, x0, T) templates; A: image (zero outside); shifts (cz + dz, cx + dx), |dz| <= Rz, |dx| <= Rx.
    Returns the mean over templates of sum(T A_s) / sqrt(sum T^2 sum A_s^2) [2Rz+1, 2Rx+1]."""
    P = max(Rz + abs(cz), Rx + abs(cx)) + 1
    Ap = np.pad(A, P)
    out = np.zeros((2 * Rz + 1, 2 * Rx + 1))
    for z0, x0, T in Ts:
        th, tw = T.shape
        tt = float((T * T).sum())
        if tt <= 1e-12: continue
        win = np.lib.stride_tricks.sliding_window_view(
            Ap[P + z0 + cz - Rz:P + z0 + cz + Rz + th, P + x0 + cx - Rx:P + x0 + cx + Rx + tw], (th, tw))
        num = np.einsum('abij,ij->ab', win, T)
        aa = np.einsum('abij,abij->ab', win, win)
        den = np.sqrt(tt * aa)
        out += np.where(den > 1e-12, num / np.where(den > 1e-12, den, 1.0), 0.0)
    return out / max(1, len(Ts))


def peak(R, Rz, Rx):
    """integer argmax (first in row-major order), sub-point parabola on both axes (not at the border); returns (sz, sx, value)"""
    j = np.unravel_index(int(np.argmax(R)), R.shape)
    v = float(R[j]); dz_ = dx_ = 0.0
    if 0 < j[0] < R.shape[0] - 1: dz_ = parab(R[j[0] - 1, j[1]], v, R[j[0] + 1, j[1]])
    if 0 < j[1] < R.shape[1] - 1: dx_ = parab(R[j[0], j[1] - 1], v, R[j[0], j[1] + 1])
    return j[0] - Rz + dz_, j[1] - Rx + dx_, v, (j[0] - Rz, j[1] - Rx), (0 < j[0] < R.shape[0] - 1 and 0 < j[1] < R.shape[1] - 1)


def global_shift(bnew, bprev, search_mm, h=MC_H):
    """displacement d (mm, new(p) = prev(p - d)) of the whole frame and its correlation"""
    nz, nx = bnew.shape
    th, tw = int(8 / h), int(12 / h)
    zs = [int(2 / h), int(8 / h), int(14 / h)]
    xs = [int(k * (nx - tw) / 4) for k in range(5)]
    Rx = int(np.floor(search_mm / h + 0.5)); Rz = int(np.floor(search_mm / 4 / h + 0.5))
    # coarse 4x
    q = 4
    bn4, bp4 = down_n(bnew, q), down_n(bprev, q)
    Tc = [(z0 // q, x0 // q, bn4[z0 // q:z0 // q + th // q, x0 // q:x0 // q + tw // q]) for z0 in zs for x0 in xs]
    Rzc, Rxc = -(-Rz // q), -(-Rx // q)
    Rc = scores(Tc, bp4, Rzc, Rxc)
    _, _, _, (cz, cx), _ = peak(Rc, Rzc, Rxc)
    cz, cx = int(np.clip(cz * q, -Rz, Rz)), int(np.clip(cx * q, -Rx, Rx))
    Tf = [(z0, x0, bnew[z0:z0 + th, x0:x0 + tw]) for z0 in zs for x0 in xs]
    Rf = scores(Tf, bprev, 4, 4, cz, cx)
    sz, sx, v, _, _ = peak(Rf, 4, 4)
    return -(sx + cx) * h, -(sz + cz) * h, v, (cz, cx)


BLK, BSR = 19, 6


def local_field(bnew, bprev, vmn, vmp, Lmean, Nz, gz, gx, h=MC_H):
    """block displacements (mm) around the global shift (gz, gx in points: search centre = -d / h rounded).
    Returns centres (zc, xc in mm), dx, dz, weight."""
    nz, nx = bnew.shape
    r = BLK // 2
    cs_z = list(range(r, nz - r, BLK)); cs_x = list(range(r, nx - r, BLK))
    out = []
    P = r + BSR + max(abs(gz), abs(gx)) + 1
    Ap = np.pad(bprev, P); Vp = np.pad(vmp, P)
    for kz in cs_z:
        for kx in cs_x:
            T = bnew[kz - r:kz + r + 1, kx - r:kx + r + 1]
            tt = float((T * T).sum())
            ins = bool(vmn[kz - r:kz + r + 1, kx - r:kx + r + 1].all())
            a0z, a0x = P + kz + gz - r - BSR, P + kx + gx - r - BSR
            ins = ins and bool(Vp[a0z:a0z + BLK + 2 * BSR, a0x:a0x + BLK + 2 * BSR].all())
            snr = Lmean[kz, kx] - Nz[kz] > 10.0
            w = 0.0; dx = dz = 0.0
            if ins and snr and tt > 1e-12:
                win = np.lib.stride_tricks.sliding_window_view(Ap[a0z:a0z + BLK + 2 * BSR, a0x:a0x + BLK + 2 * BSR], (BLK, BLK))
                num = np.einsum('abij,ij->ab', win, T); aa = np.einsum('abij,abij->ab', win, win)
                den = np.sqrt(tt * aa)
                R = np.where(den > 1e-12, num / np.where(den > 1e-12, den, 1.0), 0.0)
                sz, sx, v, _, inner = peak(R, BSR, BSR)
                if inner:
                    w = min(1.0, max(0.0, v)) ** 2
                    dx = -(sx + gx) * h; dz = -(sz + gz) * h
            out.append(((kz + 0.5) * h, (kx + 0.5) * h, dx, dz, w))
    return np.array(out, np.float64).reshape(-1, 5)


def fit_model(blk, g, Zn, Xn):
    """robust weighted fit of dx, dz = p0 + p1 zn + p2 zn^2 + p3 xn; g = (gdx, gdz) prior of p0"""
    if len(blk) == 0 or blk[:, 4].sum() <= 0:
        return np.array([g[0], 0, 0, 0.0]), np.array([g[1], 0, 0, 0.0])
    zn = blk[:, 0] / Zn * 2 - 1; xn = blk[:, 1] / Xn * 2 - 1
    Bm = np.stack([np.ones_like(zn), zn, zn * zn, xn], 1)
    w0 = blk[:, 4]
    Rg = np.diag([1e-3, .02, .05, .02]) * len(blk)
    par = []
    for ci, g0 in ((2, g[0]), (3, g[1])):
        y = blk[:, ci]; pc = np.array([g0, 0, 0, 0.0])
        for it in range(6):
            res = y - Bm @ pc; lim = 0.96 if it < 2 else 0.32
            rw = w0 / (1 + (res / lim) ** 2) ** 2
            A = (Bm * rw[:, None]).T @ Bm + Rg
            pc = np.linalg.solve(A, (Bm * rw[:, None]).T @ (y - g0)) + np.array([g0, 0, 0, 0.0])
        par.append(pc)
    return par[0], par[1]


def model_eval(p, zn, xn):
    return p[0] + p[1] * zn + p[2] * zn * zn + p[3] * xn


def ref_match(A, N, h=MC_H):
    """displacement (mm) of N relative to A (N(p) = A(p - d)), template rows 2..20 mm of N, +-4 mm lateral, +-1 mm axial"""
    nz, nx = N.shape
    X, Z = int(4 / h), int(1 / h)
    z0, z1 = max(int(2 / h), Z), min(int(20 / h), nz - Z)
    q = 2
    A2, N2 = down_n(A, q), down_n(N, q)
    Tc = [(z0 // q, X // q, N2[z0 // q:z1 // q, X // q:(nx - X) // q])]
    Rzc, Rxc = Z // q, X // q
    Rc = scores(Tc, A2, Rzc, Rxc)
    _, _, _, (cz, cx), _ = peak(Rc, Rzc, Rxc)
    cz, cx = int(np.clip(cz * q, -Z, Z)), int(np.clip(cx * q, -X, X))
    Tf = [(z0, X, N[z0:z1, X:nx - X])]
    Rf = scores(Tf, A, 2, 2, cz, cx)
    sz, sx, v, _, _ = peak(Rf, 2, 2)
    return -(sx + cx) * h, -(sz + cz) * h, v


def bil(img, fi, fj):
    """bilinear sample at fractional indices, 0 outside [0, n-1]"""
    S, B = img.shape
    ok = (fi >= 0) & (fi <= S - 1) & (fj >= 0) & (fj <= B - 1)
    i0 = np.clip(np.floor(fi).astype(np.int64), 0, S - 2); j0 = np.clip(np.floor(fj).astype(np.int64), 0, B - 2)
    a = np.clip(fi - i0, 0, 1); b = np.clip(fj - j0, 0, 1)
    v = (img[i0, j0] * (1 - a) * (1 - b) + img[i0 + 1, j0] * a * (1 - b) + img[i0, j0 + 1] * (1 - a) * b + img[i0 + 1, j0 + 1] * a * b)
    return np.where(ok, v, 0.0)


def lat_dist(xb, th, dz, xg, zg, d, geom, B):
    """lateral distance (mm) to the beam edge of a steered subframe on the 0 deg grid (inside: >= 0), as cr.edge_weight"""
    Z = zg[:, None].astype(np.float64); X = xg[None, :].astype(np.float64)
    if geom == 'corrected': xo = X - Z * np.tan(th) + d; cl = np.cos(th)
    else: xo = X - Z * np.sin(th); cl = 1.0 / np.sqrt(1.0 + np.sin(th) ** 2)
    step = (xb[-1] - xb[0]) / (len(xb) - 1)
    cj = (xo - xb[0]) / step
    return np.minimum(cj, (B - 1) - cj) * abs(step) * cl


# ------------------------------------------------------------------ run
DIAG_NO_CENTER = False     # diagnostics only (compound_mc_ramp.py): no center gate in the compensated output


def shift_prev(Lp, th, bx, bx0, d, geom, e, act0, dz, Zn, Xn):
    """previous L (10 lg(P + 1), native grid of its angle) moved by the estimate (motion gate after the shift, task 2.3):
    native (i, j) -> (z, x) on the 0 deg frame, D = model(zn, xn) act0 ramp(z), source (z - Dz, x - Dx) -> native, bilinear (clamped)"""
    S, B = Lp.shape
    r = (np.arange(S) * dz)[:, None]
    if geom == 'corrected':
        z = r * np.cos(th) + 0 * bx[None, :]; x = bx[None, :] + z * np.tan(th) - d
    else:
        z = r + 0 * bx[None, :]; x = bx[None, :] + z * np.sin(th)
    zn = z / Zn * 2 - 1; xn = (x - bx0[0]) / Xn * 2 - 1
    ramp = np.clip((z - TOP0) / (TOP1 - TOP0), 0, 1)
    Dx = model_eval(e['px'], zn, xn) * act0 * ramp; Dz = model_eval(e['pz'], zn, xn) * act0 * ramp
    zs = z - Dz; xs = x - Dx
    if geom == 'corrected':
        rs = zs / np.cos(th); xb = xs - zs * np.tan(th) + d
    else:
        rs = zs; xb = xs - zs * np.sin(th)
    step = (bx[-1] - bx[0]) / (B - 1)
    ci = np.clip(rs / dz, 0, S - 1); cj = np.clip((xb - bx[0]) / step, 0, B - 1)
    return bil(Lp.astype(np.float64), ci, cj).astype(np.float32)


def acts(e):
    return float(np.clip((e['s'] - 0.1) / 0.3, 0, 1)), float(np.clip((e['s'] - 0.05) / 0.1, 0, 1))


def run(frames, dz, offsets, rule='pyramid_db', gate_target='center', gate_max=1.0, off_x=None, off_g=None, dr=68.0,
        level=(0.417, 0.05657), floor=0.5, gate_p=None, noise=None, geom='corrected', gate=True, keep=None, cb=None,
        mc=None, tune=None, diag=None):
    """as compound_rules.run; mc: DEFAULTS keys (motion_comp, mc_search_mm, mc_min_corr, mc_refine); tune: TUNE_DEFAULTS keys
    (sens 0..100, speckle, edge, sel, detail). Outputs carry 'mc' (True if compensated) and the estimate.
    motion_comp = 1: compound_rules.run with two hooks - before the gate update (slots of the motion grid, same-angle estimate; with a
    usable estimate the previous L of the angle is moved by it and the thresholds go from gate_c_hi / gate_c_lo at rest to 0.75 / 0.30
    in motion: c = c_gate (1 - act) + c_mc act, both + sensitivity) and at the output (compensated output; else the rules output)."""
    mc = dict(DEFAULTS, **(mc or {})); tune = dict(TUNE_DEFAULTS, **(tune or {}))
    sh = (tune['sens'] - 50.0) / 50.0 * 0.2
    gp = dict(cm.DEFAULTS, **(gate_p or {}))
    gp['c_hi'] = gp['c_hi'] + sh; gp['c_lo'] = gp['c_lo'] + sh
    tk = dict(speckle=tune['speckle'], edge=tune['edge'], sel=tune['sel'], detail=tune['detail'])
    if not mc['motion_comp']:
        return cr.run(frames, dz, offsets, rule, gate_target, gate_max, off_x=off_x, off_g=off_g, dr=dr, level=level, floor=floor,
                      gate_p=gp, noise=noise, geom=geom, gate=gate, keep=keep, cb=cb, **tk)
    S, B = frames[0][0].shape
    st = dict(est=None, mg=None)
    ms = {}
    sg = SdkGate()

    def usable(e):
        return e is not None and e['corr'] >= mc['mc_min_corr']

    def hook_pre(idx, key, setk, cslots, gm):
        P, bx, th, t = cslots[key]
        prev = ms.get(key)
        ms[key] = dict(P=P, bx=np.asarray(bx, np.float64), th=th, t=t)
        if setk is None or 0 not in ms:
            return None
        xb0 = ms[0]['bx']; zg = np.arange(S) * dz; xg = xb0
        step0 = (xb0[-1] - xb0[0]) / (B - 1)
        if st['mg'] is None:
            mg = cr.LoGrid(S, B, dz, step0, MC_H)
            st.update(mg=mg, lo=cr.LoGrid(S, B, dz, step0), Zn=mg.nz * MC_H, Xn=mg.nx * MC_H)
            zcm = (np.arange(mg.nz) + 0.5) * MC_H - dz / 2
            st['Nzm'] = np.interp(zcm, *noise) if noise is not None else np.full(mg.nz, -1e9)
        mg = st['mg']
        for kk, s in ms.items():
            if s.get('xg_ref') is not None and np.array_equal(s['xg_ref'], xb0): continue
            prep(s, kk, dz, offsets, geom, level, xg, zg, S, B, mg, rule)
            s['xg_ref'] = xb0
        s = ms[key]
        if prev is not None and 'b1' in prev and t > prev['t']:
            gdx, gdz, corr, (cz, cx) = global_shift(s['b1'], prev['b1'], mc['mc_search_mm'])
            blk = local_field(s['b1'], prev['b1'], s['vm'], prev['vm'], s['Lm'], st['Nzm'], cz, cx)
            px_, pz_ = fit_model(blk, (gdx, gdz), st['Zn'], st['Xn'])
            if len(blk):
                zb = blk[:, 0] / st['Zn'] * 2 - 1; xb_ = blk[:, 1] / st['Xn'] * 2 - 1
                sp = float(np.median(np.hypot(model_eval(px_, zb, xb_), model_eval(pz_, zb, xb_))))
            else:
                sp = float(np.hypot(gdx, gdz))
            dt_ = t - prev['t']
            e_ = dict(key=key, corr=corr, gdx=gdx, gdz=gdz, px=px_, pz=pz_, dt=dt_, s=sp, nblk=int((blk[:, 4] > 0).sum()) if len(blk) else 0,
                      tc=t - dt_ / 2, ax=np.zeros(4), az=np.zeros(4))
            # 22.12d: acceleration from the previous usable estimate (another angle): each estimate is the mean velocity over its cycle,
            # i.e. the velocity at the cycle centre tc; a = (V_n - V_n-1) / (tc_n - tc_n-1) (12..200 ms apart), else 0
            ep = st.get('est_last')
            if usable(e_) and ep is not None and 0.012 <= e_['tc'] - ep['tc'] <= 0.2:
                dtc = e_['tc'] - ep['tc']
                e_['ax'] = (np.asarray(px_) / dt_ - np.asarray(ep['px']) / ep['dt']) / dtc
                e_['az'] = (np.asarray(pz_) / dt_ - np.asarray(ep['pz']) / ep['dt']) / dtc
            st['est'] = e_
            st['est_last'] = e_ if usable(e_) else None
        elif prev is not None:
            st['est'] = None; st['est_last'] = None
        e = st['est']
        if not (gate and usable(e) and e['key'] == key): return None
        act, act0 = acts(e)
        old = dict(c_hi=gm.p['c_hi'], c_lo=gm.p['c_lo'])
        gm.p['c_hi'] = old['c_hi'] * (1 - act) + (C_HI + sh) * act
        gm.p['c_lo'] = old['c_lo'] * (1 - act) + (C_LO + sh) * act
        if act0 > 0 and key in gm.prevL:
            d = offsets.get(round(np.degrees(th), 1), 0.0) if geom == 'corrected' else 0.0
            gm.prevL[key] = shift_prev(gm.prevL[key], th, np.asarray(bx, np.float64), xb0, d, geom, e, act0, dz, st['Zn'], st['Xn'])
        return old

    def hook_out(idx, key, cslots, gm):
        e = st['est']
        if not usable(e): return None
        m = None
        if gate and gate_target == 'center' and rule != 'sdk_pyramid' and not DIAG_NO_CENTER:
            m = gm.pixel_map(S, B).astype(np.float64)
            if gate_max < 1.0: m = np.minimum(m, gate_max)
        xg = ms[0]['bx']; zg = np.arange(S) * dz
        out = mc_output(ms, key, ms[key]['t'], e, mc, tune, sh, rule, gate_max, off_x, off_g, dr, floor, S, B, dz, xg, zg,
                        st['mg'], st['lo'], st['Zn'], st['Xn'], sg, diag, idx, mgate=m)
        out.update(idx=idx, key=key, t=ms[key]['t'], mc=True, est=e, m_gate=float(m.mean()) if m is not None else 0.0)
        if keep is not None and idx not in keep:
            for k_ in ('Lo', 'm', 'P0'): out.pop(k_, None)
        return out

    res, gm = cr.run(frames, dz, offsets, rule, gate_target, gate_max, off_x=off_x, off_g=off_g, dr=dr, level=level, floor=floor,
                     gate_p=gp, noise=noise, geom=geom, gate=gate, keep=keep, cb=cb, hook_pre=hook_pre, hook_out=hook_out, **tk)
    for r in res:
        if r is not None and 'mc' not in r: r['mc'] = False; r['est'] = None
    return res, gm


def prep(s, key, dz, offsets, geom, level, xg, zg, S, B, mg, rule):
    """warped intensity W (float32), coverage v, rule edge weight E, lateral distance Dl and the motion grid images of a slot"""
    th, bx, P = s['th'], s['bx'], s['P']
    d = 0.0
    if key == 0:
        W = P.astype(np.float64); v = np.ones((S, B), bool)
    else:
        d = offsets.get(round(np.degrees(th), 1), 0.0) if geom == 'corrected' else 0.0
        Wf, v = warp(P, bx, th, dz, xg, zg, d, geom)
        W = Wf.astype(np.float64)
        if geom == 'corrected' and level is not None:
            W = W * (10.0 ** ((level[0] + level[1] * zg) / 10.0))[:, None]
    Pm, _ = mg.down_valid(W, v)
    vm = mg.down(v.astype(np.float64)) > 0.999
    Lm = 10.0 * np.log10(Pm.astype(np.float64) + 1.0)
    s.update(W=W if key == 0 else None, d=d, geom=geom, level=level, vm=vm, Lm=Lm, b1=band(Lm, vm, 1.0, 8.0), b2=band(Lm, vm, 2.0, 14.0))


def src_sample(s, key, zs, xs, fj0, S, B, dz, rule):
    """moved subframe at the source points (zs, xs mm; 0 deg: beam index fj0): intensity (one bilinear from the subframe itself,
    level correction at zs), coverage, rule edge weight E, lateral distance to the beam edge Dl (mm; None for 0 deg)"""
    P = s['P']
    if key == 0:
        ci = zs / dz; cj = fj0
        ok = (ci >= 0) & (ci <= S - 1) & (cj >= 0) & (cj <= B - 1)
        return bil(P.astype(np.float64), ci, cj), ok, ok.astype(np.float64), None
    th, bx, d, geom = s['th'], s['bx'], s['d'], s['geom']
    if geom == 'corrected':
        ci = zs / np.cos(th) / dz; xo = xs - zs * np.tan(th) + d; cl = np.cos(th); crr = np.cos(th)
    else:
        ci = zs / dz + 0 * xs; xo = xs - zs * np.sin(th); cl = 1.0 / np.sqrt(1.0 + np.sin(th) ** 2); crr = 1.0
    step = (bx[-1] - bx[0]) / (len(bx) - 1)
    cj = (xo - bx[0]) / step
    ok = (ci >= 0) & (ci <= S - 1) & (cj >= 0) & (cj <= B - 1)
    Ph = bil(P.astype(np.float64), ci, cj)
    lv = s['level']
    if geom == 'corrected' and lv is not None:
        Ph = Ph * 10.0 ** ((lv[0] + lv[1] * zs) / 10.0)
    Dl = np.minimum(cj, (B - 1) - cj) * abs(step) * cl
    if rule == 'mean':
        E = ok.astype(np.float64)
    else:
        dist = np.minimum(Dl, ((S - 1) - ci) * dz * crr)
        E = np.where(ok, np.clip(dist / cr.RAMP_MM, cr.W_MIN, 1.0), 0.0)
    return np.where(ok, Ph, 0.0), ok, E, Dl


def mc_output(slots, key, t, e, mc, tune, sh, rule, gate_max, off_x, off_g, dr, floor, S, B, dz, xg, zg, mg, lo, Zn, Xn, sg, diag, idx, mgate=None):
    keys = [0] + sorted(k for k in slots if k != 0)
    sp = e['s']
    act = float(np.clip((sp - 0.1) / 0.3, 0, 1)); act0 = float(np.clip((sp - 0.05) / 0.1, 0, 1))
    Vx = np.asarray(e['px']) / e['dt']; Vz = np.asarray(e['pz']) / e['dt']
    step0 = (xg[-1] - xg[0]) / (B - 1)
    zn_n = (zg / Zn * 2 - 1)[:, None]; xn_n = ((xg - xg[0]) / Xn * 2 - 1)[None, :]
    zcm = (np.arange(mg.nz) + 0.5) * MC_H - dz / 2; xcm = (np.arange(mg.nx) + 0.5) * MC_H - abs(step0) / 2
    zn_m = (zcm / Zn * 2 - 1)[:, None]; xn_m = (xcm / Xn * 2 - 1)[None, :]
    ramp_n = np.clip((zg - TOP0) / (TOP1 - TOP0), 0, 1)[:, None]
    newest = key
    bN = slots[newest]['b2']
    chi, clo = C_HI + sh, C_LO + sh
    Ps, Cs, Vs, mzs, info = [], [], [], [], []
    mI = np.arange(mg.nz, dtype=np.float64)[:, None]; mJ = np.arange(mg.nx, dtype=np.float64)[None, :]
    nI = np.arange(S, dtype=np.float64)[:, None]; nJ = np.arange(B, dtype=np.float64)[None, :]
    Ax = np.asarray(e.get('ax', np.zeros(4))); Az = np.asarray(e.get('az', np.zeros(4))); tc = e.get('tc', t)
    for k in keys:
        s = slots[k]
        age = t - s['t']
        # displacement from the time of the subframe to now: int v dt, v(t') = V + a (t' - tc) -> age V + a (age (t - tc) - age^2 / 2)
        qa = (age * (t - tc) - age * age / 2) * act0
        Kx = Vx * age * act0 + Ax * qa; Kz = Vz * age * act0 + Az * qa     # model coefficients of the displacement, mm
        Dxm = model_eval(Kx, zn_m, xn_m); Dzm = model_eval(Kz, zn_m, xn_m)      # mm, motion grid
        rx = rz = 0.0; rc = None
        if k != newest and mc['mc_refine'] and act > 0:
            A = bil(s['b2'], mI - Dzm / MC_H, mJ - Dxm / MC_H)
            rx, rz, rc = ref_match(A, bN)
            if rc >= 0.5: rx *= act; rz *= act
            else: rx = rz = 0.0
        ramp_m = np.clip((zcm - TOP0) / (TOP1 - TOP0), 0, 1)[:, None]
        Dxm = (Dxm + rx) * ramp_m; Dzm = (Dzm + rz) * ramp_m
        Dxn = (model_eval(Kx, zn_n, xn_n) + rx) * ramp_n; Dzn = (model_eval(Kz, zn_n, xn_n) + rz) * ramp_n
        zs = zg[:, None] - Dzn; xs = xg[None, :] - Dxn; fj0 = nJ - Dxn / step0
        Ph, vh, Eh, Dl = src_sample(s, k, zs, xs, fj0, S, B, dz, rule)
        if k == 0:
            xr = fj0 * step0                           # source x relative to the left frame side
            Xw = (B - 1) * step0
            gL = np.clip(Dxn / EDGE_GROW, 0, 1); gR = np.clip(-Dxn / EDGE_GROW, 0, 1)
            eL = np.where(gL > 0, np.clip(xr / (RAMP_MC * np.where(gL > 0, gL, 1)), 0, 1), 1.0)
            eR = np.where(gR > 0, np.clip((Xw - xr) / (RAMP_MC * np.where(gR > 0, gR, 1)), 0, 1), 1.0)
            Emc = np.minimum(eL, eR)
        else:
            Emc = np.clip(Dl / RAMP_MC, 0, 1)
        C = np.where(vh, (1 - act) * Eh + act * Emc, 0.0)
        mz = None
        if k != newest and act > 0:
            A = bil(s['b2'], mI - Dzm / MC_H, mJ - Dxm / MC_H)
            c2 = corrblk(A, bN, int(4.0 / MC_H) | 1)
            mzr = np.clip((chi - c2) / (chi - clo), 0, 1)
            mzs_ = nblur(mzr, np.ones_like(mzr, bool), 2.0 / MC_H)
            mz = mg.up(mzs_) * act
        Ps.append(Ph); Cs.append(C); Vs.append(vh); mzs.append(mz)
        info.append(dict(key=k, age=age, rx=rx, rz=rz, rc=rc))
    jn = keys.index(newest)
    if mgate is not None:
        # task 2.3: motion gate after the shift, target - the last 0 deg subframe, moved as well (only where it covers the pixel);
        # in motion it fades with depth as the weights to the newest (full to 18 mm, 0 from 28 mm): deep tissue is mostly noise there,
        # its m comes from the reliable blocks and the moved 0 deg follows the model extrapolated to depth (sway); at rest (act 0) unchanged
        fz = np.clip((FADE1 - zg) / (FADE1 - FADE0), 0, 1)[:, None]
        mg_ = mgate * (1.0 - act * (1.0 - fz))
        for i in range(1, len(keys)):
            Ps[i] = np.where(Vs[i] & Vs[0], (1 - mg_) * Ps[i] + mg_ * Ps[0], Ps[i])
    fade =np.clip((FADE1 - zg) / (FADE1 - FADE0), 0, 1)[:, None]
    Ws = []
    mm_sum = 0.0; mm_n = 0
    for i, k in enumerate(keys):
        if i == jn or mzs[i] is None: Ws.append(Cs[i]); continue
        loss = mzs[i] * Cs[jn] * gate_max * fade
        Ws.append(Cs[i] * (1 - loss)); mm_sum += float(mzs[i].mean()); mm_n += 1
    tot = sum(Ws)
    add = np.clip(EPS_HOLE - tot, 0, None) / EPS_HOLE
    P00 = slots[0]['P'].astype(np.float64)
    Ws.append(add); Ps.append(P00); Vs.append(np.ones((S, B), bool))
    sw = np.maximum(sum(Ws), 1e-6)
    fillP = sum(w * p for w, p in zip(Ws, Ps)) / sw
    if rule == 'mean':
        Lo = cr.lev20(fillP, floor)
    else:
        Wt = [lo.down(w) for w in Ws]
        fk = dict(speckle=tune['speckle'], edge=tune['edge'], sel=tune['sel'])
        if rule == 'pyramid_db':
            U = [cr.PIVOT + 256.0 / cr.U_DR * np.maximum(cr.lev20(p, floor) + off_x[:, None], cr.U_XMIN) for p in Ps]
            los = [lo.down_valid(u, v)[0] for u, v in zip(U, Vs)]
            F, fl_ = fuse(los, Wt, cr.PYR_MM, **fk)
            Lo = cr.lev20(fillP, floor) + lo.up(F - fl_) * (cr.U_DR / 256.0 * tune['detail'])
        else:
            G = [np.where(v, np.clip(np.floor(cr.PIVOT + 256.0 / dr * (cr.lev20(p, floor) + off_g[:, None]) + 0.5), 0, 255), 0.0) for p, v in zip(Ps, Vs)]
            base = sum(w * g for w, g in zip(Ws, G)) / sw
            los = []; vls = []
            for g, v in zip(G, Vs):
                a, b = lo.down_valid(g, v); los.append(a); vls.append(b)
            n3 = len(keys)
            los[:n3] = sg.apply(los[:n3], vls[:n3], keys, 0, cr.PYR_MM)
            F, fl_ = fuse(los, Wt, cr.PYR_MM, **fk)
            gout = np.clip(base + lo.up(F - fl_) * tune['detail'], 0, 255)
            Lo = (gout - cr.PIVOT) * dr / 256.0 - off_g[:, None]
    out = dict(Lo=Lo.astype(np.float32), m_mean=mm_sum / max(1, mm_n), act=act, act0=act0, slots=info,
               hole=float((add > 0).mean()), P0=slots[0]['P'])
    if diag is not None: diag[idx] = dict(W=[w.astype(np.float32) for w in Ws])
    return out
