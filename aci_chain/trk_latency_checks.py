# Checks of TASK_artus_studio_tracking_latency.md (section 5) on the C++ dumps of tools\trk_latency (mode dump):
#   results\tracking_latency\dumps\lat_<rec>_ax<1|3>_<k>.f32 + _meta.txt (k, rows, beams, dz, z0 of the first row, compensated)
#   quality  - lag (mean / max, mm) and detail of Tracking on the neck (HILB1, z0 2 mm) and 20.01.41 (vivo), outputs k >= 5,
#              mc_axial_avg 3 and 1 (metrics of trk_fast_metrics.py; the ax 3 output is put on the native rows by linear
#              interpolation: native row i <-> averaged row (i - 1) / 3);
#   screen   - mc_axial_avg 3 vs 1: rms of the gray difference on the screen grid 0.057 mm (1250 x 875 window), 2..35 mm x -13..13 mm;
#   wires    - Leeds at rest (Tracking): -12 dB widths of the wires, axial and lateral, ax 3 vs ax 1;
#   false    - foreign pairs of trk_fast_checks.py 'false' (mirror / noise / other record; full search and tracking) with the
#              rows averaged by 3 (P mean of 3 samples, dz 3 dz, z0 + dz) - the estimate must never be accepted.
# py trk_latency_checks.py [quality] [screen] [wires] [false]   -> results\tracking_latency\trk_latency_checks.txt + .json
import numpy as np, os, sys, json, time
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm, compound_rules as cr, compound_trk as tr
import trk_fast_metrics as tm

OUT = r'C:\rx\results\tracking_latency'
D = os.path.join(OUT, 'dumps')
what = set(sys.argv[1:]) or {'quality', 'screen', 'wires', 'false'}
rep = open(os.path.join(OUT, 'trk_latency_checks.txt'), 'a', encoding='utf-8')
def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()
J = {}; fails = 0
def check(ok, text):
    global fails
    fails += not ok
    P('   %s: %s' % (text, 'OK' if ok else 'FAILED'))
GAIN, DR = 52.0, 68.0
DZ0 = cm.DZ
REF_48 = {'neck': (0.015, 0.050, 0.737), 'vivo': (0.021, 0.053, 0.776)}     # results\artus_studio_tracking_fast.md, lines 53 / 55
P('\n==== trk_latency_checks %s: %s' % (time.strftime('%Y-%m-%d %H:%M:%S'), ' '.join(sorted(what))))

def load_dumps(rec, ax, S_native):
    """{k: (L on the native rows, compensated)}"""
    out = {}
    fn = os.path.join(D, 'lat_%s_ax%d_meta.txt' % (rec, ax))
    for line in open(fn):
        k, S, B, dz, z0, mc = line.split(); k, S, B, mc = int(k), int(S), int(B), int(mc)
        L = np.fromfile(os.path.join(D, 'lat_%s_ax%d_%02d.f32' % (rec, ax, k)), np.float32).reshape(S, B)
        if ax > 1:
            pos = np.clip((np.arange(S_native) - (ax - 1) / 2.0) / ax, 0, S - 1)
            i0 = np.minimum(np.floor(pos).astype(int), S - 2); t = (pos - i0)[:, None]
            L = (L[i0] * (1 - t) + L[i0 + 1] * t).astype(np.float32)
        out[k] = (L, mc)
    return out

recs = {}
def rec_of(name):
    if name not in recs:
        fr, z0 = tr.load_rec(name)
        recs[name] = (fr, z0, tm.Rec(fr, z0))
    return recs[name]

# ------------------------------------------------------------------ quality
if 'quality' in what:
    J['quality'] = {}
    for name in ('neck', 'vivo'):
        fr, z0, rec = rec_of(name)
        refs = {}
        for ax in (1, 3):
            d = load_dumps(name, ax, rec.S)
            seq = [(k, d[k][0]) for k in sorted(d) if k >= 5 and k < len(fr)]
            m, lg, refs = tm.metrics(rec, seq, refs)
            nmc = sum(d[k][1] for k in sorted(d) if k >= 5)
            P('%-5s mc_axial_avg %d: outputs %d (compensated %d), lag %.3f / %.3f mm, detail %.3f, sway %.3f, change %.2f, black %d'
              % (name, ax, m['n'], nmc, m['lag_mean'], m['lag_max'], m['detail'], m['sway_sd'], m['change'], m['black']))
            J['quality']['%s_ax%d' % (name, ax)] = {k: v for k, v in m.items() if not k.endswith('_list')}
        r48 = REF_48[name]; m3 = J['quality']['%s_ax3' % name]
        P('   48bb952 (Python reference, results\\artus_studio_tracking_fast.md): lag %.3f / %.3f mm, detail %.3f' % r48)
        check(m3['lag_mean'] <= 0.06 and m3['lag_max'] <= 0.20, '%s ax 3: lag <= 0.06 / 0.20 mm (%.3f / %.3f)' % (name, m3['lag_mean'], m3['lag_max']))
        check(m3['detail'] >= r48[2] - 0.03, '%s ax 3: detail >= 48bb952 - 0.03 = %.3f (%.3f)' % (name, r48[2] - 0.03, m3['detail']))

