# Сборка ArtUs Studio 21.12.2026 и Positions 1…8 (TASK_artus_studio_build_20261221.md)

Задание пришло через почтовый ящик. ArtUs Studio я не запускал, C:\rx\run_* не трогал. Реестр, аподизацию, TFC и AGC не менял.

## 1. Итог

- **Сборка прошла: msbuild=0.** Новый файл `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe`: **1 470 464 байт, 21.12.2026 19:39:07** (`ls -l`).
  Прежний exe (1 448 448 байт, 18.12.2026 19:00:09) сохранён как `ArtUsStudio.exe.bak_20261221c` (через tools\bak_util.py).
- В сборку вошло всё, что есть в git на 21.12: HEAD = 1cdcbd4 (TASK_artus_studio_compound_live_fix — **закоммичено**), до него a445f47 (пол шума ACI). Старый exe от 18.12 не содержал ни того, ни другого.
- В build_aci.log предупреждения только старые (C4311/C4302 в sampleDlg.cpp). В файлах ScCalib*.cpp предупреждений 0.
- **Вкладка Calibration: в списке Positions теперь 1…8** (было 1…4). Значение по умолчанию прежнее: 3 (ini [calib] positions).
- Офлайн-проверки: прошли все, кроме одной проверки **времени** в compound_test (п. 3.1). Все проверки правильности результата пройдены.

## 2. Positions 1…8: что изменено

| файл | что |
|---|---|
| `rfdc_src\sample\ScCalibPage.cpp` | в список добавлены 5…8; высота раскрытого списка S(140) → S(220), чтобы все 8 строк были видны без прокрутки; выбор из ini ограничен 0…7 (было 0…3) |
| `rfdc_src\sample\ScCalibRun.cpp` | чтение ini [calib] positions: ограничение 1…8 (было 1…4), по умолчанию 3 |
| `rfdc_src\sample\ScCalibPage.h` | комментарий `1..8` |

Остальной код с числом позиций уже работал с любым числом (векторы `assign(c.npos, …)`, ScCalibRun.cpp:839; подсказки «position N / M», :758-759; оценка времени и объёма, :456-458).
Копии до правки: `ScCalibPage.cpp/.h.bak_20261221c`, `ScCalibRun.cpp.bak_20261221c`. Окончания строк: только CRLF, `\r\r` нет.

## 3. Офлайн-проверки (без запуска программы)

