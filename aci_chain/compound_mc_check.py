# Checks of the motion compensated compound (TASK_artus_studio_compound_panel.md, section 4) with the Python reference compound_mc.py,
# test vectors for C++ (tools\compound_test, section 4) and frames for the video.
# py compound_mc_check.py [out dir]   (default C:\rx\results\compound_panel)
#  1) motion_comp = 0: L_out == test_vectors_compound_rules (sha256) for all 5 configurations, both records;
#     Leeds (rest): motion_comp = 1 vs 0 (pyramid_db + center), |dL| <= 0.1 dB in 99 % of the points (gray 1..254);
#  2) synthetic: the Leeds subframes moved laterally at 20, 50, 80 mm/s (FFT shift of I + jQ along the beams) and a ramp 0 -> 80 mm/s
#     in 0.3 s: error of the found shift (model at the frame centre vs the true one) <= 0.1 mm; -12 dB width of the wires <= rest + 0.1 mm;
#     ramp: lag <= 0.3 mm;
#  3) in vivo (metrics of recordings\COMP1\analysis_20261221_three_rules: lag.py, zones.py, sway.py, an2.py, numpy port):
#     lag mean <= 0.1, max <= 0.3 mm; zones 2..10 and 10..25 mm >= 0.88, edges >= 0.85; lower-half sway sd <= 0.2 mm; black points 0 (black spots: Tracking smoothed sigma 0.16 mm < 2 gray where the
#     0 deg image smoothed >= 10, plus points without data; single speckle-minimum pixels are reported for information);
#     detail share of 0 deg (Tracking) >= 0.80.
import numpy as np, os, sys, json, hashlib, time
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr
import compound_mc as mc

