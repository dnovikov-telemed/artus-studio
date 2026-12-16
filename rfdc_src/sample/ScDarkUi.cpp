// ScDarkUi.cpp - see ScDarkUi.h
#include "stdafx.h"
#include "ScDarkUi.h"
#include <commctrl.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <map>
#include <vector>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")

namespace
{
	const UINT_PTR kId = 0x5CDA;
	const wchar_t* kProp = L"ScDarkUiTheme";       // control whose theme was changed (restored by Remove)
	ScDarkUi::Palette g_p;
	HBRUSH g_bBg = NULL, g_bCtl = NULL;
	bool g_applied = false;
	int g_baseFontH = 0;
	std::map<HFONT, bool> g_bigFont;
	std::map<HWND, int> g_tbSeen; long long g_tbItem[4] = { 0, 0, 0, 0 }; std::map<DWORD, long long> g_tbStage; long long g_tbWhole = 0;
	long long g_nTrackCd = 0, g_nButtonCd = 0, g_nTrackColor = 0, g_nNotify = 0;     // messages seen (diagnostics, Stats())
	struct Counts { int pushTheme = 0, checkTheme = 0, groupClassic = 0, scroll = 0, combo = 0, comboList = 0, edit = 0, list = 0, track = 0, tab = 0, containers = 0; HRESULT dwm = E_FAIL; } g_c;

	void Brushes()
	{
		if (g_bBg) ::DeleteObject(g_bBg);
		if (g_bCtl) ::DeleteObject(g_bCtl);
		g_bBg = ::CreateSolidBrush(g_p.bg); g_bCtl = ::CreateSolidBrush(g_p.ctl);
	}

	bool IsBig(HFONT f)
	{
		if (!f || !g_baseFontH) return false;
		auto it = g_bigFont.find(f);
		if (it != g_bigFont.end()) return it->second;
		LOGFONTW lf{}; ::GetObjectW(f, sizeof(lf), &lf);
		const bool big = std::abs(lf.lfHeight) * 10 >= std::abs(g_baseFontH) * 13;
		g_bigFont[f] = big;
		return big;
	}

	COLORREF Mix(COLORREF a, COLORREF b, int pctB)
	{
		return RGB((GetRValue(a) * (100 - pctB) + GetRValue(b) * pctB) / 100, (GetGValue(a) * (100 - pctB) + GetGValue(b) * pctB) / 100, (GetBValue(a) * (100 - pctB) + GetBValue(b) * pctB) / 100);
	}

	void FrameRc(HDC dc, const RECT& r, COLORREF c)
	{
		HBRUSH b = ::CreateSolidBrush(c); ::FrameRect(dc, &r, b); ::DeleteObject(b);
	}
	void FillRc(HDC dc, const RECT& r, COLORREF c)
	{
		HBRUSH b = ::CreateSolidBrush(c); ::FillRect(dc, &r, b); ::DeleteObject(b);
	}

	// layer 2: trackbar - channel ui_ctl + ui_border frame, thumb ui_accent, ticks ui_border
	LRESULT TrackItem(NMCUSTOMDRAW* cd);
	LRESULT TrackDraw(NMCUSTOMDRAW* cd)
	{
		g_tbSeen[cd->hdr.hwndFrom]++; g_tbStage[cd->dwDrawStage]++;
		if (cd->dwDrawStage == CDDS_ITEMPREPAINT && cd->dwItemSpec <= 3) g_tbItem[cd->dwItemSpec]++;
		if (cd->dwDrawStage == CDDS_PREPAINT)
		{
			// the themed trackbar (comctl32 v6) does not send CDDS_ITEMPREPAINT for its parts (seen: only stage 0x1),
			// so the whole control is drawn here: background, ticks, channel, thumb; the system drawing is skipped
			HWND h = cd->hdr.hwndFrom;
			const bool vert = (::GetWindowLongW(h, GWL_STYLE) & TBS_VERT) != 0;
			RECT cl; ::GetClientRect(h, &cl);
			FillRc(cd->hdc, cl, g_p.bg);
			NMCUSTOMDRAW it = *cd;
			it.dwDrawStage = CDDS_ITEMPREPAINT;
			it.dwItemSpec = TBCD_TICS; it.rc = cl; TrackItem(&it);
			RECT ch{}; ::SendMessageW(h, TBM_GETCHANNELRECT, 0, (LPARAM)&ch);
			if (vert) { RECT q = { ch.top, ch.left, ch.bottom, ch.right }; ch = q; }   // TBM_GETCHANNELRECT gives horizontal coordinates for TBS_VERT
			it.dwItemSpec = TBCD_CHANNEL; it.rc = ch; TrackItem(&it);
			RECT th{}; ::SendMessageW(h, TBM_GETTHUMBRECT, 0, (LPARAM)&th);
			it.dwItemSpec = TBCD_THUMB; it.rc = th; TrackItem(&it);
			g_tbWhole++;
			return CDRF_SKIPDEFAULT;
		}
		if (cd->dwDrawStage != CDDS_ITEMPREPAINT) return CDRF_DODEFAULT;
		return TrackItem(cd);
	}

