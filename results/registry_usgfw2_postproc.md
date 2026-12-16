# Реестр Usgfw2: настройки пост-обработки (только чтение), 24.11.2026

## Бэкап
| вид | файл | результат |
|---|---|---|
| /reg:64 | C:\rx\registry_backup\usgfw2_64_20261124.reg | экспортирован, 24 391 026 байт |
| /reg:32 | — | ключа HKLM\SOFTWARE\TELEMED\Usgfw2 нет ("unable to find the specified registry key") |
| NeatView DLLs | C:\rx\registry_backup\neatview_dlls_1_20261124.reg ({0ABDE8E1-…}), neatview_dlls_2_20261124.reg ({F27413B6-…}) | экспортированы |

## Дерево HKLM\SOFTWARE\TELEMED\Usgfw2 (/reg:64)
- Всего подключей (рекурсивно): 20 277.
- Значения в корне: LogFile = C:\Program Files\Telemed\Common\log.txt; Cineloop Size = 104857600.
- Первый уровень (25): AcuVista1, Artus, ArtusOEM11, Beamformers, ClarUs RevA, Densus, EchoBlaster128, EchoBlaster128revC, EchoBlaster64, LogicScan 128 RevA, LogicScan 128 RevB, LogicScan 64, LogicScan 64 RevB, MicrUs, MicrUs Pro, MicrUs ProB, MicrUsC, MicrUsE, Probes, Site-Rite N, SiteRite 128, SiteRite 64, SmartUs, SmartUs RevC, SpectrUs.
- Ключи датчика: Artus\L15-7H40-A5, Artus\L15-7H40-A5,ver.2, Probes\L15-7H40-A5, Probes\L15-7H40-A5,ver.2.
- Подключи Artus\L15-7H40-A5: B Mode, ClearView Filter Data, Color Doppler (CFM, Power Doppler\DPDI, Power Doppler\PDI, PW), Contrast Mode, Focus Mode01, Focus Mode02, M mode, NeatView/PureView/QuickView/Speckle CD/TrueView Filter Data.

## Таблица (датчик L15-7H40-A5)
Полная таблица по всем 7 994 подключам с подходящими значениями: C:\rx\results\registry_usgfw2_postproc_all_rows.txt.

| путь (от Usgfw2\) | FrameAvg Level | Rejection | ClearView Enabled | ClearView Index | прочее |
|---|---|---|---|---|---|
| Artus\L15-7H40-A5 | 3 | 0 | — | — | ElastoFrameAvg Level=6; ElastoFrameRejection=0; ElastoNoiseRejection=0; Speckle CD Enabled=1; Speckle CD Index=1 |
| Artus\L15-7H40-A5\B Mode | 5 | 0 | 1 | 301 | — |
| Artus\L15-7H40-A5\Contrast Mode | 1 | 0 | 0 | 301 | Speckle CD Enabled=0; Speckle CD Index=0 |
| Artus\L15-7H40-A5\M mode | — | 0 | — | — | — |
| Artus\L15-7H40-A5\Color Doppler | — | — | — | — | Speckle CD Enabled=1; Speckle CD Index=1 |
| Artus\L15-7H40-A5\Color Doppler\CFM | 7 | — | — | — | Speckle CD Enabled=1; Speckle CD Index=1; FrameAvg Data=(массив) |
| Artus\L15-7H40-A5\Color Doppler\Power Doppler | 7 | — | — | — | FrameAvg Data=(массив) |
| Artus\L15-7H40-A5\Color Doppler\PW | — | — | — | — | Spectral Avg=0 |
| Artus\L15-7H40-A5\ClearView Filter Data | — | — | — | — | Data File=%ProgramFiles%\Telemed\Common\Linear_12lmh.par; Data Indexes=1 2 5 7 11 |
| Artus\L15-7H40-A5\NeatView Filter Data | — | — | — | — | Data File=…\l15-7h40_nv.srp |
| Artus\L15-7H40-A5\PureView Filter Data | — | — | — | — | Data File=…\l15-7h40_pv.srp |
| Artus\L15-7H40-A5\QuickView Filter Data | — | — | — | — | Data File=…\hl1225128a.srp |
| Artus\L15-7H40-A5\TrueView Filter Data | — | — | — | — | Data file=…\TrueViewLinear.srp |
| Artus\L15-7H40-A5\Speckle CD Filter Data | — | — | — | — | CFM Data file=…\sp2cfmdpdi.srp; PDI Data file=…\sp2pdi.srp |
| Artus\L15-7H40-A5,ver.2 | 3 | 0 | — | — | как у L15-7H40-A5 |
| Artus\L15-7H40-A5,ver.2\B Mode | 5 | 0 | 1 | 7 | — |

## CalibrationEnabled
Значение "CalibrationEnabled" в HKLM\SOFTWARE\TELEMED\Usgfw2 (/reg:64) не найдено ни в одном подключе.

## NeatView DLLs
| ключ | 1 | 2 | 3 |
|---|---|---|---|
| HKLM\SOFTWARE\Classes\CLSID\{0ABDE8E1-A253-4850-994D-D39C7538F48F}\NeatView DLLs (Ultrasonic B-mode ScanConverter, C:\WINDOWS\System32\usgfw.dll) | specklefilter21cim.dll | specklefilter21imcuda.dll | unsupported |
| HKLM\SOFTWARE\Classes\CLSID\{F27413B6-A115-40E3-9EC5-08EC1880380F}\NeatView DLLs (Ultrasound 2D ScanConverter-Mixer, C:\WINDOWS\System32\scncvntr.ax) | specklefilter21cim.dll | specklefilter21imcuda.dll | unsupported |

В /reg:32 ключей "NeatView DLLs" нет (0 совпадений).

| файл | есть | размер, байт | дата |
|---|---|---|---|
| C:\Windows\System32\specklefilter21cim.dll | да | 14 848 | 2026-11-10 14:18 |
| C:\Windows\System32\specklefilter21imcuda.dll | да | 17 408 | 2026-11-10 14:18 |

## Файлы "Data file" (C:\Program Files\Telemed\Common)
| файл | есть | размер, байт | дата |
|---|---|---|---|
| Linear_12lmh.par | да | 6 697 | 2005-08-15 19:20 |
| l15-7h40_nv.srp | да | 340 | 2023-08-02 17:10 |
| l15-7h40_pv.srp | да | 380 | 2023-09-14 15:20 |
| hl1225128a.srp | да | 340 | 2011-09-01 14:31 |
| TrueViewLinear.srp | да | 116 | 2026-05-12 16:18 |
| sp2cfmdpdi.srp | да | 180 | 2008-11-29 18:12 |
| sp2pdi.srp | да | 180 | 2008-11-29 18:13 |

## Разрядность exe (PE Machine)
| файл | Machine | |
|---|---|---|
| C:\rx\rfdc_src\x64\Release\artus_rf_data_control.exe | 0x8664 | x64 |
| C:\rx\rfdc_src\x64\Release\artus_rf_data_control_64.exe | 0x8664 | x64 |
