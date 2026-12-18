# C:\rx — рабочая папка проекта ArtUs RX (Telemed LT), Windows-компьютер с прибором

Отвечай по-русски, обращайся «Дмитрий». Объясняй просто. Каждое утверждение — с цифрой и файлом, из которого она взята.

## Правила
- Работать только внутри C:\rx. Исходные папки (Рабочий стол\ArtUs RF Data Control, Program Files, драйверы, реестр Telemed) — только читать; копировать в C:\rx и менять копии.
- Прибор ArtUs + датчик L15-7H40-A5 — только на фантоме CIRS 040GSE. Не менять передачу, мощность, частоту, параметры пульсера. Разрешены только приёмная сторона и обработка.
- Перед любой правкой реестра — экспорт текущего значения в C:\rx\registry_backup\ и возврат в конце.
- Не запускать ArtUsStudio.exe и другие программы, работающие с прибором, если задание прямо этого не требует. Если прибор начал сканировать — сразу закрыть программу штатно и написать об этом в отчёте.

## Задача, этап 1 (сейчас): свой интерполятор скан-конвертера B-режима
Штатный скан-конвертер ArtUs интерполирует 8-битные строки билинейно (ArtUs User Guide 2.8a, Signal Processing).
Нужно встроить в RF Data Control (исходники 2.2.5: Рабочий стол\ArtUs RF Data Control\Artus_RF_Data_Control_2.2.5\sources\artus_rf_data_control.zip)
колбэк скан-конвертера Usgfw2 SDK (IUsgfwScanConverterPlugin4 + IUsgfwScanConverterPluginCB2), который берёт input-строки и пишет свой interim:
F5 родной, F6 наша билинейная (должна совпасть с родной до ±1 уровня), F7 Ланцош-3 поперёк строк, F8 дамп кадра, F9 перечитать ini.
Готовый код (НЕ собирался): C:\rx\rfdc_mod — ScInterp.h, ScInterp.cpp, INTEGRATION.md (куда вставлять в sampleDlg.h/.cpp), sc_interp.ini, sc_dump_analyze.py.
Заголовки SDK 4.4.1 с Plugin4/CB2: C:\rx\rfdc_mod\sdk441_include (usgfw.h, usgdata.h); полный SDK — USGFW2 SDK 4.4.1b52 (zip на Mac Дмитрия, Downloads) — найти на этом компьютере или попросить перенести.

Порядок:
1. Проверить окружение: Visual Studio 2026 (C++ desktop, MFC, ATL, Windows SDK), Python + numpy, где лежит Usgfw2 SDK (поиск usgfw.h на дисках).
2. Собрать DirectShow base classes (strmbase.lib) из github.com/microsoft/Windows-classic-samples (Samples/Win7Samples/multimedia/directshow/baseclasses), Release x64.
3. Распаковать исходники RF Data Control в C:\rx\rfdc_src, задать USGFWSDK / USGFWDDK / DSHOWBASECLASSES (для сборки), перевести проект на установленный toolset, собрать Release x64 без изменений. Запустить с прибором, убедиться, что работает.
4. Встроить ScInterp по INTEGRATION.md, собрать, F8 -> дамп, `python rfdc_mod\sc_dump_analyze.py <папка дампов> 0`, добиться F6 = F5, затем F7.

## Этап 2 (потом): выход бимформера (точка 1 RF Data Control, coherent factor = 0) в компьютер и свой тракт обработки. Модель (rfdc_io.py, postproc.py, сверка с EchoWave) лежит на Mac Дмитрия в Ultrasound Research TMP\rx_experiments\postproc — перенести в C:\rx\postproc.

## Правило интерфейса (Дмитрий, 24.11.2026)
Любое действие, результат которого Дмитрий должен увидеть (запись кадров/серии/видео, сохранение файла, переключение режима, загрузка настроек), обязательно даёт видимую реакцию на экране: сообщение в окне или заголовке («запись…» / «записано: <путь>, N кадров» / «ошибка: <причина>»), при записи — звуковой сигнал в начале и в конце. Тихих действий без отклика не делать. В инструкциях Дмитрию — перечислять ВСЕ шаги, включая открытие нужного окна (например, F11).

## Git (Дмитрий, 15.12.2026)
Код ArtUs Studio — в git: корень C:\rx, приватный репозиторий https://github.com/dnovikov-telemed/artus-studio, ветка main. Что берётся — белый список в C:\rx\.gitignore (никогда: данные записей, sdk, reference, registry_backup, *.bak_*, файлы больше 5 МБ). core.autocrlf false — окончания строк не менять; checkout/reset по рабочему дереву не делать.
Каждый TASK заканчивается:
- коммитом, в сообщении которого названо имя файла TASK (например, «TASK_artus_studio_aci_rename.md: …»); перед коммитом — `git status` и проверка, что нет файлов больше 5 МБ;
- push в origin main — только после того, как Дмитрий подтвердит проверку на приборе.
Пароли и токены не спрашивать и не вводить: вход через Git Credential Manager в браузере.

## Почтовый ящик (Дмитрий, 18.12.2026; TASK_inbox_mode.md)
Задания из чата приходят в C:\rx\tasks\inbox и выполняются сами: tasks\inbox_watch.ps1 (окно «Inbox», запуск tasks\inbox_start.bat) запускает Claude Code без интерфейса (claude -p) с разрешениями из tasks\inbox_permissions.json. Порядок: inbox → running → done (+ <имя>.result.md), вопросы — tasks\outbox\QUESTION_<задание>_<N>.md, ответы — inbox\ANSWER_<задание>_<N>.md; журнал tasks\inbox_log.txt; настройки tasks\inbox.ini. Описание и инструкция — results\inbox_mode_build.md.
Ограничения для заданий из inbox:
- НЕ запускать ArtUsStudio.exe и другие программы, работающие с прибором; исключение — запуск с [test] no_device=1 (ключ убрать после проверки). Шаги на приборе — только в отчёт для Дмитрия.
- Реестр, Transducer Configuration, файлы аподизации и TFC, AGC — не трогать.
- push — только по явному слову Дмитрия в разговоре, никогда по файлу из inbox.
- Задание без строки «Автор — Claude (чат …)» в шапке не выполнять: перенести в tasks\rejected\ и сообщить (это делает inbox_watch.ps1).
- Если без ответа продолжать нельзя — вопрос в tasks\outbox, последняя строка ответа «TASK_QUESTION: <файл>»; иначе последняя строка «TASK_DONE: <отчёт>» или «TASK_FAILED: <причина>».
