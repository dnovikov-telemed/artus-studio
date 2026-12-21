// ScCalibPage.h - tab "Calibration" of ArtUs Studio (18.12.2026, C:\rx\TASK_artus_studio_calibration_tab.md, item 2).
// Header (probe, serial number, apodization in use, apodization keys with sha256, SDK / driver versions), inputs (phantom, room
// temperature, comment), the grid of points (filled by the main window from the standard SDK values, checkboxes, ini [calib]),
// number of points and estimated time, buttons Phantom pass / Air pass / Verify / Abort (Esc) / Continue / Make active,
// progress "point k / n, position j / m", status line, Verify table (green / red).
// Every button goes to the main window as WM_MESSAGE_SC_CALTAB (wParam: 1 phantom, 2 air, 3 verify, 4 abort, 5 continue,
// 6 make active, 7 grid or inputs changed).
#pragma once

#include "stdafx.h"
#include <string>
#include <vector>

#define WM_MESSAGE_SC_CALTAB   (WM_APP + 27)     // page -> main window
#define WM_MESSAGE_SC_CALGRAB  (WM_APP + 28)     // ScOwnDisplay::StartGrab done: wParam ok, lParam id
#define WM_MESSAGE_SC_CALCALC  (WM_APP + 29)     // calculation thread done: lParam id
#define WM_MESSAGE_SC_CALSTRIP (WM_APP + 30)     // 18.12d: one frame for the live strip uniformity captured: wParam ok, lParam id

struct ScCalGridUi
{
	struct Item { std::wstring text; bool on = true; bool enabled = true; };
	std::vector<Item> freq, focus, power, dens;
	std::wstring depthText;
	int positions = 3;          // 1..8 (21.12)
	int rawFrames = 5;          // 0 = do not save
};

struct ScCalVRow { std::wstring point, gray, expected, err; int state = 0; };   // state: 0 not measured, 1 within 1 dB, 2 outside

class CScCalibPage : public CWnd
{
public:
	// 18.12c (TASK_artus_studio_calib_grid_fix.md): limits = more than any probe gives (L15-7H40-A5: 4 fundamental frequencies, 5 densities);
	// rows wrap (Layout), everything below moves down - no overlap at any number of items
	static const int kMaxFreq = 8, kMaxFocus = 8, kMaxPower = 3, kMaxDens = 8;
	static const int kColsFreq = 4, kColsFocus = 5, kColsPower = 3, kColsDens = 5;
	BOOL CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font);
	void SetHeader(const std::wstring& s);
	void SetGrid(const ScCalGridUi& g);           // without notification
	void GetGrid(ScCalGridUi& g) const;           // check states into g (texts kept)
	void SetInputs(const std::wstring& phantom, const std::wstring& temp, const std::wstring& comment);
	std::wstring Phantom() const; std::wstring Temperature() const; std::wstring Comment() const;
	void SetCounts(const std::wstring& s);
	void SetProgress(const std::wstring& s);
	void SetStatus(const std::wstring& s, bool error);
	void SetActiveText(const std::wstring& s);
	void SetRunning(bool running, bool waitContinue, bool canMakeActive);
	void SetVerify(const std::vector<ScCalVRow>& rows, const std::wstring& title);
	std::wstring Texts() const;                   // all texts (tests / log)
protected:
	afx_msg void OnButton(UINT id);
	afx_msg void OnChange(UINT id);
	afx_msg void OnEditChange();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnPaint();
	DECLARE_MESSAGE_MAP()
private:
	void Notify(WPARAM w, LPARAM l);
	void Layout(int nF, int nFo, int nP, int nD);   // 18.12c: grid rows (wrapped) and everything below
	CWnd* m_notify = nullptr;
	CFont* m_font = nullptr;
	CFont m_big, m_bold;
	CBrush m_bg;
	CStatic m_lHead, m_lPh, m_lTemp, m_lCom, m_lGrid, m_lF, m_lFo, m_lP, m_lD, m_lDepth, m_lPos, m_lRaw, m_lCounts, m_lProg, m_lStatus, m_lActive;
	CComboBox m_cbPh, m_cbPos, m_cbRaw;
	CEdit m_eTemp, m_eCom;
	CButton m_cF[kMaxFreq], m_cFo[kMaxFocus], m_cP[kMaxPower], m_cD[kMaxDens];
	CButton m_bPh, m_bAir, m_bVer, m_bAbort, m_bCont, m_bActive;
	CRect m_tableRc;
	std::vector<ScCalVRow> m_rows; std::wstring m_vTitle;
	bool m_statusErr = false, m_quiet = false;
	ScCalGridUi m_grid;
	int m_lh = 20;
	int m_M = 0, m_W = 0, m_lw = 0, m_rowH = 0, m_gridY = 0, m_grid0H = 0, m_table0 = 0;   // 18.12c layout
	std::vector<std::pair<HWND, int>> m_below;      // controls below the grid: base top (grid of 4 single rows)
};
