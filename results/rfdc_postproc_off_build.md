# RF Data Control (C:\rx\rfdc_src): принудительное выключение пост-обработки Usgfw2 — сборка 24.11.2026

## Шаг 0 (TASK_registry_usgfw2_postproc.md)
- Бэкап: C:\rx\registry_backup\usgfw2_64_20261124.reg (24 391 026 байт); /reg:32 — ключа нет.
- Отчёт «до»: C:\rx\results\registry_usgfw2_postproc.md (для Artus\L15-7H40-A5\B Mode: FrameAvg Level=5, Rejection=0, ClearView Enabled=1, ClearView Index=301).

## Что изменено (файл:строка)
| файл:строка | что |
|---|---|
| sample\sampleDlg.cpp:8 | `#include <type_traits>` |
| sample\sampleDlg.cpp:477 | вызов `ForcePostprocOff(L"создание контролов B")` — после создания B-контролов (а) |
| sample\sampleDlg.cpp:982 | вызов после `put_ScanState(SCAN_STATE_RUN)` в CreateUsgControls (б); CreateUsgControls вызывается и при смене датчика |
| sample\sampleDlg.cpp:2039 | `ON_WM_CTLCOLOR()` |
| sample\sampleDlg.cpp:2191–2256 | `CsampleDlg::ForcePostprocOff(where)`: CreateUsgControl(data_view, IID_…, SCAN_MODE_B, 0) → put → get → Release; лог каждой записи/чтения с HRESULT; строка статуса; MessageBeep(MB_ICONEXCLAMATION), если не всё выключено |
| sample\sampleDlg.cpp:2259–2265 | `OnCtlColor`: строка статуса красная (220,0,0), если не всё выключено, иначе зелёная (0,110,0) |
| sample\sampleDlg.cpp:2645–2660 | OnInitDialog: окно удлиняется на одну строку (12 DLU + поле), внизу создаётся CStatic «Постобработка: …»; лог `[postproc] force_off` |
| sample\sampleDlg.cpp:3809 | вызов после Run в FreezeRun (б) |
| sample\sampleDlg.cpp:10910, 11131 | вызов после Run в RegsReset / RegsWrite (временный Freeze/Run вокруг записи регистров) (б) |
| sample\sampleDlg.cpp:11340, 11363, 11413 | вызов после put_ScanMode B / B+CFM / B+PW (б) |
| sample\sampleDlg.h:342–347 | объявления: ForcePostprocOff, m_lblPostproc, m_pp_bad, m_pp_text, OnCtlColor |
| sample\ScCompareWnd.cpp:84, 87–108 | заголовок окна «Сравнение» = база — «Постобработка: …» — статус серии (SetPostprocStatus, UpdateTitle) |
| sample\ScCompareWnd.h:27, 47–49 | объявления SetPostprocStatus, UpdateTitle, m_postproc, m_series |
| sc_interp.ini (rfdc_src и x64\Release) | добавлена секция `[postproc] force_off=1`; копии до правки: sc_interp.ini.bak_20261124_postproc |

Записываемые значения (типы — LONG по Usgfw2_h.h):
| контрол | запись | «выключено» | отсутствие контрола |
|---|---|---|---|
| IUsgFrameAvg | put_Current(1) | get_Current = 1 | ошибка (красным) |
| IUsgRejection2 | put_Current(0) | get_Current = 0 | ошибка (красным) |
| IUsgClearView | put_Enabled(0) | get_Enabled = 0 | ошибка (красным) |
| IUsgImageEnhancement | put_Enabled(0) | get_Enabled = 0 | ошибка (красным) |
| IUsgSpatialFilter | put_Enabled(0) | get_Enabled = 0 | «нет», не ошибка |
| IUsgAdaptiveGain | put_Enabled(0) | get_Enabled = 0 | «нет», не ошибка |

При `force_off=0` put_* не вызываются, только чтение; к строке добавляется «(force_off=0: не записывали)».
Gain, DynamicRange, TGC, Power, Frequency, iContrast, Focus, Depth, LineDensity, Palette, TX — не затрагиваются.

## Сборка
- MSBuild Release x64, exit 0: 0 ошибок, 75 предупреждений (столько же, что и до правки; в новых строках предупреждений нет).
- C:\rx\rfdc_src\x64\Release\artus_rf_data_control.exe — 448 000 байт, 24.11.2026 16:28.

## Какие контролы создались / прочитанные значения при первом запуске
Программа с прибором ещё не запускалась — данных нет. После запуска строки будут в
C:\rx\rfdc_src\x64\Release\sc_interp.log в виде:
`Постобработка [создание контролов B]: FrameAvg put_Current(1) hr=… ; get_Current hr=… -> …`
`[Run после создания контролов] Постобработка: FrameAvg=…, Rejection=…, ClearView=…, IE=…, Spatial=…, AGC=…`
Этот раздел заполняется после первого запуска.

