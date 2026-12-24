// compound_page_layout.cpp - offline layout check of the Compound tab (CScCompPage), 22.12.2026,
// C:\rx\tasks\running\TASK_artus_studio_compound_panel.md item 4.5. ArtUsStudio.exe is NOT started; no device, no ini.
// The page is created in a popup window of the size of the right panel page (IDD_B_CONTROLS 311 x 433 DLU, font
// "MS Shell Dlg" 8 with DS_SHELLFONT, as the main dialog) at 96 dpi (100 %) and 120 dpi (125 %, CScCompPage::s_testDpi,
// font and page size scaled), dark interface applied (ScDarkUi). Checks:
//   - no two visible child controls overlap; none is clipped by the page rectangle (window rectangles);
//   - texts that do not fit their control (ScDarkUi::ClippedTexts, the same check the program writes to its log);
//   - static helpers: slider position <-> value for every position, presets (built-in, user text round trip, errors).
// Screenshots (PrintWindow) -> <out>\compound_page_96dpi.png, compound_page_120dpi.png, compound_page_96dpi_mean.png.
// Usage: compound_page_layout.exe <out dir>   (exit code 0 - all checks passed)
#include "stdafx.h"
#include "ScCompPage.h"
#include "ScDarkUi.h"
#include <gdiplus.h>
#include <cstdio>
#include <string>
#include <vector>
#pragma comment(lib, "gdiplus.lib")

CWinApp theApp;          // MFC console program (AfxWinInit in wmain)
static FILE* g_out = nullptr;
static int g_fail = 0;
static void Out(const wchar_t* fmt, ...)
{
	wchar_t b[4096];
	va_list a; va_start(a, fmt); vswprintf_s(b, fmt, a); va_end(a);
	fwprintf(stdout, L"%s\n", b);
	if (g_out) fwprintf(g_out, L"%s\n", b);
}
static void Check(bool ok, const wchar_t* what)
{
	if (!ok) g_fail++;
	Out(L"%s: %s", ok ? L"PASS" : L"FAIL", what);
}

static void Pump(int ms)
{
	const DWORD t0 = GetTickCount();
	MSG m;
	while (GetTickCount() - t0 < (DWORD)ms)
	{
		while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
		Sleep(10);
	}
}

static INT_PTR CALLBACK DlgProc(HWND, UINT, WPARAM, LPARAM) { return FALSE; }

// in-memory dialog with the font of the main dialog (DS_SETFONT | DS_FIXEDSYS, "MS Shell Dlg" 8): its font and DLU -> pixels
static HWND MakeFontDialog()
{
	std::vector<WORD> t(64, 0);
	DLGTEMPLATE* d = (DLGTEMPLATE*)t.data();
	d->style = WS_POPUP | DS_SETFONT | DS_FIXEDSYS;
	d->cdit = 0; d->x = 0; d->y = 0; d->cx = 100; d->cy = 100;
	WORD* p = (WORD*)(d + 1);
	*p++ = 0; *p++ = 0; *p++ = 0;      // menu, class, title
	*p++ = 8;                           // point size
	const wchar_t* face = L"MS Shell Dlg";
	while (*face) *p++ = *face++;
	*p++ = 0;
	return CreateDialogIndirectW(GetModuleHandle(NULL), d, NULL, DlgProc);
}

static bool SavePng(HBITMAP bmp, const std::wstring& path)
{
	UINT n = 0, sz = 0;
	Gdiplus::GetImageEncodersSize(&n, &sz);
	if (!sz) return false;
	std::vector<BYTE> buf(sz);
	Gdiplus::ImageCodecInfo* ci = (Gdiplus::ImageCodecInfo*)buf.data();
	Gdiplus::GetImageEncoders(n, sz, ci);
	CLSID png{}; bool found = false;
	for (UINT i = 0; i < n; i++) if (wcscmp(ci[i].MimeType, L"image/png") == 0) { png = ci[i].Clsid; found = true; }
	if (!found) return false;
	Gdiplus::Bitmap b(bmp, NULL);
	return b.Save(path.c_str(), &png, NULL) == Gdiplus::Ok;
}

