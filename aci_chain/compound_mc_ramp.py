"""Diagnostic (TASK_artus_studio_compound_panel.md): ramp 0 -> 80 mm/s of the Leeds record, lag per output with / without the
center gate after the shift (compound_mc.DIAG_NO_CENTER), mean m of the gate, estimate and refinement. Metric code = compound_mc_check.py."""
import numpy as np, os, sys
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr
import compound_mc as mc
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
from rf5 import read_rf5
REC = r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin'
GAIN, DR, PX, Q = 52.0, 68.0, 0.04, 4
noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
raw = read_rf5(REC)
S, B = raw[0][1].shape[1], raw[0][1].shape[0]


def moved(xpos):
    frs = []
    for k, (h, I, Qr) in enumerate(raw[:len(xpos)]):
        Z = I.astype(np.float64) + 1j * Qr.astype(np.float64)
        bx = h['beam_x_um'] / 100.0; step = (bx[-1] - bx[0]) / (len(bx) - 1)
        pad = 128; Zp = np.pad(Z, ((0, 0), (pad, pad)))
        f = np.fft.fftfreq(Zp.shape[1])
        Zs = np.fft.ifft(np.fft.fft(Zp, axis=1) * np.exp(-2j * np.pi * f * (xpos[k] / step))[None, :], axis=1)[:, pad:-pad]
        frs.append(((np.abs(Zs) ** 2).astype(np.float32), bx, float(h['angle'][0]), 0.036 * k))
    return frs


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


g2 = lambda g: mc.down_n(g.astype(np.float64), Q)
gb = lambda z, s: nd.gaussian_filter(z, s, mode='mirror', truncate=4.0)
bandp = lambda z: gb(z, 2) - gb(z, 14)


def ccoeff(a, t):
    th, tw = t.shape
    tz = t - t.mean(); tt = np.sqrt((tz * tz).sum())
    win = np.lib.stride_tricks.sliding_window_view(a, (th, tw))
    n = th * tw
    s1 = win.sum(axis=(2, 3)); s2 = np.einsum('abij,abij->ab', win, win)
    num = np.einsum('abij,ij->ab', win, tz)
    return num / (np.sqrt(np.maximum(s2 - s1 * s1 / n, 1e-12)) * tt)


def pkz(A, B_, za, zb, sx=3., sz=.8):
    c = PX * Q; a, b = bandp(A), bandp(B_); w2 = b.shape[1]
    X, Z = int(sx / c), int(sz / c); i0, i1 = max(int(za / c), Z), min(int(zb / c), b.shape[0] - Z)
    R = ccoeff(a[i0 - Z:i1 + Z], b[i0:i1, X:w2 - X])
    j = np.unravel_index(R.argmax(), R.shape); f = lambda l, m, r: 0 if l - 2 * m + r == 0 else .5 * (l - r) / (l - 2 * m + r)
    dx = f(R[j[0], j[1] - 1], R[j], R[j[0], j[1] + 1]) if 0 < j[1] < R.shape[1] - 1 else 0
    return (X - j[1] - dx) * c


def warped(fr, idx):
    P_, bx, th, _ = fr[idx]
    j0 = max(i for i in range(idx + 1) if abs(fr[i][2]) < 1e-6)
    xg = fr[j0][1]; S, B = P_.shape; zg = np.arange(S) * cm.DZ
    if abs(th) < 1e-6: return P_.astype(np.float64), np.ones((S, B), bool)
    d = cm.OFFSETS.get(round(np.degrees(th), 1), 0.0)
    W, v = mc.warp(P_, bx, th, cm.DZ, xg, zg, d, 'corrected')
    return W.astype(np.float64) * (10.0 ** ((0.417 + 0.05657 * zg) / 10.0))[:, None], v


xr = []
for k in range(12):
    t = 0.036 * k
    xr.append(80.0 * t * t / (2 * 0.3) if t < 0.3 else 80.0 * (t - 0.15))
xr = [x - 10.0 for x in xr]
frs = moved(xr)
off = cr.row_offsets(frs[0][0].shape[0], cm.DZ, calib, target, noise, 10.0, GAIN)
zg, xg, ci, cj = grid_of(frs)
for nocenter in (False, True):
    mc.DIAG_NO_CENTER = nocenter
    res = mc.run(frs, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=off[0], off_g=off[1], dr=DR, noise=noise,
                 keep=set(range(len(frs))), mc=dict(motion_comp=1))[0]
    print('center gate after the shift:', 'OFF (diagnostic)' if nocenter else 'on')
    for i in range(3, len(frs)):
        r = res[i]
        if r is None or not r.get('mc'): continue
        g = to_gray(r['Lo'], ci, cj, off[0])
        Wn, vn = warped(frs, i)
        ref = to_gray(cr.lev20(Wn, 0.5), ci, cj, off[0]) * valid_on(vn, ci, cj)
        lag = pkz(g2(g), g2(ref), 2, 25, 4., 1.)
        e = r['est']
        print('  %2d key %+4d true v %.1f mm/s  est %.3f mm/cycle  m_gate %.3f  lag %+.3f mm  refine %s' % (
            i, r['key'], 80.0 * min(0.036 * i / 0.3, 1.0), e['px'][0], r.get('m_gate', 0), lag,
            ' '.join('%+d:%s/%s' % (q['key'], 'new' if q['rx'] is None else '%.2f' % q['rx'], '-' if q['rc'] is None else '%.2f' % q['rc'])
                     for q in r.get('slots', []))))
