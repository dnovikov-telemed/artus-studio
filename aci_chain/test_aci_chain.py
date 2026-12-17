# Проверка эталонной модели на записи 10.12 и выпуск тестовых векторов для C++.
import sys, json, numpy as np
from scipy import ndimage as nd
from PIL import Image
sys.path.insert(0, '../recordings/ELEV1/analysis_20261210/code')
from rf5 import read_rf5
import aci_chain as ec
REC = '../recordings/ELEV1/ArtUs_20261210/16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin'
# folder name of the historical recording of 10.12 (recordings are not renamed: TASK_artus_studio_aci_rename.md, out of scope)
EB = '../recordings/GDR1/Edan_20261210/-20261126191526-/Media/%08d.bmp'
h, I, Q = read_rf5(REC)[0]
dz, dx = 0.01925, 0.1
cal = ec.load_profile('calib_L15-7H40-A5_10MHz_P0_F13.csv')
tgt = ec.load_profile('target_reference_F8-11.csv')
# тестовые векторы
I.astype('<i2').tofile('test_frame0_I.i16'); Q.astype('<i2').tofile('test_frame0_Q.i16')
cases = [(1, 46, 60, [0]*8), (4, 46, 96, [0]*8), (6, 50, 66, [0]*8), (8, 60, 66, [0, 0, 0, 27.5, 0, 0, 0, 0])]
meta = dict(source=REC.split('/')[-1], frame=0, L=int(I.shape[0]), R=int(I.shape[1]), dz_mm=dz, dx_mm=dx,
            layout='row-major [L][R], int16 little-endian; выход uint8 row-major [nz][nx]; без зеркального отражения', tgc_mode='pou', calib='calib_L15-7H40-A5_10MHz_P0_F13.csv',
            target='target_reference_F8-11.csv', outputs=[])
def to_bmp(g): return np.asarray(Image.fromarray(g).resize((728, 763), Image.BILINEAR)).astype(float)
def stat(g, cols):
    t = g[int(12*19.1):int(20*19.1)][:, cols]; loc = nd.gaussian_filter(g, 19)[int(12*19.1):int(20*19.1)][:, cols]
    return int(np.median(t)), round(float(t.std()), 1), round(float(np.mean(t < 0.5*loc))*100, 1)
cE = np.r_[0:300, 560:728]; cA = np.r_[0:380, 620:728]
tiles = []
for i, G, DR, tg in cases:
    g0 = ec.render(I, Q, dz, dx, cal, tgt, G, DR, tg)          # тестовый вектор: без зеркала
    fn = f'test_out_G{G}_DR{DR}_tgc{"".join("x" if v else "0" for v in tg)}.u8'
    g0.tofile(fn)
    g = ec.render(I[:, ::-1], Q[:, ::-1], dz, dx, cal, tgt, G, DR, tg)  # для сравнения с reference — зеркально
    meta['outputs'].append(dict(file=fn, gain=G, dr=DR, tgc=tg, shape=list(g0.shape)))
    eb = np.asarray(Image.open(EB % i).convert('L')).astype(float)[122:885, 161:889]
    ab = to_bmp(g)
    print(f'G{G} DR{DR} tgc{tg}: reference {stat(eb, cE)} | ArtUs {stat(ab, cA)}   out {g.shape}')
    tiles.append(np.vstack([eb, np.full((6, 728), 40), ab]))
json.dump(meta, open('test_vectors.json', 'w'), ensure_ascii=False, indent=1)
canvas = np.hstack([np.c_[t, np.full((t.shape[0], 6), 40)] for t in tiles]).astype(np.uint8)
Image.fromarray(canvas).resize((canvas.shape[1]//2, canvas.shape[0]//2)).save('aci_chain_check.png')
