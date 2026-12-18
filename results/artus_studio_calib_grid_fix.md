# Вкладка Calibration: исправление сетки точек (TASK_artus_studio_calib_grid_fix.md), 18.12.2026

Сборка: `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe` (`build_aci.bat` → msbuild=0). Копия прежней — `ArtUsStudio.exe.bak_20261218c`. Копии исходников — `*.bak_20261218c`.
Прибор не запускался. Программа запускалась только с `[test] no_device=1`; после проверок ini возвращён побайтно к состоянию до задания (`cmp` с `sc_interp.ini.bak_20261218c` — равны).
`C:\rx\run_20261218` только читался (лог прибора).

## 1. Что исправлено (по пунктам раздела 1 задания)

| № | Причина (найдено) | Исправление | Файл, функция |
|---|---|---|---|
| 1 | Основная частота в этом SDK имеет `nThiMode = THI_MODE1 = 1` (`Usgfw2_h.h:1730`). Код считал основной `thi 0`. Ни одной такой не было, поэтому брались все 6 (лог `run_20261218\sc_interp.log`, 18:30:06: «6 fundamental frequencies used»). | Берутся только `thi == THI_MODE1`. Из 6 пунктов остаются 4 (7,5 / 10 / 12 / 15 МГц номинал). | `ScCalibRun.cpp`, `ScCalBuildGrid` |
| 2 | Подписи были номинальными. | Подпись = фактическая частота, в скобках номинал: «8.00 MHz (7.5)», «10.00 MHz (10)», «11.43 MHz (12)», «13.33 MHz (15)». F = 1000 / ((Pulse Period + 1)·12,5). Pulse Period читается из реестра, только чтение: `HKLM\…\ArtUs\Parameters\Probes Data\<датчик>\Beamformer Udata\Frequencies\Frequency NNNN`. На этом компьютере для L15-7H40-A5 это 9 / 7 / 6 / 5. Если ключа нет — номинал. Лог: «(actual from Pulse Period, nominal in brackets)». | `CalActualMHz`, `CalFreqText` |
| 3 | При старте без датчика сетка строилась на 4 частоты, и нижние ряды сдвигались вверх. При 6 частотах обратный сдвиг не срабатывал: условие отбора окон пропускало ряд Focus, и он остался под второй строкой частот. | Новая раскладка `CScCalibPage::Layout`. Каждый ряд переносится по числу элементов (колонок: частоты 4, фокус 5, мощность 3, плотность 5). Всё ниже (от Depth) ставится от исходной позиции плюс высота сетки. | `ScCalibPage.cpp/.h` |
| 4 | `kMaxDens = 4`, а датчик даёт 5 плотностей. | `kMaxDens = 8`, `kMaxFocus = 8`, `kMaxFreq = 8`. Номера: частоты 3201–3208, фокус 3209–3216, мощность 3217–3219, плотность 3220–3227. | `ScCalibPage.h` |
| 5 | `ScCalBuildGrid` брал галки из `m_cal_ini_*` (прочитаны при старте или F9). | При перестроении состояние каждой галки берётся с экрана: по тексту элемента, частота — по числу. Из ini — только для новых элементов. Новая `ScCalSyncIniVals` обновляет `m_cal_ini_*` при каждом сохранении и после каждого построения. | `ScCalBuildGrid`, `ScCalSaveIni`, `ScCalSyncIniVals` |
| 6 | В трёх логах прибора 18:16–18:35 (`run_20261218\logs`) нет ни одной строки F9, ScInterp был подключён. Значит, нажатие не дошло до окна. Точную причину по логам установить нельзя (возможно, фокус был в окне другого потока или в раскрытом списке). Дополнительно найдено: без ScInterp F9 не работала совсем (`if (m_sc == NULL) return false;` стоял перед F5–F9). | (а) Перехватчик клавиатуры только для этой программы (`WH_KEYBOARD_LL`). Пока главное окно активно, F2–F9, F11 и F12 идут в главное окно при фокусе на любом элементе. Сама клавиша дальше не передаётся, двойного срабатывания нет. С Shift — прежний путь. Снимается при закрытии. (б) F9 работает и без ScInterp. (в) Строка в лог `[KEY] F9: reload sc_interp.ini (focus: <класс> "<текст>" id N; ScInterp …)`. | `sampleDlg.cpp`: `ScKbHookProc`, `ScKeyHookInstall/Remove`, `ScHandleKey` |
| 7 | Строка «Grid shows the expected values …» ставилась при старте и не менялась. | Когда значения прочитаны из SDK, строка меняется на «Ready (values read from the SDK). …». В тестовом режиме: «TEST MODE (no device): grid filled with the simulated SDK values of L15-7H40-A5 (18.12) …». | `ScCalInit`, `ScCalBuildGrid` |

