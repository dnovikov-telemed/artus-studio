// ScWatchdog.h — сторож главного потока ArtUs Studio (BUGS_artus_studio.md п.1/п.3, 26.11.2026).
// Главный поток раз в 200 мс отмечается (ScWdBeat) и помечает, где он находится (ScWdWhere). Если отметки нет 3 с:
// пишется hang_ГГГГММДД-ЧЧММСС.txt (последняя точка главного потока, заняты ли замки ScInterp/вывода/записи/лога)
// и hang_….dmp (MiniDumpWriteDump: стеки всех потоков, в том числе потоков Usgfw2) в папку sc_interp.log.
// Файлы пишутся без общего замка лога (лог мог зависнуть сам). Когда поток снова отвечает — строка в sc_interp.log.
#pragma once

#include <windows.h>
#include <string>
#include <functional>

void ScWdStart(const std::wstring& dir, std::function<std::wstring()> lockProbe);   // поток-сторож
void ScWdStop();
void ScWdBeat();                    // главный поток: «жив»
void ScWdWhere(const wchar_t* w);   // главный поток: где сейчас (строковый литерал — хранится указатель)

// отметка «где главный поток» на время блока: при выходе — «цикл сообщений»
struct ScWdScope { explicit ScWdScope(const wchar_t* w) { ScWdWhere(w); } ~ScWdScope() { ScWdWhere(L"цикл сообщений (простой)"); } };
