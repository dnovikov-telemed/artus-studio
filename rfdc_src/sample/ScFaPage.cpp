// ScFaPage.cpp - see ScFaPage.h (24.12c, TASK_artus_studio_fa_single.md: one Frame Averaging tab for the picture on the screen)
#include "stdafx.h"
#include "ScFaPage.h"
#include <cmath>
#include <algorithm>

BEGIN_MESSAGE_MAP(CScFaPage, CWnd)
	ON_WM_HSCROLL()
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
	ON_BN_CLICKED(3001, &CScFaPage::OnCheckFa)
	ON_BN_CLICKED(3002, &CScFaPage::OnCheckMap)
	ON_COMMAND_RANGE(3010, 3012, &CScFaPage::OnPreset)
	ON_COMMAND_RANGE(3013, 3015, &CScFaPage::OnSave)
	ON_CBN_SELCHANGE(3020, &CScFaPage::OnAciMode)
END_MESSAGE_MAP()

// [aci_fa] slider grids (the ini value is kept as it is until its own slider is moved: e.g. thr_adaptive_db 2.34)
static const double kStrStep = 0.01, kMthrStep = 0.01, kAwinStep = 0.05;
static int StrPos(double s) { return (int)std::lround(s / kStrStep); }      // 0.05..1.5 s  -> 5..150
static int MthrPos(double d) { return (int)std::lround(d / kMthrStep); }    // 0.5..15 dB   -> 50..1500
static int AwinPos(double m) { return (int)std::lround(m / kAwinStep); }    // 0.5..3 mm    -> 10..60

