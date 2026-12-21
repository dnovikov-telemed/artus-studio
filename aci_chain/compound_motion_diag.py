# diagnostics: correlation / level above noise per depth row of blocks (rest and vivo), one pair per angle
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
noise = cm.load_noise(cm.NOISE_FILE)
paths = {'rest': r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin',
         'vivo': r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin'}
for name, p in paths.items():
    fr = cm.load_rf5(p, 12)
    for a in (0, 1):
        k1, k2 = 6 + a, 9 + a
        P1, bx, th, _ = fr[k1]; P2 = fr[k2][0]
        S, B = P1.shape
        g = cm.BlockGrid(S, B, cm.DZ, (bx[-1] - bx[0]) / (B - 1), 2.0)
        c, nz, m, lev = cm.block_corr(cm.level10(P2), cm.level10(P1), P2, g, cm.DZ, 0.0, noise, cm.DEFAULTS)
        N = np.interp(g.cz * cm.DZ, noise[0], noise[1])
        print('== %s angle %+.0f pair %d-%d: blocks m>0.1 %d / %d, noise %d' % (name, np.degrees(th), k1, k2, (m > 0.1).sum(), m.size, nz.sum()))
        for i in range(g.nbz):
            print('  z %5.1f mm: N %.1f; level-N median %5.1f min %5.1f; c median %.3f min %.3f; m>0.1: %2d / %d' %
                  (g.cz[i] * cm.DZ, N[i], np.median(lev[i] - N[i]), (lev[i] - N[i]).min(), np.median(c[i]), c[i].min(), (m[i] > 0.1).sum(), g.nbx))
