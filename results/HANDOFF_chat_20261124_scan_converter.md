# Передача контекста: трек A, этап 1 — альтернативный интерполятор скан-конвертера ArtUs

Дата: 24.11.2026. Автор: Claude (Cowork) для Дмитрия Новикова, Telemed.
Назначение: перенести состояние работы в новый чат. Читать целиком перед продолжением.

---

## 1. Рамка проекта и решения Дмитрия

Проект: оптимизация RX-тракта ArtUs (EXT/OEM-1H), датчик L15-7H40-A5, фантом CIRS 040GSE.

Работа разделена на два трека (решение Дмитрия от 19.11):

- Трек A — пост-обработка. Источник: выход бимформера (точка 1, coherent factor = 0). TFC, Гильберт, лог, интерполяция, фильтры — на ПК.
- Трек B — бимформинг (апертура, аподизация, RTB).
- Отложено и не трогать без команды: multiline/High density, coherent factor, FPGA/драйвер, оптимизация TFC-фильтра, ЭМ-фон лаборатории, тонкие горизонтальные линии на 38–40 мм.

Этапы трека A:

- Этап 1 (текущий): альтернативный интерполятор в скан-конвертере B-режима, сравнение со штатным в реальном времени.
- Этап 2: beamformed RF из RF Data Tool в ПК и собственный тракт обработки.

Позиции Дмитрия, которые нужно помнить:

- Штатный скан-конвертер, по SDK и ArtUs User Guide Rev. 2.7 (14.04.2025, раздел Signal Processing), — bi-linear interpolation. Задача: сделать другой и понять, что ещё в этом месте можно изменить.
- Плотность линий: Standard = 192 линии (работаем с ней), High = 384 (параллельный бимформинг — отдельная тема).
- iContrast реализован в FPGA, не после скан-конвертера.
- Круглая точка на фантоме должна достигаться апертурой, а не зарезанием полосы датчика.
- HPF: срезать ниже ~3.5–4 МГц, чтобы не было вертикальных серых полос. Крутизна фильтра должна быть согласована с датчиком. Оптимизация TFC — отдельная тема.

## 2. Правила работы (обязательны)

- Отвечать по-русски, обращение «Дмитрий», без эмодзи. Объяснять просто, задавать вопросы, спорить по делу, не распыляться.
- В отчётах по запросу — только метрики и выводы из них, без гипотез о фильтрах. Каждое утверждение — с числами и ссылкой на файл/строку.
- Работать только внутри C:\rx. Оригиналы (Desktop\ArtUs RF Data Control, Program Files, драйверы, реестр Telemed) — только чтение; менять копии.
- Прибор используется только на фантоме CIRS 040GSE. Никогда не менять передачу, мощность, частоту, параметры пульсера — только приём и обработку.
- Перед любой правкой реестра: экспорт текущего значения в C:\rx\registry_backup\, в конце восстановить.
- Исходники Usgfw2 — только чтение.
- Не удалять файлы без спроса. Email пользователя — приватный.
- UI-правило (24.11, записано в C:\rx\CLAUDE.md): любое действие, результат которого Дмитрий должен увидеть, даёт видимое сообщение на экране, а для записи — ещё и звуковой сигнал. В инструкциях перечислять ВСЕ шаги, включая открытие нужных окон (например, F11).

## 3. Окружение

Windows-ПК с ArtUs, связанный с сессией Cowork. Папка C:\rx подключена (в device_bash это $HOME/mnt/rx).

На этом ПК установлен Claude Code (путь %USERPROFILE%\.local\bin добавлен в PATH, рабочая папка C:\rx). Он собирает код по командам из md-файлов.

Visual Studio 2022 установлена. Своя strmbase: C:\rx\dshow\, выход lib\x64\Release\strmbase.lib.

Mac (/Users/DmitryNovikov/Downloads/Ultrasound Research TMP/rx_experiments) сейчас не связан с сессией. Там лежат postproc/ (rfdc_io.py, postproc.py, verify_iq_to_8bit.py, expA1*, expA2*), data_raw/rfdc_verif, data_raw/tfc_registry (ArtusDevice.cpp, таблицы TFC), скрипты exp1d/exp1e, результаты S10_*.

Источник ПО: \\IOMEGA\Latest Software — SDK 4.4.1b60 и RF Data Control 2.3.0. RF Data Control — собственное приложение Telemed, не часть SDK.

## 4. Структура C:\rx

