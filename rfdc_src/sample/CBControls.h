
#pragma once
#include "stdafx.h"
#include "CControlSelector.h"

class CBControls : public CDialogEx, public CControlSelector
{
	DECLARE_DYNAMIC(CBControls)

public:
	CBControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CBControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_B_CONTROLS };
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

	afx_msg void OnBnClickedDepthPrevButton();
	afx_msg void OnBnClickedDepthNextButton();
	afx_msg void OnBnClickedBFrequencyPrevButton();
	afx_msg void OnBnClickedBFrequencyNextButton();
	afx_msg void OnBnClickedBLinesDensityPrevButton();
	afx_msg void OnBnClickedBLinesDensityNextButton();
	afx_msg void OnBnClickedBFocusPrevButton();
	afx_msg void OnBnClickedBFocusNextButton();
	afx_msg void OnBnClickedSteeringAnglePrevButton();
	afx_msg void OnBnClickedSteeringAngleNextButton();
	afx_msg void OnBnClickedWideviewAnglePrevButton();
	afx_msg void OnBnClickedWideviewAngleNextButton();
	afx_msg void OnBnClickedCompoundAnglePrevButton();
	afx_msg void OnBnClickedCompoundAngleNextButton();
	afx_msg void OnBnClickedCompoundFramesPrevButton();
	afx_msg void OnBnClickedCompoundFramesNextButton();
	afx_msg void OnBnClickedCompoundSubframePrevButton();
	afx_msg void OnBnClickedCompoundSubframeNextButton();
	afx_msg void OnBnClickedRadioBStandard();
	afx_msg void OnBnClickedRadioBWideview();
	afx_msg void OnBnClickedRadioBCompound();
	afx_msg void OnBnClickedChangeScanDirectionCheck();
	afx_msg void OnBnClickedBViewAreaPrevButton();
	afx_msg void OnBnClickedBViewAreaNextButton();
	afx_msg void OnBnClickedBDynamicRangePrevButton();
	afx_msg void OnBnClickedBDynamicRangeNextButton();

	CButton m_change_scan_direction_ctrl;

	int TgcGetStaticId(int idx);
	int TgcGetSliderId(int idx);

public:
	void B_ChangeScanDirectionUpdateGui();
	void DepthUpdateGUI();
	void B_FrequencyUpdateGUI();
	void B_LinesDensityUpdateGUI();
	void B_FocusUpdateGUI();
	void B_SteeringAngleUpdateGUI();
	void WideViewAngleUpdateGUI();
	void CompoundAngleUpdateGUI();
	void CompoundFramesUpdateGUI();
	void CompoundSubframeUpdateGUI();
	void ScanTypeUpdateGUI();
	void B_iContrastUpdateGUI();
	void B_GainUpdateGUI();
	void TgcUpdateGUI();
	void TgcUpdateGUI(int idx);
	void B_PowerUpdateGUI();
	void B_ViewAreaUpdateGUI();
	void B_DynamicRangeUpdateGUI();
	void EnableDisableUserInterfaceControls();
};
