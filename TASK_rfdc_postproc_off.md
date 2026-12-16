# Задача: в нашей RF Data Control (C:\rx\rfdc_src) принудительно выключить всю пост-обработку Usgfw2

Решение Дмитрия (24.11.2026): программа не должна брать никаких пресетов из EchoWave; вся пост-обработка обнуляется
при каждом запуске, независимо от того, что лежит в реестре.

Основание (исходники Usgfw2, только чтение):
- Usgfw2 сам при создании DataView читает настройки из HKLM\SOFTWARE\TELEMED\Usgfw2\ (UsgDataView.cpp:358 -> 186-205),
  т.е. наша программа сейчас наследует то, что оставил EchoWave.
- Если значения нет, FrameAvg = 6 (UsgFrameAvg.cpp:427-431): рекурсивное усреднение alpha=(6-1)/8 (Usgfw\FrameAvgFilter.cpp:375,410).
- FrameAvg=1 => усреднения нет (FrameAvgFilter.cpp:355, условие >1). 0 недопустим (стр. 507).
- Rejection нижняя граница 0 => ничего не отсекается (Usgfw\RejectionFilter.cpp:196,257).
- ClearView Enabled=FALSE выключает ClearView/PureView/NeatView/TrueView/QuickView (UsgClearView.cpp:3404-3500).

Правила: только приём/обработка. НЕ трогать Gain, DynamicRange, TGC, Power, Frequency, iContrast, Focus, Depth, LineDensity,
Palette, TX. Работать только в C:\rx\rfdc_src. Сначала прочитать C:\rx\CLAUDE.md (UI-правило).

Шаг 0. Сначала выполнить C:\rx\TASK_registry_usgfw2_postproc.md (бэкап реестра + отчёт "до").
  Это обязательно: Usgfw2 при смене режима/закрытии сохраняет текущие значения в реестр (UsgDataView.cpp:424),
  значит после нашей программы в реестре окажутся нули, и EchoWave может их подхватить. Бэкап нужен для восстановления.

Шаг 1. Код (sample\sampleDlg.cpp, рядом с созданием остальных B-контролов, ~стр. 285-470).
  Новая функция ForcePostprocOff(), вызывать:
   (а) после создания контролов B-режима;
   (б) после каждого запуска сканирования / смены датчика / смены режима (там, где программа делает Run/Freeze-off).
  Через CreateUsgControl(data_view, IID_..., SCAN_MODE_B, 0, ...) получить и выставить:
   IUsgFrameAvg          put_Current(1)
   IUsgRejection2        put_Current(0)
   IUsgClearView         put_Enabled(FALSE)
   IUsgImageEnhancement  put_Enabled(FALSE)
   IUsgSpatialFilter     put_Enabled(FALSE)   (если контрол не создаётся — не ошибка, записать "нет")
   IUsgAdaptiveGain      put_Enabled(FALSE)   (если контрол не создаётся — не ошибка, записать "нет")
  Типы аргументов взять из Usgfw2_h.h. После каждой записи прочитать обратно get_Current/get_Enabled.

Шаг 2. Видимость (UI-правило):
  - в главном окне постоянная строка статуса:
    "Постобработка: FrameAvg=<прочитано>, Rejection=<..>, ClearView=<on/off>, IE=<on/off>, Spatial=<on/off/нет>, AGC=<on/off/нет>";
  - если хоть одно прочитанное значение не "выключено" — строка красным и MessageBeep;
  - то же самое одной строкой в заголовке окна сравнения (F11) и в sc_interp.log с временем.
  - ini-ключ [postproc] force_off=1 (по умолчанию 1); при 0 — не трогать, но статус всё равно показывать.

Шаг 3. Сборка Release x64, как раньше. Ошибки сборки исправлять только в своём коде.

Шаг 4. Инструкция Дмитрию (выводом в консоль, ВСЕ шаги):
  1) закрыть EchoWave, если открыт;
  2) запустить C:\rx\rfdc_src\x64\Release\artus_rf_data_control.exe;
  3) включить сканирование как обычно;
  4) проверить строку "Постобработка: ..." в главном окне (все off, FrameAvg=1);
  5) F11 — окно сравнения, проверить заголовок;
  6) снять серию кнопкой "Записать серию (20 кадров)" — сообщение и сигнал.

Шаг 5. Отчёт C:\rx\results\rfdc_postproc_off_build.md: что изменено (файл:строка), какие контролы создались, какие нет,
  прочитанные значения при первом запуске (из sc_interp.log). Без интерпретаций.
