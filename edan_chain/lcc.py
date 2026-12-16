# Reference: local speckle contrast compression (LCC) for ArtUs Studio Edan chain (Claude, 14.12.2026)
# Applied to level L (dB) on the native I+Q grid, before x = L - P_cal + T.
#   m = local mean of L: 3 passes of a moving average per axis (approximates a gaussian with FWHM = window_mm),
#       box width w = odd integer nearest to sqrt(12*sigma^2/3 + 1), sigma = window_mm / 2.3548 / step; edges replicate
#   d = L - m;  |d| <= knee: y = m + k*d;  |d| > knee: y = m + sign(d)*(k*knee + |d| - knee)   (knee_db >= 99 -> no knee)
import numpy as np
def box_width(window_mm, step_mm):
    s = window_mm / 2.3548 / step_mm
    w = int(round(np.sqrt(4.0 * s * s + 1.0)))
    return w if w % 2 == 1 else w + 1
def movavg(a, w, axis):
    if w <= 1: return a
    r = w // 2
    pad = [(0, 0)] * a.ndim; pad[axis] = (r, r)
    ap = np.pad(a, pad, mode='edge')
    c = np.cumsum(ap, axis=axis, dtype=np.float64)
    c = np.concatenate([np.zeros_like(np.take(c, [0], axis=axis)), c], axis=axis)
    n = a.shape[axis]
    hi = np.take(c, np.arange(w, w + n), axis=axis); lo = np.take(c, np.arange(0, n), axis=axis)
    return ((hi - lo) / w).astype(np.float32)
def local_mean(L, dz_mm, dx_mm, window_mm):
    wz, wx = box_width(window_mm, dz_mm), box_width(window_mm, dx_mm)
    m = L.astype(np.float32)
    for _ in range(3): m = movavg(m, wz, 0)
    for _ in range(3): m = movavg(m, wx, 1)
    return m
def lcc(L, dz_mm, dx_mm, k=0.68, knee_db=12.0, window_mm=1.5, knee_mode='flat'):
    # knee_mode 'flat'  : |d| > knee -> y = sign(d)*(k*knee + |d| - knee)            (strong targets lose (1-k)*knee)
    # knee_mode 'return': knee < |d| <= 2*knee -> y = sign(d)*(k*knee + (2-k)*(|d|-knee)); |d| > 2*knee -> y = d
    #                     (continuous; strong targets keep full contrast)
    # knee_mode 'return_bright': 'return' for d > 0, 'flat' for d < 0  (recommended: points keep brightness, dropouts compressed)
    m = local_mean(L, dz_mm, dx_mm, window_mm); d = L - m
    if knee_db >= 99: return (m + k * d).astype(np.float32)
    a = np.abs(d)
    ret = np.where(a <= knee_db, k * d, np.where(a <= 2 * knee_db, np.sign(d) * (k * knee_db + (2 - k) * (a - knee_db)), d))
    flat = np.where(a <= knee_db, k * d, np.sign(d) * (k * knee_db + a - knee_db))
    if knee_mode == 'return':
        y = ret
    elif knee_mode == 'return_bright':   # return only for d > 0 (bright targets keep contrast), flat for d < 0 (dropouts compressed)
        y = np.where(d > 0, ret, flat)
    else:
        y = np.where(a <= knee_db, k * d, np.sign(d) * (k * knee_db + a - knee_db))
    return (m + y).astype(np.float32)
