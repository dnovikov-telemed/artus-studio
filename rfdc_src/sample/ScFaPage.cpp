// ScFaPage.cpp — см. ScFaPage.h
#include "stdafx.h"
#include "ScFaPage.h"
#include <cmath>

BEGIN_MESSAGE_MAP(CScFaPage, CWnd)
	ON_WM_HSCROLL()
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
	ON_BN_CLICKED(3001, &CScFaPage::OnCheckFa)
	ON_BN_CLICKED(3002, &CScFaPage::OnCheckMap)
	ON_COMMAND_RANGE(3010, 3012, &CScFaPage::OnPreset)
	ON_COMMAND_RANGE(3013, 3015, &CScFaPage::OnSave)
END_MESSAGE_MAP()

BOOL CScFaPage::CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font)
{
	m_notify = notify;
	m_bg.CreateSolidBrush(GetSysColor(COLOR_WINDOW));
	CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
	// BUGS п.1/п.3 (26.11): БЕЗ WS_EX_CONTROLPARENT. С ним скрытая вкладка с фокусом внутри уводила диалоговую навигацию Windows
	// (GetNextDlgTabItem при возврате активности главному окну, Tab, переключение вкладок) в бесконечный цикл — главный поток зависал.
	// У вкладок исходного RF Data Control этого стиля тоже нет.
	if (!CreateEx(0, cls, L"Frame Averaging", WS_CHILD | WS_CLIPCHILDREN, rc, parentTab, 0x5CFA))
		return FALSE;
	CClientDC dc(this);
	const int dpi = dc.GetDeviceCaps(LOGPIXELSY);
	auto S = [&](int v) { return MulDiv(v, dpi, 96); };
	const int M = S(10), W = rc.Width() - 2 * M, lh = S(20), sh = S(28);
	int y = M;
	auto mk = [&](CStatic& st, const wchar_t* t, int h) { st.Create(t, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, CRect(M, y, M + W, y + h), this); st.SetFont(font); y += h; };
	mk(m_lHead, L"Адаптивное усреднение кадров на сетке лучей, до скан-конвертера ScInterp (работает при включённом выводе ScInterp, F4)", 2 * lh);
	y += S(4);
	m_chkFa.Create(L"FA вкл  (Shift+F2)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M, y, M + W / 2, y + lh), this, 3001);
	m_chkFa.SetFont(font);
	m_chkMap.Create(L"Карта движения  (F3)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M + W / 2, y, M + W, y + lh), this, 3002);
	m_chkMap.SetFont(font);
	y += lh + S(10);
	auto slider = [&](CStatic& lab, CSliderCtrl& sl, UINT id, int lo, int hi)
	{
		mk(lab, L"", lh);
		sl.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, CRect(M, y, M + W, y + sh), this, id);
		sl.SetRange(lo, hi); sl.SetTicFreq(1); sl.SetPageSize(1); sl.SetLineSize(1);
		y += sh + S(8);
	};
	slider(m_lTau, m_sTau, 3003, 1, 30);    // τ = 0.05 * pos, с
	slider(m_lThr, m_sThr, 3004, 2, 20);    // T = 0.5 * pos, σt
	slider(m_lWin, m_sWin, 3005, 2, 12);    // окно = 0.25 * pos, мм
	y += S(4);
	const wchar_t* nm[3] = { L"A", L"B", L"C" };
	const int bw = (W - 2 * M) / 3;
	for (int i = 0; i < 3; i++)
	{
		int x = M + i * (bw + M);
		CString t; t.Format(L"Набор %s", nm[i]);
		m_btnLoad[i].Create(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(x, y, x + bw, y + S(28)), this, 3010 + i);
		m_btnLoad[i].SetFont(font);
		t.Format(L"Сохранить в %s", nm[i]);
		m_btnSave[i].Create(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(x, y + S(32), x + bw, y + S(60)), this, 3013 + i);
		m_btnSave[i].SetFont(font);
		m_lPreset[i].Create(L"—", WS_CHILD | WS_VISIBLE | SS_CENTER | SS_NOPREFIX, CRect(x, y + S(64), x + bw, y + S(64) + lh), this);
		m_lPreset[i].SetFont(font);
	}
	y += S(64) + lh + S(12);
	m_lMetrics.Create(L"Метрики: FA выключен или нет кадров", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, CRect(M, y, M + W, rc.Height() - M), this);
	m_lMetrics.SetFont(font);
	UpdateLabels();
	return TRUE;
}

void CScFaPage::SetValues(const FaParams& p, bool motionMap)
{
	m_p = p;
	if (!m_hWnd) return;
	m_chkFa.SetCheck(p.on ? BST_CHECKED : BST_UNCHECKED);
	m_chkMap.SetCheck(motionMap ? BST_CHECKED : BST_UNCHECKED);
	m_sTau.SetPos((int)std::lround(p.tauS / 0.05));
	// BUGS п.4: простой режим — T в уровнях яркости 1..40 (шаг 1); режимы sigma/zones — T в σt 1..10 (шаг 0,5)
	if (p.mode == 0) { m_sThr.SetRange(1, 40, TRUE); m_sThr.SetTicFreq(1); m_sThr.SetPos((int)std::lround(p.thrLevels)); }
	else { m_sThr.SetRange(2, 20, TRUE); m_sThr.SetPos((int)std::lround(p.thr / 0.5)); }
	m_sWin.SetPos((int)std::lround(p.winMm / 0.25));
	UpdateLabels();
}

void CScFaPage::UpdateLabels()
{
	if (!m_hWnd) return;
	CString s;
	s.Format(L"τ в покое: %.2f с   (0.05–1.5; больше — сильнее усреднение неподвижной картинки)", m_p.tauS); m_lTau.SetWindowText(s);
	if (m_p.mode == 0) s.Format(L"Порог движения T, уровней яркости: %.0f   (1–40; 40 — почти без адаптации, обычное усреднение)", m_p.thrLevels);
	else s.Format(L"Порог движения T: %.1f σt   (режим %s из ini; 1–10)", m_p.thr, m_p.mode == 1 ? L"sigma" : L"zones");
	m_lThr.SetWindowText(s);
	s.Format(L"Окно: %.2f мм   (0.5–3; сглаживание разницы кадров по месту)", m_p.winMm); m_lWin.SetWindowText(s);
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

void CScFaPage::OnHScroll(UINT, UINT, CScrollBar*)
{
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
	if (GetParent()) GetParent()->SetFocus();   // фокус — на вкладки (не оставлять в галке: F-клавиши и навигация главного окна)
}

void CScFaPage::OnCheckMap()
{
	if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_FA, 5, m_chkMap.GetCheck() == BST_CHECKED ? 1 : 0);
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
