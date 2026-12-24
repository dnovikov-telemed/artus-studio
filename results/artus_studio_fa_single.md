# TASK_artus_studio_fa_single.md — одна вкладка Frame Averaging, спокойные сообщения, проверка CPU/GPU

Дмитрий, итог (24.12.2026, без прибора: прибор не запускался, все проверки — по записям и в тестовом режиме `[test] no_device=1`).

## 1. Что сделано (кратко)

| Пункт | Что сделано | Где |
|---|---|---|
| 1 | Вкладка Frame Averaging работает с тем, что на экране. ACI включена — крупная строка **Acts on: ACI picture**, список Off / Traditional 1 / 2 / 3 / Adaptive и три ползунка Adaptive: Strength 0.05–1.5 с, Motion threshold 0.5–15 дБ, Window 0.5–3 мм (ini `[aci_fa]`). В Traditional ползунки неактивны, рядом показано τ. ACI выключена — **Acts on: native picture** и прежние элементы `[fa]`. Ползунки другого режима скрыты; F2 переключает вкладку сразу | `ScFaPage.cpp/.h` (переписаны), `sampleDlg.cpp` (OnScFa, ScFaPageSync) |
| 2 | Список FA остался и на вкладке ACI, оба списка синхронны (снимок `win_after_error.png`: на ACI «Adaptive», на FA «Adaptive»). Shift+F12 — как раньше. Shift+F2 при включённой ACI `[fa]` не меняет: сообщение **ACI is on: use Shift+F12** + звук | `sampleDlg.cpp` (ScHandleKey) |
| 3 | Строка состояния на вкладке, примерно 2 раза в секунду, без записи в журнал при каждом обновлении: `Adaptive: new-frame weight 0.12, moving 8 %, 22 ms` (для Traditional — вес и интервал) | `sampleDlg.cpp` (ScAciFaLiveText, ScFaTick), `ScDisplay.cpp` (GetAciFaLive) |
| 4 | Карта движения (F3) при включённой ACI — **сделана для Adaptive** (красные точки там, где m > T; before_lcc и after_gray). В Off/Traditional кнопка «Motion map (F3)» скрыта, F3 сообщает «Adaptive only» | `ScDisplay.cpp`, `AciChain.h` (AdMotion — только чтение) |
| 5 | Значения по умолчанию `[aci_fa]` не менялись (tau 0.20 с, порог 2.34 дБ, окно 1.00 мм — `AciChain.h:133–135`); режим сохраняется как раньше | — |
| 6 | Ползунки: одна строка журнала после остановки на 250 мс | `sampleDlg.cpp` (ScFaSliderMoved, таймер 0x5C31) |
| 7 | Обычные подтверждения — спокойная строка под изображением (5-я строка статуса, обычный шрифт, цвет палитры ScDarkUi), исчезает через 3 с; поверх изображения при переключениях ничего не пишется. Ошибки — красным, предупреждения — янтарным (6 с), звук сохранён; при ошибке в длинном отчёте F9 сама ошибка выносится в начало строки. Если строка не видна (окно свёрнуто / панель за экраном) — мелкий серый текст в углу изображения на 1.5 с. ini `[display] messages=status|overlay` (по умолчанию status; overlay — крупный текст на изображении, как раньше) | `sampleDlg.cpp` (ScMsgLine, ScMsg, ScBanner), `ScDarkUi.h` (warn / error), `ScDisplay.cpp` (SetCornerNote) |
| 8 | CPU/GPU: см. раздел 4 | `ScSysInfo.cpp/.h` (новые), `ScD3D.cpp/.h`, `CSettingsControls.cpp/.h`, `ScRecorder.cpp/.h` |

## 2. Проверки §3 без прибора

