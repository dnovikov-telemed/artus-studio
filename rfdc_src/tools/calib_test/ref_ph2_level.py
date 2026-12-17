# ref_ph2_level.py - reference for check 3 of TASK_artus_studio_calibration_tab.md (18.12.2026):
# level profile of the PH2 recordings as in the analysis of 16.12 (recordings\PH2\analysis_20261216\README.md):
# L = 20*lg(|I+jQ| + 0.5), lateral median per depth (per frame), median over the 3 frames, moving average 1 mm
# (scipy uniform_filter1d, size round(1/dz), mode reflect), samples every 0.25 mm. No beam exclusion.
# Use: py ref_ph2_level.py <folder with the .bin files> <out.csv>
import sys, glob, os
import numpy as np
from scipy import ndimage as nd
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
from rf5 import read_rf5
files = sorted(glob.glob(os.path.join(sys.argv[1], '*.bin')))
dz = 0.01925
prof = []
for f in files:
    for h, I, Q in read_rf5(f):
        L = 20 * np.log10(np.hypot(I.astype(np.float64), Q.astype(np.float64)) + 0.5)
        prof.append(np.median(L, axis=1))
p = np.median(np.stack(prof), axis=0)
ps = nd.uniform_filter1d(p, size=int(round(1 / dz)), mode='reflect')
z = np.arange(len(ps)) * dz
zq = np.arange(0, z[-1], 0.25)
with open(sys.argv[2], 'w') as o:
    o.write('# reference: %d frames from %s\nz_mm,P_dB\n' % (len(prof), ', '.join(os.path.basename(f) for f in files)))
    for a, b in zip(zq, np.interp(zq, z, ps)): o.write('%.2f,%.4f\n' % (a, b))
print('frames', len(prof), 'samples', len(zq))
