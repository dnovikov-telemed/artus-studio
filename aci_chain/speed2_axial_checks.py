# Checks of TASK_artus_studio_speed2.md (2.2, section 3) on the C++ outputs of tools\speed2 (mode ax):
#   results\speed2\ax\<rec>_<steady|tracking>_ax<f>_<k>.f32   - compound L [rows][beams] (dB, without offsets), meta.txt
#   results\speed2\ax\<rec>_<steady|tracking|chain>_ax<f>_<k>_g.u8 - gray of the ACI chain (LCC on) on the reference raster [nz][nx]
# Measured for axial_avg 2 / 3 against 1:
#   wires   - Leeds (at rest, Steady): -12 dB widths of the wires, axial and lateral (compound L on a 0.02 mm grid; and the gray
#             of the chain without compound);
#   speckle - std of L - its 2 mm mean (dB) in speckle areas (Leeds background, neck), native rows of each f;
#   screen  - rms of the gray difference on the reference raster (the grid ScInterp stretches to the window), Steady and chain;
#   png     - side by side ax 1 / 2 / 3 of Leeds and neck (Steady gray, square pixels).
# py speed2_axial_checks.py -> results\speed2\axial_checks.txt + .json, results\speed2\axial_<rec>.png
import numpy as np, os, json, zlib, struct
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline

D = r'C:\rx\results\speed2\ax'
OUT = r'C:\rx\results\speed2'
rep = open(os.path.join(OUT, 'axial_checks.txt'), 'w', encoding='utf-8')
def P(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); rep.write(s + '\n'); rep.flush()
J = {}
DR = 60.0          # ChainParams (speed2.cpp): AciParams dr default
RDZ, RDX = None, None

meta = {}
for ln in open(os.path.join(D, 'meta.txt')):
    t = ln.split()
    rec, kind, f, k, S, B = t[0], t[1], int(t[2]), int(t[3]), int(t[4]), int(t[5])
    dz, z0, dx, mc, nz, nx, odz, odx = float(t[6]), float(t[7]), float(t[8]), int(t[9]), int(t[10]), int(t[11]), float(t[12]), float(t[13])
    meta.setdefault((rec, kind, f), []).append(dict(k=k, S=S, B=B, dz=dz, z0=z0, dx=dx, mc=mc, nz=nz, nx=nx, odz=odz, odx=odx))

def L_of(rec, kind, f, m):
    return np.fromfile(os.path.join(D, '%s_%s_ax%d_%03d.f32' % (rec, kind, f, m['k'])), np.float32).reshape(m['S'], m['B']).astype(np.float64)
def G_of(rec, kind, f, m):
    return np.fromfile(os.path.join(D, '%s_%s_ax%d_%03d_g.u8' % (rec, kind, f, m['k'])), np.uint8).reshape(m['nz'], m['nx']).astype(np.float64)

def width12(p, px):
    t = np.linspace(0, len(p) - 1, len(p) * 20); q = CubicSpline(np.arange(len(p)), p)(t); c = q.argmax(); l = c; r = c
    while l > 0 and q[l] > q[c] - 12: l -= 1
    while r < len(q) - 1 and q[r] > q[c] - 12: r += 1
    return (r - l) / 20 * px

# ------------------------------------------------------------------ wires (Leeds, Steady compound L and chain gray)
PX = 0.02
WZ = (9.4, 14.3, 19.1, 24.0, 29.0, 33.9, 38.8, 43.7)
def on_grid(L, m, zg, xg):
    """L [rows][beams] with row z = z0 + i dz, beam x = (j - (B - 1) / 2) dx -> grid (zg, xg)"""
    ii = (zg - m['z0']) / m['dz']; jj = xg / m['dx'] + (m['B'] - 1) / 2.0
    mz, mx = np.meshgrid(ii, jj, indexing='ij')
    return nd.map_coordinates(L, [mz, mx], order=1, mode='nearest')
