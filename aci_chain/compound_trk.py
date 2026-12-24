# ACI compound "Tracking" v2 - motion compensation in real time (Claude, 23.12.2026; TASK_artus_studio_tracking_fast.md). numpy only.
# Reference of AciCompound (C++, section "23.12") for motion_comp = 1; motion_comp = 0 -> compound_rules.run as it is.
# The previous version (22.12d) stays in compound_mc.py ("Tracking before" of the report).
#
# Geometry. Native grid of the 0 deg subframe S x B: sample i at the depth z0 + i dz (z0 - start depth of the RF window, header
# start_depth / IUsgWindowRF), beam j at x = bx0[0] + j step0 (uniform step, step0 > 0). Steered subframe th, sample i at the range
# z0 + i dz along the beam (corrected: (z, x) -> r = z / cos th, x_beam = x - z tan th + d; naive: r = z, x_beam = x - z sin th).
# Model coordinates: zn = zr / Zn * 2 - 1, xn = xr / Xn * 2 - 1, zr = i dz / xr = j step0 for native pixels, cell centres
# (k + 0.5) h - dz / 2 and (q + 0.5) h - step0 / 2 for the grids of h mm; Zn = nz h, Xn = nx h (motion grid h = 0.16 mm).
#
# Intake (every subframe), only when the set of angles is complete and has 0 deg:
#  1) Pd = area mean of P over cells of 0.16 mm on the own (sample, beam) grid of the subframe (overlap weights of the 0 deg motion grid);
#     motion image Pm on the 0 deg motion grid: 0 deg - Pd; steered - bilinear in Pd at the cell centre mapped by the geometry
#     (fa = (ci + 0.5) dz / h - 0.5, fb = (cj + 0.5) |step| / h - 0.5), covered vm if fa in [0, nz-1], fb in [0, nx-1], level correction
#     10^((a0 + a1 z) / 10) at the cell depth. Lm = 10 lg(Pm + 1) (0 outside vm), b2 = band(Lm, vm, 2, 14) (compound_mc.band),
#     b2h = 2 x 2 mean of b2 (grid 0.32 mm), vh = all four cells covered.
#  2) Same-angle estimate (b2 of the new subframe vs b2 of the previous one of its angle, dt from the time stamps):
#     tracking (the previous subframe had an accepted estimate): prediction D = V dt + A dt (tm - tc) from the last accepted estimate
#     (V = model / dt, A - acceleration, tc - its cycle centre, tm - centre of this cycle), centre of the search = mean of the predicted
#     model over the 15 template centres, window +-3 mm lateral, +-0.6 mm axial on the 0.16 mm grid (15 templates 8 x 12 mm,
#     correlation without the mean as compound_mc.scores); accepted if corr >= mc_min_corr_track and the peak is inside the window;
#     else (start, lost): full search +-mc_search_mm lateral, +-mc_search_mm / 4 axial, coarse on the 0.64 mm grid, +-4 points on 0.16 mm
#     (compound_mc.global_shift on b2); accepted if corr >= mc_min_corr_full and confirmed: the newest other-angle subframe moved by the
#     new velocity registers to the new subframe with rc >= 0.6 (ref_match on the 0.32 mm grid).
#     Blocks 19 x 19 points around the integer global peak (+-4 points tracking, +-6 full), weights clip(c)^2, model fit, speed s,
#     act, act0 and the acceleration as compound_mc (22.12d) - only the band b2 instead of b1.
#  3) Fallback weight beta = n / 3, n = 0..3: accepted -> n = 0 (compensation at once), else n + 1 (start n = 3): the change to the
#     ordinary rule goes over 3 subframes (task 2.1), the return to the compensation is immediate. n > 0: motion gate on the motion grid
#     (block correlation of Lm and Lm of the previous subframe of the angle over the cells of the 2 mm blocks of the 0 deg grid where both
#     are covered, noise -> stationary, fill, Gaussian, release as compound_motion; the state M is reset when n leaves 0).
# Output (newest subframe at the time t):
#  n = 3: compound_rules.rules_output with the map of that gate (gate_target as set); n = 0: the compensated output below;
#  1, 2: L = (1 - beta) L_mc + beta L_rules (smooth change to the ordinary rule after a loss, 3 subframes).
#  Compensated output (estimate e = the last accepted one): every subframe j moved by D_j = (V age + A (age (t - tc) - age^2 / 2)) act0
#  (+ refinement r_j to the newest on the 0.32 mm grid, rc >= 0.5, times act), surface ramp clip((z - 0.8) / 1.7) at the absolute depth;
#  source of the output pixel (z, x): (z - Dz, x - Dx) -> bilinear in the subframe itself (level correction at the output depth);
#  no motion gate to 0 deg. Weights C = (1 - act) E_rule + act E_mc (as 22.12d), misregistration mz on the 0.32 mm grid
#  (corrblk 13 points, Gaussian 2 mm), W_j = C_j (1 - mz_j C_newest gate_max fade(z)).
#  Holes (tot = sum W < 0.35): weight (0.35 - tot) / 0.35 of the fill Pf: Pf = the last 0 deg NOT moved, then every moved subframe from
#  the oldest to the newest over it with the weight clip(d_in / 3 mm, 0, 1) (d_in - distance inside its moved coverage: lateral and
#  depth edges) - the newest subframe where it is, else the next one in time, the old unmoved 0 deg only where nothing else is.
#  Rule on the layers (subframes + fill) with the weights: mean / pyramid_db / sdk_pyramid as compound_mc; pyramid: F >= (3 x 3 minimum
#  over the cells of the minimum over the layers with weight > 0 of their lo images) - 3 dB (pyramid_db: 3 * 256 / 60 u, sdk: 3 * 256 / DR).
#
# 24.12 (TASK_artus_studio_tracking_contact.md; C++ AciCompound "24.12c"):
#  contact (contact.py): every subframe (complete set or not) updates the contact state of its angle (16 lines, hysteresis
#     contact_on_db / contact_off_db); the slot keeps its line states 'cl'. Motion images: cells whose line (beam of the cell centre in the
#     subframe's own beams, line = floor(round(cj) * 16 / B)) is not in contact are not covered (vm = 0: no band, no blocks, zero in the
#     templates and the registrations); a template takes part only if >= 50 % of its cells are in contact lines (the mean of the scores is
#     over the templates taken). All lines in contact -> the images as before.
#     Contact lines of the newest subframe < contact_min_lines * 16 -> no estimate (tracking off, est_last none, run 0).
#  observability: at the integer global peak (gz, gx) the scores at (gz, gx +- 3) and (gz +- 3, gx) (the same templates):
#     kx = R0 - (R(gz, gx-3) + R(gz, gx+3)) / 2, kz the same axially; lateral observable if kx >= KX_MIN * kz (and kx >= KX_ABS).
#     Not observable: px = Vx_conf * dt * max(0, 1 - n / 5) (Vx_conf - lateral model / dt of the last observable accepted estimate,
#     n - subframes since it), lateral acceleration 0; the compensated output then does not apply the lateral refinement (rx = 0).
#  entry / exit: run = consecutive accepted estimates whose centre velocity (px[0], pz[0]) / dt changes <= JUMP_MMS from the previous one
#     (a larger jump starts a new run of 1); engaged = run >= mc_enter_count; step nb: engaged -> nb - 1 (entry over 3 subframes),
#     else nb + 1 (exit over 3 subframes), 0..3. Output: nb = 3 Steady (the rule without any gate), 0 compensated, 1 / 2 blend
#     L = (1 - nb / 3) L_mc + nb / 3 L_steady. No motion gate in Tracking (GridGate is not used).
import numpy as np
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr
import compound_mc as mcold
import contact as ctc
from compound_pyramid import fuse, SdkGate

