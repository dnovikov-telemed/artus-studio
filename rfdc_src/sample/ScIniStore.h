// ScIniStore.h - deferred writing of sc_interp.ini (15.12d, C:\rx\TASK_artus_studio_ini_fa_rate_ui.md, A1).
// Before: every step of a slider on the Edan tab called ScEdanSaveIni -> about 60 WritePrivateProfileString calls, each of them
// re-reads and rewrites the whole sc_interp.ini on the main thread (hang reports hang_20261215-*.txt: 3.5 - 6.5 s).
// Now the main thread only records "key -> value" in memory (Put / PutDefault, microseconds); a worker thread writes:
//   - only keys whose value differs from the file (the worker reads the key first; equal value -> nothing written);
//   - PutDefault (constants such as [edan] gain_min): written only if the key is missing in the file;
//   - when: FlushSoon() (slider released: TB_ENDTRACK / TB_THUMBPOSITION; Freeze), or 1 s after the last Put;
//     FlushSync() waits for the worker (program exit, F9 before re-reading the ini).
// Each flush writes one line to sc_interp.log: "[INI] written: <keys>".
#pragma once
#include <windows.h>
#include <string>

namespace ScIni
{
	void Start(const std::wstring& file);                  // worker thread; file = full path of sc_interp.ini
	void Stop();                                           // FlushSync + end of the worker (program exit)
	void Put(const wchar_t* sec, const wchar_t* key, const wchar_t* val);   // val == nullptr: delete the key (if present)
	void PutD(const wchar_t* sec, const wchar_t* key, double v, const wchar_t* fmt = L"%.10g");
	void PutDefault(const wchar_t* sec, const wchar_t* key, const wchar_t* val);   // only if the key is missing in the file
	void PutDefaultD(const wchar_t* sec, const wchar_t* key, double v);
	void FlushSoon();                                      // write now in the worker (the caller does not wait)
	bool FlushSync(DWORD timeoutMs = 5000);                // write now and wait (true - done)
	bool Pending();                                        // values not written yet
	struct Stats
	{
		long long puts = 0;          // Put / PutDefault calls
		long long queued = 0;        // of them: new value for the queue (differs from the last known value)
		long long flushes = 0;       // worker passes with at least one queued key
		long long keysWritten = 0;   // WritePrivateProfileString calls (= changed keys)
		long long keysSame = 0;      // queued keys found equal in the file (not written)
		double lastFlushMs = 0, maxFlushMs = 0;
	};
	Stats GetStats();
}
