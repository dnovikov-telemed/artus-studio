
#pragma once
#include "stdafx.h"

class CApertureControls : public CDialogEx
{
	DECLARE_DYNAMIC(CApertureControls)

public:
	CApertureControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CApertureControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_APERTURE };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

public:
	void InitializeGUI(void);
	void EnableDisableUserInterfaceControls(bool enable);
	afx_msg void OnBnClickedSaveFileButton();
	afx_msg void OnBnClickedUploadFileArbitraryBeams();
	afx_msg void OnBnClickedUploadFileButton();
	afx_msg void OnCbnSelchangeDelaysUsagemodeCombo();
	CComboBox m_comboUsageModes;
	bool m_fGUI_initialized;
};