# ------------------------------------------------------------------ screen
if 'screen' in what:
    J['screen'] = {}
    for name in ('neck', 'vivo'):
        fr, z0, rec = rec_of(name)
        S, B = rec.S, rec.B
        bx0 = fr[0][1]; step = (bx0[-1] - bx0[0]) / (B - 1)
        PXS = 0.057
        zg = np.arange(0, (S - 1) * DZ0, PXS); xg = bx0.min() + np.arange(0, bx0.max() - bx0.min(), PXS)
        mesh = np.meshgrid(zg / DZ0, (xg - bx0[0]) / step, indexing='ij')
        ox = np.interp(zg / DZ0, np.arange(len(rec.off[0])), rec.off[0])[:, None]
        gray = lambda L: np.clip(np.floor(68.5 + 256.0 / DR * (nd.map_coordinates(L.astype(np.float64), mesh, order=1, mode='nearest') + ox + GAIN - 46.0) + 0.5), 0, 255)
        sl = (slice(int(2 / PXS), int(35 / PXS)), slice(int((-13 - xg[0]) / PXS), int((13 - xg[0]) / PXS)))
        d1, d3 = load_dumps(name, 1, S), load_dumps(name, 3, S)
        rms = []
        for k in sorted(set(d1) & set(d3)):
            if k < 5 or not (d1[k][1] and d3[k][1]): continue
            g1, g3 = gray(d1[k][0]), gray(d3[k][0])
            rms.append(float(np.sqrt(np.mean((g3[sl] - g1[sl]) ** 2))))
        P('%-5s screen grid 0.057 mm, compensated outputs %d: rms gray ax3 - ax1 mean %.2f, max %.2f levels' % (name, len(rms), np.mean(rms), np.max(rms)))
        J['screen'][name] = dict(n=len(rms), mean=float(np.mean(rms)), max=float(np.max(rms)), list=[round(x, 2) for x in rms])
        check(np.mean(rms) <= 2.5, '%s: rms on the screen grid <= 2.5 levels (%.2f)' % (name, np.mean(rms)))

# ------------------------------------------------------------------ wires
def width12(p, px):
    L = p.astype(np.float64) * DR / 256; t = np.linspace(0, len(L) - 1, len(L) * 20); qq = CubicSpline(np.arange(len(L)), L)(t); c = qq.argmax(); l = c; rr = c
    while l > 0 and qq[l] > qq[c] - 12: l -= 1
    while rr < len(qq) - 1 and qq[rr] > qq[c] - 12: rr += 1
    return (rr - l) / 20 * px