| Путь | Содержимое |
|---|---|
| CLAUDE.md | Правила, этапы 1–2, UI-правило |
| sdk\USGFW2 SDK 4.4.1b60\ | SDK: include (USGFWSDK, USGFWDDK), guide (usgfw2_sdk_programmers_guide.pdf/.doc), samples_cpp_vs2022, samples_cpp_cli_vs2022. Получение Plugin4: pw_auto_trace\usg_ext1\PWExt1.cpp, стр. 57–75 |
| rf_data_control_2.3.0\ | Официальная копия, подпапка 2.3.0 с исходниками |
| rfdc_src\ | Рабочее дерево сборки (модифицировано Claude Code) |
| rfdc_src_old\ | Ранняя попытка, сохранена |
| rfdc_mod\ | Черновики: ScInterp.h/.cpp, INTEGRATION.md (в части получения Plugin4 неверен), sc_interp.ini, sc_dump_analyze.py, sdk441_include\usgfw.h |
| dshow\ | Своя сборка strmbase |
| results\ | Отчёты и видео (см. раздел 7) |
| usgfw2_src\Usgfw2_Modules\Usgfw2_Modules\ | Исходники Usgfw2, 6150 файлов, только чтение |
| registry_backup\ | Для бэкапов реестра (пока не использовалась) |

## 5. Что сделано в RF Data Control (rfdc_src)

- ScInterp интегрирован как плагин скан-конвертера.
- Получение IUsgfwScanConverterPlugin4: через IUsgfwScanConverterPlugin3::GetScanConverterObj, затем IUsgfwScanConverterPluginCB2 (как в PWExt1.cpp). QueryInterface от объекта фильтра не работает.
- Флаги передаются явно (want=0x1806 был только начальным вызовом): USPC2_BUFFER_INPUT 0x2, USPC2_INTERIM 0x4, USPC2_BUFFER_INPUT_INTERIM 0x80, USPC2_INTERIM_BUFFER_OUTPUT 0x200, USPC2_MEDIA_TYPE 0x800, USPC2_PARAMETER 0x1000, OutputBufferCB.
- На этом приборе InterimBufferCB не вызывается никогда; штатный interim приходит через InInterimBufferCB. Источник окна сравнения переключён на него.
- Формат выхода берётся из GetCurrentMediaType, pin 2: VIDEOINFO 512×512, 32 бит.
- Окно сравнения (открывается F11): штатное | наше bilinear | наше Lanczos, лупа. Кнопка «Записать серию (20 кадров)». Статус пишется в заголовок окна, запись сопровождается MessageBeep.
- F8 с клавиатуры Surface не доходил (Fn+F8), поэтому сделана кнопка.
- Лог: rfdc_src\x64\Release\sc_interp.log.
- Дампы: rfdc_src\x64\Release\sc_dumps\dump_000_* (одиночный кадр) и sc_dumps\series_000\ (20 кадров, входные кадры 1297–1316, без пропусков). Мой архив для переноса: series_000.tgz.

Текущий sc_interp.ini (рядом с exe):

```
[sc]   enable=1
[view] dpi_aware=0, layout=0, img_w=512, img_h=512, compare_flip_y=0, loupe
```

Исправленные проблемы:

- layout=1 уводил изображение на y=1456, поэтому layout=0.
- img_w=640 при layout=0 налезал на RF-график, поэтому 512.
- Не строилась карта — не было media type, теперь берётся из pin 2.
- Пустое окно сравнения — переход на InInterimBufferCB.

## 6. Измеренная геометрия и вход

- Вход B: 192 луча (Standard), 710 точек, pitch 1024, pointTime 75 нс, dz = 0.05775 мм (3 сэмпла АЦП на точку).
- Interim: 512×512, 8 бит, пиксель ≈ 0.080 мм. Линии от −19.2 до +19.2 мм.
- Выходной прямоугольник RF Data Control фиксирован 512×512: sampleDlg.cpp, стр. 2009–2010 (img_w/img_h).
- Программа DPI-unaware (EnableDpiAwareness=false), масштаб экрана 125%. Моё утверждение «Windows растягивает» было оспорено. Уточнение: EchoWave адаптирует свой rect, RF Data Control — нет.

## 7. Результаты сравнения (штатный / наш bilinear / наш Lanczos)

Файлы:

- results\SC_dump000_report.md — только метрики, переписан по просьбе Дмитрия.
- results\SC_dump000_native_bilinear_lanczos.png
- results\SC_series000_report.md — с дополнением по нижнему левому углу.
- results\SC_series000_video.mp4 — три панели плюс кроп нитей.
- results\SC_series000_corner_video.mp4
- results\SC_dump000_native_graymap.csv — вспомогательный.

