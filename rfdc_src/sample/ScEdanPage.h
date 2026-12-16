// ScEdanPage.h — вкладка «Edan» правой панели ArtUs Studio (Edan-цепочка, задание C:\rx\TASK_artus_studio_edan_chain.md, 11.12.2026).
// Органы: «Edan-цепочка вкл» (F2), Gain, DR, tgc_count вертикальных ползунков TGC (±tgc_range_db, шаг 0,5 дБ), «TGC = 0»,
// «Растр Edan», режим TGC (pou / bump), «Калибровка (CIRS)», текущие константы ini [edan], строка состояния.
// Диапазоны и шаги — из EdanConsts (ini [edan], п.7 задания); при F9 вкладка перестраивается (SetConsts).
// Изменения уходят главному окну сообщением WM_MESSAGE_SC_EDAN (wParam: 1 — параметры, 2 — вкл/выкл (lParam), 3 — TGC = 0, 4 — калибровка,
// 5 — LCC (lParam: 0 — sliders, 1 — LCC on/off checkbox, 2 — iq_bias_fix, 3 — knee mode)). 15.12: group "Speckle contrast (LCC)", ranges from ini [lcc].
// 15.12b: Detail DR slider instead of k (k = DR / Detail DR shown small); knee mode list; 6 — frame averaging list (lParam = EDAN_FA_*);
// 7 — "Edan tint" checkbox (lParam 0/1).
#pragma once

#include "stdafx.h"
#include <string>
#include "EdanChain.h"

#define WM_MESSAGE_SC_EDAN       (WM_APP + 25)
#define WM_MESSAGE_SC_EDAN_CALIB (WM_APP + 26)
#define WM_MESSAGE_SC_TEST_DENSITY (WM_APP + 41)  // 15.12d A3 test (tools\ini_ui_test): wParam = LINE_DENSITY_* -> Detail DR of that density   // из потока расчёта калибровки: wParam 1 — готово, 0 — ошибка

class CScEdanPage : public CWnd
{
public:
	BOOL CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font);
	void SetConsts(const EdanConsts& c);            // диапазоны, число ползунков, текст констант (без уведомления)
	void SetValues(const EdanParams& p, bool on);   // без уведомления
	EdanParams GetValues() const { return m_p; }
	void SetStatus(const std::wstring& s);
	void SetCalibButton(const wchar_t* text, bool enabled);
	void SetFaMode(int mode);                       // 15.12b, without notification
	int GetFaMode() const { return m_faMode; }
	void SetFaOrder(int order);                     // 15.12c, without notification (EDAN_FA_BEFORE_LCC / AFTER_GRAY)
	int GetFaOrder() const { return m_faOrder; }
	void SetTint(bool on);                          // 15.12b, without notification
	bool GetTint() const { return m_tint; }
	static const double kTgcStep;                    // шаг ползунка TGC, дБ
protected:
	afx_msg void OnHScroll(UINT code, UINT pos, CScrollBar* bar);
	afx_msg void OnVScroll(UINT code, UINT pos, CScrollBar* bar);
	afx_msg void OnCheckOn();
	afx_msg void OnCheckRaster();
	afx_msg void OnModeChange();
	afx_msg void OnTgcZero();
	afx_msg void OnCalib();
	afx_msg void OnCheckLcc();
	afx_msg void OnCheckBias();
	afx_msg void OnKneeMode();
	afx_msg void OnFaMode();
	afx_msg void OnFaOrder();
	afx_msg void OnCheckTint();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	DECLARE_MESSAGE_MAP()
private:
	void UpdateLabels();
	void ReadControls();
	void LayoutTgc();
	void Notify(WPARAM w, LPARAM l);
	int GainPos(double v) const; double GainVal(int pos) const;
	int DrPos(double v) const; double DrVal(int pos) const;
	int TgcPos(double v) const; double TgcVal(int pos) const;
	int DetPos(double v) const; double DetVal(int pos) const;    // Detail DR
	int KneePos(double v) const; double KneeVal(int pos) const;   // last position = off
	int WinPos(double v) const; double WinVal(int pos) const;
	void SetLccConsts(const LccConsts& c);
	CWnd* m_notify = nullptr;
	EdanParams m_p;
	bool m_on = false;
	CButton m_chkOn, m_chkRaster, m_btnZero, m_btnCalib;
	CComboBox m_cbMode;
	CSliderCtrl m_sGain, m_sDr, m_sTgc[EDAN_TGC_MAX];
	CButton m_chkLcc, m_chkBias;
	CSliderCtrl m_sDet, m_sKnee, m_sWin;
	CStatic m_lLcc, m_lDet, m_lDetV, m_lKnee, m_lKneeV, m_lWin, m_lWinV;
	CComboBox m_cbKnee, m_cbFa, m_cbFaOrd;
	CButton m_chkTint;
	CStatic m_lKneeMode, m_lFa;
	int m_faMode = 0, m_faOrder = 0;
	bool m_tint = false;
	CStatic m_lHead, m_lGain, m_lDr, m_lGainV, m_lDrV, m_lTgc, m_lTgcV[EDAN_TGC_MAX], m_lMode, m_lConsts, m_lStatus;
	CFont m_big;
	CFont* m_font = nullptr;
	CBrush m_bg;
	int m_M = 0, m_W = 0, m_tgcY = 0, m_tgcH = 0, m_S30 = 30, m_S26 = 26, m_S48 = 48;
};
