# Задача: прочитать настройки пост-обработки Usgfw2 в реестре (ТОЛЬКО ЧТЕНИЕ)

Правила: работать только в C:\rx. Реестр только читать: никаких reg add / delete / import, Set-ItemProperty.
По завершении: вывести видимое сообщение "ГОТОВО: отчёт C:\rx\results\registry_usgfw2_postproc.md" и подать звуковой сигнал ([console]::beep(1000,400)).

Основание (исходники Usgfw2):
- путь: MAIN_REGISTRY_PATH = "Software\\TELEMED\\Usgfw2\\" (Source\Usgfw2\_stdafx.h:125), hive HKLM (UsgDataView.cpp:186-205);
- при создании DataView все контролы читают настройки оттуда (UsgDataView.cpp:358 -> _LoadSettings),
  при смене режима сохраняют обратно (UsgDataView.cpp:424 -> _SaveSettings).
- имена значений: "FrameAvg Level" (UsgFrameAvg.cpp:8; по умолчанию 6, если значения нет — стр. 427-431),
  "Rejection" (UsgRejection.cpp:8), "ClearView Enabled", "ClearView Index" (UsgClearView.cpp:8-9; по умолчанию выключено — стр. 3404-3409),
  "NeatView DLLs" (ScanConvBFilter.cpp:2060), "CalibrationEnabled".

Шаг 1. Бэкап (экспорт, это тоже только чтение)
  mkdir C:\rx\registry_backup (если нет)
  reg export "HKLM\SOFTWARE\TELEMED\Usgfw2" C:\rx\registry_backup\usgfw2_64_20261124.reg /y /reg:64
  reg export "HKLM\SOFTWARE\TELEMED\Usgfw2" C:\rx\registry_backup\usgfw2_32_20261124.reg /y /reg:32
  (если какой-то вид отсутствует — записать это в отчёт, не ошибка)

Шаг 2. Найти ключ "NeatView DLLs"
  reg query HKLM\SOFTWARE /f "NeatView DLLs" /k /s /reg:64
  reg query HKLM\SOFTWARE /f "NeatView DLLs" /k /s /reg:32
  reg query HKCR\CLSID /f "NeatView DLLs" /k /s
  Найденные ключи тоже экспортировать в registry_backup.

Шаг 3. Какая разрядность у RF Data Control, которую запускает Дмитрий
  Для rfdc_src\x64\Release\artus_rf_data_control.exe и ..._64.exe определить x86/x64 (PE-заголовок).
  Это решает, какой вид реестра (/reg:32 или /reg:64) реально читается.

Шаг 4. Отчёт C:\rx\results\registry_usgfw2_postproc.md — только факты:
  - дерево подключей HKLM\SOFTWARE\TELEMED\Usgfw2 (оба вида);
  - таблица по всем подключам: путь | FrameAvg Level | Rejection | ClearView Enabled | ClearView Index | прочие значения со словами
    Avg, Reject, Clear, Pure, Neat, True, Quick, Palette, Gamma, Enhance, Persist, Speckle, Data file, Data indexes;
  - CalibrationEnabled;
  - содержимое ключа(ей) "NeatView DLLs" и "Data file" (пути .srp/.dat): существует ли файл, размер, дата;
  - разрядность exe.
  Без интерпретаций.
