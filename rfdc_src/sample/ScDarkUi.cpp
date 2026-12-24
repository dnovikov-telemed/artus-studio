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
	long long g_nCheckCd = 0, g_nGroupPaint = 0, g_nStaticPaint = 0, g_nTabPaint = 0, g_nUpDownPaint = 0;     // 16.12 layer 3
	struct Counts { int pushTheme = 0, checkTheme = 0, groupClassic = 0, scroll = 0, combo = 0, comboList = 0, edit = 0, list = 0, track = 0, tab = 0, containers = 0;
		int groupOwn = 0, statics = 0, tabOwn = 0, upDown = 0; HRESULT dwm = E_FAIL; } g_c;
	const UINT_PTR kIdG = 0x5CDB, kIdS = 0x5CDC, kIdT = 0x5CDD, kIdU = 0x5CDE;     // 16.12 layer 3: group box, static text, tab control, up-down (tab scroll arrows)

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
		const bool checked = (st & BS_PUSHLIKE) && ::SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;     // push-like check box / radio button
		const bool pressed = (cd->uItemState & CDIS_SELECTED) != 0 || checked, focus = (cd->uItemState & CDIS_FOCUS) != 0;
		const bool hot = (cd->uItemState & CDIS_HOT) != 0, dis = (cd->uItemState & CDIS_DISABLED) != 0 || !::IsWindowEnabled(h);
		FillRc(dc, r, g_p.bg);
		RECT b = r; ::InflateRect(&b, -1, -1);
		// 16.12 item 3: a disabled button has the window background (ui_bg), frame ui_border, text ui_text_disabled - an active one is ui_ctl
		FillRc(dc, b, dis ? g_p.bg : pressed ? g_p.accent : (hot ? Mix(g_p.ctl, g_p.border, 50) : g_p.ctl));
		FrameRc(dc, b, (pressed || focus) && !dis ? g_p.accent : g_p.border);
		wchar_t t[256] = L""; ::GetWindowTextW(h, t, 256);
		HFONT f = (HFONT)::SendMessageW(h, WM_GETFONT, 0, 0);
		HGDIOBJ of = f ? ::SelectObject(dc, f) : NULL;
		::SetBkMode(dc, TRANSPARENT);
		::SetTextColor(dc, dis ? g_p.disabled : g_p.text);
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

	int Dpi(HWND h)
	{	// GetDpiForWindow (Windows 10 1607+) taken from user32 at run time (WINVER of the project is older)
		typedef UINT(WINAPI* F)(HWND);
		static F f = (F)::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
		const UINT d = f ? f(h) : 0;
		if (d) return (int)d;
		HDC dc = ::GetDC(h); const int v = dc ? ::GetDeviceCaps(dc, LOGPIXELSY) : 96; if (dc) ::ReleaseDC(h, dc); return v > 0 ? v : 96;
	}

	// text colour of a control as its parent gives it (WM_CTLCOLORSTATIC through Proc: muted own colours, ui_value for big fonts)
	COLORREF ParentText(HWND h, HDC dc, bool dis)
	{
		if (dis) return g_p.disabled;
		HWND p = ::GetParent(h);
		if (!p) return g_p.text;
		::SetTextColor(dc, g_p.text);
		::SendMessageW(p, WM_CTLCOLORSTATIC, (WPARAM)dc, (LPARAM)h);
		return ::GetTextColor(dc);
	}

	// 16.12 layer 3: check box / radio button - field ui_ctl, frame ui_border (hot: ui_accent), mark ui_accent; disabled: field ui_bg,
	// mark and text ui_text_disabled. The whole control is drawn at CDDS_PREPAINT (CDRF_SKIPDEFAULT).
	LRESULT CheckDraw(NMCUSTOMDRAW* cd)
	{
		if (cd->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
		HWND h = cd->hdr.hwndFrom;
		const LONG st = ::GetWindowLongW(h, GWL_STYLE), type = st & BS_TYPEMASK;
		const bool radio = type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON;
		const bool dis = (cd->uItemState & CDIS_DISABLED) != 0 || !::IsWindowEnabled(h), hot = (cd->uItemState & CDIS_HOT) != 0;
		const LRESULT chk = ::SendMessageW(h, BM_GETCHECK, 0, 0);
		HDC dc = cd->hdc;
		RECT r = cd->rc;
		FillRc(dc, r, g_p.bg);
		const int dpi = Dpi(h), s = ::MulDiv(13, dpi, 96), gap = ::MulDiv(5, dpi, 96);
		const bool right = (st & BS_LEFTTEXT) != 0;
		RECT bx;
		bx.left = right ? r.right - s : r.left; bx.right = bx.left + s;
		bx.top = r.top + ((r.bottom - r.top) - s) / 2; bx.bottom = bx.top + s;
		const COLORREF field = dis ? g_p.bg : g_p.ctl, frame = hot && !dis ? g_p.accent : g_p.border, mark = dis ? g_p.disabled : g_p.accent;
		if (radio)
		{
			HBRUSH br = ::CreateSolidBrush(field); HPEN pn = ::CreatePen(PS_SOLID, 1, frame);
			HGDIOBJ ob = ::SelectObject(dc, br), op = ::SelectObject(dc, pn);
			::Ellipse(dc, bx.left, bx.top, bx.right, bx.bottom);
			if (chk == BST_CHECKED)
			{
				HBRUSH bm = ::CreateSolidBrush(mark); ::SelectObject(dc, bm); ::SelectObject(dc, ::GetStockObject(NULL_PEN));
				const int in = (s * 3 + 5) / 10;
				::Ellipse(dc, bx.left + in, bx.top + in, bx.right - in + 1, bx.bottom - in + 1);
				::SelectObject(dc, br); ::DeleteObject(bm);
			}
			::SelectObject(dc, ob); ::SelectObject(dc, op); ::DeleteObject(br); ::DeleteObject(pn);
		}
		else
		{
			FillRc(dc, bx, field);
			FrameRc(dc, bx, frame);
			if (chk == BST_CHECKED)
			{
				HPEN pn = ::CreatePen(PS_SOLID, (std::max)(2, s / 7), mark); HGDIOBJ op = ::SelectObject(dc, pn);
				POINT pt[3] = { { bx.left + s * 22 / 100, bx.top + s * 52 / 100 }, { bx.left + s * 42 / 100, bx.top + s * 72 / 100 }, { bx.left + s * 78 / 100, bx.top + s * 30 / 100 } };
				::Polyline(dc, pt, 3);
				::SelectObject(dc, op); ::DeleteObject(pn);
			}
			else if (chk == BST_INDETERMINATE) { RECT q = bx; ::InflateRect(&q, -s / 4, -s / 4); FillRc(dc, q, mark); }
		}
		wchar_t t[256] = L""; ::GetWindowTextW(h, t, 256);
		HFONT f = (HFONT)::SendMessageW(h, WM_GETFONT, 0, 0);
		HGDIOBJ of = f ? ::SelectObject(dc, f) : NULL;
		::SetBkMode(dc, TRANSPARENT);
		const COLORREF tc = ParentText(h, dc, dis);
		::SetBkMode(dc, TRANSPARENT);
		::SetTextColor(dc, tc);
		RECT tr = r;
		if (right) tr.right = bx.left - gap; else tr.left = bx.right + gap;
		UINT fl = ((st & BS_RIGHT) == BS_RIGHT ? DT_RIGHT : (st & BS_CENTER) == BS_CENTER ? DT_CENTER : DT_LEFT);
		const LRESULT ui = ::SendMessageW(h, WM_QUERYUISTATE, 0, 0);
		if (ui & UISF_HIDEACCEL) fl |= DT_HIDEPREFIX;
		RECT cr = tr;
		if (st & BS_MULTILINE)
		{
			::DrawTextW(dc, t, -1, &cr, fl | DT_WORDBREAK | DT_CALCRECT);
			const int hgt = cr.bottom - cr.top; tr.top += ((tr.bottom - tr.top) - hgt) / 2; tr.bottom = tr.top + hgt;
			::DrawTextW(dc, t, -1, &tr, fl | DT_WORDBREAK);
		}
		else
		{
			::DrawTextW(dc, t, -1, &tr, fl | DT_VCENTER | DT_SINGLELINE);
			::DrawTextW(dc, t, -1, &cr, fl | DT_SINGLELINE | DT_CALCRECT);
			const int hgt = cr.bottom - cr.top; cr.top = tr.top + ((tr.bottom - tr.top) - hgt) / 2; cr.bottom = cr.top + hgt;
		}
		if ((cd->uItemState & CDIS_FOCUS) && !(ui & UISF_HIDEFOCUS) && t[0])
		{
			RECT fr = cr; ::InflateRect(&fr, 1, 0); ::IntersectRect(&fr, &fr, &r);
			::SetTextColor(dc, g_p.text); ::SetBkColor(dc, g_p.bg);
			::DrawFocusRect(dc, &fr);
		}
		if (of) ::SelectObject(dc, of);
		g_nCheckCd++;
		return CDRF_SKIPDEFAULT;
	}

	void NotifyChanged(HWND h) { ::InvalidateRect(h, NULL, TRUE); }

	// 16.12 layer 3: group box - line ui_border, caption ui_text (disabled: ui_text_disabled) on ui_bg.
	// The inside is filled with the parent's background except where sibling controls lie: a parent with WS_CLIPCHILDREN
	// (main window) never paints under the group box, so the old system-look pixels would stay there (seen: white "Scan Mode:", "Cine").
	void GroupPaint(HWND h, HDC dc, bool clipSiblings)
	{
		RECT r; ::GetClientRect(h, &r);
		const int sv = ::SaveDC(dc);
		if (clipSiblings)
		{
			HWND p = ::GetParent(h);
			RECT me; ::GetWindowRect(h, &me);
			for (HWND c = p ? ::GetWindow(p, GW_CHILD) : NULL; c; c = ::GetWindow(c, GW_HWNDNEXT))
			{
				if (c == h || !::IsWindowVisible(c)) continue;
				RECT rc, x; ::GetWindowRect(c, &rc);
				if (!::IntersectRect(&x, &rc, &me)) continue;
				::MapWindowPoints(NULL, h, (POINT*)&x, 2);
				::ExcludeClipRect(dc, x.left, x.top, x.right, x.bottom);
			}
		}
		HBRUSH br = g_bBg;
		HWND p = ::GetParent(h);
		if (p) { HBRUSH b2 = (HBRUSH)::SendMessageW(p, WM_CTLCOLORSTATIC, (WPARAM)dc, (LPARAM)h); if (b2) br = b2; }
		::FillRect(dc, &r, br);
		wchar_t t[256] = L""; ::GetWindowTextW(h, t, 256);
		HFONT f = (HFONT)::SendMessageW(h, WM_GETFONT, 0, 0);
		HGDIOBJ of = f ? ::SelectObject(dc, f) : NULL;
		TEXTMETRICW tm{}; ::GetTextMetricsW(dc, &tm);
		RECT fr = r; fr.top += tm.tmHeight / 2;
		FrameRc(dc, fr, g_p.border);
		if (t[0])
		{
			RECT cr = { r.left + ::MulDiv(8, Dpi(h), 96), r.top, r.right - 2, r.top + tm.tmHeight };
			::DrawTextW(dc, t, -1, &cr, DT_SINGLELINE | DT_CALCRECT);
			RECT bgr = cr; bgr.left -= 2; bgr.right += 2;
			if (bgr.right > r.right - 2) bgr.right = r.right - 2;
			::FillRect(dc, &bgr, br);
			::SetBkMode(dc, TRANSPARENT);
			::SetTextColor(dc, ParentText(h, dc, !::IsWindowEnabled(h)));
			::SetBkMode(dc, TRANSPARENT);
			cr.right = bgr.right;
			::DrawTextW(dc, t, -1, &cr, DT_SINGLELINE | DT_END_ELLIPSIS);
		}
		if (of) ::SelectObject(dc, of);
		::RestoreDC(dc, sv);
		g_nGroupPaint++;
	}

	LRESULT CALLBACK GroupProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR)
	{
		switch (msg)
		{
		case WM_PAINT: { PAINTSTRUCT ps; HDC dc = ::BeginPaint(h, &ps); GroupPaint(h, dc, true); ::EndPaint(h, &ps); return 0; }
		case WM_PRINTCLIENT: GroupPaint(h, (HDC)w, true); return 0;
		case WM_ERASEBKGND: return 1;
		case WM_SETTEXT: case WM_ENABLE: case WM_UPDATEUISTATE: case BM_SETSTATE: case BM_SETSTYLE:
		{
			const LRESULT res = ::DefSubclassProc(h, msg, w, l);     // the button paints directly here: repaint with the palette
			NotifyChanged(h);
			return res;
		}
		case WM_NCDESTROY: ::RemoveWindowSubclass(h, GroupProc, id); break;
		}
		return ::DefSubclassProc(h, msg, w, l);
	}

	// 16.12 item 3: disabled static text in ui_text_disabled (the system draws it in its own gray whatever WM_CTLCOLORSTATIC says)
	void StaticPaintDisabled(HWND h, HDC dc)
	{
		RECT r; ::GetClientRect(h, &r);
		const LONG st = ::GetWindowLongW(h, GWL_STYLE), type = st & SS_TYPEMASK;
		HBRUSH br = g_bBg;
		HWND p = ::GetParent(h);
		if (p) { HBRUSH b2 = (HBRUSH)::SendMessageW(p, WM_CTLCOLORSTATIC, (WPARAM)dc, (LPARAM)h); if (b2) br = b2; }
		::FillRect(dc, &r, br);
		wchar_t t[1024] = L""; ::GetWindowTextW(h, t, 1024);
		HFONT f = (HFONT)::SendMessageW(h, WM_GETFONT, 0, 0);
		HGDIOBJ of = f ? ::SelectObject(dc, f) : NULL;
		UINT fl = DT_EXPANDTABS;
		if (type == SS_CENTER) fl |= DT_CENTER | DT_WORDBREAK;
		else if (type == SS_RIGHT) fl |= DT_RIGHT | DT_WORDBREAK;
		else if (type == SS_LEFT) fl |= DT_WORDBREAK;
		else fl |= DT_SINGLELINE;                       // SS_SIMPLE, SS_LEFTNOWORDWRAP
		if (st & SS_NOPREFIX) fl |= DT_NOPREFIX;
		if (st & SS_CENTERIMAGE) { fl |= DT_VCENTER | DT_SINGLELINE; fl &= ~DT_WORDBREAK; }
		const LONG ell = st & SS_ELLIPSISMASK;
		if (ell == SS_ENDELLIPSIS) fl |= DT_END_ELLIPSIS; else if (ell == SS_PATHELLIPSIS) fl |= DT_PATH_ELLIPSIS; else if (ell == SS_WORDELLIPSIS) fl |= DT_WORD_ELLIPSIS;
		::SetBkMode(dc, TRANSPARENT);
		::SetTextColor(dc, g_p.disabled);
		::DrawTextW(dc, t, -1, &r, fl);
		if (of) ::SelectObject(dc, of);
		g_nStaticPaint++;
	}

	bool IsTextStatic(HWND h)
	{
		const LONG type = ::GetWindowLongW(h, GWL_STYLE) & SS_TYPEMASK;
		return type == SS_LEFT || type == SS_CENTER || type == SS_RIGHT || type == SS_SIMPLE || type == SS_LEFTNOWORDWRAP;
	}

	LRESULT CALLBACK StaticProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR)
	{
		switch (msg)
		{
		case WM_PAINT:
			if (!::IsWindowEnabled(h) && IsTextStatic(h))
			{
				PAINTSTRUCT ps; HDC dc = ::BeginPaint(h, &ps);
				StaticPaintDisabled(h, dc);
				::EndPaint(h, &ps);
				return 0;
			}
			break;
		case WM_PRINTCLIENT:
			if (!::IsWindowEnabled(h) && IsTextStatic(h)) { StaticPaintDisabled(h, (HDC)w); return 0; }
			break;
		case WM_ENABLE: { const LRESULT res = ::DefSubclassProc(h, msg, w, l); NotifyChanged(h); return res; }
		case WM_NCDESTROY: ::RemoveWindowSubclass(h, StaticProc, id); break;
		}
		return ::DefSubclassProc(h, msg, w, l);
	}

	// 16.12 layer 3: tab control - strip ui_bg, tab ui_ctl with ui_border frame, selected tab ui_ctl with an ui_accent bar, text ui_text;
	// body frame ui_border. Child windows (pages, scroll arrows) are excluded from the painting.
	void TabPaint(HWND h, HDC dc)
	{
		RECT cl; ::GetClientRect(h, &cl);
		for (HWND c = ::GetWindow(h, GW_CHILD); c; c = ::GetWindow(c, GW_HWNDNEXT))
		{
			if (!::IsWindowVisible(c)) continue;
			RECT rc; ::GetWindowRect(c, &rc); ::MapWindowPoints(NULL, h, (POINT*)&rc, 2);
			::ExcludeClipRect(dc, rc.left, rc.top, rc.right, rc.bottom);
		}
		FillRc(dc, cl, g_p.bg);
		const LONG st = ::GetWindowLongW(h, GWL_STYLE);
		const bool bottom = (st & TCS_BOTTOM) != 0;
		RECT body = cl; ::SendMessageW(h, TCM_ADJUSTRECT, FALSE, (LPARAM)&body);
		RECT bf = body; ::InflateRect(&bf, 2, 2); ::IntersectRect(&bf, &bf, &cl);
		FrameRc(dc, bf, g_p.border);
		HFONT f = (HFONT)::SendMessageW(h, WM_GETFONT, 0, 0);
		HGDIOBJ of = f ? ::SelectObject(dc, f) : NULL;
		::SetBkMode(dc, TRANSPARENT);
		const int n = (int)::SendMessageW(h, TCM_GETITEMCOUNT, 0, 0), sel = (int)::SendMessageW(h, TCM_GETCURSEL, 0, 0);
		const int bar = (std::max)(2, ::MulDiv(3, Dpi(h), 96));
		for (int i = 0; i < n; i++)
		{
			RECT r{}; if (!::SendMessageW(h, TCM_GETITEMRECT, i, (LPARAM)&r)) continue;
			if (r.right <= cl.left || r.left >= cl.right) continue;
			const bool s = i == sel;
			if (s) { if (bottom) r.bottom += 2; else r.top -= 2; }
			FillRc(dc, r, s ? Mix(g_p.ctl, g_p.border, 40) : g_p.ctl);
			FrameRc(dc, r, g_p.border);
			if (s) { RECT a = r; if (bottom) a.top = a.bottom - bar; else a.bottom = a.top + bar; FillRc(dc, a, g_p.accent); }
			wchar_t t[128] = L""; TCITEMW it{}; it.mask = TCIF_TEXT; it.pszText = t; it.cchTextMax = 128;
			::SendMessageW(h, TCM_GETITEMW, i, (LPARAM)&it);
			::SetTextColor(dc, s ? g_p.value : g_p.text);
			RECT tr = r; if (s) { if (bottom) tr.bottom -= bar; else tr.top += bar; }
			::DrawTextW(dc, t, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
		}
		if (of) ::SelectObject(dc, of);
		g_nTabPaint++;
	}

	LRESULT CALLBACK TabProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR)
	{
		switch (msg)
		{
		case WM_PAINT: { PAINTSTRUCT ps; HDC dc = ::BeginPaint(h, &ps); TabPaint(h, dc); ::EndPaint(h, &ps); return 0; }
		case WM_PRINTCLIENT: TabPaint(h, (HDC)w); return 0;
		case WM_ERASEBKGND: return 1;
		case WM_NCDESTROY: ::RemoveWindowSubclass(h, TabProc, id); break;
		}
		return ::DefSubclassProc(h, msg, w, l);
	}

	// 16.12 layer 3: up-down control (tab scroll arrows) - two buttons ui_ctl, frame ui_border, arrows ui_text (disabled ui_text_disabled)
	void UpDownPaint(HWND h, HDC dc)
	{
		RECT r; ::GetClientRect(h, &r);
		const bool horz = (::GetWindowLongW(h, GWL_STYLE) & UDS_HORZ) != 0, dis = !::IsWindowEnabled(h);
		FillRc(dc, r, g_p.bg);
		RECT a = r, b = r;
		if (horz) { a.right = (r.left + r.right) / 2; b.left = a.right; } else { a.bottom = (r.top + r.bottom) / 2; b.top = a.bottom; }
		int lo = 0, hi = 0; ::SendMessageW(h, UDM_GETRANGE32, (WPARAM)&lo, (LPARAM)&hi);
		const int pos = (int)::SendMessageW(h, UDM_GETPOS32, 0, 0);
		for (int k = 0; k < 2; k++)
		{
			RECT q = k ? b : a;
			const bool can = !dis && (k == 0 ? pos > (std::min)(lo, hi) : pos < (std::max)(lo, hi));
			FillRc(dc, q, can ? g_p.ctl : g_p.bg);
			FrameRc(dc, q, g_p.border);
			const int cx = (q.left + q.right) / 2, cy = (q.top + q.bottom) / 2, d = (int)(std::max)(2L, (std::min)(q.right - q.left, q.bottom - q.top) / 5);
			POINT p[3];
			if (horz)
			{
				if (k == 0) { p[0] = { cx + d / 2, cy - d }; p[1] = { cx + d / 2, cy + d }; p[2] = { cx - d, cy }; }      // left
				else { p[0] = { cx - d / 2, cy - d }; p[1] = { cx - d / 2, cy + d }; p[2] = { cx + d, cy }; }            // right
			}
			else
			{
				if (k == 0) { p[0] = { cx - d, cy + d / 2 }; p[1] = { cx + d, cy + d / 2 }; p[2] = { cx, cy - d }; }      // up
				else { p[0] = { cx - d, cy - d / 2 }; p[1] = { cx + d, cy - d / 2 }; p[2] = { cx, cy + d }; }            // down
			}
			const COLORREF ac = can ? g_p.text : g_p.disabled;
			HBRUSH br = ::CreateSolidBrush(ac); HPEN pn = ::CreatePen(PS_SOLID, 1, ac);
			HGDIOBJ ob = ::SelectObject(dc, br), op = ::SelectObject(dc, pn);
			::Polygon(dc, p, 3);
			::SelectObject(dc, ob); ::SelectObject(dc, op); ::DeleteObject(br); ::DeleteObject(pn);
		}
		g_nUpDownPaint++;
	}

	LRESULT CALLBACK UpDownProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR)
	{
		switch (msg)
		{
		case WM_PAINT: { PAINTSTRUCT ps; HDC dc = ::BeginPaint(h, &ps); UpDownPaint(h, dc); ::EndPaint(h, &ps); return 0; }
		case WM_PRINTCLIENT: UpDownPaint(h, (HDC)w); return 0;
		case WM_ERASEBKGND: return 1;
		case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_ENABLE: case UDM_SETPOS32: case UDM_SETPOS: case UDM_SETRANGE32: case UDM_SETRANGE:
		{ const LRESULT res = ::DefSubclassProc(h, msg, w, l); NotifyChanged(h); return res; }
		case WM_NCDESTROY: ::RemoveWindowSubclass(h, UpDownProc, id); break;
		}
		return ::DefSubclassProc(h, msg, w, l);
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
			COLORREF tc = plain ? g_p.text : (t == g_p.warn || t == g_p.error) ? t : ScDarkUi::Mute(t);   // 24.12c: message line colours as they are
			if (msg == WM_CTLCOLORSTATIC && plain && IsBig((HFONT)::SendMessageW((HWND)l, WM_GETFONT, 0, 0))) tc = g_p.value;
			if (t == ::GetSysColor(COLOR_GRAYTEXT) || !::IsWindowEnabled((HWND)l)) tc = g_p.disabled;     // 16.12 item 3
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
					const LONG bs = ::GetWindowLongW(nh->hwndFrom, GWL_STYLE), t = bs & BS_TYPEMASK;
					if (t == BS_PUSHBUTTON || t == BS_DEFPUSHBUTTON) { g_nButtonCd++; return ButtonDraw((NMCUSTOMDRAW*)l); }
					const bool chk = t == BS_CHECKBOX || t == BS_AUTOCHECKBOX || t == BS_RADIOBUTTON || t == BS_AUTORADIOBUTTON || t == BS_3STATE || t == BS_AUTO3STATE;
					if (chk && (bs & BS_PUSHLIKE)) { g_nButtonCd++; return ButtonDraw((NMCUSTOMDRAW*)l); }
					if (chk && !(bs & (BS_BITMAP | BS_ICON))) return CheckDraw((NMCUSTOMDRAW*)l);     // 16.12 layer 3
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
		if (_wcsicmp(cls, WC_TABCONTROLW) == 0)
		{
			Theme(h, L""); g_c.tab++;
			::SetWindowSubclass(h, TabProc, kIdT, 0); g_c.tabOwn++;               // 16.12 layer 3: own tab headers
		}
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
			else if (t == BS_GROUPBOX)
			{
				Theme(h, L""); g_c.groupClassic++;                                        // themed group box ignores the text colour
				::SetWindowSubclass(h, GroupProc, kIdG, 0); g_c.groupOwn++;               // 16.12 layer 3: own frame and caption
			}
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
		else if (_wcsicmp(cls, L"Static") == 0 && IsTextStatic(h)) { ::SetWindowSubclass(h, StaticProc, kIdS, 0); g_c.statics++; }     // 16.12 item 3: disabled text
		else if (_wcsicmp(cls, UPDOWN_CLASSW) == 0) { ::SetWindowSubclass(h, UpDownProc, kIdU, 0); g_c.upDown++; }                      // 16.12 layer 3: tab scroll arrows
		HWND p = ::GetParent(h);
		if (p) Container(p);
		return TRUE;
	}

	BOOL CALLBACK Undo(HWND h, LPARAM)
	{
		::RemoveWindowSubclass(h, Proc, kId);
		::RemoveWindowSubclass(h, GroupProc, kIdG); ::RemoveWindowSubclass(h, StaticProc, kIdS);
		::RemoveWindowSubclass(h, TabProc, kIdT); ::RemoveWindowSubclass(h, UpDownProc, kIdU);
		if (::GetPropW(h, kProp)) { ::SetWindowTheme(h, NULL, NULL); ::RemovePropW(h, kProp); }
		wchar_t cls[64] = L""; ::GetClassNameW(h, cls, 64);
		if (_wcsicmp(cls, L"ComboBox") == 0)
		{
			COMBOBOXINFO ci{}; ci.cbSize = sizeof(ci);
			if (::GetComboBoxInfo(h, &ci) && ci.hwndList && ::GetPropW(ci.hwndList, kProp)) { ::SetWindowTheme(ci.hwndList, NULL, NULL); ::RemovePropW(ci.hwndList, kProp); }
		}
		return TRUE;
	}

	// 16.12 item 4: texts that do not fit their control (measured with the control's own font, any dark_ui)
	struct ClipCtx { std::wstring out; int n = 0, checked = 0; HWND root = NULL; };
	BOOL CALLBACK ClipOne(HWND h, LPARAM lp)
	{
		ClipCtx& c = *(ClipCtx*)lp;
		wchar_t cls[64] = L""; ::GetClassNameW(h, cls, 64);
		const LONG st = ::GetWindowLongW(h, GWL_STYLE);
		enum { NONE, STAT, CHECK, PUSH, GROUP } kind = NONE;
		if (_wcsicmp(cls, L"Static") == 0 && IsTextStatic(h)) kind = STAT;
		else if (_wcsicmp(cls, L"Button") == 0)
		{
			const LONG ty = st & BS_TYPEMASK;
			if (st & (BS_BITMAP | BS_ICON)) kind = NONE;
			else if (ty == BS_GROUPBOX) kind = GROUP;
			else if (ty == BS_PUSHBUTTON || ty == BS_DEFPUSHBUTTON || (st & BS_PUSHLIKE)) kind = PUSH;
			else if (ty == BS_CHECKBOX || ty == BS_AUTOCHECKBOX || ty == BS_RADIOBUTTON || ty == BS_AUTORADIOBUTTON || ty == BS_3STATE || ty == BS_AUTO3STATE) kind = CHECK;
		}
		if (kind == NONE) return TRUE;
		wchar_t t[512] = L""; ::GetWindowTextW(h, t, 512);
		if (!t[0]) return TRUE;
		RECT r; ::GetClientRect(h, &r);
		const int w = r.right - r.left, hgt = r.bottom - r.top;
		if (w <= 0 || hgt <= 0) return TRUE;
		HDC dc = ::GetDC(h);
		HFONT f = (HFONT)::SendMessageW(h, WM_GETFONT, 0, 0);
		HGDIOBJ of = f ? ::SelectObject(dc, f) : NULL;
		const int dpi = Dpi(h);
		int avail = w;
		if (kind == CHECK) avail = w - ::MulDiv(13 + 5, dpi, 96);
		else if (kind == PUSH) avail = w - ::MulDiv(8, dpi, 96);
		else if (kind == GROUP) avail = w - ::MulDiv(8 + 4, dpi, 96);
		const bool wrap = (kind == STAT && ((st & SS_TYPEMASK) == SS_LEFT || (st & SS_TYPEMASK) == SS_CENTER || (st & SS_TYPEMASK) == SS_RIGHT) && !(st & SS_CENTERIMAGE))
			|| ((kind == CHECK || kind == PUSH) && (st & BS_MULTILINE));
		const UINT pre = (kind == STAT && (st & SS_NOPREFIX)) ? DT_NOPREFIX : 0;
		RECT one = { 0, 0, 30000, 0 }; ::DrawTextW(dc, t, -1, &one, DT_SINGLELINE | DT_CALCRECT | pre);
		const int need = one.right;
		bool clipped = false; wchar_t why[160] = L"";
		if (wrap)
		{
			RECT m = { 0, 0, (std::max)(1, avail), 0 }; ::DrawTextW(dc, t, -1, &m, DT_WORDBREAK | DT_EXPANDTABS | DT_CALCRECT | pre);
			if (m.bottom > hgt + 1) { clipped = true; swprintf_s(why, L"wraps to %d px height in %d px (text %d px wide, room %d px)", (int)m.bottom, hgt, need, avail); }
			else if (m.right > avail + 1) { clipped = true; swprintf_s(why, L"word wider than the control: %d > %d px", (int)m.right, avail); }
		}
		else if (need > avail + 1) { clipped = true; swprintf_s(why, L"text %d px, room %d px", need, avail); }
		if (of) ::SelectObject(dc, of);
		::ReleaseDC(h, dc);
		c.checked++;
		if (clipped)
		{
			// tab page of the control: its top-level ancestor below the root that is a child of a tab control's parent
			HWND page = ::GetParent(h);
			wchar_t pt[96] = L""; if (page && page != c.root) ::GetWindowTextW(page, pt, 96);
			wchar_t b[900];
			swprintf_s(b, L"\n  id %d (%s, parent \"%s\" id %d): \"%s\" - %s", ::GetDlgCtrlID(h), kind == STAT ? L"static" : kind == CHECK ? L"check/radio" : kind == PUSH ? L"button" : L"group",
				pt, page ? ::GetDlgCtrlID(page) : 0, t, why);
			c.out += b; c.n++;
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

	std::wstring ClippedTexts(HWND root)
	{
		ClipCtx c; c.root = root;
		::EnumChildWindows(root, ClipOne, (LPARAM)&c);
		wchar_t b[96]; swprintf_s(b, L"%d of %d texts do not fit their control", c.n, c.checked);
		return b + c.out;
	}

	std::wstring Stats()
	{
		wchar_t b[400];
		swprintf_s(b, L"messages handled: WM_NOTIFY %lld, NM_CUSTOMDRAW trackbar %lld (%zu trackbars; items tics %lld, thumb %lld, channel %lld), push button %lld; WM_CTLCOLORSTATIC from trackbars %lld",
			g_nNotify, g_nTrackCd, g_tbSeen.size(), g_tbItem[TBCD_TICS], g_tbItem[TBCD_THUMB], g_tbItem[TBCD_CHANNEL], g_nButtonCd, g_nTrackColor);
		std::wstring s = b; swprintf_s(b, L"; check boxes / radio buttons drawn %lld; group boxes painted %lld; disabled static texts painted %lld; tab controls painted %lld; up-down painted %lld",
			g_nCheckCd, g_nGroupPaint, g_nStaticPaint, g_nTabPaint, g_nUpDownPaint); s += b;
		swprintf_s(b, L"; trackbars drawn whole at CDDS_PREPAINT %lld; trackbar draw stages:", g_tbWhole); s += b;
		for (auto& kv : g_tbStage) { swprintf_s(b, L" 0x%lX=%lld", kv.first, kv.second); s += b; }
		return s;
	}

	std::wstring Report()
	{
		wchar_t b[1000];
		swprintf_s(b, L"title bar DWMWA_USE_IMMERSIVE_DARK_MODE hr=0x%08X; DarkMode_Explorer: %d push buttons, %d check boxes / radio buttons, %d scroll bars, %d list boxes, %d combo drop-down lists; "
			L"DarkMode_CFD: %d combo boxes, %d edit fields; custom draw: %d trackbars, push buttons (above); classic (theme off): %d group boxes, %d tab controls; subclassed containers %d; "
			L"layer 3 (own painting): %d group boxes, %d tab controls, %d up-down, %d static texts (disabled state), check boxes / radio buttons by NM_CUSTOMDRAW; "
			L"palette bg %d,%d,%d ctl %d,%d,%d border %d,%d,%d text %d,%d,%d value %d,%d,%d accent %d,%d,%d text_disabled %d,%d,%d",
			(unsigned)g_c.dwm, g_c.pushTheme, g_c.checkTheme, g_c.scroll, g_c.list, g_c.comboList, g_c.combo, g_c.edit, g_c.track, g_c.groupClassic, g_c.tab, g_c.containers,
			g_c.groupOwn, g_c.tabOwn, g_c.upDown, g_c.statics,
			GetRValue(g_p.bg), GetGValue(g_p.bg), GetBValue(g_p.bg), GetRValue(g_p.ctl), GetGValue(g_p.ctl), GetBValue(g_p.ctl), GetRValue(g_p.border), GetGValue(g_p.border), GetBValue(g_p.border),
			GetRValue(g_p.text), GetGValue(g_p.text), GetBValue(g_p.text), GetRValue(g_p.value), GetGValue(g_p.value), GetBValue(g_p.value), GetRValue(g_p.accent), GetGValue(g_p.accent), GetBValue(g_p.accent),
			GetRValue(g_p.disabled), GetGValue(g_p.disabled), GetBValue(g_p.disabled));
		return b;
	}
}
