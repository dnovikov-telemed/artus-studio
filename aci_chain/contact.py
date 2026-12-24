# Probe contact (TASK_artus_studio_tracking_contact.md, 2.1; Claude, 24.12.2026). numpy only. Reference of AciCompound (C++, "24.12c").
# Every subframe: 16 scan lines (beam j_l = floor((l + 0.5) B / 16), l = 0..15), 28 points along the beam at the ranges
# r_k = 6 + (k + 0.5) * 0.5 mm (6..20 mm, r - range along the beam of the sample i: z0 + i dz); point = 10 lg of the mean of P = I^2 + Q^2 over
# n = max(1, round(0.25 mm / dz)) samples starting at i_k - n // 2, i_k = round((r_k - z0) / dz) (13 samples at dz 0.01925 mm);
# SNR = 10 lg P - N(r_k), N - noise profile (dB of 10 lg(I^2 + Q^2)); line value = median over its points.
# Without the noise profile or with a short depth (the last sample < 20 mm): points 6 mm .. 0.6 depth (depth = range of the last sample),
# step 0.5 mm, N = median over the 16 lines of 10 lg of the mean P of the lowest 10 % of the samples of the line (constant in r);
# fewer than 4 points (or no samples) -> not measurable: every line is in contact (value None).
# Contact of a line (hysteresis, state per angle): on when value > contact_on_db, off when value < contact_off_db, else unchanged
# (start: not in contact). Not measurable -> all lines in contact.
import numpy as np

NL, NPT, R0, R1, PT_MM, AVG_MM = 16, 28, 6.0, 20.0, 0.5, 0.25
DEFAULTS = dict(contact_on_db=12.0, contact_off_db=8.0, contact_min_lines=0.3)


def rnd(v):
    return int(np.floor(v + 0.5))


def line_beams(B):
    return [int(np.floor((l + 0.5) * B / NL)) for l in range(NL)]


def line_snr(P, z0, dz, noise):
    """P [S][B] (subframe intensity), z0 - range of sample 0, mm; noise (z, v) or None -> (snr per line [16] or None, mode)"""
    S, B = P.shape
    n = max(1, rnd(AVG_MM / dz))
    rlast = z0 + (S - 1) * dz
    beams = line_beams(B)
    if noise is not None and rlast >= R1:
        rk = R0 + (np.arange(NPT) + 0.5) * PT_MM
        Nk = np.interp(rk, *noise)
        mode = 'profile'
    else:
        r1 = 0.6 * rlast
        npt = int(np.floor((r1 - R0) / PT_MM + 1e-9))
        if npt < 4:
            return None, 'not measurable'
        rk = R0 + (np.arange(npt) + 0.5) * PT_MM
        nb = max(1, int(np.floor(0.1 * S)))
        lv = [10.0 * np.log10(max(float(np.mean(P[S - nb:, j].astype(np.float64))), 1e-30)) for j in beams]
        Nk = np.full(len(rk), float(np.median(lv)))
        mode = 'bottom 10 %'
    ik = [rnd((r - z0) / dz) for r in rk]
    out = np.zeros(NL)
    for l, j in enumerate(beams):
        col = P[:, j].astype(np.float64)
        v = []
        for k, i in enumerate(ik):
            a = max(0, i - n // 2); b = min(S, a + n)
            if b <= a:
                v.append(-1e9); continue
            v.append(10.0 * np.log10(max(float(np.mean(col[a:b])), 1e-30)) - Nk[k])
        out[l] = float(np.median(v))
    return out, mode


class Contact:
    """contact state per angle (key) and the count of the newest subframe"""
    def __init__(self, p=None):
        self.p = dict(DEFAULTS, **(p or {}))
        self.state = {}
        self.last = dict(n=NL, of=NL, med=None, mode='', lines=np.ones(NL, bool))

    def reset(self):
        self.state = {}

    def update(self, key, P, z0, dz, noise):
        snr, mode = line_snr(P, z0, dz, noise)
        if snr is None:
            st = np.ones(NL, bool)
        else:
            st = self.state.get(key, np.zeros(NL, bool)).copy()
            st[snr > self.p['contact_on_db']] = True
            st[snr < self.p['contact_off_db']] = False
        self.state[key] = st
        self.last = dict(n=int(st.sum()), of=NL, med=None if snr is None else float(np.median(snr)), mode=mode, lines=st.copy(),
                         snr=None if snr is None else snr.copy())
        return self.last

    def ok(self):
        return self.last['n'] >= self.p['contact_min_lines'] * NL - 1e-9
