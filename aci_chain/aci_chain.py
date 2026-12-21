# -*- coding: utf-8 -*-
"""
aci_chain.py — эталонная (reference) модель тракта отображения «как reference-class system»
поверх Hilbert I+Q ArtUs. По этой модели ArtUs Studio (C++) должен давать тот же
8-битный кадр с точностью ±1 уровень.

Источник модели: проектный документ claude/GDR-1 model document of 10.12.2026 (gain / DR / TGC of the reference-class system)
(reference raw -> серый: серый = 68,5 + 256/DR * [0,385*(raw-113) + (G-46)] + TGC*256/DR).
Здесь всё в дБ: x = 0,385*(raw-113) — уровень относительно опорной точки DR reference.

Цепочка (один кадр):
 1. env = |I + jQ|;  L = 20*lg(env + 0,5)                              [дБ отсчётов Hilbert]
 2. x = L - P_cal(z) + T(z)                                             [дБ относительно опоры]
      P_cal(z) — калибровочный профиль ArtUs на CIRS (датчик x частота x мощность x фокус),
      T(z)     — целевой профиль ткани reference (F 8~11) относительно опоры DR.
 3. Антиалиасинг и растр как у reference: гауссово сглаживание x (FWHM = шаг выходного растра
    по каждой оси, в отсчётах входа), затем билинейная выборка на сетку
    line_pitch_mm x sample_pitch_mm (reference: 0,151 x 0,0641 мм).
 4. TGC(z): n ползунков (по умолчанию 8, ход ±27,5 дБ) на равных интервалах глубины, узлы в серединах
    интервалов, линейная интерполяция, затем гауссово сглаживание sigma = 0,5 интервала (режим pou).
    Равные ползунки -> ровный подъём; один ползунок до упора -> пик +16,8 дБ, полуширина ~8 мм (как reference).
 5. серый = clip(round(68,5 + 256/DR * (x + (G - 46) + TGC(z))), 0, 255).

Gain G — сдвиг в дБ (1 ед. = 1 дБ, опорное 46). DR — дБ на весь диапазон 0–255,
вращение вокруг опорной точки (ткань почти не меняет яркость при смене DR).
"""
import numpy as np
from scipy import ndimage as nd

PIVOT_GRAY = 68.5
G_REF = 46.0
REF_LINE_PITCH_MM = 0.151    # 254 луча на ~38,4 мм
REF_SAMPLE_PITCH_MM = 40.0 / 624
TGC_SLIDER_RANGE_DB = 27.5     # ход ползунка TGC ±27,5 дБ: один ползунок до упора даёт пик +16,8 дБ (как reference)


def load_profile(path):
    d = np.loadtxt(path, delimiter=',', comments='#')
    return d[:, 0], d[:, 1]


def tgc_curve(z_mm, sliders_db, depth_mm, mode='pou'):
    """Проверено по reference 10.12 (снимки TGC, C:\rx\recordings\GDR1\Edan_20261210\TGC):
       все ползунки на одну величину -> ровный подъём +7,0 дБ (разброс ±0,4 дБ на 3–39 мм) -> reference = 'pou';
       один ползунок до упора -> пик +16,8 дБ, полуширина 8 мм -> при 'pou' (пик 0,61 значения)
       ход ползунка ±27,5 дБ (TGC_SLIDER_RANGE_DB).
       mode='bump' (не reference, оставлен для сравнения): как измерено у reference — один ползунок даёт горб с пиком,
         равным значению ползунка, и полушириной 1,6 интервала (8 мм при 8 ползунках на 40 мм):
         TGC = sum_k s_k * exp(-(z - z_k)^2 / (2 sigma^2)), sigma = 0,68 интервала.
         Неизвестно, как reference ведёт себя при всех ползунках вверх (будет ли рябь) — проверить.
       mode='pou' (по умолчанию): разбиение единицы (линейная интерполяция по узлам + гаусс sigma 0,5 интервала):
         равные ползунки дают ровную кривую, но один ползунок даёт пик ~0,75 значения."""
    s = np.asarray(sliders_db, float)
    n = len(s)
    sp = depth_mm / n
    nodes = (np.arange(n) + 0.5) * sp
    if mode == 'bump':
        sig = 0.68 * sp
        return (s[None, :] * np.exp(-0.5 * ((z_mm[:, None] - nodes[None, :]) / sig) ** 2)).sum(1)
    lin = np.interp(z_mm, nodes, s)                      # за крайними узлами — постоянно
    dz = z_mm[1] - z_mm[0]
    return nd.gaussian_filter1d(lin, 0.5 * sp / dz, mode='nearest')