	LRESULT TrackItem(NMCUSTOMDRAW* cd)
	{
		HWND h = cd->hdr.hwndFrom;
		const LONG st = ::GetWindowLongW(h, GWL_STYLE);
		const bool vert = (st & TBS_VERT) != 0, dis = !::IsWindowEnabled(h);
		HDC dc = cd->hdc;
		switch (cd->dwItemSpec)
		{
		case TBCD_CHANNEL:
		{
			RECT r = cd->rc;
			if (vert && (r.right - r.left) > (r.bottom - r.top)) { RECT q = { r.top, r.left, r.bottom, r.right }; r = q; }
			FillRc(dc, r, g_p.ctl);
			FrameRc(dc, r, g_p.border);
			return CDRF_SKIPDEFAULT;
		}
		case TBCD_THUMB:
		{
			RECT r = cd->rc;
			FillRc(dc, r, dis ? g_p.border : g_p.accent);
			FrameRc(dc, r, dis ? g_p.border : Mix(g_p.accent, g_p.text, 30));
			return CDRF_SKIPDEFAULT;
		}
		case TBCD_TICS:
		{
			if (st & TBS_NOTICKS) return CDRF_SKIPDEFAULT;
			RECT ch{}, th{};
			::SendMessageW(h, TBM_GETCHANNELRECT, 0, (LPARAM)&ch);     // horizontal coordinates even for TBS_VERT
			::SendMessageW(h, TBM_GETTHUMBRECT, 0, (LPARAM)&th);
			const LONG mn = (LONG)::SendMessageW(h, TBM_GETRANGEMIN, 0, 0), mx = (LONG)::SendMessageW(h, TBM_GETRANGEMAX, 0, 0);
			if (mx <= mn) return CDRF_SKIPDEFAULT;
			const int tw = vert ? (th.bottom - th.top) : (th.right - th.left);
			const double a0 = ch.left + tw / 2.0, a1 = ch.right - tw / 2.0;
			std::vector<LONG> vals = { mn, mx };
			const int n = (int)::SendMessageW(h, TBM_GETNUMTICS, 0, 0);
			const DWORD* pt = (const DWORD*)::SendMessageW(h, TBM_GETPTICS, 0, 0);
			for (int i = 0; pt && i < n - 2; i++) vals.push_back((LONG)pt[i]);
			HPEN pen = ::CreatePen(PS_SOLID, 1, g_p.border); HGDIOBJ op = ::SelectObject(dc, pen);
			for (LONG v : vals)
			{
				const int a = (int)(a0 + (a1 - a0) * (v - mn) / (double)(mx - mn) + 0.5);
				auto tick = [&](int c0, int c1)
				{
					if (vert) { ::MoveToEx(dc, c0, a, NULL); ::LineTo(dc, c1, a); }
					else { ::MoveToEx(dc, a, c0, NULL); ::LineTo(dc, a, c1); }
				};
				const RECT& t = th;
				if (vert)
				{
					if ((st & TBS_LEFT) || (st & TBS_BOTH)) tick(t.left - 6, t.left - 2);
					if (!(st & TBS_LEFT) || (st & TBS_BOTH)) tick(t.right + 2, t.right + 6);
				}
				else
				{
					if ((st & TBS_TOP) || (st & TBS_BOTH)) tick(t.top - 6, t.top - 2);
					if (!(st & TBS_TOP) || (st & TBS_BOTH)) tick(t.bottom + 2, t.bottom + 6);
				}
			}
			::SelectObject(dc, op); ::DeleteObject(pen);
			return CDRF_SKIPDEFAULT;
		}
		}
		return CDRF_DODEFAULT;
	}

