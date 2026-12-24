# Checks of TASK_artus_studio_tracking_contact.md (section 3). Claude, 24.12.2026.
#   py trk_contact_checks.py make      - scenarios -> results\tracking_contact\scen\<name>.trks + rfdc_src\tools\trk_contact\scen.txt
#   (then tools\trk_contact b.bat with run.txt "scen": C++ dumps -> results\tracking_contact\dumps)
#   py trk_contact_checks.py cmp [names] - compound_trk.py (reference) on the same subframes vs the C++ dumps: |dL| <= 0.05 dB on 99.9 %,
#                                       the same state (step, contact lines, estimate accepted, lateral observable) subframe by subframe
#   py trk_contact_checks.py air trans half layers quality false  - the checks of section 3 on the C++ dumps (C++ = Python checked by cmp)
# Report: results\tracking_contact\trk_contact_checks.txt (appended) + .json
import numpy as np, os, sys, json, time
from scipy import ndimage as nd
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_rules as cr, compound_trk as tr, trk_synth as ts, contact as ctc

OUT = r'C:\rx\results\tracking_contact'
SD, DD = os.path.join(OUT, 'scen'), os.path.join(OUT, 'dumps')
LAT = r'C:\rx\results\tracking_latency\dumps'          # 1cdc1f2 dumps (TASK_artus_studio_tracking_latency.md)
TV = r'C:\rx\aci_chain\test_vectors_compound_rules'
for d in (OUT, SD, DD): os.makedirs(d, exist_ok=True)
args = sys.argv[1:] or ['air', 'trans', 'half', 'layers', 'quality']
rep = open(os.path.join(OUT, 'trk_contact_checks.txt'), 'a', encoding='utf-8')
def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()
J = {}; fails = 0
def check(ok, text):
    global fails
    fails += not ok
    P('   %s: %s' % (text, 'OK' if ok else 'FAILED'))
P('\n==== trk_contact_checks %s: %s' % (time.strftime('%Y-%m-%d %H:%M:%S'), ' '.join(args)))
noise = cm.load_noise(cm.NOISE_FILE)
DT_NECK = 0.0222
N1, NA = 20, 31          # transitions: neck 20, air 31, neck 20 (20 + 31 divisible by 3: the angles go on in order)
LAYER_V = {'layers_v0': 0.0, 'layers_v30': 30.0, 'layers_v30_e4': 30.0, 'layers_v30_mix1': 30.0, 'layers_v30_mix3': 30.0, 'speckle_v30': 30.0}


def scenarios():
    """name -> (builder, ax, dump L, preset)"""
    S = {}
    for a in ('air10', 'air13'):
        S[a] = (lambda a=a: ts.air_as_angles(a, 60), 3, 1, 'trk')
        S[a + 'n'] = (lambda a=a: ts.air_as_angles(a, 60, noise_add=True), 3, 1, 'trk')
        S[a + '_steady'] = (lambda a=a: ts.air_as_angles(a, 60), 1, 1, 'steady')
        S[a + 'n_steady'] = (lambda a=a: ts.air_as_angles(a, 60, noise_add=True), 1, 1, 'steady')
    def trans():
        neck = ts.load_subs('neck'); air = ts.load_subs('air10')
        ap = [ts.adapt(air[k % len(air)], neck[0], ts.ANG[(N1 + k) % 3]) for k in range(NA)]
        return ts.splice([neck[:N1], ap, neck[:N1]], DT_NECK)
    S['trans_neck_air_neck'] = (trans, 3, 1, 'trk')
    def half(name):
        sub = ts.load_subs(name); air = ts.load_subs('air10')
        return ts.half_air(sub, [ts.adapt(a, sub[0]) for a in air], 192, 384)
    S['half_neck'] = (lambda: half('neck'), 3, 1, 'trk')
    S['half_vivo'] = (lambda: half('vivo'), 3, 1, 'trk')
    for nm in ('neck', 'vivo', 'leeds'):
        S[nm] = (lambda nm=nm: ts.load_subs(nm), 3, 1, 'trk')
    S['layers_v0'] = (lambda: ts.layers(30, vx=0.0), 3, 1, 'trk')
    S['layers_v30'] = (lambda: ts.layers(30, vx=30.0), 3, 1, 'trk')
    S['layers_v30_e4'] = (lambda: ts.layers(30, vx=30.0, eps=0.4), 3, 1, 'trk')
    S['layers_v30_mix1'] = (lambda: ts.layers(30, vx=30.0, mix=0.1), 3, 1, 'trk')
    S['layers_v30_mix3'] = (lambda: ts.layers(30, vx=30.0, mix=0.3), 3, 1, 'trk')
    S['speckle_v30'] = (lambda: ts.layers(30, vx=30.0, speckle=True), 3, 1, 'trk')
    return S


