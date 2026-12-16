// hangtest.cpp — проверка диагноза BUGS п.1/п.3: скрытая дочерняя «вкладка» с WS_EX_CONTROLPARENT и фокусом внутри
// уводит GetNextDlgTabItem (диалоговая навигация Windows) в бесконечный цикл. Без WS_EX_CONTROLPARENT — нет.
#include <windows.h>
#include <cstdio>

static HWND g_dlg, g_chk;
static volatile LONG g_done = 0;

static DWORD WINAPI Nav(LPVOID)
{
	HWND h = GetNextDlgTabItem(g_dlg, g_chk, FALSE);   // как при Tab / возврате фокуса диалогу
	(void)h;
	InterlockedExchange(&g_done, 1);
	return 0;
}

static bool Run(DWORD exStylePage, const char* name, bool pageVisible = false, bool chkDisabled = false)
{
	g_done = 0;
	g_dlg = CreateWindowExW(WS_EX_CONTROLPARENT, L"#32770", L"test", WS_OVERLAPPEDWINDOW, 0, 0, 400, 300, NULL, NULL, NULL, NULL);
	// как в ArtUs Studio: диалог -> SysTabControl32 (без WS_EX_CONTROLPARENT) -> вкладка FA (скрыта) -> галка
	HWND btn = CreateWindowExW(0, L"BUTTON", L"Freeze", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 10, 250, 80, 20, g_dlg, (HMENU)9, NULL, NULL);
	(void)btn;
	HWND tab = CreateWindowExW(0, L"SysTabControl32", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 10, 10, 360, 230, g_dlg, (HMENU)1, NULL, NULL);
	HWND page = CreateWindowExW(exStylePage, L"STATIC", L"", WS_CHILD, 10, 30, 300, 180, tab, (HMENU)2, NULL, NULL);   // скрытая «вкладка»
	g_chk = CreateWindowExW(0, L"BUTTON", L"FA", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 10, 10, 80, 20, page, (HMENU)3, NULL, NULL);
	ShowWindow(g_dlg, SW_SHOW);
	if (pageVisible) ShowWindow(page, SW_SHOW);
	if (chkDisabled) EnableWindow(g_chk, FALSE);
	HANDLE th = CreateThread(NULL, 0, Nav, NULL, 0, NULL);
	DWORD w = WaitForSingleObject(th, 2000);
	bool hung = (w == WAIT_TIMEOUT);
	printf("%s: GetNextDlgTabItem %s\n", name, hung ? "НЕ ВЕРНУЛСЯ за 2 с (бесконечный цикл)" : "вернулся сразу");
	if (hung) TerminateThread(th, 0);
	CloseHandle(th);
	DestroyWindow(g_dlg);
	return hung;
}

int main()
{
	SetConsoleOutputCP(65001);
	bool a = Run(WS_EX_CONTROLPARENT, "скрытая вкладка С WS_EX_CONTROLPARENT (как было)");
	a |= Run(WS_EX_CONTROLPARENT, "видимая вкладка С WS_EX_CONTROLPARENT, галка выключена", true, true);
	a |= Run(WS_EX_CONTROLPARENT, "скрытая вкладка С WS_EX_CONTROLPARENT, галка выключена", false, true);
	a |= Run(WS_EX_CONTROLPARENT, "видимая вкладка С WS_EX_CONTROLPARENT", true, false);
	bool b = Run(0, "скрытая вкладка БЕЗ WS_EX_CONTROLPARENT (исправлено)");
	return (a && !b) ? 0 : 1;
}
