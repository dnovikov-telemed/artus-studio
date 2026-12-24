# Scenarios of TASK_artus_studio_tracking_contact.md (section 3), the same subframes for compound_trk.py and the C++ tool
# rfdc_src\tools\trk_contact (file .trks). Claude, 24.12.2026. numpy only.
#   I / Q int16 of every subframe (point 4 as recorded; point 3 -> pc_hilbert.to_iq shift 3, as AciHilbert); P = I^2 + Q^2 (float32);
#   mc_axial_avg F: P row r = (P[F r] + ... + P[F r + F - 1]) * (1 / F) in float32 (AciCompound::ToP order), z0 + dz (F - 1) / 2.
# File .trks: b'TRKS', int32 n; per subframe int32 S, B; float64 dz, z0, angle (rad), t (s); float64 bx[B]; int16 I[B][S], Q[B][S].
import numpy as np, os, sys, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
import compound_motion as cm

DZ = 0.01925
AIR = {'air10': r'C:\rx\recordings\NOISE2\14.00.42_14-12-2026_L15-7H40-A5-noise_air_10MHz_F18_P0.bin',
       'air13': r'C:\rx\recordings\NOISE2\14.03.21_14-12-2026_L15-7H40-A5-noise_air_13MHz_F18_P0.bin'}
