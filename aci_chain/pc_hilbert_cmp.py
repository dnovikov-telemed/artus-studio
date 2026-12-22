# pc_hilbert_cmp.py - C++ (AciHilbert + AciChain::LevelL, tools\pc_hilbert_test) = Python (pc_hilbert.py) on frame 0 of HILB1 19.35.27
# (TASK_artus_studio_pc_hilbert.md, section 5: |dL| <= 0.02 dB at L > 15 dB). I, Q compared bit for bit as well.
import sys, os
import numpy as np
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rf5 import read_rf5
import pc_hilbert as ph

OUT = r'C:\rx\results\pc_hilbert'
fr = read_rf5(r'C:\rx\recordings\HILB1\19.35.27_22-12-2026_L15-7H40-A5-4646.bin')
h, I0, _ = fr[0]
L, R = I0.shape
Ip, Qp = ph.to_iq(I0.astype(np.int16), 3)           # [L][R]
Ic = np.fromfile(os.path.join(OUT, 'cpp_frame0_I.i16'), np.int16).reshape(R, L).T
Qc = np.fromfile(os.path.join(OUT, 'cpp_frame0_Q.i16'), np.int16).reshape(R, L).T
Lc = np.fromfile(os.path.join(OUT, 'cpp_frame0_L.f32'), np.float32).reshape(L, R)
Lp = ph.level_db(Ip, Qp)
dI = int(np.sum(Ic != Ip)); dQ = int(np.sum(Qc != Qp))
m = Lp > 15
dL = np.abs(Lc.astype(np.float64) - Lp)[m]
lines = ['C++ (AciHilbert, shift 3) vs Python (pc_hilbert.py), HILB1 19.35.27 frame 0, %d x %d:' % (L, R),
         '  I different samples %d, Q different samples %d (of %d), max |dQ| %d' % (dI, dQ, I0.size, int(np.abs(Qc.astype(np.int32) - Qp).max())),
         '  L (AciChain::LevelL vs 20 lg(|I+jQ| + 0.5) float32): L > 15 dB %d points, max |dL| %.6f dB, mean |dL| %.7f dB; all points max |dL| %.6f dB'
         % (dL.size, dL.max(), dL.mean(), float(np.abs(Lc.astype(np.float64) - Lp).max()))]
ok = dI == 0 and dQ == 0 and dL.max() <= 0.02
lines.append('  -> requirement |dL| <= 0.02 dB at L > 15 dB (and I, Q bit for bit): %s' % ('OK' if ok else 'FAILED'))
s = '\n'.join(lines)
print(s)
open(os.path.join(OUT, 'pc_hilbert_cmp.txt'), 'w', encoding='utf-8').write(s + '\n')
