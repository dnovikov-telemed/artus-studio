
#pragma once
#include "stdafx.h"

#ifdef _WIN64
#define MAX_CINE_BUFFER_SIZE_MB 4000
#else
#define MAX_CINE_BUFFER_SIZE_MB 1200
#endif

class CSettingsControls : public CDialogEx
{
	DECLARE_DYNAMIC(CSettingsControls)

public:
	CSettingsControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CSettingsControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_SETTINGS_CONTROLS };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

public:
	afx_msg void OnBnClickedSaveSettingsToFile();
	afx_msg void OnBnClickedLoadSettingsFromFile();
	afx_msg void OnBnClickedSet();
	afx_msg void OnBnClickedProbeNameButton();

	void SetProbeName(CComBSTR bstr);
	void UpdateGui();
	void EnableDisableUserInterfaceControls();

	// 24.12 (TASK_artus_studio_speed2.md, 2.3): image output GDI / Direct3D 11 (ini [display] renderer), the status line under it
	afx_msg void OnRendererChange();
	void SetRenderer(int active, const wchar_t* msg);
	CStatic m_lRend, m_lRendSt; CComboBox m_cbRend;
	CStatic m_lSys;            // 24.12c (TASK_artus_studio_fa_single.md, item 8): CPU, cores, SIMD, threads, GPU, driver
	void UpdateSys();

	int current_cine_size_mb;
	CEdit cine_size_edit;
	CStatic current_cine_size_static;
	CStatic max_allowed_cine_size_static;
};