REC = {'leeds': (r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin', 0.036),
       'vivo': (r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin', 0.036),
       'neck': (r'C:\rx\recordings\HILB1\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin', 0.0222)}
ANG = np.radians([10.0, 0.0, -10.0])


class Sub:
    __slots__ = ('I', 'Q', 'bx', 'th', 't', 'z0', 'dz')

    def __init__(self, I, Q, bx, th, t, z0, dz=DZ):
        self.I = np.ascontiguousarray(I, np.int16); self.Q = np.ascontiguousarray(Q, np.int16)
        self.bx = np.asarray(bx, np.float64); self.th = float(th); self.t = float(t); self.z0 = float(z0); self.dz = float(dz)

    def P(self, F=1):
        I = self.I.astype(np.float32); Q = self.Q.astype(np.float32)
        P = I * I + Q * Q
        if F <= 1: return P
        S3 = P.shape[0] // F
        acc = P[0:S3 * F:F].copy()
        for k in range(1, F): acc = acc + P[k:S3 * F:F]
        return (acc * np.float32(1.0 / F)).astype(np.float32)


def frames_of(subs, F=1):
    """(frames (P, bx, th, t), z0, dz) for compound_trk.run"""
    fr = [(s.P(F), s.bx, s.th, s.t) for s in subs]
    return fr, subs[0].z0 + subs[0].dz * (F - 1) / 2.0, subs[0].dz * F


def load_subs(name, n=None):
    from rf5 import read_rf5
    import pc_hilbert as ph
    path, dt = REC[name] if name in REC else (AIR[name], 0.0222)
    out = []
    for k, (h, I, Qr) in enumerate(read_rf5(path)):
        if n is not None and k >= n: break
        if h['src'] == 3:
            I, Qr = ph.to_iq(I.astype(np.int16), 3)
        out.append(Sub(I.astype(np.int16), Qr.astype(np.int16), h['beam_x_um'] / 100.0, float(h['angle'][0]), dt * k, float(h['start_depth'])))
    return out


def retime(subs, dt, t0=0.0):
    return [Sub(s.I, s.Q, s.bx, s.th, t0 + dt * k, s.z0, s.dz) for k, s in enumerate(subs)]


def air_as_angles(name, n, dt=0.0222, noise_add=False, seed=1):
    """air record: 0 deg frames in a loop, given the angles 10, 0, -10 in turn (the same data as three angles); noise_add - plus
    random complex noise at the level of the noise profile (sigma^2 per component = 10^(N(r)/10) / 2)"""
    base = load_subs(name)
    rng = np.random.default_rng(seed)
    nz = cm.load_noise(cm.NOISE_FILE)
    out = []
    for k in range(n):
        s = base[k % len(base)]
        I, Q = s.I, s.Q
        if noise_add:
            S, B = I.shape
            sig = np.sqrt(10.0 ** (np.interp(s.z0 + np.arange(S) * s.dz, *nz) / 10.0) / 2.0)[:, None]
            I = np.clip(np.floor(I + sig * rng.standard_normal((S, B)) + 0.5), -32768, 32767).astype(np.int16)
            Q = np.clip(np.floor(Q + sig * rng.standard_normal((S, B)) + 0.5), -32768, 32767).astype(np.int16)
        out.append(Sub(I, Q, s.bx, ANG[k % 3], dt * k, s.z0))
    return out


def adapt(a, like, ang=None):
    """air subframe a on the geometry of the subframe like (S, z0, beams): row i <- air row i + round((like.z0 - a.z0) / dz), rows past the
    end of the air record mirrored inside its last 400 rows (noise); angle ang (rad) or that of like"""
    S, B = like.I.shape
    off = int(np.floor((like.z0 - a.z0) / a.dz + 0.5))
    Sa = a.I.shape[0]
    ia = np.arange(S) + off
    over = ia >= Sa
    ia[over] = Sa - 1 - ((ia[over] - Sa) % 400)
    ia = np.clip(ia, 0, Sa - 1)
    return Sub(a.I[ia][:, :B], a.Q[ia][:, :B], like.bx, like.th if ang is None else ang, like.t, like.z0, like.dz)


def splice(parts, dt):
    """subframes of the parts one after the other, angles as recorded, times k dt"""
    allp = [s for p in parts for s in p]
    return retime(allp, dt)


def half_air(subs, air, c0=192, c1=384):
    """beams c0..c1-1 of every subframe replaced by the same beams of an air subframe (air loops)"""
    out = []
    for k, s in enumerate(subs):
        a = air[k % len(air)]
        S = min(s.I.shape[0], a.I.shape[0])
        I = s.I.copy(); Q = s.Q.copy()
        I[:, c0:c1] = 0; Q[:, c0:c1] = 0
        I[:S, c0:c1] = a.I[:S, c0:c1]; Q[:S, c0:c1] = a.Q[:S, c0:c1]
        out.append(Sub(I, Q, s.bx, s.th, s.t, s.z0, s.dz))
    return out


def layers(n, vx=0.0, vz=0.0, dt=0.0222, eps=0.1, seed=7, S=1300, B=384, step=0.1, snr_db=30.0, speckle=False, mix=0.0):
    """synthetic layers (low lateral texture): complex scatterers s(z, x) = a(z) e^{i phi(z)} (1 + eps n(z, x)) on a 0.01925 x 0.05 mm
    grid, Gaussian PSF (axial sigma 0.1 mm, lateral 0.25 mm); speckle=True - fully random scatterers (lateral texture, reference case).
    The scene moves by (vx, vz) mm/s: subframe at t samples the field at (z - vz t, x - vx t). Angles 10, 0, -10 in turn, corrected
    geometry: beam x_b, range r -> z = r cos th, x = x_b + z tan th - d(th); steered amplitude / 10^((a0 + a1 z) / 20) (level correction).
    Noise: complex Gaussian at the noise profile; signal mean power N(20 mm) + snr_db."""
    rng = np.random.default_rng(seed)
    dzs, dxs = DZ, 0.05
    Zmax = S * DZ + 4.0
    X0, X1 = -32.0, 32.0
    nzs = int(Zmax / dzs) + 1; nxs = int((X1 - X0) / dxs) + 1
    if speckle:
        sc = (rng.standard_normal((nzs, nxs)) + 1j * rng.standard_normal((nzs, nxs))) / np.sqrt(2)
    else:
        a = np.exp(0.8 * rng.standard_normal(nzs)) * (rng.random(nzs) < 0.5)
        ph = np.exp(2j * np.pi * rng.random(nzs))
        lat = rng.standard_normal((nzs, nxs)) + 1j * rng.standard_normal((nzs, nxs))
        sc = (a * ph)[:, None] * (1.0 + eps * lat / np.sqrt(2))
        if mix > 0:      # plus random scatterers (speckle) of mix times the mean layer amplitude
            sc = sc + mix * np.sqrt(np.mean(np.abs(sc) ** 2)) * (rng.standard_normal((nzs, nxs)) + 1j * rng.standard_normal((nzs, nxs))) / np.sqrt(2)
    # separable Gaussian PSF
    from scipy import ndimage as nd
    F = nd.gaussian_filter1d(sc.real, 0.1 / dzs, axis=0) + 1j * nd.gaussian_filter1d(sc.imag, 0.1 / dzs, axis=0)
    F = nd.gaussian_filter1d(F.real, 0.25 / dxs, axis=1) + 1j * nd.gaussian_filter1d(F.imag, 0.25 / dxs, axis=1)
    nzp = cm.load_noise(cm.NOISE_FILE)
    sig_n = 10.0 ** (np.interp(20.0, *nzp) / 10.0)
    F = F * np.sqrt(sig_n * 10.0 ** (snr_db / 10.0) / np.mean(np.abs(F) ** 2))
    bx = (np.arange(B) - (B - 1) / 2.0) * step
    out = []
    for k in range(n):
        t = dt * k; th = ANG[k % 3]
        d = cm.OFFSETS.get(round(np.degrees(th), 1), 0.0) if k % 3 != 1 else 0.0
        r = np.arange(S) * DZ
        Z = (r * np.cos(th))[:, None]; X = bx[None, :] + Z * np.tan(th) - d
        zi = (Z - vz * t) / dzs; xi = (X - vx * t - X0) / dxs
        v = nd.map_coordinates(F.real, [np.broadcast_to(zi, (S, B)), np.broadcast_to(xi, (S, B))], order=1, mode='nearest') + \
            1j * nd.map_coordinates(F.imag, [np.broadcast_to(zi, (S, B)), np.broadcast_to(xi, (S, B))], order=1, mode='nearest')
        if k % 3 != 1:
            v = v / (10.0 ** ((0.417 + 0.05657 * Z) / 20.0))
        sg = np.sqrt(10.0 ** (np.interp(r, *nzp) / 10.0) / 2.0)[:, None]
        I = np.clip(np.floor(v.real + sg * rng.standard_normal((S, B)) + 0.5), -32768, 32767).astype(np.int16)
        Q = np.clip(np.floor(v.imag + sg * rng.standard_normal((S, B)) + 0.5), -32768, 32767).astype(np.int16)
        out.append(Sub(I, Q, bx, th, t, 0.0))
    return out


def write_trks(fn, subs):
    with open(fn, 'wb') as f:
        f.write(b'TRKS'); f.write(struct.pack('<i', len(subs)))
        for s in subs:
            S, B = s.I.shape
            f.write(struct.pack('<ii', S, B)); f.write(struct.pack('<dddd', s.dz, s.z0, s.th, s.t))
            f.write(s.bx.astype('<f8').tobytes())
            f.write(np.ascontiguousarray(s.I.T).astype('<i2').tobytes()); f.write(np.ascontiguousarray(s.Q.T).astype('<i2').tobytes())
