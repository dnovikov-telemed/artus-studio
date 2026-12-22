# ArtUs Studio: Гильберт на ПК из точки 3, компаунд без потери углов, полные пресеты

Задание: `tasks\running\TASK_artus_studio_pc_hilbert.md` (22.12.2026). Выполнено в режиме почтового ящика, без прибора.
ArtUsStudio.exe не запускался; реестр, Transducer Configuration, аподизация/TFC, AGC, передача не трогались.

## Итог коротко

| Что | Результат | Файл |
|---|---|---|
| Гильберт C++ = Python (точка 3) | 0 отличающихся отсчётов I и Q из 991 290, max \|ΔL\| 0.000000 дБ (нужно ≤ 0.02) | results\pc_hilbert\pc_hilbert_cmp.txt |
| Гильберт из I точки 4 против огибающей прибора (L 40–80 дБ) | медиана +0.0000 дБ (нужно \|·\| ≤ 0.05), std 0.128 дБ (нужно ≤ 0.2), 2 915 719 точек | results\pc_hilbert\pc_hilbert_check.txt |
| Медианный профиль глубины точка 3 − точка 4, 1–37 мм | среднее −0.117 дБ (нужно ≤ 0.3), по корзинам −0.280…+0.047 дБ | pc_hilbert_check.txt, pc_hilbert_profile_p3_p4.csv |
| Сдвиг по глубине после shift = 3 | I −0.12 отсчёта, огибающая −0.16 (нужно ≤ 1); без сдвига было +2.88 / +2.84 | pc_hilbert_check.txt |
| Точка 4 побитно как 7358925 | 170 выходов (2 записи × 5 вариантов правил), все побитно равны | results\pc_hilbert\bitexact_*.txt |
| Нагрузка, новый код, 22 мс, правило +0 / +60 / +130 мс | потеряно подкадров 0 / 0 / 0, сбросов набора 0 / 0 / 0, возраст старейшего угла 2.9 / 2.7 / 2.6 периода (нужно ≤ 4) | results\pc_hilbert\load\compound_load.txt |
| То же, старый код 7358925 | потеряно 0 / 1907 / 2166, сбросов 0 / 45 / 61 | results\pc_hilbert\load\compound_load_old.txt |
| Пресеты из «испорченного» состояния | все 5 встроенных: полный набор, нет «changed since» после кнопки, «changed since» на каждую из 12 настроек — ALL CHECKS PASSED | results\pc_hilbert\presets_check.txt |
| Время Гильберта, High 50 мм (382 луча × 2595), 4 потока | среднее 2.29 мс (медиана 2.20, 95 % 3.82, max 4.20); нужно ≤ 3 мс по среднему — выполнено | results\pc_hilbert\pc_hilbert_test.txt |
| Сборка | build_aci.bat, msbuild=0, ArtUsStudio.exe 1 726 464 байт (22.12 20:33); старый сохранён как ArtUsStudio.exe.bak_20261222e (1 707 520 байт) | rfdc_src\build_aci.log |

## 1. Что сделано

### 1.1 Гильберт на ПК (точка 3 = Angle apodization output, только I, 16 бит)
- Фильтр: КИХ Гильберта типа III, 63 отвода, 32 ненулевых (чётные отводы обнулены: до обнуления max 6.2e-7), полоса 0.05–0.45 fs, неравномерность 0.0002 дБ, сумма |h| 2.3289. Расчёт — `aci_chain\pc_hilbert_design.py` (scipy remez).
- Одна и та же таблица из 16 коэффициентов (float32) в `aci_chain\pc_hilbert.py` (HT_G) и `rfdc_src\sample\AciHilbert.cpp` (kG).
- Q[n] = Σ g[m]·(x[n−m] − x[n+m]), m = 1, 3 … 31, края — нули (zero-padding), округление floor(q + 0.5), ограничение int16. Порядок сложения фиксирован, SSE2 без FMA — поэтому C++ = Python побитно.
- Сдвиг: выход (I, Q)[n] = (I, Q)[n + shift], shift = `hilbert_shift_samples` (по умолчанию 3, к поверхности). Без сдвига точка 3 запаздывала на 2.88 отсчёта относительно точки 4 (pc_hilbert_check.txt).
- Уровень L = 20 lg(|I + jQ| + 0.5), поправки уровня нет. Измеренная разница точка 3 − точка 4: −0.117 дБ в среднем на 1–37 мм.
- Многопоточность по лучам (свой пул потоков, число потоков = [aci] threads).
- Встраивание: кадр точки 3 переводится в раскладку точки 4 (I, Q парами, метки времени лучей копируются) и дальше идёт по прежнему пути ACI. Код точки 4 не менялся — отсюда побитное совпадение с 7358925.
- ACI, компаунд, FA, LCC, калибровка и запись сырых кадров принимают точку 3 и точку 4.

