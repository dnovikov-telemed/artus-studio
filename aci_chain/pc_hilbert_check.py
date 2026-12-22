# pc_hilbert_check.py - checks of the PC Hilbert (TASK_artus_studio_pc_hilbert.md, section 5) on C:\rx\recordings\HILB1:
#   19.35.27 - point 3 (Angle apodization output, 16 bit), 30 frames; 19.40.10 - point 4 (Hilbert I+Q), 10 frames; probe fixed.
# 1) point 4: Q from the device I alone (pc_hilbert, shift 0) vs the device envelope, L 40..80 dB: median and std of dL;
#    sign of Q (correlation with the device Q).
# 2) depth: lag of point 3 against point 4 (I and envelope, per beam cross-correlation, parabolic peak), before and after the shift.
# 3) median level profile over depth, point 3 (PC Hilbert, shift 3) vs point 4: mean difference on 1..37 mm, 1 mm bins.
# Output: text to stdout and C:\rx\results\pc_hilbert\pc_hilbert_check.txt (+ profile csv)
import sys, os
import numpy as np
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rf5 import read_rf5
import pc_hilbert as ph

D = r'C:\rx\recordings\HILB1'
F3 = os.path.join(D, '19.35.27_22-12-2026_L15-7H40-A5-4646.bin')
F4 = os.path.join(D, '19.40.10_22-12-2026_L15-7H40-A5-2828.bin')
OUT = r'C:\rx\results\pc_hilbert'
os.makedirs(OUT, exist_ok=True)
rep = open(os.path.join(OUT, 'pc_hilbert_check.txt'), 'w', encoding='utf-8')


def P(*a):
    s = ' '.join(str(x) for x in a)
    print(s); rep.write(s + '\n'); rep.flush()


DZ = 25e-9 * 1540 / 2 * 1000      # mm per sample
f3 = read_rf5(F3)
f4 = read_rf5(F4)
P('point 3: %d frames %s x %s, point 4: %d frames %s x %s, dz %.5f mm' % (len(f3), f3[0][1].shape[0], f3[0][1].shape[1], len(f4), f4[0][1].shape[0], f4[0][1].shape[1], DZ))
L = f3[0][1].shape[0]
E = 31     # samples at the beam ends influenced by the zero padding (excluded in 1)

# 1) point 4: PC Hilbert of the device I vs the device envelope
d_all = []
cq = []
for h, I, Q in f4:
    Ii = I.astype(np.int16)
    q = ph.hilbert_q_float(Ii)
    cq.append(np.corrcoef(q[E:-E].ravel(), Q[E:-E].ravel())[0, 1])
    _, Qp = ph.to_iq(Ii, 0)
    Lp = ph.level_db(Ii, Qp)
    Ld = ph.level_db(Ii, Q.astype(np.int16))
    m = (Ld >= 40) & (Ld <= 80)
    m[:E] = False; m[-E:] = False
    d_all.append((Lp - Ld)[m])
d = np.concatenate(d_all).astype(np.float64)
P('1) point 4, Hilbert of the device I vs device I+Q, L 40..80 dB (beam ends %d samples excluded): %d points, median dL %+.4f dB, std %.4f dB, '
  'mean %+.4f, 1..99 %% %+.3f..%+.3f dB; corr(Q_pc, Q_device) %.4f' % (E, d.size, np.median(d), d.std(), d.mean(), np.percentile(d, 1), np.percentile(d, 99), np.mean(cq)))
ok1 = abs(np.median(d)) <= 0.05 and d.std() <= 0.2 and np.mean(cq) > 0.9
P('   -> requirement |median| <= 0.05 dB, std <= 0.2 dB, Q of the same sign: %s' % ('OK' if ok1 else 'FAILED'))


# 2) depth lag point 3 vs point 4 (static phantom, fixed probe): mean over frames, per beam xcorr, parabolic peak
def lag_of(a, b, maxlag=12):
    """lag k (samples) maximising corr(a[n + k], b[n]) summed over beams; a, b [L, R] float"""
    a = a - a.mean(0); b = b - b.mean(0)
    L = a.shape[0]
    ks = np.arange(-maxlag, maxlag + 1)
    c = []
    for k in ks:
        if k >= 0: c.append(np.sum(a[k:] * b[:L - k]) / np.sqrt(np.sum(a[k:] ** 2) * np.sum(b[:L - k] ** 2)))
        else: c.append(np.sum(a[:L + k] * b[-k:]) / np.sqrt(np.sum(a[:L + k] ** 2) * np.sum(b[-k:] ** 2)))
    c = np.array(c); i = int(np.argmax(c))
    if 0 < i < len(c) - 1:
        den = c[i - 1] - 2 * c[i] + c[i + 1]
        fr = 0.5 * (c[i - 1] - c[i + 1]) / den if den != 0 else 0.0
    else:
        fr = 0.0
    return ks[i] + fr, c[i]