for PX in ((0.04, 0.057) if 'wires' in what else ()):
    fr, z0, rec = rec_of('leeds')
    S, B = rec.S, rec.B
    P('-- wires on the grid %.3f mm (%s)' % (PX, 'as trk_fast_checks rest' if PX == 0.04 else 'screen grid: 1250 x 875 window'))
    bx0 = fr[0][1]; step = (bx0[-1] - bx0[0]) / (B - 1)
    zg = np.arange(0, int(S * DZ0 / PX) // 4 * 4) * PX; xg = bx0.min() + np.arange(int((bx0.max() - bx0.min()) / PX) // 4 * 4) * PX
    mesh = np.meshgrid(zg / DZ0, (xg - bx0[0]) / step, indexing='ij')
    ox = np.interp(zg / DZ0, np.arange(len(rec.off[0])), rec.off[0])[:, None]
    gray = lambda L: np.clip(np.floor(68.5 + 256.0 / DR * (nd.map_coordinates(L.astype(np.float64), mesh, order=1, mode='nearest') + ox + GAIN - 46.0) + 0.5), 0, 255).astype(np.uint8)
    G = {}
    for ax in (1, 2, 3):
        d = load_dumps('leeds', ax, S)
        G[ax] = [gray(d[k][0]) for k in sorted(d) if k >= 5]
    im = nd.gaussian_filter(np.mean(G[1], 0).astype(np.float32), 1.1, mode='mirror')
    ix = lambda x: int(round((x - xg[0]) / PX)); iz = lambda z: int(round((z - zg[0]) / PX))
    wires = []
    for zw in (9.4, 14.3, 19.1, 24., 29., 33.9, 38.8, 43.7):
        a = im[iz(zw - 1):iz(zw + 1), ix(-4):ix(4)]; i, j = np.unravel_index(a.argmax(), a.shape); wires.append((float(zg[iz(zw - 1) + i]), float(xg[ix(-4) + j])))
    hw = int(round(1.6 / PX)); hs = int(round(0.4 / PX))     # profile half length 1.6 mm, search 0.4 mm (as 40 / 10 px at 0.04)
    def widths(g, z, x):
        i0, j0 = iz(z), ix(x)
        w = g[i0 - hs:i0 + hs + 1, j0 - hs:j0 + hs + 1].astype(np.float64); a, b = np.unravel_index(w.argmax(), w.shape); i = i0 + a - hs; j = j0 + b - hs
        lat = width12(g[i - 1:i + 2, j - hw:j + hw + 1].mean(0), PX)
        axl = width12(g[i - hw:i + hw + 1, j - 1:j + 2].mean(1), PX)
        return axl, lat
    W = {ax: {round(z, 1): np.mean([widths(g, z, x) for g in G[ax]], 0) for z, x in wires} for ax in (1, 2, 3)}
    d2a = {z: round(float(W[2][z][0] - W[1][z][0]), 4) for z in W[1]}; d2l = {z: round(float(W[2][z][1] - W[1][z][1]), 4) for z in W[1]}
    P('   (for the choice) ax2 - ax1 axial', d2a, 'max %+.3f' % max(d2a.values())); P('   (for the choice) ax2 - ax1 lateral', d2l, 'max %+.3f' % max(d2l.values()))
    da = {z: round(float(W[3][z][0] - W[1][z][0]), 4) for z in W[1]}; dl = {z: round(float(W[3][z][1] - W[1][z][1]), 4) for z in W[1]}
    P('Leeds wires -12 dB widths (mm), outputs %d / %d:' % (len(G[1]), len(G[3])))
    P('   axial   ax1', {z: round(float(v[0]), 3) for z, v in W[1].items()})
    P('   axial   ax3', {z: round(float(v[0]), 3) for z, v in W[3].items()})
    P('   lateral ax1', {z: round(float(v[1]), 3) for z, v in W[1].items()})
    P('   lateral ax3', {z: round(float(v[1]), 3) for z, v in W[3].items()})
    P('   ax3 - ax1 axial', da); P('   ax3 - ax1 lateral', dl)
    check(max(da.values()) <= 0.03, 'Leeds grid %.3f: axial widths ax3 <= ax1 + 0.03 mm (max %+.3f)' % (PX, max(da.values())))
    check(max(dl.values()) <= 0.01, 'Leeds grid %.3f: lateral widths ax3 <= ax1 + 0.01 mm (max %+.3f)' % (PX, max(dl.values())))
    J['wires_%.3f' % PX] = dict(axial1={z: float(v[0]) for z, v in W[1].items()}, axial3={z: float(v[0]) for z, v in W[3].items()},
                      lateral1={z: float(v[1]) for z, v in W[1].items()}, lateral3={z: float(v[1]) for z, v in W[3].items()}, d_axial=da, d_lateral=dl)

# ------------------------------------------------------------------ false (rows averaged by 3)
if 'false' in what:
    F = 3
    cm.DZ = DZ0 * F       # the grid of the compound with mc_axial_avg 3 (compound_trk reads cm.DZ through its arguments / module)
    def avg(fr):
        o = []
        for (P_, bx, th, t) in fr:
            S3 = P_.shape[0] // F
            o.append((P_[:S3 * F].reshape(S3, F, P_.shape[1]).astype(np.float64).mean(1).astype(np.float32), bx, th, t))
        return o
    noise = cm.load_noise(cm.NOISE_FILE)
    rs = {}
    for name in ('leeds', 'vivo', 'neck'):
        fr, z0 = tr.load_rec(name)
        rs[name] = (avg(fr), z0 + DZ0 * (F - 1) / 2.0)
    rng = np.random.default_rng(20261223)
    acc = {'full': 0, 'track': 0}; tot = {'full': 0, 'track': 0}; rows = []; maxc = {'full': 0.0, 'track': 0.0}
    mcp = dict(tr.DEFAULTS)
    def mk(P_, bx, th, t):
        key = int(np.floor(np.degrees(th) * 10 + 0.5)) if th >= 0 else -int(np.floor(-np.degrees(th) * 10 + 0.5))
        return dict(P=P_, bx=np.asarray(bx, np.float64), th=th, t=t, key=key)
    def prep(s, g): tr.prep(s, g, cm.OFFSETS, 'corrected', (0.417, 0.05657))
    def pair_test(kind, fr, k, prevP, g):
        P_, bx, th, t = fr[k]
        slots = {}
        for j in range(k - 2, k):
            s = mk(*fr[j]); prep(s, g); slots[s['key']] = s
        s = mk(P_, bx, th, t); prep(s, g)
        p = mk(prevP, bx, th, fr[k - 3][3]); prep(p, g)
        slots[s['key']] = s
        out = []
        st = dict(track=False, est_last=None, est_good=None, nb=3, slots=slots)
        out.append(('full', tr.estimate(s, p, g, st, mcp, t)))
        sp = mk(*fr[k - 1]); pp = mk(*fr[k - 4]); prep(sp, g); prep(pp, g)
        st2 = dict(track=False, est_last=None, est_good=None, nb=3, slots={q['key']: q for q in (mk(*fr[k - 3]), mk(*fr[k - 2]), sp)})
        for q in st2['slots'].values():
            if not q.get('img'): prep(q, g)
        et = tr.estimate(sp, pp, g, st2, mcp, fr[k - 1][3])
        if et['ok']:
            st3 = dict(track=True, est_last=et, est_good=et, nb=0, slots=slots)
            out.append(('track', tr.estimate(s, p, g, st3, mcp, t)))
        for mode, ee in out:
            tot[mode] += 1; acc[mode] += bool(ee['ok']); maxc[mode] = max(maxc[mode], float(ee['corr']))
            rows.append((kind, k, mode, float(ee['corr']), ee['rc'], bool(ee['ok'])))
    t0 = time.time()
    for name, (fr, z0) in rs.items():
        S, B = fr[0][0].shape
        g = tr.Grid(S, B, cm.DZ, fr[0][1], z0, noise)
        for k in range(4, len(fr)):
            pair_test('mirror', fr, k, fr[k - 3][0][:, ::-1].copy(), g)
            lev = float(np.median(fr[k - 3][0][-200 // F:]))
            pair_test('noise', fr, k, (rng.exponential(lev, fr[k - 3][0].shape)).astype(np.float32), g)
        if name in ('leeds', 'vivo'):
            other = rs['vivo' if name == 'leeds' else 'leeds'][0]
            for k in range(4, len(fr)):
                pair_test('other_record', fr, k, other[k - 3][0], g)
        P('   %s done (%.0f s): full %d of %d accepted, tracking %d of %d' % (name, time.time() - t0, acc['full'], tot['full'], acc['track'], tot['track']))
    n = tot['full'] + tot['track']
    P('False tracking, rows averaged by 3: foreign pairs %d (full search %d, tracking %d): accepted %d / %d; max corr full %.3f, tracking %.3f'
      % (n, tot['full'], tot['track'], acc['full'], acc['track'], maxc['full'], maxc['track']))
    for kind in ('mirror', 'noise', 'other_record'):
        rr = [r for r in rows if r[0] == kind]
        P('   %-12s pairs %3d, accepted %d, corr max %.3f' % (kind, len(rr), sum(r[5] for r in rr), max(r[3] for r in rr) if rr else 0))
    check(n >= 200 and acc['full'] + acc['track'] == 0, 'false tracking (mc_axial_avg 3): never accepted in %d foreign pairs' % n)
    J['false'] = dict(pairs=n, tot=tot, acc=acc, maxc=maxc)
    cm.DZ = DZ0

P('trk_latency_checks: %s' % ('ALL PASSED' if fails == 0 else 'FAILED %d' % fails))
jf = os.path.join(OUT, 'trk_latency_checks.json')
old = json.load(open(jf)) if os.path.exists(jf) else {}
old.update(J)
json.dump(old, open(jf, 'w'), indent=1, default=str)
