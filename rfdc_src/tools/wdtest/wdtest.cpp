#include "stdafx.h"
#include <initguid.h>
#include "ScWatchdog.h"
#include "ScInterp.h"
#include <cstdio>
int wmain()
{
	wchar_t dir[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, dir);
	ScLogInit(std::wstring(dir) + L"\\wdtest.log");
	ScWdStart(dir, []() { return std::wstring(L"  тест: замок ЗАНЯТ (имитация)\r\n"); });
	for (int i = 0; i < 10; i++) { ScWdBeat(); Sleep(200); }
	ScWdWhere(L"имитация зависания: Sleep(5000) в главном потоке");
	Sleep(5000);
	ScWdBeat(); Sleep(1200);
	ScWdStop();
	return 0;
}