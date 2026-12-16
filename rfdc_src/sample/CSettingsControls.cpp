
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CSettingsControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CSettingsControls, CDialogEx)

CSettingsControls::CSettingsControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_SETTINGS_CONTROLS, pParent)
	, current_cine_size_mb(0)
{
}

CSettingsControls::~CSettingsControls()
{
}

BOOL CSettingsControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	return TRUE;
}

void CSettingsControls::OnClose()
{
	__super::OnClose();
}

void CSettingsControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_CINE_SIZE_EDIT, cine_size_edit);
	DDX_Control(pDX, IDC_CURRENT_CINE_SIZE_STATIC, current_cine_size_static);
	DDX_Control(pDX, IDC_MAX_ALLOWED_CINE_SIZE_STATIC, max_allowed_cine_size_static);
}

BEGIN_MESSAGE_MAP(CSettingsControls, CDialogEx)
	ON_BN_CLICKED(IDC_SAVE_SETTINGS_TO_FILE, &CSettingsControls::OnBnClickedSaveSettingsToFile)
	ON_BN_CLICKED(IDC_LOAD_SETTINGS_FROM_FILE, &CSettingsControls::OnBnClickedLoadSettingsFromFile)
	ON_BN_CLICKED(IDOK, &CSettingsControls::OnBnClickedSet)
	ON_BN_CLICKED(IDC_PROBE_NAME_BUTTON, &CSettingsControls::OnBnClickedProbeNameButton)
END_MESSAGE_MAP()

void CSettingsControls::UpdateGui()
{
	CString str = L"";

	str.Format(L"%d", glob->cine_size_mb);
	cine_size_edit.SetWindowText(str);

	current_cine_size_mb = glob->GetCurrentCineSizeMB();
	str.Format(L"%d", current_cine_size_mb);
	current_cine_size_static.SetWindowText(str);

	str.Format(L"%d", MAX_CINE_BUFFER_SIZE_MB);
	max_allowed_cine_size_static.SetWindowText(str);
}

void CSettingsControls::OnBnClickedSet()
{
	CString str;
	cine_size_edit.GetWindowText(str);

	int tmp_cine_size;
	tmp_cine_size = _wtoi(str);
	if (tmp_cine_size > MAX_CINE_BUFFER_SIZE_MB)	// memory limit for 32-bit process is 2GB; some memory is required for GUI itself; the rest can be used for cine;
		tmp_cine_size = MAX_CINE_BUFFER_SIZE_MB;

	MEMORYSTATUSEX statex;
	statex.dwLength = sizeof(statex);
	GlobalMemoryStatusEx(&statex);
	// limit cine size if with newly allocated cine will be left less than nnn MB free physical memory
	if ((statex.ullAvailPhys / (1024 * 1024) + current_cine_size_mb - tmp_cine_size) < 300)
		tmp_cine_size = (int)(statex.ullAvailPhys / (1024 * 1024)) + current_cine_size_mb - 300;
	if (tmp_cine_size < 0)
		tmp_cine_size = 1;

	glob->SetCineSizeMB(tmp_cine_size);
}

// save current ultrasound scanning parameters to file
void CSettingsControls::OnBnClickedSaveSettingsToFile()
{
	if (glob == NULL)
		return;
	CFileDialog dlg(FALSE, L"ini", NULL, OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, L"Settings Files (*.ini)|*.ini|");
	if (dlg.DoModal() == IDOK)
	{
		CString fn;
		fn = dlg.GetPathName();
		glob->SaveUsgValues(fn);
	}
}

// load ultrasound scanning parameters from file and apply
void CSettingsControls::OnBnClickedLoadSettingsFromFile()
{
	if (glob == NULL)
		return;
	CFileDialog dlg(TRUE, L"ini", NULL, OFN_FILEMUSTEXIST, L"Settings Files (*.ini)|*.ini|");
	if (dlg.DoModal() == IDOK)
	{
		CString fn;
		fn = dlg.GetPathName();
		glob->LoadUsgValues(fn, true);
	}
}

void CSettingsControls::SetProbeName(CComBSTR bstr)
{
	SetDlgItemText(IDC_PROBE_NAME_BUTTON, bstr);
}

void CSettingsControls::OnBnClickedProbeNameButton()
{
	if (glob == NULL)
		return;

	CMenu menu;
	menu.CreatePopupMenu();
	CStringArray arr;
	glob->GetProbeNamesArr(arr);

	for (int i1 = 0; i1 < arr.GetSize(); i1++)
	{
		CString str = arr.GetAt(i1);
		menu.AppendMenu(MF_STRING, i1 + 1, str);
	}

	POINT pos;
	::GetCursorPos(&pos);
	int cmd_id;
	cmd_id = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_RETURNCMD, pos.x, pos.y, this);
	if (cmd_id <= 0)
		return;

	glob->m_probe_idx = cmd_id - 1;

	glob->SaveUsgValues(glob->GetSettingsFn());
	glob->ReleaseUsgControls(false);
	glob->StopReading();
	glob->CreateUsgControls();
	glob->InitializeHid();
	glob->LoadUsgValues(glob->GetSettingsFn(), false);
	glob->InitializeUserInterfaceControls();
	glob->EnableDisableUserInterfaceControls();
	glob->Invalidate();
	glob->UpdateBitmap();
}

void CSettingsControls::EnableDisableUserInterfaceControls()
{
}