### 2.1. Побитовое совпадение «до / после»
Утилита `rfdc_src\tools\fa_single\fa_single.cpp` собрана дважды: из исходников коммита 296bbdf (`tools\fa_single\ref`) и из текущих. Живой порядок: compound Intake + Output на каждый подкадр → AciFa::ProcessL (before_lcc, 4 потока) → AciChain::Render (LCC вкл.).
- 2 записи (шея HILB1 19.52.13, точка 3 → AciHilbert, 22.2 мс; Leeds COMP1 17.50.11, точка 4, 36 мс) × 2 пресета (Steady, Tracking) × 5 режимов FA (Off, Trad 1/2/3, Adaptive) × 17 выходов = **340 хэшей** усреднённого L и серого изображения; плюс `[fa]` (FrameAverager на 8-битных кадрах, simple и sigma) — **68 хэшей**.
- `ref_hash.txt` и `new_hash.txt` — по **408 строк**, `fc /b` = 0 (совпадают полностью). Файлы: `C:\rx\results\fa_single\ref_hash.txt`, `new_hash.txt`, `fa_new_hash.txt`.
- Повторно `speed2 cmp` на текущих исходниках: `RESULT: ALL CHECKS PASSED (failures 0)` (`rfdc_src\tools\speed2\speed2_cmp_out.txt`).

### 2.2. Таблица FA с compound (`C:\rx\results\fa_single\fa_new_table.txt`)
Изменение между соседними выходами = среднее |L_k − L_(k−1)|, дБ, по зоне глубин; «moving» — доля отсчётов с m > T (Adaptive); «weight» — вес нового кадра (Adaptive — среднее k, Traditional — α). 17 выходов на запись (в записях по 20 подкадров).

| Запись | Пресет | Режим | ΔL 5–15 мм | ΔL 35–45 мм | moving, % | weight |
|---|---|---|---|---|---|---|
| шея (движение), 22.2 мс | Steady | Off | 2.996 | 1.444 | — | 1 |
| | | Traditional 3 | 1.718 | 0.699 | — | 0.359 |
| | | Adaptive | 2.234 | 0.389 | 38.2 | 0.270 |
| | Tracking | Off | 3.929 | 1.890 | — | 1 |
| | | Traditional 3 | 1.773 | 0.679 | — | 0.359 |
| | | Adaptive | 2.849 | 0.381 | 42.0 | 0.312 |
| Leeds (статичный фантом), 36 мс | Steady | Off | 0.018 | 0.319 | — | 1 |
| | | Traditional 3 | 0.011 | 0.200 | — | 0.513 |
| | | Adaptive | 0.004 | 0.077 | 0.0 | 0.164 |
| | Tracking | Off | 0.015 | 0.272 | — | 1 |
| | | Traditional 3 | 0.009 | 0.170 | — | 0.513 |
| | | Adaptive | 0.003 | 0.065 | 0.0 | 0.164 |

Потерянных кадров в офлайн-прогоне нет по построению (последовательная обработка); в живом пути — раздел 2.3.

**Adaptive на статичном фантоме.** На записи Leeds Adaptive усредняет в полную силу: moving 0.0 %, вес 0.164 = минимум для τ 0.20 с при 36 мс (1 − e^(−36/200) = 0.165); шум на 35–45 мм падает с 0.319 до 0.077 дБ (в 4.1 раза), сильнее Traditional 3 (0.200 дБ). Если на приборе Adaptive на фантоме покажется слабым — в строке состояния будет видно почему: при движении датчика или большом межкадровом шуме moving растёт. На «живой» записи COMP1 20.01.41 (рука) при пороге 2.34 дБ moving 59 % (раздел 2.3), на шее — 38 %. Перебор порога на шее (Steady): 3 дБ → 26.9 %, 4 дБ → 17.8 %, 5 дБ → 12.8 %, 6 дБ → 9.7 %; на Leeds при любом пороге 1–8 дБ moving ≤ 0.6 %. **Предложение (по умолчанию не менял):** если на фантоме в строке состояния moving больше 20 %, попробовать Motion threshold 4 дБ; если и тогда moving выше 20 % при неподвижном датчике — это шум, а не движение, и Traditional 3 будет честнее.