BOOL CScFaPage::CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font)
{
	m_notify = notify;
	m_bg.CreateSolidBrush(GetSysColor(COLOR_WINDOW));
	CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
	// BUGS 1/3 (26.11): no WS_EX_CONTROLPARENT (a hidden tab with the focus inside sent the dialog navigation into an endless loop)
	if (!CreateEx(0, cls, L"Frame Averaging", WS_CHILD | WS_CLIPCHILDREN, rc, parentTab, 0x5CFA))
		return FALSE;
	CClientDC dc(this);
	const int dpi = dc.GetDeviceCaps(LOGPIXELSY);
	auto S = [&](int v) { return MulDiv(v, dpi, 96); };
	LOGFONT lf{}; if (font) font->GetLogFont(&lf); else { lf.lfHeight = -S(12); wcscpy_s(lf.lfFaceName, L"Segoe UI"); }
	lf.lfHeight = -S(18); lf.lfWeight = FW_BOLD;
	m_big.CreateFontIndirect(&lf);
	const int M = S(10), W = rc.Width() - 2 * M, lh = S(20), sh = S(28);
	int y = M;
	auto mk = [&](CStatic& st, const wchar_t* t, int h, CFont* f) { st.Create(t, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, CRect(M, y, M + W, y + h), this); st.SetFont(f); y += h; };
	mk(m_lActs, L"Acts on: native picture", S(28), &m_big);
	mk(m_lHead, L"", 2 * lh, font);
	y += S(4);
	const int yTop = y;
	// ---- native group ([fa]) ----
	m_chkFa.Create(L"Frame averaging on  (Shift+F2)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M, y, M + W / 2, y + lh), this, 3001);
	m_chkFa.SetFont(font);
	m_rcMapNat = CRect(M + W / 2, y, M + W, y + lh);
	m_rcMapAci = CRect(M + W / 4 + S(44) + W / 3 + S(16), y + S(2), M + W, y + S(2) + lh);
	m_chkMap.Create(L"Motion map  (F3)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, m_rcMapNat, this, 3002);
	m_chkMap.SetFont(font);
	y += lh + S(10);
	auto slider = [&](CStatic& lab, CSliderCtrl& sl, UINT id, int lo, int hi)
	{
		mk(lab, L"", lh, font);
		sl.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, CRect(M, y, M + W, y + sh), this, id);
		sl.SetRange(lo, hi); sl.SetTicFreq(1); sl.SetPageSize(1); sl.SetLineSize(1);
		y += sh + S(8);
	};
	slider(m_lTau, m_sTau, 3003, 1, 30);    // tau = 0.05 * pos, s
	slider(m_lThr, m_sThr, 3004, 2, 20);    // T = 0.5 * pos, sigma_t (simple: levels 1..40)
	slider(m_lWin, m_sWin, 3005, 2, 12);    // window = 0.25 * pos, mm
	y += S(4);
	const wchar_t* nm[3] = { L"A", L"B", L"C" };
	const int bw = (W - 2 * M) / 3;
	for (int i = 0; i < 3; i++)
	{
		int x = M + i * (bw + M);
		CString t; t.Format(L"Set %s", nm[i]);
		m_btnLoad[i].Create(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(x, y, x + bw, y + S(28)), this, 3010 + i);
		m_btnLoad[i].SetFont(font);
		t.Format(L"Save to %s", nm[i]);
		m_btnSave[i].Create(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(x, y + S(32), x + bw, y + S(60)), this, 3013 + i);
		m_btnSave[i].SetFont(font);
		m_lPreset[i].Create(L"-", WS_CHILD | WS_VISIBLE | SS_CENTER | SS_NOPREFIX, CRect(x, y + S(64), x + bw, y + S(64) + lh), this);
		m_lPreset[i].SetFont(font);
	}
	const int yNativeEnd = y + S(64) + lh + S(12);
	// ---- ACI group ([aci_fa]), same place, hidden while the native picture is shown ----
	y = yTop;
	{
		const int lw = W / 4;
		m_lAciMode.Create(L"Mode (Shift+F12):", WS_CHILD | SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, CRect(M, y, M + lw + S(40), y + S(24)), this);
		m_lAciMode.SetFont(font);
		m_cbAciMode.Create(WS_CHILD | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + lw + S(44), y, M + lw + S(44) + W / 3, y + S(160)), this, 3020);
		m_cbAciMode.SetFont(font);
		for (int m = 0; m < ACI_FA_MODES; m++) m_cbAciMode.AddString(AciFaModeTitle(m));
		y += S(30);
	}
	auto aciLabel = [&](CStatic& st, int h) { st.Create(L"", WS_CHILD | SS_LEFT | SS_NOPREFIX, CRect(M, y, M + W, y + h), this); st.SetFont(font); y += h; };
	aciLabel(m_lAciTau, lh);
	y += S(6);
	auto aciSlider = [&](CStatic& lab, CSliderCtrl& sl, UINT id, int lo, int hi, int line, int page, int tic)
	{
		aciLabel(lab, lh);
		sl.Create(WS_CHILD | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, CRect(M, y, M + W, y + sh), this, id);
		sl.SetRange(lo, hi); sl.SetTicFreq(tic); sl.SetPageSize(page); sl.SetLineSize(line);
		y += sh + S(8);
	};
	aciSlider(m_lStr, m_sStr, 3021, StrPos(0.05), StrPos(1.5), 1, 5, 5);
	aciSlider(m_lMthr, m_sMthr, 3022, MthrPos(0.5), MthrPos(15.0), 10, 50, 50);
	aciSlider(m_lAwin, m_sAwin, 3023, AwinPos(0.5), AwinPos(3.0), 1, 5, 5);
	aciLabel(m_lAciNote, 2 * lh);
	y = (std::max)(y + S(6), yNativeEnd);
	m_lMetrics.Create(L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, CRect(M, y, M + W, rc.Height() - M), this);
	m_lMetrics.SetFont(font);
	m_built = true;
	ShowGroups();
	UpdateLabels();
	UpdateAciLabels();
	return TRUE;
}

void CScFaPage::ShowGroups()
{
	if (!m_built) return;
	const int na = m_aciOn ? SW_HIDE : SW_SHOW, ac = m_aciOn ? SW_SHOW : SW_HIDE;
	CWnd* nat[] = { &m_chkFa, &m_sTau, &m_sThr, &m_sWin, &m_lTau, &m_lThr, &m_lWin, &m_btnLoad[0], &m_btnLoad[1], &m_btnLoad[2],
	                &m_btnSave[0], &m_btnSave[1], &m_btnSave[2], &m_lPreset[0], &m_lPreset[1], &m_lPreset[2] };
	CWnd* aci[] = { &m_lAciMode, &m_cbAciMode, &m_lAciTau, &m_lStr, &m_sStr, &m_lMthr, &m_sMthr, &m_lAwin, &m_sAwin, &m_lAciNote };
	// keyboard focus must not stay in a control being hidden (BUGS 3)
	HWND hf = ::GetFocus();
	bool focusOut = false;
	if (m_aciOn) { for (CWnd* w : nat) if (hf && hf == w->GetSafeHwnd()) focusOut = true; }
	else { for (CWnd* w : aci) if (hf && hf == w->GetSafeHwnd()) focusOut = true; }
	if (focusOut && GetParent()) GetParent()->SetFocus();
	for (CWnd* w : nat) w->ShowWindow(na);
	for (CWnd* w : aci) w->ShowWindow(ac);
	// motion map (F3): native picture - always; ACI picture - Adaptive only (the map of the adaptive weight)
	m_chkMap.MoveWindow(m_aciOn ? &m_rcMapAci : &m_rcMapNat, FALSE);
	m_chkMap.ShowWindow(!m_aciOn || m_a.mode == ACI_FA_ADAPTIVE ? SW_SHOW : SW_HIDE);
	m_lActs.SetWindowText(m_aciOn ? L"Acts on: ACI picture" : L"Acts on: native picture");
	m_lHead.SetWindowText(m_aciOn
		? L"ACI chain is on (F2): frame averaging of the ACI chain, ini [aci_fa]. The same list as on the ACI tab; Shift+F12 cycles the mode."
		: L"Frame averaging of the native picture on the beam grid, before the ScInterp scan converter (ini [fa]; ScInterp output F4).");
	Invalidate();
}

