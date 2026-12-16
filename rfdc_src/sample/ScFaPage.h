// ScFaPage.h — вкладка «Frame Averaging» правой панели ArtUs Studio (шаг 2, TASK_artus_studio_step2_frame_averaging.md).
// Органы: «FA вкл» (F2), «Карта движения» (F3), ползунки τ / T / окно, наборы A, B, C (загрузить / сохранить), метрики.
// Изменения отправляются главному окну сообщением WM_MESSAGE_SC_FA (wParam: 1 — параметры, 2 — загрузить набор lParam,
// 3 — сохранить в набор lParam, 4 — FA вкл/выкл, 5 — карта движения).
#pragma once

#include "stdafx.h"
#include <string>
#include "FrameAvg.h"

#define WM_MESSAGE_SC_FA (WM_APP + 24)

class CScFaPage : public CWnd
{
public:
	BOOL CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font);
	void SetValues(const FaParams& p, bool motionMap);     // без уведомления
	FaParams GetValues() const { return m_p; }
	void SetPresetText(int idx, const std::wstring& s);    // подпись набора A/B/C
	void SetMetrics(const std::wstring& s);
protected:
	afx_msg void OnHScroll(UINT code, UINT pos, CScrollBar* bar);
	afx_msg void OnCheckFa();
	afx_msg void OnCheckMap();
	afx_msg void OnPreset(UINT id);
	afx_msg void OnSave(UINT id);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	DECLARE_MESSAGE_MAP()
private:
	void UpdateLabels();
	CWnd* m_notify = nullptr;
	FaParams m_p;
	CButton m_chkFa, m_chkMap, m_btnLoad[3], m_btnSave[3];
	CSliderCtrl m_sTau, m_sThr, m_sWin;
	CStatic m_lTau, m_lThr, m_lWin, m_lPreset[3], m_lMetrics, m_lHead;
	CBrush m_bg;
};
