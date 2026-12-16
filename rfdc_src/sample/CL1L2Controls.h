
#pragma once
#include "stdafx.h"

class CL1L2Controls : public CDialogEx
{
	DECLARE_DYNAMIC(CL1L2Controls)

public:
	CL1L2Controls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CL1L2Controls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_L1L2_CONTROLS };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

	afx_msg void OnBnClickedRegsWriteButton();

	CEdit m_edtCtrl1;
	CEdit m_edtCtrl2;

public:
	void UpdateLines();
	int GetLine1();
	int GetLine2();
	void RfDataSourcePointUpdateGui();
	void EnableDisableUserInterfaceControls();

	afx_msg void OnBnClickedL1l2InterleavingRadio();
	afx_msg void OnBnClickedL1l2SimultaneouslyRadio();
};
