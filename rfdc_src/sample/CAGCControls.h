
#pragma once
#include "stdafx.h"
#include <vector>

class CAGCControls : public CDialogEx
{
	DECLARE_DYNAMIC(CAGCControls)

public:
	CAGCControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CAGCControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_AGC };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

public:
	void EnableDisableUserInterfaceControls(bool enable);
	void UpdateUserInterfaceControls();

	afx_msg void OnPaint();
	afx_msg void OnBnClickedCopyAgcCurveButton();
	afx_msg void OnBnClickedPasteAgcCurveButton();
	afx_msg void OnBnClickedSaveAgcCurveButton();
	afx_msg void OnBnClickedLoadAgcCurveButton();
	afx_msg void OnEnChangeAgcDepthEdit();
	afx_msg void OnDeltaposAgcDepthSpin(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnEnChangeAgcValueEdit();
	afx_msg void OnDeltaposAgcValueSpin(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnBnClickedAddButton();
	afx_msg void OnBnClickedInsertButton();
	afx_msg void OnBnClickedSortButton();
	afx_msg void OnBnClickedDeleteButton();

	int GetMinPossibleAgcValue();
	int GetMaxPossibleAgcValue();
	int GetMinPossibleAgcDepth();
	int GetMaxPossibleAgcDepth();

	CPoint UnitsToPixels(CPoint& u);
	CPoint PixelsToUnits(CPoint& p);

	double GetPointsDist(CPoint pt1, CPoint pt2);

	CEdit m_agc_depth_edit;
	CEdit m_agc_value_edit;
	bool set_agc_depth_text_in_progress;
	bool set_agc_value_text_in_progress;
	void SetAgcDepthText(CString str);
	void SetAgcValueText(CString str);
	void SetSelectedAgcDepth(int val, bool set_textbox);
	void SetSelectedAgcValue(int val, bool set_textbox);
	int GetSelectedAgcDepth();
	int GetSelectedAgcValue();

	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	bool is_left_button_down;
	afx_msg void OnRButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);

	CListCtrl m_agc_depth_value_list;
	afx_msg void OnLvnItemchangedAgcDepthValueList(NMHDR* pNMHDR, LRESULT* pResult);
	void AddPointToGuiList(int idx, int depth, int value);
	void FillList();
	void SelectListItem(int idx);
	void UpdateSelection();

	CString GetGeneratedFileName();
	void SendToScanner();

private:
	std::vector<CPoint> m_agc_depth_value_arr;		// arry of AGC depths and values
	std::vector<CPoint> m_agc_depth_value_arr_copy;	// array for copy/paste function

	int m_selected_index;	// selected list index

	CRect client_rect;	// painting area
	CRect axes_rect;	// painted AGC axes rectangle
};
