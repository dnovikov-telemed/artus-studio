# Checks of the compound rules (TASK_artus_studio_compound_rules.md, section 3) with the Python reference compound_rules.py,
# test vectors for C++ (tools\compound_test) and frames for the video.
# py compound_rules_check.py [out dir]   (default C:\rx\results\compound_rules)
#  1) rule = mean, gate_target = newest, gate_max = 1: L_out == test_vectors_compound_gate_fill (sha256, commit 35b63ed) on both recordings;
#  3) metrics as recordings\COMP1\analysis_20261221_three_rules\an.py (Gain 52, DR 68, no FA / LCC, 0.04 mm grid, outputs 5..19);
#  4) Leeds: lateral -12 dB width of the wires, pyramid_db <= mean + 0.03 mm at 9..44 mm.
import numpy as np, os, sys, json, hashlib, time
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr
import aci_chain as ac

REC = {'leeds': r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin',
       'vivo': r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin'}
OLD_VEC = r'C:\rx\aci_chain\test_vectors_compound_gate_fill'
VEC_DIR = r'C:\rx\aci_chain\test_vectors_compound_rules'
VEC_IDX = (5, 8, 11, 19)
GAIN, DR = 52.0, 68.0
PX = 0.04
FIRST = 5
CONFIGS = [('newest', 'mean', 'newest', 1.0), ('sdk', 'sdk_pyramid', 'newest', 1.0), ('pdb_center', 'pyramid_db', 'center', 1.0),
           ('mean_center', 'mean', 'center', 1.0), ('pdb_newest', 'pyramid_db', 'newest', 1.0)]

out = sys.argv[1] if len(sys.argv) > 1 else r'C:\rx\results\compound_rules'
os.makedirs(out, exist_ok=True); os.makedirs(VEC_DIR, exist_ok=True)
rep = open(os.path.join(out, 'compound_rules_check.txt'), 'w', encoding='utf-8')
def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()

noise = cm.load_noise(cm.NOISE_FILE)
calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)     # z_mm,dB CSV with '#' / 'z_mm' header lines
fails = 0
old = json.load(open(os.path.join(OLD_VEC, 'vectors.json')))
vec = {'gain': GAIN, 'dr': DR, 'calib': cr.CALIB_FILE, 'target': cr.TARGET_FILE, 'noise': cm.NOISE_FILE, 'noise_margin_db': 10,
       'indices': list(VEC_IDX), 'configs': {c[0]: dict(rule=c[1], gate_target=c[2], gate_max=c[3]) for c in CONFIGS}, 'records': {}}
P('compound rules - Python reference checks (compound_rules.py, compound_pyramid.py)')
P('Gain %g, DR %g, TGC 0, P_use = max(P_cal, N + 10 dB); calib %s; target %s; noise %s' % (GAIN, DR, cr.CALIB_FILE, cr.TARGET_FILE, cm.NOISE_FILE))
results = {}
for name, path in REC.items():
    fr = cm.load_rf5(path)
    S, B = fr[0][0].shape
    off_x, off_g = cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, GAIN)
    off_x.tofile(os.path.join(VEC_DIR, 'offx_%s.f64' % name)); off_g.tofile(os.path.join(VEC_DIR, 'offg_%s.f64' % name))
    P('\n== %s: %s, %d subframes, %d x %d' % (name, os.path.basename(path), len(fr), S, B))
    R = {}
    vr = {'file': path, 'outputs': {}}
    for tag, rule, tgt, gmax in CONFIGS:
        t0 = time.time()
        res, _ = cr.run(fr, cm.DZ, cm.OFFSETS, rule, tgt, gmax, off_x=off_x, off_g=off_g, dr=DR, noise=noise, keep=set(range(len(fr))))
        R[tag] = res
        P('  %-11s rule %-11s target %-6s gate_max %.1f: %d outputs, %.1f s' % (tag, rule, tgt, gmax, sum(r is not None for r in res), time.time() - t0))
        for i in VEC_IDX:
            r = res[i]
            r['Lo'].tofile(os.path.join(VEC_DIR, 'Lout_%s_%s_%02d.f32' % (tag, name, i)))
            vr['outputs']['%s_%02d' % (tag, i)] = hashlib.sha256(r['Lo'].tobytes()).hexdigest()
    vec['records'][name] = vr
    # 1) mean + newest = gate_fill vectors
    oname = {'leeds': 'rest', 'vivo': 'vivo'}[name]
    same = all(hashlib.sha256(R['newest'][i]['Lo'].tobytes()).hexdigest() == old['records'][oname]['outputs'][str(i)]['Lout_sha256'] for i in (5, 8, 11))
    P('  1) rule mean, target newest, gate_max 1: L_out of outputs 5, 8, 11 == test_vectors_compound_gate_fill (sha256): %s' % ('OK' if same else 'FAILED'))
    fails += not same
    results[name] = (fr, R, off_x)
