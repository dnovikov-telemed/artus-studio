# header check of the records used by TASK_artus_studio_tracking_fast.md (start depth of the RF window, beam y)
import numpy as np, sys
sys.path.insert(0, r'C:\rx\recordings\ELEV1\analysis_20261210\code')
from rf5 import read_rf5
RECS = [r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin',
        r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin',
        r'C:\rx\recordings\HILB1\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin']
for p in RECS + sys.argv[1:]:
    fr = read_rf5(p)
    h = fr[0][0]
    ys = sorted(set(int(v) for f in fr for v in f[0]['pos_raw'][1::3]))
    print(p.split('\\')[-1], 'frames', len(fr), 'L', h['L'], 'R', h['R'], 'src', h['src'], 'Ts', h['Ts'], 'start_depth', h['start_depth'],
          'beam_y raw', ys[:6], 'angles', sorted(set(round(float(f[0]['angle'][0]) * 180 / np.pi, 2) for f in fr)),
          'ts0', [int(f[0]['ts'][0]) for f in fr[:4]])
