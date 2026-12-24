# Diagnostics: which part of a blend output differs (C++ vs Python), TASK_artus_studio_tracking_contact.md
import numpy as np, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
DIAG_VAR = '--var' in sys.argv
name = sys.argv[1]; ks = [int(x) for x in sys.argv[2:] if x != '--var']
sys.argv = [sys.argv[0], 'diag_only']
import trk_contact_checks as tc
import compound_motion as cm, compound_trk as tr, trk_synth as ts
bld, ax, dl, ps = tc.SC[name]
subs = bld()[:max(ks) + 1]
fr, z0, dz = ts.frames_of(subs, ax)
ox, og = tc.offsets_for(subs[0].I.shape[0], ax)
meta = tc.load_meta(name, ax)
parts = {}
orig = tr.mc_output
def mc_spy(*a, **kw):
    a = list(a); dd_ = {}
    if len(a) > 19: a[19] = dd_
    else: kw['diag'] = dd_
    o = orig(*a, **kw); parts['mc'] = o['Lo'].copy(); parts['base'] = dd_.get('base'); parts['W'] = dd_.get('W'); parts['Ldb'] = dd_.get('Ldb')
    if DIAG_VAR:
        a = list(a); parts['var'] = {}
        a9 = a[9]; a[9] = 0.0; parts['var']['gate_max0'] = orig(*a, **kw)['Lo'].copy(); a[9] = a9
        tr.DIAG['no_clamp'] = True; parts['var']['no_clamp'] = orig(*a, **kw)['Lo'].copy(); tr.DIAG['no_clamp'] = False
        a2 = a[2]
        for dtv in (-0.0222, 0.0222):
            a[2] = a2 + dtv; parts['var']['t%+.4f' % dtv] = orig(*a, **kw)['Lo'].copy()
        a[2] = a2
        tr.DIAG['old_hole'] = True; parts['var']['old_hole'] = orig(*a, **kw)['Lo'].copy(); tr.DIAG['old_hole'] = False
    return o
tr.mc_output = mc_spy
origr = tr.cr.rules_output
def r_spy(*a, **kw):
    L = origr(*a, **kw); parts['r'] = L.copy(); return L
tr.cr.rules_output = r_spy
def cb(o):
    k = o['idx']
    if k not in ks: return
    m = meta[k]; Lc = tc.load_L(name, ax, k, m).astype(np.float64)
    b = o['beta']
    Lm = parts['mc'].astype(np.float64); Lr = parts['r'].astype(np.float64)
    Lr_c = (Lc - (1 - b) * Lm) / b
    Lm_c = (Lc - b * Lr) / (1 - b)
    print('%d beta %.3f: assuming the mc part equal -> Steady part differs max %.3f (share > 0.05: %.3f %%); assuming Steady equal -> mc part differs max %.3f (%.3f %%)' % (
        k, b, np.abs(Lr_c - Lr).max(), 100 * np.mean(np.abs(Lr_c - Lr) > 0.05), np.abs(Lm_c - Lm).max(), 100 * np.mean(np.abs(Lm_c - Lm) > 0.05)))
    for tag, Lp in (('steady', Lr), ('mc', Lm), ('base', parts['base'].astype(np.float64))):
        fn = os.path.join(tc.DD,'%s_ax%d_%03d_%s.f32' % (name, ax, k, tag))
        if os.path.exists(fn):
            Lx = np.fromfile(fn, np.float32).astype(np.float64).reshape(Lp.shape)
            d = np.abs(Lx - Lp)
            r, c = np.unravel_index(np.argmax(d), d.shape)
            print('   C++ %s part vs Python: max %.4f at row %d col %d (C++ %.3f, Py %.3f), share > 0.05: %.3f %%' % (tag, d.max(), r, c, Lx[r, c], Lp[r, c], 100 * np.mean(d > 0.05)))
            if d.max() > 0.05:
                sg = Lx - Lp
                print('      rows/100: ' + ' '.join('%.0f%%/%+.2f' % (100 * np.mean(d[i:i + 100] > 0.05), sg[i:i + 100].mean()) for i in range(0, d.shape[0], 100)))
                print('      cols/40 : ' + ' '.join('%.0f%%/%+.2f' % (100 * np.mean(d[:, i:i + 40] > 0.05), sg[:, i:i + 40].mean()) for i in range(0, d.shape[1], 40)))
                print('      levels  : Py mean %.2f, C++ mean %.2f; Py min %.2f C++ min %.2f' % (Lp.mean(), Lx.mean(), Lp.min(), Lx.min()))
            if tag == 'mc':
                for vn, Lv in parts.get('var', {}).items():
                    dv = np.abs(Lx - Lv.astype(np.float64))
                    print('      variant %s: C++ vs it max %.4f share > 0.05 %.3f %%; Py vs it max %.4f' % (vn, dv.max(), 100 * np.mean(dv > 0.05), np.abs(Lp - Lv).max()))
    print('   Python act %.3f act0 %.3f slots %s' % (o.get('act', -1), o.get('act0', -1), [(s['key'], round(s['age'], 4), round(s['rx'], 4), round(s['rz'], 4), s['rc'] if s['rc'] is None else round(s['rc'], 4)) for s in o.get('slots', [])]))
tr.run(fr, dz, cm.OFFSETS, noise=tc.noise, z0=z0, off_x=ox, off_g=og, dr=68.0, cb=cb)
