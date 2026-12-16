# Отчёт: TASK_scinterp_layout_kernels.md (ScInterp: ядра, раскладка «по габариту», время на кадр) — 25.11.2026

Сборка Release x64 тем же способом (MSBuild sample.sln, /t:sample:Rebuild): exit 0, **0 ошибок, 75 предупреждений — столько же, сколько до правки** (новых нет).
`C:\rx\rfdc_src\x64\Release\artus_rf_data_control.exe` — 476 160 байт, 25.11.2026 14:37.
Копии до правки: `sample\{ScInterp.cpp, ScInterp.h, sampleDlg.cpp, sampleDlg.h, ScCompareWnd.cpp, ScCompareWnd.h}.bak_20261125`, `x64\Release\sc_interp.ini.bak_20261125`.
Реестр, TX, мощность, частота, пульсер — не трогались.

## Изменённые файлы и строки
| файл:строка | что |
|---|---|
| ScInterp.h:45 | `enum ScKernel` (BILINEAR, CATROM, LANCZOS2, LANCZOS3), ScKernelName/Id/FromId |
| ScInterp.h:85–103 | ScMap: таблицы `kidx[k]/kw[k]` с носителем KN = {2, 4, 4, 6}; maxWeightSumErr; таблицы вдоль луча (aOff/aCnt/aIdx/aW, axialAA); layoutMode, scalePxPerMm, fillOutside, layoutNote |
| ScInterp.h:129–135 | SetKernel/GetKernel/ModeKernel, LastRenderMs, LayoutText |
| ScInterp.h:177–188 | `static RenderK(..., ScKernel)` (public, для офлайн-проверки); Render(mode) -> RenderK; m_kernel; накопители времени; NoteRenderTime |
| ScInterp.cpp:85–123 | LanczosA(s, a) = a·sin(πs)·sin(πs/a)/(πs)² (для a=3 — то же выражение, что прежняя Lanczos3); CatRom (B=0, C=0.5); имена ядер |
| ScInterp.cpp:125–196 | BuildKernels: все 4 таблицы, нормировка на сумму, у края — крайний луч; проверка суммы весов; таблицы треугольного усреднения вдоль луча (если шаг dv > 1 точки на ряд) |
| ScInterp.cpp:246–300 | StatusText: «НАШЕ ЯДРО (F7): <имя>», «[ядро F7: …]», «Render N.N мс», «Раскладка: …»; LayoutText; NoteRenderTime (раз в 100 кадров — лог: режим/ядро, interim w×h, лучей×точек, среднее и макс. мс) |
| ScInterp.cpp:444–463 | InInterimBufferCB: в F6/F7 тот же кадр считается в свой буфер — только для замера времени (экран не трогается; см. ограничение 1) |
| ScInterp.cpp:611–660 | RenderK: ядро по таблице; вдоль луча — линейно как раньше или усреднение; при fillOutside пиксели вне изображения = 0 |
| ScInterp.cpp:689–713 | серия F8: на кадр все 4 ядра из одного input -> `_interim_bilinear/_catrom/_lanczos2/_lanczos3.bin`, `_interim_ours.bin` = lanczos3; время каждого |
| ScInterp.cpp:739–747 | meta: kernel_live, kernel_f7, axial_aa, axial_aa_rows, layout_mode, scale_px_per_mm, interim_w, interim_h, weight_sum_max_err, render_ms_bilinear/_catrom/_lanczos2/_lanczos3 |
| ScInterp.cpp:856–895 | BuildScMap: [map] fit=1 — проверка «линейный» (наклон лучей GetCoordinates4 одинаков и ≈0), Wmm = \|x_посл − x_перв\| + шаг, Hmm = (points−1)·dz + d0, s = min(W/Wmm, H/Hmm), по центру по горизонтали, ряд 0 = d0; u, v из s без PixelsToUnits; иначе «раскладка по габариту: только линейные датчики, оставлено SDK» |
| ScInterp.cpp:923–950 | масштаб SDK (пикс/мм по центру); «Раскладка: SDK, s = …»; [kernel] axial_aa (нет ключа — 0, как раньше); в лог карты — axial_aa, число рядов с усреднением, max \|Σw−1\| |
| sampleDlg.cpp:904, 2147–2158 | ScLoadKernelFromIni: [kernel] lateral (catrom\|lanczos2\|lanczos3, по умолчанию lanczos3) при старте и по F9 |
| sampleDlg.cpp:2502–2516 | F7: если F7 уже включён — следующее ядро по кругу Кэтмулл-Ром → Ланцош 2 → Ланцош 3 → …; иначе включить F7 с текущим ядром; лог «F7: наше ядро — …» |
| sampleDlg.cpp:2166, 2381 | заголовок главного окна обновляется раз в секунду (Render, раскладка), без перерисовки, если текст не изменился |
| sampleDlg.cpp:2433–2453 | короткая строка «Сравнения» начинается с ядра; вторая строка главного окна: «… Ядро: … Render N.N мс Раскладка: …» |
| sampleDlg.cpp:2462–2468 | в meta серии: img_w, img_h, dpi_aware, dpi_awareness_actual, windows_scale_percent (GetDpiForWindow/96·100), real_system_scale_percent |
| ScCompareWnd.cpp:276 | подпись правой панели: «наш: <ядро> (F7)» |
| x64\Release\sc_interp.ini | п.3.2: dpi_aware=1, img_w=1000, img_h=700, [map] fit=1, [kernel] lateral=lanczos3, axial_aa=1 |