json.dump(vec, open(os.path.join(VEC_DIR, 'vectors.json'), 'w'), indent=1)

# ------------------------------------------------------------------ display gray on the 0.04 mm grid (as the prototype)
def grid_of(fr):
    S, B = fr[0][0].shape
    bx0 = fr[0][1]; step = (bx0[-1] - bx0[0]) / (B - 1)
    zg = np.arange(0, int(S * cm.DZ / PX) // 2 * 2) * PX
    xg = bx0.min() + np.arange(int((bx0.max() - bx0.min()) / PX) // 2 * 2) * PX
    return zg, xg, zg / cm.DZ, (xg - bx0[0]) / step


def to_gray(L, zg, ci, cj, off_x):
    Lg = nd.map_coordinates(L.astype(np.float64), np.meshgrid(ci, cj, indexing='ij'), order=1, mode='nearest')
    ox = np.interp(ci, np.arange(len(off_x)), off_x)[:, None]
    return np.clip(np.floor(68.5 + 256.0 / DR * (Lg + ox + GAIN - 46.0) + 0.5), 0, 255).astype(np.uint8)


NAMES = ['0', 'newest', 'sdk', 'pdb_center', 'mean_center', 'pdb_newest']
gr = {}
for name, (fr, R, off_x) in results.items():
    zg, xg, ci, cj = grid_of(fr)
    seq = []
    for i in range(FIRST, len(fr)):
        q = {'0': to_gray(20 * np.log10(np.sqrt(R['newest'][i]['P0'].astype(np.float64)) + 0.5), zg, ci, cj, off_x)}
        for tag in NAMES[1:]: q[tag] = to_gray(R[tag][i]['Lo'], zg, ci, cj, off_x)
        seq.append(q)
    gr[name] = (seq, zg, xg)

# ------------------------------------------------------------------ metrics (an.py)
o, zg, xg = gr['leeds']
db = lambda g: g.astype(np.float32) * DR / 256
ix = lambda x: int(round((x - xg[0]) / PX)); iz = lambda z: int(round((z - zg[0]) / PX))
g0 = np.mean([q['0'] for q in o], 0)
im = nd.gaussian_filter(g0.astype(np.float32), 1.1, mode='mirror')
wires = []
for zw in (9.4, 14.3, 19.1, 24., 29., 33.9, 38.8, 43.7):
    a = im[iz(zw - 1):iz(zw + 1), ix(-4):ix(4)]; i, j = np.unravel_index(a.argmax(), a.shape); wires.append((zg[iz(zw - 1) + i], xg[ix(-4) + j]))
P('\n3) metrics as an.py (Gain %g, DR %g, no FA / LCC, 0.04 mm grid, outputs %d..19)' % (GAIN, DR, FIRST))
P('wires (z, x mm):', [(round(float(a), 1), round(float(b), 2)) for a, b in wires])


def wid(g, z, x, axl):
    i, j = iz(z), ix(x); w = g[i - 10:i + 11, j - 10:j + 11]; a, b = np.unravel_index(w.argmax(), w.shape); i += a - 10; j += b - 10
    p = g[i - 1:i + 2, j - 40:j + 41].mean(0) if axl == 'l' else g[i - 30:i + 31, j - 1:j + 2].mean(1)
    L = db(p); t = np.linspace(0, len(L) - 1, len(L) * 20); qq = CubicSpline(np.arange(len(L)), L)(t); c = qq.argmax(); l = c; rr = c
    while l > 0 and qq[l] > qq[c] - 12: l -= 1
    while rr < len(qq) - 1 and qq[rr] > qq[c] - 12: rr += 1
    return (rr - l) / 20 * PX


P('-12 dB width lat/ax mm (display dB)')
W = {}
mo = {n: np.mean([q[n] for q in o], 0) for n in NAMES}
for z, x in wires:
    W[z] = {n: (wid(mo[n], z, x, 'l'), wid(mo[n], z, x, 'a')) for n in NAMES}
    P('%5.1f ' % z + '  '.join('%s %.2f/%.2f' % (n, *W[z][n]) for n in NAMES))
okw = all(W[z]['pdb_center'][0] <= W[z]['newest'][0] + 0.03 + 1e-9 for z in W)
P('  4) Leeds: lateral -12 dB width pyramid_db + center <= mean + 0.03 mm at all wires 9..44 mm: %s (max excess %+.3f mm)' %
  ('OK' if okw else 'FAILED', max(W[z]['pdb_center'][0] - W[z]['newest'][0] for z in W)))
fails += not okw
v, _, _ = gr['vivo']
def hp(g): g = g.astype(np.float32); return nd.gaussian_filter(g, 1.5, mode='mirror') - nd.gaussian_filter(g, 12, mode='mirror')
sl = (slice(iz(2), iz(35)), slice(ix(-15), ix(15)))
cc = lambda a, b: np.corrcoef(a[sl].ravel(), b[sl].ravel())[0, 1]
P('vivo: detail corr with latest 0 deg | detail rms rel to 0 deg | rms change between consecutive outputs, levels')
MET = {}
for n in NAMES:
    a = np.mean([cc(hp(q[n]), hp(q['0'])) for q in v]); b = np.mean([hp(q[n])[sl].std() / hp(q['0'])[sl].std() for q in v])
    ch = [np.sqrt(np.mean((v[i + 1][n][sl].astype(float) - v[i][n][sl]) ** 2)) for i in range(len(v) - 1)]
    MET[n] = (a, b, float(np.mean(ch)), float(np.std(ch)))
    P('%12s %.2f  %.2f  %.1f (sd over outputs %.1f)' % (n, *MET[n]))
exp = [('newest', 2, 32.0), ('sdk', 2, 13.8), ('pdb_center', 2, 14.6), ('sdk', 1, 0.65), ('pdb_center', 1, 0.98)]
P('expected (prototype three_rules_results.txt) +-15 %:')
for n, k, e in exp:
    val = MET[n][k]
    P('   %-11s %-28s %.3f vs %.3f: %+.1f %% %s' % (n, 'change between outputs' if k == 2 else 'detail share of 0 deg', val, e, 100 * (val / e - 1), 'within' if abs(val / e - 1) <= 0.15 else 'OUTSIDE'))
json.dump({'metrics_vivo': MET, 'widths_leeds': {str(z): W[z] for z in W}, 'wires': wires}, open(os.path.join(out, 'compound_rules_check.json'), 'w'), indent=1, default=float)
# frames for the video
fd = os.path.join(out, 'frames_vivo'); os.makedirs(fd, exist_ok=True)
for k, q in enumerate(v):
    np.save(os.path.join(fd, '%02d.npy' % (k + FIRST)), np.stack([q[n] for n in ('0', 'newest', 'sdk', 'pdb_center')]))
fd = os.path.join(out, 'frames_leeds'); os.makedirs(fd, exist_ok=True)
for k, q in enumerate(o):
    np.save(os.path.join(fd, '%02d.npy' % (k + FIRST)), np.stack([q[n] for n in ('0', 'newest', 'sdk', 'pdb_center')]))
P('\nRESULT: %s (failures %d)' % ('ALL CHECKS PASSED' if fails == 0 else 'FAILED', fails))
rep.close()
sys.exit(1 if fails else 0)
