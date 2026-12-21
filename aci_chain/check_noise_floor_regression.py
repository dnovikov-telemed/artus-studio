# -*- coding: utf-8 -*-
"""check_noise_floor_regression.py (21.12.2026, TASK_artus_studio_aci_noise_floor.md)
Регрессия: aci_chain.render после добавления пола по шуму на старых векторах test_vectors.json
  (а) без новых параметров; (б) noise = профиль шума набора 20261221_183300, noise_margin_db = 0
  -> оба выхода побайтно равны файлам test_out_*.u8 (файлы не перезаписываются).
Запуск: py C:\\rx\\aci_chain\\check_noise_floor_regression.py"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import aci_chain as ac  # noqa: E402
from make_noise_floor_vectors import load_csv, NOISE  # noqa: E402


def main():
    js = json.load(open(os.path.join(HERE, 'test_vectors.json'), encoding='utf-8'))
    L, R = js['L'], js['R']
    I = np.fromfile(os.path.join(HERE, 'test_frame0_I.i16'), '<i2').reshape(L, R)
    Q = np.fromfile(os.path.join(HERE, 'test_frame0_Q.i16'), '<i2').reshape(L, R)
    cal = load_csv(os.path.join(HERE, js['calib']))
    tgt = load_csv(os.path.join(HERE, js['target']))
    noi = load_csv(NOISE)
    bad = 0
    for o in js['outputs']:
        ref = np.fromfile(os.path.join(HERE, o['file']), np.uint8)
        a = ac.render(I, Q, js['dz_mm'], js['dx_mm'], cal, tgt, o['gain'], o['dr'], o['tgc']).ravel()
        b = ac.render(I, Q, js['dz_mm'], js['dx_mm'], cal, tgt, o['gain'], o['dr'], o['tgc'], noise=noi, noise_margin_db=0.0).ravel()
        na, nb = int((a != ref).sum()), int((b != ref).sum())
        ok = na == 0 and nb == 0 and a.size == ref.size
        bad += not ok
        print('%s: pixels %d, differ (default) %d, differ (noise, margin 0) %d -> %s' % (o['file'], ref.size, na, nb, 'OK' if ok else 'FAILED'))
    print('RESULT:', 'ALL OLD VECTORS UNCHANGED' if not bad else 'FAILED (%d)' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