### 1.2 Выбор источника
- Вкладка ACI: новая строка «I/Q source:» со списком «Hilbert on PC (point 3)» / «Device I+Q (point 4)».
- Выбор в списке переключает точку RF так же, как кнопки RF Controls; в заголовке сообщение и звуковой сигнал.
- Переключение точки 3/4 кнопками RF Controls обновляет список на вкладке ACI.
- ini `[aci] iq_source = pc | device` (по умолчанию pc), `hilbert_shift_samples` (по умолчанию 3, допустимо −16…16). При запуске и при включении ACI точка выставляется по iq_source (раньше было сообщение об ошибке). F9 перечитывает ключи.
- В отслеживаемом `rfdc_src\sc_interp.ini` секции [aci] нет; программа работает по умолчаниям (pc, 3) и сама записывает ключи при сохранении настроек.
- Строка состояния, лог и header.json: источник (iq_source, iq_source_in_use), время Гильберта, сдвиг (`hilbert{...}`).
- Сообщения «Hilbert I+Q needed» заменены: «no I/Q frames (check: RF source is point 3 Angle apodization output or point 4 Hilbert I+Q (ACI tab, I/Q source), full-frame RF window, B mode, scanning is running)».

### 1.3 Компаунд без потери углов
- AciCompound::Add разделён на Intake (каждый подкадр: P, геометрия, уровень, состояние «предыдущий того же угла» для gate/MC) и Output (правило и выход из самого нового состояния).
- Поток FA делает Intake каждого подкадра; Output пропускается, только если в очереди уже есть следующий подкадр («outputs skipped»).
- Очередь компаунда 16 кадров; при переполнении выбрасывается целый цикл углов (SubFramesNumber старейших) — счётчик «subframes lost». Без компаунда — прежняя очередь 3.
- MC и gate берут реальные метки времени подкадров.
- Вкладка Compound, строка состояния: «Subframes in X/s, outputs Y/s | outputs skipped | subframes lost | set resets» и «Intake … output … oldest angle …». То же в header.json (subframes_in, outputs_skipped, subframes_lost, set_resets) и отдельной строкой [COMPOUND] intake в логе каждые 5 с.

### 1.4 Пресеты
- Каждая встроенная кнопка (Sharp, Smooth, Tracking, SDK pyramid, SDK original) ставит весь набор: Sensitivity 50, Release 3, Smoothing 20, Edges 100, Reflectors 100, Detail 100, Show motion off, Motion target Center + своё правило / геометрию / motion comp / gate_max; у SDK pyramid и SDK original gate_max 100.
- «changed since» появляется при изменении любой из этих настроек (добавлена проверка Show motion).
- Подсказки кнопок перечисляют весь набор.

## 2. Проверки (офлайн)

### 2.1 Гильберт (§5)
- HILB1, C++ = Python: 0 разных отсчётов I и Q из 991 290, max |ΔL| 0.000000 дБ (pc_hilbert_cmp.txt; тест `rfdc_src\tools\pc_hilbert_test`).
- Точка 4: Гильберт от I против огибающей прибора, L 40–80 дБ: медиана +0.0000 дБ, среднее −0.0179, std 0.1276, корреляция Q 0.9997 — OK.
- Точка 3 против точки 4, медианный профиль 1–37 мм: среднее −0.117 дБ — OK. Пиковое |I| точки 3 = 2726, обрезанных Q 0.
- Сдвиг по глубине: после shift 3 остаток −0.12 (I) / −0.16 (огибающая) отсчёта — OK.
- Метки времени лучей копируются (тест «time stamps copied: yes»).

### 2.2 Точка 4 побитно (§5)
Старый Add (исходники 7358925) против нового Intake + Output: 2 записи × 5 вариантов (mean+newest, pyramid_db+center, sdk_pyramid, pyramid_db+MC, mean+center gate_max 0.6), 170 выходов — все побитно равны (results\pc_hilbert\bitexact_*.txt, тест `rfdc_src\tools\compound_e_bitexact`).

### 2.3 Нагрузочный тест (§5)
Запись COMP1 20.01.41, подача в реальном времени с периодом 22 мс по кругу, ≥ 60 с, правило искусственно замедлено (тест `rfdc_src\tools\compound_load`, старый код — `compound_load_old`).

| Замедление правила | Код | Подкадров принято | Выходов | Выходов пропущено | Подкадров потеряно | Сбросов набора | Старейший угол | Выход, мс |
|---|---|---|---|---|---|---|---|---|
| 0 | новый | 2728 (45/с) | 2725 | 4 | 0 | 0 | 63 мс (2.9 периода) | 16.01 |
| 60 мс | новый | 2728 (45/с) | 640 (10.6/с) | 2089 | 0 | 0 | 60 мс (2.7) | 84.62 |
| 130 мс | новый | 2728 (45/с) | 351 (5.8/с) | 2378 | 0 | 0 | 58 мс (2.6) | 154.36 |
| 0 | старый | 2728 | 2728 | — | 0 | 0 | — | 18.46 |
| 60 мс | старый | 820 | 687 | — | 1907 | 45 | — | — |
| 130 мс | старый | 561 | 380 | — | 2166 | 61 | — | — |