## Ответ на п. 3.1 (размер interim)
По коду (не по прибору — с прибором не запускалось):
- interim не задаётся отдельно: его размер = прямоугольник вывода микшера. `sampleDlg.cpp:267` — `mixer_control->SetOutputRect(img_x, img_y, img_x+img_w, img_y+img_h)`; затем размер выхода читается `GetCurrentMediaType` (sc_interp.log 24.11 19:04:19: «SetOutputRect(20,40,532,552)» -> «Размер выхода/interim: 512x512, 32 бит — из GetCurrentMediaType» -> «карта … 512/512»).
- img_w/img_h пересчитываются в логические пиксели только если процесс НЕ DPI-aware (`sampleDlg.cpp:2549`, MulDiv(img_w, 96, realDpi)). При dpi_aware=1 пересчёта нет -> ожидается SetOutputRect(20,40,1020,740) и interim 1000×700.
- На этом компьютере масштаб 100 % (лог 24.11: GetDpiForWindow=96, GetDpiForSystem=96), поэтому dpi_aware здесь на размер не влияет.
- Проверить по sc_interp.log после запуска: строки «Mixer: … SetOutputRect(…)», «Размер выхода/interim: …», «карта … столбцов в изображении …/1000, рядов …/700».
- Внимание: [view] layout=0 (оставлено как было) — координаты элементов окна как в оригинале; изображение 1000 px шириной с x=20 заходит на область графика RF (550..750) и правую колонку. Если мешает — [view] layout=1.

## Проверки п. 5
1. **Регрессия (fit=0, axial_aa=0)** — офлайн-программа `regtest.exe` (scratchpad\regtest\regtest.cpp): новый RenderK из текущего `ScInterp.cpp` на input каждой сохранённой серии против файлов прежней сборки.
   Серии series_000…021 (все 22), кадры 0 и 19 = 44 кадра по 262 144 пикселя, лучей 64/96/192/384, точек 546/710/793:
   **F6 билинейная — отличий 0, F7 Ланцош 3 — отличий 0 во всех 44 кадрах** (побитно).
2. **Сумма весов**: max |Σw − 1| по всем таблицам = 1.8e-7 … 2.4e-7 (float); пишется в лог карты и в meta (weight_sum_max_err).
3. **Время (офлайн, этот компьютер, interim 512×512)**: билинейное 0.73–1.75 мс, Кэтмулл-Ром 0.79–1.90, Ланцош 2 0.76–1.58, Ланцош 3 0.86–2.93; Ланцош 3 + axial_aa=1 — 0.95–3.90 мс.
   axial_aa=1 в раскладке SDK 512×512 включает усреднение почти во всех рядах (491–512 из 512), т.к. точек (546–793) больше, чем рядов; результат отличается от старого Ланцоша 3 в 55 455–155 315 пикселях из 262 144 — это ожидаемо (другое правило вдоль луча).
4. **fit=1, 20 мм, Standard** — на приборе не проверялось. Расчёт по логу 24.11 («строк 192 (x -19.2..19.2 мм)»): шаг 38.4/191 = 0.201 мм, **Wmm = 38.4 + 0.2 = 38.6 мм** (по формуле задания «+ шаг лучей»; ожидание в задании — 38.4). Для interim 1000×700: s = min(1000/38.6, 700/20) = 25.9 пикс/мм, столбцов ≈ 1000, рядов ≈ 20·25.9 ≈ 518. Фактические числа — в строке лога «карта по габариту: ширина изображения … мм, … s = …».
5. **Предупреждения**: 75 до и после — новых нет.

## Известные ограничения
1. InterimBufferCB на этом приборе не вызывается (sc_interp.log 24.11; memory usgfw-cb2-findings) — F6/F7 и раскладка fit на экран прибора не попадают; видны только в окне «Сравнение» (F11) и в сериях F8. Поэтому «Render N.N мс» меряется расчётом того же кадра в свой буфер в InInterimBufferCB (п.4.1); это добавляет нагрузку на поток SDK только в F6/F7.
2. fit=1: F5 (штатный) остаётся в раскладке Usgfw2 — в «Сравнении» левая и правая панели разной геометрии; наложения RFDC (шкала глубины, маркеры RF-окна) при fit=1 с нашей картинкой не совпадут.
3. fit=1 только для линейного датчика без наклона: критерий — наклон лучей x2−x1 по GetCoordinates4 одинаков (±0.01 мм) и ≈0 (≤0.1 мм на 10 мм). При наклоне (steering) — «только линейные датчики, оставлено SDK», хотя причина может быть наклон.
4. Ширина Wmm по формуле задания на один шаг больше размаха координат лучей (38.6 вместо 38.4 мм) — если GetCoordinates4 отдаёт края апертуры, а не центры лучей, надо убрать «+ шаг». Не менял, жду решения.
5. Строка «Ядро … Render … Раскладка …» в главном окне длинная и может обрезаться справа; те же данные есть в заголовке главного окна и в начале заголовка «Сравнения».

Полный вывод проверки: C:\rx\results\TASK_scinterp_layout_kernels_regtest.txt; исходник проверки: C:\rx\rfdc_src\tools\regtest\regtest.cpp.
