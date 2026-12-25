# Noise reduction of the ACI chain (TASK_artus_studio_noise.md, 25.12.2026, item 1) - reference for AciChain::NoiseReduce.
#   s(z, x) = 10 lg[gauss(10^(L/10))] - N(z); gauss FWHM 0.6 mm in depth, 0.8 mm across (scipy gaussian_filter1d, truncate 4,
#   mode nearest, depth first); L' = L + 10 lg max(1 - a 10^(-s/10), 0.001); a = 2 * pct / 100.
# py noise_reduction.py [dump dir]  - checks on the dumps of rfdc_src\tools\noise\noise_test.exe (results\noise\dump):
#   C++ = Python (|dL| <= 0.05 dB); change where s > 15 dB (levels at DR 72 / 60); halo next to bright boundaries; PNG.
import numpy as np, os, sys, zlib, struct
from scipy import ndimage as nd

FWHM = 2.354820045

def reduce(L, dz, dx, z0, Nz, Nv, pct):
    """L [rows = depth][beams], dB -> (L', s)"""
    P = 10.0 ** (L.astype(np.float64) / 10.0)
    Ps = nd.gaussian_filter1d(P, 0.6 / FWHM / dz, axis=0, mode='nearest', truncate=4.0)
    Ps = nd.gaussian_filter1d(Ps, 0.8 / FWHM / dx, axis=1, mode='nearest', truncate=4.0)
    z = z0 + np.arange(L.shape[0]) * dz
    N = np.interp(z, Nz, Nv)
    s = 10.0 * np.log10(Ps) - N[:, None]
    a = 2.0 * pct / 100.0
    g = np.maximum(1.0 - a * 10.0 ** (-s / 10.0), 0.001)
    return L + 10.0 * np.log10(g), s

def png_gray(fn, a):
    a = np.ascontiguousarray(np.clip(np.round(a), 0, 255).astype(np.uint8)); h, w = a.shape
    raw = b''.join(b'\x00' + a[i].tobytes() for i in range(h))
    def ch(t, d): c = struct.pack('>I', len(d)) + t + d; return c + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(fn, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b''))

def main(D):
    out = os.path.dirname(D.rstrip('\\/'))
    rep = open(os.path.join(out, 'noise_reduction_py.txt'), 'w', encoding='utf-8')
    def p(*a):
        s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()
    p('noise_reduction.py: dumps', D)
    allok = True
    for ln in open(os.path.join(D, 'meta.txt')):
        t = ln.split(); name, R0, C0 = t[0], int(t[1]), int(t[2]); dz, dx, z0 = float(t[3]), float(t[4]), float(t[5])
        L = np.fromfile(os.path.join(D, name + '_Lin.f32'), np.float32).reshape(R0, C0)
        nz = np.loadtxt(os.path.join(D, name + '_N.csv'), delimiter=',', skiprows=1)
        p('-- %s: %d x %d, dz %.5f, dx %.4f mm, z0 %.2f' % (name, R0, C0, dz, dx, z0))
        for pct in (50, 100):
            ref, s = reduce(L, dz, dx, z0, nz[:, 0], nz[:, 1], pct)
            cpp = np.fromfile(os.path.join(D, name + '_Lout%d.f32' % pct), np.float32).reshape(R0, C0).astype(np.float64)
            d = np.abs(cpp - ref)
            ok = d.max() <= 0.05
            allok &= ok
            dl = (cpp - L)       # change of L by Noise reduction, dB
            hi = s > 15.0
            p('   %3d %%: C++ - Python max |dL| %.5f dB, 99.9 %% %.5f dB -> %s' % (pct, d.max(), np.percentile(d, 99.9), 'OK' if ok else 'FAILED'))
            for dr in (72, 60):
                lv = np.abs(dl[hi]) * 256.0 / dr
                p('         s > 15 dB (%.1f %% of samples): change at DR %d mean %.3f, 99 %% %.3f, max %.3f levels; share > 0.5 level %.2f %%'
                  % (100 * hi.mean(), dr, lv.mean(), np.percentile(lv, 99), lv.max(), 100 * (lv > 0.5).mean()))
            # halo: dark samples (s < 3 dB) within 1 mm of bright ones (s > 20 dB) vs dark samples farther than 3 mm
            br = s > 20.0
            if br.any() and (s < 3).any():
                dist = nd.distance_transform_edt(~br, sampling=(dz, dx))
                near = (s < 3) & (dist <= 1.0); far = (s < 3) & (dist > 3.0)
                if near.any() and far.any():
                    p('         halo: dark (s < 3 dB) near bright (s > 20 dB, <= 1 mm): %d samples, L change %.2f dB; far (> 3 mm): %d samples, %.2f dB'
                      % (near.sum(), dl[near].mean(), far.sum(), dl[far].mean()))
    p('C++ = Python (|dL| <= 0.05 dB):', 'ALL OK' if allok else 'FAILED')
    # PNG: gray 0 % | 100 % | 4 x |difference| (square pixels)
    G = {}
    for ln in open(os.path.join(D, 'gray_meta.txt')):
        t = ln.split(); G[t[0]] = (int(t[1]), int(t[2]), float(t[3]), float(t[4]))
    for base in ('neck_o10', 'air10_off', 'air10_adaptive', 'air13_off'):
        f0, f1 = base + '_nr0_g.u8', base + '_nr100_g.u8'
        if f0 not in G or f1 not in G: continue
        nz_, nx_, odz, odx = G[f0]
        a = np.fromfile(os.path.join(D, f0), np.uint8).reshape(nz_, nx_).astype(np.float64)
        b = np.fromfile(os.path.join(D, f1), np.uint8).reshape(nz_, nx_).astype(np.float64)
        f50 = base + '_nr50_g.u8'
        tiles = [a]
        if f50 in G: tiles.append(np.fromfile(os.path.join(D, f50), np.uint8).reshape(nz_, nx_).astype(np.float64))
        tiles += [b, np.minimum(4 * np.abs(a - b), 255)]
        sq = [nd.zoom(t, (1.0, odx / odz), order=1) for t in tiles]
        sep = np.full((sq[0].shape[0], 6), 255.0)
        img = sq[0]
        for t in sq[1:]: img = np.concatenate([img, sep, t], 1)
        fn = os.path.join(out, 'nr_%s.png' % base); png_gray(fn, img)
        p('png: %s (%s, 4 x |0 %% - 100 %%|; %d x %d)' % (fn, '0 % | 50 % | 100 %' if f50 in G else '0 % | 100 %', img.shape[1], img.shape[0]))
    rep.close()

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\noise\dump')
