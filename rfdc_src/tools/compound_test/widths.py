# widths.py - -6 dB widths of the Leeds wires on the C++ compound output (TASK_artus_studio_compound.md, check 3.4)
# py widths.py <dir with L_corrected_cpp.f32, L_naive_cpp.f32> <a10.bin>
# Method of COMP1 cmpd.py width(): peak near the wire, profile = mean intensity over 3 rows (lateral) / 3 beams (axial),
# dB relative to its max, cubic spline x20, width where it stays >= -6 dB. Here on the native grid (beam step 0.1003 mm, dz 0.01925 mm),
# one triplet (frames 0, 1, 2), as the expected values of the task ("по одному кадру").
import sys, numpy as np
from scipy.interpolate import CubicSpline
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
from rf5 import read_rf5
d, src = sys.argv[1], sys.argv[2]
S, B, dz = 2595, 384, 0.01925
fr = read_rf5(src)[:1]
h, I, Q = fr[0]
xb = h['beam_x_um'] / 100.0; dx = (xb[-1] - xb[0]) / (B - 1)
P0 = I.astype(np.float64) ** 2 + Q.astype(np.float64) ** 2
def P_of(name):
    L = np.fromfile(d + '\\' + name, np.float32).reshape(S, B).astype(np.float64)
    return np.maximum(10 ** (L / 20) - 0.5, 0) ** 2
imgs = {'0 deg alone': P0, 'corrected (C++)': P_of('L_corrected_cpp.f32'), 'naive (C++)': P_of('L_naive_cpp.f32')}
# wires of the std recording, 0 deg (COMP1 cmpd_results.txt): x, z mm
wires = [(-0.912, 9.390), (-0.804, 14.246), (-0.727, 19.149), (-0.653, 24.043), (-0.595, 28.956), (-0.483, 33.853), (-0.447, 38.771), (-0.313, 43.705)]
expect = {9.4: 0.37, 14.2: 0.38, 19.1: 0.45, 24.0: 0.57, 29.0: 0.68, 33.9: 0.78, 38.8: 0.89, 43.7: 1.00}
def width(W, zw, xw, ax):
    i = int(round(zw / dz)); j = int(round((xw - xb[0]) / dx))
    w = W[i - 25:i + 26, j - 6:j + 7]; a, b = np.unravel_index(np.argmax(w), w.shape); i += a - 25; j += b - 6
    if ax == 'lat': p = W[i - 1:i + 2, j - 15:j + 16].mean(0); st = dx
    else: p = W[i - 60:i + 61, j - 1:j + 2].mean(1); st = dz
    L = 10 * np.log10(p / p.max()); xs = np.arange(len(L)); f = CubicSpline(xs, L); xf = np.linspace(0, len(L) - 1, len(L) * 20); pf = f(xf); c = int(np.argmax(pf))
    l = c
    while l > 0 and pf[l] >= -6: l -= 1
    r = c
    while r < len(pf) - 1 and pf[r] >= -6: r += 1
    return (r - l) / 20 * st, xb[0] + j * dx, i * dz
print('-6 dB width, mm, lateral | axial (one triplet, frames 0-2 of COMP1 a10); expected corrected lateral from the task')
print('  z mm | 0 deg alone   | corrected     | naive         | expected corr. lat | corrected - expected')
res = []
for xw, zw in wires:
    row = [width(imgs[k], zw, xw, 'lat')[0] for k in imgs], [width(imgs[k], zw, xw, 'ax')[0] for k in imgs]
    e = expect[round(zw, 1)]
    res.append((zw, row, e))
    print(' %5.1f | %.2f  %.2f   | %.2f  %.2f   | %.2f  %.2f   | %.2f               | %+.2f' % (zw, row[0][0], row[1][0], row[0][1], row[1][1], row[0][2], row[1][2], e, row[0][1] - e))
mx = max(abs(r[1][0][1] - r[2]) for r in res)
nv = [r[1][0][2] for r in res if 23 < r[0] < 35]
print('max |corrected - expected| lateral: %.3f mm; naive lateral 24-34 mm: %s mm (expected 0.95-0.98)' % (mx, ' '.join('%.2f' % v for v in nv)))
print('CHECK corrected widths within 0.02 mm of the expected: %s' % ('OK' if mx <= 0.02 else 'DIFFERENT (see table)'))
print('CHECK naive 24-34 mm wider than corrected: %s' % ('OK' if all(r[1][0][2] > r[1][0][1] + 0.2 for r in res if 23 < r[0] < 35) else 'NO'))
