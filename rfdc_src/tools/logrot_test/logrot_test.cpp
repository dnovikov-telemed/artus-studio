// logrot_test.cpp - 16.12 (rfwin_ui3, item 2): ScLogInit keeps the previous log in logs\ (temporary folder under C:\rx\results\tmp_20261216)
#include "stdafx.h"
#include <initguid.h>
#include <cstdio>
#include <io.h>
#include <fcntl.h>
#include "ScInterp.h"

static void Put(const std::wstring& p, const char* text, int y, int mo, int d, int h, int mi)
{
	FILE* f = nullptr; _wfopen_s(&f, p.c_str(), L"wb"); fwrite(text, 1, strlen(text), f); fclose(f);
	SYSTEMTIME st{ (WORD)y, (WORD)mo, 0, (WORD)d, (WORD)h, (WORD)mi, 0, 0 }; FILETIME lt, ft; SystemTimeToFileTime(&st, &lt); LocalFileTimeToFileTime(&lt, &ft);
	HANDLE hf = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, 0, NULL, OPEN_EXISTING, 0, NULL); SetFileTime(hf, NULL, NULL, &ft); CloseHandle(hf);
}
static bool Has(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static long long Size(const std::wstring& p) { WIN32_FILE_ATTRIBUTE_DATA a{}; return GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a) ? a.nFileSizeLow : -1; }

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	const std::wstring dir = argc > 1 ? argv[1] : L".";
	CreateDirectoryW(dir.c_str(), NULL);
	const std::wstring log = dir + L"\\sc_interp.log", lg = dir + L"\\logs\\";
	int fails = 0;
	auto check = [&](const wchar_t* name, bool ok) { wprintf(L"%-70s %s\n   %s\n", name, ok ? L"OK" : L"FAILED", ScLogRotateNote().c_str()); if (!ok) fails++; };
	Put(log, "\xEF\xBB\xBF" "19:08:04.326 [19592] start\r\nline 2\r\n", 2026, 12, 16, 19, 13);
	ScLogInit(log);
	check(L"1) first line 19:08:04, last write 16.12 19:13 -> sc_interp_20261216_190804.log", Has(lg + L"sc_interp_20261216_190804.log") && Size(lg + L"sc_interp_20261216_190804.log") > 30 && Size(log) == 3);
	Put(log, "\xEF\xBB\xBF" "23:50:00.000 [1] start\r\n", 2026, 12, 17, 0, 20);
	ScLogInit(log);
	check(L"2) over midnight: 23:50:00, last write 17.12 00:20 -> 20261216_235000", Has(lg + L"sc_interp_20261216_235000.log"));
	Put(log, "no time stamp here\r\n", 2026, 12, 18, 7, 5);
	ScLogInit(log);
	check(L"3) no time in the first line -> last write time 20261218_070500", Has(lg + L"sc_interp_20261218_070500.log"));
	Put(log, "\xEF\xBB\xBF" "19:08:04.326 [2] same start again\r\n", 2026, 12, 16, 19, 30);
	ScLogInit(log);
	check(L"4) same name exists -> sc_interp_20261216_190804_2.log, first file kept", Has(lg + L"sc_interp_20261216_190804_2.log") && Size(lg + L"sc_interp_20261216_190804.log") > 30);
	ScLogInit(log);
	check(L"5) previous log empty (BOM only) -> nothing moved", ScLogRotateNote().find(L"empty") != std::wstring::npos);
	ScLog(L"line written after init");
	check(L"6) new log gets lines", Size(log) > 20);
	wprintf(L"RESULT: %s (failures %d)\n", fails ? L"FAILED" : L"ALL OK", fails);
	return fails ? 1 : 0;
}
