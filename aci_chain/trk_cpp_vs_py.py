# C++ (speed_test cmp dumps, results\speed\dumps\trk_<rec>_new_<k>.f32) vs Python compound_trk.py, the same inputs
# (row offsets of test_vectors_compound_rules, noise 20261221_192213, level / offsets / floor defaults, z0 of the header)
# TASK_artus_studio_tracking_fast.md, 4: |dL| <= 0.05 dB on >= 99.9 % of the points (gray 1..254 at Gain 52 / DR 68)
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_trk as tr
TV = r'C:\rx\aci_chain\test_vectors_compound_rules'
D = r'C:\rx\results\speed\dumps'
GAIN, DR = 52.0, 68.0
noise = cm.load_noise(cm.NOISE_FILE)
allok = True
for name, cname in (('vivo', 'vivo'), ('neck', 'hilb')):
    fr, z0 = tr.load_rec(name)
    n0 = len(fr); dt = fr[1][3] - fr[0][3]
    fr = list(fr) + [(P_, bx, th, t + n0 * dt) for (P_, bx, th, t) in fr]     # the record twice, as speed_test cmp (loop splice)
    S = fr[0][0].shape[0]
    ox = np.fromfile(os.path.join(TV, 'offx_vivo.f64'))[:S]; og = np.fromfile(os.path.join(TV, 'offg_vivo.f64'))[:S]
    res, st = tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=ox, off_g=og, dr=DR, noise=noise, z0=z0)
    n = ov = 0; mx = 0.0; per = []
    for r in res:
        if r is None: continue
        k = r['idx']
        fn = os.path.join(D, 'trk_%s_new_%02d.f32' % (cname, k))
        if not os.path.exists(fn): continue
        Lc = np.fromfile(fn, np.float32).reshape(r['Lo'].shape)
        Lp = r['Lo'].astype(np.float64)
        g = np.floor(68.5 + 256.0 / DR * (Lp + ox[:, None] + GAIN - 46.0) + 0.5)
        sel = (g >= 1) & (g <= 254)
        d = np.abs(Lc.astype(np.float64) - Lp)[sel]
        n += d.size; ov += int((d > 0.05).sum()); mx = max(mx, float(d.max()) if d.size else 0.0)
        per.append('%d:%s %.3f%% max %.2f' % (k, 'mc' if r['mc'] is True else ('bl' if r['mc'] == 'blend' else 'r'), 100.0 * (d > 0.05).mean() if d.size else 0, float(d.max()) if d.size else 0))
    share = 1.0 - ov / max(n, 1)
    ok = share >= 0.999
    allok &= ok
    print('%-5s z0 %.1f: outputs %d, |dL| <= 0.05 dB on %.4f %% of %d points, max %.3f dB -> %s' % (name, z0, len(per), 100 * share, n, mx, 'OK' if ok else 'FAILED'))
    print('   ' + ', '.join(per))
print('RESULT', 'OK' if allok else 'FAILED')
