# Доп. векторы для edantest (не входят в test_vectors.json) — эталоном edan_chain.py (10.12 вечер: pou, ±27,5 дБ):
#  - другой режим TGC, крайние и дробные ползунки, edan_raster=0;
#  - п.7 задания: изменённые константы ini [edan]. Для них — та же цепочка edan_chain.py, в которой числа
#    (level_floor, шаги растра, ширина антиалиасинга, σ TGC, число ползунков, опорные G и серый) стали параметрами.
#    Проверка обобщения: при значениях по умолчанию render_c побитно равен ec.render (assert ниже).
# Запуск: py -I extra_vectors.py <папка edan_chain> <папка вывода>
import sys, json, numpy as np
from scipy import ndimage as nd
src, out = sys.argv[1], sys.argv[2]
sys.path.insert(0, src)
import edan_chain as ec
L, R = 2075, 384
I = np.fromfile(src + '/test_frame0_I.i16', '<i2').reshape(L, R)
Q = np.fromfile(src + '/test_frame0_Q.i16', '<i2').reshape(L, R)
cal = ec.load_profile(src + '/calib_L15-7H40-A5_10MHz_P0_F13.csv')
tgt = ec.load_profile(src + '/target_edan_L12-5HQ_F8-11.csv')
dz, dx = 0.01925, 0.1

DEF = dict(pivot_gray=ec.PIVOT_GRAY, gain_ref=ec.G_REF, tgc_count=8, tgc_range_db=ec.TGC_SLIDER_RANGE_DB, tgc_sigma_frac=0.5,
           tgc_bump_sigma_frac=0.68, line_pitch_mm=ec.EDAN_LINE_PITCH_MM, sample_pitch_mm=ec.EDAN_SAMPLE_PITCH_MM, aa_fwhm_frac=1.0, level_floor=0.5)

def tgc_c(z, s, depth, mode, c):           # ec.tgc_curve с σ из констант
    s = np.asarray(s, float); n = len(s); sp = depth / n
    nodes = (np.arange(n) + 0.5) * sp
    if mode == 'bump':
        sig = c['tgc_bump_sigma_frac'] * sp
        return (s[None, :] * np.exp(-0.5 * ((z[:, None] - nodes[None, :]) / sig) ** 2)).sum(1)
    lin = np.interp(z, nodes, s)
    return nd.gaussian_filter1d(lin, c['tgc_sigma_frac'] * sp / (z[1] - z[0]), mode='nearest')

def render_c(G, DR, tg, mode, raster, c):  # ec.render с константами
    Lv = 20.0 * np.log10(np.hypot(I.astype(np.float64), Q.astype(np.float64)) + c['level_floor'])
    x = ec.to_x(Lv, dz, cal, tgt); d = dz
    if raster:
        fz = c['sample_pitch_mm'] / dz; fx = c['line_pitch_mm'] / dx; a = c['aa_fwhm_frac']
        xs = nd.gaussian_filter(x, (a * fz / 2.355, a * fx / 2.355), mode='nearest')
        nz = int(np.floor((x.shape[0] - 1) / fz)) + 1; nx = int(np.floor((x.shape[1] - 1) / fx)) + 1
        Z, X = np.meshgrid(np.arange(nz) * fz, np.arange(nx) * fx, indexing='ij')
        x = nd.map_coordinates(xs, [Z, X], order=1, mode='nearest'); d = c['sample_pitch_mm']
    z = np.arange(x.shape[0]) * d
    t = tgc_c(z, tg, z[-1] + d, mode, c)[:, None]
    g = c['pivot_gray'] + (256.0 / DR) * (x + (G - c['gain_ref']) + t)
    return np.clip(np.round(g), 0, 255).astype(np.uint8)

# обобщение = эталон при значениях по умолчанию
for G, DR, tg in [(46, 60, [0] * 8), (60, 66, [0, 0, 0, 27.5, 0, 0, 0, 0])]:
    assert (render_c(G, DR, tg, 'pou', 1, DEF) == ec.render(I, Q, dz, dx, cal, tgt, G, DR, tg)).all()
print('render_c(константы по умолчанию) == ec.render: да')

C1 = dict(DEF, pivot_gray=72.0, gain_ref=50.0, tgc_count=6, tgc_sigma_frac=0.4, line_pitch_mm=0.2, sample_pitch_mm=0.08, aa_fwhm_frac=1.5, level_floor=1.0)
C2 = dict(DEF, tgc_count=12, tgc_range_db=30.0, tgc_bump_sigma_frac=0.5, aa_fwhm_frac=0.0, level_floor=0.25)
C3 = dict(DEF, sample_pitch_mm=0.0641)     # округлённый шаг: показать, насколько он расходится с эталоном
cases = [(50, 66, [4, 0, -4, 8, 0, 0, 12, -16], 'pou', 1, DEF, 'tgc'),
         (46, 60, [27.5] * 8, 'pou', 1, DEF, 'tgc'),
         (40, 72, [-27.5, 0, 13.5, 0, -0.5, 0, 27.5, 6.5], 'pou', 1, DEF, 'tgc'),
         (60, 66, [0, 0, 0, 16, 0, 0, 0, 0], 'bump', 1, DEF, 'tgc'),
         (46, 60, [0] * 8, 'pou', 0, DEF, 'tgc'),
         (55, 72, [0, 8, 0, 0, -8, 0, 0, 27.5], 'pou', 0, DEF, 'tgc'),
         (55, 60, [10, -5, 0, 20, -27.5, 3], 'pou', 1, C1, 'c1'),
         (46, 54, [0, 5, 10, 15, 20, 25, 30, -30, -10, 0, 7.5, 2], 'bump', 1, C2, 'c2'),
         (46, 60, [0] * 8, 'pou', 1, C3, 'c3')]
meta = dict(outputs=[])
for G, DR, tg, mode, raster, c, tag in cases:
    g = render_c(G, DR, tg, mode, raster, c)
    fn = f'extra_{tag}_G{G}_DR{DR}_{mode}_r{raster}_{"_".join(str(v) for v in tg)}.u8'
    g.tofile(out + '/' + fn)
    o = dict(file=fn, gain=G, dr=DR, tgc=tg, tgc_mode=mode, edan_raster=raster, shape=list(g.shape))
    if c is not DEF: o.update({k: v for k, v in c.items()})
    meta['outputs'].append(o)
    print(fn, g.shape)
json.dump(meta, open(out + '/extra_vectors.json', 'w'), indent=1)
