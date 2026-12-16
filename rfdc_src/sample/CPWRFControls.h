
#pragma once
#include "stdafx.h"
#include "CControlSelector.h"

class CPWRFControls : public CDialogEx, public CControlSelector
{
	DECLARE_DYNAMIC(CPWRFControls)

public:
	CPWRFControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CPWRFControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_PWRF_CONTROLS };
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

	afx_msg void OnBnClickedButtonPositionUpPw();
	afx_msg void OnBnClickedButtonPositionDownPw();
	afx_msg void OnBnClickedButtonPositionLeftPw();
	afx_msg void OnBnClickedButtonPositionRightPw();
	afx_msg void OnBnClickedButtonSizeUpPw();
	afx_msg void OnBnClickedButtonSizeDownPw();

public:
	void PW_PRFUpdateGUI();
	void PW_FrequencyUpdateGUI();
	void PW_GainUpdateGUI();
	void PW_SteeringAngleUpdateGUI();
	void PW_SVUpdateGui();

	void EnableDisableUserInterfaceControls(BOOL activePWRF);
	afx_msg void OnBnClickedPrfPrevButtonPw();
	afx_msg void OnBnClickedPrfNextButtonPw();

	afx_msg void OnBnClickedPwfreqPrevButton();
	afx_msg void OnBnClickedPwfreqNextButton();

	afx_msg void OnBnClickedPwsteeranglePrevButton();
	afx_msg void OnBnClickedPwsteerangleNextButton();
	afx_msg void OnBnClickedRadioAfterSumcd();
	afx_msg void OnBnClickedRadioAfterApodizationcd();
	afx_msg void OnBnClickedRadioAfterHilbertcd();
	afx_msg void OnBnClickedRadioAfterTfccd();
};