H, H2 = 0.16, 0.32
DEFAULTS = dict(motion_comp=1, mc_search_mm=10.0, mc_min_corr_track=0.45, mc_min_corr_full=0.60, mc_refine=1,
                contact_on_db=12.0, contact_off_db=8.0, contact_min_lines=0.3, mc_enter_count=4)
JUMP_MMS = 60.0         # entry: velocity change between consecutive accepted estimates, mm/s
LAT_DECAY = 5           # subframes of the decay of the lateral velocity when not observable
LAG_K = 3               # curvature lag, motion cells (0.48 mm)
KX_MIN = 0.08           # lateral observable: kx >= KX_MIN kz (records: 0.19..0.55; synthetic layers eps 0.1: 0.01..0.02)
KX_ABS = 0.010          # and kx >= KX_ABS (records: >= 0.017 when accepted; layers 0.004..0.007)
TPL_CONTACT = 0.5       # share of the template cells in contact lines
TUNE_DEFAULTS = dict(sens=50.0, speckle=0.20, edge=1.0, sel=1.0, detail=1.0)
TRK_X, TRK_Z = 3.0, 0.6            # tracking window, mm
CONFIRM_RC = 0.6
REF_RC = 0.5
C_HI, C_LO = 0.75, 0.30
FADE0, FADE1 = 18.0, 28.0
TOP0, TOP1 = 0.8, 2.5
EPS_HOLE = 0.35
RAMP_MC = 3.0
EDGE_GROW = 0.5
RAMP_HOLE = 3.0
BLACK_DB = 3.0
CLAMP_WREL = 0.0        # layers below this share of the total weight are not counted in the minimum
GF_EPS = 1e-6           # 24.12c: gate factor 1 - m C_newest gate_max fade below this -> 0
CLAMP_NATIVE = False    # 2.4 limit applied to the output level on the native grid
CLAMP_NATIVE_WREL = 0.1
NB = 3                              # fallback steps
BLK = 19
BSR_TRACK, BSR_FULL = 4, 6

model_eval = mcold.model_eval
band = mcold.band
nblur = mcold.nblur
corrblk = mcold.corrblk
down_n = mcold.down_n
scores = mcold.scores
peak = mcold.peak
fit_model = mcold.fit_model
bil = mcold.bil


def rnd(v):
    return int(np.floor(v + 0.5))


# ------------------------------------------------------------------ grids
class Grid:
    """0 deg native grid and the motion grid (h = 0.16 mm), 0.32 mm grid; noise at the cell centres"""
    def __init__(self, S, B, dz, bx0, z0, noise):
        self.S, self.B, self.dz, self.z0 = S, B, dz, z0
        self.bx00 = float(bx0[0]); self.step0 = float((bx0[-1] - bx0[0]) / (B - 1))
        self.lg = cr.LoGrid(S, B, dz, self.step0, H)
        self.nz, self.nx = self.lg.nz, self.lg.nx
        self.Zn, self.Xn = self.nz * H, self.nx * H
        self.zc = (np.arange(self.nz) + 0.5) * H - dz / 2; self.xc = (np.arange(self.nx) + 0.5) * H - self.step0 / 2
        self.nz2, self.nx2 = self.nz // 2, self.nx // 2
        self.zc2 = (np.arange(self.nz2) + 0.5) * H2 - dz / 2; self.xc2 = (np.arange(self.nx2) + 0.5) * H2 - self.step0 / 2
        self.Nz = np.interp(z0 + self.zc, *noise) if noise is not None else np.full(self.nz, -1e9)
        self.lo2 = cr.LoGrid(S, B, dz, self.step0, H2)      # up of the 0.32 mm maps (fz, fx)
        self.lo2.fz = np.clip((np.arange(S) + 0.5) * dz / H2 - 0.5, 0, self.nz2 - 1)
        self.lo2.fx = np.clip((np.arange(B) + 0.5) * self.step0 / H2 - 0.5, 0, self.nx2 - 1)

    def down(self, P):
        return (self.lg.Az @ P.astype(np.float64) @ self.lg.Ax.T) / np.outer(self.lg.Az1, self.lg.Ax1)


def geo_of(slot, offsets, geom):
    th = slot['th']
    d = offsets.get(round(np.degrees(th), 1), 0.0) if (geom == 'corrected' and slot['key'] != 0) else 0.0
    bx = slot['bx']
    return th, d, float(bx[0]), float((bx[-1] - bx[0]) / (len(bx) - 1))


