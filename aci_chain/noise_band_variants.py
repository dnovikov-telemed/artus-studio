# Variants of the noise band fix (TASK_artus_studio_noise.md, item 2): which term changes the tissue.
#   A: as in the task: P_use = max(P', N + 10, N + T + 24)
#   B: without the T term:  P_use = max(P', N + 10)
#   C: T term only where the profile is near the noise: P_use = max(P', N + 10, w * (N + T + 24) + (1 - w) * P')
# For each: profiles with tissue change > 1 level (P_cal - N > 15 dB), max change, noise gray range (P0 F13).
# py noise_band_variants.py -> results\noise\noise_band_variants.txt
import numpy as np, os, glob, re, sys
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import noise_band as nb

def fix(variant, zc, pc, nz, nv, tz, tv):
    N = np.interp(zc, nz, nv); T = np.interp(zc, tz, tv)
    old = np.maximum(pc, N + nb.MARGIN_DB)
    dzp = zc[1] - zc[0]
    ps = nd.gaussian_filter1d(pc, nb.SMOOTH_FWHM_MM / 2.354820045 / dzp, mode='nearest', truncate=4.0)
    u = np.clip((nb.NEAR_DB - (ps - N)) / nb.NEAR_W_DB, 0.0, 1.0)
    w = u * u * (3.0 - 2.0 * u)
    pp = (1.0 - w) * pc + w * ps
    base = np.maximum(pp, N + nb.MARGIN_DB)
    if variant == 'A': new = np.maximum(base, N + T + nb.TMARGIN_DB)
    elif variant == 'B': new = base
    else: new = np.maximum(base, w * (N + T + nb.TMARGIN_DB) + (1.0 - w) * pp)
    return new, old

def main():
    out = open(os.path.join(nb.OUT, 'noise_band_variants.txt'), 'w', encoding='utf-8')
    def p(*a):
        s = ' '.join(str(x) for x in a); print(s, flush=True); out.write(s + '\n'); out.flush()
    tz, tv = nb.load(nb.TGT)
    rx = re.compile(r'calib_(.+)_([\d.]+)MHz_P(-?\d+)_F(\d+)_(\w+)\.csv$')
    items = []
    for fn in sorted(glob.glob(os.path.join(nb.SET, 'calib_*.csv'))):
        m = rx.search(os.path.basename(fn))
        if not m: continue
        nf = os.path.join(nb.SET, 'noise_%s_%sMHz_%s.csv' % (m.group(1), m.group(2), m.group(5)))
        if not os.path.exists(nf): continue
        zc, pc = nb.load(fn); nz, nv = nb.load(nf)
        items.append((os.path.basename(fn), int(m.group(3)), int(m.group(4)), zc, pc, nz, nv))
    for v in ('A', 'B', 'C'):
        p('== variant', v)
        nbad, mx, worst = 0, 0.0, ''
        for f, pw, fo, zc, pc, nz, nv in items:
            new, old = fix(v, zc, pc, nz, nv, tz, tv)
            N = np.interp(zc, nz, nv)
            t = (pc - N > 15.0) & (zc >= 1.0)                  # tissue, below the first mm (lens / skin line)
            t0 = (pc - N > 15.0)
            sh = np.abs(256.0 / 72.0 * (old - new))
            if (sh[t] > 1.0).any(): nbad += 1
            if t.any() and sh[t].max() > mx: mx = sh[t].max(); worst = '%s at %.2f mm' % (f, zc[t][np.argmax(sh[t])])
            s0 = sh[t0 & (zc < 1.0)].max() if (t0 & (zc < 1.0)).any() else 0.0
            if pw == 0 and fo == 13:
                zo, g0 = nb.noise_gray(zc, old, nz, nv, tz, tv); _, g1 = nb.noise_gray(zc, new, nz, nv, tz, tv)
                _, m0 = nb.mm_means(zo, g0, 5, 40); _, m1 = nb.mm_means(zo, g1, 5, 40)
                p('   %-46s noise range 5-40 mm %.2f -> %.2f, mean %.2f -> %.2f; tissue >= 1 mm max %.2f, 0-1 mm max %.2f'
                  % (f, m0.max() - m0.min(), m1.max() - m1.min(), m0.mean(), m1.mean(), sh[t].max() if t.any() else 0.0, s0))
        p('   profiles with tissue (>= 1 mm) change > 1 level: %d of %d; max %.2f (%s)\n' % (nbad, len(items), mx, worst))
    out.close()

if __name__ == '__main__':
    main()
