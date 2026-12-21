# -*- coding: utf-8 -*-
"""make_noise_floor_vectors.py (21.12.2026, TASK_artus_studio_aci_noise_floor.md)
Эталонные векторы пола P_cal по шуму: P_use(z) = max(P_cal(z), N(z) + noise_margin_db).
  набор   C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_183300: P_cal = calib_..._P0_F18_High.csv, N = noise_..._10MHz_High.csv
  кадр    C:\\rx\\recordings\\APOD3\\14.38.45_14-12-2026_L15-7H40-A5-M1X_UF12_10.bin, первый кадр (I+Q, 2075 x 384, dz 0,01925 мм)
Пишет в C:\\rx\\aci_chain\\test_vectors_noise_floor\\: frame0_I.i16 / frame0_Q.i16 (row-major [L][R]), выходы *.u8 ([nz][nx]),
P_use_m<margin>.csv, и C:\\rx\\aci_chain\\test_vectors_noise_floor.json; печатает таблицу P_cal / N / P_use на 30..50 мм.
Запуск: py C:\\rx\\aci_chain\\make_noise_floor_vectors.py"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import aci_chain as ac  # noqa: E402

SET = r'C:\rx\calib\L15-7H40-A5\9X-015\20261221_183300'
CAL = os.path.join(SET, 'calib_L15-7H40-A5_10MHz_P0_F18_High.csv')
NOISE = os.path.join(SET, 'noise_L15-7H40-A5_10MHz_High.csv')
TGT = os.path.join(HERE, 'target_reference_F8-11.csv')
REC = r'C:\rx\recordings\APOD3\14.38.45_14-12-2026_L15-7H40-A5-M1X_UF12_10.bin'
OUT = os.path.join(HERE, 'test_vectors_noise_floor')
DZ, DX = 0.01925, 0.1


def load_csv(path):
    """как AciProfile::Load: строки '#' и строки без двух чисел пропускаются (заголовок z_mm,P_dB), первые два столбца"""
    z, v = [], []
    with open(path, encoding='utf-8-sig') as f:
        for ln in f:
            s = ln.strip()
            if not s or s.startswith('#'):
                continue
            p = s.split(',')
            try:
                a, b = float(p[0]), float(p[1])
            except (ValueError, IndexError):
                continue
            z.append(a); v.append(b)
    return np.array(z), np.array(v)


def first_frame(fn):
    """первый кадр RF0005 (как recordings\\ELEV1\\analysis_20261210\\code\\rf5.py): I, Q int16 [L][R]"""
    with open(fn, 'rb') as f:
        d = f.read(6 + 52 + 64 * 1024 * 1024 // 8)
    assert d[:6] == b'RF0005', 'not RF0005'
    off = 6
    A = np.frombuffer(d, '<i4', 13, off); off += 52
    src, L, R, P = int(A[4]), int(A[7]), int(A[8]), max(1, int(A[12]))
    assert src == 4 and P == 1, 'need Hilbert I+Q, P = 1'
    off += 12 * R + 4 * R * P
    npl = L * R
    x = np.frombuffer(d, '<i2', 2 * npl, off)
    I = x[:npl].reshape(R, L).T.copy()
    Q = x[npl:].reshape(R, L).T.copy()
    return I, Q


def main():
    os.makedirs(OUT, exist_ok=True)
    cal = load_csv(CAL)
    noi = load_csv(NOISE)
    tgt = load_csv(TGT)

    # таблица 30..50 мм
    print('| z, мм | P_cal | N | P_use (m 10) | P_use − P_cal |')
    print('|---|---|---|---|---|')
    (zu, pu10), zs10 = ac.noise_floor(cal, noi, 10.0)
    for z in np.arange(30.0, 50.01, 1.0):
        pc = np.interp(z, *cal); n = np.interp(z, *noi); p = np.interp(z, zu, pu10)
        print('| %.0f | %.2f | %.2f | %.2f | %.2f |' % (z, pc, n, p, p - pc))
    starts = {}
    for m in (0, 5, 10, 15, 20):
        (_, pu), zs = ac.noise_floor(cal, noi, float(m))
        starts[m] = zs
        print('margin %g dB: floor from %s mm' % (m, 'none' if zs is None else '%.2f' % zs))
        if m:
            with open(os.path.join(OUT, 'P_use_m%d.csv' % m), 'w', newline='\n') as f:
                f.write('# P_use = max(P_cal, N + %g dB); P_cal %s; N %s\nz_mm,P_dB\n' % (m, os.path.basename(CAL), os.path.basename(NOISE)))
                for a, b in zip(zu, pu):
                    f.write('%.2f,%.6f\n' % (a, b))

    I, Q = first_frame(REC)
    L, R = I.shape
    I.astype('<i2').tofile(os.path.join(OUT, 'frame0_I.i16'))
    Q.astype('<i2').tofile(os.path.join(OUT, 'frame0_Q.i16'))
    cases = [(46, 60, 10.0), (46, 60, 0.0), (46, 60, 5.0), (50, 66, 10.0), (46, 60, 20.0)]
    outs = []
    for g, dr, m in cases:
        o = ac.render(I, Q, DZ, DX, cal, tgt, gain=g, dr=dr, noise=noi, noise_margin_db=m)
        fn = 'out_G%d_DR%d_m%g.u8' % (g, dr, m)
        o.tofile(os.path.join(OUT, fn))
        outs.append({'file': 'test_vectors_noise_floor/' + fn, 'gain': g, 'dr': dr, 'tgc': [0] * 8, 'noise_margin_db': m,
                     'floor_from_mm': starts.get(int(m)) if m in starts else ac.noise_floor(cal, noi, m)[1],
                     'shape': list(o.shape)})
        bottom = o[int(o.shape[0] * 0.95):].mean()
        print('%s: shape %s, mean gray over the last 5 %% of depth %.1f' % (fn, o.shape, bottom))
    js = {'source': os.path.basename(REC), 'frame': 0, 'L': L, 'R': R, 'dz_mm': DZ, 'dx_mm': DX,
          'layout': 'row-major [L][R], int16 little-endian; output uint8 row-major [nz][nx]',
          'frame_I': 'test_vectors_noise_floor/frame0_I.i16', 'frame_Q': 'test_vectors_noise_floor/frame0_Q.i16',
          'tgc_mode': 'pou', 'calib': CAL, 'noise': NOISE, 'target': 'target_reference_F8-11.csv',
          'rule': 'P_use(z) = max(P_cal(z), N(z) + noise_margin_db) at the z of P_cal, N by np.interp; then as P_cal',
          'outputs': outs}
    with open(os.path.join(HERE, 'test_vectors_noise_floor.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(js, f, ensure_ascii=False, indent=1)
    print('written:', os.path.join(HERE, 'test_vectors_noise_floor.json'))


if __name__ == '__main__':
    main()
