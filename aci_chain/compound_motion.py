# ACI compound motion gate reference (Claude, 21.12.2026; TASK_artus_studio_compound_motion_gate.md). numpy only.
# Rolling compound (compound.py) + motion detector, the same formulas as AciCompound (C++):
#  1) every new subframe of angle th: its level L = 10 lg(P + 1), P = I^2 + Q^2, is compared with the previous subframe of the same angle
#     (one cycle earlier) in blocks of gate_block_mm x gate_block_mm on the native grid of that angle:
#       blocks: nbz = max(1, floor(S*dz/block + 0.5)), nbx = max(1, floor(B*|step|/block + 0.5)); edges e_k = floor(k*N/nb);
#       c = Pearson correlation of L_new and L_prev over the block (var ~ 0 -> c = 1);
#       noise: block level 10 lg(mean P_new) < N(r) + gate_snr_db (N - noise_*.csv of the active set, r = depth of the block centre along the beam)
#       -> c = 1 (stationary: in noise the correlation is low by itself);
#  2) m = clip((c_hi - c) / (c_hi - c_lo), 0, 1); the block map m is smoothed by a Gaussian of sigma = gate_block_mm
#     (separable, radius ceil(3 sigma) blocks, edge = nearest block) and moved onto the block grid of the 0 deg subframe:
#     centre of a 0 deg block (x, z) -> r = z / cos(th), x_beam = x - z tan(th) + d(th) (naive: r = z, x_beam = x - z sin(th)) -> bilinear
#     on the block centres of angle th (clamped to the outer centres);
#  3) time: M (block map on the 0 deg grid, common for all angles) = m if m >= M (attack at once), else m + (M - m) * a,
#     a = exp(-1 / (gate_release_cycles * n_angles)) (release: time constant gate_release_cycles cycles), on every subframe;
#  4) pixel map m(i, j): bilinear on the 0 deg block centres (clamped); output P_out = (1 - m) P_compound + m P_newest,
#     P_newest - the newest subframe covering the pixel, on the 0 deg grid with the compound geometry (cos th, offset, level correction);
#     L_out = 20 lg(sqrt(P_out) + level_floor).
# 22.12 (TASK_artus_studio_compound_gate_fill.md):
#  5) fill (fill=1): noise blocks are not "stationary" any more - their raw m = normalized Gaussian convolution over the reliable
#     (non-noise) blocks of the same subframe: sum(w m) / sum(w), w = exp(-d^2 / (2 fill_mm^2)), d - distance of block centres in mm,
#     only blocks with d <= 2 fill_mm (8 mm); no reliable block within 2 fill_mm -> median m of all reliable blocks of the subframe;
#     no reliable block at all -> 0 (as before). Then the same Gaussian sigma = block_mm, 0 deg grid, time as in 2), 3).
#  6) edge (edge_mm > 0): P_newest near the coverage edge of a steered subframe goes smoothly to the next newest subframe covering the
#     point (in the end the 0 deg one): layers in the order of time, newest = newest + w (W - newest),
#     w = clip(min(lateral distance to the beam edge, depth distance to the last sample) / edge_mm, 0, 1) inside the coverage, 0 outside;
#     lateral distance = min(cj, B-1-cj) * |step| (mm), depth distance = (S-1-ci) * dz. edge_mm = 0: hard switch (as b652378).
#  fill=0 and edge_mm=0 give the b652378 output exactly.
import numpy as np
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from compound import warp

# snr_db: the task gives 6 dB; on the static Leeds recording (17.12) blocks 9..17 dB above the noise (40..49 mm) have c 0.77..0.87
# (dark speckle points are in the noise) -> 22 % of the image "moving". 16 dB: 0 % (results\artus_studio_compound_motion_gate.md, sweep)
DEFAULTS = dict(block_mm=2.0, c_hi=0.90, c_lo=0.60, release_cycles=3.0, snr_db=16.0, fill=1, fill_mm=4.0, edge_mm=2.0)
DEFAULTS_B652378 = dict(DEFAULTS, fill=0, edge_mm=0.0)


def rnd(v):
    return int(np.floor(v + 0.5))