def wire_widths(imgs, zg, xg, ref):
    ix = lambda x: int(round((x - xg[0]) / PX)); iz = lambda z: int(round((z - zg[0]) / PX))
    hw = int(round(1.6 / PX)); hs = int(round(0.4 / PX))
    out = {}
    for zw in WZ:
        a = ref[iz(zw - 1):iz(zw + 1), ix(-4):ix(4)]; i, j = np.unravel_index(a.argmax(), a.shape)
        z, x = zg[iz(zw - 1) + i], xg[ix(-4) + j]
        res = []
        for g in imgs:
            i0, j0 = iz(z), ix(x)
            w = g[i0 - hs:i0 + hs + 1, j0 - hs:j0 + hs + 1]; a2, b2 = np.unravel_index(w.argmax(), w.shape); ii = i0 + a2 - hs; jj = j0 + b2 - hs
            res.append((width12(g[ii - hw:ii + hw + 1, jj - 1:jj + 2].mean(1), PX), width12(g[ii - 1:ii + 2, jj - hw:jj + hw + 1].mean(0), PX)))
        out[round(float(zw), 1)] = np.mean(res, 0)
    return out

J['wires'] = {}
for kind in ('steady', 'chain'):
    ms1 = meta[('leeds', kind, 1)]
    zg = np.arange(6.0, 46.0, PX); xg = np.arange(-6.0, 6.0, PX)
    imgs = {}
    for f in (1, 2, 3):
        lst = []
        for m in meta[('leeds', kind, f)]:
            if kind == 'steady':
                lst.append(on_grid(L_of('leeds', kind, f, m), m, zg, xg))
            else:      # gray of the reference raster: row z = k odz (from z0 of the frame), column x = (j - (nx - 1) / 2) odx; level dB = g DR / 256
                g = G_of('leeds', kind, f, m) * DR / 256.0
                mm = dict(z0=0.0, dz=m['odz'], dx=m['odx'], B=m['nx'])
                lst.append(on_grid(g, mm, zg, xg))
        imgs[f] = lst
    ref = nd.gaussian_filter(np.mean(imgs[1], 0), 1.1)
    W = {f: wire_widths(imgs[f], zg, xg, ref) for f in (1, 2, 3)}
    P('-- Leeds wires -12 dB widths (mm), %s (%s), outputs %d:' % (kind, 'compound L on a 0.02 mm grid' if kind == 'steady' else 'ACI chain gray (no compound)', len(imgs[1])))
    J['wires'][kind] = {}
    for f in (1, 2, 3):
        P('   axial_avg %d: axial  ' % f, {z: round(float(v[0]), 3) for z, v in W[f].items()})
        P('   axial_avg %d: lateral' % f, {z: round(float(v[1]), 3) for z, v in W[f].items()})
    for f in (2, 3):
        da = [float(W[f][z][0] - W[1][z][0]) for z in W[1]]; dl = [float(W[f][z][1] - W[1][z][1]) for z in W[1]]
        P('   axial_avg %d - 1: axial mean %+.3f max %+.3f mm, lateral mean %+.3f max %+.3f mm' % (f, np.mean(da), np.max(da), np.mean(dl), np.max(dl)))
        J['wires'][kind]['ax%d' % f] = dict(d_axial_mean=np.mean(da), d_axial_max=np.max(da), d_lateral_mean=np.mean(dl), d_lateral_max=np.max(dl),
                                            axial={str(z): float(W[f][z][0]) for z in W[f]}, lateral={str(z): float(W[f][z][1]) for z in W[f]})
    J['wires'][kind]['ax1'] = dict(axial={str(z): float(W[1][z][0]) for z in W[1]}, lateral={str(z): float(W[1][z][1]) for z in W[1]})