SC = scenarios()


def offsets_for(S_nat, f):
    ox = np.fromfile(os.path.join(TV, 'offx_vivo.f64'), np.float64); og = np.fromfile(os.path.join(TV, 'offg_vivo.f64'), np.float64)
    n = 4000
    ox = np.concatenate([ox[:n], np.full(max(0, n - len(ox)), ox[min(len(ox), n) - 1])])
    og = np.concatenate([og[:n], np.full(max(0, n - len(og)), og[min(len(og), n) - 1])])
    k = np.arange(S_nat // f)
    i = np.minimum(len(ox) - 1, f * k + (f - 1) // 2)
    return ox[i], og[i]


def load_meta(name, ax):
    """rows of the C++ meta: dict per subframe"""
    cols = ('k r S B dz z0 mc step med ncon est mode acc lat corr kx kz px0 pz0 run eng mask').split()
    out = []
    for ln in open(os.path.join(DD, '%s_ax%d_meta.txt' % (name, ax))):
        v = ln.split()
        d = {}
        for c, x in zip(cols, v):
            d[c] = float(x) if c in ('dz', 'z0', 'med', 'corr', 'kx', 'kz', 'px0', 'pz0') else int(x)
        out.append(d)
    return out


def load_L(name, ax, k, m):
    return np.fromfile(os.path.join(DD, '%s_ax%d_%03d.f32' % (name, ax, k)), np.float32).reshape(m['S'], m['B'])


# ------------------------------------------------------------------ make
if 'make' in args:
    lines = []
    info = {}
    for name, (bld, ax, dl, ps) in SC.items():
        subs = bld()
        ts.write_trks(os.path.join(SD, name + '.trks'), subs)
        lines.append('%s %d %d %s' % (name, ax, dl, ps))
        info[name] = dict(n=len(subs), S=int(subs[0].I.shape[0]), B=int(subs[0].I.shape[1]), z0=subs[0].z0, ax=ax, preset=ps)
        P('   scenario %-22s %3d subframes %d x %d, z0 %.2f, ax %d, %s' % (name, len(subs), subs[0].I.shape[0], subs[0].I.shape[1], subs[0].z0, ax, ps))
    open(r'C:\rx\rfdc_src\tools\trk_contact\scen.txt', 'w').write('\n'.join(lines) + '\n')
    json.dump(info, open(os.path.join(SD, 'scenarios.json'), 'w'), indent=1)

# ------------------------------------------------------------------ cmp (C++ = Python)
CMP_DEFAULT = ['trans_neck_air_neck', 'half_neck', 'layers_v30', 'neck', 'vivo', 'air10n']
if 'cmp' in args:
    names = [a for a in args if a in SC] or CMP_DEFAULT
    J['cmp'] = {}
    alld = []
    for name in names:
        bld, ax, dl, ps = SC[name]
        if ps != 'trk': continue
        subs = bld()
        fr, z0, dz = ts.frames_of(subs, ax)
        ox, og = offsets_for(subs[0].I.shape[0], ax)
        meta = load_meta(name, ax)
        rows = []
        def cb(o): rows.append(o)
        t0 = time.time()
        res, st = tr.run(fr, dz, cm.OFFSETS, noise=noise, z0=z0, off_x=ox, off_g=og, dr=68.0, cb=cb)
        tpy = time.time() - t0
        ds = []; st_bad = []; nout = 0
        for o in rows:
            k = o['idx']; m = meta[k]
            if m['r'] != 1: st_bad.append((k, 'C++ no output')); continue
            Lc = load_L(name, ax, k, m)
            d = np.abs(Lc.astype(np.float64) - o['Lo'].astype(np.float64)).ravel()
            ds.append(d); nout += 1
            e = o['est']
            pe = (e is not None)
            sp = (int(round(o['beta'] * 3)), o['contact']['n'], int(pe), int(pe and e['ok']), int(e['latobs']) if pe else 1, o['run'])
            sc_ = (m['step'], m['ncon'], m['est'], m['acc'], m['lat'], m['run'])
            if sp != sc_: st_bad.append((k, 'py', sp, 'cpp', sc_))
        for k, m in enumerate(meta):
            if m['r'] == 1 and not any(o['idx'] == k for o in rows): st_bad.append((k, 'Python no output'))
        d = np.concatenate(ds) if ds else np.zeros(1)
        alld.append(d)
        q999 = float(np.quantile(d, 0.999)); share = float(np.mean(d <= 0.05))
        P('%-22s ax %d: outputs %d, |dL| <= 0.05 dB %.5f %%, 99.9 %% %.4f dB, max %.4f dB, state differs %d subframes (Python %.0f s)' % (
            name, ax, nout, 100 * share, q999, float(d.max()), len(st_bad), tpy))
        for b in st_bad[:8]: P('      ', b)
        J['cmp'][name] = dict(outputs=nout, share=share, q999=q999, max=float(d.max()), state_diff=len(st_bad))
        check(share >= 0.999 and not st_bad, '%s: C++ = Python (|dL| <= 0.05 dB on >= 99.9 %%, same state)' % name)
    if alld:
        d = np.concatenate(alld)
        P('all compared: %d values, |dL| <= 0.05 dB %.5f %%, max %.4f dB' % (d.size, 100 * float(np.mean(d <= 0.05)), float(d.max())))


# ------------------------------------------------------------------ gray on a common grid (change between outputs)
def gray_rows(L, m, ox_nat, zg):
    """L (rows of the output) -> gray on the depths zg (mm, relative to the first native sample) for all beams"""
    zr = m['z0'] + np.arange(m['S']) * m['dz']
    pos = np.interp(zg, zr, np.arange(m['S']))
    i0 = np.minimum(np.floor(pos).astype(int), m['S'] - 2); t = (pos - i0)[:, None]
    Lg = L[i0] * (1 - t) + L[i0 + 1] * t
    o = np.interp(zg, np.arange(len(ox_nat)) * ts.DZ, ox_nat)[:, None]
    return np.clip(np.floor(68.5 + 256.0 / 68.0 * (Lg + o + 52.0 - 46.0) + 0.5), 0, 255)


def change_series(name, ax):
    meta = load_meta(name, ax)
    ox, _ = offsets_for(4000, 1)
    zg = np.arange(1.0, 35.0, 0.1)
    g = [gray_rows(load_L(name, ax, m['k'], m), m, ox, zg) for m in meta if m['r'] == 1]
    ch = [float(np.sqrt(np.mean((g[i + 1] - g[i]) ** 2))) for i in range(len(g) - 1)]
    return meta, ch


# ------------------------------------------------------------------ air
if 'air' in args:
    J['air'] = {}
    for a in ('air10', 'air13', 'air10n', 'air13n'):
        meta, ch = change_series(a, 3)
        _, chs = change_series(a + '_steady', 0)
        eng = sum(m['eng'] for m in meta); comp = sum(m['step'] < 3 for m in meta if m['r'] == 1)
        est = sum(m['est'] for m in meta); acc = sum(m['acc'] for m in meta)
        ncon = [m['ncon'] for m in meta]; med = [m['med'] for m in meta]
        P('%-7s Tracking: subframes %d, outputs %d, contact lines %d..%d of 16 (median SNR %.1f..%.1f dB), estimates %d, accepted %d, engaged %d, '
          'not Steady outputs %d; change between outputs %.2f gray (Steady preset %.2f, limit %.2f)' % (
              a, len(meta), sum(m['r'] == 1 for m in meta), min(ncon), max(ncon), min(med), max(med), est, acc, eng, comp,
              np.mean(ch), np.mean(chs), 1.1 * np.mean(chs)))
        J['air'][a] = dict(outputs=sum(m['r'] == 1 for m in meta), contact_max=max(ncon), med_max=max(med), estimates=est, accepted=acc,
                           engaged=eng, not_steady=comp, change=float(np.mean(ch)), change_steady=float(np.mean(chs)))
        check(eng == 0 and comp == 0, '%s: tracking never on (engaged %d, compensated or blend outputs %d)' % (a, eng, comp))
        check(np.mean(ch) <= 1.1 * np.mean(chs), '%s: change between outputs <= Steady + 10 %% (%.2f <= %.2f)' % (a, np.mean(ch), 1.1 * np.mean(chs)))

# ------------------------------------------------------------------ transitions
if 'trans' in args:
    meta = load_meta('trans_neck_air_neck', 3)
    a0, n0 = N1, N1 + NA
    P('transitions neck (0..%d) -> air (%d..%d) -> neck (%d..%d): step per subframe:' % (a0 - 1, a0, n0 - 1, n0, len(meta) - 1))
    P('   ' + ''.join(str(m['step']) for m in meta))
    P('   contact lines: ' + ' '.join(str(m['ncon']) for m in meta))
    P('   accepted:      ' + ''.join(str(m['acc']) for m in meta))
    first_on = next((m['k'] for m in meta if m['step'] < 3), None)
    off_k = next((m['k'] for m in meta if m['k'] >= a0 and m['step'] == 3), None)
    on_k = next((m['k'] for m in meta if m['k'] >= n0 and m['step'] < 3), None)
    full_k = next((m['k'] for m in meta if m['k'] >= n0 and m['step'] == 0), None)
    was_on = any(m['step'] < 3 for m in meta if m['k'] < a0)
    bad_acc = [m['k'] for m in meta if a0 <= m['k'] < n0 + 3 and m['acc']]
    bad_mc = [m['k'] for m in meta if a0 + 3 <= m['k'] < (on_k if on_k is not None else len(meta)) and m['step'] < 3]
    n_off = None if off_k is None else off_k - a0 + 1
    n_on = None if on_k is None else on_k - n0 + 1
    P('   first neck part: first non-Steady output at %s; air from %d: Steady (step 3) at %s -> off in %s subframes; neck again from %d: first non-Steady %s -> on in %s subframes, full at %s'
      % (first_on, a0, off_k, n_off, n0, on_k, n_on, full_k))
    P('   accepted estimates with an air subframe in the pair (subframes %d..%d): %s; compensated or blend outputs in the air after the exit: %s' % (a0, n0 + 2, bad_acc, bad_mc))
    J['trans'] = dict(off=n_off, on=n_on, bad_acc=bad_acc, bad_mc=bad_mc, steps=''.join(str(m['step']) for m in meta))
    check(was_on, 'transitions: tracking on in the first neck part')
    check(n_off is not None and n_off <= 3, 'transitions: off in <= 3 subframes (%s)' % n_off)
    check(n_on is not None and n_on <= 10, 'transitions: on in <= 10 subframes (%s)' % n_on)
    check(not bad_acc and not bad_mc, 'transitions: no output with a wrong shift (no estimate accepted with air, no compensation in the air)')

# ------------------------------------------------------------------ quality / half (lag metrics of trk_fast_metrics.py)
if 'half' in args or 'quality' in args:
    import trk_fast_metrics as tm
    recs = {}
    def rec_of(name):
        if name not in recs:
            fr, z0 = tr.load_rec(name)
            recs[name] = (fr, z0, tm.Rec(fr, z0))
        return recs[name]
    def dumps_native(path_fmt, metafile, S_native, newfmt=True):
        out = {}
        for ln in open(metafile):
            v = ln.split()
            if newfmt:
                k, r, S, B, dz, z0, mc, step = int(v[0]), int(v[1]), int(v[2]), int(v[3]), float(v[4]), float(v[5]), int(v[6]), int(v[7])
                if r != 1: continue
            else:
                k, S, B, dz, z0, mc = int(v[0]), int(v[1]), int(v[2]), float(v[3]), float(v[4]), int(v[5]); step = 0 if mc else 3
            L = np.fromfile(path_fmt % k, np.float32).reshape(S, B)
            pos = np.clip((np.arange(S_native) - 1.0) / 3.0, 0, S - 1)
            i0 = np.minimum(np.floor(pos).astype(int), S - 2); t = (pos - i0)[:, None]
            out[k] = ((L[i0] * (1 - t) + L[i0 + 1] * t).astype(np.float32), mc, step)
        return out

    def lag_half(rec, seq, refs, xmax):
        """lag (mm) of the outputs against the newest warped subframe on the columns x <= xmax (contact half), 2..25 mm"""
        jm = int(np.searchsorted(rec.xg, xmax))
        lg = []
        for i, L in seq:
            if i not in refs: refs[i] = rec.ref(i)
            g = rec.gray(L)[:, :jm]; r_ = refs[i][0][:, :jm]
            lg.append(tm.pkz(tm.g2(g), tm.g2(r_), 2, 25, 4., 1.)[0])
        return lg

if 'half' in args:
    J['half'] = {}
    for name in ('neck', 'vivo'):
        fr, z0, rec = rec_of(name)
        bx = fr[0][1]
        xmax = float(bx[191]) - 1.0
        d = dumps_native(os.path.join(DD, 'half_%s_ax3_%%03d.f32' % name), os.path.join(DD, 'half_%s_ax3_meta.txt' % name), rec.S)
        dfull = dumps_native(os.path.join(DD, '%s_ax3_%%03d.f32' % name), os.path.join(DD, '%s_ax3_meta.txt' % name), rec.S)
        refs = {}
        seq = [(k, d[k][0]) for k in sorted(d) if k >= 5]
        lg = np.abs(lag_half(rec, seq, refs, xmax))
        seqf = [(k, dfull[k][0]) for k in sorted(dfull) if k >= 5]
        lgf = np.abs(lag_half(rec, seqf, refs, xmax))
        meta = load_meta('half_' + name, 3)
        ncomp = sum(d[k][2] == 0 for k in sorted(d) if k >= 5)
        aft = [i for i, (k, _) in enumerate(seq) if any(d[q][2] == 0 for q in d if q <= k)]
        P('half %-5s (beams 192..383 air): contact lines %s; outputs k >= 5: %d, compensated %d; lag on the contact half (x <= %.1f mm) mean %.3f / max %.3f mm '
          '(after the entry %.3f / %.3f); the same record without air %.3f / %.3f' % (
              name, sorted(set(m['ncon'] for m in meta)), len(seq), ncomp, xmax, lg.mean(), lg.max(),
              lg[aft].mean() if aft else -1, lg[aft].max() if aft else -1, lgf.mean(), lgf.max()))
        J['half'][name] = dict(lag_mean=float(lg.mean()), lag_max=float(lg.max()), full_mean=float(lgf.mean()), full_max=float(lgf.max()), comp=int(ncomp), n=len(seq),
                               lag_list=[round(float(x), 3) for x in lg])
        check(lg.mean() <= 0.06 and lg.max() <= 0.20, 'half %s: lag on the contact half <= 0.06 / 0.20 mm (%.3f / %.3f)' % (name, lg.mean(), lg.max()))

if 'quality' in args:
    J['quality'] = {}
    REF = {'neck': (0.015, 0.050, 0.716), 'vivo': (0.021, 0.053, 0.757)}     # results\artus_studio_tracking_latency.md, table of section 4 (ax 3)
    for name in ('neck', 'vivo'):
        fr, z0, rec = rec_of(name)
        d = dumps_native(os.path.join(DD, '%s_ax3_%%03d.f32' % name), os.path.join(DD, '%s_ax3_meta.txt' % name), rec.S)
        d0 = dumps_native(os.path.join(LAT, 'lat_%s_ax3_%%02d.f32' % name), os.path.join(LAT, 'lat_%s_ax3_meta.txt' % name), rec.S, newfmt=False)
        refs = {}
        res = {}
        for tag, dd in (('new', d), ('1cdc1f2', d0)):
            seq = [(k, dd[k][0]) for k in sorted(dd) if k >= 5 and k < len(fr)]
            m, lg, refs = tm.metrics(rec, seq, refs)
            entry = next((k for k in sorted(dd) if dd[k][2] == 0), None)
            after = [k for k in sorted(dd) if entry is not None and k >= entry]
            share = np.mean([dd[k][2] == 0 for k in after]) if after else 0.0
            seqa = [(k, dd[k][0]) for k in after if k >= 5]
            ma, _, refs = tm.metrics(rec, seqa, refs) if len(seqa) > 1 else (dict(lag_mean=-1, lag_max=-1, detail=-1), None, refs)
            res[tag] = (m, ma, share, entry)
            P('%-5s %-8s outputs k >= 5: %d, lag %.3f / %.3f mm, detail %.3f; first compensated output %s, after it: compensated %.1f %% of %d, lag %.3f / %.3f, detail %.3f'
              % (name, tag, m['n'], m['lag_mean'], m['lag_max'], m['detail'], entry, 100 * share, len(after), ma['lag_mean'], ma['lag_max'], ma['detail']))
        mn, ma, share, entry = res['new']; m0, ma0, _, _ = res['1cdc1f2']
        # the same outputs for both (from the first compensated output of the new code): the entry rule (2.4) set aside
        same = {}
        for tag, dd in (('new', d), ('1cdc1f2', d0)):
            sq = [(k, dd[k][0]) for k in sorted(dd) if entry is not None and k >= max(5, entry) and k < len(fr)]
            same[tag], _, refs = tm.metrics(rec, sq, refs)
        sn, s0 = same['new'], same['1cdc1f2']
        P('%-5s the same outputs k >= %s (%d): new lag %.3f / %.3f mm, detail %.4f; 1cdc1f2 lag %.3f / %.3f mm, detail %.4f'
          % (name, entry, sn['n'], sn['lag_mean'], sn['lag_max'], sn['detail'], s0['lag_mean'], s0['lag_max'], s0['detail']))
        J['quality'][name + '_same_outputs'] = dict(k0=entry, new=dict(lag_mean=sn['lag_mean'], lag_max=sn['lag_max'], detail=sn['detail']),
                                                    old=dict(lag_mean=s0['lag_mean'], lag_max=s0['lag_max'], detail=s0['detail']))
        J['quality'][name] = dict(new=dict(lag_mean=mn['lag_mean'], lag_max=mn['lag_max'], detail=mn['detail'], share_after_entry=float(share), entry=entry,
                                           after=dict(lag_mean=ma['lag_mean'], lag_max=ma['lag_max'], detail=ma['detail'])),
                                  old=dict(lag_mean=m0['lag_mean'], lag_max=m0['lag_max'], detail=m0['detail'],
                                           after=dict(lag_mean=ma0['lag_mean'], lag_max=ma0['lag_max'], detail=ma0['detail'])))
        check(mn['lag_mean'] <= m0['lag_mean'] + 1e-9 and mn['lag_max'] <= m0['lag_max'] + 1e-9,
              '%s: lag k >= 5 not worse than 1cdc1f2 (%.3f / %.3f vs %.3f / %.3f)' % (name, mn['lag_mean'], mn['lag_max'], m0['lag_mean'], m0['lag_max']))
        check(mn['detail'] >= m0['detail'] - 1e-9, '%s: detail k >= 5 not worse than 1cdc1f2 (%.3f vs %.3f)' % (name, mn['detail'], m0['detail']))
        check(share >= 0.95, '%s: compensated outputs after the entry >= 95 %% (%.1f %%)' % (name, 100 * share))

# ------------------------------------------------------------------ layers
if 'layers' in args:
    J['layers'] = {}
    for name, vx in LAYER_V.items():
        meta = load_meta(name, 3)
        dts = 3 * DT_NECK
        acc = [m for m in meta if m['acc']]
        obs = [m for m in acc if m['lat']]
        err = [abs(m['px0'] - vx * dts) for m in obs]
        errz = [abs(m['pz0']) for m in acc]
        bad = [m['k'] for m in obs if abs(m['px0'] - vx * dts) > 0.3]
        nobs_err = [abs(m['px0'] - vx * dts) for m in acc if not m['lat']]
        P('%-16s vx %4.0f mm/s (%.3f mm per cycle): accepted %d, lateral observable %d (kx %.4f..%.4f, kx/kz %.2f..%.2f); lateral error when observable max %.3f mm, '
          'errors > 0.3 mm %d; when not observable |px0 - truth| max %.3f mm (px0 = memory decaying to 0); axial |pz0| max %.3f mm; engaged outputs %d' % (
              name, vx, vx * dts, len(acc), len(obs), min(m['kx'] for m in acc) if acc else 0, max(m['kx'] for m in acc) if acc else 0,
              min(m['kx'] / max(m['kz'], 1e-9) for m in acc) if acc else 0, max(m['kx'] / max(m['kz'], 1e-9) for m in acc) if acc else 0,
              max(err) if err else 0, len(bad), max(nobs_err) if nobs_err else 0, max(errz) if errz else 0, sum(m['step'] == 0 for m in meta)))
        J['layers'][name] = dict(accepted=len(acc), observable=len(obs), err_max=max(err) if err else 0.0, bad=len(bad))
        check(not bad, '%s: lateral errors > 0.3 mm while observable = 0 (%d)' % (name, len(bad)))

# ------------------------------------------------------------------ false (rows averaged by 3; trk_latency_checks.py 'false' with the new estimate)
if 'false' in args:
    F = 3
    DZ0 = cm.DZ
    def avg(fr):
        o = []
        for (P_, bx, th, t) in fr:
            S3 = P_.shape[0] // F
            o.append((P_[:S3 * F].reshape(S3, F, P_.shape[1]).astype(np.float64).mean(1).astype(np.float32), bx, th, t))
        return o
    rs = {}
    for name in ('leeds', 'vivo', 'neck'):
        fr, z0 = tr.load_rec(name)
        rs[name] = (avg(fr), z0 + DZ0 * (F - 1) / 2.0)
    rng = np.random.default_rng(20261223)
    acc = {'full': 0, 'track': 0}; tot = {'full': 0, 'track': 0}; maxc = {'full': 0.0, 'track': 0.0}
    mcp = dict(tr.DEFAULTS)
    def mk(P_, bx, th, t):
        key = int(np.floor(np.degrees(th) * 10 + 0.5)) if th >= 0 else -int(np.floor(-np.degrees(th) * 10 + 0.5))
        return dict(P=P_, bx=np.asarray(bx, np.float64), th=th, t=t, key=key)
    def prep(s, g): tr.prep(s, g, cm.OFFSETS, 'corrected', (0.417, 0.05657))
    def st0(slots, track=False, e=None):
        return dict(track=track, est_last=e, est_good=e, nb=3, slots=slots, run=0, run_last=None, lat_conf=None, lat_n=0)
    def pair_test(fr, k, prevP, g):
        P_, bx, th, t = fr[k]
        slots = {}
        for j in range(k - 2, k):
            s = mk(*fr[j]); prep(s, g); slots[s['key']] = s
        s = mk(P_, bx, th, t); prep(s, g)
        p = mk(prevP, bx, th, fr[k - 3][3]); prep(p, g)
        slots[s['key']] = s
        out = [('full', tr.estimate(s, p, g, st0(slots), mcp, t))]
        sp = mk(*fr[k - 1]); pp = mk(*fr[k - 4]); prep(sp, g); prep(pp, g)
        sl2 = {q['key']: q for q in (mk(*fr[k - 3]), mk(*fr[k - 2]), sp)}
        for q in sl2.values():
            if not q.get('img'): prep(q, g)
        et = tr.estimate(sp, pp, g, st0(sl2), mcp, fr[k - 1][3])
        if et['ok']:
            out.append(('track', tr.estimate(s, p, g, st0(slots, True, et), mcp, t)))
        for mode, ee in out:
            tot[mode] += 1; acc[mode] += bool(ee['ok']); maxc[mode] = max(maxc[mode], float(ee['corr']))
    for name, (fr, z0) in rs.items():
        S, B = fr[0][0].shape
        g = tr.Grid(S, B, DZ0 * F, fr[0][1], z0, noise)
        for k in range(4, len(fr)):
            pair_test(fr, k, fr[k - 3][0][:, ::-1].copy(), g)
            lev = float(np.median(fr[k - 3][0][-200 // F:]))
            pair_test(fr, k, (rng.exponential(lev, fr[k - 3][0].shape)).astype(np.float32), g)
        if name in ('leeds', 'vivo'):
            other = rs['vivo' if name == 'leeds' else 'leeds'][0]
            for k in range(4, len(fr)):
                pair_test(fr, k, other[k - 3][0], g)
    n = tot['full'] + tot['track']
    P('False tracking (new estimate, rows averaged by 3): foreign pairs %d (full %d, tracking %d), accepted %d / %d; max corr full %.3f, tracking %.3f'
      % (n, tot['full'], tot['track'], acc['full'], acc['track'], maxc['full'], maxc['track']))
    J['false'] = dict(pairs=n, tot=tot, acc=acc, maxc=maxc)
    check(n >= 200 and acc['full'] + acc['track'] == 0, 'false tracking: never accepted in %d foreign pairs' % n)

P('trk_contact_checks: %s' % ('ALL PASSED' if fails == 0 else 'FAILED %d' % fails))
jf = os.path.join(OUT, 'trk_contact_checks.json')
old = json.load(open(jf)) if os.path.exists(jf) else {}
old.update(J)
json.dump(old, open(jf, 'w'), indent=1, default=str)