REC = {'leeds': r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin',
       'vivo': r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin'}
OLD_VEC = r'C:\rx\aci_chain\test_vectors_compound_rules'
VEC_DIR = r'C:\rx\aci_chain\test_vectors_compound_mc'
VEC_IDX = (5, 8, 11, 19)
GAIN, DR = 52.0, 68.0
PX, Q = 0.04, 4
FIRST = 5
out = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\compound_panel'
quick = '--quick' in sys.argv
os.makedirs(out, exist_ok=True); os.makedirs(VEC_DIR, exist_ok=True)
rep = open(os.path.join(out, 'compound_mc_check.txt'), 'w', encoding='utf-8')


def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()


noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
fails = 0
J = {}


def check(ok, text):
    global fails
    fails += not ok
    P('   %s: %s' % (text, 'OK' if ok else 'FAILED'))
    return ok


def runc(fr, off, rule, tgt, gmax, mcon, keep=None, tune=None):
    return mc.run(fr, cm.DZ, cm.OFFSETS, rule, tgt, gmax, off_x=off[0], off_g=off[1], dr=DR, noise=noise,
                  keep=set(range(len(fr))) if keep is None else keep, mc=dict(motion_comp=mcon), tune=tune)[0]


# ------------------------------------------------------------------ gray on the 0.04 mm grid, metrics (port of the prototype scripts)
def grid_of(fr):
    S, B = fr[0][0].shape
    bx0 = fr[0][1]; step = (bx0[-1] - bx0[0]) / (B - 1)
    zg = np.arange(0, int(S * cm.DZ / PX) // 4 * 4) * PX
    xg = bx0.min() + np.arange(int((bx0.max() - bx0.min()) / PX) // 4 * 4) * PX
    return zg, xg, zg / cm.DZ, (xg - bx0[0]) / step


def to_gray(L, ci, cj, off_x):
    Lg = nd.map_coordinates(L.astype(np.float64), np.meshgrid(ci, cj, indexing='ij'), order=1, mode='nearest')
    ox = np.interp(ci, np.arange(len(off_x)), off_x)[:, None]
    return np.clip(np.floor(68.5 + 256.0 / DR * (Lg + ox + GAIN - 46.0) + 0.5), 0, 255).astype(np.uint8)


def valid_on(v, ci, cj):
    return nd.map_coordinates(v.astype(np.float64), np.meshgrid(ci, cj, indexing='ij'), order=1, mode='constant', cval=0) > 0.99


def g2(g):
    return mc.down_n(g.astype(np.float64), Q)


def gb(z, s):
    return nd.gaussian_filter(z, s, mode='mirror', truncate=4.0)


def bandp(z):
    return gb(z, 2) - gb(z, 14)


def ccoeff(a, t):
    """TM_CCOEFF_NORMED of template t over image a (valid positions)"""
    th, tw = t.shape
    tz = t - t.mean(); tt = np.sqrt((tz * tz).sum())
    win = np.lib.stride_tricks.sliding_window_view(a, (th, tw))
    n = th * tw
    s1 = win.sum(axis=(2, 3)); s2 = np.einsum('abij,abij->ab', win, win)
    num = np.einsum('abij,ij->ab', win, tz)
    den = np.sqrt(np.maximum(s2 - s1 * s1 / n, 1e-12)) * tt
    return num / den


def pkz(A, B, za, zb, sx=3., sz=.8):
    """lateral / axial shift (mm) of B relative to A, structures only (band), depth za..zb (lagf.pkz)"""
    c = PX * Q; a, b = bandp(A), bandp(B); w2 = b.shape[1]
    X, Z = int(sx / c), int(sz / c); i0, i1 = max(int(za / c), Z), min(int(zb / c), b.shape[0] - Z)
    R = ccoeff(a[i0 - Z:i1 + Z], b[i0:i1, X:w2 - X])
    j = np.unravel_index(R.argmax(), R.shape); f = lambda l, m, r: 0 if l - 2 * m + r == 0 else .5 * (l - r) / (l - 2 * m + r)
    dx = f(R[j[0], j[1] - 1], R[j], R[j[0], j[1] + 1]) if 0 < j[1] < R.shape[1] - 1 else 0
    dz = f(R[j[0] - 1, j[1]], R[j], R[j[0] + 1, j[1]]) if 0 < j[0] < R.shape[0] - 1 else 0
    return (X - j[1] - dx) * c, (Z - j[0] - dz) * c, R.max()


def lag_of(g, ref):
    return pkz(g2(g), g2(ref), 2, 25, 4., 1.)[0]


def wid(g, zg, xg, z, x, axl='l'):
    iz = int(round((z - zg[0]) / PX)); ix = int(round((x - xg[0]) / PX))
    w = g[iz - 10:iz + 11, ix - 10:ix + 11].astype(np.float64); a, b = np.unravel_index(w.argmax(), w.shape); i = iz + a - 10; j = ix + b - 10
    p = g[i - 1:i + 2, j - 40:j + 41].mean(0) if axl == 'l' else g[i - 30:i + 31, j - 1:j + 2].mean(1)
    L = p.astype(np.float64) * DR / 256; t = np.linspace(0, len(L) - 1, len(L) * 20); qq = CubicSpline(np.arange(len(L)), L)(t); c = qq.argmax(); l = c; rr = c
    while l > 0 and qq[l] > qq[c] - 12: l -= 1
    while rr < len(qq) - 1 and qq[rr] > qq[c] - 12: rr += 1
    return (rr - l) / 20 * PX


def newest_gray(r, fr, slotsW, ci, cj, off_x):
    """gray of the newest subframe on the 0 deg grid (warped as the compound) and its coverage"""
    W, v = slotsW
    return to_gray(cr.lev20(W, 0.5), ci, cj, off_x), valid_on(v, ci, cj)


def warped(fr, idx):
    """warp of subframe idx onto the grid of the latest 0 deg subframe before it (level corrected)"""
    P_, bx, th, _ = fr[idx]
    j0 = max(i for i in range(idx + 1) if abs(fr[i][2]) < 1e-6)
    xg = fr[j0][1]; S, B = P_.shape; zg = np.arange(S) * cm.DZ
    if abs(th) < 1e-6: return P_.astype(np.float64), np.ones((S, B), bool)
    d = cm.OFFSETS.get(round(np.degrees(th), 1), 0.0)
    W, v = mc.warp(P_, bx, th, cm.DZ, xg, zg, d, 'corrected')
    return W.astype(np.float64) * (10.0 ** ((0.417 + 0.05657 * zg) / 10.0))[:, None], v


def seq_gray(fr, res, off_x, first=FIRST):
    zg, xg, ci, cj = grid_of(fr)
    o = []
    for i in range(first, len(fr)):
        r = res[i]
        if r is None or 'Lo' not in r: continue
        o.append(dict(k=i, key=r['key'], g=to_gray(r['Lo'], ci, cj, off_x), Lo=r['Lo']))
    return o, zg, xg, ci, cj


# ------------------------------------------------------------------ 1) bit for bit with motion_comp = 0, Leeds rest
P('compound motion compensation - Python reference checks (compound_mc.py)')
P('Gain %g, DR %g, TGC 0; subframes 36 ms apart (time stamps as in compound_motion.load_rf5)' % (GAIN, DR))
old = json.load(open(os.path.join(OLD_VEC, 'vectors.json')))
CONF = {c: v for c, v in old['configs'].items()}
data = {}
vec = {'gain': GAIN, 'dr': DR, 'indices': list(VEC_IDX), 'calib': cr.CALIB_FILE, 'target': cr.TARGET_FILE, 'noise': cm.NOISE_FILE,
       'mc': mc.DEFAULTS, 'tune': mc.TUNE_DEFAULTS, 'records': {}}
for name, path in REC.items():
    fr = cm.load_rf5(path)
    S, B = fr[0][0].shape
    off = cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, GAIN)
    data[name] = (fr, off)
    P('\n== %s: %s, %d subframes, %d x %d' % (name, os.path.basename(path), len(fr), S, B))
    if not quick:
        allok = True
        for tag, c in CONF.items():
            res = runc(fr, off, c['rule'], c['gate_target'], c['gate_max'], 0, keep=set(VEC_IDX))
            same = all(hashlib.sha256(res[i]['Lo'].tobytes()).hexdigest() == old['records'][name]['outputs']['%s_%02d' % (tag, i)] for i in VEC_IDX)
            allok &= same
            P('   motion_comp = 0, %-11s: outputs %s sha256 == test_vectors_compound_rules: %s' % (tag, VEC_IDX, same))
        check(allok, '1) motion_comp = 0 bit for bit (5 configurations, %s)' % name)
t0 = time.time()
fr, off = data['leeds']
L_off = runc(fr, off, 'pyramid_db', 'center', 1.0, 0)
L_on = runc(fr, off, 'pyramid_db', 'center', 1.0, 1)
P('   Leeds runs %.0f s' % (time.time() - t0))
d_all = []; n_mc = 0
for i in range(FIRST, len(fr)):
    a, b = L_off[i]['Lo'], L_on[i]['Lo']
    g = to_gray(a, np.arange(a.shape[0]), np.arange(a.shape[1]), off[0])
    m = (g >= 1) & (g <= 254)
    d_all.append(np.abs(a - b)[m]); n_mc += bool(L_on[i].get('mc'))
    e = L_on[i].get('est')
    if e: P('   leeds %2d key %+4d corr %.2f shift %.3f mm/cycle (dx %+.3f dz %+.3f) act %.2f mc %s' % (i, L_on[i]['key'], e['corr'], e['s'], e['px'][0], e['pz'][0], L_on[i].get('act', 0), L_on[i].get('mc')))
d = np.concatenate(d_all)
p99 = float(np.percentile(d, 99)); share = float((d <= 0.1).mean())
J['leeds_rest'] = dict(p99_db=p99, share_le_01=share, max_db=float(d.max()), outputs_mc=n_mc)
P('   Leeds at rest, motion_comp 1 vs 0 (pyramid_db + center), gray 1..254: |dL| p99 %.4f dB, share <= 0.1 dB %.4f, max %.3f dB, compensated outputs %d of %d'
  % (p99, share, d.max(), n_mc, len(fr) - FIRST))
check(share >= 0.99, '1) Leeds: motion_comp = 1 vs 0 <= 0.1 dB in >= 99 % of the points')

# ------------------------------------------------------------------ wires of the rest record
o_rest, zg, xg, ci, cj = seq_gray(fr, L_on, off[0])
g0m = np.mean([q['g'] for q in o_rest], 0)
im = nd.gaussian_filter(g0m.astype(np.float32), 1.1, mode='mirror')
ix = lambda x: int(round((x - xg[0]) / PX)); iz = lambda z: int(round((z - zg[0]) / PX))
wires = []
for zw in (9.4, 14.3, 19.1, 24., 29., 33.9, 38.8, 43.7):
    a = im[iz(zw - 1):iz(zw + 1), ix(-4):ix(4)]; i, j = np.unravel_index(a.argmax(), a.shape); wires.append((float(zg[iz(zw - 1) + i]), float(xg[ix(-4) + j])))
W_rest = {z: np.mean([wid(q['g'], zg, xg, z, x) for q in o_rest]) for z, x in wires}
P('   wires (z, x):', [(round(a, 1), round(b, 2)) for a, b in wires])
P('   rest widths -12 dB lateral (mean over outputs, pyramid_db + center, motion_comp 1):', {round(z, 1): round(float(w), 3) for z, w in W_rest.items()})

# ------------------------------------------------------------------ 2) synthetic motion of the Leeds record
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
from rf5 import read_rf5
raw = read_rf5(REC['leeds'])


def moved(xpos):
    """frames with the lateral position xpos[k] (mm) of the scene: FFT shift of I + jQ along the beams (zero padded)"""
    frs = []
    for k, (h, I, Qr) in enumerate(raw[:len(xpos)]):
        Z = I.astype(np.float64) + 1j * Qr.astype(np.float64)
        bx = h['beam_x_um'] / 100.0; step = (bx[-1] - bx[0]) / (len(bx) - 1)
        pad = 128; Zp = np.pad(Z, ((0, 0), (pad, pad)))
        f = np.fft.fftfreq(Zp.shape[1])
        Zs = np.fft.ifft(np.fft.fft(Zp, axis=1) * np.exp(-2j * np.pi * f * (xpos[k] / step))[None, :], axis=1)[:, pad:-pad]
        frs.append(((np.abs(Zs) ** 2).astype(np.float32), bx, float(h['angle'][0]), 0.036 * k))
    return frs


syn = []
for v in (20.0, 50.0, 80.0):
    n = min(20, int(24.0 / (v * 0.036)) + 1)
    T = (n - 1) * 0.036
    syn.append(('const %g mm/s' % v, [v * (0.036 * k - T / 2) for k in range(n)], (lambda vv: (lambda t: vv))(v)))
nr = 12
xr = []
for k in range(nr):
    t = 0.036 * k
    xr.append(80.0 * t * t / (2 * 0.3) if t < 0.3 else 80.0 * (t - 0.15))
xr = [x - 10.0 for x in xr]
syn.append(('ramp 0 -> 80 mm/s in 0.3 s', xr, lambda t: 80.0 * min(t / 0.3, 1.0)))
J['synthetic'] = {}
for title, xpos, vf in syn:
    frs = moved(xpos)
    t0 = time.time()
    res = runc(frs, off, 'pyramid_db', 'center', 1.0, 1)
    errs = []; lags = []; wds = {z: [] for z, _ in wires}
    for i in range(3, len(frs)):
        r = res[i]
        if r is None: continue
        e = r.get('est')
        if e is not None and i >= 3:
            true = xpos[i] - xpos[i - 3]
            errs.append((e['px'][0] - true, e['pz'][0], e['corr'], r.get('mc')))
        if 'Lo' in r and r.get('mc'):
            gz, gxx, cii, cjj = grid_of(frs)
            g = to_gray(r['Lo'], cii, cjj, off[0])
            Wn, vn = warped(frs, i)
            ref = to_gray(cr.lev20(Wn, 0.5), cii, cjj, off[0]) * valid_on(vn, cii, cjj)
            lags.append(lag_of(g, ref))
            for z, x in wires:
                xx = x + xpos[i] - xpos[0] * 0 - 0.0
                xw = x + (xpos[i])
                if xg[0] + 3 < xw < xg[-1] - 3: wds[z].append(wid(g, zg, xg, z, xw))
    ex = max(abs(a) for a, _, _, _ in errs) if errs else 9; ez = max(abs(b) for _, b, _, _ in errs) if errs else 9
    nmc = sum(1 for *_, m_ in errs if m_)
    dw = {z: (float(np.mean(w)) - W_rest[z]) for z, w in wds.items() if w}
    lm, lx = (float(np.mean(np.abs(lags))), float(np.max(np.abs(lags)))) if lags else (9, 9)
    J['synthetic'][title] = dict(err_dx_max=ex, err_dz_max=ez, errs=[(float(a), float(b), float(c)) for a, b, c, _ in errs], width_excess=dw, lag_mean=lm, lag_max=lx, compensated=nmc)
    P('\n   2) %s: %d subframes, %.0f s; estimates %d (compensated outputs %d); shift error max |dx| %.3f mm, |dz| %.3f mm; lag mean %.3f max %.3f mm'
      % (title, len(frs), time.time() - t0, len(errs), nmc, ex, ez, lm, lx))
    P('      errors dx (mm):', ' '.join('%+.3f' % a for a, *_ in errs))
    P('      width excess over rest -12 dB lateral (mm):', {round(z, 1): round(w, 3) for z, w in dw.items()})
    check(ex <= 0.1 and ez <= 0.1, '2) %s: shift error <= 0.1 mm' % title)
    if dw and not title.startswith('ramp'): check(max(dw.values()) <= 0.1, '2) %s: wire width <= rest + 0.1 mm' % title)
    elif dw: P('   2) %s: wire width excess max %.3f mm (for information: the task sets only the lag for the ramp)' % (title, max(dw.values())))
    if title.startswith('ramp'): check(lx <= 0.3, '2) ramp: lag <= 0.3 mm (max)')

# ------------------------------------------------------------------ 3) in vivo
fr, off = data['vivo']
S, B = fr[0][0].shape
t0 = time.time()
V = {'sdk': runc(fr, off, 'sdk_pyramid', 'center', 1.0, 0), 'sharp': runc(fr, off, 'pyramid_db', 'center', 1.0, 0),
     'smooth': runc(fr, off, 'pyramid_db', 'center', 0.6, 0), 'tracking': runc(fr, off, 'pyramid_db', 'center', 1.0, 1),
     'mean_newest': runc(fr, off, 'mean', 'newest', 1.0, 0)}
P('\n3) in vivo runs %.0f s' % (time.time() - t0))
zg, xg, ci, cj = grid_of(fr)
names = list(V.keys())
seq = []
for i in range(FIRST, len(fr)):
    q = {'k': i, 'key': V['sharp'][i]['key']}
    for n in names: q[n] = to_gray(V[n][i]['Lo'], ci, cj, off[0])
    q['0'] = to_gray(cr.lev20(V['sharp'][i]['P0'].astype(np.float64), 0.5), ci, cj, off[0])
    Wn, vn = warped(fr, i)
    q['ref'] = to_gray(cr.lev20(Wn, 0.5), ci, cj, off[0]) * valid_on(vn, ci, cj); q['refv'] = valid_on(vn, ci, cj)
    # black points inside the field: black spots (Tracking smoothed with sigma 0.16 mm < 2 gray where the 0 deg image smoothed >= 10)
    # + points without data (L at the floor, P = 0); for information - single black pixels (speckle minima): gray 0 where 0 deg >= 10
    sm_ = lambda g: gb(g.astype(np.float64), 4)
    s0 = sm_(q['0']) >= 10
    q['black'] = int(((sm_(q['tracking']) < 2) & s0).sum()) + int((V['tracking'][i]['Lo'] <= 20 * np.log10(0.5) + 1e-3).sum())
    q['black_px'] = {n: int(((q[n] == 0) & (q['0'] >= 10)).sum()) for n in ('sharp', 'tracking')}
    q['black_spots_sharp'] = int(((sm_(q['sharp']) < 2) & s0).sum())
    seq.append(q)
c = PX * Q
xr_ = (xg - xg.mean())[::Q][:g2(seq[0]['0']).shape[1]]; zr_ = zg[::Q][:g2(seq[0]['0']).shape[0]]
ZONES = {'top 0-2': (0, 2, -13, 13), '2-10': (2, 10, -13, 13), 'mid 10-25': (10, 25, -13, 13), 'low 25-35': (25, 35, -13, 13),
         'bottom 35-48': (35, 48, -13, 13), 'left edge 5mm': (2, 25, -19.2, -14.2), 'right edge 5mm': (2, 25, 14.2, 19.2)}
ixs = lambda x: int(round((x - xg[0]) / PX)); izs = lambda z: int(round((z - zg[0]) / PX))
sl = (slice(izs(2), izs(35)), slice(ixs(-13), ixs(13)))
hp = lambda g: gb(g.astype(np.float64), 1.5) - gb(g.astype(np.float64), 12)
MET = {}
for n in names:
    lg = [lag_of(q[n], q['ref']) for q in seq]
    zc = {}
    for zn, (a, b_, l, r_) in ZONES.items():
        s_ = (slice(np.searchsorted(zr_, a), np.searchsorted(zr_, b_)), slice(np.searchsorted(xr_, l), np.searchsorted(xr_, r_)))
        cc = []
        for q in seq:
            ok = g2(q['refv'].astype(np.float64))[s_] > .99
            A_, B_ = bandp(g2(q[n]))[s_][ok], bandp(g2(q['ref']))[s_][ok]
            if ok.sum() > 200: cc.append(np.corrcoef(A_, B_)[0, 1])
        zc[zn] = (float(np.mean(cc)), float(np.min(cc))) if cc else (float('nan'), float('nan'))
    sw = []
    for i in range(len(seq) - 1):
        a, b = g2(seq[i][n]), g2(seq[i + 1][n])
        sw.append(pkz(a, b, 24, 44, 5.)[0] - pkz(a, b, 3, 18, 5.)[0])
    det = float(np.mean([hp(q[n])[sl].std() / hp(q['0'])[sl].std() for q in seq]))
    ch = float(np.mean([np.sqrt(np.mean((seq[i + 1][n][sl].astype(float) - seq[i][n][sl]) ** 2)) for i in range(len(seq) - 1)]))
    MET[n] = dict(lag_mean=float(np.mean(np.abs(lg))), lag_max=float(np.max(np.abs(lg))), zones=zc, sway_sd=float(np.std(sw)), sway_max=float(np.max(np.abs(sw))),
                  detail=det, change=ch, black=int(sum(q['black'] for q in seq)) if n == 'tracking' else None)
    P('  %-11s lag mean %.3f max %.3f mm | sway sd %.2f max %.2f mm | detail %.2f | change %.1f | zones %s' % (
        n, MET[n]['lag_mean'], MET[n]['lag_max'], MET[n]['sway_sd'], MET[n]['sway_max'], det, ch,
        ' '.join('%s %.2f/%.2f' % (k, *v) for k, v in zc.items())))
J['vivo'] = MET
T_ = MET['tracking']
P('  Tracking: compensated outputs %d of %d, black points (spots + no data) %d (Sharp spots %d); for information single black pixels (speckle minima, gray 0 where 0 deg >= 10): Tracking %d, Sharp %d'
  % (sum(1 for i in range(FIRST, len(fr)) if V['tracking'][i].get('mc')), len(fr) - FIRST, T_['black'], sum(q['black_spots_sharp'] for q in seq),
     sum(q['black_px']['tracking'] for q in seq), sum(q['black_px']['sharp'] for q in seq)))
J['vivo_black'] = dict(spots_tracking=T_['black'], spots_sharp=sum(q['black_spots_sharp'] for q in seq),
                       px_tracking=sum(q['black_px']['tracking'] for q in seq), px_sharp=sum(q['black_px']['sharp'] for q in seq))
check(T_['lag_mean'] <= 0.1 and T_['lag_max'] <= 0.3, '3) in vivo lag mean <= 0.1, max <= 0.3 mm (%.3f / %.3f)' % (T_['lag_mean'], T_['lag_max']))
check(T_['zones']['2-10'][0] >= 0.88 and T_['zones']['mid 10-25'][0] >= 0.88, '3) zones 2..25 mm >= 0.88 (%.2f, %.2f)' % (T_['zones']['2-10'][0], T_['zones']['mid 10-25'][0]))
check(T_['zones']['left edge 5mm'][0] >= 0.85 and T_['zones']['right edge 5mm'][0] >= 0.85, '3) edges >= 0.85 (%.2f, %.2f)' % (T_['zones']['left edge 5mm'][0], T_['zones']['right edge 5mm'][0]))
check(T_['sway_sd'] <= 0.2, '3) lower-half sway sd <= 0.2 mm (%.2f)' % T_['sway_sd'])
check(T_['black'] == 0, '3) black points inside the field: %d' % T_['black'])
check(T_['detail'] >= 0.80, '3) detail share of 0 deg (Tracking) >= 0.80 (%.2f)' % T_['detail'])
for q in seq:
    P('   vivo %2d key %+4d mc %s est %s m %.3f act %s' % (q['k'], q['key'], V['tracking'][q['k']].get('mc'),
      'corr %.2f s %.2f' % (V['tracking'][q['k']]['est']['corr'], V['tracking'][q['k']]['est']['s']) if V['tracking'][q['k']].get('est') else '-',
      V['tracking'][q['k']].get('m_mean', 0), '%.2f' % V['tracking'][q['k']]['act'] if 'act' in V['tracking'][q['k']] else '-'))
# frames for the video: SDK | Sharp | Smooth | Tracking
fd = os.path.join(out, 'frames_vivo'); os.makedirs(fd, exist_ok=True)
for q in seq: np.save(os.path.join(fd, '%02d.npy' % q['k']), np.stack([q[n] for n in ('sdk', 'sharp', 'smooth', 'tracking')]))
# test vectors for C++: Tracking (pyramid_db, center, 1.0, motion_comp 1) on both records, + mean and sdk with motion_comp 1 on vivo
vr = {}
for name in ('vivo', 'leeds'):
    fr_, off_ = data[name]
    off_[0].tofile(os.path.join(VEC_DIR, 'offx_%s.f64' % name)); off_[1].tofile(os.path.join(VEC_DIR, 'offg_%s.f64' % name))
    cfgs = [('tracking', 'pyramid_db', 'center', 1.0)] + ([('mean_mc', 'mean', 'center', 1.0), ('sdk_mc', 'sdk_pyramid', 'center', 1.0)] if name == 'vivo' else [])
    vr[name] = {'file': REC[name], 'outputs': {}, 'mc': {}}
    for tag, rule, tgt, gmax in cfgs:
        res = V['tracking'] if (name == 'vivo' and tag == 'tracking') else (L_on if (name == 'leeds' and tag == 'tracking') else runc(fr_, off_, rule, tgt, gmax, 1, keep=set(VEC_IDX)))
        for i in VEC_IDX:
            res[i]['Lo'].astype(np.float32).tofile(os.path.join(VEC_DIR, 'Lout_%s_%s_%02d.f32' % (tag, name, i)))
            vr[name]['outputs']['%s_%02d' % (tag, i)] = hashlib.sha256(res[i]['Lo'].astype(np.float32).tobytes()).hexdigest()
            e = res[i].get('est')
            vr[name]['mc']['%s_%02d' % (tag, i)] = dict(mc=bool(res[i].get('mc')), corr=e['corr'] if e else None, px=list(map(float, e['px'])) if e else None,
                                                        pz=list(map(float, e['pz'])) if e else None, act=res[i].get('act'))
vec['records'] = vr
vec['configs'] = {'tracking': dict(rule='pyramid_db', gate_target='center', gate_max=1.0), 'mean_mc': dict(rule='mean', gate_target='center', gate_max=1.0),
                  'sdk_mc': dict(rule='sdk_pyramid', gate_target='center', gate_max=1.0)}
json.dump(vec, open(os.path.join(VEC_DIR, 'vectors.json'), 'w'), indent=1, default=float)
json.dump(J, open(os.path.join(out, 'compound_mc_check.json'), 'w'), indent=1, default=float)
P('\nRESULT: %s (failures %d)' % ('ALL CHECKS PASSED' if fails == 0 else 'FAILED', fails))
rep.close()
sys.exit(1 if fails else 0)
