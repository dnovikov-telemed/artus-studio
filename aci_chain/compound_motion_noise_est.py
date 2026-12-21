# noise of a static recording from frame differences of the same angle: N = 10 lg(mean |Z(k+3) - Z(k)|^2 / 2), per 2 mm of depth
# (the method of noise_*.csv, which uses an air pass); compared with the noise file of the active set
import numpy as np, os, sys
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code'); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rf5 import read_rf5
import compound_motion as cm
p = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin'
fr = read_rf5(p)[:12]
noise = cm.load_noise(cm.NOISE_FILE)
S = fr[0][1].shape[0]
edges = np.arange(0, S + 1, 104)
for ang in (0, 1, 2):
    d2 = np.zeros(S); s2 = np.zeros(S); cnt = 0
    for k in range(ang, len(fr) - 3, 3):
        I1, Q1 = fr[k][1].astype(np.float64), fr[k][2].astype(np.float64)
        I2, Q2 = fr[k + 3][1].astype(np.float64), fr[k + 3][2].astype(np.float64)
        d2 += (((I2 - I1) ** 2 + (Q2 - Q1) ** 2) / 2).mean(axis=1); s2 += (I1 ** 2 + Q1 ** 2).mean(axis=1); cnt += 1
    d2 /= cnt; s2 /= cnt
    print('angle %+.0f (%d pairs): z mm | N_est dB | N_file dB | level dB | level - N_est' % (np.degrees(fr[ang][0]['angle'][0]), cnt))
    for a, b in zip(edges[:-1], edges[1:]):
        z = (a + b - 1) / 2 * cm.DZ
        ne = 10 * np.log10(d2[a:b].mean()); lv = 10 * np.log10(s2[a:b].mean())
        print('  %5.1f | %5.1f | %5.1f | %5.1f | %5.1f' % (z, ne, np.interp(z, *noise), lv, lv - ne))
