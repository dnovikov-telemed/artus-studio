# Checks of the compound motion gate reference (TASK_artus_studio_compound_motion_gate.md, section 3) and test vectors for C++.
# py compound_motion_check.py [out dir]   (default C:\rx\results\compound_motion)
import numpy as np, os, sys, json, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm

REC = {'rest': r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin',
       'vivo': r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin'}
VEC_IDX = (5, 8, 11)          # 3 triples: outputs after subframes 5, 8, 11 (rolling buffer from subframe 0)
VEC_DIR = r'C:\rx\aci_chain\test_vectors_compound_motion'

out = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\compound_motion'
os.makedirs(out, exist_ok=True); os.makedirs(VEC_DIR, exist_ok=True)
noise = cm.load_noise(cm.NOISE_FILE)
rep = open(os.path.join(out, 'compound_motion_check.txt'), 'w', encoding='utf-8')
def P(*a):
    s = ' '.join(str(x) for x in a); print(s); rep.write(s + '\n'); rep.flush()

P('compound motion gate - Python reference checks; parameters', cm.DEFAULTS, '; noise', os.path.basename(cm.NOISE_FILE))
fails = 0
summary = {'params': cm.DEFAULTS, 'noise_file': cm.NOISE_FILE, 'records': {}}
vec = {'params': cm.DEFAULTS, 'noise_file': cm.NOISE_FILE, 'dz_mm': cm.DZ, 'offsets_mm': {str(k): v for k, v in cm.OFFSETS.items()},
       'level_db': [0.417, 0.05657], 'floor': 0.5, 'indices': list(VEC_IDX), 'records': {}}
for name, path in REC.items():
    fr = cm.load_rf5(path)
    P('\n== %s: %s, %d subframes, %d x %d, angles %s' % (name, os.path.basename(path), len(fr), fr[0][0].shape[0], fr[0][0].shape[1],
      ' '.join('%+.1f' % np.degrees(f[2]) for f in fr[:3])))
    res, gm = cm.run(fr, cm.DZ, cm.OFFSETS, noise=noise, keep=set(range(len(fr))))
    rows = []
    lastnz0 = None
    for r in res:
        if r is None: continue
        inf = r['info']
        if inf is None: continue
        ok = ~inf['noise']
        cmed = float(np.median(inf['c'][ok])) if ok.any() else float('nan')
        # noise zone in pixels: blocks of the last 0 deg subframe flagged as noise (nearest block of the 0 deg grid)
        S, B = r['m'].shape
        g = gm.grid
        bz = np.clip(np.searchsorted(g.ez, np.arange(S), side='right') - 1, 0, g.nbz - 1)
        bx = np.clip(np.searchsorted(g.ex, np.arange(B), side='right') - 1, 0, g.nbx - 1)
        if inf['key'] == 0: lastnz0 = inf['noise']
        nzp = lastnz0[bz][:, bx] if lastnz0 is not None else np.zeros((S, B), bool)
        m = r['m']
        m_out = float(m[~nzp].mean()) if (~nzp).any() else 0.0
        dl = np.abs(r['Lo'].astype(np.float64) - r['Lc'])
        row = dict(idx=r['idx'], angle=inf['key'] / 10, c_median=cmed, c_p5=float(np.percentile(inf['c'][ok], 5)) if ok.any() else None,
                   c_p95=float(np.percentile(inf['c'][ok], 95)) if ok.any() else None,
                   noise_blocks=int(inf['noise'].sum()), blocks=int(inf['noise'].size),
                   m_raw_mean=float(inf['m_raw'][ok].mean()) if ok.any() else 0.0, m_mean=float(m.mean()), m_mean_outside_noise=m_out,
                   noise_zone_pct=float(100 * nzp.mean()),
                   frac_m01=float((m > 0.1).mean()), dl_max_m0=float(dl[m == 0].max()) if (m == 0).any() else None, frac_m0=float((m == 0).mean()))
        rows.append(row)
        P('  subframe %2d (%+5.1f deg): c median %.3f p5 %s p95 %s (noise blocks %d/%d); m_raw mean %.3f; pixel m mean %.3f (outside noise zone %.3f, zone %.1f %%), m > 0.1 %.2f %%, m = 0 %.1f %%; max |dL| where m = 0: %s dB' %
          (row['idx'], row['angle'], cmed, '%.3f' % row['c_p5'] if row['c_p5'] is not None else '-', '%.3f' % row['c_p95'] if row['c_p95'] is not None else '-',
           row['noise_blocks'], row['blocks'], row['m_raw_mean'], row['m_mean'], m_out, row['noise_zone_pct'], 100 * row['frac_m01'], 100 * row['frac_m0'], '%.4f' % row['dl_max_m0'] if row['dl_max_m0'] is not None else '-'))
    # pixel fraction m > 0.1 outside the noise zone: noise zone = pixels whose 0 deg block (of the last 0 deg update) is noise
    summary['records'][name] = {'file': path, 'rows': rows}
    if name == 'rest':
        fr01 = []
        lastnz = None
        for r in res:
            if r is None or r['info'] is None: continue
            if r['info']['key'] == 0: lastnz = r['info']['noise']
            if lastnz is None: continue
            g = gm.grid; S, B = r['m'].shape
            bz = np.clip(np.searchsorted(g.ez, np.arange(S), side='right') - 1, 0, g.nbz - 1)
            bx = np.clip(np.searchsorted(g.ex, np.arange(B), side='right') - 1, 0, g.nbx - 1)
            nzp = lastnz[bz][:, bx]
            mm = r['m'][~nzp]
            fr01.append(float((mm > 0.1).mean()) if mm.size else 0.0)
        mx01 = max(fr01) if fr01 else 1.0
        dlm = max(rw['dl_max_m0'] for rw in rows if rw['dl_max_m0'] is not None)
        P('  REST: fraction of pixels with m > 0.1 outside the noise zone: max over outputs %.3f %% (mean %.3f %%), outputs %d' % (100 * mx01, 100 * np.mean(fr01), len(fr01)))
        P('  REST: max |L_gate - L_compound| where m = 0: %.6f dB' % dlm)
        ok1 = mx01 < 0.01; ok2 = dlm <= 0.1
        P('   -> rest: m > 0.1 on < 1 %% of pixels outside noise: %s' % ('OK' if ok1 else 'FAILED'))
        P('   -> rest: output = compound without gate (max |dL| <= 0.1 dB where m = 0): %s' % ('OK' if ok2 else 'FAILED'))
        fails += (not ok1) + (not ok2)
        summary['records'][name].update(frac_m01_outside_noise_max=mx01, frac_m01_outside_noise_mean=float(np.mean(fr01)), dl_max_m0=dlm)
    else:
        sel = [rw for rw in rows if rw['c_median'] < 0.3]
        mm = [rw['m_mean_outside_noise'] for rw in sel]
        P('  VIVO: pairs with median correlation < 0.3: %d of %d; pixel m mean outside the noise zone on them: min %.3f, mean %.3f (whole image incl. noise zone: mean %.3f)' %
          (len(sel), len(rows), min(mm) if mm else float('nan'), np.mean(mm) if mm else float('nan'), np.mean([rw['m_mean'] for rw in sel]) if sel else float('nan')))
        ok3 = len(sel) > 0 and np.mean(mm) >= 0.8
        P('   -> vivo: mean m >= 0.8 on pairs with correlation < 0.3: %s' % ('OK' if ok3 else 'FAILED'))
        fails += (not ok3)
        summary['records'][name].update(pairs_c_lt_03=len(sel), m_mean_on_them=float(np.mean(mm)) if mm else None, m_min_on_them=float(min(mm)) if mm else None)
    # test vectors (3 triples)
    vr = {'file': path, 'outputs': {}}
    for i in VEC_IDX:
        r = res[i]
        base = '%s_%02d' % (name, i)
        r['Lo'].tofile(os.path.join(VEC_DIR, 'Lout_%s.f32' % base)); r['m'].tofile(os.path.join(VEC_DIR, 'm_%s.f32' % base))
        r['Lc'].tofile(os.path.join(VEC_DIR, 'Lcomp_%s.f32' % base))
        vr['outputs'][str(i)] = {'Lout_sha256': hashlib.sha256(r['Lo'].tobytes()).hexdigest(), 'm_mean': float(r['m'].mean()), 'M_blocks': r['M'].tolist()}
    vec['records'][name] = vr
    # arrays for the video (L of the newest 0 deg subframe, compound without gate, with gate, m)
    vid = os.path.join(out, 'frames_%s' % name); os.makedirs(vid, exist_ok=True)
    for r in res:   # Lc = compound without the gate (the same compound, P_compound)
        if r is None: continue
        np.save(os.path.join(vid, '%02d.npy' % r['idx']), np.stack([(20 * np.log10(np.sqrt(r['P0']) + 0.5)).astype(np.float32), r['Lc'], r['Lo'], r['m']]))
json.dump(vec, open(os.path.join(VEC_DIR, 'vectors.json'), 'w'), indent=1)
json.dump(summary, open(os.path.join(out, 'compound_motion_check.json'), 'w'), indent=1)
P('\nRESULT: %s (failures %d)' % ('ALL CHECKS PASSED' if fails == 0 else 'FAILED', fails))
rep.close()
sys.exit(1 if fails else 0)
