// ScAciPage.h — вкладка «ACI» правой панели ArtUs Studio (ACI-цепочка, задание ACI chain task of 11.12, 11.12.2026).
// Органы: «ACI-цепочка вкл» (F2), Gain, DR, tgc_count вертикальных ползунков TGC (±tgc_range_db, шаг 0,5 дБ), «TGC = 0»,
// «Растр reference», режим TGC (pou / bump), «Калибровка (CIRS)», текущие константы ini [aci], строка состояния.
// Диапазоны и шаги — из AciConsts (ini [aci], п.7 задания); при F9 вкладка перестраивается (SetConsts).
// Изменения уходят главному окну сообщением WM_MESSAGE_SC_ACI (wParam: 1 — параметры, 2 — вкл/выкл (lParam), 3 — TGC = 0, 4 — калибровка,
// 5 — LCC (lParam: 0 — sliders, 1 — LCC on/off checkbox, 2 — iq_bias_fix, 3 — knee mode)). 15.12: group "Speckle contrast (LCC)", ranges from ini [lcc].
// 15.12b: Detail DR slider instead of k (k = DR / Detail DR shown small); knee mode list; 6 — frame averaging list (lParam = ACI_FA_*);
// 7 — "Cool tint" checkbox (lParam 0/1). 18.12: 10 — "Compound" checkbox (lParam 0/1), 11 — geometry list (lParam = ACI_COMP_*).
// 22.12b: 12 - compound rule list (lParam = ACI_RULE_*), 13 - motion target list (lParam = ACI_GT_*).
// 22.12d: the codes 10..13 (and 14..19) now come from the Compound tab (ScCompPage.h); the ACI tab has no compound controls.
// 22.12e (TASK_artus_studio_pc_hilbert.md): 20 - I/Q source list (lParam 0 - Hilbert on PC (point 3), 1 - device I+Q (point 4)).
// 24.12 (TASK_artus_studio_speed2.md): 21 - "Axial average" list (lParam 1 = off, 2, 3; ini [aci] axial_avg).
// 25.12 (TASK_artus_studio_noise.md): 22 - "Noise reduction" slider (lParam = 0..100 %, + 0x10000 when the slider is released).
#pragma once

#include "stdafx.h"
#include <string>
#include "AciChain.h"
#include "AciCompound.h"

#define WM_MESSAGE_SC_ACI       (WM_APP + 25)
#define WM_MESSAGE_SC_ACI_CALIB (WM_APP + 26)
#define WM_MESSAGE_SC_TEST_DENSITY (WM_APP + 41)  // 15.12d A3 test (tools\ini_ui_test): wParam = LINE_DENSITY_* -> Detail DR of that density   // из потока расчёта калибровки: wParam 1 — готово, 0 — ошибка

class CScAciPage : public CWnd
{
public:
	BOOL CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font);
	void SetConsts(const AciConsts& c);            // диапазоны, число ползунков, текст констант (без уведомления)
	void SetValues(const AciParams& p, bool on);   // без уведомления
	AciParams GetValues() const { return m_p; }
	void SetStatus(const std::wstring& s);
	void SetCalibButton(const wchar_t* text, bool enabled);
	void SetFaMode(int mode);                       // 15.12b, without notification
	int GetFaMode() const { return m_faMode; }
	void SetFaOrder(int order);                     // 15.12c, without notification (ACI_FA_BEFORE_LCC / AFTER_GRAY)
	int GetFaOrder() const { return m_faOrder; }
	void SetTint(bool on);                          // 15.12b, without notification
	bool GetTint() const { return m_tint; }
	void SetIqSource(bool device);                  // 22.12e, without notification: false - Hilbert on PC (point 3), true - device I+Q (point 4)
	void SetAxialAvg(int f);                        // 24.12 speed2, without notification: 1 (off) .. 3
	// 25.12 (TASK_artus_studio_noise.md): line under the Noise reduction slider (N(z) file or "no noise profile ... - not applied")
	void SetNrNote(const std::wstring& s, bool warn);
	static const double kTgcStep;                   // шаг ползунка TGC, дБ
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
	afx_msg void OnIqSource();                      // 22.12e
	afx_msg void OnAxialAvg();                      // 24.12 speed2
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
	AciParams m_p;
	bool m_on = false;
	CButton m_chkOn, m_chkRaster, m_btnZero, m_btnCalib;
	CComboBox m_cbMode;
	CSliderCtrl m_sGain, m_sDr, m_sTgc[ACI_TGC_MAX];
	CButton m_chkLcc, m_chkBias;
	CSliderCtrl m_sDet, m_sKnee, m_sWin;
	CStatic m_lLcc, m_lDet, m_lDetV, m_lKnee, m_lKneeV, m_lWin, m_lWinV;
	CComboBox m_cbKnee, m_cbFa, m_cbFaOrd;
	CButton m_chkTint;
	CStatic m_lIqSrc; CComboBox m_cbIqSrc; bool m_iqDevice = false;   // 22.12e I/Q source
	CStatic m_lAxAvg; CComboBox m_cbAxAvg; int m_axAvg = 1;           // 24.12 speed2: axial average
	// 25.12 (TASK_artus_studio_noise.md): Noise reduction slider 0..100 % (Notify 22, lParam = % | 0x10000 when released), its note line
	CStatic m_lNr, m_lNrV, m_lNrNote; CSliderCtrl m_sNr;
	bool m_nrWarn = false;
	CStatic m_lLccWarn; bool m_lccWarn = false;     // 25.12 item 3: "LCC has no effect: Detail DR must be above DR (72)", amber
	// 22.12d: the compound controls (18.12 / 22.12b) moved to the Compound tab (ScCompPage.h)
	CStatic m_lKneeMode, m_lFa;
	int m_faMode = 0, m_faOrder = 0;
	bool m_tint = false;
	CStatic m_lHead, m_lGain, m_lDr, m_lGainV, m_lDrV, m_lTgc, m_lTgcV[ACI_TGC_MAX], m_lMode, m_lConsts, m_lStatus;
	CFont m_big;
	CFont* m_font = nullptr;
	CBrush m_bg;
	int m_M = 0, m_W = 0, m_tgcY = 0, m_tgcH = 0, m_S30 = 30, m_S26 = 26, m_S48 = 48;
};