void CScFaPage::SetAci(bool aciOn, const AciFaParams& a)
{
	const bool ch = aciOn != m_aciOn || a.mode != m_a.mode;
	m_aciOn = aciOn; m_a = a;
	if (!m_hWnd) return;
	m_cbAciMode.SetCurSel((std::min)((std::max)(a.mode, 0), ACI_FA_MODES - 1));
	m_sStr.SetPos(StrPos(a.tauAdS));
	m_sMthr.SetPos(MthrPos(a.thrAdDb));
	m_sAwin.SetPos(AwinPos(a.winAdMm));
	if (ch) ShowGroups();
	UpdateAciLabels();
}

void CScFaPage::SetValues(const FaParams& p, bool motionMap)
{
	m_p = p; m_map = motionMap;
	if (!m_hWnd) return;
	m_chkFa.SetCheck(p.on ? BST_CHECKED : BST_UNCHECKED);
	m_chkMap.SetCheck(motionMap ? BST_CHECKED : BST_UNCHECKED);
	m_sTau.SetPos((int)std::lround(p.tauS / 0.05));
	// BUGS 4: simple mode - T in brightness levels 1..40 (step 1); sigma / zones - T in sigma_t 1..10 (step 0.5)
	if (p.mode == 0) { m_sThr.SetRange(1, 40, TRUE); m_sThr.SetTicFreq(1); m_sThr.SetPos((int)std::lround(p.thrLevels)); }
	else { m_sThr.SetRange(2, 20, TRUE); m_sThr.SetPos((int)std::lround(p.thr / 0.5)); }
	m_sWin.SetPos((int)std::lround(p.winMm / 0.25));
	UpdateLabels();
}

void CScFaPage::UpdateLabels()
{
	if (!m_hWnd) return;
	CString s;
	s.Format(L"Tau at rest: %.2f s   (0.05-1.5; larger - stronger averaging of the still picture)", m_p.tauS); m_lTau.SetWindowText(s);
	if (m_p.mode == 0) s.Format(L"Motion threshold T: %.0f brightness levels   (1-40; 40 - almost no adaptation)", m_p.thrLevels);
	else s.Format(L"Motion threshold T: %.1f sigma_t   (mode %s from the ini; 1-10)", m_p.thr, m_p.mode == 1 ? L"sigma" : L"zones");
	m_lThr.SetWindowText(s);
	s.Format(L"Window: %.2f mm   (0.5-3; smoothing of the frame difference)", m_p.winMm); m_lWin.SetWindowText(s);
}

