
#pragma once
#include "stdafx.h"
#include "CControlSelector.h"

class CRFControls : public CDialogEx, public CControlSelector
{
	DECLARE_DYNAMIC(CRFControls)

public:
	CRFControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CRFControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_RF_CONTROLS };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

	afx_msg void OnPaint();
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual bool ProcessControlCommand(int id, int dx);

	afx_msg void OnBnClickedRadioAfterSum();
	afx_msg void OnBnClickedRadioAfterTfc();
	afx_msg void OnBnClickedRadioAfterApodization();
	afx_msg void OnBnClickedRadioAfterHilbert();
	afx_msg void OnBnClickedRadioChannel();
	afx_msg void OnBnClickedButtonPositionUp();
	afx_msg void OnBnClickedButtonPositionDown();
	afx_msg void OnBnClickedButtonPositionLeft();
	afx_msg void OnBnClickedButtonPositionRight();
	afx_msg void OnBnClickedButtonSizeUp();
	afx_msg void OnBnClickedButtonSizeDown();
	afx_msg void OnBnClickedButtonSizeLeft();
	afx_msg void OnBnClickedButtonSizeRight();
	afx_msg void OnBnClickedLinePrevButton();
	afx_msg void OnBnClickedLineNextButton();

public:
	void RfDataSourcePointUpdateGui();
	void RF_LineUpdateGui();
	void EnableDisableUserInterfaceControls(BOOL is_active_mode_brf);

	afx_msg void OnBnClickedSamplingPeriodAutoRadio();
	afx_msg void OnBnClickedSamplingPeriodManualRadio();

	afx_msg void OnCbnSelchangeSamplingPeriodManualCombo();
	CComboBox m_sampling_period_combo;
	void RF_SamplingRateUpdateGui();
	bool sampling_rate_update_gui_in_progress;
};
