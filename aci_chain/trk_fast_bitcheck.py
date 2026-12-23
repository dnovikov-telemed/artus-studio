# TASK_artus_studio_tracking_fast.md: the Python rules (compound_rules.run, motion_comp = 0) after the 23.12 changes (z0, rules_output)
# give the same outputs as before: sha256 of test_vectors_compound_rules (5 configurations x 2 records, outputs VEC_IDX)
import numpy as np, os, sys, json, hashlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compound_motion as cm
import compound_rules as cr
OLD_VEC = r'C:\rx\aci_chain\test_vectors_compound_rules'
REC = {'leeds': r'C:\rx\recordings\COMP1\ArtUs_20261217\17.50.11_17-12-2026_L15-7H40-A5-a10.bin',
       'vivo': r'C:\rx\recordings\COMP1\20.01.41_21-12-2026_L15-7H40-A5.bin'}
old = json.load(open(os.path.join(OLD_VEC, 'vectors.json')))
idx = old.get('indices', [5, 8, 11, 19])
noise = cm.load_noise(cm.NOISE_FILE); calib = cm.load_noise(cr.CALIB_FILE); target = cm.load_noise(cr.TARGET_FILE)
bad = 0
for name, path in REC.items():
    fr = cm.load_rf5(path)
    S = fr[0][0].shape[0]
    off = cr.row_offsets(S, cm.DZ, calib, target, noise, 10.0, old.get('gain', 52.0))
    for tag, c in old['configs'].items():
        res = cr.run(fr, cm.DZ, cm.OFFSETS, c['rule'], c['gate_target'], c['gate_max'], off_x=off[0], off_g=off[1], dr=old.get('dr', 68.0),
                     noise=noise, keep=set(idx))[0]
        same = all(hashlib.sha256(res[i]['Lo'].tobytes()).hexdigest() == old['records'][name]['outputs']['%s_%02d' % (tag, i)] for i in idx)
        bad += not same
        print(name, tag, 'sha256 same:', same, flush=True)
print('RESULT:', 'bit for bit' if bad == 0 else 'DIFFERENT (%d)' % bad)
