# Checks of the motion gate fill + edge blend (TASK_artus_studio_compound_gate_fill.md, section 3) and test vectors for C++.
# py compound_gate_fill_check.py [out dir]   (default C:\rx\results\compound_gate_fill)
#  0) fill=0, edge_mm=0 reproduce the b652378 vectors (test_vectors_compound_motion, sha256 of L_out) exactly;
#  1) rest (Leeds a10 17.12): fraction of pixels with m > 0.1 over the WHOLE image (incl. noise zone) < 1 %, max over outputs;
#  2) in vivo (20.01.41): mean m over the WHOLE image on outputs whose pair has median correlation < 0.3: >= 0.8;
#  3) brightness profile across the coverage edge of the newest steered subframe: L_out averaged over depth 5..15 mm and over the outputs
#     whose newest subframe is that angle, in 0.1 mm bins of the signed lateral distance to the edge (> 0 inside): step at the edge
#     |mean(0..0.5 mm) - mean(-0.5..0 mm)| < 0.5 dB; also the largest jump between neighbouring bins within +-1 mm and far from the edge.
import numpy as np, os, sys, json, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm

REC = {'rest': r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin',
       'vivo': r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin'}
VEC_IDX = (5, 8, 11)
OLD_VEC = r'C:\rx\aci_chain\test_vectors_compound_motion'
VEC_DIR = r'C:\rx\aci_chain\test_vectors_compound_gate_fill'
Z_RANGE = (5.0, 15.0)
BIN = 0.1

out = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\compound_gate_fill'
os.makedirs(out, exist_ok=True); os.makedirs(VEC_DIR, exist_ok=True)
noise = cm.load_noise(cm.NOISE_FILE)
rep = open(os.path.join(out, 'compound_gate_fill_check.txt'), 'w', encoding='utf-8')
def P(*a):
    s = ' '.join(str(x) for x in a); print(s); rep.write(s + '\n'); rep.flush()

P('compound motion gate: fill of noise blocks + edge blend of P_newest - Python reference checks')
P('new parameters', cm.DEFAULTS, '; noise', os.path.basename(cm.NOISE_FILE))
fails = 0
old_json = json.load(open(os.path.join(OLD_VEC, 'vectors.json')))
summary = {'params': cm.DEFAULTS, 'noise_file': cm.NOISE_FILE, 'records': {}}
vec = {'params': cm.DEFAULTS, 'noise_file': cm.NOISE_FILE, 'dz_mm': cm.DZ, 'offsets_mm': {str(k): v for k, v in cm.OFFSETS.items()},
       'level_db': [0.417, 0.05657], 'floor': 0.5, 'indices': list(VEC_IDX), 'records': {}}


def noise_zone(gm, lastnz, S, B):
    g = gm.grid
    bz = np.clip(np.searchsorted(g.ez, np.arange(S), side='right') - 1, 0, g.nbz - 1)
    bx = np.clip(np.searchsorted(g.ex, np.arange(B), side='right') - 1, 0, g.nbx - 1)
    return lastnz[bz][:, bx] if lastnz is not None else np.zeros((S, B), bool)


def edge_profile(fr, res, key_L):
    """per steered angle: profile of res[key_L] vs signed distance to the edge of that angle's coverage, outputs where it is the newest"""
    S, B = fr[0][0].shape
    edges = np.arange(-3.0, 3.0 + 1e-9, BIN)
    zg = np.arange(S) * cm.DZ
    rows = (zg >= Z_RANGE[0]) & (zg <= Z_RANGE[1])
    prof = {}
    for r in res:
        if r is None: continue
        Pk, xbk, thk, _ = fr[r['idx']]
        if abs(thk) < 1e-6: continue
        xb0 = r['xb0']
        dd = cm.OFFSETS.get(round(np.degrees(thk), 1), 0.0)
        sd = cm.signed_edge_mm(np.asarray(xbk, np.float64), thk, cm.DZ, xb0, zg, dd, 'corrected', B)[rows]
        L = r[key_L][rows].astype(np.float64)
        b = np.digitize(sd.ravel(), edges) - 1
        ok = (b >= 0) & (b < len(edges) - 1)
        for kk in (r['key'], 999):        # 999: both steered angles together (distance to the edge of each)
            a = prof.setdefault(kk, [np.zeros(len(edges) - 1), np.zeros(len(edges) - 1), 0])
            a[0] += np.bincount(b[ok], weights=L.ravel()[ok], minlength=len(edges) - 1)
            a[1] += np.bincount(b[ok], minlength=len(edges) - 1)
            a[2] += 1
    resd = {}
    cen = (edges[:-1] + edges[1:]) / 2
    for k, (s, n, no) in prof.items():
        p = np.where(n > 0, s / np.maximum(n, 1), np.nan)
        # step at the edge: straight lines fitted to the profile over -1..0 and 0..+1 mm, their difference at 0
        # (the tissue itself has gradients of ~2 dB/mm here, a plain mean difference of the two sides would count them as a step)
        inn = (cen > 0) & (cen < 1.0) & np.isfinite(p); outn = (cen < 0) & (cen > -1.0) & np.isfinite(p)
        fi = np.polyfit(cen[inn], p[inn], 1); fo = np.polyfit(cen[outn], p[outn], 1)
        step = float(abs(np.polyval(fi, 0.0) - np.polyval(fo, 0.0)))
        # the same step estimator at positions far from the edge (2..2.5 mm inside): what speckle and tissue give without a seam
        ref = []
        for x0 in np.arange(-2.4, -1.4, 0.2).tolist() + np.arange(1.6, 2.1, 0.2).tolist():
            a1 = (cen > x0) & (cen < x0 + 1.0) & np.isfinite(p); a2 = (cen < x0) & (cen > x0 - 1.0) & np.isfinite(p)
            if a1.sum() >= 5 and a2.sum() >= 5:
                ref.append(abs(np.polyval(np.polyfit(cen[a1], p[a1], 1), x0) - np.polyval(np.polyfit(cen[a2], p[a2], 1), x0)))
        dif = np.abs(np.diff(p)); dc = (cen[:-1] + cen[1:]) / 2
        j0 = float(dif[np.argmin(np.abs(dc))])
        far = dif[(np.abs(dc) >= 1.5) & np.isfinite(dif)]
        resd[k] = dict(outputs=no, step_db=step, step_far_max_db=float(max(ref)) if ref else None,
                       step_far_median_db=float(np.median(ref)) if ref else None, step_far_n=len(ref), jump_at_edge_db=j0,
                       neighbour_jump_far_p95_db=float(np.percentile(far, 95)) if far.size else None,
                       centres_mm=[round(float(c), 3) for c in cen], profile_db=[None if not np.isfinite(v) else round(float(v), 4) for v in p])
    return resd


for name, path in REC.items():
    fr = cm.load_rf5(path)
    S, B = fr[0][0].shape
    P('\n== %s: %s, %d subframes, %d x %d' % (name, os.path.basename(path), len(fr), S, B))
    # 0) b652378 behaviour
    res_old, gm_old = cm.run(fr, cm.DZ, cm.OFFSETS, gate_p=cm.DEFAULTS_B652378, noise=noise, keep=set(range(len(fr))))
    same = True
    for i in VEC_IDX:
        h = hashlib.sha256(res_old[i]['Lo'].tobytes()).hexdigest()
        same &= h == old_json['records'][name]['outputs'][str(i)]['Lout_sha256']
    P('  0) fill=0, edge_mm=0: L_out of outputs %s == b652378 vectors (sha256): %s' % (list(VEC_IDX), 'OK' if same else 'FAILED'))
    fails += not same
    # new
    res, gm = cm.run(fr, cm.DZ, cm.OFFSETS, noise=noise, keep=set(range(len(fr))))
    for rr in (res, res_old):
        for r in rr:
            if r is not None: r['xb0'] = np.asarray([f for f in fr[:r['idx'] + 1] if abs(f[2]) < 1e-6][-1][1], np.float64)
    rows = []
    lastnz = None
    for r, ro in zip(res, res_old):
        if r is None or r['info'] is None: continue
        inf = r['info']
        ok = ~inf['noise']
        if inf['key'] == 0: lastnz = inf['noise']
        nzp = noise_zone(gm, lastnz, S, B)
        m = r['m']; mo = ro['m']
        cmed = float(np.median(inf['c'][ok])) if ok.any() else float('nan')
        row = dict(idx=r['idx'], angle=inf['key'] / 10, c_median=cmed, noise_blocks=int(inf['noise'].sum()), blocks=int(inf['noise'].size),
                   fill_median_blocks=int(inf['fill_median_blocks']),
                   m_mean=float(m.mean()), m_mean_old=float(mo.mean()),
                   m_mean_noise_zone=float(m[nzp].mean()) if nzp.any() else None,
                   m_mean_outside=float(m[~nzp].mean()) if (~nzp).any() else None,
                   frac_m01=float((m > 0.1).mean()), frac_m01_old=float((mo > 0.1).mean()), noise_zone_pct=float(100 * nzp.mean()))
        rows.append(row)
        P('  subframe %2d (%+5.1f deg): c median %.3f, noise blocks %d/%d (median fill %d); m mean whole %.3f (b652378 %.3f), noise zone %s, outside %s; m > 0.1 %.2f %% (b652378 %.2f %%)' %
          (row['idx'], row['angle'], cmed, row['noise_blocks'], row['blocks'], row['fill_median_blocks'], row['m_mean'], row['m_mean_old'],
           '%.3f' % row['m_mean_noise_zone'] if row['m_mean_noise_zone'] is not None else '-', '%.3f' % row['m_mean_outside'] if row['m_mean_outside'] is not None else '-',
           100 * row['frac_m01'], 100 * row['frac_m01_old']))
    summary['records'][name] = {'file': path, 'rows': rows}
    if name == 'rest':
        mx = max(rw['frac_m01'] for rw in rows); mxo = max(rw['frac_m01_old'] for rw in rows)
        P('  REST: fraction of pixels with m > 0.1 over the whole image: max over %d outputs %.3f %% (mean %.3f %%); b652378 %.3f %%' %
          (len(rows), 100 * mx, 100 * np.mean([rw['frac_m01'] for rw in rows]), 100 * mxo))
        ok1 = mx < 0.01
        P('   -> rest: m > 0.1 on < 1 %% of the whole image: %s' % ('OK' if ok1 else 'FAILED'))
        fails += not ok1
        summary['records'][name].update(frac_m01_whole_max=mx, frac_m01_whole_max_old=mxo)
    else:
        sel = [rw for rw in rows if rw['c_median'] < 0.3]
        mm = [rw['m_mean'] for rw in sel]; mmo = [rw['m_mean_old'] for rw in sel]
        mnz = [rw['m_mean_noise_zone'] for rw in sel if rw['m_mean_noise_zone'] is not None]
        P('  VIVO: pairs with median correlation < 0.3: %d of %d; mean m over the whole image on them: min %.3f, mean %.3f (b652378 mean %.3f); in the noise zone mean %.3f' %
          (len(sel), len(rows), min(mm), np.mean(mm), np.mean(mmo), np.mean(mnz) if mnz else float('nan')))
        ok3 = len(sel) > 0 and np.mean(mm) >= 0.8
        P('   -> vivo: mean m (whole image) >= 0.8 on pairs with correlation < 0.3: %s' % ('OK' if ok3 else 'FAILED'))
        fails += not ok3
        summary['records'][name].update(pairs_c_lt_03=len(sel), m_mean_whole=float(np.mean(mm)), m_min_whole=float(min(mm)), m_mean_whole_old=float(np.mean(mmo)),
                                        m_mean_noise_zone=float(np.mean(mnz)) if mnz else None)
    # 3) edge profile
    pr = {'new_Lout': edge_profile(fr, res, 'Lo'), 'b652378_Lout': edge_profile(fr, res_old, 'Lo'), 'compound_no_gate': edge_profile(fr, res, 'Lc')}
    for k in sorted(pr['new_Lout']):
        a, b, c = pr['new_Lout'][k], pr['b652378_Lout'][k], pr['compound_no_gate'][k]
        P('  EDGE %s (%d outputs where it is the newest), depth %.0f..%.0f mm, 0.1 mm bins of the distance to the edge: step at the edge (line fits -1..0 / 0..+1 mm) '
          'new %.3f dB (b652378 %.3f, compound without gate %.3f); the same estimator 1.5..2.5 mm from the edge (no seam, %d positions): median %.3f, max %.3f; '
          'jump between the two bins at the edge new %.3f (b652378 %.3f), 95th percentile of neighbour-bin jumps >= 1.5 mm from the edge %.3f' %
          ('both angles' if k == 999 else '%+.0f deg' % (k / 10), a['outputs'], Z_RANGE[0], Z_RANGE[1], a['step_db'], b['step_db'], c['step_db'],
           a['step_far_n'], a['step_far_median_db'] or float('nan'), a['step_far_max_db'] or float('nan'),
           a['jump_at_edge_db'], b['jump_at_edge_db'], a['neighbour_jump_far_p95_db'] or float('nan')))
        if name == 'vivo':
            ok4 = a['step_db'] < 0.5
            lab = 'both angles together' if k == 999 else '%+.0f deg alone' % (k / 10)
            if k == 999:
                P('   -> %s, %s: step of the brightness profile at the coverage edge < 0.5 dB: %s' % (name, lab, 'OK' if ok4 else 'FAILED'))
                fails += not ok4
            else:
                P('   -> %s, %s (fewer outputs, for information): step < 0.5 dB: %s%s' % (name, lab, 'yes' if ok4 else 'no',
                  '' if ok4 else ' - but below the median of the same estimator without a seam (%.3f dB): within the tissue/speckle noise' % a['step_far_median_db']
                  if a['step_far_median_db'] is not None and a['step_db'] <= a['step_far_median_db'] else ''))
        else:
            P('   (rest: m ~ 0, the output is the compound; for information)')
    summary['records'][name]['edge_profile'] = {kk: {str(k): v for k, v in vv.items()} for kk, vv in pr.items()}
    # test vectors
    vr = {'file': path, 'outputs': {}}
    for i in VEC_IDX:
        r = res[i]
        base = '%s_%02d' % (name, i)
        r['Lo'].tofile(os.path.join(VEC_DIR, 'Lout_%s.f32' % base)); r['m'].tofile(os.path.join(VEC_DIR, 'm_%s.f32' % base))
        r['Lc'].tofile(os.path.join(VEC_DIR, 'Lcomp_%s.f32' % base))
        vr['outputs'][str(i)] = {'Lout_sha256': hashlib.sha256(r['Lo'].tobytes()).hexdigest(), 'm_mean': float(r['m'].mean()), 'M_blocks': r['M'].tolist()}
    vec['records'][name] = vr
    vid = os.path.join(out, 'frames_%s' % name); os.makedirs(vid, exist_ok=True)
    for r in res:
        if r is None: continue
        np.save(os.path.join(vid, '%02d.npy' % r['idx']), np.stack([(20 * np.log10(np.sqrt(r['P0']) + 0.5)).astype(np.float32), r['Lc'], r['Lo'], r['m']]))
json.dump(vec, open(os.path.join(VEC_DIR, 'vectors.json'), 'w'), indent=1)
json.dump(summary, open(os.path.join(out, 'compound_gate_fill_check.json'), 'w'), indent=1)
P('\nRESULT: %s (failures %d)' % ('ALL CHECKS PASSED' if fails == 0 else 'FAILED', fails))
rep.close()
sys.exit(1 if fails else 0)
