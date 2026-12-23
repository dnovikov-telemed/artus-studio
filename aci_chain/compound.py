# ACI compound reference (Claude, 17.12.2026; COMP-1 step 2). numpy only.
# Rolling spatial compound of Hilbert I+Q subframes on the grid of the 0 deg subframe, before L.
#   steered sample (r = i*dz, beam j) -> x = x_beam[j] + r*sin(th) - d(th),  z = r*cos(th)
#   inverse (used here):  r = z/cos(th),  x_beam = x - z*tan(th) + d(th)
#   d(th): measured lateral displacement of the steered image after cos geometry (COMP-1: -10 deg +0.234 mm, +10 deg -0.206 mm, 10 MHz)
#   level correction of steered subframes: P *= 10^(c(z)/10), c(z) = a0 + a1*z  (COMP-1 Leeds 10 MHz |th|=10: a0 0.417, a1 0.05657 dB/mm)
#   output intensity: Pc = sum(P_k) / n,  n = number of subframes covering the pixel (bilinear inside the beam/sample range)
#   amplitude for L: A = sqrt(Pc);  L = 20*lg(A + level_floor) as in the ACI chain
import numpy as np

def warp(P, xb, th, dz, xg, zg, d=0.0, geom='corrected', z0=0.0):
    """P [samples, beams] intensity; xb beam start x (mm, increasing); th rad.
    Returns (W, valid) on grid zg x xg (float32, bool). Bilinear, no extrapolation.
    23.12 (TASK_artus_studio_tracking_fast.md): z0 - start depth of the RF window (sample i at range z0 + i dz along the beam);
    zg are then absolute depths (z0 + i dz). z0 = 0: the old formulas exactly."""
    Z = zg[:, None].astype(np.float64); X = xg[None, :].astype(np.float64)
    if geom == 'corrected':
        r = Z / np.cos(th); xo = X - Z * np.tan(th) + d
    else:  # 'naive': z = r, beam point drawn at depth r and x_beam + r*sin(th), no displacement
        r = Z; xo = X - Z * np.sin(th)
    ci = (r - z0) / dz if z0 else r / dz
    step = (xb[-1] - xb[0]) / (len(xb) - 1)
    cj = (xo - xb[0]) / step
    S, B = P.shape
    valid = (ci >= 0) & (ci <= S - 1) & (cj >= 0) & (cj <= B - 1)
    i0 = np.clip(np.floor(ci).astype(np.int64), 0, S - 2); j0 = np.clip(np.floor(cj).astype(np.int64), 0, B - 2)
    fi = np.clip(ci - i0, 0, 1); fj = np.clip(cj - j0, 0, 1)
    W = (P[i0, j0] * (1 - fi) * (1 - fj) + P[i0 + 1, j0] * fi * (1 - fj)
         + P[i0, j0 + 1] * (1 - fi) * fj + P[i0 + 1, j0 + 1] * fi * fj)
    W = np.where(valid, W, 0.0)
    return W.astype(np.float32), valid

def compound(subs, dz, offsets, level=(0.417, 0.05657), geom='corrected', z0=0.0):
    """subs: list of (P [S,B] float32 intensity, xb [B] mm, th rad). The 0 deg subframe defines the grid
    (its own beams and samples): xg = xb0, zg = z0 + i*dz. offsets: {round(deg,1): d_mm}; missing -> 0.
    Returns Pc [S,B] float32 and n [S,B] uint8."""
    ref = [s for s in subs if abs(s[2]) < 1e-6]
    if not ref: raise ValueError('no 0 deg subframe')
    P0, xb0, _ = ref[0]
    S, B = P0.shape
    zg = z0 + np.arange(S) * dz; xg = np.asarray(xb0, np.float64)
    acc = np.zeros((S, B), np.float64); n = np.zeros((S, B), np.uint8)
    for P, xb, th in subs:
        if abs(th) < 1e-6:
            acc += P; n += 1; continue
        d = offsets.get(round(np.degrees(th), 1), 0.0) if geom == 'corrected' else 0.0
        W, v = warp(P, np.asarray(xb, np.float64), th, dz, xg, zg - z0, d, geom)
        if geom == 'corrected' and level is not None:
            W = W * (10.0 ** ((level[0] + level[1] * zg) / 10.0))[:, None]
        acc += W; n += v.astype(np.uint8)
    Pc = (acc / np.maximum(n, 1)).astype(np.float32)
    return Pc, n

def level_db(Pc, floor=0.5):
    return (20.0 * np.log10(np.sqrt(Pc) + floor)).astype(np.float32)

if __name__ == '__main__':
    # test vectors from COMP1 a10 (Leeds, 10 MHz, +-10 deg): first triplet, corrected and naive
    import sys, json, hashlib, os
    sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code'); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from rf5 import read_rf5
    src = sys.argv[1]; out = sys.argv[2]; os.makedirs(out, exist_ok=True)
    fr = read_rf5(src)[:3]
    dz = 0.01925
    subs = []
    for h, I, Q in fr:
        P = (I.astype(np.float32) ** 2 + Q.astype(np.float32) ** 2)
        subs.append((P, h['beam_x_um'] / 100.0, float(h['angle'][0])))
    offs = {-10.0: 0.234, 10.0: -0.206}
    res = {'source': os.path.basename(src), 'frames': [0, 1, 2], 'angles_deg': [round(np.degrees(s[2]), 3) for s in subs],
           'dz_mm': dz, 'offsets_mm': {str(k): v for k, v in offs.items()}, 'level_db': [0.417, 0.05657], 'floor': 0.5}
    for g in ('corrected', 'naive'):
        Pc, n = compound(subs, dz, offs, (0.417, 0.05657), g)
        L = level_db(Pc)
        L.tofile(os.path.join(out, 'L_%s.f32' % g)); n.tofile(os.path.join(out, 'n_%s.u8' % g))
        res[g] = {'shape': list(L.shape), 'L_sha256': hashlib.sha256(L.tobytes()).hexdigest(),
                  'n_counts': {str(k): int((n == k).sum()) for k in range(4)},
                  'L_mean': float(L.mean()), 'probe_points': {f'{i},{j}': float(L[i, j]) for i, j in [(500, 190), (1000, 180), (1500, 100), (2000, 300), (2500, 20)]}}
    json.dump(res, open(os.path.join(out, 'compound_vectors.json'), 'w'), indent=1)
    print(json.dumps(res, indent=1)[:1500])
