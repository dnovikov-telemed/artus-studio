# development aid (TASK_artus_studio_compound_panel.md): where does motion_comp = 1 differ from 0 at rest (Leeds)
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_rules as cr, compound_mc as mc
fr = cm.load_rf5(r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin', 9)
noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
S, B = fr[0][0].shape
off = cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, 52.0)
kw = dict(off_x=off[0], off_g=off[1], noise=noise, keep=set(range(9)))
a = cr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, **kw)[0]
g = cr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, gate=False, **kw)[0]
b = mc.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, **kw)[0]
for i in range(5, 9):
    d1 = np.abs(a[i]['Lo'] - b[i]['Lo']); d2 = np.abs(g[i]['Lo'] - b[i]['Lo']); d3 = np.abs(a[i]['Lo'] - g[i]['Lo'])
    print(i, 'mc vs gate on: p99 %.3f share %.4f | mc vs gate off: p99 %.3f share %.4f | gate on vs off p99 %.3f; m mean %.4f max %.3f' % (
        np.percentile(d1, 99), (d1 <= .1).mean(), np.percentile(d2, 99), (d2 <= .1).mean(), np.percentile(d3, 99), a[i]['m'].mean(), a[i]['m'].max()))
    rows = np.where((d2 > 0.1).any(1))[0]
    print('   rows with mc-vs-gateoff > 0.1:', len(rows), rows[:5], rows[-5:] if len(rows) else '', ' by depth band (mm):',
          np.histogram(np.where(d2 > 0.1)[0] * cm.DZ, bins=[0, 2, 5, 10, 20, 30, 40, 50])[0])
