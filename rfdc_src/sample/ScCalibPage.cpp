// ScCalibPage.cpp - see ScCalibPage.h
#include "stdafx.h"
#include "ScCalibPage.h"
#include "ScDarkUi.h"
#include <algorithm>

BEGIN_MESSAGE_MAP(CScCalibPage, CWnd)
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
	ON_WM_PAINT()
	ON_CONTROL_RANGE(BN_CLICKED, 3240, 3245, &CScCalibPage::OnButton)
	ON_CONTROL_RANGE(BN_CLICKED, 3201, 3230, &CScCalibPage::OnChange)   // 18.12c: freq 3201-3208, focus 3209-3216, power 3217-3219, density 3220-3227
	ON_CONTROL_RANGE(CBN_SELCHANGE, 3231, 3233, &CScCalibPage::OnChange)
	ON_EN_KILLFOCUS(3234, &CScCalibPage::OnEditChange)
	ON_EN_KILLFOCUS(3235, &CScCalibPage::OnEditChange)
END_MESSAGE_MAP()

BOOL CScCalibPage::CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font)
{
	m_notify = notify; m_font = font;
	m_bg.CreateSolidBrush(GetSysColor(COLOR_WINDOW));
	CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
	if (!CreateEx(0, cls, L"Calibration", WS_CHILD | WS_CLIPCHILDREN, rc, parentTab, 0x5CEE)) return FALSE;
	CClientDC dc(this);
	const int dpi = dc.GetDeviceCaps(LOGPIXELSY);
	auto S = [&](int v) { return MulDiv(v, dpi, 96); };
	LOGFONT lf{}; if (font) font->GetLogFont(&lf); else { lf.lfHeight = -S(12); wcscpy_s(lf.lfFaceName, L"Segoe UI"); }
	LOGFONT lb = lf; lb.lfWeight = FW_BOLD; m_bold.CreateFontIndirect(&lb);
	lb.lfHeight = -S(17); m_big.CreateFontIndirect(&lb);
	const int M = S(10), W = rc.Width() - 2 * M, lh = S(20);
	m_lh = lh;
	int y = M;
	auto mk = [&](CStatic& st, const wchar_t* t, int x, int w, int h, CFont* f, DWORD st2 = SS_LEFT)
	{ st.Create(t, WS_CHILD | WS_VISIBLE | st2 | SS_NOPREFIX, CRect(x, y, x + w, y + h), this); st.SetFont(f); };
	auto chk = [&](CButton& b, UINT id, int x, int w)
	{ b.Create(L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(x, y, x + w, y + lh), this, id); b.SetFont(m_font); };
	auto btn = [&](CButton& b, const wchar_t* t, UINT id, int x, int w, int h)
	{ b.Create(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(x, y, x + w, y + h), this, id); b.SetFont(m_font); };
	mk(m_lHead, L"Probe: -", M, W, 5 * S(16) + S(4), font);
	y += 5 * S(16) + S(8);
	const int c1 = S(70);
	mk(m_lPh, L"Phantom:", M, c1, lh, font, SS_LEFT | SS_CENTERIMAGE);
	m_cbPh.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + c1, y, M + c1 + S(150), y + S(160)), this, 3231);
	m_cbPh.SetFont(font);
	for (auto t : { L"CIRS 040GSE", L"Leeds custom", L"Other" }) m_cbPh.AddString(t);
	m_cbPh.SetCurSel(0);
	const int xt = M + c1 + S(160);
	mk(m_lTemp, L"Room, \u00b0C:", xt, S(66), lh, font, SS_LEFT | SS_CENTERIMAGE);
	m_eTemp.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, CRect(xt + S(68), y, xt + S(68) + S(50), y + lh + S(2)), this, 3234);
	m_eTemp.SetFont(font);
	y += lh + S(6);
	mk(m_lCom, L"Comment:", M, c1, lh, font, SS_LEFT | SS_CENTERIMAGE);
	m_eCom.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, CRect(M + c1, y, M + W, y + lh + S(2)), this, 3235);
	m_eCom.SetFont(font);
	y += lh + S(10);
	mk(m_lGrid, L"Grid of points (standard SDK values only; choice kept in ini [calib]):", M, W, lh, &m_bold);
	y += lh + S(2);
	// 18.12c: the grid controls are created here and placed by Layout(); below them the layout assumes 4 single rows
	const int lw = S(84);
	m_M = M; m_W = W; m_lw = lw; m_rowH = lh + S(4); m_gridY = y; m_grid0H = 4 * m_rowH;
	mk(m_lF, L"Frequency:", M, lw, lh, font);
	for (int i = 0; i < kMaxFreq; i++) chk(m_cF[i], 3201 + i, M + lw, S(60));
	mk(m_lFo, L"Focus:", M, lw, lh, font);
	for (int i = 0; i < kMaxFocus; i++) chk(m_cFo[i], 3209 + i, M + lw, S(60));
	mk(m_lP, L"Power:", M, lw, lh, font);
	for (int i = 0; i < kMaxPower; i++) chk(m_cP[i], 3217 + i, M + lw, S(60));
	mk(m_lD, L"Density:", M, lw, lh, font);
	for (int i = 0; i < kMaxDens; i++) chk(m_cD[i], 3220 + i, M + lw, S(60));
	y += m_grid0H;
	HWND firstBelow = NULL;
	mk(m_lDepth, L"Depth: 50 mm", M, W, lh, font, SS_LEFT | SS_CENTERIMAGE);
	firstBelow = m_lDepth.GetSafeHwnd();
	y += lh + S(4);
	mk(m_lPos, L"Positions:", M, lw, lh, font, SS_LEFT | SS_CENTERIMAGE);
	m_cbPos.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + lw, y, M + lw + S(48), y + S(220)), this, 3232);
	m_cbPos.SetFont(font);
	for (auto t : { L"1", L"2", L"3", L"4", L"5", L"6", L"7", L"8" }) m_cbPos.AddString(t);	// 21.12: 1..8
	const int xr = M + lw + S(64), wr = M + W - S(52) - xr;
	mk(m_lRaw, L"Raw I+Q frames per point and position:", xr, wr, lh, font, SS_RIGHT | SS_CENTERIMAGE);
	m_cbRaw.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + W - S(48), y, M + W, y + S(180)), this, 3233);
	m_cbRaw.SetFont(font);
	for (auto t : { L"0", L"1", L"2", L"5", L"10", L"20" }) m_cbRaw.AddString(t);
	y += lh + S(8);
	mk(m_lCounts, L"", M, W, 5 * S(16) + S(2), font);     // 18.12d: + strip line (5 lines with wrapping)
	y += 5 * S(16) + S(8);
	const int bw = (W - 3 * S(6)) / 4, bh = S(30);
	btn(m_bPh, L"Phantom pass", 3240, M, bw, bh);
	btn(m_bAir, L"Air pass", 3241, M + (bw + S(6)), bw, bh);
	btn(m_bVer, L"Verify", 3242, M + 2 * (bw + S(6)), bw, bh);
	btn(m_bAbort, L"Abort  (Esc)", 3243, M + 3 * (bw + S(6)), bw, bh);
	y += bh + S(6);
	btn(m_bCont, L"Continue", 3244, M, 2 * bw + S(6), bh);
	btn(m_bActive, L"Make active", 3245, M + 2 * (bw + S(6)), 2 * bw + S(6), bh);
	y += bh + S(8);
	mk(m_lProg, L"idle", M, W, S(26), &m_big);
	y += S(28);
	mk(m_lStatus, L"", M, W, 4 * S(16) + S(4), font);
	y += 4 * S(16) + S(8);
	mk(m_lActive, L"", M, W, 2 * S(16) + S(2), font);
	y += 2 * S(16) + S(6);
	m_tableRc = CRect(M, y, M + W, rc.Height() - M);
	m_table0 = y;
	// every control created after the grid (from Depth on) moves with the grid height
	bool after = false;
	for (CWnd* w = GetWindow(GW_CHILD); w; w = w->GetWindow(GW_HWNDNEXT))
	{
		if (w->GetSafeHwnd() == firstBelow) after = true;
		if (!after) continue;
		CRect r; w->GetWindowRect(&r); ScreenToClient(&r);
		m_below.push_back({ w->GetSafeHwnd(), r.top });
	}
	Layout(4, 5, 3, 4);
	SetRunning(false, false, false);
	return TRUE;
}