static std::wstring ClassOf(HWND h) { wchar_t c[64] = L""; GetClassNameW(h, c, 64); return c; }
static std::wstring TextOf(HWND h) { wchar_t t[200] = L""; GetWindowTextW(h, t, 200); std::wstring s = t; for (auto& ch : s) if (ch == L'\n' || ch == L'\r') ch = L' '; if (s.size() > 50) s = s.substr(0, 50) + L"..."; return s; }

struct Shot { int dpi; int rule; const wchar_t* name; };

static void RunOne(const Shot& sh, HFONT dlgFont, const std::wstring& outDir, int baseX96, int baseY96)
{
	Out(L"");
	Out(L"=== %d dpi (%d %%), rule %s ===", sh.dpi, sh.dpi * 100 / 96, AciCompRuleTitle(sh.rule));
	// font of the dialog at this dpi
	LOGFONTW lf{}; GetObjectW(dlgFont, sizeof(lf), &lf);
	lf.lfHeight = MulDiv(lf.lfHeight, sh.dpi, 96);
	CFont font; font.CreateFontIndirectW(&lf);
	// dialog base units of this font (as the system: average width of A..Z a..z, text height)
	int bx, by;
	{
		HDC dc = GetDC(NULL);
		HGDIOBJ o = SelectObject(dc, font.m_hObject);
		TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
		SIZE s; GetTextExtentPoint32W(dc, L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", 52, &s);
		bx = (s.cx / 26 + 1) / 2; by = tm.tmHeight;
		SelectObject(dc, o); ReleaseDC(NULL, dc);
	}
	if (sh.dpi == 96) Out(L"base units computed %d x %d, MapDialogRect %d x %d (DLU 4 x 8)", bx, by, baseX96, baseY96);
	if (sh.dpi == 96) { bx = baseX96; by = baseY96; }
	const int pw = MulDiv(311, bx, 4), ph = MulDiv(433, by, 8);
	Out(L"font %s %d px; page = IDD_B_CONTROLS 311 x 433 DLU = %d x %d px", lf.lfFaceName, -lf.lfHeight, pw, ph);

	// host window (popup, on screen for PrintWindow), page inside
	CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)(COLOR_WINDOW + 1), NULL);
	CWnd host;
	host.CreateEx(WS_EX_TOOLWINDOW, cls, L"compound_page_layout", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, CRect(20, 20, 20 + pw, 20 + ph), NULL, 0);
	CScCompPage::s_testDpi = sh.dpi;
	CScCompPage page;
	page.CreatePage(&host, nullptr, CRect(0, 0, pw, ph), &font);
	AciCompParams p;           // ini defaults of the program: pyramid_db, center, motion comp on
	p.rule = sh.rule; p.gateTarget = ACI_GT_CENTER; p.motionComp = true;
	page.SetValues(p, L"Tracking", false);
	page.SetStatus(L"Angles: -10, 0, +10 (3 per cycle), Corrected | cycle 108 ms | 9.3 outputs/s\n"
		L"Shift: 12.4 mm/s (-1.34 / +0.02 mm per cycle), correlation 0.71 - compensated\n"
		L"Mean m: 0.12 (after the shift)\n"
		L"Compute: 24.6 ms per output (max 31.2; rule 18.3, gate 1.9, motion comp 4.4 ms)\n"
		L"Settings: Corrected, Pyramid dB, target Center, motion comp on, Motion 100 %, Sensitivity 50, Release 3, Smoothing 20, Edges 100, Reflectors 100, Detail 100, show motion off");
	page.ShowWindow(SW_SHOW);
	ScDarkUi::Apply(host.m_hWnd);
	host.RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_ERASE);
	Pump(400);

	// rectangles of the visible children of the page
	CRect pr; page.GetClientRect(&pr);
	struct C { HWND h; CRect r; std::wstring cls, txt; };
	std::vector<C> cs;
	for (HWND h = ::GetWindow(page.m_hWnd, GW_CHILD); h; h = ::GetWindow(h, GW_HWNDNEXT))
	{
		if (!(::GetWindowLong(h, GWL_STYLE) & WS_VISIBLE)) continue;
		CRect r; ::GetWindowRect(h, &r); page.ScreenToClient(&r);
		cs.push_back({ h, r, ClassOf(h), TextOf(h) });
	}
	Out(L"%d visible controls:", (int)cs.size());
	for (const C& c : cs) Out(L"  %-16s %4d,%4d - %4d,%4d  %s", c.cls.c_str(), c.r.left, c.r.top, c.r.right, c.r.bottom, c.txt.c_str());
	int ov = 0, cl = 0;
	for (size_t i = 0; i < cs.size(); i++)
	{
		CRect in; in.IntersectRect(cs[i].r, pr);
		if (in != cs[i].r) { cl++; Out(L"  CLIPPED by the page: %s \"%s\" %d,%d - %d,%d (page %d x %d)", cs[i].cls.c_str(), cs[i].txt.c_str(), cs[i].r.left, cs[i].r.top, cs[i].r.right, cs[i].r.bottom, pr.Width(), pr.Height()); }
		for (size_t j = i + 1; j < cs.size(); j++)
		{
			CRect x;
			if (x.IntersectRect(cs[i].r, cs[j].r))
			{
				ov++;
				Out(L"  OVERLAP: %s \"%s\" and %s \"%s\" (%d x %d px)", cs[i].cls.c_str(), cs[i].txt.c_str(), cs[j].cls.c_str(), cs[j].txt.c_str(), x.Width(), x.Height());
			}
		}
	}
	wchar_t m[200];
	swprintf_s(m, L"%d dpi: no overlapping controls (%d pairs overlap)", sh.dpi, ov); Check(ov == 0, m);
	swprintf_s(m, L"%d dpi: no control clipped by the page (%d clipped)", sh.dpi, cl); Check(cl == 0, m);
	// status line: room left for it
	for (const C& c : cs) if (c.txt.rfind(L"Angles:", 0) == 0) Out(L"  status line height %d px (%d lines of %d px)", c.r.Height(), c.r.Height() / (by ? by : 1), by);
	// texts that do not fit (the program's own check, ScDarkUi::ClippedTexts)
	const std::wstring clip = ScDarkUi::ClippedTexts(page.m_hWnd);
	Out(L"ScDarkUi::ClippedTexts: %s", clip.empty() ? L"(none)" : clip.c_str());
	swprintf_s(m, L"%d dpi: all texts fit their controls", sh.dpi); Check(clip.empty() || clip.rfind(L"0 of ", 0) == 0, m);   // "0 of N texts do not fit ..."
	// enabled state per rule
	{
		int dis = 0;
		for (const C& c : cs) if (c.cls == L"msctls_trackbar32" && !::IsWindowEnabled(c.h)) dis++;
		const int want = sh.rule == ACI_RULE_MEAN ? 4 : sh.rule == ACI_RULE_SDK_PYRAMID ? 3 : 0;
		swprintf_s(m, L"%d dpi, rule %s: %d sliders disabled (expected %d)", sh.dpi, AciCompRuleTitle(sh.rule), dis, want); Check(dis == want, m);
	}
	// screenshot
	{
		CRect wr; host.GetWindowRect(&wr);
		HDC sdc = ::GetDC(NULL);
		HDC mdc = CreateCompatibleDC(sdc);
		HBITMAP bmp = CreateCompatibleBitmap(sdc, wr.Width(), wr.Height());
		HGDIOBJ o = SelectObject(mdc, bmp);
		const BOOL ok = PrintWindow(host.m_hWnd, mdc, 2 /* PW_RENDERFULLCONTENT */);
		SelectObject(mdc, o);
		const std::wstring path = outDir + L"\\" + sh.name;
		const bool saved = ok && SavePng(bmp, path);
		DeleteObject(bmp); DeleteDC(mdc); ::ReleaseDC(NULL, sdc);
		Out(L"screenshot %s: %s", path.c_str(), saved ? L"saved" : L"NOT saved");
		swprintf_s(m, L"%d dpi: screenshot saved", sh.dpi); Check(saved, m);
	}
	page.DestroyWindow();
	host.DestroyWindow();
	CScCompPage::s_testDpi = 0;
}