	// layer 2: push button - ui_ctl, frame ui_border, text ui_text; pressed / focus ui_accent
	LRESULT ButtonDraw(NMCUSTOMDRAW* cd)
	{
		if (cd->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
		HWND h = cd->hdr.hwndFrom;
		const LONG st = ::GetWindowLongW(h, GWL_STYLE);
		if (st & (BS_BITMAP | BS_ICON)) return CDRF_DODEFAULT;
		HDC dc = cd->hdc;
		RECT r = cd->rc;
		const bool pressed = (cd->uItemState & CDIS_SELECTED) != 0, focus = (cd->uItemState & CDIS_FOCUS) != 0;
		const bool hot = (cd->uItemState & CDIS_HOT) != 0, dis = (cd->uItemState & CDIS_DISABLED) != 0 || !::IsWindowEnabled(h);
		FillRc(dc, r, g_p.bg);
		RECT b = r; ::InflateRect(&b, -1, -1);
		FillRc(dc, b, pressed ? g_p.accent : (hot && !dis ? Mix(g_p.ctl, g_p.border, 50) : g_p.ctl));
		FrameRc(dc, b, (pressed || focus) && !dis ? g_p.accent : g_p.border);
		wchar_t t[256] = L""; ::GetWindowTextW(h, t, 256);
		HFONT f = (HFONT)::SendMessageW(h, WM_GETFONT, 0, 0);
		HGDIOBJ of = f ? ::SelectObject(dc, f) : NULL;
		::SetBkMode(dc, TRANSPARENT);
		::SetTextColor(dc, dis ? Mix(g_p.bg, g_p.text, 45) : g_p.text);
		RECT tr = b; ::InflateRect(&tr, -4, -1);
		UINT fl = DT_CENTER | DT_NOPREFIX;
		if (st & BS_MULTILINE)
		{
			RECT m = tr; ::DrawTextW(dc, t, -1, &m, fl | DT_WORDBREAK | DT_CALCRECT);
			const int hgt = m.bottom - m.top; tr.top += ((tr.bottom - tr.top) - hgt) / 2; ::DrawTextW(dc, t, -1, &tr, fl | DT_WORDBREAK);
		}
		else ::DrawTextW(dc, t, -1, &tr, fl | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		if (of) ::SelectObject(dc, of);
		return CDRF_SKIPDEFAULT;
	}

	LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR)
	{
		switch (msg)
		{
		case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: case WM_CTLCOLORDLG:
		{
			HDC dc = (HDC)w;
			{ wchar_t c2[64] = L""; ::GetClassNameW((HWND)l, c2, 64); if (_wcsicmp(c2, TRACKBAR_CLASSW) == 0) g_nTrackColor++; }
			::DefSubclassProc(h, msg, w, l);                 // the program may set its own text colour (e.g. red warning)
			const COLORREF t = ::GetTextColor(dc);
			const bool plain = t == RGB(0, 0, 0) || t == ::GetSysColor(COLOR_WINDOWTEXT) || t == ::GetSysColor(COLOR_BTNTEXT) || t == ::GetSysColor(COLOR_GRAYTEXT);
			COLORREF tc = plain ? g_p.text : ScDarkUi::Mute(t);
			if (msg == WM_CTLCOLORSTATIC && plain && IsBig((HFONT)::SendMessageW((HWND)l, WM_GETFONT, 0, 0))) tc = g_p.value;
			if (t == ::GetSysColor(COLOR_GRAYTEXT) || !::IsWindowEnabled((HWND)l)) tc = Mix(g_p.bg, g_p.text, 55);
			::SetTextColor(dc, tc);
			::SetBkColor(dc, g_p.bg);
			return (LRESULT)g_bBg;
		}
		case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX:
		{
			HDC dc = (HDC)w;
			::DefSubclassProc(h, msg, w, l);
			const COLORREF t = ::GetTextColor(dc);
			const bool plain = t == RGB(0, 0, 0) || t == ::GetSysColor(COLOR_WINDOWTEXT) || t == ::GetSysColor(COLOR_BTNTEXT);
			::SetTextColor(dc, plain ? g_p.text : ScDarkUi::Mute(t));
			::SetBkColor(dc, g_p.ctl);
			return (LRESULT)g_bCtl;
		}
		case WM_ERASEBKGND:
		{
			RECT rc; ::GetClientRect(h, &rc);
			::FillRect((HDC)w, &rc, g_bBg);
			return 1;
		}
		case WM_NOTIFY:
		{
			NMHDR* nh = (NMHDR*)l;
			g_nNotify++;
			if (nh && nh->code == NM_CUSTOMDRAW)
			{
				wchar_t cls[64] = L"";
				::GetClassNameW(nh->hwndFrom, cls, 64);
				if (_wcsicmp(cls, TRACKBAR_CLASSW) == 0) { g_nTrackCd++; return TrackDraw((NMCUSTOMDRAW*)l); }
				if (_wcsicmp(cls, L"Button") == 0)
				{
					const LONG t = ::GetWindowLongW(nh->hwndFrom, GWL_STYLE) & BS_TYPEMASK;
					if (t == BS_PUSHBUTTON || t == BS_DEFPUSHBUTTON) { g_nButtonCd++; return ButtonDraw((NMCUSTOMDRAW*)l); }
				}
			}
			break;
		}
		case WM_NCDESTROY:
			::RemoveWindowSubclass(h, Proc, kId);
			break;
		}
		return ::DefSubclassProc(h, msg, w, l);
	}

	void Theme(HWND h, const wchar_t* name)
	{
		::SetWindowTheme(h, name, name[0] ? NULL : L"");   // "" + "": visual style off (the text colour of WM_CTLCOLORSTATIC is used)
		::SetPropW(h, kProp, (HANDLE)1);
	}

	void Container(HWND h)
	{
		DWORD_PTR d = 0;
		if (::GetWindowSubclass(h, Proc, kId, &d)) return;
		wchar_t cls[64] = L"";
		::GetClassNameW(h, cls, 64);
		if (_wcsicmp(cls, WC_TABCONTROLW) == 0) { Theme(h, L""); g_c.tab++; }   // tab body: classic, pages cover it (tab headers: layer 3, later)
		::SetWindowSubclass(h, Proc, kId, 0);
		g_c.containers++;
	}

	BOOL CALLBACK Child(HWND h, LPARAM)
	{
		wchar_t cls[64] = L"";
		::GetClassNameW(h, cls, 64);
		if (_wcsicmp(cls, L"Button") == 0)
		{
			const LONG t = ::GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK;
			if (t == BS_PUSHBUTTON || t == BS_DEFPUSHBUTTON) { Theme(h, L"DarkMode_Explorer"); g_c.pushTheme++; }
			else if (t == BS_GROUPBOX) { Theme(h, L""); g_c.groupClassic++; }          // themed group box ignores the text colour
			else if (t == BS_CHECKBOX || t == BS_AUTOCHECKBOX || t == BS_RADIOBUTTON || t == BS_AUTORADIOBUTTON || t == BS_3STATE || t == BS_AUTO3STATE)
			{ Theme(h, L"DarkMode_Explorer"); g_c.checkTheme++; }
		}
		else if (_wcsicmp(cls, L"ScrollBar") == 0) { Theme(h, L"DarkMode_Explorer"); g_c.scroll++; }
		else if (_wcsicmp(cls, L"ComboBox") == 0)
		{
			Theme(h, L"DarkMode_CFD"); g_c.combo++;
			COMBOBOXINFO ci{}; ci.cbSize = sizeof(ci);
			if (::GetComboBoxInfo(h, &ci) && ci.hwndList) { Theme(ci.hwndList, L"DarkMode_Explorer"); g_c.comboList++; }
		}
		else if (_wcsicmp(cls, L"Edit") == 0) { Theme(h, L"DarkMode_CFD"); g_c.edit++; }
		else if (_wcsicmp(cls, L"ListBox") == 0 || _wcsicmp(cls, WC_LISTVIEWW) == 0) { Theme(h, L"DarkMode_Explorer"); g_c.list++; }
		else if (_wcsicmp(cls, TRACKBAR_CLASSW) == 0) g_c.track++;
		HWND p = ::GetParent(h);
		if (p) Container(p);
		return TRUE;
	}

	BOOL CALLBACK Undo(HWND h, LPARAM)
	{
		::RemoveWindowSubclass(h, Proc, kId);
		if (::GetPropW(h, kProp)) { ::SetWindowTheme(h, NULL, NULL); ::RemovePropW(h, kProp); }
		wchar_t cls[64] = L""; ::GetClassNameW(h, cls, 64);
		if (_wcsicmp(cls, L"ComboBox") == 0)
		{
			COMBOBOXINFO ci{}; ci.cbSize = sizeof(ci);
			if (::GetComboBoxInfo(h, &ci) && ci.hwndList && ::GetPropW(ci.hwndList, kProp)) { ::SetWindowTheme(ci.hwndList, NULL, NULL); ::RemovePropW(ci.hwndList, kProp); }
		}
		return TRUE;
	}
}

namespace ScDarkUi
{
	void SetPalette(const Palette& p) { g_p = p; Brushes(); }
	const Palette& Pal() { return g_p; }
	COLORREF Bg() { return g_p.bg; }
	COLORREF Text() { return g_p.text; }
	bool Applied() { return g_applied; }

