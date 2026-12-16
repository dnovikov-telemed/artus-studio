# Test vectors for LCC knee_mode='return' (Claude, 14.12.2026), same input/chain as test_lcc.py
import numpy as np, json
import edan_chain as ec, lcc as LC
L_, R_ = 2075, 384; dz, dx = 0.01925, 0.1
I = np.fromfile('test_frame0_I.i16', '<i2').reshape(L_, R_).astype(np.float32)
Q = np.fromfile('test_frame0_Q.i16', '<i2').reshape(L_, R_).astype(np.float32)
cal = ec.load_profile('calib_stdapod_20261211/calib_L15-7H40-A5_10MHz_P0_F13.csv'); tgt = ec.load_profile('target_edan_L12-5HQ_F8-11.csv')
sets = [dict(k=0.68, knee_db=12.0, window_mm=1.5), dict(k=0.62, knee_db=10.0, window_mm=1.6), dict(k=0.5, knee_db=6.0, window_mm=1.0)]
outs = []
for s in sets:
    L = LC.lcc(ec.level_db(I, Q), dz, dx, s['k'], s['knee_db'], s['window_mm'], knee_mode='return_bright')
    x = ec.to_x(L, dz, cal, tgt); x, dz2, dx2 = ec.resample(x, dz, dx)
    g = np.clip(np.round(ec.gray(x, np.arange(x.shape[0]) * dz2, 46.0, 60.0)), 0, 255).astype(np.uint8)
    fn = 'test_out_lccrb_k%.2f_knee%g_w%.1f.u8' % (s['k'], s['knee_db'], s['window_mm']); g.tofile(fn)
    outs.append(dict(file=fn, gain=46, dr=60, tgc=[0]*8, shape=list(g.shape), knee_mode='return_bright', bias=0, **s)); print(fn, 'mean %.1f' % g.mean())
json.dump(dict(source='test_frame0_I/Q.i16', calib='calib_stdapod_20261211/calib_L15-7H40-A5_10MHz_P0_F13.csv', target='target_edan_L12-5HQ_F8-11.csv',
               chain='level_db -> LCC(knee_mode=return_bright) -> to_x -> resample (Edan raster) -> gray, G46 DR60 TGC 0 pou', outputs=outs),
          open('test_vectors_lcc_return_bright.json', 'w'), ensure_ascii=False, indent=1)