static void HelperChecks()
{
	Out(L"=== static helpers ===");
	// slider position <-> value, every position
	int bad = 0;
	for (int i = 0; i < CScCompPage::SL_COUNT; i++)
		for (int pos = CScCompPage::SliderMin(i); pos <= CScCompPage::SliderMax(i); pos++)
		{
			AciCompParams p; CScCompPage::SliderApply(p, i, pos);
			if (CScCompPage::SliderPos(p, i) != pos) bad++;
		}
	Check(bad == 0, L"slider position -> value -> position for every position of the 7 sliders");
	{
		AciCompParams p; bool ok = true;
		for (int i = 0; i < CScCompPage::SL_COUNT; i++) ok = ok && CScCompPage::SliderPos(p, i) == CScCompPage::SliderDefault(i);
		Check(ok, L"struct defaults of AciCompParams = slider defaults (100, 50, 3, 20, 100, 100, 100)");
	}
	// built-in presets
	{
		AciCompParams p; p.gateSens = 70; p.pyrSpeckle = 0.4; p.enabled = false;
		CScCompPage::PresetApply(CScCompPage::PRESET_SMOOTH, L"", p, nullptr);
		// 24.12 (TASK_artus_studio_tracking_latency.md, 2): Smooth - Motion 30 %; since 22.12e the presets set the whole set (Sensitivity 50,
		// Smoothing 20), the Compound checkbox is kept
		Check(p.rule == ACI_RULE_PYRAMID_DB && !p.motionComp && p.gateMax == 0.3 && p.geom == ACI_COMP_CORRECTED && p.gateSens == 50 && p.pyrSpeckle == 0.2 && !p.enabled,
			L"Smooth: Pyramid dB, motion comp off, Motion 30 %, Corrected, Sensitivity 50, Smoothing 20; Compound checkbox kept");
		CScCompPage::PresetApply(CScCompPage::PRESET_STEADY, L"", p, nullptr);
		Check(p.rule == ACI_RULE_PYRAMID_DB && !p.motionComp && p.gateMax == 0.0 && p.geom == ACI_COMP_CORRECTED && CScCompPage::PresetFromName(L"sharp") == CScCompPage::PRESET_STEADY,
			L"Steady: Pyramid dB, motion comp off, Motion 0 %, Corrected; ini name sharp read as steady");
		CScCompPage::PresetApply(CScCompPage::PRESET_TRACKING, L"", p, nullptr);
		Check(p.motionComp && p.gateMax == 1.0, L"Tracking: motion comp on, Motion 100 %");
		CScCompPage::PresetApply(CScCompPage::PRESET_SDK_ORIGINAL, L"", p, nullptr);
		Check(p.rule == ACI_RULE_SDK_PYRAMID && p.geom == ACI_COMP_NAIVE && !p.motionComp && p.gateMax == 1.0, L"SDK original: SDK pyramid, Naive, motion comp off, Motion kept");
		Check(CScCompPage::PresetMatches(CScCompPage::PRESET_SDK_ORIGINAL, L"", p) && !CScCompPage::PresetMatches(CScCompPage::PRESET_STEADY, L"", p), L"PresetMatches");
	}
	// user presets: text round trip, empty, errors
	{
		AciCompParams p; p.geom = ACI_COMP_NAIVE; p.rule = ACI_RULE_MEAN; p.gateTarget = ACI_GT_NEWEST; p.motionComp = true; p.gateMax = 0.37;
		p.gateSens = 81; p.gateReleaseCycles = 6; p.pyrSpeckle = 0.33; p.pyrEdge = 0.5; p.pyrSelect = 0.07; p.pyrDetail = 1.45; p.showMotion = true;
		const std::wstring t = CScCompPage::PresetText(p);
		Out(L"user preset text: %s", t.c_str());
		AciCompParams q; std::wstring e;
		const bool ok = CScCompPage::PresetApply(CScCompPage::PRESET_USER1, t, q, &e);
		Check(ok && q == p, L"User preset: PresetText -> PresetApply gives the same settings");
		Check(CScCompPage::PresetMatches(CScCompPage::PRESET_USER2, t, p), L"User preset matches after applying");
		AciCompParams r; std::wstring e2, e3, e4;
		Check(!CScCompPage::PresetApply(CScCompPage::PRESET_USER1, L"  ", r, &e2) && e2 == L"empty", L"empty user preset -> \"empty\"");
		Check(!CScCompPage::PresetApply(CScCompPage::PRESET_USER1, L"rule=pyramid_db;gate_max=2", r, &e3) && r == AciCompParams(), (L"invalid value -> error, nothing changed: " + e3).c_str());
		Check(!CScCompPage::PresetApply(CScCompPage::PRESET_USER1, L"speed=5", r, &e4), (L"unknown key -> error: " + e4).c_str());
	}
	Check(CScCompPage::PresetFromName(L"tracking") == CScCompPage::PRESET_TRACKING && CScCompPage::PresetFromName(L"USER2") == CScCompPage::PRESET_USER2 && CScCompPage::PresetFromName(L"x") < 0, L"preset names");
}

