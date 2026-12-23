# Checks of compound_trk.py (TASK_artus_studio_tracking_fast.md, section 4) that do not need the program:
#   rest   - Leeds at rest: motion_comp 1 vs 0 (pyramid_db + center), |dL| <= 0.1 dB on >= 99 % of the points (gray 1..254),
#            -12 dB lateral widths of the wires: MC 1 <= MC 0 + 0.03 mm;
#   splice - the record played twice (loop: the last subframe followed by the first one, time stamps continue):
#            subframes after the splice until the output is compensated again (requirement <= 6);
#   false  - foreign pairs (mirrored previous subframe, a subframe of another record, noise "in air"), full search and tracking
#            (the state of a true estimate): the estimate must never be accepted (>= 200 pairs).
# py trk_fast_checks.py [rest] [splice] [false]   -> results\tracking_fast\trk_fast_checks.txt (appended) + .json
import numpy as np, os, sys, json, time
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_rules as cr, compound_trk as tr
OUT = r'C:\rx\results\tracking_fast'
os.makedirs(OUT, exist_ok=True)
what = set(a for a in sys.argv[1:] if ':' not in a) or {'rest', 'splice', 'false'}
for a in sys.argv[1:]:
    if a.startswith('diag:'): tr.DIAG[a[5:]] = True
rep = open(os.path.join(OUT, 'trk_fast_checks.txt'), 'a', encoding='utf-8')
def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()
GAIN, DR, PX = 52.0, 68.0, 0.04
noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
J = {}
fails = 0
def check(ok, text):
    global fails
    fails += not ok
    P('   %s: %s' % (text, 'OK' if ok else 'FAILED'))
P('\n==== trk_fast_checks %s: %s' % (time.strftime('%Y-%m-%d %H:%M:%S'), ' '.join(sorted(what))))

def offs(S, z0):
    return cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, GAIN, z0=z0)

def run_trk(fr, z0, off, mcon, keep=None):
    return tr.run(fr, cm.DZ, cm.OFFSETS, 'pyramid_db', 'center', 1.0, off_x=off[0], off_g=off[1], dr=DR, noise=noise, z0=z0,
                  mc=dict(motion_comp=mcon), keep=keep)[0]

def to_gray(L, ci, cj, off_x):
    Lg = nd.map_coordinates(L.astype(np.float64), np.meshgrid(ci, cj, indexing='ij'), order=1, mode='nearest')
    ox = np.interp(ci, np.arange(len(off_x)), off_x)[:, None]
    return np.clip(np.floor(68.5 + 256.0 / DR * (Lg + ox + GAIN - 46.0) + 0.5), 0, 255).astype(np.uint8)

def wid(g, zg, xg, z, x):
    iz = int(round((z - zg[0]) / PX)); ix = int(round((x - xg[0]) / PX))
    w = g[iz - 10:iz + 11, ix - 10:ix + 11].astype(np.float64); a, b = np.unravel_index(w.argmax(), w.shape); i = iz + a - 10; j = ix + b - 10
    p = g[i - 1:i + 2, j - 40:j + 41].mean(0)
    L = p.astype(np.float64) * DR / 256; t = np.linspace(0, len(L) - 1, len(L) * 20); qq = CubicSpline(np.arange(len(L)), L)(t); c = qq.argmax(); l = c; rr = c
    while l > 0 and qq[l] > qq[c] - 12: l -= 1
    while rr < len(qq) - 1 and qq[rr] > qq[c] - 12: rr += 1
    return (rr - l) / 20 * PX