	bool ParseRgb(const wchar_t* s, COLORREF& c)
	{
		int r, g, b;
		if (!s || swscanf_s(s, L"%d,%d,%d", &r, &g, &b) != 3 || r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) return false;
		c = RGB(r, g, b);
		return true;
	}

	// own colour of the program (e.g. red / green "Postprocessing" line): 60 % own colour + 40 % ui_text, brightest channel limited to ui_value
	COLORREF Mute(COLORREF c)
	{
		int r = (GetRValue(c) * 60 + GetRValue(g_p.text) * 40) / 100, g = (GetGValue(c) * 60 + GetGValue(g_p.text) * 40) / 100, b = (GetBValue(c) * 60 + GetBValue(g_p.text) * 40) / 100;
		const int m = (std::max)(r, (std::max)(g, b));
		const int lim = (std::max)((int)GetRValue(g_p.value), (std::max)((int)GetGValue(g_p.value), (int)GetBValue(g_p.value)));
		if (m > lim) { r = r * lim / m; g = g * lim / m; b = b * lim / m; }
		return RGB(r, g, b);
	}

	void Apply(HWND root)
	{
		if (!root || !::IsWindow(root)) return;
		if (!g_bBg) Brushes();
		g_c = Counts();
		HFONT f = (HFONT)::SendMessageW(root, WM_GETFONT, 0, 0);
		if (f) { LOGFONTW lf{}; ::GetObjectW(f, sizeof(lf), &lf); g_baseFontH = lf.lfHeight; }
		g_bigFont.clear();
		const BOOL dark = TRUE;
		g_c.dwm = ::DwmSetWindowAttribute(root, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
		Container(root);
		::EnumChildWindows(root, Child, 0);
		g_applied = true;
		Redraw(root);
	}

	void Remove(HWND root)
	{
		if (!root || !::IsWindow(root)) return;
		const BOOL dark = FALSE;
		::DwmSetWindowAttribute(root, 20, &dark, sizeof(dark));
		Undo(root, 0);
		::EnumChildWindows(root, Undo, 0);
		g_applied = false;
		Redraw(root);
	}

	void Redraw(HWND root)
	{
		if (!root || !::IsWindow(root)) return;
		::SetWindowPos(root, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
		::RedrawWindow(root, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
	}

	std::wstring Stats()
	{
		wchar_t b[400];
		swprintf_s(b, L"messages handled: WM_NOTIFY %lld, NM_CUSTOMDRAW trackbar %lld (%zu trackbars; items tics %lld, thumb %lld, channel %lld), push button %lld; WM_CTLCOLORSTATIC from trackbars %lld",
			g_nNotify, g_nTrackCd, g_tbSeen.size(), g_tbItem[TBCD_TICS], g_tbItem[TBCD_THUMB], g_tbItem[TBCD_CHANNEL], g_nButtonCd, g_nTrackColor);
		std::wstring s = b; swprintf_s(b, L"; trackbars drawn whole at CDDS_PREPAINT %lld; trackbar draw stages:", g_tbWhole); s += b;
		for (auto& kv : g_tbStage) { swprintf_s(b, L" 0x%lX=%lld", kv.first, kv.second); s += b; }
		return s;
	}

	std::wstring Report()
	{
		wchar_t b[700];
		swprintf_s(b, L"title bar DWMWA_USE_IMMERSIVE_DARK_MODE hr=0x%08X; DarkMode_Explorer: %d push buttons, %d check boxes / radio buttons, %d scroll bars, %d list boxes, %d combo drop-down lists; "
			L"DarkMode_CFD: %d combo boxes, %d edit fields; custom draw: %d trackbars, push buttons (above); classic (theme off): %d group boxes, %d tab controls; subclassed containers %d; "
			L"palette bg %d,%d,%d ctl %d,%d,%d border %d,%d,%d text %d,%d,%d value %d,%d,%d accent %d,%d,%d",
			(unsigned)g_c.dwm, g_c.pushTheme, g_c.checkTheme, g_c.scroll, g_c.list, g_c.comboList, g_c.combo, g_c.edit, g_c.track, g_c.groupClassic, g_c.tab, g_c.containers,
			GetRValue(g_p.bg), GetGValue(g_p.bg), GetBValue(g_p.bg), GetRValue(g_p.ctl), GetGValue(g_p.ctl), GetBValue(g_p.ctl), GetRValue(g_p.border), GetGValue(g_p.border), GetBValue(g_p.border),
			GetRValue(g_p.text), GetGValue(g_p.text), GetBValue(g_p.text), GetRValue(g_p.value), GetGValue(g_p.value), GetBValue(g_p.value), GetRValue(g_p.accent), GetGValue(g_p.accent), GetBValue(g_p.accent));
		return b;
	}
}