### 2.3. Живой путь ScOwnDisplay без прибора (`C:\rx\results\fa_single\rt\speed_rt.txt`)
COMP1 20.01.41 по кругу с периодом 22.2 мс, LCC вкл., окно 1250×875.

| Пресет, потоки | FA | Выход/с | Потеряно | Задержка средн./95 % / макс, мс |
|---|---|---|---|---|
| Steady 8 | Off | 45.1 | 0 | 32.2 / 44.9 / 57.5 |
| Steady 8 | Trad 3 | 45.0 | 0 | 32.5 / 44.8 / 60.9 |
| Steady 8 | Adaptive + F3 | 43.0 | 0 | 69.6 / 83.3 / 113.7 |
| Tracking 8 | Off | 25.5 | 0 | 85.7 / 121.3 / 145.8 |
| Tracking 8 | Trad 3 | 24.0 | 0 | 87.8 / 121.0 / 146.1 |
| Tracking 8 | Adaptive + F3 | 22.6 | 0 | 100.8 / 132.7 / 170.6 |
| Tracking 8, SSE2 | Adaptive | 19.3 | 0 | 100.3 / 139.8 / 168.3 |
| Steady 4, 4 лог. CPU | Adaptive | 44.1 | 0 | 59.1 / 79.9 / 101.0 |
| Tracking 4, 4 лог. CPU | Adaptive | 23.3 | **174** | 399.7 / 471.5 / 505.0 |
| Tracking 4, 8 лог. CPU | Adaptive | 22.3 | 0 | 94.9 / 133.9 / 168.5 |

Строка состояния вкладки (то, что покажет программа) в Adaptive: вес 0.105…1.000, moving 59.0 % (Steady). Adaptive добавляет около 20 мс расчёта к Steady (часть «comp» 14.9 → 38.3 мс). На 4 логических CPU (≈2 ядра) Tracking + Adaptive не успевает — для этого добавлена честная строка (раздел 4).

### 2.4. Интерфейс без прибора (`C:\rx\results\fa_single\ui\fa_ui_test.txt`, снимки там же)
`rfdc_src\tools\fa_single\fa_ui_test.py`: ini копируется, ставится `[test] no_device=1`, после прогона ini возвращается из копии (ключа `no_device` в ini нет — проверено в конце прогона). Строка теста в журнале подтверждена, захвата кадров не было.
- При старте (ini `[aci] enabled=1`): «Acts on: ACI picture» (`fa_tab_aci_on_start.png`).
- Список режима → trad3 / adaptive / trad1 / off / adaptive: ini `[aci_fa] mode` каждый раз совпал (5 из 5 OK); ползунки активны только в Adaptive; кнопка карты движения — только в Adaptive (`fa_tab_aci_trad3.png`, `fa_tab_aci_adaptive.png`).
- Ползунки: Strength 20 → 35 (15 шагов) → `tau_adaptive_s=0.35`; Threshold 234 → 400 (166 шагов) → `thr_adaptive_db=4`; Window 20 → 30 → `win_adaptive_mm=1.5`; в журнале ровно по **одной** строке на каждую остановку (`sc_interp_ui.log`, строки «slider released»).
- Shift+F2 при ACI: в журнале `[FA] [Shift+F2] ACI chain is on: [fa] not changed`, `[fa] on` в ini остался 0, сообщение «ACI is on: use Shift+F12» (`win_shift_f2_aci_on.png`). Окно в этом сеансе не получает фокус, поэтому Shift подан тестовым сообщением (WM_MESSAGE_SC_KEY, lParam 0x5348 — состояние Shift ставится только на время вызова).
- F2 → «Acts on: native picture», прежние элементы `[fa]` (`fa_tab_native.png`); флажок FA → `[fa] on=1`; F2 снова → «Acts on: ACI picture».
- Снимки окна после: F2 (`win_after_f2_off.png`, `win_after_f2_on.png`), FA (`win_after_fa_native.png`), compound (`win_after_compound.png`), LCC (`win_after_lcc.png`), ошибки ini + F9 (`win_after_error.png`: красная строка «ERROR in ini [display]: messages=bogus …» под изображением). На изображении крупного текста нет ни в одном снимке.
- Вкладка Settings: `Computer: 12th Gen Intel(R) Core(TM) i7-1265U; 10 physical cores (12 logical); ACI kernels AVX2 (ini simd=auto); threads: compound 8, ACI 4; GPU Intel(R) Iris(R) Xe Graphics, driver 32.0.101.7085; output GDI` (`settings_tab.png`).

