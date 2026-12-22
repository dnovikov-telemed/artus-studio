# Study (TASK_artus_studio_speed.md, section 3.6): image change of the compound (Sharp) when the power is decimated along depth by 2 / 3
# after the Hilbert (C++ outputs dumped by tools\speed mode decim: dumps\dec<f>_<rec>_<k>.f32, every f-th sample, dz * f).
# Gray on the common 0.04 mm grid (Gain 52, DR 68, row offsets of the test vectors decimated the same way); Leeds a10 17.12:
# -12 dB lateral and axial widths of the 8 wires (mean over outputs 5..19), speckle sd of the gray in 3 boxes without wires;
# vivo 20.01.41: rms gray difference x2 / x3 against x1 (2..35 mm, -13..13 mm).
# py speed_decim.py [dumps dir] [out file]
import numpy as np, os, sys
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr

D = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\speed\dumps'
OUT = sys.argv[2] if len(sys.argv) > 2 else r'C:\rx\results\speed\decim.txt'
REC = {'leeds': r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin', 'vivo': r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin'}
TV = r'C:\rx\aci_chain\test_vectors_compound_rules'
GAIN, DR, PX = 52.0, 68.0, 0.04
rep = open(OUT, 'w', encoding='utf-8')


def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()


def wid(g, zg, xg, z, x, axl):
    iz = int(round((z - zg[0]) / PX)); ix = int(round((x - xg[0]) / PX))
    w = g[iz - 10:iz + 11, ix - 10:ix + 11].astype(np.float64); a, b = np.unravel_index(w.argmax(), w.shape); i = iz + a - 10; j = ix + b - 10
    p = g[i - 1:i + 2, j - 40:j + 41].mean(0) if axl == 'l' else g[i - 30:i + 31, j - 1:j + 2].mean(1)
    L = p.astype(np.float64) * DR / 256; t = np.linspace(0, len(L) - 1, len(L) * 20); qq = CubicSpline(np.arange(len(L)), L)(t); c = qq.argmax(); l = c; rr = c
    while l > 0 and qq[l] > qq[c] - 12: l -= 1
    while rr < len(qq) - 1 and qq[rr] > qq[c] - 12: rr += 1
    return (rr - l) / 20 * PX


P('decimation of the power along depth after the Hilbert (study): Sharp outputs of the current C++ code, gray on the 0.04 mm grid')
for name, path in REC.items():
    fr = cm.load_rf5(path, 1)
    S0, B = fr[0][0].shape
    bx0 = fr[0][1]; step = (bx0[-1] - bx0[0]) / (B - 1)
    zg = np.arange(0, int(S0 * cm.DZ / PX) // 4 * 4) * PX
    xg = bx0.min() + np.arange(int((bx0.max() - bx0.min()) / PX) // 4 * 4) * PX
    ox0 = np.fromfile(os.path.join(TV, 'offx_%s.f64' % name), np.float64)
    G = {}
    for f in (1, 2, 3):
        S = S0 // f; dz = cm.DZ * f; ox = ox0[::f][:S]
        ci, cj = zg / dz, (xg - bx0[0]) / step
        ci = np.minimum(ci, S - 1)
        gs = []
        for k in range(5, 20):
            fn = os.path.join(D, 'dec%d_%s_%02d.f32' % (f, name, k))
            if not os.path.exists(fn): continue
            L = np.fromfile(fn, np.float32).reshape(S, B)
            Lg = nd.map_coordinates(L.astype(np.float64), np.meshgrid(ci, cj, indexing='ij'), order=1, mode='nearest')
            o = np.interp(ci, np.arange(S), ox)[:, None]
            gs.append(np.clip(np.floor(68.5 + 256.0 / DR * (Lg + o + GAIN - 46.0) + 0.5), 0, 255).astype(np.uint8))
        G[f] = gs
    P('\n== %s: outputs %d' % (name, len(G[1])))
    if name == 'leeds':
        im = nd.gaussian_filter(np.mean(G[1], 0).astype(np.float32), 1.1, mode='mirror')
        ix = lambda x: int(round((x - xg[0]) / PX)); iz = lambda z: int(round((z - zg[0]) / PX))
        wires = []
        for zw in (9.4, 14.3, 19.1, 24., 29., 33.9, 38.8, 43.7):
            a = im[iz(zw - 1):iz(zw + 1), ix(-4):ix(4)]; i, j = np.unravel_index(a.argmax(), a.shape); wires.append((float(zg[iz(zw - 1) + i]), float(xg[ix(-4) + j])))
        boxes = [(5, 8, 6, 12), (20, 23, 6, 12), (30, 33, -12, -6)]
        for f in (1, 2, 3):
            wl = [np.mean([wid(g, zg, xg, z, x, 'l') for g in G[f]]) for z, x in wires]
            wa = [np.mean([wid(g, zg, xg, z, x, 'a') for g in G[f]]) for z, x in wires]
            sd = [np.mean([g[iz(a):iz(b), ix(l):ix(r)].astype(np.float64).std() for g in G[f]]) for a, b, l, r in boxes]
            P('   x%d: -12 dB lateral width mean %.3f mm (%s); axial mean %.3f mm (%s); speckle sd gray %s' % (
                f, np.mean(wl), ' '.join('%.3f' % w for w in wl), np.mean(wa), ' '.join('%.3f' % w for w in wa), ' '.join('%.1f' % s for s in sd)))
    sl = (slice(int(2 / PX), int(35 / PX)), slice(int((-13 - xg[0]) / PX), int((13 - xg[0]) / PX)))
    for f in (2, 3):
        d = [np.sqrt(np.mean((a[sl].astype(np.float64) - b[sl]) ** 2)) for a, b in zip(G[f], G[1])]
        m = [np.mean(np.abs(a[sl].astype(np.float64) - b[sl]) > 8) for a, b in zip(G[f], G[1])]
        P('   x%d vs x1: rms gray difference %.2f, share |d| > 8 gray (about 2 dB) %.1f %%' % (f, np.mean(d), 100 * np.mean(m)))
rep.close()