class BlockGrid:
    """Blocks of block_mm on a grid S samples x B beams (dz mm, beam step mm)."""
    def __init__(self, S, B, dz, step, block_mm):
        self.nbz = max(1, rnd(S * dz / block_mm)); self.nbx = max(1, rnd(B * abs(step) / block_mm))
        self.ez = np.array([(k * S) // self.nbz for k in range(self.nbz + 1)], np.int64)
        self.ex = np.array([(k * B) // self.nbx for k in range(self.nbx + 1)], np.int64)
        self.cz = (self.ez[:-1] + self.ez[1:] - 1) / 2.0   # block centres, fractional sample index
        self.cx = (self.ex[:-1] + self.ex[1:] - 1) / 2.0   # fractional beam index
        self.sig_z = block_mm / (dz * S / self.nbz)          # Gaussian sigma = block_mm, in blocks
        self.sig_x = block_mm / (abs(step) * B / self.nbx)

    def fz(self, i):  # fractional sample index -> fractional block index (clamped)
        return np.interp(i, self.cz, np.arange(self.nbz, dtype=np.float64)) if self.nbz > 1 else np.zeros_like(np.asarray(i, np.float64))

    def fx(self, j):
        return np.interp(j, self.cx, np.arange(self.nbx, dtype=np.float64)) if self.nbx > 1 else np.zeros_like(np.asarray(j, np.float64))

    def sums(self, a):
        return np.add.reduceat(np.add.reduceat(a, self.ez[:-1], axis=0), self.ex[:-1], axis=1)


def gauss_kernel(sig):
    if sig <= 0: return np.array([1.0])
    R = int(np.ceil(3.0 * sig)); k = np.arange(-R, R + 1, dtype=np.float64)
    w = np.exp(-0.5 * (k / sig) ** 2); return w / w.sum()


def smooth(m, sz, sx):
    """separable Gaussian, edge = nearest block"""
    out = m.astype(np.float64)
    for ax, s in ((0, sz), (1, sx)):
        w = gauss_kernel(s); R = (len(w) - 1) // 2; n = out.shape[ax]
        acc = np.zeros_like(out)
        for t in range(-R, R + 1):
            idx = np.clip(np.arange(n) + t, 0, n - 1)
            acc += w[t + R] * np.take(out, idx, axis=ax)
        out = acc
    return out


def bilin(G, fz, fx):
    """G [nz, nx]; fz, fx arrays (broadcastable) of fractional block indices, already clamped to [0, n-1]."""
    nz, nx = G.shape
    if nz > 1:
        i0 = np.minimum(np.floor(fz).astype(np.int64), nz - 2); a = fz - i0
    else:
        i0 = np.zeros_like(fz, np.int64); a = np.zeros_like(fz)
    if nx > 1:
        j0 = np.minimum(np.floor(fx).astype(np.int64), nx - 2); b = fx - j0
    else:
        j0 = np.zeros_like(fx, np.int64); b = np.zeros_like(fx)
    i1 = np.minimum(i0 + 1, nz - 1); j1 = np.minimum(j0 + 1, nx - 1)
    return G[i0, j0] * (1 - a) * (1 - b) + G[i1, j0] * a * (1 - b) + G[i0, j1] * (1 - a) * b + G[i1, j1] * a * b


def level10(P):
    return (10.0 * np.log10(P.astype(np.float64) + 1.0)).astype(np.float32)


def block_corr(Ln, Lp, Pn, grid, dz, z0, noise, p):
    """correlation c, noise flags, raw m on the block grid of one angle"""
    a = Ln.astype(np.float64); b = Lp.astype(np.float64)
    n = grid.sums(np.ones_like(a))
    sa, sb = grid.sums(a), grid.sums(b)
    saa, sbb, sab = grid.sums(a * a), grid.sums(b * b), grid.sums(a * b)
    va = saa - sa * sa / n; vb = sbb - sb * sb / n; cv = sab - sa * sb / n
    den = va * vb
    c = np.where(den > 1e-12, cv / np.sqrt(np.maximum(den, 1e-300)), 1.0)
    lev = 10.0 * np.log10(np.maximum(grid.sums(Pn.astype(np.float64)) / n, 1e-30))
    if noise is not None:
        N = np.interp(z0 + grid.cz * dz, noise[0], noise[1])
        nz = lev < (N[:, None] + p['snr_db'])
    else:
        nz = np.zeros_like(c, bool)
    c = np.where(nz, 1.0, c)
    m = np.clip((p['c_hi'] - c) / (p['c_hi'] - p['c_lo']), 0.0, 1.0)
    return c, nz, m, lev


def fill_noise(m, nz, grid, dz, step, fill_mm):
    """22.12: raw m of noise blocks from the reliable blocks (normalized Gaussian, radius 2 fill_mm; else median of reliable)."""
    ok = ~nz
    if not nz.any() or not ok.any():
        return m, 0
    Z = grid.cz * dz; X = grid.cx * abs(step)
    zi, xi = np.nonzero(nz); zr, xr = np.nonzero(ok)
    mr = m[zr, xr]
    sig = float(fill_mm); rad2 = (2.0 * sig) ** 2
    dzm = Z[zi][:, None] - Z[zr][None, :]; dxm = X[xi][:, None] - X[xr][None, :]
    d2 = dzm * dzm + dxm * dxm
    w = np.where(d2 <= rad2, np.exp(-0.5 * d2 / (sig * sig)), 0.0) if sig > 0 else (d2 == 0).astype(np.float64)
    sw = w.sum(axis=1)
    med = float(np.median(mr))
    out = m.copy()
    out[zi, xi] = np.where(sw > 0, (w * mr[None, :]).sum(axis=1) / np.where(sw > 0, sw, 1.0), med)
    return out, int((sw <= 0).sum())


def edge_weight(xb, th, dz, xg, zg, d, geom, S, B, edge_mm, z0=0.0):
    """22.12: weight of a steered subframe in P_newest on the grid zg x xg (as warp): 0 outside, ramps to 1 over edge_mm inside.
    23.12: z0 - start depth of the RF window (zg absolute); 0 - as before."""
    Z = zg[:, None].astype(np.float64); X = xg[None, :].astype(np.float64)
    if geom == 'corrected':
        r = Z / np.cos(th); xo = X - Z * np.tan(th) + d
    else:
        r = Z + 0 * X; xo = X - Z * np.sin(th)
    ci = (r - z0) / dz if z0 else r / dz
    step = (xb[-1] - xb[0]) / (len(xb) - 1)
    cj = (xo - xb[0]) / step
    valid = (ci >= 0) & (ci <= S - 1) & (cj >= 0) & (cj <= B - 1)
    if edge_mm <= 0:
        return valid.astype(np.float64)
    dl = np.minimum(cj, (B - 1) - cj) * abs(step)
    dr = ((S - 1) - ci) * dz
    w = np.clip(np.minimum(dl, dr) / edge_mm, 0.0, 1.0)
    return np.where(valid, w, 0.0)


def signed_edge_mm(xb, th, dz, xg, zg, d, geom, B):
    """signed lateral distance (mm) to the beam edge of a steered subframe on the 0 deg grid: > 0 inside, < 0 outside (checks)."""
    Z = zg[:, None].astype(np.float64); X = xg[None, :].astype(np.float64)
    xo = (X - Z * np.tan(th) + d) if geom == 'corrected' else (X - Z * np.sin(th))
    step = (xb[-1] - xb[0]) / (len(xb) - 1)
    cj = (xo - xb[0]) / step
    return np.minimum(cj, (B - 1) - cj) * abs(step)


class MotionGate:
    def __init__(self, p=None, noise=None):
        self.p = dict(DEFAULTS); self.p.update(p or {})
        self.noise = noise          # (z_mm, N_dB) or None
        self.prevL = {}             # angle key -> L of the previous subframe of that angle
        self.M = None               # block map on the 0 deg grid
        self.last = None            # info of the last update

    def update(self, key, th, P, bx, ref_bx, dz, d, n_angles, geom='corrected', z0=0.0):
        S, B = P.shape
        L = level10(P)
        step = (bx[-1] - bx[0]) / (B - 1)
        g = BlockGrid(S, B, dz, step, self.p['block_mm'])
        if self.M is None or self.M.shape != (g.nbz, g.nbx):
            self.M = np.zeros((g.nbz, g.nbx), np.float64)
        info = None
        prev = self.prevL.get(key)
        if prev is not None and prev.shape == L.shape:
            c, nz, m, lev = block_corr(L, prev, P, g, dz, z0, self.noise, self.p)
            m_reliable = m
            nmed = 0
            if self.p.get('fill', 0):
                m, nmed = fill_noise(m, nz, g, dz, step, self.p['fill_mm'])
            ms = smooth(m, g.sig_z, g.sig_x)
            # onto the 0 deg block grid
            step0 = (ref_bx[-1] - ref_bx[0]) / (B - 1)
            Z = (z0 + g.cz * dz) if z0 else g.cz * dz              # 0 deg block centres (same block edges: same S, B); 23.12: + z0
            X = ref_bx[0] + g.cx * step0
            Zg = Z[:, None]; Xg = X[None, :]
            if geom == 'corrected':
                r = Zg / np.cos(th); xo = Xg - Zg * np.tan(th) + d
            else:
                r = Zg + 0 * Xg; xo = Xg - Zg * np.sin(th)
            fz = g.fz((r - z0) / dz if z0 else r / dz); fx = g.fx((xo - bx[0]) / step)
            mm = bilin(ms, np.broadcast_to(fz, (g.nbz, g.nbx)), np.broadcast_to(fx, (g.nbz, g.nbx)))
            a = np.exp(-1.0 / (self.p['release_cycles'] * n_angles))
            self.M = np.where(mm >= self.M, mm, mm + (self.M - mm) * a)
            info = dict(c=c, noise=nz, m_raw=m_reliable, m_filled=m, fill_median_blocks=nmed, m_smooth=ms, m_map=mm, key=key)
        self.prevL[key] = L
        self.grid = g
        self.last = info
        return info

    def pixel_map(self, S, B):
        g = self.grid
        fz = g.fz(np.arange(S, dtype=np.float64))[:, None]; fx = g.fx(np.arange(B, dtype=np.float64))[None, :]
        return bilin(self.M, np.broadcast_to(fz, (S, B)), np.broadcast_to(fx, (S, B))).astype(np.float32)


def run(frames, dz, offsets, level=(0.417, 0.05657), floor=0.5, gate_p=None, noise=None, geom='corrected', gate=True, keep=None, cb=None):
    """frames: list of (P [S,B] float32, bx [B] mm, th rad, t_s). Rolling buffer as AciCompound::Add.
    Returns list of per-subframe dicts (None until the set is complete); outputs with keep (set of indices) carry arrays."""
    gm = MotionGate(gate_p, noise)
    slots = {}; order = []; setk = None
    res = []
    for idx, (P, bx, th, t) in enumerate(frames):
        key = int(np.floor(np.degrees(th) * 10 + 0.5)) if th >= 0 else -int(np.floor(-np.degrees(th) * 10 + 0.5))
        if setk is None and key in slots:
            setk = sorted(slots.keys())
        slots[key] = (P, np.asarray(bx, np.float64), th, t)
        info = None
        if setk is not None and gate:
            ref = slots.get(0)
            ref_bx = ref[1] if ref else np.asarray(bx, np.float64)
            dd = offsets.get(round(np.degrees(th), 1), 0.0) if geom == 'corrected' else 0.0
            info = gm.update(key, th, P, np.asarray(bx, np.float64), ref_bx, dz, dd, len(setk), geom)
        elif gate:
            gm.prevL[key] = level10(P)
        if setk is None or len(slots) < len(setk) or 0 not in slots:
            res.append(None); continue
        S, B = P.shape
        P0, xb0, _, t0 = slots[0]
        zg = np.arange(S) * dz; xg = xb0
        acc = P0.astype(np.float64).copy(); n = np.ones((S, B), np.float64)
        newest = P0.astype(np.float64).copy()
        st = sorted([(v[3], k) for k, v in slots.items() if k != 0])
        for tk, k in st:
            Pk, xbk, thk, _ = slots[k]
            d = offsets.get(round(np.degrees(thk), 1), 0.0) if geom == 'corrected' else 0.0
            W, v = warp(Pk, xbk, thk, dz, xg, zg, d, geom)
            W = W.astype(np.float64)
            if geom == 'corrected' and level is not None:
                W = W * (10.0 ** ((level[0] + level[1] * zg) / 10.0))[:, None]
            acc += W; n += v
            if tk > t0:
                em = gm.p.get('edge_mm', 0.0) if gate else 0.0
                if em > 0:
                    wgt = edge_weight(xbk, thk, dz, xg, zg, d, geom, S, B, em)
                    newest = newest + wgt * (W - newest)
                else:
                    newest = np.where(v, W, newest)
        Pc = acc / np.maximum(n, 1)
        if gate:
            m = gm.pixel_map(S, B).astype(np.float64)
            Pout = (1 - m) * Pc + m * newest
        else:
            m = np.zeros((S, B)); Pout = Pc
        Lc = (20.0 * np.log10(np.sqrt(Pc) + floor)).astype(np.float32)
        Lo = (20.0 * np.log10(np.sqrt(Pout) + floor)).astype(np.float32)
        out = dict(idx=idx, key=key, t=t, m_mean=float(m.mean()), info=info, M=gm.M.copy())
        if keep is None or idx in keep:
            out.update(Lc=Lc, Lo=Lo, m=m.astype(np.float32), P0=P0)
        if cb: cb(out)
        res.append(out)
    return res, gm


def load_rf5(path, n=None):
    sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
    from rf5 import read_rf5
    fr = read_rf5(path)
    if n: fr = fr[:n]
    out = []
    for k, (h, I, Q) in enumerate(fr):
        P = (I.astype(np.float32) ** 2 + Q.astype(np.float32) ** 2)
        out.append((P, h['beam_x_um'] / 100.0, float(h['angle'][0]), 0.036 * k))   # subframes 36 ms apart (COMP1)
    return out


def load_noise(path):
    z, v = [], []
    for ln in open(path, encoding='utf-8'):
        if ln.startswith('#') or ln.startswith('z_mm'): continue
        s = ln.strip().split(',')
        if len(s) >= 2: z.append(float(s[0])); v.append(float(s[1]))
    return np.array(z), np.array(v)


NOISE_FILE = r'C:\rx\calib\L15-7H40-A5\9X-015\20261221_192213\noise_L15-7H40-A5_10MHz_High.csv'
OFFSETS = {-10.0: 0.234, 10.0: -0.206}
DZ = 0.01925