Вывод всех проверок лежит в `C:\rx\results\build_20261221\` и `rfdc_src\tools\*\*_out.txt`.

1. **compound_test** (`rfdc_src\tools\compound_test\b.bat`, отчёт `results\build_20261221\compound_test\compound_test.txt`): build=0. Итог «RESULT: FAILED (failures 1)». Не прошла **только проверка времени**: в среднем 3,98 мс (повтор — 4,26 мс), порог 3 мс.
   Правильность вся OK: C++ против эталона max |dL| 0,000019 дБ (corrected и naive), скользящий буфер, сброс по паузе, другая частота, точка-мишень без «двойника» (−42,3 дБ).
   Почему медленнее: AciCompound.cpp с 18.12 (коммит 54a2c06) не менялся. 18.12 было 2,83 мс (`results\compound\compound_test.txt`). Сейчас медленнее и на 1 потоке (12,30 мс против 8,50 мс). Значит, компьютер был занят: по заданию сейчас работает копия программы из run_*. Это не ошибка кода.
2. **compound_live** (`tools\compound_live\b.bat`, `results\compound_live_fix\live\compound_live.txt`): build=0, run=0, «RESULT: ALL CHECKS PASSED (failures 0)». A–F как раньше. G: формат ULTRASOUND2D_INFO, cbFormat 23128. H: max |dL| 0,000019 дБ. I, J, K: 0 различных пикселей.
3. **Пол шума** (`tools\noise_floor_test\b.bat`, `noise_floor_test_out.txt`): «ALL CHECKS PASSED (failures 0)». При 10 дБ поднято 50 отсчётов, пол начинается с 37,50 мм. 5 векторов OK: max |Δ| = 1 уровень, 0–2 пикселя из 158 242. При margin 0 профиль не меняется ни в одном бите.
4. **calib_test** (`tools\calib_test\b.bat`, `results\build_20261221\calib_test\calib_test.txt`): build=0, run=0, «RESULT: ALL CHECKS PASSED (failures 0)». Строка «QC FAILED» в разделе 28 — это ожидаемый результат теста: синтетический кадр с множеством мишеней.
5. **Регрессия старых векторов ACI**:
   - Python `aci_chain\check_noise_floor_regression.py`: 4 вектора, 0 различий в 158 242 пикселях → «ALL OLD VECTORS UNCHANGED».
   - C++ `tools\acitest\b.bat` (`results\build_20261221\acitest\acitest_out.txt`): 11 векторов (4 обычных, 7 LCC) OK, max |Δ| 1. Калибровка по записи ELEV1: 0,000 дБ. Усреднение кадров trad1–3 и adaptive: OK. Итог «ВСЕ ПРОВЕРКИ ПРОШЛИ (ошибок 0)».

Скрипты b.bat у compound_test, calib_test и acitest раньше только собирали программу. Я добавил запуск после сборки, отчёты пишутся в `results\build_20261221\<тест>` (старые отчёты не перезаписываются). Копии: `b.bat.bak_20261221c`.

## 4. Коммит

Один коммит «TASK_artus_studio_build_20261221.md: …» без push. В него вошли ScCalibPage.cpp/.h, ScCalibRun.cpp, три b.bat и этот отчёт.
`tasks\inbox_permissions.json` уже был изменён до начала задания (правка 21.12 19:18 с согласия Дмитрия). Он в этот коммит не включён и остался изменённым в рабочей папке.

## 5. Что Дмитрию проверить на приборе (все шаги)

Датчик L15-7H40-A5 на фантоме CIRS 040GSE. Для пунктов про Compound — фантом из задания compound_live_fix.

**А. Запуск и Positions**
1. Закрыть ArtUs Studio, если она открыта (рабочую копию из run_* закрыть, если нужно освободить прибор).
2. Запустить `C:\rx\rfdc_src\x64\Release\ArtUsStudio.exe`. Откат, если что-то не так: закрыть программу, удалить ArtUsStudio.exe и переименовать `ArtUsStudio.exe.bak_20261221c` в `ArtUsStudio.exe`.
3. Нажать **F11**, если панель вкладок не видна. Открыть вкладку **Calibration**.
4. Раскрыть список **Positions**: должны быть видны 1…8 без прокрутки, выбрано 3 (или значение из ini).
5. Выбрать, например, 6. В строке оценки под списками должно появиться «x 6 positions» и новое время. Закрыть программу и открыть снова: выбор 6 должен сохраниться (ini [calib] positions=6).

**Б. Пол шума ACI (по отчёту artus_studio_aci_noise_floor.md)**
6. Настройки: 10 МГц, плотность High, мощность 0, фокус 18 мм, глубина 50 мм.
7. Открыть вкладку **ACI** (F11, если вкладок не видно), нажать **F2** (ACI ON).
8. В статусе вкладки ACI должна быть строка `noise floor on, margin 10 dB, from 37.50 mm (N: noise_L15-7H40-A5_10MHz_High.csv)`. Низ кадра глубже ~38 мм должен стать темнее и меньше шуметь.
9. Открыть `C:\rx\rfdc_src\x64\Release\sc_interp.ini`, в `[aci]` поставить `noise_margin_db=0`, сохранить, нажать **F9** в окне программы. В сообщении F9 должно быть `noise floor off (noise_margin_db=0)`, низ кадра — прежний (светлый).
10. Вернуть `noise_margin_db=10`, сохранить, **F9**. В сообщении должно быть `noise floor on, margin 10 dB, from 37.50 mm`.
11. По желанию — запись при 10 и при 0 дБ. В header.json записи будет блок `"noise_floor"`.

**В. B Compound в живом режиме (по отчёту artus_studio_compound_live_fix.md)**
12. Включить B Compound: 10°, 3 угла.
13. На вкладке ACI включить ACI и Compound. Картинка должна быть живой и не замирать, в заголовке не должно быть «no output».
14. Несколько раз нажать **Shift+F3**: Corrected и Naive должны переключаться, картинка остаётся живой.
15. Выключить ACI. Должен прозвучать один сигнал, в заголовке — «Own display: compound not supported, Usgfw2 picture shown», на экране живая картинка Usgfw2.
16. Нажать **F4**: родная картинка Usgfw2 должна работать.
17. Переключиться в B Standard: своя картинка возвращается («ACI output restored - own picture shown» или обычный заголовок).
18. Если картинка остановится — переписать причину из заголовка «ACI: no output (reason: …)».

**Г. Отправить и подтвердить**
19. Закрыть программу штатно. Прислать `C:\rx\rfdc_src\x64\Release\sc_interp.log`: в нём нужны строки «2D format (Compound) … subframes … angles», «line geometry of subframe», [COMPOUND] «subframe angles (index:deg)», [OWN], а также строки выбора профиля ACI с noise floor.
20. Если всё в порядке, написать в чате «push». Push делается только по вашему слову.
