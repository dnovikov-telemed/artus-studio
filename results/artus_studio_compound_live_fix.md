# B Compound в живом режиме: остановка вывода ACI / своего экрана — разбор и исправление

Задание: C:\rx\tasks\running\TASK_artus_studio_compound_live_fix.md (21.12.2026). Исполнитель — Claude (режим почтового ящика).

Дмитрий, коротко: картинка в B Compound останавливалась не из-за подкадров, а из-за формата строк скан-конвертера.
В Compound Usgfw2 отдаёт строки в другом формате (ULTRASOUND2D_INFO), а наш код читал его как формат B Standard.
Получалось «точек на строку = 0», карта вывода не строилась, поэтому и свой экран, и ACI показывали 0 кадров/с.
Это исправлено. Кроме того, в ACI теперь идут все подкадры, каждый со своим углом. Добавлен «сторож»: если нет вывода
дольше 0,5 с, показывается картинка Usgfw2, а в заголовке появляется причина и звучит один сигнал.
Все офлайн-проверки прошли (C:\rx\results\compound_live_fix\live\compound_live.txt: «RESULT ALL CHECKS PASSED», failures 0).
**ArtUsStudio.exe я не собирал и копию exe не делал**: копирование exe запрещено правилом разрешений. Эти шаги — ваши, см. раздел 6.

## 1. Как приходят подкадры Compound (пункт 1 задания)

- **Один вызов колбэка = один подкадр.** RF/I+Q приходит в `SampleGrabberCallback::SampleCB` (sampleDlg.cpp:11771) и `BufferCB` (sampleDlg.cpp:11690).
  Каждый вызов получает один IMediaSample. Номер подкадра берётся из свойств этого сэмпла:
  `nSubFrameIndex = (AM_SAMPLE2_PROPERTIES::dwTypeSpecificFlags >> 4) & 0xf` (sampleDlg.cpp:11729 и :11801).
  Затем вызывается `ProcessSample(pBuffer, …, pFrameInfo, nSubFrameIndex, …)` (sampleDlg.cpp:11764 и далее в SampleCB).
- **Смысл nSubFrameIndex** — номер угла в наборе Compound (0 … SubFramesNumber−1). Формат кадра (ULTRASOUNDRF_INFO, usgdatarf.h:103-114)
  один на все подкадры. В нём есть `SubFramesNumber` и массив `UsgBeamVector[]` для всех подкадров: вектор луча k подкадра s
  лежит по индексу `s*BeamsPerFrame + k`. Так он используется в `SetRFDataI32_full_frame` (sampleDlg.cpp:11188, запись кадра с индексом подкадра, вызов :11106)
  и в примере SDK samples_cpp_cli_vs2005\b_auto\usg_ext1\Bext1.cpp:163-188.
- **Связь с регулятором Compound Subframe** (`m_nSubFrameIndex`, загрузка sampleDlg.cpp:4919-4928, сохранение :5478, Get/Set :7508-7547):
  регулятор только выбирает, какой подкадр показывать на графике RF-строки (`set_iq = false`, если индекс не равен выбранному, sampleDlg.cpp:11090).
  Тот же номер нужен для геометрии строк `GetCoordinates4` / `GetScanLine2` (sampleDlg.cpp:7873, 8363, 9927, 9971).
  Подкадры приходят все независимо от регулятора.
- **Что было до 21.12:** в ACI шёл только подкадр с индексом 0 (с векторами подкадра 0). Журнал прибора
  C:\rx\rfdc_src\x64\Release\sc_interp.log (18:48–18:49) показывает: все кадры с индексом 0 наклонены на −10° («set without 0 deg (-10)»);
  подкадров с индексом ≠ 0 около 20 в секунду (последние индексы 1 и 2). Значит, индекс 0 соответствует −10°.
  Каким углам соответствуют индексы 1 и 2 (0° и +10°), журнал не показывает. Код от этого соответствия не зависит.

## 2. Почему останавливался вывод (и при ACI вкл, и при ACI выкл)

Журнал sc_interp.log (18:48–18:49):
- MediaTypeCB: «input beams=32 points=0 pitch=384 bits=897»;
- входной пин: formattype {958BE04D-A92C-4FE7-8F7B-F93715066323} (FORMAT_UltrasoundInfo2D), subtype {1A81084A…} (MEDIASUBTYPE_Compound2D, usgfw.h:111-122), cbFormat=23128;
- «карта: формат ещё не известен», [ACI] «PROBLEM ACI: ScInterp output map not built yet»; PERF: сбор 28 к/с, usg 28, own 0.0.