def prep(slot, g, offsets, geom, level):
    """motion images of a slot (on the 0 deg motion grid)"""
    Pd = g.down(slot['P'])
    if slot['key'] == 0:
        Pm = Pd; vm = np.ones((g.nz, g.nx), bool)
        cj = np.broadcast_to((g.xc / g.step0)[None, :], (g.nz, g.nx))
    else:
        th, d, bxk0, stk = geo_of(slot, offsets, geom)
        Z = (g.z0 + g.zc)[:, None]; X = (g.bx00 + g.xc)[None, :]
        if geom == 'corrected':
            r = Z / np.cos(th); xo = X - Z * np.tan(th) + d
        else:
            r = Z + 0 * X; xo = X - Z * np.sin(th)
        ci = (r - g.z0) / g.dz; cj = (xo - bxk0) / stk
        fa = (ci + 0.5) * g.dz / H - 0.5; fb = (cj + 0.5) * abs(stk) / H - 0.5
        vm = (fa >= 0) & (fa <= g.nz - 1) & (fb >= 0) & (fb <= g.nx - 1)
        Pm = bil(Pd, fa, fb)
        if geom == 'corrected' and level is not None:
            Pm = Pm * (10.0 ** ((level[0] + level[1] * (g.z0 + g.zc)) / 10.0))[:, None]
        Pm = np.where(vm, Pm, 0.0)
    # 24.12c contact: cells of the lines not in contact are not covered
    cl = slot.get('cl')
    if cl is not None and not bool(np.all(cl)):
        ln = np.clip(np.floor(cj + 0.5), 0, g.B - 1).astype(np.int64) * ctc.NL // g.B
        cmask = np.asarray(cl, bool)[ln]
        vm = vm & cmask
        Pm = np.where(vm, Pm, 0.0)
    else:
        cmask = None
    slot['cm'] = cmask
    Lm = np.where(vm, 10.0 * np.log10(Pm + 1.0), 0.0)
    b2 = band(Lm, vm, 2.0, 14.0)
    slot.update(Pm=Pm, vm=vm, Lm=Lm, b2=b2, b2h=down_n(b2, 2), img=True)
    if DIAG.get('local_b1'): slot['b1'] = band(Lm, vm, 1.0, 8.0)


DIAG = {}      # development switches (trk_fast_try.py): local_b1 - blocks of the model on b1 (22.12d) instead of b2


# ------------------------------------------------------------------ estimate
def templates(nz, nx):
    th, tw = int(8 / H), int(12 / H)
    zs = [int(2 / H), int(8 / H), int(14 / H)]
    xs = [int(k * (nx - tw) / 4) for k in range(5)]
    return th, tw, zs, xs


def predict(el, t, tp, g):
    """displacement model over [tp, t] from the last accepted estimate el; mean over the template centres (mm)"""
    dt = t - tp; tm = 0.5 * (t + tp)
    kx = np.asarray(el['px']) / el['dt'] * dt + np.asarray(el['ax']) * dt * (tm - el['tc'])
    kz = np.asarray(el['pz']) / el['dt'] * dt + np.asarray(el['az']) * dt * (tm - el['tc'])
    th, tw, zs, xs = templates(g.nz, g.nx)
    zn = np.array([((z0 + 0.5 * th) * H) / g.Zn * 2 - 1 for z0 in zs for _ in xs])
    xn = np.array([((x0 + 0.5 * tw) * H) / g.Xn * 2 - 1 for _ in zs for x0 in xs])
    return float(np.mean(model_eval(kx, zn, xn))), float(np.mean(model_eval(kz, zn, xn)))


def tpl_pos(nz, nx, cmask=None):
    """template corners (z0, x0); 24.12c: with a contact mask only those with >= TPL_CONTACT of their cells in contact lines"""
    th, tw, zs, xs = templates(nz, nx)
    out = []
    for z0 in zs:
        for x0 in xs:
            if cmask is not None and float(np.mean(cmask[z0:z0 + th, x0:x0 + tw])) < TPL_CONTACT - 1e-12:
                continue
            out.append((z0, x0))
    return out


def global_track(bnew, bprev, pdx, pdz, pos=None):
    th, tw, zs, xs = templates(*bnew.shape)
    if pos is None: pos = [(z0, x0) for z0 in zs for x0 in xs]
    Rx, Rz = rnd(TRK_X / H), rnd(TRK_Z / H)
    cz, cx = rnd(-pdz / H), rnd(-pdx / H)
    Tf = [(z0, x0, bnew[z0:z0 + th, x0:x0 + tw]) for z0, x0 in pos]
    R = scores(Tf, bprev, Rz, Rx, cz, cx)
    sz, sx, v, (iz, ix), inner = peak(R, Rz, Rx)
    return -(sx + cx) * H, -(sz + cz) * H, v, (cz + iz, cx + ix), inner


