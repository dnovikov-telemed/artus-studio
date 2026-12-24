// ScDarkUi.h - dark interface of ArtUs Studio. 15.12b: C:\rx\TASK_artus_studio_fa_lcc2_ui.md p.5; 15.12d: C:\rx\TASK_artus_studio_ini_fa_rate_ui.md part B
// (muted dark interface, layers 1-2). ini [display] dark_ui=1; palette ui_bg, ui_ctl, ui_border, ui_text, ui_value, ui_accent ("R,G,B"; F9 reloads).
// The image itself and the gray map are not touched (only window, tab pages and controls).
// Method:
//   - window subclass (SetWindowSubclass) of every window that has child windows: WM_CTLCOLOR* -> palette brushes and text
//     (a colour set by the program itself, e.g. the red / green "Postprocessing" line, is kept but muted towards ui_text);
//     static text with a large font (Gain, DR, TGC, Detail DR values) -> ui_value; WM_ERASEBKGND -> ui_bg;
//   - layer 1: dark title bar (DwmSetWindowAttribute DWMWA_USE_IMMERSIVE_DARK_MODE = 20); SetWindowTheme "DarkMode_Explorer" for
//     push buttons, check boxes, radio buttons, scroll bars, list boxes; "DarkMode_CFD" for combo boxes and edit fields;
//     drop-down lists of combo boxes coloured through WM_CTLCOLORLISTBOX;
//   - layer 2: NM_CUSTOMDRAW (no owner-draw): trackbars - channel ui_ctl with ui_border frame, thumb ui_accent, ticks ui_border;
//     push buttons - ui_ctl, frame ui_border, text ui_text; pressed / focus ui_accent.
//   - layer 3 (16.12, C:\rx\TASK_artus_studio_rfwin_ui3.md): check boxes / radio buttons by NM_CUSTOMDRAW (field ui_ctl, frame ui_border,
//     mark ui_accent); own WM_PAINT (window subclass) for group boxes (line ui_border, caption ui_text on ui_bg), tab controls
//     (strip ui_bg, tab ui_ctl, selected tab with an ui_accent bar) and their scroll arrows (up-down);
//   - disabled controls (16.12 item 3): text ui_text_disabled (ini ui_text_disabled); disabled push buttons ui_bg + ui_border frame
//     (active ones ui_ctl); disabled static texts painted by the subclass (the system ignores the text colour for them).
// Remove(): dark_ui=0 at run time (F9) - subclasses, themes and title bar back to the system look.
#pragma once
#include <windows.h>
#include <string>

namespace ScDarkUi
{
	struct Palette
	{
		COLORREF bg = RGB(37, 37, 38), ctl = RGB(51, 51, 55), border = RGB(63, 63, 70);
		COLORREF text = RGB(200, 200, 200), value = RGB(215, 215, 215), accent = RGB(90, 120, 150);
		COLORREF disabled = RGB(130, 130, 135);     // 16.12: ui_text_disabled
		COLORREF warn = RGB(222, 168, 72), error = RGB(232, 96, 86);   // 24.12c: ui_warn, ui_error - message line (warnings / recording, errors); not muted
		bool operator==(const Palette& o) const { return bg == o.bg && ctl == o.ctl && border == o.border && text == o.text && value == o.value && accent == o.accent && disabled == o.disabled && warn == o.warn && error == o.error; }
		bool operator!=(const Palette& o) const { return !(*this == o); }
	};
	void SetPalette(const Palette& p);  // new brushes; call Apply again (or Redraw) to repaint
	const Palette& Pal();
	bool ParseRgb(const wchar_t* s, COLORREF& c);   // "R,G,B" 0..255
	void Apply(HWND root);              // root and all its descendants (call again after new child windows are created)
	void Remove(HWND root);             // back to the system look
	void Redraw(HWND root);
	bool Applied();
	std::wstring Report();              // what was applied (for the log / report)
	std::wstring Stats();               // messages handled so far (diagnostics)
	std::wstring ClippedTexts(HWND root);   // 16.12 item 4: labels / check boxes / buttons whose text does not fit (log)
	COLORREF Mute(COLORREF c);          // own program colour muted towards ui_text (red / green lines stay distinguishable)
	COLORREF Bg();
	COLORREF Text();
}
