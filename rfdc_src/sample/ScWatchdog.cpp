// ScWatchdog.cpp — см. ScWatchdog.h
#include "stdafx.h"
#include "ScWatchdog.h"
#include "ScInterp.h"      // ScLog
#include <atomic>
#include <thread>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")

static std::atomic<ULONGLONG> g_wdBeat{ 0 };
static std::atomic<const wchar_t*> g_wdWhere{ L"старт" };
static std::atomic<bool> g_wdStop{ false };
static std::wstring g_wdDir;
static std::function<std::wstring()> g_wdProbe;
static std::thread g_wdThread;

void ScWdBeat() { g_wdBeat = GetTickCount64(); }
void ScWdWhere(const wchar_t* w) { g_wdWhere = w; }

static void WdWriteText(const std::wstring& path, const std::wstring& text)
{
	HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE) return;
	int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), NULL, 0, NULL, NULL);
	std::string u(n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &u[0], n, NULL, NULL);
	DWORD w = 0;
	WriteFile(h, "\xEF\xBB\xBF", 3, &w, NULL);
	WriteFile(h, u.data(), (DWORD)u.size(), &w, NULL);
	CloseHandle(h);
}

static void WdProc()
{
	bool reported = false;
	ULONGLONG hangStart = 0;
	while (!g_wdStop.load())
	{
		Sleep(500);
		const ULONGLONG now = GetTickCount64(), beat = g_wdBeat.load();
		if (beat == 0) continue;                        // главный поток ещё не отметился
		if (now - beat > 3000)
		{
			if (!reported)
			{
				reported = true; hangStart = beat;
				SYSTEMTIME t; GetLocalTime(&t);
				wchar_t nm[64]; swprintf_s(nm, L"hang_%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
				std::wstring base = g_wdDir + L"\\" + nm;
				std::wstring txt = L"ArtUs Studio: главный поток не отвечает больше 3 с.\r\n";
				wchar_t b[256];
				swprintf_s(b, L"Время: %02d:%02d:%02d; последняя отметка %.1f с назад\r\n", t.wHour, t.wMinute, t.wSecond, (now - beat) / 1000.0);
				txt += b;
				const wchar_t* w = g_wdWhere.load();
				txt += L"Последняя точка главного потока: "; txt += (w ? w : L"?"); txt += L"\r\n";
				if (g_wdProbe) txt += L"Замки (занят = кто-то держит прямо сейчас):\r\n" + g_wdProbe() + L"\r\n";
				// снимок процесса — стеки всех потоков
				std::wstring dmp = base + L".dmp";
				HANDLE hf = CreateFileW(dmp.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
				BOOL ok = FALSE;
				if (hf != INVALID_HANDLE_VALUE)
				{
					ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hf,
						(MINIDUMP_TYPE)(MiniDumpWithThreadInfo | MiniDumpWithHandleData | MiniDumpWithUnloadedModules), NULL, NULL, NULL);
					CloseHandle(hf);
				}
				swprintf_s(b, L"Снимок процесса: %s — %s\r\n", dmp.c_str(), ok ? L"записан" : L"НЕ записан");
				txt += b;
				WdWriteText(base + L".txt", txt);
			}
		}
		else if (reported)
		{
			reported = false;
			ScLog(L"[WATCHDOG] главный поток снова отвечает (не отвечал %.1f с)", (beat - hangStart) / 1000.0);
		}
	}
}

void ScWdStart(const std::wstring& dir, std::function<std::wstring()> lockProbe)
{
	if (g_wdThread.joinable()) return;
	g_wdDir = dir;
	g_wdProbe = std::move(lockProbe);
	g_wdStop = false;
	g_wdThread = std::thread(WdProc);
}

void ScWdStop()
{
	g_wdStop = true;
	if (g_wdThread.joinable()) g_wdThread.detach();     // не ждать (сторож спит до 0,5 с)
}