# ------------------------------------------------------------------ speckle std
AREAS = {'leeds': ((15.0, 30.0), (-15.0, -7.0)), 'neck': ((12.0, 22.0), (-10.0, 10.0)), 'vivo': ((12.0, 22.0), (-10.0, 10.0))}
J['speckle'] = {}
P('-- speckle: std of L - its 2 mm mean (dB), Steady compound L, native rows of each axial_avg')
for rec, (zr, xr) in AREAS.items():
    row = {}
    for f in (1, 2, 3):
        v = []
        for m in meta[(rec, 'steady', f)]:
            L = L_of(rec, 'steady', f, m)
            sm = nd.uniform_filter(L, (max(3, int(round(2.0 / m['dz']))), max(3, int(round(2.0 / m['dx'])))), mode='nearest')
            z = m['z0'] + np.arange(m['S']) * m['dz']; x = (np.arange(m['B']) - (m['B'] - 1) / 2.0) * m['dx']
            a = (L - sm)[(z >= zr[0]) & (z <= zr[1])][:, (x >= xr[0]) & (x <= xr[1])]
            v.append(float(a.std()))
        row[f] = float(np.mean(v))
    P('   %-5s z %g..%g mm, x %g..%g mm: ax1 %.3f, ax2 %.3f, ax3 %.3f dB' % (rec, zr[0], zr[1], xr[0], xr[1], row[1], row[2], row[3]))
    J['speckle'][rec] = row

# ------------------------------------------------------------------ screen (gray on the reference raster)
J['screen'] = {}
P('-- gray change on the reference raster (the grid stretched to the window): rms of gray(ax f) - gray(ax 1), levels; share of pixels |d| > 8')
for kind in ('steady', 'chain'):
    for rec in ('leeds', 'vivo', 'neck'):
        row = {}
        for f in (2, 3):
            r1 = {m['k']: m for m in meta[(rec, kind, 1)]}; rf = {m['k']: m for m in meta[(rec, kind, f)]}
            rms, big = [], []
            for k in sorted(set(r1) & set(rf)):
                g1 = G_of(rec, kind, 1, r1[k]); gf = G_of(rec, kind, f, rf[k])
                nz = min(g1.shape[0], gf.shape[0]); d = gf[:nz] - g1[:nz]
                rms.append(float(np.sqrt(np.mean(d ** 2)))); big.append(float(np.mean(np.abs(d) > 8)))
            row[f] = dict(rms=float(np.mean(rms)), big=float(np.mean(big)), n=len(rms))
        P('   %-6s %-5s: ax2 rms %.2f (|d|>8: %.2f %%), ax3 rms %.2f (|d|>8: %.2f %%), frames %d'
          % (kind, rec, row[2]['rms'], 100 * row[2]['big'], row[3]['rms'], 100 * row[3]['big'], row[2]['n']))
        J['screen']['%s_%s' % (kind, rec)] = row

# ------------------------------------------------------------------ png
def png_gray(fn, a):
    a = np.ascontiguousarray(np.clip(a, 0, 255).astype(np.uint8)); h, w = a.shape
    raw = b''.join(b'\x00' + a[i].tobytes() for i in range(h))
    def ch(t, d): c = struct.pack('>I', len(d)) + t + d; return c + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(fn, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b''))
for rec in ('leeds', 'neck'):
    tiles = []
    for f in (1, 2, 3):
        ms = meta[(rec, 'steady', f)]; m = ms[len(ms) // 2]
        g = G_of(rec, 'steady', f, m)
        sq = nd.zoom(g, (1.0, m['odx'] / m['odz']), order=1)       # square pixels (odz)
        tiles.append(sq)
    h = min(t.shape[0] for t in tiles); w = min(t.shape[1] for t in tiles)
    sep = np.full((h, 6), 255.0)
    img = np.concatenate([tiles[0][:h, :w], sep, tiles[1][:h, :w], sep, tiles[2][:h, :w]], 1)
    fn = os.path.join(OUT, 'axial_%s.png' % rec); png_gray(fn, img)
    P('png: %s (Steady gray, axial_avg 1 | 2 | 3, %d x %d, pixel %.4f mm)' % (fn, img.shape[1], img.shape[0], meta[(rec, 'steady', 1)][0]['odz']))

json.dump(J, open(os.path.join(OUT, 'axial_checks.json'), 'w'), indent=1, default=float)
P('done')