def level_db(I, Q):
    return 20.0 * np.log10(np.hypot(I.astype(np.float64), Q.astype(np.float64)) + 0.5)


def noise_floor(calib, noise, margin_db):
    """21.12 (TASK_artus_studio_aci_noise_floor.md): пол P_cal по шуму.
    P_use(z) = max(P_cal(z), N(z) + margin_db) в узлах профиля P_cal (N — np.interp профиля шума на эти z);
    дальше P_use интерполируется как P_cal. margin_db <= 0 или noise None — без пола.
    Возвращает ((z, P_use), z_start): z_start — первая z, где P_use > P_cal (None — пол нигде не действует)."""
    zc, pc = np.asarray(calib[0], float), np.asarray(calib[1], float)
    if noise is None or not margin_db or margin_db <= 0:
        return (zc, pc), None
    fl = np.interp(zc, np.asarray(noise[0], float), np.asarray(noise[1], float)) + float(margin_db)
    pu = np.maximum(pc, fl)
    on = np.nonzero(pu > pc)[0]
    return (zc, pu), (float(zc[on[0]]) if on.size else None)


def to_x(L, dz_mm, calib, target, noise=None, noise_margin_db=0.0):
    """noise / noise_margin_db (21.12): пол P_cal по шуму (noise_floor); по умолчанию выключен — старые векторы не меняются."""
    if noise is not None and noise_margin_db and noise_margin_db > 0:
        calib = noise_floor(calib, noise, noise_margin_db)[0]
    z = np.arange(L.shape[0]) * dz_mm
    return L - np.interp(z, *calib)[:, None] + np.interp(z, *target)[:, None]


def resample(x, dz_mm, dx_mm, sample_pitch_mm=REF_SAMPLE_PITCH_MM, line_pitch_mm=REF_LINE_PITCH_MM):
    fz = sample_pitch_mm / dz_mm
    fx = line_pitch_mm / dx_mm
    xs = nd.gaussian_filter(x, (fz / 2.355, fx / 2.355), mode='nearest')
    nz = int(np.floor((x.shape[0] - 1) / fz)) + 1
    nx = int(np.floor((x.shape[1] - 1) / fx)) + 1
    zi = np.arange(nz) * fz
    xi = np.arange(nx) * fx
    Z, X = np.meshgrid(zi, xi, indexing='ij')
    return nd.map_coordinates(xs, [Z, X], order=1, mode='nearest'), sample_pitch_mm, line_pitch_mm


def gray(x, z_mm, gain=46.0, dr=60.0, tgc_sliders=(0,) * 8, depth_mm=None):
    depth_mm = depth_mm or (z_mm[-1] + (z_mm[1] - z_mm[0]))
    t = tgc_curve(z_mm, tgc_sliders, depth_mm)[:, None]
    g = PIVOT_GRAY + (256.0 / dr) * (x + (gain - G_REF) + t)
    return np.clip(np.round(g), 0, 255).astype(np.uint8)


def render(I, Q, dz_mm, dx_mm, calib, target, gain=46.0, dr=60.0, tgc_sliders=(0,) * 8, reference_raster=True,
           noise=None, noise_margin_db=0.0):
    L = level_db(I, Q)
    x = to_x(L, dz_mm, calib, target, noise, noise_margin_db)
    if reference_raster:
        x, dz_mm, dx_mm = resample(x, dz_mm, dx_mm)
    z = np.arange(x.shape[0]) * dz_mm
    return gray(x, z, gain, dr, tgc_sliders)