В Compound на вход скан-конвертера приходит структура ULTRASOUND2D_INFO (usgdata.h:332-342). В ней перед заголовком
есть ViewAngle и ScanningFlags, поэтому заголовок начинается со смещения 56, а не 48. Наш код читал её как
BULTRASOUND_INFOHEADER и получал сдвинутые поля: 32 строки, 0 точек, «bits=897».
Проверка G это подтверждает: старое чтение на модели формата даёт ровно «beams=32 points=0 pitch=384 bits=897»
(compound_live.txt, раздел G; 23128 = 88 + 3·384·20).
Без карты ScInterp не выводил ничего, а ACI строит свою карту из карты ScInterp — поэтому вывод стоял в обоих режимах.

Родная картинка Usgfw2 от этого пути не зависит. `InInterimBufferCB` рисует только в свой буфер, экран Usgfw2 не трогает
(ScInterp.cpp, комментарий «экран не трогаем»). Скан-конвертер Usgfw2 работает как раньше; F4 показывает родную картинку.

## 3. Что исправлено

1. **Формат Compound (ScInterp.h / ScInterp.cpp).** Новая функция `ScParseInputFormat` (ScInterp.cpp:363) читает ULTRASOUND2D_INFO:
   строки, точки, шаг, число подкадров и угол каждого подкадра (по первому вектору подкадра). B Standard читается как раньше.
   Карта строится по подкадру с наименьшим |углом| (ScInterp.cpp:991, запись в журнал «line geometry of subframe N»).
   Для Compound проверка «линейный датчик» требует только параллельности строк, наклон разрешён (ScInterp.cpp:1007).
   Сами 2D-строки Compound в свой интерполятор не подаются (ScInterp.cpp:558, счётчик m_n2D): Usgfw2 их уже совместил.
2. **Все подкадры — в ACI (sampleDlg.cpp:11040-11055, ScDisplay.cpp:16).** Геометрия I+Q-кадра вынесена в
   `AciIqGeomFromRf(pFrameInfo, nSubFrameIndex, g)`: векторы берутся из `UsgBeamVector[s*BeamsPerFrame + k]`.
   В ACI-компаунд идёт каждый подкадр s < SubFramesNumber со своим углом. Индекс вне диапазона не используется и считается.
   Условие `mode == SCAN_MODE_B && точка 4 && 32 бита` то же, что раньше, поэтому CD, PW и каналы не затронуты.
   Калибровка и захват сырых кадров пропускают наклонённые подкадры (ScDisplay.cpp:993-1019, счётчик в журнале).
3. **Набор без 0°** — как и раньше, AciCompound выводит подкадр сам по себе (код 2): вывод не останавливается (проверка J).
4. **Сторож вывода (sampleDlg.cpp:14206 `ScOwnWatchdog`, вызывается каждые 200 мс из ScAciTick).**
   - Свой экран выключен из ACI и строки в 2D-формате → сразу «Own display: compound not supported, Usgfw2 picture shown» (sampleDlg.cpp:14223).
   - Сбор идёт (входной счётчик менялся за последние 0,5 с, не стоп-кадр), а выведенные кадры не меняются больше 0,5 с →
     «ACI: no output (reason: …) - Usgfw2 picture shown» (или «Own display: no output (…)», sampleDlg.cpp:14226).
     Причина берётся из `ScOwnDisplay::StallHint()` (ScDisplay.cpp:913): нет I+Q / ошибка компаунда / ждёт набор углов / поток FA не даёт кадр / …
   - При срабатывании своё окно скрывается, показывается полная картинка Usgfw2, заголовок меняется на 6 с, звучит один MessageBeep,
     в журнале появляется запись [OWN]. Строка видна и в статусе ACI (sampleDlg.cpp:14155).
   - Когда кадры снова пошли, своё окно возвращается, а в заголовке появляется «ACI output restored - own picture shown».
5. **Журнал [COMPOUND] (раз в 5 с)**: сколько подкадров с индексом ≠ 0 отдано в ACI, сколько индексов вне SubFramesNumber,
   углы по индексам («0:-10.0 1:+0.0 2:+10.0»), сколько наклонённых подкадров пропустила калибровка или захват.

Резервные копии: ScInterp.h/.cpp, ScDisplay.h/.cpp, sampleDlg.h/.cpp, tools\compound_live\compound_live.cpp,
x64\Release\sc_interp.ini → *.bak_20261221b (сделаны через tools\bak_util.py). Копию ArtUsStudio.exe.bak_20261221b сделать не удалось:
команда копирования exe отклонена правилом разрешений, обходить его я не стал.

## 4. Проверки (без прибора)