// 18.12c: each group wraps after its number of columns; the rows below are placed from their base position + (grid height - 4 rows)
void CScCalibPage::Layout(int nF, int nFo, int nP, int nD)
{
	if (!m_hWnd) return;
	int y = m_gridY;
	const int span = m_W - m_lw;
	auto group = [&](CStatic& lab, CButton* b, int nMax, int n, int cols)
	{
		lab.SetWindowPos(NULL, m_M, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
		const int cw = span / cols;
		for (int i = 0; i < nMax && i < n; i++)
		{
			const int row = i / cols, col = i % cols;
			const int w = col == cols - 1 ? span - col * cw : cw;
			b[i].SetWindowPos(NULL, m_M + m_lw + col * cw, y + row * m_rowH, w, m_lh, SWP_NOZORDER | SWP_NOACTIVATE);
		}
		y += (std::max)(1, (n + cols - 1) / cols) * m_rowH;
	};
	group(m_lF, m_cF, kMaxFreq, nF, kColsFreq);
	group(m_lFo, m_cFo, kMaxFocus, nFo, kColsFocus);
	group(m_lP, m_cP, kMaxPower, nP, kColsPower);
	group(m_lD, m_cD, kMaxDens, nD, kColsDens);
	const int d = (y - m_gridY) - m_grid0H;
	for (auto& b : m_below)
	{
		CRect r; ::GetWindowRect(b.first, &r); ScreenToClient(&r);
		if (r.top != b.second + d) ::SetWindowPos(b.first, NULL, r.left, b.second + d, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}
	m_tableRc.top = m_table0 + d;
	Invalidate();
}

void CScCalibPage::Notify(WPARAM w, LPARAM l) { if (m_notify && m_notify->GetSafeHwnd()) m_notify->PostMessage(WM_MESSAGE_SC_CALTAB, w, l); }
void CScCalibPage::OnButton(UINT id) { Notify(1 + (id - 3240), 0); if (GetParent()) GetParent()->SetFocus(); }
void CScCalibPage::OnChange(UINT) { if (!m_quiet) Notify(7, 0); }
void CScCalibPage::OnEditChange() { if (!m_quiet) Notify(7, 1); }

void CScCalibPage::SetHeader(const std::wstring& s) { if (m_hWnd) m_lHead.SetWindowText(s.c_str()); }

void CScCalibPage::SetGrid(const ScCalGridUi& g)
{
	m_grid = g;
	if (!m_hWnd) return;
	m_quiet = true;
	auto put = [](CButton* b, int n, const std::vector<ScCalGridUi::Item>& v)
	{
		for (int i = 0; i < n; i++)
		{
			const bool vis = i < (int)v.size();
			b[i].ShowWindow(vis ? SW_SHOW : SW_HIDE);
			if (!vis) continue;
			b[i].SetWindowText(v[i].text.c_str());
			b[i].SetCheck(v[i].on ? BST_CHECKED : BST_UNCHECKED);
			b[i].EnableWindow(v[i].enabled);
		}
	};
	put(m_cF, kMaxFreq, g.freq); put(m_cFo, kMaxFocus, g.focus); put(m_cP, kMaxPower, g.power); put(m_cD, kMaxDens, g.dens);
	Layout((int)g.freq.size(), (int)g.focus.size(), (int)g.power.size(), (int)g.dens.size());
	m_lDepth.SetWindowText(g.depthText.c_str());
	m_cbPos.SetCurSel((std::max)(0, (std::min)(7, g.positions - 1)));
	const int raws[] = { 0, 1, 2, 5, 10, 20 }; int ri = 3;
	for (int i = 0; i < 6; i++) if (raws[i] == g.rawFrames) ri = i;
	m_cbRaw.SetCurSel(ri);
	m_quiet = false;
}

void CScCalibPage::GetGrid(ScCalGridUi& g) const
{
	g = m_grid;
	if (!m_hWnd) return;
	auto get = [](const CButton* b, std::vector<ScCalGridUi::Item>& v) { for (size_t i = 0; i < v.size(); i++) v[i].on = b[i].GetCheck() == BST_CHECKED; };
	get(m_cF, g.freq); get(m_cFo, g.focus); get(m_cP, g.power); get(m_cD, g.dens);
	g.positions = m_cbPos.GetCurSel() + 1;
	const int raws[] = { 0, 1, 2, 5, 10, 20 }; const int ri = m_cbRaw.GetCurSel();
	g.rawFrames = ri >= 0 && ri < 6 ? raws[ri] : 5;
}

void CScCalibPage::SetInputs(const std::wstring& phantom, const std::wstring& temp, const std::wstring& comment)
{
	if (!m_hWnd) return;
	m_quiet = true;
	const int i = m_cbPh.FindStringExact(-1, phantom.c_str());
	m_cbPh.SetCurSel(i >= 0 ? i : 0);
	m_eTemp.SetWindowText(temp.c_str()); m_eCom.SetWindowText(comment.c_str());
	m_quiet = false;
}
std::wstring CScCalibPage::Phantom() const { CString s; if (m_hWnd && m_cbPh.GetCurSel() >= 0) m_cbPh.GetLBText(m_cbPh.GetCurSel(), s); return (LPCWSTR)s; }
std::wstring CScCalibPage::Temperature() const { CString s; if (m_hWnd) m_eTemp.GetWindowText(s); return (LPCWSTR)s; }
std::wstring CScCalibPage::Comment() const { CString s; if (m_hWnd) m_eCom.GetWindowText(s); return (LPCWSTR)s; }
void CScCalibPage::SetCounts(const std::wstring& s) { if (m_hWnd) m_lCounts.SetWindowText(s.c_str()); }
void CScCalibPage::SetProgress(const std::wstring& s) { if (m_hWnd) m_lProg.SetWindowText(s.c_str()); }
void CScCalibPage::SetStatus(const std::wstring& s, bool error) { m_statusErr = error; if (m_hWnd) { m_lStatus.SetWindowText(s.c_str()); m_lStatus.Invalidate(); } }
void CScCalibPage::SetActiveText(const std::wstring& s) { if (m_hWnd) m_lActive.SetWindowText(s.c_str()); }

void CScCalibPage::SetRunning(bool running, bool waitContinue, bool canMakeActive)
{
	if (!m_hWnd) return;
	m_bPh.EnableWindow(!running); m_bAir.EnableWindow(!running); m_bVer.EnableWindow(!running);
	m_bAbort.EnableWindow(running); m_bCont.EnableWindow(running && waitContinue);
	m_bActive.EnableWindow(!running && canMakeActive);
	for (int i = 0; i < kMaxFreq; i++) m_cF[i].EnableWindow(!running && i < (int)m_grid.freq.size() && m_grid.freq[i].enabled);
	for (int i = 0; i < kMaxFocus; i++) m_cFo[i].EnableWindow(!running && i < (int)m_grid.focus.size() && m_grid.focus[i].enabled);
	for (int i = 0; i < kMaxPower; i++) m_cP[i].EnableWindow(!running && i < (int)m_grid.power.size() && m_grid.power[i].enabled);
	for (int i = 0; i < kMaxDens; i++) m_cD[i].EnableWindow(!running && i < (int)m_grid.dens.size() && m_grid.dens[i].enabled);
	m_cbPos.EnableWindow(!running); m_cbRaw.EnableWindow(!running); m_cbPh.EnableWindow(!running);
	m_eTemp.EnableWindow(!running); m_eCom.EnableWindow(!running);
}

void CScCalibPage::SetVerify(const std::vector<ScCalVRow>& rows, const std::wstring& title)
{
	m_rows = rows; m_vTitle = title;
	if (m_hWnd) InvalidateRect(m_tableRc, TRUE);
}

std::wstring CScCalibPage::Texts() const
{
	std::wstring t;
	auto add = [&](const CWnd& w) { if (!w.m_hWnd || !w.IsWindowVisible()) return; CString s; w.GetWindowText(s); if (!s.IsEmpty()) t += std::wstring((LPCWSTR)s) + L" | "; };
	for (const CWnd* w : { (const CWnd*)&m_lHead, (const CWnd*)&m_lCounts, (const CWnd*)&m_lProg, (const CWnd*)&m_lStatus, (const CWnd*)&m_lActive }) add(*w);
	for (int i = 0; i < kMaxFreq; i++) add(m_cF[i]);
	for (int i = 0; i < kMaxFocus; i++) add(m_cFo[i]);
	for (int i = 0; i < kMaxPower; i++) add(m_cP[i]);
	for (int i = 0; i < kMaxDens; i++) add(m_cD[i]);
	return t;
}

HBRUSH CScCalibPage::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT)
{
	pDC->SetBkColor(GetSysColor(COLOR_WINDOW));
	if (pWnd && pWnd->m_hWnd == m_lStatus.m_hWnd && m_statusErr) pDC->SetTextColor(RGB(200, 0, 0));
	return (HBRUSH)m_bg.GetSafeHandle();
}

BOOL CScCalibPage::OnEraseBkgnd(CDC* pDC)
{
	CRect rc; GetClientRect(&rc);
	pDC->FillSolidRect(rc, ScDarkUi::Applied() ? ScDarkUi::Bg() : GetSysColor(COLOR_WINDOW));
	return TRUE;
}

// Verify table: drawn here (dark and light), green / red cell for the result
void CScCalibPage::OnPaint()
{
	CPaintDC dc(this);
	const bool dark = ScDarkUi::Applied();
	const COLORREF bg = dark ? ScDarkUi::Bg() : GetSysColor(COLOR_WINDOW), fg = dark ? ScDarkUi::Text() : GetSysColor(COLOR_WINDOWTEXT);
	const COLORREF grid = dark ? ScDarkUi::Pal().border : RGB(200, 200, 200);
	const COLORREF okC = dark ? RGB(40, 95, 55) : RGB(190, 235, 195), badC = dark ? RGB(120, 45, 45) : RGB(245, 190, 190);
	CRect r = m_tableRc;
	dc.FillSolidRect(r, bg);
	CFont* of = dc.SelectObject(m_font);
	dc.SetBkMode(TRANSPARENT); dc.SetTextColor(fg);
	const int rh = m_lh;
	CRect tr(r.left, r.top, r.right, r.top + rh);
	dc.SelectObject(&m_bold);
	dc.DrawText(m_vTitle.empty() ? L"Verify (tissue gray 12-20 mm at G 46, DR 60; tolerance 1 dB = 4.3 levels): not run" : m_vTitle.c_str(), tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	dc.SelectObject(m_font);
	const int W = r.Width();
	const int cx[5] = { r.left, r.left + W * 46 / 100, r.left + W * 60 / 100, r.left + W * 74 / 100, r.left + W * 87 / 100 };
	const wchar_t* hd[5] = { L"point", L"gray", L"expected", L"error, dB", L"result" };
	int y = r.top + rh + 2;
	CPen pen(PS_SOLID, 1, grid); CPen* op = dc.SelectObject(&pen);
	auto rowText = [&](const std::wstring* c, int st)
	{
		if (st) { CRect cr(cx[4], y, r.right, y + rh); dc.FillSolidRect(cr, st == 1 ? okC : badC); }
		for (int k = 0; k < 5; k++)
		{
			CRect cr(cx[k] + 4, y, (k < 4 ? cx[k + 1] : r.right) - 4, y + rh);
			dc.DrawText(c[k].c_str(), cr, (k == 0 ? DT_LEFT : DT_RIGHT) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		}
		dc.MoveTo(r.left, y + rh); dc.LineTo(r.right, y + rh);
		y += rh;
	};
	std::wstring h5[5] = { hd[0], hd[1], hd[2], hd[3], hd[4] };
	rowText(h5, 0);
	size_t shown = 0;
	for (auto& row : m_rows)
	{
		if (y + 2 * rh > r.bottom) break;
		std::wstring c[5] = { row.point, row.gray, row.expected, row.err, row.state == 0 ? L"-" : row.state == 1 ? L"OK" : L"OUT" };
		rowText(c, row.state); shown++;
	}
	if (shown < m_rows.size())
	{
		wchar_t b[96]; swprintf_s(b, L"... %d more rows in summary.json / verify_*.csv", (int)(m_rows.size() - shown));
		CRect cr(r.left + 4, y, r.right, y + rh); dc.DrawText(b, cr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	}
	dc.SelectObject(op); dc.SelectObject(of);
}
