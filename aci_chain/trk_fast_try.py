# quick run of compound_trk.py on a record with per-output state and metrics (development aid; TASK_artus_studio_tracking_fast.md)
# py trk_fast_try.py <vivo|neck|leeds> [old]
import numpy as np, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_rules as cr, compound_trk as tr, compound_mc as mo
import trk_fast_metrics as tm

name = sys.argv[1] if len(sys.argv) > 1 else 'vivo'
fr, z0 = tr.load_rec(name)
rec = tm.Rec(fr, z0)
off = rec.off
FIRST = 5
for a in sys.argv[2:]:
    if a.startswith('diag:'): tr.DIAG[a[5:]] = True
t0 = time.time()
res, st = tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=off[0], off_g=off[1], noise=tm.noise, z0=z0)
print('%s: %d subframes %d x %d z0 %.2f, run %.0f s' % (name, len(fr), fr[0][0].shape[0], fr[0][0].shape[1], z0, time.time() - t0))
for r in res:
    if r is None: continue
    e = r['est']
    es = '-' if e is None else '%s corr %.2f ok %d rc %s s %.2f dx %+.2f dz %+.2f blk %d' % (e['mode'], e['corr'], e['ok'], 'None' if e['rc'] is None else '%.2f' % e['rc'], e['s'], e['px'][0], e['pz'][0], e['nblk'])
    print('%2d %+4d beta %.2f mc %-5s %s act %s hole %s clamp %s' % (r['idx'], r['key'], r['beta'], r['mc'], es, '%.2f' % r['act'] if 'act' in r else '-',
          '%.4f' % r['hole'] if 'hole' in r else '-', r.get('nclamp', '-')))
seq = [(r['idx'], r['Lo']) for r in res if r is not None and r['idx'] >= FIRST]
m, lg, refs = tm.metrics(rec, seq)
print('NEW', m)
if 'sharp' in sys.argv:
    rs = cr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=off[0], off_g=off[1], noise=tm.noise, z0=z0)[0]
    ms, _, _ = tm.metrics(rec, [(r['idx'], r['Lo']) for r in rs if r is not None and r['idx'] >= FIRST], refs)
    print('SHARP', ms)
    rs = cr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=off[0], off_g=off[1], noise=tm.noise, z0=z0, gate=False)[0]
    ms, _, _ = tm.metrics(rec, [(r['idx'], r['Lo']) for r in rs if r is not None and r['idx'] >= FIRST], refs)
    print('PYRAMID_DB no gate', ms)
print('   lags', ' '.join('%d:%+.3f' % (i, l) for (i, _), l in zip(seq, lg)))
if 'old' in sys.argv:
    for nc in (False, True):
        mo.DIAG_NO_CENTER = nc
        ro = mo.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=off[0], off_g=off[1], noise=tm.noise, mc=dict(motion_comp=1))[0]
        so = [(r['idx'], r['Lo']) for r in ro if r is not None and r['idx'] >= FIRST]
        mo_, lgo, _ = tm.metrics(rec, so, refs)
        print('OLD no_center=%s' % nc, mo_, 'compensated', sum(1 for r in ro if r is not None and r.get('mc')))
        print('   lags', ' '.join('%d:%+.3f' % (i, l) for (i, _), l in zip(so, lgo)))