int wmain(int argc, wchar_t** argv)
{
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) { fwprintf(stderr, L"AfxWinInit failed\n"); return 2; }
	const std::wstring outDir = argc > 1 ? argv[1] : L".";
	CreateDirectoryW(outDir.c_str(), NULL);
	_wfopen_s(&g_out, (outDir + L"\\compound_page_layout.txt").c_str(), L"w, ccs=UTF-8");
	Gdiplus::GdiplusStartupInput gi; ULONG_PTR gt = 0;
	Gdiplus::GdiplusStartup(&gt, &gi, NULL);
	INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_WIN95_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
	InitCommonControlsEx(&icc);
	HDC sdc = ::GetDC(NULL); const int sysDpi = GetDeviceCaps(sdc, LOGPIXELSY); ::ReleaseDC(NULL, sdc);
	Out(L"compound_page_layout (TASK_artus_studio_compound_panel.md 4.5): Compound tab offline, ArtUsStudio.exe not started; system dpi seen by this DPI-unaware process: %d (ArtUs Studio is DPI-unaware too: at 125 %% Windows scales its 96 dpi layout)", sysDpi);
	HelperChecks();
	HWND fd = MakeFontDialog();
	if (!fd) { Out(L"FAIL: in-memory dialog not created"); return 2; }
	HFONT dlgFont = (HFONT)::SendMessage(fd, WM_GETFONT, 0, 0);
	RECT du = { 0, 0, 4, 8 }; MapDialogRect(fd, &du);
	const Shot shots[3] = { { 96, ACI_RULE_PYRAMID_DB, L"compound_page_96dpi.png" }, { 120, ACI_RULE_PYRAMID_DB, L"compound_page_120dpi.png" },
	                        { 96, ACI_RULE_MEAN, L"compound_page_96dpi_mean.png" } };
	for (const Shot& s : shots) RunOne(s, dlgFont, outDir, du.right, du.bottom);
	{	// rule SDK pyramid: enabled state only (no screenshot needed, same layout)
		Shot s{ 96, ACI_RULE_SDK_PYRAMID, L"compound_page_96dpi_sdk.png" };
		RunOne(s, dlgFont, outDir, du.right, du.bottom);
	}
	DestroyWindow(fd);
	Gdiplus::GdiplusShutdown(gt);
	Out(L"");
	Out(L"RESULT: %s (%d failed)", g_fail ? L"FAILED" : L"all checks passed", g_fail);
	if (g_out) fclose(g_out);
	return g_fail ? 1 : 0;
}
