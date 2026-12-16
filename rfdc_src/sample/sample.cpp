// sample.cpp : Defines the class behaviors for the application.
//

#include "stdafx.h"
#include "sample.h"
#include "sampleDlg.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif


// CsampleApp

BEGIN_MESSAGE_MAP(CsampleApp, CWinApp)
	ON_COMMAND(ID_HELP, &CWinApp::OnHelp)
END_MESSAGE_MAP()


// CsampleApp construction

CsampleApp::CsampleApp()
{
	// TODO: add construction code here,
	// Place all significant initialization in InitInstance
}


// The one and only CsampleApp object

CsampleApp theApp;
HANDLE hSingleInstanceMutex = NULL;
DWORD dwCreateMutexErr;

// C:\rx: выключатель DPI из sc_interp.ini [view] dpi_aware=1/0 (манифест DPI больше не объявляет)
int g_sc_dpi_requested = -1;		// значение из ini
HRESULT g_sc_dpi_hr = S_FALSE;		// результат SetProcessDpiAwareness (S_FALSE — не вызывали)

// CsampleApp initialization
BOOL CsampleApp::InitInstance()
{
	{
		wchar_t dir[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, dir);
		std::wstring ini = std::wstring(dir) + L"\\sc_interp.ini";
		g_sc_dpi_requested = GetPrivateProfileIntW(L"view", L"dpi_aware", 1, ini.c_str());
		if (g_sc_dpi_requested != 0)
			g_sc_dpi_hr = ScSetProcessSystemDpiAware();	// до создания любых окон
	}
	::SetCursor(LoadStandardCursor(IDC_APPSTARTING));
	HRESULT hr = CoInitialize(NULL);
	if (hr != S_OK)
	{
	}

	hSingleInstanceMutex = ::CreateMutex(NULL, FALSE, L"FE49C45724BB46ffA9AF0C5D110F3CD6");
	dwCreateMutexErr = GetLastError();

	// InitCommonControlsEx() is required on Windows XP if an application
	// manifest specifies use of ComCtl32.dll version 6 or later to enable
	// visual styles.  Otherwise, any window creation will fail.
	INITCOMMONCONTROLSEX InitCtrls;
	InitCtrls.dwSize = sizeof(InitCtrls);
	// Set this to include all the common control classes you want to use
	// in your application.
	InitCtrls.dwICC = ICC_WIN95_CLASSES;
	InitCommonControlsEx(&InitCtrls);

	CWinApp::InitInstance();

	AfxEnableControlContainer();

	// Standard initialization
	// If you are not using these features and wish to reduce the size
	// of your final executable, you should remove from the following
	// the specific initialization routines you do not need
	// Change the registry key under which our settings are stored
	// TODO: You should modify this string to be something appropriate
	// such as the name of your company or organization
	//SetRegistryKey(_T("Local AppWizard-Generated Applications"));

	if ((hSingleInstanceMutex != NULL) && (dwCreateMutexErr != ERROR_ALREADY_EXISTS))
	{
		CsampleDlg dlg;
		m_pMainWnd = &dlg;
		INT_PTR nResponse = dlg.DoModal();
		if (nResponse == IDOK)
		{
			// TODO: Place code here to handle when the dialog is
			//  dismissed with OK
		}
		else if (nResponse == IDCANCEL)
		{
			// TODO: Place code here to handle when the dialog is
			//  dismissed with Cancel
		}
	}
	else
	{
		::SetCursor(LoadStandardCursor(IDC_ARROW));
	}

	if (hSingleInstanceMutex != NULL)
		::ReleaseMutex(hSingleInstanceMutex);

	// terminate process if for some reason are not finished/cancelled HID read operations and the process remains active
	TerminateProcess(GetCurrentProcess(), 0);

	// Since the dialog has been closed, return FALSE so that we exit the
	// application, rather than start the application's message pump.
	return FALSE;
}

int CsampleApp::ExitInstance()
{
	CoUninitialize();
	return CWinApp::ExitInstance();
}
