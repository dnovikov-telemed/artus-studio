
#pragma once
#include "stdafx.h"

class CChannelMappingControls : public CDialogEx
{
	DECLARE_DYNAMIC(CChannelMappingControls)

public:
	CChannelMappingControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CChannelMappingControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_CHANNEL_MAPPING };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

private:
	CFont font;
	CButton** m_ppButtons;
	LONG m_nButtonsCount;
	bool m_fGUI_initialized;

public:
	void EnableDisableUserInterfaceControls(bool enable);
	void InitializeGUI(void);

	afx_msg void OnBnClickedChannelCheck();
	afx_msg void OnBnClickedAllButton();
	afx_msg void OnBnClickedNoneButton();
	afx_msg void OnBnClickedApplyButton();
};
