# Test vectors for LCC in ArtUs Studio (Claude, 14.12.2026). Input = existing test_frame0_I/Q.i16; chain = edan_chain.render with LCC inserted after level_db
import numpy as np, json
import edan_chain as ec, lcc as LC
L_, R_ = 2075, 384; dz, dx = 0.01925, 0.1
I = np.fromfile('test_frame0_I.i16', '<i2').reshape(L_, R_).astype(np.float32)
Q = np.fromfile('test_frame0_Q.i16', '<i2').reshape(L_, R_).astype(np.float32)
cal = ec.load_profile('calib_stdapod_20261211/calib_L15-7H40-A5_10MHz_P0_F13.csv'); tgt = ec.load_profile('target_edan_L12-5HQ_F8-11.csv')
sets = [dict(k=0.68, knee_db=12.0, window_mm=1.5, bias=0), dict(k=0.5, knee_db=99.0, window_mm=1.0, bias=0),
        dict(k=0.8, knee_db=6.0, window_mm=2.5, bias=0), dict(k=0.68, knee_db=12.0, window_mm=1.5, bias=1)]
outs = []
for s in sets:
    Ii, Qi = (I + 0.5, Q + 0.5) if s['bias'] else (I, Q)
    L = ec.level_db(Ii, Qi)
    L = LC.lcc(L, dz, dx, s['k'], s['knee_db'], s['window_mm'])
    x = ec.to_x(L, dz, cal, tgt); x, dz2, dx2 = ec.resample(x, dz, dx)
    z = np.arange(x.shape[0]) * dz2; g = ec.gray(x, z, 46.0, 60.0)
    g = np.clip(np.round(g), 0, 255).astype(np.uint8)
    fn = 'test_out_lcc_k%.2f_knee%g_w%.1f_bias%d.u8' % (s['k'], s['knee_db'], s['window_mm'], s['bias'])
    g.tofile(fn); outs.append(dict(file=fn, gain=46, dr=60, tgc=[0]*8, shape=list(g.shape), **s,
        box_widths=[LC.box_width(s['window_mm'], dz), LC.box_width(s['window_mm'], dx)]))
    print(fn, g.shape, 'mean gray %.1f' % g.mean(), 'box', LC.box_width(s['window_mm'], dz), LC.box_width(s['window_mm'], dx))
json.dump(dict(source='test_frame0_I/Q.i16 (as test_vectors.json)', calib='calib_stdapod_20261211/calib_L15-7H40-A5_10MHz_P0_F13.csv',
               target='target_edan_L12-5HQ_F8-11.csv', chain='level_db -> [bias: I,Q +0.5 before level_db] -> LCC -> to_x -> resample (Edan raster) -> gray, G46 DR60 TGC 0 pou', outputs=outs),
          open('test_vectors_lcc.json', 'w'), ensure_ascii=False, indent=1)
