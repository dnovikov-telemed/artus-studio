// ScCompareWnd.cpp — см. ScCompareWnd.h
#include "stdafx.h"
#include "ScCompareWnd.h"
#include "ScWatchdog.h"
#include <algorithm>
#include <cstdlib>
#include <cmath>

static const UINT_PTR kTimerId = 1;
static const UINT kTimerMs = 33;                // не чаще 30 раз в секунду

BEGIN_MESSAGE_MAP(CScCompareWnd, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_TIMER()
	ON_WM_CLOSE()
	ON_WM_LBUTTONDOWN()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSEWHEEL()
	ON_WM_KEYDOWN()
	ON_BN_CLICKED(1001, &CScCompareWnd::OnRecordSeries)
	ON_BN_CLICKED(1002, &CScCompareWnd::OnPlanButton)
	ON_BN_CLICKED(1003, &CScCompareWnd::OnRecInputButton)
END_MESSAGE_MAP()

static const wchar_t* kCmpTitle = L"Сравнение: штатный interim | ScInterp";
static const UINT kBtnSeriesId = 1001;
static const UINT kBtnPlanId = 1002;

CScCompareWnd::CScCompareWnd()
{
	ZeroMemory(&m_bmi, sizeof(m_bmi));
	m_bmi.h.biSize = sizeof(BITMAPINFOHEADER);
	m_bmi.h.biPlanes = 1;
	m_bmi.h.biBitCount = 8;
	m_bmi.h.biCompression = BI_RGB;
	m_bmi.h.biClrUsed = 256;
	for (int i = 0; i < 256; i++)              // одна и та же серая шкала 0–255 для обеих панелей
	{
		m_bmi.pal[i].rgbRed = m_bmi.pal[i].rgbGreen = m_bmi.pal[i].rgbBlue = (BYTE)i;
		m_bmi.pal[i].rgbReserved = 0;
	}
}

CScCompareWnd::~CScCompareWnd() {}

void CScCompareWnd::ReloadIni()
{
	const wchar_t* f = m_ini.c_str();
	m_zoom = GetPrivateProfileIntW(L"view", L"loupe_zoom", 2, f);
	if (m_zoom != 3) m_zoom = 2;
	m_loupeH = GetPrivateProfileIntW(L"view", L"loupe_h", 320, f);
	m_loupeH = (std::min)((std::max)(m_loupeH, 60), 1200);
	m_flipY = GetPrivateProfileIntW(L"view", L"compare_flip_y", 0, f) != 0;
	m_defW = (std::min)((std::max)((int)GetPrivateProfileIntW(L"view", L"img_w", 640, f), 128), 2048);
	m_defH = (std::min)((std::max)((int)GetPrivateProfileIntW(L"view", L"img_h", 640, f), 128), 2048);
	if (m_hWnd) { Layout(m_have ? m_f.w : m_defW, m_have ? m_f.h : m_defH); Invalidate(FALSE); }
}

BOOL CScCompareWnd::CreateCompare(CWnd* owner, ScInterpCallback* const* ppSc, const std::wstring& iniPath)
{
	m_ppSc = ppSc;
	m_ini = iniPath;
	ReloadIni();

	CString cls = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(NULL, IDC_CROSS), NULL, NULL);
	if (!CreateEx(0, cls, kCmpTitle, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
		CRect(40, 40, 400, 400), owner, 0))
		return FALSE;

	CClientDC dc(this);
	int lpy = dc.GetDeviceCaps(LOGPIXELSY);
	m_font.CreateFont(-MulDiv(9, lpy, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, L"Segoe UI");
	CFont* old = dc.SelectObject(&m_font);
	TEXTMETRIC tm; dc.GetTextMetrics(&tm);
	dc.SelectObject(old);
	m_th = tm.tmHeight + 2;
	m_M = MulDiv(8, lpy, 96);

	// кнопка записи серии (то же, что F8 — на случай, если F8 до программы не доходит)
	int bw = MulDiv(220, lpy, 96), bh = m_th + MulDiv(8, lpy, 96);
	m_btnSeries.Create(L"Записать серию (20 кадров)", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(m_M, m_M, m_M + bw, m_M + bh), this, kBtnSeriesId);
	m_btnSeries.SetFont(&m_font);
	// C:\rx 25.11: режим плана (TASK_rfdc_plan_mode.md, исполнение п.1)
	m_btnPlan.Create(m_planRunning ? L"Остановить план" : L"Выполнить план…", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(2 * m_M + bw, m_M, 2 * m_M + 2 * bw, m_M + bh), this, kBtnPlanId);
	m_btnPlan.SetFont(&m_font);
	// C:\rx 25.11: ручная длинная запись входа (ArtUs Studio, шаг 1 п.1.5)
	m_btnRecInput.Create(L"Записать вход 15 с", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(3 * m_M + 2 * bw, m_M, 3 * m_M + 3 * bw, m_M + bh), this, 1003);
	m_btnRecInput.SetFont(&m_font);
	m_headY = m_M + bh + m_M / 2;

	Layout(m_defW, m_defH);
	UpdateTitle();                              // статус постобработки, если уже известен
	return TRUE;
}

void CScCompareWnd::SetSeriesStatus(const wchar_t* s)
{
	m_series = (s ? s : L"");
	UpdateTitle();
}

void CScCompareWnd::SetPostprocStatus(const wchar_t* s)
{
	m_postproc = (s ? s : L"");
	UpdateTitle();
}

void CScCompareWnd::SetMetaStatus(const wchar_t* s)
{
	m_meta = (s ? s : L"");
	UpdateTitle();
}

void CScCompareWnd::SetPlanStatus(const wchar_t* s, bool running)
{
	m_plan = (s ? s : L"");
	if (running != m_planRunning)
	{
		m_planRunning = running;
		if (m_btnPlan.GetSafeHwnd()) m_btnPlan.SetWindowText(running ? L"Остановить план" : L"Выполнить план…");
	}
	UpdateTitle();
}

// заголовок (TASK_rfdc_titles.md): сначала короткая строка «<плотность> | <глубина> мм | лучей N | несовп. M | Постобр.: OK»,
// затем статус серии, затем название окна. Полная строка постобработки — только в главном окне (m_postproc не выводится).
// C:\rx 25.11: если идёт план — первой строка «План <id>: шаг k из N — …» (TASK_rfdc_plan_mode.md п.9)
void CScCompareWnd::UpdateTitle()
{
	if (!m_hWnd) return;
	CString t;
	if (m_planRunning && !m_plan.empty()) { t += m_plan.c_str(); t += L" — "; }
	if (!m_meta.empty()) { t += m_meta.c_str(); t += L" — "; }
	if (!m_series.empty()) { t += m_series.c_str(); t += L" — "; }
	t += kCmpTitle;
	if (!m_usgfw.empty()) { t += L" — "; t += m_usgfw.c_str(); }
	CString old; GetWindowText(old);
	if (old != t) SetWindowText(t);             // раз в секунду — без мигания, если не изменилось
}

void CScCompareWnd::OnRecordSeries()
{
	SetFocus();                                 // чтобы клавиши 2/3/R снова шли окну, а не кнопке
	CWnd* owner = GetOwner();
	LRESULT ok = owner ? owner->SendMessage(WM_MESSAGE_SC_KEY, VK_F8, 0) : 0;   // то же, что F8 в главном окне
	if (!ok)
		SetSeriesStatus(L"запись невозможна: ScInterp не подключён");
}

void CScCompareWnd::OnRecInputButton()
{
	SetFocus();
	CWnd* owner = GetOwner();
	if (owner) owner->PostMessage(WM_MESSAGE_SC_PLAN, 5, 0);
}

void CScCompareWnd::SetUsgfwInfo(const wchar_t* s)
{
	m_usgfw = (s ? s : L"");
	UpdateTitle();
}

void CScCompareWnd::OnPlanButton()
{
	SetFocus();
	CWnd* owner = GetOwner();
	if (owner) owner->PostMessage(WM_MESSAGE_SC_PLAN, m_planRunning ? 3 : 1, 0);
}

// C:\rx 25.11 (ч.0.2): масштаб показа s <= 1 — чтобы окно целиком влезло в рабочую область монитора.
// Буферы (лупа, разница, серии) остаются полноразмерными; уменьшается только картинка панелей.
void CScCompareWnd::Layout(int w, int h)
{
	m_w = w; m_h = h;
	m_panelY = m_headY + m_th + 2;

	MONITORINFO mi{ sizeof(mi) };
	GetMonitorInfo(::MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &mi);
	CRect work(mi.rcWork);
	CRect nc(0, 0, 0, 0);
	::AdjustWindowRectEx(&nc, (DWORD)GetStyle(), FALSE, (DWORD)GetExStyle());
	const int availW = work.Width() - nc.Width(), availH = work.Height() - nc.Height();
	const int fixedH = m_panelY + m_M + (m_th + 2) + m_M;     // всё, кроме панели и лупы

	double sW = (double)(availW - 3 * m_M) / (2.0 * (std::max)(w, 1));
	double s0 = (std::min)(1.0, sW);
	m_loupeHeff = (std::min)(m_loupeH, (std::max)(60, availH - fixedH - (int)std::floor(h * s0)));
	double sH = (double)(availH - fixedH - m_loupeHeff) / (std::max)(h, 1);
	m_disp = (std::min)(1.0, (std::min)(sW, sH));
	if (m_disp < 0.1) m_disp = 0.1;
	m_dw = (std::max)(1, (int)std::floor(w * m_disp + 1e-9));
	m_dh = (std::max)(1, (int)std::floor(h * m_disp + 1e-9));
	if (m_dw >= w && m_dh >= h) { m_dw = w; m_dh = h; m_disp = 1.0; }

	m_loupeLabelY = m_panelY + m_dh + m_M;
	m_loupeY = m_loupeLabelY + m_th + 2;
	int cw = 3 * m_M + 2 * m_dw;
	int ch = m_loupeY + m_loupeHeff + m_M;
	CRect r(0, 0, cw, ch);
	::AdjustWindowRectEx(&r, (DWORD)GetStyle(), FALSE, (DWORD)GetExStyle());
	// не выходить за рабочую область
	CRect wr; GetWindowRect(&wr);
	int nx = wr.left, ny = wr.top;
	if (nx + r.Width() > work.right) nx = work.right - r.Width();
	if (ny + r.Height() > work.bottom) ny = work.bottom - r.Height();
	if (nx < work.left) nx = work.left;
	if (ny < work.top) ny = work.top;
	SetWindowPos(NULL, nx, ny, r.Width(), r.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
	if (m_cx < 0 || m_cx >= m_w) m_cx = m_w / 2;
	if (m_cy < 0 || m_cy >= m_h) m_cy = m_h / 2;
	ScLog(L"Сравнение: кадр %dx%d, показ %.3fx -> панели %dx%d, лупа %d px (loupe_h=%d); окно %dx%d; рабочая область %dx%d",
		w, h, m_disp, m_dw, m_dh, m_loupeHeff, m_loupeH, r.Width(), r.Height(), work.Width(), work.Height());
}

void CScCompareWnd::ShowCompare(bool show)
{
	if (!m_hWnd) return;
	m_shown = show;
	ScInterpCallback* sc = m_ppSc ? *m_ppSc : nullptr;
	if (show)
	{
		ShowWindow(SW_SHOWNOACTIVATE);
		SetTimer(kTimerId, kTimerMs, NULL);
		if (sc) sc->EnableCompare(true);
	}
	else
	{
		KillTimer(kTimerId);
		if (sc) sc->EnableCompare(false);
		ShowWindow(SW_HIDE);
	}
}

void CScCompareWnd::OnClose()
{
	ScWdScope wd_(L"Сравнение: OnClose (крестик — скрыть)");
	ShowCompare(false);                         // крестик — спрятать, не уничтожать
}

void CScCompareWnd::OnTimer(UINT_PTR id)
{
	ScWdScope wd_(L"Сравнение: OnTimer (GetCompareFrame, ComputeDiff)");
	if (id != kTimerId) { CWnd::OnTimer(id); return; }
	ScInterpCallback* sc = m_ppSc ? *m_ppSc : nullptr;
	if (!sc) return;
	sc->EnableCompare(true);                    // колбэк мог быть пересоздан (переподключение датчика)
	if (!sc->GetCompareFrame(m_f, m_lastSeq)) return;
	m_lastSeq = m_f.seq;
	m_have = true;
	if (m_f.w != m_w || m_f.h != m_h) Layout(m_f.w, m_f.h);
	ComputeDiff();
	Invalidate(FALSE);
}

void CScCompareWnd::ComputeDiff()
{
	m_diffValid = false;
	if (m_f.ours.size() != m_f.native.size() || m_f.native.empty()) return;
	long long sum = 0, gt1 = 0; int mx = 0;
	for (int y = 0; y < m_f.h; y++)
	{
		const BYTE* a = m_f.native.data() + (size_t)y * m_f.stride;
		const BYTE* b = m_f.ours.data() + (size_t)y * m_f.stride;
		for (int x = 0; x < m_f.w; x++)
		{
			int d = std::abs((int)b[x] - (int)a[x]);
			sum += d; if (d > mx) mx = d; if (d > 1) gt1++;
		}
	}
	double n = (double)m_f.w * m_f.h;
	m_meanAbs = sum / n; m_maxAbs = mx; m_fracGt1 = gt1 / n; m_diffValid = true;
}

// 8-битный кадр -> экран 1:1, строки DIB выравниваются по 4 байта
void CScCompareWnd::Blit8(HDC hdc, int x, int y, const BYTE* src, int w, int h, int srcStride, bool flip)
{
	int dst = (w + 3) & ~3;
	m_tmp.resize((size_t)dst * h);
	for (int r = 0; r < h; r++)
	{
		int sr = flip ? (h - 1 - r) : r;
		memcpy(m_tmp.data() + (size_t)r * dst, src + (size_t)sr * srcStride, w);
	}
	m_bmi.h.biWidth = w;
	m_bmi.h.biHeight = -h;                      // сверху вниз
	::SetDIBitsToDevice(hdc, x, y, w, h, 0, 0, 0, h, m_tmp.data(), (BITMAPINFO*)&m_bmi, DIB_RGB_COLORS);
}

// C:\rx 25.11: панель с масштабом показа m_disp (< 1 — StretchDIBits с HALFTONE, только для экрана)
void CScCompareWnd::BlitScaled(HDC hdc, int x, int y, const BYTE* src, int w, int h, int srcStride, bool flip)
{
	if (m_dw == w && m_dh == h) { Blit8(hdc, x, y, src, w, h, srcStride, flip); return; }
	int dst = (w + 3) & ~3;
	m_tmp.resize((size_t)dst * h);
	for (int r = 0; r < h; r++)
	{
		int sr = flip ? (h - 1 - r) : r;
		memcpy(m_tmp.data() + (size_t)r * dst, src + (size_t)sr * srcStride, w);
	}
	m_bmi.h.biWidth = w;
	m_bmi.h.biHeight = -h;
	int oldMode = ::SetStretchBltMode(hdc, HALFTONE);
	POINT org; ::SetBrushOrgEx(hdc, 0, 0, &org);
	::StretchDIBits(hdc, x, y, m_dw, m_dh, 0, 0, w, h, m_tmp.data(), (BITMAPINFO*)&m_bmi, DIB_RGB_COLORS, SRCCOPY);
	::SetBrushOrgEx(hdc, org.x, org.y, NULL);
	::SetStretchBltMode(hdc, oldMode);
}

// лупа: участок полноразмерного кадра вокруг (m_cx, m_cy), увеличение повтором пикселей.
// Ширина лупы на экране = ширине панели (m_dw), высота — m_loupeHeff.
void CScCompareWnd::BlitLoupe(HDC hdc, int x, int y, const BYTE* src, int srcStride, bool flip)
{
	int z = m_zoom;
	int sw = (std::min)(m_dw / z, m_w), sh = (std::min)(m_loupeHeff / z, m_h);
	int x0 = (std::min)((std::max)(m_cx - sw / 2, 0), m_w - sw);
	int y0 = (std::min)((std::max)(m_cy - sh / 2, 0), m_h - sh);
	int dw = sw * z, dh = sh * z;
	int dst = (dw + 3) & ~3;
	m_tmp.resize((size_t)dst * dh);
	for (int r = 0; r < dh; r++)
	{
		int vr = y0 + r / z;                    // строка на экране панели
		int sr = flip ? (m_h - 1 - vr) : vr;    // строка в буфере
		const BYTE* s = src + (size_t)sr * srcStride + x0;
		BYTE* d = m_tmp.data() + (size_t)r * dst;
		for (int c = 0; c < dw; c++) d[c] = s[c / z];
	}
	m_bmi.h.biWidth = dw;
	m_bmi.h.biHeight = -dh;
	::SetDIBitsToDevice(hdc, x, y, dw, dh, 0, 0, 0, dh, m_tmp.data(), (BITMAPINFO*)&m_bmi, DIB_RGB_COLORS);
}

BOOL CScCompareWnd::OnEraseBkgnd(CDC*) { return TRUE; }

void CScCompareWnd::OnPaint()
{
	ScWdScope wd_(L"Сравнение: OnPaint");
	CPaintDC pdc(this);
	CRect rc; GetClientRect(&rc);
	CDC dc; dc.CreateCompatibleDC(&pdc);
	CBitmap bmp; bmp.CreateCompatibleBitmap(&pdc, rc.Width(), rc.Height());
	CBitmap* oldBmp = dc.SelectObject(&bmp);
	CFont* oldFont = dc.SelectObject(&m_font);
	dc.FillSolidRect(rc, RGB(60, 60, 60));
	dc.SetBkMode(TRANSPARENT);
	dc.SetTextColor(RGB(230, 230, 230));

	static const wchar_t* modeName[] = { L"штатный (F5)", L"ScInterp-BL: билинейное (F6)", L"ScInterp (F7)" };
	const int xL = m_M, xR = 2 * m_M + m_dw;
	CString s, sc;
	if (m_disp < 1.0) sc.Format(L" | показ %.2f×", m_disp); else sc = L" | показ 1:1";

	if (!m_have)
	{
		CRect r1(xL, m_panelY, xL + m_dw, m_panelY + m_dh), r2(xR, m_panelY, xR + m_dw, m_panelY + m_dh);
		dc.FillSolidRect(r1, RGB(40, 40, 40)); dc.FillSolidRect(r2, RGB(40, 40, 40));
		bool hasSc = m_ppSc && *m_ppSc;
		dc.TextOut(xL, m_headY, hasSc ? L"Нет кадров: идёт ли сканирование B?"
			: (m_noScText.empty() ? L"ScInterp не подключён (нет датчика или Plugin4) — см. sc_interp.log" : m_noScText.c_str()));
	}
	else
	{
		// заголовки
		const wchar_t* src = L"interim (InterimBufferCB)";
		if (m_f.source == SC_SRC_IN_INTERIM) src = L"interim (InInterimBufferCB)";
		else if (m_f.source == SC_SRC_INTERIM_OUT) src = L"interim (InterimOutBufferCB)";
		else if (m_f.source == SC_SRC_OUTPUT8) src = L"output 8 бит (OutputBufferCB)";
		s.Format(L"Штатный %s | кадр %ld | %d x %d%s", src, m_f.frameNo, m_f.w, m_f.h, (LPCWSTR)sc);
		dc.TextOut(xL, m_headY, s);
		if (!m_f.ours.empty())
		{
			CString mn = (m_f.oursMode == SC_LANCZOS3) ? CString(ScKernelShort(m_f.oursKernel)) + L": " + ScKernelName(m_f.oursKernel) + L" (F7)"
				: CString(modeName[(int)m_f.oursMode]);           // C:\rx 25.11: имя ядра F7
			s.Format(L"%s%s%s", (LPCWSTR)mn,
				m_f.liveMode == SC_NATIVE ? L" — расчёт для сравнения, на экран не идёт" : L" — идёт на экран", (LPCWSTR)sc);
		}
		else
			s = L"Interim ScInterp не построен: нет карты, вход не 8 бит или размер не совпал";
		dc.TextOut(xR, m_headY, s);

		// панели (уменьшенные, если окно 1:1 не влезает в экран)
		HDC h = dc.GetSafeHdc();
		BlitScaled(h, xL, m_panelY, m_f.native.data(), m_f.w, m_f.h, m_f.stride, m_flipY);
		if (!m_f.ours.empty())
			BlitScaled(h, xR, m_panelY, m_f.ours.data(), m_f.w, m_f.h, m_f.stride, m_flipY);
		else
			dc.FillSolidRect(xR, m_panelY, m_dw, m_dh, RGB(40, 40, 40));

		// рамка выбранного участка (координаты полноразмерного кадра -> экран панели)
		int z = m_zoom;
		int sw = (std::min)(m_dw / z, m_w), sh = (std::min)(m_loupeHeff / z, m_h);
		int x0 = (std::min)((std::max)(m_cx - sw / 2, 0), m_w - sw);
		int y0 = (std::min)((std::max)(m_cy - sh / 2, 0), m_h - sh);
		if (m_showRect)
		{
			CBrush br(RGB(255, 210, 0));
			int rx0 = (int)std::floor(x0 * m_disp), ry0 = (int)std::floor(y0 * m_disp);
			int rx1 = (int)std::ceil((x0 + sw) * m_disp), ry1 = (int)std::ceil((y0 + sh) * m_disp);
			dc.FrameRect(CRect(xL + rx0, m_panelY + ry0, xL + rx1, m_panelY + ry1), &br);
			dc.FrameRect(CRect(xR + rx0, m_panelY + ry0, xR + rx1, m_panelY + ry1), &br);
		}

		// подпись лупы и разница
		if (m_diffValid)
			s.Format(L"Лупа x%d по полному кадру (клавиши 2/3, колесо; R — рамка; щелчок — участок) | ScInterp − штатный: средн. |d| %.3f, макс %d, |d|>1: %.2f %%",
				z, m_meanAbs, m_maxAbs, m_fracGt1 * 100.0);
		else
			s.Format(L"Лупа x%d по полному кадру (клавиши 2/3, колесо; R — рамка; щелчок — участок)", z);
		dc.TextOut(xL, m_loupeLabelY, s);

		BlitLoupe(h, xL, m_loupeY, m_f.native.data(), m_f.stride, m_flipY);
		if (!m_f.ours.empty())
			BlitLoupe(h, xR, m_loupeY, m_f.ours.data(), m_f.stride, m_flipY);
		else
			dc.FillSolidRect(xR, m_loupeY, m_dw, m_loupeHeff, RGB(40, 40, 40));
	}

	pdc.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(oldFont);
	dc.SelectObject(oldBmp);
}

void CScCompareWnd::PickPoint(CPoint pt)
{
	int xL = m_M, xR = 2 * m_M + m_dw;
	int px = -1;
	if (pt.x >= xL && pt.x < xL + m_dw) px = pt.x - xL;
	else if (pt.x >= xR && pt.x < xR + m_dw) px = pt.x - xR;
	if (px < 0 || pt.y < m_panelY || pt.y >= m_panelY + m_dh) return;
	// экран панели -> полноразмерный кадр
	m_cx = (std::min)((int)(px / m_disp), m_w - 1);
	m_cy = (std::min)((int)((pt.y - m_panelY) / m_disp), m_h - 1);
	Invalidate(FALSE);
}

void CScCompareWnd::OnLButtonDown(UINT, CPoint pt) { SetFocus(); PickPoint(pt); }

void CScCompareWnd::OnMouseMove(UINT nFlags, CPoint pt)
{
	if (nFlags & MK_LBUTTON) PickPoint(pt);
}

BOOL CScCompareWnd::OnMouseWheel(UINT, short, CPoint)
{
	m_zoom = (m_zoom == 2) ? 3 : 2;
	Invalidate(FALSE);
	return TRUE;
}

void CScCompareWnd::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	switch (nChar)
	{
	case '2': case VK_NUMPAD2: m_zoom = 2; Invalidate(FALSE); return;
	case '3': case VK_NUMPAD3: m_zoom = 3; Invalidate(FALSE); return;
	case 'R': m_showRect = !m_showRect; Invalidate(FALSE); return;
	case VK_F2: case VK_F3: case VK_F4: case VK_F5: case VK_F6: case VK_F7: case VK_F8: case VK_F9: case VK_F11: case VK_F12:
		if (GetOwner()) GetOwner()->SendMessage(WM_MESSAGE_SC_KEY, nChar, 0);   // режимы — в главном окне
		return;
	}
	CWnd::OnKeyDown(nChar, nRepCnt, nFlags);
}

// ------------------------------------------------------------------------------------------------
// C:\rx 25.11: CScPlanMsgWnd — крупное сообщение режима плана поверх всех окон

BEGIN_MESSAGE_MAP(CScPlanMsgWnd, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_CLOSE()
	ON_BN_CLICKED(2001, &CScPlanMsgWnd::OnBtn1)
	ON_BN_CLICKED(2002, &CScPlanMsgWnd::OnBtn2)
END_MESSAGE_MAP()

void CScPlanMsgWnd::ShowMsg(CWnd* owner, const std::wstring& title, const std::wstring& text, int kind, COLORREF color)
{
	m_owner = owner; m_text = text; m_kind = kind; m_color = color;
	if (!m_hWnd)
	{
		CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
		if (!CreateEx(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, cls, title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU,
			CRect(100, 100, 900, 500), NULL, 0))
			return;
		CClientDC dc(this);
		int lpy = dc.GetDeviceCaps(LOGPIXELSY);
		m_big.CreateFont(-MulDiv(20, lpy, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		m_small.CreateFont(-MulDiv(12, lpy, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		m_btnH = MulDiv(44, lpy, 96);
		m_b1.Create(L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_DEFPUSHBUTTON, CRect(0, 0, 10, 10), this, 2001);
		m_b2.Create(L"", WS_CHILD | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, 2002);
		m_b1.SetFont(&m_small); m_b2.SetFont(&m_small);
	}
	SetWindowText(title.c_str());
	// размер: 60 % ширины рабочей области, высота по тексту
	MONITORINFO mi{ sizeof(mi) };
	CWnd* ref = owner ? owner : this;
	GetMonitorInfo(::MonitorFromWindow(ref->GetSafeHwnd(), MONITOR_DEFAULTTONEAREST), &mi);
	CRect work(mi.rcWork);
	CClientDC dc(this);
	int lpy = dc.GetDeviceCaps(LOGPIXELSY);
	int M = MulDiv(24, lpy, 96);
	int cw = (std::max)(MulDiv(600, lpy, 96), work.Width() * 6 / 10);
	CRect ncm(0, 0, 0, 0); ::AdjustWindowRectEx(&ncm, (DWORD)GetStyle(), FALSE, (DWORD)GetExStyle());
	if (!m_place.IsRectEmpty()) cw = m_place.Width() - ncm.Width();   // ArtUs Studio шаг 2 п.0: сбоку от изображения, не поверх
	CFont* old = dc.SelectObject(&m_big);
	CRect tr(0, 0, cw - 2 * M, 0);
	dc.DrawText(m_text.c_str(), -1, &tr, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
	dc.SelectObject(old);
	int ch = M + tr.Height() + M + m_btnH + M;
	ch = (std::min)(ch, work.Height() - MulDiv(60, lpy, 96));
	CRect wr(0, 0, cw, ch);
	::AdjustWindowRectEx(&wr, (DWORD)GetStyle(), FALSE, (DWORD)GetExStyle());
	int x = work.left + (work.Width() - wr.Width()) / 2, y = work.top + (work.Height() - wr.Height()) / 3;
	if (!m_place.IsRectEmpty()) { x = m_place.left; y = m_place.top; }
	SetWindowPos(&wndTopMost, x, y, wr.Width(), wr.Height(), SWP_SHOWWINDOW);
	int bw = (std::min)(MulDiv(240, lpy, 96), (cw - 3 * M) / 2);
	if (kind == 0)
	{
		m_b1.SetWindowText(L"Продолжить");
		m_b2.SetWindowText(L"Остановить план");
		m_b1.MoveWindow(cw / 2 - bw - M / 2, ch - M - m_btnH, bw, m_btnH);
		m_b2.MoveWindow(cw / 2 + M / 2, ch - M - m_btnH, bw, m_btnH);
		m_b2.ShowWindow(SW_SHOW);
	}
	else
	{
		m_b1.SetWindowText(L"OK");
		m_b1.MoveWindow((cw - bw) / 2, ch - M - m_btnH, bw, m_btnH);
		m_b2.ShowWindow(SW_HIDE);
	}
	Invalidate();
	SetForegroundWindow();
	m_b1.SetFocus();
}

void CScPlanMsgWnd::HideMsg()
{
	if (m_hWnd) ShowWindow(SW_HIDE);
}

void CScPlanMsgWnd::Send(WPARAM w)
{
	HideMsg();
	if (m_owner && m_owner->GetSafeHwnd()) m_owner->PostMessage(WM_MESSAGE_SC_PLAN, w, 0);
}

void CScPlanMsgWnd::OnBtn1() { Send(m_kind == 0 ? 2 : 4); }
void CScPlanMsgWnd::OnBtn2() { Send(3); }
// крестик: для паузы оператора — не продолжать молча (окно остаётся), для сообщения — как OK
void CScPlanMsgWnd::OnClose() { if (m_kind == 0) { MessageBeep(MB_ICONEXCLAMATION); return; } Send(4); }

void CScPlanMsgWnd::OnPaint()
{
	CPaintDC pdc(this);
	CRect rc; GetClientRect(&rc);
	pdc.FillSolidRect(rc, m_kind == 0 ? RGB(255, 245, 200) : RGB(250, 250, 250));
	CClientDC dc(this);
	int lpy = dc.GetDeviceCaps(LOGPIXELSY);
	int M = MulDiv(24, lpy, 96);
	CFont* old = pdc.SelectObject(&m_big);
	pdc.SetBkMode(TRANSPARENT);
	pdc.SetTextColor(m_color);
	CRect tr(M, M, rc.Width() - M, rc.Height() - M - m_btnH - M / 2);
	pdc.DrawText(m_text.c_str(), -1, &tr, DT_WORDBREAK | DT_NOPREFIX);
	pdc.SelectObject(old);
}

// ------------------------------------------------------------------------------------------------
// C:\rx 25.11: CScScriptWnd — сценарий длинной записи входа (ArtUs Studio, шаг 1 п.1.3)

BEGIN_MESSAGE_MAP(CScScriptWnd, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_CLOSE()
	ON_BN_CLICKED(2101, &CScScriptWnd::OnStop)
END_MESSAGE_MAP()

void CScScriptWnd::ShowScript(CWnd* owner, const std::wstring& title)
{
	m_owner = owner;
	if (!m_hWnd)
	{
		CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
		if (!CreateEx(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, cls, title.c_str(), WS_POPUP | WS_CAPTION, CRect(100, 100, 900, 500), NULL, 0))
			return;
		CClientDC dc(this);
		int lpy = dc.GetDeviceCaps(LOGPIXELSY);
		m_huge.CreateFont(-MulDiv(40, lpy, 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		m_big.CreateFont(-MulDiv(24, lpy, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		m_small.CreateFont(-MulDiv(12, lpy, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		m_btnH = MulDiv(40, lpy, 96);
		m_btn.Create(L"Остановить запись", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, 2101);
		m_btn.SetFont(&m_small);
	}
	SetWindowText(title.c_str());
	MONITORINFO mi{ sizeof(mi) };
	GetMonitorInfo(::MonitorFromWindow(owner ? owner->GetSafeHwnd() : m_hWnd, MONITOR_DEFAULTTONEAREST), &mi);
	CRect work(mi.rcWork);
	CClientDC dc(this);
	int lpy = dc.GetDeviceCaps(LOGPIXELSY);
	int cw = work.Width() * 7 / 10, ch = MulDiv(420, lpy, 96);
	CRect ncm(0, 0, 0, 0); ::AdjustWindowRectEx(&ncm, (DWORD)GetStyle(), FALSE, (DWORD)GetExStyle());
	if (!m_place.IsRectEmpty()) cw = m_place.Width() - ncm.Width();   // ArtUs Studio шаг 2 п.0: сбоку от изображения, не поверх
	CRect wr(0, 0, cw, ch);
	::AdjustWindowRectEx(&wr, (DWORD)GetStyle(), FALSE, (DWORD)GetExStyle());
	int sx = work.left + (work.Width() - wr.Width()) / 2, sy = work.top + (work.Height() - wr.Height()) / 4;
	if (!m_place.IsRectEmpty()) { sx = m_place.left; sy = m_place.top; }
	SetWindowPos(&wndTopMost, sx, sy,
		wr.Width(), wr.Height(), SWP_SHOWWINDOW | SWP_NOACTIVATE);
	int bw = MulDiv(220, lpy, 96), M = MulDiv(16, lpy, 96);
	m_btn.MoveWindow(cw - bw - M, ch - m_btnH - M, bw, m_btnH);
	Invalidate();
}

void CScScriptWnd::Update(const std::wstring& step, const std::wstring& countdown, const std::wstring& info, const std::wstring& next)
{
	if (!m_hWnd) return;
	if (step == m_step && countdown == m_count && info == m_info && next == m_next) return;
	m_step = step; m_count = countdown; m_info = info; m_next = next;
	Invalidate(FALSE);
}

void CScScriptWnd::HideScript() { if (m_hWnd) ShowWindow(SW_HIDE); }

void CScScriptWnd::OnStop() { if (m_owner && m_owner->GetSafeHwnd()) m_owner->PostMessage(WM_MESSAGE_SC_PLAN, 6, 0); }

void CScScriptWnd::OnPaint()
{
	CPaintDC pdc(this);
	CRect rc; GetClientRect(&rc);
	CDC dc; dc.CreateCompatibleDC(&pdc);
	CBitmap bmp; bmp.CreateCompatibleBitmap(&pdc, rc.Width(), rc.Height());
	CBitmap* ob = dc.SelectObject(&bmp);
	dc.FillSolidRect(rc, RGB(255, 245, 200));
	dc.SetBkMode(TRANSPARENT);
	int lpy = pdc.GetDeviceCaps(LOGPIXELSY), M = MulDiv(16, lpy, 96);
	CFont* of = dc.SelectObject(&m_huge);
	dc.SetTextColor(RGB(0, 0, 0));
	CRect r1(M, M, rc.Width() - M, rc.Height() / 2);
	dc.DrawText(m_step.c_str(), -1, &r1, DT_WORDBREAK | DT_NOPREFIX | DT_CENTER);
	dc.SelectObject(&m_big);
	dc.SetTextColor(RGB(180, 0, 0));
	CRect r2(M, rc.Height() / 2, rc.Width() - M, rc.Height() / 2 + MulDiv(50, lpy, 96));
	dc.DrawText(m_count.c_str(), -1, &r2, DT_SINGLELINE | DT_NOPREFIX | DT_CENTER | DT_VCENTER);
	dc.SelectObject(&m_small);
	dc.SetTextColor(RGB(60, 60, 60));
	CRect r3(M, r2.bottom, rc.Width() - M, rc.Height() - m_btnH - M);
	std::wstring lines = m_next.empty() ? m_info : (m_next + L"\n" + m_info);
	dc.DrawText(lines.c_str(), -1, &r3, DT_WORDBREAK | DT_NOPREFIX | DT_CENTER);
	pdc.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(of);
	dc.SelectObject(ob);
}