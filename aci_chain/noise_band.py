# Noise bands of the ACI chain (TASK_artus_studio_noise.md, 25.12.2026, item 2; ISSUE-1).
# The gray of pure noise at depth z is set by the gain curve T(z) - P_use(z) (x = L - P_use + T): where P_cal is measured
# close to the noise its wiggles become bands. Fix (ini [aci] noise_band_fix=1):
#   Ps = P_cal smoothed in depth (Gauss, FWHM 4 mm, mode nearest, on the 0.25 mm grid of the profile);
#   w  = smoothstep of (15 - (Ps - N)) / 5 in 0..1 (0 where P_cal is 15 dB or more above the noise, 1 at 10 dB and closer);
#   P' = (1 - w) P_cal + w Ps      (no steps: w and Ps are continuous);
#   P_use = max(P', N + 10, N + T + 24)   (noise_band_fix=0: max(P_cal, N + noise_margin_db), as before).
# Checks: every calib_*.csv of the set 20261221_192213 with its noise_* (frequency, density):
#   - expected mean gray of noise by depth (synthetic complex Gaussian noise of power N(z) through aci_chain.render, raster on,
#     G 50, DR 72, TGC 0, no LCC), range of the 1 mm means at 5-40 mm before / after;
#   - tissue: at depths with P_cal - N > 15 dB (phantom tissue SNR > 15 dB) the gray changes by 256 / DR (P_use_old - P_use_new) - must be <= 1 level;
#   - 25.12 18:37 check: 7.5 MHz High P0 F13 at 22.7 / 25.3 / 27.8 / 29.1 mm (measured 9.0 / 10.7 / 3.9 / 9.0).
# py noise_band.py -> results\noise\noise_band.txt (+ noise_band_vectors.csv for the C++ check)
import numpy as np, os, glob, re, sys
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import aci_chain as ac

SET = r'C:\rx\calib\L15-7H40-A5\9X-015\20261221_192213'
TGT = r'C:\rx\aci_chain\target_reference_F8-11.csv'
OUT = r'C:\rx\results\noise'
SMOOTH_FWHM_MM, NEAR_DB, NEAR_W_DB, MARGIN_DB, TMARGIN_DB = 4.0, 15.0, 5.0, 10.0, 24.0

def load(fn):
    z, v = [], []
    for ln in open(fn, encoding='utf-8-sig'):
        t = ln.strip().split(',')
        if len(t) < 2 or ln.startswith('#'): continue
        try: z.append(float(t[0])); v.append(float(t[1]))
        except ValueError: pass
    return np.array(z), np.array(v)

def band_fix(zc, pc, nz, nv, tz, tv, margin=MARGIN_DB):
    """-> (P_use new, P_use old, w) on the nodes zc of P_cal"""
    N = np.interp(zc, nz, nv); T = np.interp(zc, tz, tv)
    old = np.maximum(pc, N + margin)
    dzp = zc[1] - zc[0]
    ps = nd.gaussian_filter1d(pc, SMOOTH_FWHM_MM / 2.354820045 / dzp, mode='nearest', truncate=4.0)
    u = np.clip((NEAR_DB - (ps - N)) / NEAR_W_DB, 0.0, 1.0)
    w = u * u * (3.0 - 2.0 * u)
    pp = (1.0 - w) * pc + w * ps
    new = np.maximum(np.maximum(pp, N + margin), N + T + TMARGIN_DB)
    return new, old, w

def noise_gray(zc, pu, nz, nv, tz, tv, depth=40.0, beams=384, frames=4, G=50.0, DR=72.0, tgc=(0,) * 8, seed=1):
    dz, dx = 0.01925, 0.1003
    L = int(round(depth / dz))
    z = np.arange(L) * dz
    sig = np.sqrt(10.0 ** (np.interp(z, nz, nv) / 10.0) / 2.0)       # N = 10 lg E|Z|^2, per component sigma^2 = E|Z|^2 / 2
    rng = np.random.default_rng(seed)
    acc = None
    for f in range(frames):
        I = np.round(rng.standard_normal((L, beams)) * sig[:, None]); Q = np.round(rng.standard_normal((L, beams)) * sig[:, None])
        g = ac.render(I, Q, dz, dx, (zc, pu), (tz, tv), gain=G, dr=DR, tgc_sliders=tgc).astype(np.float64)
        acc = g if acc is None else acc + g
    g = acc / frames
    zo = np.arange(g.shape[0]) * ac.REF_SAMPLE_PITCH_MM
    return zo, g.mean(1)

def mm_means(zo, gm, a, b):
    e = np.arange(a, b + 1e-9, 1.0)
    return e[:-1] + 0.5, np.array([gm[(zo >= e[i]) & (zo < e[i + 1])].mean() for i in range(len(e) - 1)])