## Исправление 24.11.2026 16:50 (TASK_rfdc_frameavg_fix.md, обе части)
| файл:строка | что |
|---|---|
| sample\sampleDlg.cpp:2234–2258 | один раз за запуск: FrameAvg get_Values -> get_Count, Item(i) -> шкала user-значений в sc_interp.log |
| sample\sampleDlg.cpp:2260–2261 | FrameAvg: put_Current(0) вместо 1; «выключено» = get_Current == 0; в строке «FrameAvg=0(off)», иначе число и красным |
| sample\sampleDlg.cpp:2268–2320 | NeatView: IUsgScanConverterPlugin::get_ScanConverter -> QI(IUsgfwScanConverterPlugin3) -> GetScanConverterObj -> QI(IID_ISpeckleReductionCtrl) (запасной путь — QI у фильтра); IsProcessingEnabled; если TRUE и force_off=1 — EnableProcessing(FALSE) и повторное чтение; для лога GetCurrentSetting, GetParameterFile; hr всех вызовов в лог |
| sample\sampleDlg.cpp:2324 | в строке статуса добавлено «NeatView=off/ON (из скан-конвертера)»; ON или нет интерфейса -> красным + сигнал |
| sample\sampleDlg.h:345 | m_pp_scale_logged |

Основание для FrameAvg: sc_interp.log 16:38:26 — put_Current(1) hr=0 -> get_Current = 2.
Сборка: exit 0, 0 ошибок, 75 предупреждений; artus_rf_data_control.exe 450 560 байт, 24.11.2026 16:50.
Значения после исправления — после следующего запуска (sc_interp.log).

## Метки плотности линий и глубины 24.11.2026 18:38 (TASK_rfdc_meta_labels.md)
| файл:строка | что |
|---|---|
| sample\ScInterp.h:112, 154–158 | SetSeriesMeta(); WriteSeries/WriteDumpFrame с метками и fps; m_uiMeta, m_seriesMeta |
| sample\ScInterp.cpp:348 | в начале серии метки копируются (значения на момент старта серии) |
| sample\ScInterp.cpp:376 | метки передаются в поток записи |
| sample\ScInterp.cpp:577 | в каждый dump_NNN_meta.txt: line_density_value, line_density_text, depth_mm, fps_measured |
| sample\ScInterp.cpp:595 | fps_measured = (кадров−1)·10⁶ / длительность_мкс — та же формула, что в строке лога «F8 серия … записана» |
| sample\ScCompareWnd.cpp:100 (+.h) | SetMetaStatus: «плотность=…, глубина=… мм» в заголовке окна «Сравнение» |
| sample\sampleDlg.cpp:2361–2400 | ScMetaUpdate(): b_lines_density_ctrl->get_Current, текст IDC_LINES_DENSITY_STATIC (вкладка B Controls), depth_ctrl->get_Current; лог при изменении |
| sample\sampleDlg.cpp:983 | метки при старте сканирования |
| sample\sampleDlg.cpp:1274 | при событии смены IUsgLineDensity (B) или IUsgDepth — лог и заголовок |
| sample\sampleDlg.cpp:2420 | при записи серии (кнопка / F8) — метки в лог и в серию |

Строка лога: `[запись серии] плотность=<текст>, глубина=<мм> мм (line_density_value=<число>)`.
Сборка: exit 0, 0 ошибок, 75 предупреждений; artus_rf_data_control.exe 455 168 байт, 24.11.2026 18:38.

## Метки в заголовках 24.11.2026 19:02 (TASK_rfdc_titles.md)
| файл:строка | что |
|---|---|
| sample\ScCompareWnd.cpp:106–118 | заголовок «Сравнения»: сначала «<плотность> \| <глубина> мм \| лучей N \| несовп. M \| Постобр.: OK / НЕ ВСЁ ВЫКЛ», затем статус серии, затем название окна; полная строка постобработки в заголовок больше не выводится |
| sample\ScInterp.h:117 | SizeMismatch() — счётчик «несовпадений размера» |
| sample\sampleDlg.cpp:2357 | ScInfoTimerProc — раз в секунду ScMetaUpdate |
| sample\sampleDlg.cpp:2381 | п.3: подпись пустая или «-» -> название из IUsgLineDensity::get_Current (Low, Medium S, Medium, Standard S, Standard, High, ≥1000 -> число) |
| sample\sampleDlg.cpp:2414–2425 | короткая строка для «Сравнения» и вторая строка главного окна «Плотность / Глубина / Лучей / Точек N x pointTime нс / Несовпадений размера» (beams, points, pointTime из ScFormat) |
| sample\sampleDlg.cpp:2826–2836 | окно удлинено ещё на одну строку; CStatic m_lblInfo под строкой «Постобработка»; таймер 0x5C09, 1000 мс |

Сборка: exit 0, 0 ошибок, 75 предупреждений; artus_rf_data_control.exe 457 728 байт, 24.11.2026 19:02.
