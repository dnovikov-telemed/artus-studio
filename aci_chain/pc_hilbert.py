# pc_hilbert.py - reference of the PC Hilbert transform for point 3 (Angle apodization output, 16 bit, I only)
# (TASK_artus_studio_pc_hilbert.md, 22.12.2026). The same table and the same arithmetic as AciHilbert.cpp (ArtUs Studio):
#   FIR type III, 63 taps, non-zero at odd offsets m = 1, 3, ..., 31 from the centre (32 taps), odd symmetry h[-m] = -h[m],
#   band 0.05..0.45 of the sampling rate (2..18 MHz at 40 MHz), Parks-McClellan (pc_hilbert_design.py);
#   Q[n] = sum over m (in this order) of g[m] * (x[n - m] - x[n + m]), float32, x outside the beam = 0 (zero padding);
#   I[n] = x[n] (the centre of the filter: no delay in this centred form);
#   Q rounded floor(q + 0.5), saturated to int16;
#   shift: out[n] = (I, Q)[n + shift], n + shift >= L -> 0 (point 4 has the same signal 3 samples earlier: shift 3 towards the surface).
# Sign: the table gives Q of the same sign as the device Hilbert output (point 4), checked in pc_hilbert_check.py.
import numpy as np

# g[m] for m = 1, 3, ..., 31 (Q = sum g[m] (x[n-m] - x[n+m])); = -h[c + m] of scipy.signal.remez(63, [0.05, 0.45], [1], type='hilbert')
HT_G = np.array([
    6.337675597e-01, 2.037872940e-01, 1.137363979e-01, 7.281234410e-02,
    4.884519728e-02, 3.311303095e-02, 2.224854267e-02, 1.462636971e-02,
    9.311441246e-03, 5.684070004e-03, 3.290844340e-03, 1.782209341e-03,
    8.853628544e-04, 3.910272373e-04, 1.447575768e-04, 3.965369344e-05,
], dtype=np.float32)
HT_M = np.arange(1, 32, 2)
HT_SIGN = 1.0      # set by pc_hilbert_check.py (device Q sign); applied in the table, see SIGN below
PAD = 31


def hilbert_q_float(x):
    """x: int16 / float array [L] or [L, R] (samples along axis 0). Returns float32 Q (same shape), the C++ order of operations."""
    x = np.asarray(x)
    xf = x.astype(np.float32)
    L = xf.shape[0]
    pad = np.zeros((L + 2 * PAD,) + xf.shape[1:], np.float32)
    pad[PAD:PAD + L] = xf
    acc = np.zeros_like(xf)
    for g, m in zip(HT_G, HT_M):
        d = pad[PAD - m:PAD - m + L] - pad[PAD + m:PAD + m + L]     # exact in float32 (|d| <= 65535)
        acc = acc + np.float32(g) * d
    return acc


def to_iq(x, shift=3):
    """point 3 beam(s) x int16 [L] / [L, R] -> (I, Q) int16 of the same shape, as AciHilbert.cpp writes them."""
    x = np.asarray(x)
    q = hilbert_q_float(x)
    qi = np.clip(np.floor(q + np.float32(0.5)), -32768, 32767).astype(np.int16)
    I = x.astype(np.int16)
    L = x.shape[0]
    Io = np.zeros_like(I); Qo = np.zeros_like(qi)
    s = int(shift)
    if s >= 0:
        if s < L:
            Io[:L - s] = I[s:]; Qo[:L - s] = qi[s:]
    else:
        Io[-s:] = I[:L + s]; Qo[-s:] = qi[:L + s]
    return Io, Qo


def level_db(I, Q, floor=0.5):
    """L = 20 lg(|I + jQ| + floor), float32 as AciChain::LevelL"""
    I = I.astype(np.float32); Q = Q.astype(np.float32)
    return (20.0 * np.log10(np.sqrt(I * I + Q * Q) + np.float32(floor))).astype(np.float32)