Офлайн-проверка tools\compound_live (rfdc_src\tools\compound_live\b.bat): сборка 0, запуск 0, итог «RESULT ALL CHECKS PASSED», failures 0.
Полный вывод: C:\rx\results\compound_live_fix\live\compound_live.txt.
- A–F (старые проверки компаунда): без изменений — A: выводов 14, ожиданий 3, расхождение 0 пикселей; B–F OK.
- G (формат): cbFormat 23128. Старое чтение = журнал прибора (32/0/384/897). Новое: 384 строки × 897 точек, шаг 1024, 8 бит,
  compound, flags 0x7, 3 подкадра −10/0/+10°. B Standard: 384×884, как раньше. Колбэк ScInterp: 5 кадров Compound → в свой
  интерполятор +0 (Frames2D 5); 5 кадров B → +5.
- H (как в колбэке, COMP1 a10, индексы 1 0 2 1 0): выводов +1, ожиданий +3, набор из 3 углов. L против
  C:\rx\aci_chain\test_vectors_compound\L_corrected.f32: 996480 точек, max |dL| = 0,000019 дБ.
- I (непрерывно, 30 подкадров): выводов +27, ожиданий +3, показано +27, потеряно 0; углы по индексам 0:−10.0 1:+0.0 2:+10.0; 0 пикселей расхождения.
- J (набор без 0°): «no 0 deg» +18, показано +18; 0 пикселей расхождения с выводом одиночного подкадра.
- K (Compound выключен в ACI): пропущено +12, показано +6; 0 пикселей расхождения.

Компиляция sampleDlg.cpp / ScInterp.cpp / ScDisplay.cpp с флагами Release (tools\compound_live_fix_check\b.bat): compile=0.
В новом коде предупреждений нет, остались только старые (C4311/C4302/C4101/C4244/C4996 в нетронутых строках).
Регрессионная сборка утилит на изменённых ScDisplay/ScInterp: acilive, dark_chain, fa_rate, strip_live — build=0.
acitest_gl (вторая строка acilive\b.bat) не линкуется: в строке сборки нет FrameAvg.cpp, ошибка LNK2001 FrameAverager::*.
Это старая ошибка, AciChain/FrameAvg я не менял.

Что офлайн проверить нельзя: сторож (заголовок, сигнал, скрытие окна) работает внутри диалога — это проверка на приборе.
Сам ArtUsStudio.exe не собран.

## 5. Изменённые файлы

rfdc_src\sample\ScInterp.h, ScInterp.cpp, ScDisplay.h, ScDisplay.cpp, sampleDlg.h, sampleDlg.cpp;
rfdc_src\tools\compound_live\compound_live.cpp, b.bat (разделы G–K и запуск);
rfdc_src\tools\compound_live_fix_check\b.bat (новый, проверка компиляции);
results\compound_live_fix\ (logscan.py, logsum.py, live\compound_live.txt).

## 6. Шаги для Дмитрия на приборе

1. Закройте ArtUsStudio, если открыта.
2. В Проводнике откройте C:\rx\rfdc_src\x64\Release, скопируйте ArtUsStudio.exe и переименуйте копию в ArtUsStudio.exe.bak_20261221b.
3. Соберите программу, как обычно: C:\rx\rfdc_src\build_aci.bat. Убедитесь, что сборка прошла без ошибок.
4. Запустите ArtUsStudio, датчик L15-7H40-A5 на фантоме (Leeds, как в задании).
5. Включите B Compound: 10°, 3 угла.
6. Откройте вкладку ACI, включите ACI и Compound. Ожидается живая картинка, которая не замирает. В заголовке нет «no output».
7. Нажмите Shift+F3 несколько раз: Corrected / Naive должны переключаться, картинка живая.
8. Выключите ACI. Ожидается: один звуковой сигнал, в заголовке «Own display: compound not supported, Usgfw2 picture shown»,
   на экране живая картинка Usgfw2 (не стоп-кадр).
9. Нажмите F4: родная картинка Usgfw2 должна работать.
10. Переключитесь в B Standard: своя картинка должна вернуться («ACI output restored - own picture shown» или обычный заголовок).
11. Пришлите C:\rx\rfdc_src\x64\Release\sc_interp.log. Нужны строки «2D format (Compound) … subframes … angles»,
    «line geometry of subframe», [COMPOUND] с «subframe angles (index:deg)» и записи [OWN].
    По ним станет видно, каким углам соответствуют индексы 1 и 2.

Если картинка всё же остановится, в заголовке и в журнале [OWN] будет причина «ACI: no output (reason: …)» — пришлите её.

Коммит: один, с именем файла задания, без push (push — только по вашему слову).
