# TASK_artus_studio_tracking_contact.md: contact median SNR and contact lines per scenario from the C++ meta files
# (results\tracking_contact\dumps\<name>_ax3_meta.txt) -> results\tracking_contact\snr_summary.txt
import os, numpy as np
DD = r'C:\rx\results\tracking_contact\dumps'
OUT = r'C:\rx\results\tracking_contact\snr_summary.txt'
COLS = 'k r S B dz z0 mc step med ncon est mode acc lat corr kx kz px0 pz0 run eng mask'.split()
lines = ['contact per scenario (C++ trk_contact scen, mc_axial_avg 3): median SNR over the 16 lines of each subframe, contact lines']
for fn in sorted(os.listdir(DD)):
    if not fn.endswith('_ax3_meta.txt'): continue
    rows = [l.split() for l in open(os.path.join(DD, fn)) if l.strip()]
    med = np.array([float(r[COLS.index('med')]) for r in rows]); nc = np.array([int(r[COLS.index('ncon')]) for r in rows])
    eng = np.array([int(r[COLS.index('eng')]) for r in rows]); step = np.array([int(r[COLS.index('step')]) for r in rows])
    lines.append('%-22s subframes %3d: median SNR %6.1f .. %6.1f dB, contact lines %2d .. %2d, engaged %3d, compensated outputs (step 0) %3d'
                 % (fn[:-13], len(rows), med.min(), med.max(), nc.min(), nc.max(), eng.sum(), (step == 0).sum()))
open(OUT, 'w').write('\n'.join(lines) + '\n')
print('\n'.join(lines))
