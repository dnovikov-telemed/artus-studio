# TASK_artus_studio_compound_rules.md — правила компаунда (mean / sdk_pyramid / pyramid_db) и цель гейта движения (center / newest)

Дмитрий, 22.12.2026 (режим «почтового ящика», без прибора). Итог: всё сделано и проверено офлайн, **кроме одного требования: время.**
pyramid_db + center занимает **20.45 мс** на подкадр 2595×384 (4 потока), требование — ≤ 10 мс; не выполнено (раздел 4).
Точность C++ = Python, побитовое совпадение со старым кодом, метрики, ширины проволок, видео — в норме.

## 1. Что сделано

| Что | Где |
|---|---|
| Эталон на Python: три правила, цель гейта center/newest, gate_max | `aci_chain\compound_rules.py`, пирамида и детектор SDK — `aci_chain\compound_pyramid.py` |
| Проверка эталона, тест-векторы, метрики, кадры для видео | `aci_chain\compound_rules_check.py` → `aci_chain\test_vectors_compound_rules\`, `results\compound_rules\compound_rules_check.txt` |
| C++: правила в AciCompound (CalcRules, Fuse, SdkGateApply, сетка 0.08×0.08 мм) | `rfdc_src\sample\AciCompound.h/.cpp` |
| Поток FA: смещения строк offX = −P_use + T, offG = offX + (G − 46) + TGC (как `row_offsets` в эталоне), статус правила | `rfdc_src\sample\ScDisplay.h/.cpp` |
| ini `[compound]`: `rule=pyramid_db`, `gate_target=center`, `gate_max=1.0` (с комментариями; недостающие ключи дописываются); F9 перечитывает | `sampleDlg.cpp` (kCompIniBlock, ScCompLoadIni) |
| Вкладка ACI: строка под «Geometry» — список **«Compound rule (Ctrl+F3)»**: Mean / SDK pyramid / Pyramid dB и список **«Motion: Center / Motion: Newest»** | `ScAciPage.h/.cpp` (id 3141, 3142; Notify 12, 13) |
| Клавиша **Ctrl+F3** — следующее правило по кругу Mean → SDK pyramid → Pyramid dB → Mean: надпись на картинке («COMPOUND PYRAMID DB» и т. п., 1 с), сообщение в заголовке, звуковой сигнал, запись в ini | `sampleDlg.cpp` (ScCompCycleRule; хук клавиатуры пропускает Ctrl+F3 обычным путём) |
| Любое переключение (Ctrl+F3, оба списка) — сообщение в заголовке + сигнал + строка в журнале `[COMPOUND]` | ScCompApply |
| Строка статуса компаунда: `rule Pyramid dB, motion Center, gate max 1, rule 18.3 ms` (для SDK pyramid — доля движения его детектора); журнал каждые 5 с: время правила среднее/макс | ScCompRuleStr, ScCompStatusLine |
| header.json, блок `compound`: `"rule"`, `"gate_target"`, `"gate_max"`, `"rule_ms"`, `"center_used"` (+ `"rule_note"`, если нет профилей P_cal/T) | ScCompJson |
| Тест C++: раздел 3 (три правила против Python, время) | `rfdc_src\tools\compound_test\compound_test.cpp`, `b.bat`; отчёт `results\compound_rules\compound_test\` |
| Побитовая проверка mean+newest против 35b63ed | `rfdc_src\tools\compound_rules_bitexact\` (b.bat, bitexact_dump.cpp, old\ = копии .bak_20261222c) |
| Видео | `aci_chain\compound_rules_video.py` → `results\compound_rules\compound_rules_vivo_half_speed.mp4` (+ `_mid.png`, `.gif`) |
| ArtUsStudio.exe собран | msbuild=0, 1 586 688 байт, 21.12 23:29; старый — `ArtUsStudio.exe.bak_20261222c` (1 509 888 байт) |

Значения по умолчанию в самой структуре AciCompParams — старые (mean, newest, 1.0): код без ini ведёт себя как раньше.
По умолчанию в ini — по заданию: pyramid_db + center. **Внимание:** при первом запуске новой программы ключи допишутся в ini, и компаунд сразу пойдёт через pyramid_db + center (≈ 20 мс на подкадр, раздел 4). Вернуть прежнее — Ctrl+F3 до «Mean» и «Motion: Newest» на вкладке ACI, или `rule=mean`, `gate_target=newest` в ini + F9.

## 2. Проверки (без прибора)

| № | Проверка | Результат | Файл |
|---|---|---|---|
| 1 | mean + newest + gate_max 1 = коммит gate_fill 35b63ed побитово | **OK**: 136 выходов (2 записи × 4 варианта: гейт по умолчанию, гейт выкл, fill 0 + edge 0, naive), хеши L, n и карты m совпадают, `fc` = 0. Python: sha256 выходов 5, 8, 11 = test_vectors_compound_gate_fill, обе записи | `results\compound_rules\bitexact_fc.txt`, `bitexact_old_35b63ed.txt`, `bitexact_new.txt`; `compound_rules_check.txt` стр. 10, 18 |
| 1 | неотклонённые кадры (без компаунда) | AciChain.cpp/.h не менялись; путь без правил в Add — прежний Calc | git diff |
| 2 | C++ = Python, \|ΔL\| ≤ 0.05 дБ, где серый эталона 1..254 | **OK** все правила: newest max 0.0025 дБ, sdk 0.0000, pdb_center 0.0073, mean_center 0.0073, pdb_newest 0.0181; 0 пикселей сверх допуска (≈3.4–4.0 млн на конфигурацию) | `compound_test_out.txt` стр. 38–83 |
| 3 | метрики (Gain 52, DR 68, без FA/LCC), ±15 % от прототипа | **OK**, таблица ниже | `compound_rules_check.txt` стр. 32–44 |
| 4 | Leeds, ширина −12 дБ pyramid_db ≤ mean + 0.03 мм, 9..44 мм | **OK**, наибольшее превышение −0.012 мм (везде уже mean) | там же, стр. 21–31 |
| 5 | видео in vivo на половинной скорости: 0° \| mean+newest \| sdk_pyramid \| pyramid_db+center | сделано: 45 кадров (15 выходов × 3 повтора), 1952×672, 72 мс на кадр, 12.8 МБ | `results\compound_rules\compound_rules_vivo_half_speed.mp4`, `_mid.png` (подкадр 12) |
| — | прежние тесты | compound_motion_test: ALL CHECKS PASSED (гейт 1.90 мс); compound_live: ALL CHECKS PASSED; старые разделы 1–2 compound_test: OK (mean 2.78 мс ≤ 3) | `tools\compound_motion_test\compound_motion_test_out.txt`, `tools\compound_live\compound_live_out.txt` |

### Метрики in vivo (выходы 5..19, сетка 0.04 мм)

| Конфигурация | корр. детали с 0° | доля детали 0° | изменение между выходами, уровни | ожидание | откл. |
|---|---|---|---|---|---|
| 0° | 1.00 | 1.00 | 14.2 | — | — |
| mean + newest (как раньше) | 0.43 | 0.95 | 32.3 | 32 | +0.9 % |
| sdk_pyramid | 0.67 | **0.62** | 14.2 | 13.8 / доля 0.65 | +3.0 % / −4.9 % |
| pyramid_db + center | 1.00 | **0.98** | 15.7 | 14.6 / доля 0.98 | +7.4 % / +0.4 % |
| mean + center | 1.00 | 1.00 | 14.4 | — | — |
| pyramid_db + newest | 0.43 | 0.95 | 32.3 | — | — |

Все пять ожиданий в пределах ±15 %; ничего не подстраивал. Вывод по цифрам: «center» убирает мерцание при движении (32.3 → 15.7 уровня, почти как у 0° 14.2), pyramid_db при этом сохраняет 98 % детали, SDK pyramid — 62 % (заметно глаже, это видно на `_mid.png`).

### Ширины проволок Leeds, −12 дБ, поперечная, мм (`compound_rules_check.txt` стр. 23–30)

| z, мм | 0° | mean+newest | sdk | pyramid_db+center |
|---|---|---|---|---|
| 9.4 | 0.53 | 0.65 | 0.57 | 0.63 |
| 19.1 | 0.56 | 0.61 | 0.58 | 0.59 |
| 28.9 | 0.85 | 0.92 | 0.87 | 0.89 |
| 38.8 | 1.12 | 1.25 | 1.18 | 1.20 |
| 43.7 | 1.33 | 1.39 | 1.32 | 1.32 |

## 3. Клавиша

**Ctrl+F3** — правило компаунда по кругу (F3 и Shift+F3 были заняты: карта движения FA и геометрия). Цель гейта (Center/Newest) — только списком на вкладке ACI.

## 4. Время — требование ≤ 10 мс НЕ выполнено

`compound_test` (вкладка не нужна, офлайн), in vivo, 300 выходов, 4 потока, мс на подкадр (`compound_test_out.txt` стр. 84–95):

| Конфигурация | всего | из них правило | строки (warp, m, u/серый, основа, сетка 0.08 мм) | детектор SDK | пирамида (заполнение + пирамиды подкадров + сборка) | вывод |
|---|---|---|---|---|---|---|
| mean + newest | 4.61 | — | — | — | — | — |
| mean + center | 6.23 | 4.15 | 4.15 | — | — | — |
| **pyramid_db + center** | **20.45** | 18.32 | 9.40 | — | 8.02 (0.51 + 4.66 + 2.59) | 0.90 |
| pyramid_db + newest | 23.01 | 20.87 | 9.72 | — | 8.10 | 3.05 |
| sdk_pyramid | 26.07 | 23.93 | 11.49 | 3.03 | 8.16 | 1.24 |

pyramid_db + center: 1 поток 58.95 мс, 8 потоков 14.77 мс. До оптимизации было 27.60 мс (4 потока).
Что сделано для скорости: усреднение на сетку 0.08 мм в том же проходе по строкам (вертикальная сумма в кэше потока, затем горизонталь только на ~500 строках сетки), кэш покрытия и весов (зависят только от геометрии), веса пирамиды в float, раздельный фильтр reduce, сборка в float. На этом компьютере каждый проход по 3 изображениям по 1 млн пикселей стоит 1–2 мс, и 1 поток → 4 потока даёт только ×2.9.
Что ещё могло бы дать ×2: переписать проход по строкам и пирамиду на SIMD (AVX2) или считать пирамиду на сетке 0.16 мм. Первое — большая отдельная работа, второе меняет правило задания; без твоего решения не делал.
Для живого изображения: подкадры в тестовой записи идут через 36 мс, то есть 20 мс в поток укладываются, но с запасом меньше двух раз. Если на приборе частота подкадров выше (меньше ~22 мс на подкадр), очередь потока FA начнёт отставать — тогда Ctrl+F3 → Mean.

## 5. Расхождения pyr.py и C++ SDK (ScanConverter2D.cpp, FinishScanConversion стр. 947–1922)

Наш порт (`compound_pyramid.py` и C++) идёт за C++ SDK, кроме отмеченного:

| Место | pyr.py | C++ SDK | наш порт |
|---|---|---|---|
| расстояние до края покрытия (веса) | OpenCV L2 3×3 | chamfer 1 / √2 | аналитическое евклидово по геометрии луча (точнее обоих; отличие от pyr.py по рампе ≈ 4.7 %) |
| сетка | фиксированные 0.04 мм | пиксели экрана прибора | **0.08×0.08 мм** по заданию; ss = log2(0.08/0.06) |
| ширина рампы краёв | 32 точки × 0.04 мм | 32 пикселя экрана | 32 × 0.04 = 1.28 мм, мин. вес 0.3 (по заданию) |
| коэффициент f уровней | f = 2 | автоматический | 2 |
| вне всех полей зрения | — | 0 | 0 (как C++) |
| допустимость блока детектора | — | 2n ≥ площади после обрезки | как C++ |
| усиление детектора | всегда | clip(sc/sj, 0.7, 1.4) только при sj > 1, иначе 1 | как C++ |
| применение детектора | везде | только где G < 0.999 | как C++ |
| деление в сборке | — | пропуск при den ≤ 1e−6 | как C++ |
| округление серого | — | (BYTE)(v + 0.5) | как C++ |

## 6. Не проверено (нужен прибор)

- Живое изображение с pyramid_db / sdk_pyramid в ArtUsStudio.exe (compound_live проверяет только правило mean); фактическое время на приборе и не отстаёт ли поток.
- Вид новой строки на вкладке ACI (список Rule и Motion), надписи и сигнал Ctrl+F3, строка статуса, header.json записи.
- ArtUsStudio.exe не запускал (правило inbox).

## 7. Шаги для Дмитрия на приборе (фантом CIRS 040GSE)

1. Запустить ArtUsStudio.exe, включить сканирование в режиме Compound (как обычно), включить ACI-цепочку (F2) и вывод (F4).
2. Открыть вкладку **ACI** справа. Под строкой «Compound (rolling) / Geometry» должна быть новая строка: «Compound rule (Ctrl+F3)» со списком (должно стоять **Pyramid dB**) и список «**Motion: Center**».
3. Посмотреть строку статуса компаунда внизу вкладки: в конце `rule Pyramid dB, motion Center, gate max 1, rule N ms`. Записать N.
4. Нажать **Ctrl+F3** три раза: на картинке по очереди «COMPOUND MEAN», «COMPOUND SDK PYRAMID», «COMPOUND PYRAMID DB», в заголовке сообщение, каждый раз сигнал. Для каждого правила записать время из строки статуса.
5. В списке Motion выбрать «Motion: Newest», затем обратно «Motion: Center» — сообщение в заголовке + сигнал.
6. Подвигать датчик: при Mean + Newest картинка мерцает при движении, при Pyramid dB + Center должна быть спокойнее.
7. Если картинка отстаёт от движения рук или в журнале `[COMPOUND]` время больше интервала между подкадрами — Ctrl+F3 до «Mean».
8. Записать короткую серию (как обычно) и проверить в header.json, блок `compound`: `"rule": "pyramid_db"`, `"gate_target": "center"`, `"gate_max": 1`.
9. Закрыть программу штатно.

## 8. Коммит

`TASK_artus_studio_compound_rules.md: …` — хеш в `tasks\running\TASK_artus_studio_compound_rules.result.md`. Push не делал (только по твоему слову).
В коммит не входят: видео (12.8 МБ), кадры .npy, тест-векторы .f32/.f64 (большие), данные calib\ и recordings\, tasks\inbox_permissions.json (изменён до этого задания).
