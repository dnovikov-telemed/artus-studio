# Исправление: FrameAvg выставляется в 2 вместо "без усреднения"

Факт (sc_interp.log, 16:38:26): FrameAvg put_Current(1) hr=0 -> get_Current = 2.
Причина (Usgfw2, только чтение): Source\Usgfw2\UsgFrameAvg.cpp
  стр. 235: пары значений raw = user = i для i = min..max (диапазон фильтра 1..8, Usgfw\FrameAvgFilter.cpp:507);
  стр. 239: m_ValuePairs[0].nUserValue = 0  -> шкала пользователя 0,2,3,...,8 ; user 0 = raw 1 = без усреднения
            (Usgfw\FrameAvgFilter.cpp:355 усредняет только при raw > 1);
  стр. 327: put_Current ищет индекс по user-значению; значения 1 в шкале нет, выбрано 2 (raw 2, alpha=(2-1)/8).

Что сделать в C:\rx\rfdc_src\sample\sampleDlg.cpp, ForcePostprocOff():
  1. FrameAvg: put_Current(0) вместо put_Current(1).
  2. Проверка "выключено" для FrameAvg: get_Current == 0.
  3. В строке статуса писать "FrameAvg=0(off)" ; при другом значении — как сейчас красным.
  4. Дополнительно один раз при старте записать в sc_interp.log шкалу get_Values для FrameAvg (все user-значения).
Остальное не менять. Пересобрать Release x64.
По готовности: видимое сообщение "ГОТОВО: FrameAvg исправлен, перезапустите программу" + [console]::beep(1000,400).

## Часть 2 (добавлено 24.11): прямая проверка NeatView в самом скан-конвертере

Дмитрий: NeatView — внутренний процессинг TELEMED (не лицензируемый ClearView); убедиться, что он реально выключен.
Основание:
  - NeatView работает внутри CScanConvBFilter::Transform после ProcessRawData, флаг m_fPerformNeatViewProcessing
    (Usgfw\ScanConvBFilter.cpp стр. 778-1000, 167, 4862);
  - фильтр отдаёт интерфейс ISpeckleReductionCtrl (ScanConvBFilter.h:32, QueryInterface ScanConvBFilter.cpp:498),
    в Usgfw2 он так и называется: m_ctrlNeatView "interface to work with TELEMED library" (UsgClearView.h:75);
  - IUsgClearView::get_Enabled возвращает только флаг контрола m_fEnabled, а не состояние фильтра (UsgClearView.cpp:3163).
  - объявление: SDK usgfw.h:3391-3415 (IID_ISpeckleReductionCtrl; EnableProcessing, IsProcessingEnabled,
    GetCurrentSetting, GetParameterFile).
Что сделать в ForcePostprocOff():
  1. От объекта скан-конвертера, который мы уже получаем через IUsgfwScanConverterPlugin3::GetScanConverterObj,
     сделать QueryInterface(IID_ISpeckleReductionCtrl).
  2. Прочитать IsProcessingEnabled(). Если TRUE — EnableProcessing(FALSE) и прочитать снова.
  3. Только для лога (без изменений): GetCurrentSetting, GetParameterFile.
  4. В строку статуса добавить "NeatView=off/ON (из скан-конвертера)"; ON -> красным + сигнал.
  5. В лог: hr каждого вызова и прочитанные значения.
Делать обе части за одну сборку. По готовности: "ГОТОВО: FrameAvg и NeatView, перезапустите программу" + сигнал.