Тестовый режим. При `[test] no_device=1` сетка строится тем же кодом из значений, которые датчик дал 18.12 (лог прибора 18:30:06):
- частоты 7500000/10000000/12000000/15000000 thi 1, 7502000 thi 2, 7510000 thi 258;
- 8 зон фокуса 2/5/8/13/18/25/34/44 мм;
- мощность −20…0 дБ;
- 5 плотностей Low / Medium / Standard S / Standard / High;
- глубины 20…100 мм.

Проходы в тестовом режиме по-прежнему не запускаются: «Phantom pass not started: test mode».

## 2. Проверки (no_device), `rfdc_src\tools\ini_ui_test\ini_ui_test.py gridfix`

Результаты: `results\calib_grid_fix\ui\ini_ui_test_gridfix.txt`, логи `sc_interp_gridfix_*.log`.

- **Снимок вкладки** (`dark_calib_grid.png`, `dark_calib_grid_chosen.png`, вырезка `dark_calib_grid_chosen_crop.png`):
  - 4 частоты: «8.00 MHz (7.5) | 10.00 MHz (10) | 11.43 MHz (12) | 13.33 MHz (15)»;
  - фокус 8 / 13 / 18 / 25 / 34 мм; мощность P0 (0 dB) / P0-10 (-10 dB) / -6 dB at 10 MHz F18;
  - плотности Low / Medium / Standard S / Standard / High.
  - Пересекающихся видимых элементов на вкладке: **0**. В лог: «4 fundamental frequencies used (thi 1; harmonic left out)», «density get_Values: 5».
- **Перенос**: `focus_mm` временно 8 значений (`wrap8_calib_grid.png`, `wrap8_crop.png`). Фокус в два ряда (5 + 3), всё ниже сдвинуто, пересечений **0**. ini потом возвращён.
- **Сценарий выбора**: 10 MHz; 13 и 18 мм; P0 и P0-10; High; Positions 1.
  - Строка счёта: «Phantom pass: **4 points x 1 positions** = 4 recordings (10+20 frames each), about 1 min».
  - Phantom pass (перестраивает сетку) → выбор **не изменился**, счёт тот же.
  - После выхода ini [calib]: densities=**High**, focus_on=0,1,1,0,0, freq_off=8.00,11.43,13.33, power_on=1,1,0, positions=1.
- **F9**:
  - Настоящее нажатие при фокусе на галке «13 mm» (окно активно): одна строка `[KEY] F9: reload sc_interp.ini (focus: Button "13 mm" id 3210; ScInterp not connected)`, затем `[CALIB] [F9] …`. Выбор после F9 не изменился.
  - WM_KEYDOWN F9 в галку, поле Comment, список Positions и кнопку Phantom pass — 4 из 4 строк `[KEY] F9`.
  - В логе «keyboard hook installed (error 0)» при старте и «keyboard hook removed» при закрытии.
- **Регрессия расчётов**: ScCalibMath не менялся. `calib_test` → «RESULT: ALL CHECKS PASSED (failures 0)» (`results\calib_grid_fix\regression\calib_test_stdout.txt`).

Окончания строк сохранены (`\r\r` 0, одиночных LF 0 во всех изменённых файлах). Слово «наш» не добавлено.

## 3. Шаги проверки на приборе (для Дмитрия)

1. Запустить ArtUsStudio.exe (датчик L15-7H40-A5, фантом CIRS 040GSE, гель).
2. Открыть вкладку **Calibration** (последняя справа; если не видна — стрелки ► справа от вкладок).
3. Проверить ряд Frequency: 4 частоты «8.00 MHz (7.5) | 10.00 MHz (10) | 11.43 MHz (12) | 13.33 MHz (15)»; ряд Focus виден полностью, ничего не перекрыто; в ряду Density 5 плотностей, есть High.
4. Строка внизу вкладки: «Ready (values read from the SDK) …», без «Grid shows the expected values».
5. Выбрать: только 10.00 MHz; Focus только 13 и 18 мм; Power P0 и P0-10 (третью снять); Density только High; Positions 1.
6. Строка счёта: «Phantom pass: 4 points x 1 positions = 4 recordings …».
7. Нажать F9, не уводя фокус с галки. Заголовок окна покажет сообщение F9, в логе строка `[KEY] F9 … (focus: Button …)`. Выбор галок не изменился.
8. Пробный проход: Phantom pass. Датчик на фантоме, следовать сообщениям; 4 точки × 1 позиция.
9. После прохода выбор галок прежний. В `sc_interp.ini` [calib]: densities=High.
10. Закрыть программу штатно.

## 4. Что не сделано
- Проверка на приборе — шаги выше. В тестовом режиме значения датчика смоделированы по логу 18.12.
- Почему на приборе 18.12 F9 не дошла, по логам точно не установить. Перехватчик закрывает и вариант с окном другого потока. На приборе это покажет строка `[KEY] F9 … (focus: …)`.
- push не делался (по заданию).