void CScFaPage::UpdateAciLabels()
{
	if (!m_hWnd) return;
	const bool ad = m_a.mode == ACI_FA_ADAPTIVE, tr = m_a.mode >= ACI_FA_TRAD1 && m_a.mode <= ACI_FA_TRAD3;
	CString s;
	if (tr) s.Format(L"%s: tau %g ms (ini [aci_fa] tau_trad%d_ms), every pixel the same weight; sliders below - Adaptive only", AciFaModeTitle(m_a.mode), m_a.tauMs[m_a.mode - ACI_FA_TRAD1], m_a.mode);
	else if (ad) s = L"Adaptive: averaging where the picture is still, new frame where it moves";
	else s = L"Off: no frame averaging of the ACI picture; sliders below - Adaptive only";
	m_lAciTau.SetWindowText(s);
	s.Format(L"Strength (tau at rest): %.2f s   (0.05-1.5)", m_a.tauAdS); m_lStr.SetWindowText(s);
	s.Format(L"Motion threshold: %.2f dB   (0.5-15; larger - averages more, smears motion)", m_a.thrAdDb); m_lMthr.SetWindowText(s);
	s.Format(L"Window: %.2f mm   (0.5-3)", m_a.winAdMm); m_lAwin.SetWindowText(s);
	s.Format(L"Position in the chain: %s (ACI tab). Defaults: tau 0.20 s, threshold 2.34 dB, window 1.00 mm.", AciFaOrderTitle(m_a.order));
	m_lAciNote.SetWindowText(s);
	m_sStr.EnableWindow(ad); m_sMthr.EnableWindow(ad); m_sAwin.EnableWindow(ad);
	m_lStr.EnableWindow(ad); m_lMthr.EnableWindow(ad); m_lAwin.EnableWindow(ad);
}

void CScFaPage::SetPresetText(int idx, const std::wstring& s)
{
	if (m_hWnd && idx >= 0 && idx < 3) m_lPreset[idx].SetWindowText(s.c_str());
}

void CScFaPage::SetMetrics(const std::wstring& s)
{
	if (!m_hWnd) return;
	CString old; m_lMetrics.GetWindowText(old);
	if (old != s.c_str()) m_lMetrics.SetWindowText(s.c_str());
}

void CScFaPage::OnHScroll(UINT code, UINT, CScrollBar* bar)
{
	const HWND h = bar ? bar->GetSafeHwnd() : NULL;
	const bool rel = code == TB_ENDTRACK || code == TB_THUMBPOSITION;
	if (h && (h == m_sStr.m_hWnd || h == m_sMthr.m_hWnd || h == m_sAwin.m_hWnd))
	{	// [aci_fa]: only the slider moved changes its value
		const AciFaParams was = m_a;
		if (h == m_sStr.m_hWnd) m_a.tauAdS = m_sStr.GetPos() * kStrStep;
		else if (h == m_sMthr.m_hWnd) m_a.thrAdDb = m_sMthr.GetPos() * kMthrStep;
		else m_a.winAdMm = m_sAwin.GetPos() * kAwinStep;
		UpdateAciLabels();
		if (m_notify && (m_a != was || rel)) m_notify->PostMessage(WM_MESSAGE_SC_FA, 11, rel ? 1 : 0);
		return;
	}
	if (code == TB_ENDTRACK) { if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_FA, 1, 1); return; }
	m_p.tauS = 0.05 * m_sTau.GetPos();
	if (m_p.mode == 0) m_p.thrLevels = m_sThr.GetPos(); else m_p.thr = 0.5 * m_sThr.GetPos();
	m_p.winMm = 0.25 * m_sWin.GetPos();
	UpdateLabels();
	if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_FA, 1, 0);
}

void CScFaPage::OnCheckFa()
{
	m_p.on = m_chkFa.GetCheck() == BST_CHECKED;
	if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_FA, 4, m_p.on ? 1 : 0);
	if (GetParent()) GetParent()->SetFocus();   // focus to the tabs (F keys and navigation of the main window)
}

void CScFaPage::OnCheckMap()
{
	if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_FA, 5, m_chkMap.GetCheck() == BST_CHECKED ? 1 : 0);
	if (GetParent()) GetParent()->SetFocus();
}

void CScFaPage::OnAciMode()
{
	const int m = m_cbAciMode.GetCurSel();
	if (m >= 0 && m_notify) m_notify->PostMessage(WM_MESSAGE_SC_FA, 10, m);
	if (GetParent()) GetParent()->SetFocus();
}

void CScFaPage::OnPreset(UINT id) { if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_FA, 2, id - 3010); if (GetParent()) GetParent()->SetFocus(); }
void CScFaPage::OnSave(UINT id) { if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_FA, 3, id - 3013); if (GetParent()) GetParent()->SetFocus(); }

HBRUSH CScFaPage::OnCtlColor(CDC* pDC, CWnd*, UINT)
{
	pDC->SetBkColor(GetSysColor(COLOR_WINDOW));
	return (HBRUSH)m_bg.GetSafeHandle();
}

BOOL CScFaPage::OnEraseBkgnd(CDC* pDC)
{
	CRect rc; GetClientRect(&rc);
	pDC->FillSolidRect(rc, GetSysColor(COLOR_WINDOW));
	return TRUE;
}