## 3. Что изменилось в интерфейсе (английский, без «наш»)
- Вкладка Frame Averaging — раздел 1.
- 5-я строка статуса под изображением — сообщения; ini `[display] messages=status|overlay` (`PutDefault status`).
- Settings — строка «Computer: …».
- Вкладка Compound — при потере подкадров: `WARNING: the computer does not keep up with <preset> - subframes are lost (N physical cores); Steady or a lighter frame averaging` (5 с после последней потери; в строке сообщений — один раз за эпизод, после 10 с без потерь).

## 4. Пункт 8: разные компьютеры (проверка, без переделки speed2)
- **Нет привязки к производителю:** поиск `cuda|nvapi|ags|igdext|OpenCL|nvml` по `rfdc_src\sample` — совпадения только OpenClipboard / dxtrans.h (Windows SDK). Используются только D3D11 / DXGI / CPUID.
- **Direct3D:** уровни 11_0 → 10_1 → 10_0 (`ScD3D.cpp`, массив `lv`); ошибка создания → GDI с сообщением (было). Добавлено: DXGI_ERROR_DEVICE_REMOVED / RESET → текст с причиной (`GetDeviceRemovedReason`) и переход на GDI без остановки; тестовые ключи `[test] d3d_warp=1`, `[test] d3d_lose_after=N`.
  - WARP против GDI (RenderK + палитра): 529 кадров, 578 593 750 пикселей, разница больше 1 уровня — 0, максимальная разница 0 (100.0000 %), адаптер «Microsoft Basic Render Driver, feature level 11_0».
  - Имитация потери устройства на 200-м Present: `ERROR: Direct3D 11 output failed (graphics device lost: DXGI_ERROR_DEVICE_REMOVED …) - GDI output used`, вывод продолжился (885 выходов), потерь 0.
- **SIMD:** ini `[aci] simd=auto|avx2|sse2` (по умолчанию auto). AVX2 только после CPUID + XGETBV (`AciSimd.cpp`); `simd=avx2` на CPU без AVX2 → строка ERROR и SSE2. `AciSimdAvx2.obj` (`/arch:AVX2`) определяет только 33 функции `AciAvx2::*` и константы — инлайн-функции общих заголовков в него не попали (`rfdc_src\tools\fa_single\avx_symbols.txt`).
- **SSE2 против AVX2:** уровень |ΔL| ≤ 0.000023 дБ (порог 0.02); Tracking ax3 |ΔL| ≤ 0.002883 дБ; остальные пресеты побитово (`speed2_cmp_out.txt`, перепроверено сегодня).
- **Время, мс, средн./95 % (COMP1 20.01.41, `speed2_prof_out.txt`):**

| | SSE2 4 потока | SSE2 8 | AVX2 4 | AVX2 8 |
|---|---|---|---|---|
| Steady Output | 18.42 / 20.25 | 14.85 / 16.45 | 9.95 / 10.98 | 10.32 / 10.98 |
| Tracking ax3 Intake | 13.51 / 15.27 | 12.51 / 14.26 | 12.04 / 14.55 | 11.07 / 12.03 |
| Tracking ax3 Output | 37.54 / 65.16 | 30.46 / 53.00 | 24.27 / 41.65 | 22.34 / 42.65 |
| Hilbert (шея) | 3.39 / 4.16 | 2.86 / 3.02 | 2.26 / 2.48 | 1.80 / 1.91 |

