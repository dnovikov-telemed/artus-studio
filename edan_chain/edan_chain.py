# -*- coding: utf-8 -*-
"""
edan_chain.py — эталонная (reference) модель тракта отображения «как Edan AX8»
поверх Hilbert I+Q ArtUs. По этой модели ArtUs Studio (C++) должен давать тот же
8-битный кадр с точностью ±1 уровень.

Источник модели: проектный документ claude/GDR-1_Edan_gain_DR_TGC_model_20261210.md
(Edan raw -> серый: серый = 68,5 + 256/DR * [0,385*(raw-113) + (G-46)] + TGC*256/DR).
Здесь всё в дБ: x = 0,385*(raw-113) — уровень относительно опорной точки DR Edan.

Цепочка (один кадр):
 1. env = |I + jQ|;  L = 20*lg(env + 0,5)                              [дБ отсчётов Hilbert]
 2. x = L - P_cal(z) + T(z)                                             [дБ относительно опоры]
      P_cal(z) — калибровочный профиль ArtUs на CIRS (датчик x частота x мощность x фокус),
      T(z)     — целевой профиль ткани Edan (L12-5HQ, F 8~11) относительно опоры DR.
 3. Антиалиасинг и растр как у Edan: гауссово сглаживание x (FWHM = шаг выходного растра
    по каждой оси, в отсчётах входа), затем билинейная выборка на сетку
    line_pitch_mm x sample_pitch_mm (Edan: 0,151 x 0,0641 мм).
 4. TGC(z): n ползунков (по умолчанию 8, ход ±27,5 дБ) на равных интервалах глубины, узлы в серединах
    интервалов, линейная интерполяция, затем гауссово сглаживание sigma = 0,5 интервала (режим pou).
    Равные ползунки -> ровный подъём; один ползунок до упора -> пик +16,8 дБ, полуширина ~8 мм (как Edan).
 5. серый = clip(round(68,5 + 256/DR * (x + (G - 46) + TGC(z))), 0, 255).

Gain G — сдвиг в дБ (1 ед. = 1 дБ, опорное 46). DR — дБ на весь диапазон 0–255,
вращение вокруг опорной точки (ткань почти не меняет яркость при смене DR).
"""
import numpy as np
from scipy import ndimage as nd

PIVOT_GRAY = 68.5
G_REF = 46.0
EDAN_LINE_PITCH_MM = 0.151    # 254 луча на ~38,4 мм
EDAN_SAMPLE_PITCH_MM = 40.0 / 624
TGC_SLIDER_RANGE_DB = 27.5     # ход ползунка TGC ±27,5 дБ: один ползунок до упора даёт пик +16,8 дБ (как Edan)


def load_profile(path):
    d = np.loadtxt(path, delimiter=',', comments='#')
    return d[:, 0], d[:, 1]


def tgc_curve(z_mm, sliders_db, depth_mm, mode='pou'):
    """Проверено по Edan 10.12 (снимки TGC, C:\rx\recordings\GDR1\Edan_20261210\TGC):
       все ползунки на одну величину -> ровный подъём +7,0 дБ (разброс ±0,4 дБ на 3–39 мм) -> Edan = 'pou';
       один ползунок до упора -> пик +16,8 дБ, полуширина 8 мм -> при 'pou' (пик 0,61 значения)
       ход ползунка ±27,5 дБ (TGC_SLIDER_RANGE_DB).
       mode='bump' (не Edan, оставлен для сравнения): как измерено у Edan — один ползунок даёт горб с пиком,
         равным значению ползунка, и полушириной 1,6 интервала (8 мм при 8 ползунках на 40 мм):
         TGC = sum_k s_k * exp(-(z - z_k)^2 / (2 sigma^2)), sigma = 0,68 интервала.
         Неизвестно, как Edan ведёт себя при всех ползунках вверх (будет ли рябь) — проверить.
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


def to_x(L, dz_mm, calib, target):
    z = np.arange(L.shape[0]) * dz_mm
    return L - np.interp(z, *calib)[:, None] + np.interp(z, *target)[:, None]


def resample(x, dz_mm, dx_mm, sample_pitch_mm=EDAN_SAMPLE_PITCH_MM, line_pitch_mm=EDAN_LINE_PITCH_MM):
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


def render(I, Q, dz_mm, dx_mm, calib, target, gain=46.0, dr=60.0, tgc_sliders=(0,) * 8, edan_raster=True):
    L = level_db(I, Q)
    x = to_x(L, dz_mm, calib, target)
    if edan_raster:
        x, dz_mm, dx_mm = resample(x, dz_mm, dx_mm)
    z = np.arange(x.shape[0]) * dz_mm
    return gray(x, z, gain, dr, tgc_sliders)