def global_full(bnew, bprev, search_mm, pos=None):
    """compound_mc.global_shift with the template list pos (all 15 -> the same result)"""
    nz, nx = bnew.shape
    th, tw, zs, xs = templates(nz, nx)
    if pos is None: pos = [(z0, x0) for z0 in zs for x0 in xs]
    Rx = int(np.floor(search_mm / H + 0.5)); Rz = int(np.floor(search_mm / 4 / H + 0.5))
    q = 4
    bn4, bp4 = down_n(bnew, q), down_n(bprev, q)
    Tc = [(z0 // q, x0 // q, bn4[z0 // q:z0 // q + th // q, x0 // q:x0 // q + tw // q]) for z0, x0 in pos]
    Rzc, Rxc = -(-Rz // q), -(-Rx // q)
    Rc = scores(Tc, bp4, Rzc, Rxc)
    _, _, _, (cz, cx), _ = peak(Rc, Rzc, Rxc)
    cz, cx = int(np.clip(cz * q, -Rz, Rz)), int(np.clip(cx * q, -Rx, Rx))
    Tf = [(z0, x0, bnew[z0:z0 + th, x0:x0 + tw]) for z0, x0 in pos]
    Rf = scores(Tf, bprev, 4, 4, cz, cx)
    sz, sx, v, (iz, ix), _ = peak(Rf, 4, 4)
    return -(sx + cx) * H, -(sz + cz) * H, v, (cz + iz, cx + ix), True


def curvature(bnew, bprev, gz, gx, pos):
    """24.12c: R0 at the integer peak, kx = R0 - (R(gz, gx -+ LAG_K)) / 2 sum, kz the same axially (scores of the same templates)"""
    th, tw, _, _ = templates(*bnew.shape)
    Tf = [(z0, x0, bnew[z0:z0 + th, x0:x0 + tw]) for z0, x0 in pos]
    Rl = scores(Tf, bprev, 0, LAG_K, gz, gx)[0]
    Ra = scores(Tf, bprev, LAG_K, 0, gz, gx)[:, 0]
    R0 = float(Rl[LAG_K])
    kx = R0 - 0.5 * (float(Rl[0]) + float(Rl[2 * LAG_K]))
    kz = R0 - 0.5 * (float(Ra[0]) + float(Ra[2 * LAG_K]))
    return R0, kx, kz


def local_field(bnew, bprev, vmn, vmp, Lmean, Nz, gz, gx, bsr):
    nz, nx = bnew.shape
    r = BLK // 2
    cs_z = list(range(r, nz - r, BLK)); cs_x = list(range(r, nx - r, BLK))
    out = []
    P = r + bsr + max(abs(gz), abs(gx)) + 1
    Ap = np.pad(bprev, P); Vp = np.pad(vmp, P)
    L_ = BLK + 2 * bsr
    for kz in cs_z:
        for kx in cs_x:
            T = bnew[kz - r:kz + r + 1, kx - r:kx + r + 1]
            tt = float((T * T).sum())
            ins = bool(vmn[kz - r:kz + r + 1, kx - r:kx + r + 1].all())
            a0z, a0x = P + kz + gz - r - bsr, P + kx + gx - r - bsr
            ins = ins and bool(Vp[a0z:a0z + L_, a0x:a0x + L_].all())
            snr = Lmean[kz, kx] - Nz[kz] > 10.0
            w = 0.0; dx = dz = 0.0
            if ins and snr and tt > 1e-12:
                win = np.lib.stride_tricks.sliding_window_view(Ap[a0z:a0z + L_, a0x:a0x + L_], (BLK, BLK))
                num = np.einsum('abij,ij->ab', win, T); aa = np.einsum('abij,abij->ab', win, win)
                den = np.sqrt(tt * aa)
                R = np.where(den > 1e-12, num / np.where(den > 1e-12, den, 1.0), 0.0)
                sz, sx, v, _, inner = peak(R, bsr, bsr)
                if inner:
                    w = min(1.0, max(0.0, v)) ** 2
                    dx = -(sx + gx) * H; dz = -(sz + gz) * H
            out.append(((kz + 0.5) * H, (kx + 0.5) * H, dx, dz, w))
    return np.array(out, np.float64).reshape(-1, 5)


def ref_match2(A, N):
    """displacement (mm) of N relative to A on the 0.32 mm grid: rows 2..20 mm of N, +-4 mm lateral, +-1 mm axial, exhaustive"""
    nz, nx = N.shape
    X, Z = int(4 / H2), int(1 / H2)
    z0, z1 = max(int(2 / H2), Z), min(int(20 / H2), nz - Z)
    Tf = [(z0, X, N[z0:z1, X:nx - X])]
    R = scores(Tf, A, Z, X)
    sz, sx, v, _, _ = peak(R, Z, X)
    return -sx * H2, -sz * H2, v


def moved_b2h(slot, Kx, Kz, g, rx=0.0, rz=0.0, ramp=False):
    """b2h of a slot moved by the displacement model (Kx, Kz) + (rx, rz) on the 0.32 mm grid"""
    zn = (g.zc2 / g.Zn * 2 - 1)[:, None]; xn = (g.xc2 / g.Xn * 2 - 1)[None, :]
    Dx = model_eval(Kx, zn, xn) + rx; Dz = model_eval(Kz, zn, xn) + rz
    if ramp:
        rm = np.clip((g.z0 + g.zc2 - TOP0) / (TOP1 - TOP0), 0, 1)[:, None]
        Dx = Dx * rm; Dz = Dz * rm
    a = np.arange(g.nz2, dtype=np.float64)[:, None]; b = np.arange(g.nx2, dtype=np.float64)[None, :]
    return bil(slot['b2h'], a - Dz / H2, b - Dx / H2)


def estimate(s, p, g, st, mc, t):
    """same-angle estimate of the new slot s against the previous slot p of its angle; returns e (e['ok'] - accepted)"""
    dt = t - p['t']
    el = st['est_last'] if st['track'] else None
    pos = tpl_pos(g.nz, g.nx, s.get('cm'))
    if not pos:
        return dict(key=s['key'], corr=0.0, gdx=0.0, gdz=0.0, px=np.zeros(4), pz=np.zeros(4), dt=dt, s=0.0, nblk=0, tc=t - dt / 2,
                    ax=np.zeros(4), az=np.zeros(4), mode='none', rc=None, ok=False, latobs=False, kx=0.0, kz=0.0, ntpl=0)
    if el is not None:
        pdx, pdz = predict(el, t, p['t'], g)
        gdx, gdz, corr, (gz, gx), inner = global_track(s['b2'], p['b2'], pdx, pdz, pos)
        mode = 'track'; bsr = BSR_TRACK
        ok = corr >= mc['mc_min_corr_track'] and inner
    else:
        gdx, gdz, corr, (gz, gx), inner = global_full(s['b2'], p['b2'], mc['mc_search_mm'], pos)
        mode = 'full'; bsr = BSR_FULL
        ok = corr >= mc['mc_min_corr_full']
    R0, kx, kz = curvature(s['b2'], p['b2'], gz, gx, pos)
    latobs = kx >= KX_MIN * kz and kx >= KX_ABS
    lb = 'b1' if DIAG.get('local_b1') else 'b2'
    blk = local_field(s[lb], p[lb], s['vm'], p['vm'], s['Lm'], g.Nz, gz, gx, bsr)
    px_, pz_ = fit_model(blk, (gdx, gdz), g.Zn, g.Xn)
    if not latobs:
        # lateral not observable: the lateral model from the last observable accepted estimate, decaying to 0 over LAT_DECAY subframes
        lc = st.get('lat_conf')
        n_ = st.get('lat_n', 0) + 1
        f_ = max(0.0, 1.0 - n_ / LAT_DECAY)
        px_ = (np.asarray(lc, np.float64) * dt * f_) if lc is not None else np.zeros(4)
    if len(blk):
        zb = blk[:, 0] / g.Zn * 2 - 1; xb_ = blk[:, 1] / g.Xn * 2 - 1
        sp = float(np.median(np.hypot(model_eval(px_, zb, xb_), model_eval(pz_, zb, xb_))))
    else:
        sp = float(np.hypot(gdx, gdz))
    e = dict(key=s['key'], corr=float(corr), gdx=float(gdx), gdz=float(gdz), px=px_, pz=pz_, dt=dt, s=sp,
             nblk=int((blk[:, 4] > 0).sum()) if len(blk) else 0, tc=t - dt / 2, ax=np.zeros(4), az=np.zeros(4), mode=mode, rc=None,
             latobs=bool(latobs), kx=float(kx), kz=float(kz), ntpl=len(pos))
    if ok and mode == 'full':
        # confirmation: the newest other-angle subframe moved by the new velocity registers to the new subframe
        oth = [q for k, q in st['slots'].items() if k != s['key'] and q.get('img') and q['t'] < t]
        if oth:
            q = max(oth, key=lambda q_: q_['t'])
            age = t - q['t']
            A = moved_b2h(q, np.asarray(px_) / dt * age, np.asarray(pz_) / dt * age, g)
            _, _, rc = ref_match2(A, s['b2h'])
            e['rc'] = float(rc)
            ok = rc >= CONFIRM_RC
        else:
            ok = False
    elu = st['est_last']
    if ok and elu is not None and 0.012 <= e['tc'] - elu['tc'] <= 0.2:
        dtc = e['tc'] - elu['tc']
        e['ax'] = (np.asarray(px_) / dt - np.asarray(elu['px']) / elu['dt']) / dtc if latobs else np.zeros(4)
        e['az'] = (np.asarray(pz_) / dt - np.asarray(elu['pz']) / elu['dt']) / dtc
    e['ok'] = bool(ok)
    return e


# ------------------------------------------------------------------ motion gate on the motion grid (fallback)
class GridGate:
    def __init__(self, g, p, noise, sh):
        self.g = g; self.p = p; self.noise = noise
        self.bg = cm.BlockGrid(g.S, g.B, g.dz, g.step0, p['block_mm'])
        bz_row = np.zeros(g.S, np.int64); bx_col = np.zeros(g.B, np.int64)
        for k in range(self.bg.nbz): bz_row[self.bg.ez[k]:self.bg.ez[k + 1]] = k
        for q in range(self.bg.nbx): bx_col[self.bg.ex[q]:self.bg.ex[q + 1]] = q
        ra = np.clip(np.floor(g.zc / g.dz + 0.5).astype(np.int64), 0, g.S - 1)
        cb = np.clip(np.floor(g.xc / g.step0 + 0.5).astype(np.int64), 0, g.B - 1)
        self.cbz = bz_row[ra]; self.cbx = bx_col[cb]          # block of every motion cell
        self.IZ = np.broadcast_to(self.cbz[:, None], (g.nz, g.nx)).ravel(); self.IX = np.broadcast_to(self.cbx[None, :], (g.nz, g.nx)).ravel()
        self.chi = p['c_hi'] + sh; self.clo = p['c_lo'] + sh
        self.M = None

    def reset(self):
        self.M = None

    def update(self, s, prev, n_angles):
        bg = self.bg; nb = (bg.nbz, bg.nbx)
        if self.M is None: self.M = np.zeros(nb)
        v = (s['vm'] & prev['vm']).astype(np.float64)
        a = s['Lm']; b = prev['Lm']
        def bs(x):
            o = np.zeros(nb)
            np.add.at(o, (self.IZ, self.IX), (x * v).ravel())
            return o
        n = bs(np.ones_like(a)); sa, sb = bs(a), bs(b); saa, sbb, sab = bs(a * a), bs(b * b), bs(a * b); sp = bs(s['Pm'])
        nn = np.maximum(n, 1.0)
        va = saa - sa * sa / nn; vb = sbb - sb * sb / nn; cv = sab - sa * sb / nn
        den = va * vb
        c = np.where(den > 1e-12, cv / np.sqrt(np.maximum(den, 1e-300)), 1.0)
        nod = n < 4
        if self.noise is not None:
            N = np.interp(self.g.z0 + bg.cz * self.g.dz, *self.noise)
            lev = 10.0 * np.log10(np.maximum(sp / nn, 1e-30))
            nzf = (lev < (N[:, None] + self.p['snr_db'])) | nod
        else:
            nzf = nod
        c = np.where(nzf, 1.0, c)
        m = np.clip((self.chi - c) / (self.chi - self.clo), 0.0, 1.0)
        if self.p.get('fill', 0):
            m, _ = cm.fill_noise(m, nzf, bg, self.g.dz, self.g.step0, self.p['fill_mm'])
        ms = cm.smooth(m, bg.sig_z, bg.sig_x)
        a_ = np.exp(-1.0 / (self.p['release_cycles'] * n_angles))
        self.M = np.where(ms >= self.M, ms, ms + (self.M - ms) * a_)

    def pixel_map(self):
        bg = self.bg; S, B = self.g.S, self.g.B
        if self.M is None: return np.zeros((S, B))
        fz = bg.fz(np.arange(S, dtype=np.float64))[:, None]; fx = bg.fx(np.arange(B, dtype=np.float64))[None, :]
        return cm.bilin(self.M, np.broadcast_to(fz, (S, B)), np.broadcast_to(fx, (S, B)))


# ------------------------------------------------------------------ compensated output
def mc_output(slots, newest, t, e, g, mc, tune, sh, rule, gate_max, off_x, off_g, dr, floor, offsets, geom, level, lo, sg, diag=None):
    S, B, dz, z0 = g.S, g.B, g.dz, g.z0
    keys = [0] + sorted(k for k in slots if k != 0)
    sp = e['s']
    act = float(np.clip((sp - 0.1) / 0.3, 0, 1)); act0 = float(np.clip((sp - 0.05) / 0.1, 0, 1))
    Vx = np.asarray(e['px']) / e['dt']; Vz = np.asarray(e['pz']) / e['dt']
    Ax = np.asarray(e['ax']); Az = np.asarray(e['az']); tc = e['tc']
    step0 = g.step0
    zr = np.arange(S) * dz; Zabs = z0 + zr
    zn_n = (zr / g.Zn * 2 - 1)[:, None]
    jj = np.arange(B, dtype=np.float64); xr = jj * step0; xn_n = (xr / g.Xn * 2 - 1)[None, :]; Xj = (g.bx00 + xr)[None, :]
    ramp_n = np.clip((Zabs - TOP0) / (TOP1 - TOP0), 0, 1)[:, None]
    fade = np.clip((FADE1 - Zabs) / (FADE1 - FADE0), 0, 1)[:, None]
    lev = (10.0 ** ((level[0] + level[1] * Zabs) / 10.0))[:, None] if (geom == 'corrected' and level is not None) else None
    bN = slots[newest]['b2h']
    chi, clo = C_HI + sh, C_LO + sh
    I = np.arange(S, dtype=np.float64)[:, None]
    Ps, Cs, Vs, Ds, mzs, info, ages = [], [], [], [], [], [], []
    for k in keys:
        s = slots[k]
        age = t - s['t']
        qa = (age * (t - tc) - age * age / 2) * act0
        Kx = Vx * age * act0 + Ax * qa; Kz = Vz * age * act0 + Az * qa
        rx = rz = 0.0; rc = None
        if k != newest and mc['mc_refine'] and act > 0:
            A = moved_b2h(s, Kx, Kz, g)
            rx, rz, rc = ref_match2(A, bN)
            if rc >= REF_RC: rx *= act; rz *= act
            else: rx = rz = 0.0
            if not e.get('latobs', True): rx = 0.0      # 24.12c: lateral not observable - no lateral refinement
        mz = None
        if k != newest and act > 0:
            A = moved_b2h(s, Kx, Kz, g, rx, rz, ramp=True)
            c2 = corrblk(A, bN, int(4.0 / H2) | 1)
            mzr = np.clip((chi - c2) / (chi - clo), 0, 1)
            mz = cr.bilin_up(nblur(mzr, np.ones_like(mzr, bool), 2.0 / H2), g.lo2.fz, g.lo2.fx) * act
        Dx = (model_eval(Kx, zn_n, xn_n) + rx) * ramp_n; Dz = (model_eval(Kz, zn_n, xn_n) + rz) * ramp_n
        P = s['P'].astype(np.float64)
        if k == 0:
            ci = I - Dz / dz; cj = jj[None, :] - Dx / step0
            ok = (ci >= 0) & (ci <= S - 1) & (cj >= 0) & (cj <= B - 1)
            Ph = np.where(ok, bil(P, ci, cj), 0.0)
            E = ok.astype(np.float64)
            xq = cj * step0; Xw = (B - 1) * step0
            gL = np.clip(Dx / EDGE_GROW, 0, 1); gR = np.clip(-Dx / EDGE_GROW, 0, 1)
            eL = np.where(gL > 0, np.clip(xq / (RAMP_MC * np.where(gL > 0, gL, 1)), 0, 1), 1.0)
            eR = np.where(gR > 0, np.clip((Xw - xq) / (RAMP_MC * np.where(gR > 0, gR, 1)), 0, 1), 1.0)
            Emc = np.minimum(eL, eR)
            din = np.minimum(np.minimum(cj, (B - 1) - cj) * step0, np.minimum(ci, (S - 1) - ci) * dz)
        else:
            th, d, bxk0, stk = geo_of(s, offsets, geom)
            Zs = Zabs[:, None] - Dz
            if geom == 'corrected':
                ci = (Zs / np.cos(th) - z0) / dz; xo = Xj - Dx - Zs * np.tan(th) + d; cl = np.cos(th); crr = np.cos(th)
            else:
                ci = (Zs - z0) / dz; xo = Xj - Dx - Zs * np.sin(th); cl = 1.0 / np.sqrt(1.0 + np.sin(th) ** 2); crr = 1.0
            cj = (xo - bxk0) / stk
            ok = (ci >= 0) & (ci <= S - 1) & (cj >= 0) & (cj <= B - 1)
            Ph = np.where(ok, bil(P, ci, cj), 0.0)
            if lev is not None: Ph = Ph * lev
            Dl = np.minimum(cj, (B - 1) - cj) * abs(stk) * cl
            if rule == 'mean':
                E = ok.astype(np.float64)
            else:
                E = np.where(ok, np.clip(np.minimum(Dl, ((S - 1) - ci) * dz * crr) / cr.RAMP_MM, cr.W_MIN, 1.0), 0.0)
            Emc = np.clip(Dl / RAMP_MC, 0, 1)
            din = np.minimum(Dl, np.minimum(((S - 1) - ci) * dz * crr, ci * dz * crr))
        C = np.where(ok, (1 - act) * E + act * Emc, 0.0)
        Ps.append(Ph); Cs.append(C); Vs.append(ok); Ds.append(np.where(ok, np.clip(din / RAMP_HOLE, 0, 1), 0.0)); mzs.append(mz)
        ages.append(age)
        info.append(dict(key=k, age=age, rx=rx, rz=rz, rc=rc))
    jn = keys.index(newest)
    Ws = []
    for i, k in enumerate(keys):
        if i == jn or mzs[i] is None: Ws.append(Cs[i]); continue
        # 24.12c: the gate factor below 1e-6 is 0 (with the misregistration 1 against the newest it is 0 only in exact arithmetic;
        # +-1e-16 made the pyramid's "weight > 0" differ between C++ and Python)
        gf = 1 - mzs[i] * Cs[jn] * gate_max * fade
        Ws.append(Cs[i] * np.where(gf < GF_EPS, 0.0, gf))
    tot = sum(Ws)
    add = np.clip(EPS_HOLE - tot, 0, None) / EPS_HOLE
    Pf = slots[0]['P'].astype(np.float64)
    if not DIAG.get('old_hole'):
        for i in sorted(range(len(keys)), key=lambda i_: -ages[i_]):      # oldest first, the newest last
            Pf = Pf + Ds[i] * (Ps[i] - Pf)
    Ws.append(add); Ps.append(Pf); Vs.append(np.ones((S, B), bool))
    sw = np.maximum(sum(Ws), 1e-6)
    fillP = sum(w * p for w, p in zip(Ws, Ps)) / sw
    nclamp = 0
    if rule == 'mean':
        Lo = cr.lev20(fillP, floor)
    else:
        if lo[0] is None or lo[0].S != S or lo[0].B != B:
            lo[0] = cr.LoGrid(S, B, dz, step0)
        lg = lo[0]
        Wt = [lg.down(w) for w in Ws]
        fk = dict(speckle=tune['speckle'], edge=tune['edge'], sel=tune['sel'])
        if rule == 'pyramid_db':
            U = [cr.PIVOT + 256.0 / cr.U_DR * np.maximum(cr.lev20(p, floor) + off_x[:, None], cr.U_XMIN) for p in Ps]
            los = [lg.down_valid(u, v)[0] for u, v in zip(U, Vs)]
            F, fl_ = fuse(los, Wt, cr.PYR_MM, **fk)
            if not DIAG.get('no_clamp'): F, nclamp = clamp_f(F, los, Wt, BLACK_DB * 256.0 / cr.U_DR, act0)
            Lo = cr.lev20(fillP, floor) + lg.up(F - fl_) * (cr.U_DR / 256.0 * tune['detail'])
            if not DIAG.get('no_clamp') and CLAMP_NATIVE:
                Lo, nc2 = clamp_native(Lo, Ps, Ws, Vs, floor, BLACK_DB, off_x)
                nclamp += nc2
        else:
            G = [np.where(v, np.clip(np.floor(cr.PIVOT + 256.0 / dr * (cr.lev20(p, floor) + off_g[:, None]) + 0.5), 0, 255), 0.0) for p, v in zip(Ps, Vs)]
            base = sum(w * g_ for w, g_ in zip(Ws, G)) / sw
            los = []; vls = []
            for g_, v in zip(G, Vs):
                a, b = lg.down_valid(g_, v); los.append(a); vls.append(b)
            n3 = len(keys)
            los[:n3] = sg.apply(los[:n3], vls[:n3], keys, 0, cr.PYR_MM)
            F, fl_ = fuse(los, Wt, cr.PYR_MM, **fk)
            F, nclamp = clamp_f(F, los, Wt, BLACK_DB * 256.0 / dr, act0)
            gout = np.clip(base + lg.up(F - fl_) * tune['detail'], 0, 255)
            Lo = (gout - cr.PIVOT) * dr / 256.0 - off_g[:, None]
    out = dict(Lo=Lo.astype(np.float32), act=act, act0=act0, slots=info, hole=float((add > 0).mean()), nclamp=nclamp,
               m_mean=float(np.mean([float(np.mean(m)) for m in mzs if m is not None])) if any(m is not None for m in mzs) else 0.0)
    if diag is not None:
        diag.update(W=[w.astype(np.float32) for w in Ws], Ldb=[cr.lev20(p, floor).astype(np.float32) for p in Ps],
                    base=cr.lev20(fillP, floor).astype(np.float32), V=[v.copy() for v in Vs], keys=keys + ['fill'])
        if rule == 'pyramid_db': diag.update(det=(lg.up(F - fl_) * (cr.U_DR / 256.0 * tune['detail'])).astype(np.float32))
    return out


def clamp_native(Lo, Ps, Ws, Vs, floor, lim_db, off_x):
    """output level >= min over the 3 x 3 native pixels of the minimum over the layers with weight share >= CLAMP_NATIVE_WREL - lim_db"""
    big = 1e30
    ws = np.maximum(sum(Ws), 1e-6)
    mn = np.full(Lo.shape, big)
    for p, w, v in zip(Ps, Ws, Vs):
        use = v & (w >= CLAMP_NATIVE_WREL * ws)
        mn = np.minimum(mn, np.where(use, cr.lev20(p, floor), big))
    h, w_ = mn.shape
    pd = np.pad(mn, 1, mode='edge')
    m3 = np.full_like(mn, big)
    for dy in (0, 1, 2):
        for dx in (0, 1, 2):
            m3 = np.minimum(m3, pd[dy:dy + h, dx:dx + w_])
    lim = np.where(m3 < big * 0.5, m3 - lim_db, -big)
    nc = int((Lo < lim).sum())
    return np.maximum(Lo, lim), nc


def clamp_f(F, los, Wt, lim, k=1.0):
    """F >= min over 3 x 3 cells (edges clamped) of the minimum over the layers with weight > 0 of their lo images - lim;
    only with moved subframes: F + k (max(F, limit) - F), k = act0 (0 at rest: the pyramid as without compensation)"""
    big = 1e30
    mn = np.full(F.shape, big)
    ws = sum(Wt)
    for a, w in zip(los, Wt):
        mn = np.minimum(mn, np.where(w > CLAMP_WREL * ws + 1e-6, a.astype(np.float64), big))
    h, w_ = mn.shape
    p = np.pad(mn, 1, mode='edge')
    m3 = np.full_like(mn, big)
    for dy in (0, 1, 2):
        for dx in (0, 1, 2):
            m3 = np.minimum(m3, p[dy:dy + h, dx:dx + w_])
    lo_lim = np.where(m3 < big * 0.5, m3 - lim, -big)
    nc = int((F < lo_lim).sum()) if k > 0 else 0
    if k >= 1.0: return np.maximum(F, lo_lim), nc
    if k <= 0.0: return F, nc
    return F + k * (np.maximum(F, lo_lim) - F), nc


# ------------------------------------------------------------------ run
def run(frames, dz, offsets, rule='pyramid_db', gate_target='center', gate_max=1.0, off_x=None, off_g=None, dr=68.0,
        level=(0.417, 0.05657), floor=0.5, gate_p=None, noise=None, geom='corrected', gate=True, keep=None, cb=None,
        mc=None, tune=None, z0=0.0, diag=None):
    """as compound_rules.run; mc: DEFAULTS keys; tune: TUNE_DEFAULTS keys. Outputs carry 'mc' (True: compensated, 'blend': the
    fallback ramp, False: rules), 'beta', 'est' (estimate of this subframe or None), 'est_used'."""
    mc = dict(DEFAULTS, **(mc or {})); tune = dict(TUNE_DEFAULTS, **(tune or {}))
    sh = (tune['sens'] - 50.0) / 50.0 * 0.2
    gp = dict(cm.DEFAULTS, **(gate_p or {}))
    tk = dict(speckle=tune['speckle'], edge=tune['edge'], sel=tune['sel'], detail=tune['detail'])
    if not mc['motion_comp']:
        gp2 = dict(gp); gp2['c_hi'] += sh; gp2['c_lo'] += sh
        return cr.run(frames, dz, offsets, rule, gate_target, gate_max, off_x=off_x, off_g=off_g, dr=dr, level=level, floor=floor,
                      gate_p=gp2, noise=noise, geom=geom, gate=gate, keep=keep, cb=cb, z0=z0, **tk)
    fkw = dict(speckle=tune['speckle'], edge=tune['edge'], sel=tune['sel'])
    slots = {}; setk = None; res = []
    st = dict(track=False, est_last=None, est_good=None, nb=NB, slots=slots, run=0, run_last=None, lat_conf=None, lat_n=0)
    g = None
    lo = [None]; sg = SdkGate()
    con = ctc.Contact(dict(contact_on_db=mc['contact_on_db'], contact_off_db=mc['contact_off_db'], contact_min_lines=mc['contact_min_lines']))
    st['contact'] = con
    for idx, (P, bx, th, t) in enumerate(frames):
        key = int(np.floor(np.degrees(th) * 10 + 0.5)) if th >= 0 else -int(np.floor(-np.degrees(th) * 10 + 0.5))
        if setk is None and key in slots:
            setk = sorted(slots.keys())
        prev = slots.get(key)
        s = dict(P=P, bx=np.asarray(bx, np.float64), th=th, t=t, key=key)
        cst = con.update(key, P, z0, dz, noise)          # 24.12c contact of this subframe (every subframe)
        s['cl'] = cst['lines'].copy()
        slots[key] = s
        e = None
        if setk is not None and 0 in slots and len(slots) >= len(setk):
            if g is None:
                S, B = P.shape
                g = Grid(S, B, dz, slots[0]['bx'], z0, noise)
            for q in slots.values():
                if not q.get('img'): prep(q, g, offsets, geom, level)
            contact_ok = con.ok()
            if contact_ok and prev is not None and prev.get('img') and t > prev['t']:
                e = estimate(s, prev, g, st, mc, t)
            ok = e is not None and e['ok']
            # entry: run of consecutive accepted estimates with a consistent velocity
            if ok:
                v = np.array([e['px'][0], e['pz'][0]]) / e['dt']
                rl = st['run_last']
                if rl is not None and st['run'] > 0 and float(np.hypot(*(v - rl))) <= JUMP_MMS:
                    st['run'] += 1
                else:
                    st['run'] = 1
                st['run_last'] = v
                e['jump'] = None if rl is None else float(np.hypot(*(v - rl)))
            else:
                st['run'] = 0; st['run_last'] = None
            # lateral velocity of the last observable accepted estimate; subframes since it
            if ok and e['latobs']:
                st['lat_conf'] = np.asarray(e['px'], np.float64) / e['dt']; st['lat_n'] = 0
            else:
                st['lat_n'] = st['lat_n'] + 1
            engaged = ok and st['run'] >= mc['mc_enter_count']
            st['nb'] = max(0, st['nb'] - 1) if engaged else min(NB, st['nb'] + 1)
            st['engaged'] = engaged
            st['track'] = ok
            if ok:
                st['est_last'] = e
                if engaged: st['est_good'] = e
            else:
                st['est_last'] = None
        if setk is None or len(slots) < len(setk) or 0 not in slots or g is None:
            res.append(None); continue
        nb = st['nb']; beta = nb / NB
        out = dict(idx=idx, key=key, t=t, est=e, beta=beta, est_used=st['est_good'] if nb < NB else None,
                   contact=dict(n=cst['n'], med=cst['med']), run=st['run'])
        if DIAG.get('no_output'):
            out['mc'] = True if nb == 0 else (False if nb == NB else 'blend')
            if cb: cb(out)
            res.append(out); continue
        Lr = Lm_ = None
        if nb > 0:
            # Steady: the rule without any motion gate
            sl4 = {k: (q['P'], q['bx'], q['th'], q['t']) for k, q in slots.items()}
            Lr = cr.rules_output(sl4, dz, offsets, rule, gate_target, np.zeros((g.S, g.B)), False, 0.0, off_x, off_g, dr,
                                 level, floor, geom, lo, sg, fkw, tune['detail'], z0)
            out['m_gate'] = 0.0
        if nb < NB:
            d_ = {} if diag is not None else None
            o = mc_output(slots, key, t, st['est_good'], g, mc, tune, sh, rule, gate_max, off_x, off_g, dr, floor, offsets, geom, level, lo, sg, d_)
            Lm_ = o.pop('Lo'); out.update(o)
            if diag is not None: diag[idx] = d_
        if nb == 0: Lo = Lm_; out['mc'] = True
        elif nb == NB: Lo = Lr; out['mc'] = False
        else: Lo = ((1 - beta) * Lm_.astype(np.float64) + beta * Lr.astype(np.float64)).astype(np.float32); out['mc'] = 'blend'
        if keep is None or idx in keep:
            out.update(Lo=Lo, P0=slots[0]['P'])
        if cb: cb(out)
        res.append(out)
    return res, st


# ------------------------------------------------------------------ records
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
REC = {'leeds': (r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin', 0.036),
       'vivo': (r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin', 0.036),
       'neck': (r'C:\rx\recordings\HILB1\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin', 0.0222)}


def load_rec(name_or_path, dt=None):
    """frames (P, bx, th, t), z0 (start depth, mm) of a record (point 3 -> pc_hilbert.to_iq shift 3)"""
    from rf5 import read_rf5
    import pc_hilbert as ph
    path, dt0 = REC.get(name_or_path, (name_or_path, 0.036))
    dt = dt0 if dt is None else dt
    out = []; z0 = 0.0
    for k, (h, I, Qr) in enumerate(read_rf5(path)):
        if h['src'] == 3:
            I, Qr = ph.to_iq(I, 3)
        Pw = I.astype(np.float32) ** 2 + Qr.astype(np.float32) ** 2
        out.append((Pw, h['beam_x_um'] / 100.0, float(h['angle'][0]), dt * k))
        z0 = float(h['start_depth'])
    return out, z0