- **Потоки:** `[aci] threads` = min(ini, 8, физические ядра); `[compound] threads=0` (авто) = min(8, физические ядра), значение из ini — не больше физических ядер. Здесь 10 физических (2P + 8E), 12 логических → compound 8, ACI 4.
- **Журнал и header.json:** при старте и по F9 строка `[SYS]` (CPU, ядра, путь AVX2/SSE2, потоки, GPU, драйвер, вывод); в header.json серии и RF-записи — блок `"system"`.
- **На других компьютерах программа не проверялась** — только этот (i7-1265U, Iris Xe). Слабый ПК имитирован ограничением CPU: на 4 логических CPU Tracking теряет подкадры (174 за 30 с), на 8 — нет.

## 5. Что осталось Дмитрию на приборе (по порядку)
1. Запустить `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe`, датчик L15-7H40-A5 на CIRS 040GSE, сканирование B.
2. Нажать F11 — откроется окно «Сравнение»; убедиться, что оно открылось, и вернуться в главное окно (щелчок по нему).
3. Если ACI выключена — F2. Открыть вкладку **Frame Averaging**: вверху крупно «Acts on: ACI picture».
4. В списке Mode выбрать Traditional 3, затем Adaptive. На вкладке ACI список FA показывает то же. Под изображением — спокойная строка подтверждения, исчезает через 3 с; на изображении текста нет.
5. Adaptive, датчик неподвижен: строка состояния вкладки `Adaptive: new-frame weight …, moving … %, … ms` обновляется примерно 2 раза в секунду. Записать вес и moving. Повести датчик — moving растёт, вес → 1.
6. F3 — на изображении красная карта движения (только в Adaptive); F3 ещё раз — выключить. В Traditional кнопки нет, F3 сообщает «Adaptive only».
7. Подвигать ползунки Strength / Motion threshold / Window: подтверждение под изображением, в журнале одна строка после каждой остановки.
8. Shift+F2 при включённой ACI: строка «ACI is on: use Shift+F12» (янтарная) + звук, `[fa]` не меняется. Shift+F12 — режимы по кругу, обе вкладки синхронны.
9. F2 (ACI выкл.): вкладка показывает «Acts on: native picture»; Shift+F2 включает/выключает прежнее FA; F2 — обратно.
10. Вкладка Compound: выключить/включить Compound; F12 (LCC) — подтверждение строкой, ничего поверх изображения.
11. Сделать короткую запись так, как вы обычно пишете (запись входа или RF-запись): строка под изображением и звук в начале и в конце, как раньше; в header.json записи есть блок `"system"`.
12. Вкладка Settings: строка «Computer: …»; выбрать Direct3D 11 — строка «in use: Direct3D 11», картинка как в GDI; вернуть GDI.
13. Пресет Tracking + Adaptive: на вкладке Compound нет строки WARNING и «subframes lost» не растёт (на этом ПК не должно быть).
14. Если на фантоме при неподвижном датчике moving больше 20 % — поставить Motion threshold 4 дБ и сообщить мне оба значения moving.
15. По желанию: в `sc_interp.ini` `[display] messages=overlay`, F9 — крупный текст на изображении, как раньше; вернуть `status`, F9.

## 6. Файлы
- Исходники: `rfdc_src\sample\` — ScFaPage.*, sampleDlg.*, ScDisplay.*, ScD3D.*, ScSysInfo.* (новые), CSettingsControls.*, ScRecorder.*, ScDarkUi.*, AciChain.h, ScCalibRun.cpp, sample.vcxproj(.filters). Копии до правок — `*.bak_20261224c`.
- Проверки: `rfdc_src\tools\fa_single\` (fa_single.cpp, b.bat + run.txt: build / hash / table / avx; fa_ui_test.py), `rfdc_src\tools\speed_rt\` (cases.txt: столбцы fa / map / test).
- Результаты: `C:\rx\results\fa_single\` (хэши, таблица, rt\speed_rt.txt, ui\ — снимки и журнал).
