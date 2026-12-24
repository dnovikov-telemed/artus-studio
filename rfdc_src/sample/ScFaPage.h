// ScFaPage.h - tab "Frame Averaging" of the right panel of ArtUs Studio.
// 25.11 (TASK_artus_studio_step2_frame_averaging.md): frame averaging of the native picture (ini [fa], Shift+F2).
// 24.12c (TASK_artus_studio_fa_single.md): ONE place for frame averaging - the tab acts on the picture on the screen:
//   ACI chain on (F2)  -> "Acts on: ACI picture": ini [aci_fa] - Mode list Off / Traditional 1..3 / Adaptive (= the list of the ACI tab,
//                         Shift+F12), sliders Strength (tau_adaptive_s 0.05..1.5 s), Motion threshold (thr_adaptive_db 0.5..15 dB),
//                         Window (win_adaptive_mm 0.5..3 mm) - active for Adaptive only; Traditional - tau shown, sliders disabled;
//                         Motion map (F3) - Adaptive only.
//   ACI chain off      -> "Acts on: native picture": ini [fa] as before (FA on (Shift+F2), motion map (F3), tau / T / window,
//                         sets A, B, C).
//   The controls of the other picture are hidden. Status line (main window, ~2 times a second): mode, weight of the new frame,
//   moving samples, frame interval.
// Changes go to the main window by WM_MESSAGE_SC_FA (wParam: 1 - [fa] sliders, 2 - load set lParam, 3 - save to set lParam,
// 4 - [fa] FA on/off, 5 - motion map, 10 - [aci_fa] mode (lParam ACI_FA_*), 11 - [aci_fa] sliders (lParam 1 - released)).
#pragma once

#include "stdafx.h"
#include <string>
#include "FrameAvg.h"
#include "AciChain.h"

#define WM_MESSAGE_SC_FA (WM_APP + 24)

class CScFaPage : public CWnd
{
public:
	BOOL CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font);
	void SetValues(const FaParams& p, bool motionMap);     // [fa], without notification
	FaParams GetValues() const { return m_p; }
	void SetAci(bool aciOn, const AciFaParams& a);         // 24.12c: which picture the tab acts on + [aci_fa] values (no notification)
	AciFaParams GetAciValues() const { return m_a; }
	bool ShowsAci() const { return m_aciOn; }
	void SetPresetText(int idx, const std::wstring& s);    // label of set A/B/C
	void SetMetrics(const std::wstring& s);                // native: metrics; ACI: status line
protected:
	afx_msg void OnHScroll(UINT code, UINT pos, CScrollBar* bar);
	afx_msg void OnCheckFa();
	afx_msg void OnCheckMap();
	afx_msg void OnPreset(UINT id);
	afx_msg void OnSave(UINT id);
	afx_msg void OnAciMode();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	DECLARE_MESSAGE_MAP()
private:
	void UpdateLabels();
	void UpdateAciLabels();
	void ShowGroups();
	CWnd* m_notify = nullptr;
	FaParams m_p;
	AciFaParams m_a;
	bool m_aciOn = false, m_map = false, m_built = false;
	CRect m_rcMapNat, m_rcMapAci;     // Motion map (F3): next to the native checkbox / right of the ACI mode list
	CButton m_chkFa, m_chkMap, m_btnLoad[3], m_btnSave[3];
	CSliderCtrl m_sTau, m_sThr, m_sWin;
	CStatic m_lTau, m_lThr, m_lWin, m_lPreset[3], m_lMetrics, m_lHead, m_lActs;
	// 24.12c ACI group
	CStatic m_lAciMode, m_lAciTau, m_lStr, m_lMthr, m_lAwin, m_lAciNote;
	CComboBox m_cbAciMode;
	CSliderCtrl m_sStr, m_sMthr, m_sAwin;
	CFont m_big;
	CBrush m_bg;
};
