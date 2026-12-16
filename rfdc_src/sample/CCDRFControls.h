
#pragma once
#include "stdafx.h"
#include "CControlSelector.h"

class CCDRFControls : public CDialogEx, public CControlSelector
{
	DECLARE_DYNAMIC(CCDRFControls)

public:
	CCDRFControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CCDRFControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_CDRF_CONTROLS };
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

	afx_msg void OnBnClickedRadioAfterSumCD();
	afx_msg void OnBnClickedRadioAfterTfcCD();
	afx_msg void OnBnClickedRadioAfterApodizationCD();
	afx_msg void OnBnClickedRadioAfterHilbertCD();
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
	void CDRfDataSourcePointUpdateGui();
	void CD_LineUpdateGui();
	void CD_PacketRevUpdateGui();

	void CD_PRFUpdateGUI();
	void CD_PacketSizeUpdateGUI();
	void CD_LinesDensityUpdateGUI();
	void CD_FrequencyUpdateGUI();
	void CD_GainUpdateGUI();
	void CD_SteeringAngleUpdateGUI();

	void EnableDisableUserInterfaceControls(BOOL activeCDRF);
	afx_msg void OnBnClickedPrfPrevButton();
	afx_msg void OnBnClickedPrfNextButton();
	afx_msg void OnBnClickedPsPrevButton();
	afx_msg void OnBnClickedPsNextButton();
	afx_msg void OnBnClickedLdPrevButton();
	afx_msg void OnBnClickedLdNextButton();
	afx_msg void OnBnClickedCdfreqPrevButton();
	afx_msg void OnBnClickedCdfreqNextButton();
	afx_msg void OnBnClickedPsRevPrevButton();
	afx_msg void OnBnClickedPsRevNextButton();
	afx_msg void OnBnClickedCdsteeranglePrevButton();
	afx_msg void OnBnClickedCdsteerangleNextButton();
};