z0, z1 = int(1.0 / DZ), int(37.0 / DZ)
I3 = np.mean([I for _, I, _ in f3], 0)
I4 = np.mean([I for _, I, _ in f4], 0)
A3 = np.mean([10 ** (ph.level_db(*ph.to_iq(I.astype(np.int16), 0)) / 20) for _, I, _ in f3], 0)
A3s = np.mean([10 ** (ph.level_db(*ph.to_iq(I.astype(np.int16), 3)) / 20) for _, I, _ in f3], 0)
A4 = np.mean([10 ** (ph.level_db(I.astype(np.int16), Q.astype(np.int16)) / 20) for _, I, Q in f4], 0)
I3s = np.zeros_like(I3); I3s[:L - 3] = I3[3:]
lagI, cI = lag_of(I3[z0:z1], I4[z0:z1])
lagA, cA = lag_of(A3[z0:z1], A4[z0:z1])
lagIs, cIs = lag_of(I3s[z0:z1], I4[z0:z1])
lagAs, cAs = lag_of(A3s[z0:z1], A4[z0:z1])
P('2) depth 1..37 mm, mean of the frames, lag k with point3[n + k] ~ point4[n]: before the shift I %+.2f samples (corr %.3f), envelope %+.2f (corr %.3f); '
  'after hilbert_shift_samples 3: I %+.2f (corr %.3f), envelope %+.2f (corr %.3f)' % (lagI, cI, lagA, cA, lagIs, cIs, lagAs, cAs))
ok2 = abs(lagAs) <= 1.0 and abs(lagIs) <= 1.0
P('   -> requirement |lag| <= 1 sample after the shift: %s (%.4f mm per sample)' % ('OK' if ok2 else 'FAILED', DZ))

# 3) median level profile over depth, point 3 (shift 3) vs point 4
L3 = np.concatenate([ph.level_db(*ph.to_iq(I.astype(np.int16), 3)) for _, I, _ in f3], 1)
L4 = np.concatenate([ph.level_db(I.astype(np.int16), Q.astype(np.int16)) for _, I, Q in f4], 1)
p3 = np.median(L3, 1).astype(np.float64); p4 = np.median(L4, 1).astype(np.float64)
z = np.arange(L) * DZ
bins = np.arange(1, 37)
rows = []
for b in bins:
    s = (z >= b) & (z < b + 1)
    rows.append((b + 0.5, p3[s].mean(), p4[s].mean(), p3[s].mean() - p4[s].mean()))
rows = np.array(rows)
sel = (z >= 1) & (z < 37)
md = float(np.mean(p3[sel] - p4[sel]))
P('3) median profile over depth (median over beams and frames), point 3 (PC Hilbert, shift 3) - point 4, 1 mm bins 1..37 mm: mean %+.3f dB, bins %+.3f..%+.3f dB'
  % (md, rows[:, 3].min(), rows[:, 3].max()))
ok3 = abs(md) <= 0.3
P('   -> requirement |mean| <= 0.3 dB on 1..37 mm: %s' % ('OK' if ok3 else 'FAILED'))
with open(os.path.join(OUT, 'pc_hilbert_profile_p3_p4.csv'), 'w', encoding='utf-8') as f:
    f.write('z_mm,L3_dB,L4_dB,diff_dB\n')
    for r in rows: f.write('%.1f,%.3f,%.3f,%.3f\n' % tuple(r))
for r in rows[::4]:
    P('   z %4.1f mm: point 3 %.2f, point 4 %.2f, diff %+.3f dB' % tuple(r))
# saturation of Q in point 3
sat = sum(int(np.sum(np.abs(ph.hilbert_q_float(I.astype(np.int16))) > 32767)) for _, I, _ in f3)
P('point 3: max |I| %d, Q samples over int16: %d' % (max(int(np.abs(I).max()) for _, I, _ in f3), sat))
P('RESULT: %s' % ('ALL CHECKS PASSED' if ok1 and ok2 and ok3 else 'FAILED'))
rep.close()
