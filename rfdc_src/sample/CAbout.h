
#pragma once
#include "stdafx.h"

class CAbout : public CDialogEx
{
	DECLARE_DYNAMIC(CAbout)

public:
	CAbout(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CAbout();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_ABOUT };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

public:
	void EnableDisableUserInterfaceControls();
};