Новый код: ALL PASSED (compound_load.txt). Старый код при медленном правиле терял подкадры и сбрасывал набор (пауза 532 мс > cycle_timeout_s) — compound_load_old.txt.

### 2.4 Пресеты
presets_check.txt: для 5 встроенных пресетов из «испорченного» состояния — ALL CHECKS PASSED.

### 2.5 Регрессия
- compound_test (текущие исходники): все проверки правильности OK; не проходят только проверки времени, как и до задания (sdk 20.75 мс, pdb_center 16.74, pdb_newest 18.46, MC 87.72 мс больше пределов) — results\pc_hilbert\regress.
- compound_live: ALL CHECKS PASSED.
- Окончания строк в изменённых исходниках не изменились (CRLF/LF как в копиях *.bak_20261222e, \r\r нет).

## 3. Время на кадр, High 50 мм (382 луча × 2595 отсчётов)

| Этап | Среднее, мс | Источник |
|---|---|---|
| Гильберт, 1 поток | 3.66 | pc_hilbert_test.txt |
| Гильберт, 2 потока | 2.42 | pc_hilbert_test.txt |
| Гильберт, 4 потока | 2.29 (медиана 2.20, 95 % 3.82, max 4.20; в первом прогоне 1.81) | pc_hilbert_test.txt |
| Intake компаунда (на подкадр) | 2.12–2.24 | load\compound_load.txt |
| Правило + выход, pyramid_db+center | 16.01 | load\compound_load.txt |

Требование Гильберт ≤ 3 мс выполнено (2.29 мс). Ускорение pyramid/Tracking — следующее задание (§6), не делалось.

## 4. Что не проверено без прибора
- Раскладка вкладки ACI (одна новая строка) и вкладки Compound (две новые строки состояния) — смотреть на экране и строку `[UI] texts check` в sc_interp.log (обрезанных текстов быть не должно).
- Реальная частота кадров и потери подкадров на приборе.

## 5. Шаги на приборе для Дмитрия (фантом CIRS 040GSE, датчик L15-7H40-A5)
1. Запустить C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe из его папки.
2. Дождаться изображения B-режима, выставить High, глубина 50 мм.
3. Нажать F11 — откроется окно «Сравнение».
4. Открыть вкладку ACI. В строке «I/Q source:» должно стоять «Hilbert on PC (point 3)»; в RF Controls — точка 3 (Angle apodization output).
5. Включить ACI. Ожидается: изображение как раньше; в строке состояния ACI — источник point 3, время Гильберта около 2–3 мс, shift 3; RF FPS 45.
6. Переключить «I/Q source:» на «Device I+Q (point 4)». Ожидается: в заголовке сообщение и звуковой сигнал, в RF Controls точка 4, картинка практически та же (разница уровня около 0.1 дБ).
7. Нажать в RF Controls кнопку точки 3. Ожидается: список на вкладке ACI сам переключился на «Hilbert on PC (point 3)».
8. Открыть вкладку Compound, включить компаунд (любой пресет, например Sharp). Ожидается в строке состояния: Subframes in около 45/s, subframes lost 0, set resets 0.
9. Нажать по очереди Sharp, Smooth, Tracking, SDK pyramid, SDK original: после каждой кнопки нет надписи «changed since»; сдвинуть любой ползунок — надпись появляется. Навести мышь на кнопку — подсказка перечисляет весь набор.
10. Проверить, что тексты на вкладках ACI и Compound не обрезаны; в C:\rx\rfdc_src\x64\Release\sc_interp.log строка `[UI] texts check` без ошибок.
11. Закрыть программу штатно. Прислать sc_interp.log, если что-то не так.

## 6. Файлы
- Новые: rfdc_src\sample\AciHilbert.h/.cpp; aci_chain\pc_hilbert_design.py, pc_hilbert.py, pc_hilbert_check.py, pc_hilbert_cmp.py; тесты rfdc_src\tools\pc_hilbert_test, pc_hilbert_regress, compound_load, compound_load_old, compound_e_bitexact, compound_presets_e.
- Изменены: sampleDlg.cpp/.h, ScDisplay.cpp/.h, AciCompound.cpp/.h, ScCompPage.cpp, ScAciPage.cpp/.h, ScCalibRun.cpp, CRFControls.cpp, sample.vcxproj(.filters).
- Копии до правки: *.bak_20261222e рядом с файлами; ArtUsStudio.exe.bak_20261222e.
- Подробные результаты проверок: C:\rx\results\pc_hilbert\.
