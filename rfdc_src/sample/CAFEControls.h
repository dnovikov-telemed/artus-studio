
#pragma once
#include "stdafx.h"

class CAFEControls : public CDialogEx
{
	DECLARE_DYNAMIC(CAFEControls)

public:
	CAFEControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CAFEControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_AFE };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

public:
	void EnableDisableUserInterfaceControls(bool enable);
	void InitializeGUI(void);
	CComboBox m_rin_gain_combo;
	CComboBox m_lpf_bw_combo;
	CComboBox m_hpf_bw_combo;
	CComboBox m_hpf_att_combo;
	CStatic m_lblRinGain;
	CStatic m_lblLPF_BW;
	CStatic m_lblHPF_BW;
	CStatic m_lblHPF_ATT;
	bool m_fGUI_initialized;
	afx_msg void OnCbnSelchangeRinGainCombo();
	afx_msg void OnCbnSelchangeLpfBwCombo();
	afx_msg void OnCbnSelchangeHpfBwCombo();
	afx_msg void OnCbnSelchangeHpfAttCombo();
};
