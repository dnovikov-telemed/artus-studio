# Leeds at rest: where MC 1 (compound_trk) and MC 0 (rules + center gate) differ; MC 0 with the gate off for comparison
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_rules as cr, compound_trk as tr
GAIN, DR = 52.0, 68.0
noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
fr, z0 = tr.load_rec('leeds')
S, B = fr[0][0].shape
off = cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, GAIN, z0=z0)
keep = set(range(len(fr)))
kw = dict(off_x=off[0], off_g=off[1], dr=DR, noise=noise, z0=z0, keep=keep)
r0 = tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, mc=dict(motion_comp=0), **kw)[0]
r0n = tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, mc=dict(motion_comp=0), gate=False, **kw)[0]
r1 = tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, mc=dict(motion_comp=1), **kw)[0]
def share(a, b):
    out = []
    for i in range(5, len(fr)):
        x, y = a[i]['Lo'].astype(np.float64), b[i]['Lo'].astype(np.float64)
        g = np.floor(68.5 + 256.0 / DR * (x + off[0][:, None] + GAIN - 46.0) + 0.5)
        m = (g >= 1) & (g <= 254)
        out.append((np.abs(x - y) <= 0.1)[m])
    return 100 * float(np.concatenate(out).mean())
print('MC1 vs MC0 (gate): %.3f %%' % share(r1, r0))
print('MC1 vs MC0 gate off: %.3f %%' % share(r1, r0n))
print('MC0 gate vs gate off: %.3f %%' % share(r0, r0n))
i = 10
d = np.abs(r1[i]['Lo'].astype(np.float64) - r0[i]['Lo']) > 0.1
print('MC1 vs MC0 output %d: share > 0.1 dB by 5 mm depth bands:' % i, [round(100 * float(d[k:k + 260].mean()), 1) for k in range(0, S, 260)])
print('m_gate of MC0 outputs:', [round(r0[j].get('m_gate', -1), 3) if r0[j] else None for j in range(len(fr))])