def main():
    os.makedirs(OUT, exist_ok=True)
    rep = open(os.path.join(OUT, 'noise_band.txt'), 'w', encoding='utf-8')
    def p(*a):
        s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()
    tz, tv = load(TGT)
    p('noise_band.py (TASK_artus_studio_noise.md, item 2): set', SET)
    p('fix: Ps = P_cal Gauss FWHM %.1f mm; w = smoothstep((%.0f - (Ps - N)) / %.0f); P\' = (1 - w) P_cal + w Ps; P_use = max(P\', N + %.0f, N + T + %.0f)' % (SMOOTH_FWHM_MM, NEAR_DB, NEAR_W_DB, MARGIN_DB, TMARGIN_DB))
    p('noise gray: synthetic noise of power N(z), aci_chain.render (raster on, no LCC), G 50, DR 72, TGC 0, 4 frames x 384 beams, depth 40 mm\n')
    files = sorted(glob.glob(os.path.join(SET, 'calib_*.csv')))
    rx = re.compile(r'calib_(.+)_([\d.]+)MHz_P(-?\d+)_F(\d+)_(\w+)\.csv$')
    rows = []
    vec = open(os.path.join(OUT, 'noise_band_vectors.csv'), 'w')
    vec.write('# file,z_mm,P_cal,N,T,P_use_old,P_use_new\n')
    for fn in files:
        m = rx.search(os.path.basename(fn))
        if not m: continue
        probe, mhz, pw, fo, dens = m.group(1), m.group(2), int(m.group(3)), int(m.group(4)), m.group(5)
        nf = os.path.join(SET, 'noise_%s_%sMHz_%s.csv' % (probe, mhz, dens))
        if not os.path.exists(nf): continue
        zc, pc = load(fn); nz, nv = load(nf)
        new, old, w = band_fix(zc, pc, nz, nv, tz, tv)
        N = np.interp(zc, nz, nv)
        tissue = pc - N > 15.0
        sh = 256.0 / 72.0 * (old - new)          # gray change of everything at that depth (levels, DR 72)
        sht = np.abs(sh[tissue]) if tissue.any() else np.array([0.0])
        bad = tissue & (np.abs(sh) > 1.0)
        for i in range(len(zc)): vec.write('%s,%.2f,%.6f,%.6f,%.6f,%.6f,%.6f\n' % (os.path.basename(fn), zc[i], pc[i], N[i], np.interp(zc[i], tz, tv), old[i], new[i]))
        rows.append(dict(f=os.path.basename(fn), mhz=float(mhz), pw=pw, fo=fo, dens=dens, zc=zc, pc=pc, nz=nz, nv=nv, old=old, new=new, sht=sht.max(),
                         bad=bad, sh=sh, tissue=tissue))
    vec.close()
    p('== tissue (P_cal - N > 15 dB): max |gray change| at DR 72 (levels) and depths where it is > 1 level, every profile of the set')
    p('   %-48s %8s %s' % ('profile', 'max', 'depths > 1 level (mm: change)'))
    nbad = 0
    for r in rows:
        zb = r['zc'][r['bad']]
        txt = ''
        if zb.size:
            nbad += 1
            segs = []; s0 = zb[0]; prv = zb[0]
            for z in list(zb[1:]) + [None]:
                if z is None or z - prv > 0.26:
                    sel = r['bad'] & (r['zc'] >= s0) & (r['zc'] <= prv)
                    segs.append('%.2f-%.2f: %+.2f..%+.2f' % (s0, prv, r['sh'][sel].min(), r['sh'][sel].max())); s0 = z
                if z is not None: prv = z
            txt = '; '.join(segs)
        p('   %-48s %8.3f %s' % (r['f'], r['sht'], txt or '-'))
    p('   profiles with tissue change > 1 level: %d of %d\n' % (nbad, len(rows)))
    p('== expected mean gray of noise by depth (1 mm means), range at 5-40 mm: before -> after (P0 F13 of every frequency / density)')
    for r in rows:
        if not (r['pw'] == 0 and r['fo'] == 13): continue
        zo, g0 = noise_gray(r['zc'], r['old'], r['nz'], r['nv'], tz, tv)
        _, g1 = noise_gray(r['zc'], r['new'], r['nz'], r['nv'], tz, tv)
        zm, m0 = mm_means(zo, g0, 5, 40); _, m1 = mm_means(zo, g1, 5, 40)
        p('-- %s: range %.2f -> %.2f levels, mean %.2f -> %.2f' % (r['f'], m0.max() - m0.min(), m1.max() - m1.min(), m0.mean(), m1.mean()))
        p('   z mm  ' + ' '.join('%5.1f' % z for z in zm[::3]))
        p('   before' + ' '.join('%5.1f' % v for v in m0[::3]))
        p('   after ' + ' '.join('%5.1f' % v for v in m1[::3]))
        if r['mhz'] == 7.5 and r['dens'] == 'High':
            for tg, nm in (((0,) * 8, 'TGC 0'), ((-0.5, -0.5, -0.5, 0, 1.5, 0, 0, 0), 'TGC -0.5,-0.5,-0.5,0,1.5,0,0,0 (log 18:24)')):
                zo, g0 = noise_gray(r['zc'], r['old'], r['nz'], r['nv'], tz, tv, tgc=tg)
                _, g1 = noise_gray(r['zc'], r['new'], r['nz'], r['nv'], tz, tv, tgc=tg)
                vals0 = [g0[np.abs(zo - z) <= 0.3].mean() for z in (22.7, 25.3, 27.8, 29.1)]
                vals1 = [g1[np.abs(zo - z) <= 0.3].mean() for z in (22.7, 25.3, 27.8, 29.1)]
                p('   25.12 18:37 check (%s): at 22.7 / 25.3 / 27.8 / 29.1 mm model before %s, after %s; measured 9.0 / 10.7 / 3.9 / 9.0'
                  % (nm, ' / '.join('%.1f' % v for v in vals0), ' / '.join('%.1f' % v for v in vals1)))
    rep.close()

if __name__ == '__main__':
    main()