Кадр dump_000 и серия series_000:

| Метрика | Штатный | Bilinear | Lanczos |
|---|---|---|---|
| Средний уровень | 56.9 | 64.5 | 64.5 |
| Контраст мишени | 10.2 | 9.2 | 9.2 |
| gCNR | 0.269 | 0.275 | 0.266 |
| Латеральное зерно 5–11 мм, мм | 0.570 | 0.537 | 0.462 |
| Латеральное зерно 30–37 мм, мм | 0.961 | 0.922 | 0.858 |
| Аксиальное зерно 30–37 мм, мм | 0.235 | 0.277 | 0.274 |
| Ширина нити латерально, мм | 0.951 | 0.981 | 0.981 |
| Ширина нити аксиально, мм | 0.503 | 0.560 | 0.559 |
| Пик нити | 182.5 | 164 | 165 |
| Ср. межкадровая разница, весь кадр | 0.57 | 0.54 | 0.60 |

Нижний левый угол, 30–41 мм, нестационарные наводки:

| Метрика | Штатный | Bilinear | Lanczos |
|---|---|---|---|
| Временное std | 1.89 | 2.24 | 2.45 |
| p95 временного std | 2.97 | 3.84 | 4.22 |
| Ср. межкадровая разница | 1.56 | 1.81 | 1.97 |
| Временное / пространственное std | 0.125 | 0.135 | 0.145 |

Геометрия совпадает: сдвиг 0, масштаб 1.000.

Вывод из метрик:

- Штатное изображение темнее на 7.6 уровня.
- У штатного аксиальное зерно мельче, а пик нити выше.
- В углу с наводками штатное спокойнее во времени на 16–23%.
- Lanczos даёт самое мелкое латеральное зерно.

Наблюдения Дмитрия (живое изображение):

- На ткани ему больше нравится правая (наша) картинка.
- На фантоме в штатном окне наводки в левом нижнем углу почти не видны — сглажены.
- Отличаются структура фантома и размер спекла.
- По виду похоже на edge enhancement / фильтр в штатном пути.

## 8. Анализ исходников Usgfw2 (начат 24.11, только чтение)

Источник: C:\rx\usgfw2_src\Usgfw2_Modules\Usgfw2_Modules\Source\. Есть две реализации скан-конвертера:

- Usgfw\ScanConvBFilter.cpp (6017 строк) + .h — входит в Usgfw\usgfw.vcxproj (собственно Usgfw2.dll).
- ScanConverter2\ScanConvFilter.cpp, ScanConverter2D.cpp, ProgCalculator.cpp, SpeckleFilterSettings.cpp — отдельный модуль с той же логикой NeatView (Transform на стр. 2670, NeatView 2711–2780, InterimBufferCB 2821, InInterimBufferCB 2860).
- Какой из двух работает на приборе, ещё не установлено. Проверить по загружаемым DLL или по регистрации фильтра.

Установлено по коду (ScanConvBFilter.cpp):

1. Порядок в CScanConvBFilter::Transform (стр. 778–1000):
   - InputBufferCB;
   - m_ScanConverter.ProcessRawData(pSrcData) — интерполяция в 2D-буфер;
   - пространственный фильтр NeatView на 2D-буфере, если m_fPerformNeatViewProcessing; параметры m, edge, sigma1, alpha, interpol, NL, wtype1 берутся из m_pSrfParamsTable[m_nSrfIndex];
   - InterimBufferCB / InInterimBufferCB с m_ScanConverter.m_pOutputBuffer;
   - палитра ippiLUTPalette_8u32u_C1R (стр. 5154 в ScanConverter2/ScanConvFilter.cpp; в ScanConvBFilter — аналогично).
   - Следствие: «штатный interim», который мы захватываем через InInterimBufferCB, — это буфер ПОСЛЕ NeatView-фильтра (если тот включён), но ДО палитры.
2. Включение фильтра:
   - по умолчанию m_fPerformNeatViewProcessing(false) — конструктор, стр. 167; поле в ScanConvBFilter.h, стр. 416;
   - включается методом EnableProcessing(BOOL fEnable) (стр. ~4830–4865, присвоение на стр. 4862), состояние читается IsProcessingEnabled().
3. Выбор библиотеки фильтра:
   - список DLL читается из реестра, ключ «NeatView DLLs» (код вокруг стр. 2050–2191, сортировка по dwLibraryCode);
   - текущая библиотека выбирается SetAcceleration(n): ищется dwLibraryCode == n+1 (стр. ~4995–5053); если список пуст, обработка выключается (стр. 5012–5013);
   - GetAcceleration возвращает m_nCurrentNeatViewFilter.