# ------------------------------------------------------------------ rest
if 'rest' in what:
    fr, z0 = tr.load_rec('leeds')
    S, B = fr[0][0].shape
    off = offs(S, z0)
    t0 = time.time()
    r0 = run_trk(fr, z0, off, 0, keep=set(range(len(fr))))
    r1 = run_trk(fr, z0, off, 1, keep=set(range(len(fr))))
    P('Leeds rest: runs %.0f s' % (time.time() - t0))
    d_all = []; nmc = 0
    bx0 = fr[0][1]; step = (bx0[-1] - bx0[0]) / (B - 1)
    zg = np.arange(0, int(S * cm.DZ / PX) // 4 * 4) * PX; xg = bx0.min() + np.arange(int((bx0.max() - bx0.min()) / PX) // 4 * 4) * PX
    ci = zg / cm.DZ; cj = (xg - bx0[0]) / step
    G0, G1 = [], []
    for i in range(5, len(fr)):
        a, b = r0[i]['Lo'], r1[i]['Lo']
        g = to_gray(a, np.arange(S), np.arange(B), off[0])
        m = (g >= 1) & (g <= 254)
        d_all.append(np.abs(a.astype(np.float64) - b)[m]); nmc += r1[i]['mc'] is True
        G0.append(to_gray(a, ci, cj, off[0])); G1.append(to_gray(b, ci, cj, off[0]))
    d = np.concatenate(d_all); share = float((d <= 0.1).mean())
    P('   MC 1 vs 0, gray 1..254: share |dL| <= 0.1 dB %.4f %%, p99 %.4f dB, max %.3f dB; compensated outputs %d of %d'
      % (100 * share, float(np.percentile(d, 99)), float(d.max()), nmc, len(fr) - 5))
    check(share >= 0.99, 'Leeds rest: |dL| <= 0.1 dB on >= 99 %')
    im = nd.gaussian_filter(np.mean(G0, 0).astype(np.float32), 1.1, mode='mirror')
    ix = lambda x: int(round((x - xg[0]) / PX)); iz = lambda z: int(round((z - zg[0]) / PX))
    wires = []
    for zw in (9.4, 14.3, 19.1, 24., 29., 33.9, 38.8, 43.7):
        a = im[iz(zw - 1):iz(zw + 1), ix(-4):ix(4)]; i, j = np.unravel_index(a.argmax(), a.shape); wires.append((float(zg[iz(zw - 1) + i]), float(xg[ix(-4) + j])))
    W0 = {z: float(np.mean([wid(g, zg, xg, z, x) for g in G0])) for z, x in wires}
    W1 = {z: float(np.mean([wid(g, zg, xg, z, x) for g in G1])) for z, x in wires}
    dw = {round(z, 1): round(W1[z] - W0[z], 4) for z in W0}
    P('   wires -12 dB lateral widths MC0:', {round(z, 1): round(w, 3) for z, w in W0.items()})
    P('   wires -12 dB lateral widths MC1:', {round(z, 1): round(w, 3) for z, w in W1.items()})
    P('   MC1 - MC0:', dw)
    check(max(dw.values()) <= 0.03, 'Leeds rest: wire widths MC1 <= MC0 + 0.03 mm (max %+.3f)' % max(dw.values()))
    J['rest'] = dict(share=share, p99=float(np.percentile(d, 99)), max=float(d.max()), compensated=nmc, widths0=W0, widths1=W1, dw=dw)

# ------------------------------------------------------------------ splice
if 'splice' in what:
    J['splice'] = {}
    for name in ('vivo', 'neck'):
        fr, z0 = tr.load_rec(name)
        dt = fr[1][3] - fr[0][3]
        n = len(fr)
        fr2 = list(fr) + [(P_, bx, th, t + n * dt) for (P_, bx, th, t) in fr]
        S = fr[0][0].shape[0]
        off = offs(S, z0)
        res = run_trk(fr2, z0, off, 1, keep=set())
        seq = ''.join('-' if r is None else ('C' if r['mc'] is True else ('b' if r['mc'] == 'blend' else 'r')) for r in res)
        after = [i for i in range(n, 2 * n) if res[i] is not None and res[i]['mc'] is True]
        rec = (after[0] - n + 1) if after else None       # subframes after the splice (the first spliced one counts 1) until compensated
        P('%s loop splice after subframe %d: outputs %s (C compensated, b blend, r ordinary rule); compensated again at subframe %s after the splice'
          % (name, n - 1, seq, rec))
        modes = ' '.join('%d:%s%s' % (i, (res[i]['est'] or {}).get('mode', '-')[0], '+' if (res[i]['est'] or {}).get('ok') else '') for i in range(n - 2, min(2 * n, n + 10)) if res[i] is not None)
        P('   estimates around the splice (t tracking / f full, + accepted):', modes)
        check(rec is not None and rec <= 6, '%s: recovery after the loop splice <= 6 subframes' % name)
        J['splice'][name] = dict(seq=seq, recovery=rec)

# ------------------------------------------------------------------ false tracking
if 'false' in what:
    recs = {}
    for name in ('leeds', 'vivo', 'neck'):
        fr, z0 = tr.load_rec(name)
        recs[name] = (fr, z0)
    rng = np.random.default_rng(20261223)
    acc = {'full': 0, 'track': 0}; tot = {'full': 0, 'track': 0}; rows = []; maxc = {'full': 0.0, 'track': 0.0}
    mcp = dict(tr.DEFAULTS)
    def mk(P_, bx, th, t):
        key = int(np.floor(np.degrees(th) * 10 + 0.5)) if th >= 0 else -int(np.floor(-np.degrees(th) * 10 + 0.5))
        return dict(P=P_, bx=np.asarray(bx, np.float64), th=th, t=t, key=key)
    def pair_test(kind, fr, z0, k, prevP, g):
        """new = subframe k of fr, previous of its angle replaced by prevP; other angles - the true ones before k"""
        global rows
        P_, bx, th, t = fr[k]
        slots = {}
        for j in range(k - 2, k):
            s = mk(*fr[j]); tr.prep(s, g, cm.OFFSETS, 'corrected', (0.417, 0.05657)); slots[s['key']] = s
        s = mk(P_, bx, th, t); tr.prep(s, g, cm.OFFSETS, 'corrected', (0.417, 0.05657))
        p = mk(prevP, bx, th, fr[k - 3][3]); tr.prep(p, g, cm.OFFSETS, 'corrected', (0.417, 0.05657))
        slots[s['key']] = s
        out = []
        # full search (start / lost)
        st = dict(track=False, est_last=None, est_good=None, nb=3, slots=slots)
        e = tr.estimate(s, p, g, st, mcp, t); out.append(('full', e))
        # tracking with the state of the true estimate of the previous subframe
        sp = mk(*fr[k - 1]); pp = mk(*fr[k - 4]); tr.prep(sp, g, cm.OFFSETS, 'corrected', (0.417, 0.05657)); tr.prep(pp, g, cm.OFFSETS, 'corrected', (0.417, 0.05657))
        st2 = dict(track=False, est_last=None, est_good=None, nb=3, slots={q['key']: q for q in (mk(*fr[k - 3]), mk(*fr[k - 2]), sp)})
        for q in st2['slots'].values():
            if not q.get('img'): tr.prep(q, g, cm.OFFSETS, 'corrected', (0.417, 0.05657))
        et = tr.estimate(sp, pp, g, st2, mcp, fr[k - 1][3])
        if et['ok']:
            st3 = dict(track=True, est_last=et, est_good=et, nb=0, slots=slots)
            e2 = tr.estimate(s, p, g, st3, mcp, t); out.append(('track', e2))
        for mode, ee in out:
            tot[mode] += 1; acc[mode] += bool(ee['ok']); maxc[mode] = max(maxc[mode], float(ee['corr']))
            rows.append((kind, k, mode, float(ee['corr']), ee['rc'], bool(ee['ok'])))
    t0 = time.time()
    for name, (fr, z0) in recs.items():
        S, B = fr[0][0].shape
        g = tr.Grid(S, B, cm.DZ, fr[0][1], z0, noise)
        for k in range(4, len(fr)):
            # 1) mirrored previous subframe of the angle
            pair_test('mirror', fr, z0, k, fr[k - 3][0][:, ::-1].copy(), g)
            # 2) noise in air: exponential intensity at the noise level of the record (bottom rows), new real vs previous noise
            lev = float(np.median(fr[k - 3][0][-200:]))
            pair_test('noise', fr, z0, k, (rng.exponential(lev, fr[k - 3][0].shape)).astype(np.float32), g)
        if name in ('leeds', 'vivo'):
            other = recs['vivo' if name == 'leeds' else 'leeds'][0]
            for k in range(4, len(fr)):
                # 3) another record: the previous subframe of the angle from the other record (the same geometry, 2595 x 384)
                j = k - 3
                pair_test('other_record', fr, z0, k, other[j][0], g)
        P('   %s done (%.0f s): full %d of %d accepted, tracking %d of %d' % (name, time.time() - t0, acc['full'], tot['full'], acc['track'], tot['track']))
    n = tot['full'] + tot['track']
    P('False tracking: foreign pairs %d (full search %d, tracking %d): accepted %d / %d; max corr full %.3f, tracking %.3f'
      % (n, tot['full'], tot['track'], acc['full'], acc['track'], maxc['full'], maxc['track']))
    for kind in ('mirror', 'noise', 'other_record'):
        rr = [r for r in rows if r[0] == kind]
        P('   %-12s pairs %3d, accepted %d, corr max %.3f, rc max %s' % (kind, len(rr), sum(r[5] for r in rr), max(r[3] for r in rr) if rr else 0,
          ('%.3f' % max(r[4] for r in rr if r[4] is not None)) if any(r[4] is not None for r in rr) else '-'))
    check(n >= 200 and acc['full'] + acc['track'] == 0, 'false tracking: never accepted in >= 200 foreign pairs')
    J['false'] = dict(pairs=n, tot=tot, acc=acc, maxc=maxc, rows=rows)

P('trk_fast_checks: %s' % ('ALL PASSED' if fails == 0 else 'FAILED %d' % fails))
jf = os.path.join(OUT, 'trk_fast_checks.json')
old = json.load(open(jf)) if os.path.exists(jf) else {}
old.update(J)
json.dump(old, open(jf, 'w'), indent=1, default=str)
