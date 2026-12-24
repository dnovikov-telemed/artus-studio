// ScCompPage.h - tab "Compound" of ArtUs Studio (22.12.2026, C:\rx\tasks\running\TASK_artus_studio_compound_panel.md, section 3).
// The compound controls moved here from the ACI tab: Compound checkbox, Geometry (Shift+F3), Rule (Ctrl+F3), Motion target;
// presets Steady (24.12, in place of Sharp) / Smooth / Tracking / SDK pyramid / SDK original / User 1 / User 2 (+ Save), Motion compensation, Show motion,
// sliders Motion / Sensitivity / Release / Smoothing / Edges / Reflectors / Detail (number next to each, double click = default),
// Hold to compare (0 deg subframe only while the button is held down), status line.
// The page only shows values and reports changes; the main window decides (ini, display, header.json, title message + beep).
// Changes go to the main window as WM_MESSAGE_SC_ACI (ScAciPage.h; the codes 10..13 are the ones the ACI tab used before):
//   10 - Compound checkbox (lParam 0/1)          11 - Geometry list (lParam ACI_COMP_*)
//   12 - Rule list (lParam ACI_RULE_*)            13 - Motion target list (lParam ACI_GT_*)
//   14 - preset button (lParam CScCompPage::PRESET_*)
//   15 - Save next to User 1 / User 2 (lParam 1 / 2)
//   16 - Motion compensation checkbox (lParam 0/1)
//   17 - slider: lParam = index (SL_*) | position << 8 | flag << 24; flag 0 - moving (no message), 1 - released (TB_ENDTRACK:
//        one message + beep), 2 - double click (default value)
//   18 - Show motion checkbox (lParam 0/1)
//   19 - Hold to compare (lParam 1 - pressed, 0 - released)
// No SDK dependency: the static helpers (presets, slider <-> value) are used by sampleDlg.cpp and tools\compound_page_layout.
#pragma once

#include "stdafx.h"
#include <string>
#include "AciCompound.h"

class CScCompPage : public CWnd
{
public:
	enum { SL_MOTION = 0, SL_SENS, SL_RELEASE, SL_SMOOTH, SL_EDGES, SL_REFL, SL_DETAIL, SL_COUNT };
	// 24.12 (TASK_artus_studio_tracking_latency.md, 2.1): Steady in place of Sharp (first button); the ini name "sharp" is read as steady
	enum { PRESET_STEADY = 0, PRESET_SMOOTH, PRESET_TRACKING, PRESET_SDK_PYRAMID, PRESET_SDK_ORIGINAL, PRESET_USER1, PRESET_USER2, PRESET_COUNT };

	BOOL CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font);
	// values on the controls, without notification; preset - title shown as "Preset: <preset>"; modified - settings differ from it
	void SetValues(const AciCompParams& p, const std::wstring& presetTitle, bool modified);
	void SetStatus(const std::wstring& s);

	// --- static helpers (no window) ---
	static const wchar_t* SliderName(int i);          // "Motion", "Sensitivity", ...
	static int SliderMin(int i);
	static int SliderMax(int i);
	static int SliderDefault(int i);
	static int SliderPos(const AciCompParams& p, int i);          // value -> position (clamped)
	static void SliderApply(AciCompParams& p, int i, int pos);   // position -> value
	static std::wstring SliderText(int i, int pos);              // "100 %", "50", "3", "0.20" ... (number next to the slider)
	static bool SliderUsed(const AciCompParams& p, int i);       // false: the slider does not affect the chosen rule (disabled)
	static const wchar_t* PresetName(int k);          // ini: steady, smooth, tracking, sdk_pyramid, sdk_original, user1, user2
	static const wchar_t* PresetTitle(int k);         // Steady, Smooth, Tracking, SDK pyramid, SDK original, User 1, User 2
	static int PresetFromName(const wchar_t* s);      // -1 unknown; "sharp" (before 24.12) -> PRESET_STEADY
	// built-in preset k (0..4): sets the settings it names, the rest of p stays. User presets (5, 6): text from PresetText.
	// false: user text empty / invalid (err).
	static bool PresetApply(int k, const std::wstring& userText, AciCompParams& p, std::wstring* err);
	static bool PresetMatches(int k, const std::wstring& userText, const AciCompParams& p);   // the settings named by the preset equal p
	static std::wstring PresetDescr(int k);           // what a built-in preset sets (message)
	static std::wstring PresetText(const AciCompParams& p);   // user preset: "geometry=corrected;rule=pyramid_db;..." (ini value)
	static std::wstring TuningStr(const AciCompParams& p);    // "Corrected, Pyramid dB, motion comp on, Motion 100 %, ..." (messages)
	static const wchar_t* kSdkOriginalNote;

	// tests (tools\compound_page_layout): DPI used for the layout instead of the one of the window DC (0 - window DC)
	static int s_testDpi;
protected:
	afx_msg void OnHScroll(UINT code, UINT pos, CScrollBar* bar);
	afx_msg void OnCheckComp();
	afx_msg void OnGeom();
	afx_msg void OnRule();
	afx_msg void OnTarget();
	afx_msg void OnPreset(UINT id);
	afx_msg void OnSave(UINT id);
	afx_msg void OnCheckMc();
	afx_msg void OnCheckShow();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg LRESULT OnSliderDbl(WPARAM, LPARAM);
	DECLARE_MESSAGE_MAP()
private:
	void Notify(WPARAM w, LPARAM l);
	void UpdateEnable();
	void FocusBack();
	void AddTip(CWnd& w, const wchar_t* text);
	void HoldEdge(bool down);
	static LRESULT CALLBACK SubProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref);
	CWnd* m_notify = nullptr;
	CFont* m_font = nullptr;
	CFont m_big;
	CBrush m_bg;
	AciCompParams m_p;
	CStatic m_lHead, m_lGeom, m_lRule, m_lPreset, m_lPresetCur, m_lNote, m_lStatus;
	CButton m_chkComp, m_chkMc, m_chkShow, m_btnHold;
	CComboBox m_cbGeom, m_cbRule, m_cbTgt;
	CButton m_btnPreset[PRESET_COUNT], m_btnSave[2];
	CSliderCtrl m_sl[SL_COUNT];
	CStatic m_lSl[SL_COUNT], m_lSlV[SL_COUNT];
	int m_lastPos[SL_COUNT] = { -1, -1, -1, -1, -1, -1, -1 };
	DWORD m_downT[SL_COUNT] = { 0, 0, 0, 0, 0, 0, 0 };   // last WM_LBUTTONDOWN on each slider (own double click detection)
	POINT m_downPt[SL_COUNT] = {};
	HWND m_tip = NULL;
	bool m_holdDown = false;
};