4. Параметры фильтра:
   - m_nSrfIndex(0), m_nNumberOfSettings(0), m_pSrfParamsTable(NULL) — конструктор, стр. 143–145;
   - SetCurrentSetting(nSetting) задаёт m_nSrfIndex (стр. 4910);
   - файл параметров читается SrfSetParameterFile (стр. 5154): бинарный файл с заголовком SRP_FILE_HEADER, fourcc 'TSRP';
   - имя файла — m_pszParFileName, GetParameterFile;
   - при CalibrationEnabled=1 (HKLM, MAIN_REGISTRY_PATH, GetCalibrationEnabled) файл перечитывается при каждой смене setting.
5. Инициализация DLL фильтра: AdjustNeatViewFilterParameters (стр. 5952) — pInitializeFilterMethod(width, height, pitch) при смене размера.
6. Интерполяция: CScanConverter2D::ProcessRawData (стр. 3228) и Calculate (стр. 3327, строка `*pCalcOutBuffer = pPalette[(BYTE)(nPointP >> 16)];` — fixed-point, таблица калькулятора CreateCalculatorTable, стр. 3721). Подробно ещё не прочитано.
7. RF Data Control (rfdc_src\sample\sampleDlg.cpp, стр. 1057–1065) только перечисляет интерфейсы IUsgRejection2, IUsgImageEnhancement, IUsgClearView, IUsgFrameAvg по GUID; значения не выставляет (по предыдущему просмотру).

Пока НЕ установлено (следующие шаги):

- Кто вызывает EnableProcessing / SetAcceleration / SetCurrentSetting на приборе и с какими значениями: вероятно, объект IUsgClearView (PureView 101–116, NeatView 201–216, TrueView 601–616) и пресеты датчика. Искать в Source\Usgfw (grep EnableProcessing, SetCurrentSetting, ClearView) и в Source\ClearView, Source\PureView, Source\TrueView.
- Какие DLL прописаны в реестре «NeatView DLLs» на этом ПК, и какой .srp-файл загружен. Чтение реестра делать через Claude Code в PowerShell, только чтение, с экспортом в registry_backup.
- ProcessRawData: есть ли обработка вдоль строки до интерполяции (сглаживание, line averaging).
- Где FrameAvg (межкадровое усреднение) — в скан-конвертере или раньше. Это прямо связано с меньшим временным std в углу.
- Rejection, Image Enhancement, gamma и серая карта: где применяются и значения по умолчанию.
- SpeckleFilters\specklefilters_info.txt, SpeckleFilters\specklefilter2* — описание алгоритма NeatView.
- Затем связать с метриками: темнее на 7.6, спокойнее во времени, другое зерно.

## 9. Ошибки, которые я допускал (не повторять)

- Утверждал «вся разница — серая карта» без проверки — Дмитрий опроверг, отчёт переписан на чистые метрики.
- Утверждал «штатное не спокойнее во времени» — опровергнуто анализом угла.
- Писал в INTEGRATION.md неверный способ получения Plugin4.
- Не упомянул F11 в инструкции — отсюда UI-правило.
- Ранее: «iContrast после скан-конвертера» (неверно — FPGA); путаница со Standard; выдуманное требование «без полос от переключения» TFC; графики с aspect=auto (кисты овальные).
- Уходил в сторону (multiline, ЭМ-фон, FPGA) — Дмитрий возвращал к теме. Держать фокус на этапе 1.

## 10. Следующий шаг в новом чате

Дочитать исходники по списку раздела 8 и дать Дмитрию ответ: что именно делает штатный путь B-режима, со ссылками «файл:строка», без догадок. После этого вместе решить, что делать с нашим интерполятором:

- повторить NeatView/FrameAvg;
- сравнить с выключенным штатным фильтром;
- или оставить чистую интерполяцию.

Возможные задачи потом:

- серия с движущимся датчиком;
- этап 2 (beamformed RF);
- режим автоматизации;
- тесты аподизации через реестр (подмена имени файла аподизации, перезапуск программы);
- DPI-aware / больший rect.

Дополнительные документы проекта: claude/Usgfw2_SDK_scan_converter_notes.md, claude/Two_tracks_and_RF_Data_Control.md, claude/Postproc_track_A_status_20261119.md, claude/Engineering_Reports_findings_20261119.md.
