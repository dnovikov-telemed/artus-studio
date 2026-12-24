// ScCompPage.cpp - see ScCompPage.h (22.12.2026, TASK_artus_studio_compound_panel.md, section 3)
#include "stdafx.h"
#include "ScCompPage.h"
#include "ScAciPage.h"        // WM_MESSAGE_SC_ACI
#include <commctrl.h>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <algorithm>
#include <vector>
#pragma comment(lib, "comctl32.lib")

#define WM_SC_COMP_SLDBL (WM_APP + 120)     // page -> itself: double click on slider w (default value)

int CScCompPage::s_testDpi = 0;
const wchar_t* CScCompPage::kSdkOriginalNote = L"SDK original: approximation of the standard scan converter; not compared with the Usgfw2 picture (F4)";

// control ids 3301..3340 (unused elsewhere: ACI tab 3101..3142, Calibration tab 3201..3245)
enum
{
	ID_COMP = 3301, ID_GEOM = 3302, ID_RULE = 3303, ID_TGT = 3304, ID_MC = 3305, ID_SHOW = 3306,
	ID_SL0 = 3310,                       // 3310..3316 sliders
	ID_PRESET0 = 3320,                   // 3320..3326 presets
	ID_SAVE1 = 3327, ID_SAVE2 = 3328,
	ID_HOLD = 3330
};

BEGIN_MESSAGE_MAP(CScCompPage, CWnd)
	ON_WM_HSCROLL()
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
	ON_BN_CLICKED(ID_COMP, &CScCompPage::OnCheckComp)
	ON_CBN_SELCHANGE(ID_GEOM, &CScCompPage::OnGeom)
	ON_CBN_SELCHANGE(ID_RULE, &CScCompPage::OnRule)
	ON_CBN_SELCHANGE(ID_TGT, &CScCompPage::OnTarget)
	ON_BN_CLICKED(ID_MC, &CScCompPage::OnCheckMc)
	ON_BN_CLICKED(ID_SHOW, &CScCompPage::OnCheckShow)
	ON_CONTROL_RANGE(BN_CLICKED, ID_PRESET0, ID_PRESET0 + PRESET_COUNT - 1, &CScCompPage::OnPreset)
	ON_CONTROL_RANGE(BN_CLICKED, ID_SAVE1, ID_SAVE2, &CScCompPage::OnSave)
	ON_MESSAGE(WM_SC_COMP_SLDBL, &CScCompPage::OnSliderDbl)
END_MESSAGE_MAP()

// ---------------------------------------------------------------------------------------------------------------------
// static helpers
// ---------------------------------------------------------------------------------------------------------------------
static const wchar_t* kSlName[CScCompPage::SL_COUNT] = { L"Motion, %", L"Sensitivity", L"Release, cycles", L"Smoothing", L"Edges", L"Reflectors", L"Detail" };
static const int kSlMin[CScCompPage::SL_COUNT] = { 0, 0, 1, 0, 0, 0, 0 };
static const int kSlMax[CScCompPage::SL_COUNT] = { 100, 100, 8, 100, 100, 100, 150 };
static const int kSlDef[CScCompPage::SL_COUNT] = { 100, 50, 3, 20, 100, 100, 100 };
static const wchar_t* kSlTip[CScCompPage::SL_COUNT] = {
	L"Motion: how far moving parts go to the motion target (gate_max = Motion / 100). Double click: 100",
	L"Sensitivity of the motion detector: moves c_hi and c_lo together by up to +-0.2 (gate_sensitivity). Double click: 50",
	L"Release of the motion map, cycles of subframes (gate_release_cycles). Double click: 3",
	L"Smoothing: speckle strength of the pyramid (pyr_smoothing = Smoothing / 100). Double click: 20",
	L"Edges: edge strength of the pyramid (pyr_edges = Edges / 100). Double click: 100",
	L"Reflectors: selection strength of the pyramid (pyr_reflectors = Reflectors / 100). Double click: 100",
	L"Detail: weight of the returned fine detail (pyr_detail = Detail / 100). Double click: 100" };
// 24.12 (TASK_artus_studio_tracking_latency.md, 2.1): Steady in place of Sharp (Sharp is no longer on the tab)
static const wchar_t* kPresetName[CScCompPage::PRESET_COUNT] = { L"steady", L"smooth", L"tracking", L"sdk_pyramid", L"sdk_original", L"user1", L"user2" };
static const wchar_t* kPresetTitle[CScCompPage::PRESET_COUNT] = { L"Steady", L"Smooth", L"Tracking", L"SDK pyramid", L"SDK original", L"User 1", L"User 2" };

const wchar_t* CScCompPage::SliderName(int i) { return i >= 0 && i < SL_COUNT ? kSlName[i] : L"?"; }
int CScCompPage::SliderMin(int i) { return i >= 0 && i < SL_COUNT ? kSlMin[i] : 0; }
int CScCompPage::SliderMax(int i) { return i >= 0 && i < SL_COUNT ? kSlMax[i] : 0; }
int CScCompPage::SliderDefault(int i) { return i >= 0 && i < SL_COUNT ? kSlDef[i] : 0; }

int CScCompPage::SliderPos(const AciCompParams& p, int i)
{
	double v = 0;
	switch (i)
	{
	case SL_MOTION: v = p.gateMax * 100; break;
	case SL_SENS: v = p.gateSens; break;
	case SL_RELEASE: v = p.gateReleaseCycles; break;
	case SL_SMOOTH: v = p.pyrSpeckle * 100; break;
	case SL_EDGES: v = p.pyrEdge * 100; break;
	case SL_REFL: v = p.pyrSelect * 100; break;
	case SL_DETAIL: v = p.pyrDetail * 100; break;
	default: return 0;
	}
	const int r = (int)std::lround(v);
	return (std::min)((std::max)(r, kSlMin[i]), kSlMax[i]);
}

void CScCompPage::SliderApply(AciCompParams& p, int i, int pos)
{
	if (i < 0 || i >= SL_COUNT) return;
	pos = (std::min)((std::max)(pos, kSlMin[i]), kSlMax[i]);
	switch (i)
	{
	case SL_MOTION: p.gateMax = pos / 100.0; break;
	case SL_SENS: p.gateSens = pos; break;
	case SL_RELEASE: p.gateReleaseCycles = pos; break;
	case SL_SMOOTH: p.pyrSpeckle = pos / 100.0; break;
	case SL_EDGES: p.pyrEdge = pos / 100.0; break;
	case SL_REFL: p.pyrSelect = pos / 100.0; break;
	case SL_DETAIL: p.pyrDetail = pos / 100.0; break;
	}
}

std::wstring CScCompPage::SliderText(int i, int pos)
{
	wchar_t b[32];
	if (i == SL_MOTION) swprintf_s(b, L"%d %%", pos);
	else swprintf_s(b, L"%d", pos);
	return b;
}

bool CScCompPage::SliderUsed(const AciCompParams& p, int i)
{
	switch (i)
	{
	case SL_MOTION: case SL_SENS: case SL_RELEASE:
		return p.gate && p.rule != ACI_RULE_SDK_PYRAMID;     // SDK pyramid: own motion detector; motion_gate=0: no gate
	case SL_SMOOTH: case SL_EDGES: case SL_REFL: case SL_DETAIL:
		return p.rule != ACI_RULE_MEAN;                      // pyramid parameters
	}
	return false;
}

const wchar_t* CScCompPage::PresetName(int k) { return k >= 0 && k < PRESET_COUNT ? kPresetName[k] : L"?"; }
const wchar_t* CScCompPage::PresetTitle(int k) { return k >= 0 && k < PRESET_COUNT ? kPresetTitle[k] : L"?"; }
int CScCompPage::PresetFromName(const wchar_t* s)
{
	if (!s) return -1;
	for (int k = 0; k < PRESET_COUNT; k++) if (_wcsicmp(s, kPresetName[k]) == 0) return k;
	if (_wcsicmp(s, L"sharp") == 0) return PRESET_STEADY;     // 24.12: the old name
	return -1;
}

std::wstring CScCompPage::PresetDescr(int k)
{
	// 22.12e: the whole set (TASK_artus_studio_pc_hilbert.md, section 4)
	const std::wstring c = L"; Sensitivity 50, Release 3, Smoothing 20, Edges 100, Reflectors 100, Detail 100, Show motion off, Motion target Center";
	switch (k)
	{
	case PRESET_STEADY: return L"rule Pyramid dB, Geometry Corrected, motion compensation off, Motion 0 % (the motion detector is not computed)" + c;
	case PRESET_SMOOTH: return L"rule Pyramid dB, Geometry Corrected, motion compensation off, Motion 30 %" + c;
	case PRESET_TRACKING: return L"rule Pyramid dB, Geometry Corrected, motion compensation on, Motion 100 %" + c
		+ L" (24.12c: probe out of contact or before 4 consistent estimates - Steady, no motion gate)";
	case PRESET_SDK_PYRAMID: return L"rule SDK pyramid, Geometry Corrected, motion compensation off, Motion 100 %" + c;
	case PRESET_SDK_ORIGINAL: return L"rule SDK pyramid, Geometry Naive, motion compensation off, Motion 100 %" + c + L" (approximation of the standard scan converter; not compared with the Usgfw2 picture (F4))";
	case PRESET_USER1: case PRESET_USER2: return L"all settings of the tab saved with Save (except the Compound checkbox)";
	}
	return L"";
}

static std::wstring Num(double v) { wchar_t b[40]; swprintf_s(b, L"%.10g", v); return b; }

std::wstring CScCompPage::PresetText(const AciCompParams& p)
{
	std::wstring s;
	s += L"geometry="; s += AciCompGeomName(p.geom);
	s += L";rule="; s += AciCompRuleName(p.rule);
	s += L";gate_target="; s += AciCompTargetName(p.gateTarget);
	s += L";motion_comp="; s += p.motionComp ? L"1" : L"0";
	s += L";gate_max=" + Num(p.gateMax);
	s += L";gate_sensitivity=" + Num(p.gateSens);
	s += L";gate_release_cycles=" + Num(p.gateReleaseCycles);
	s += L";pyr_smoothing=" + Num(p.pyrSpeckle);
	s += L";pyr_edges=" + Num(p.pyrEdge);
	s += L";pyr_reflectors=" + Num(p.pyrSelect);
	s += L";pyr_detail=" + Num(p.pyrDetail);
	s += L";show_motion="; s += p.showMotion ? L"1" : L"0";
	return s;
}

std::wstring CScCompPage::TuningStr(const AciCompParams& p)
{
	wchar_t b[400];
	swprintf_s(b, L"%s, %s, target %s, motion comp %s, Motion %d %%, Sensitivity %d, Release %g, Smoothing %d, Edges %d, Reflectors %d, Detail %d, show motion %s",
		AciCompGeomTitle(p.geom), AciCompRuleTitle(p.rule), AciCompTargetTitle(p.gateTarget), p.motionComp ? L"on" : L"off",
		SliderPos(p, SL_MOTION), SliderPos(p, SL_SENS), p.gateReleaseCycles, SliderPos(p, SL_SMOOTH), SliderPos(p, SL_EDGES),
		SliderPos(p, SL_REFL), SliderPos(p, SL_DETAIL), p.showMotion ? L"on" : L"off");
	return b;
}

static std::wstring Trim(const std::wstring& s)
{
	size_t a = 0, e = s.size();
	while (a < e && iswspace(s[a])) a++;
	while (e > a && iswspace(s[e - 1])) e--;
	return s.substr(a, e - a);
}

bool CScCompPage::PresetApply(int k, const std::wstring& userText, AciCompParams& p, std::wstring* err)
{
	// 22.12e (TASK_artus_studio_pc_hilbert.md, section 4): every built-in preset sets ALL settings of the tab (except the Compound checkbox):
	// the common part, then its own rule / geometry / motion compensation / Motion (gate_max)
	auto common = [](AciCompParams& q)
	{
		q.gateSens = kSlDef[SL_SENS]; q.gateReleaseCycles = kSlDef[SL_RELEASE];
		q.pyrSpeckle = kSlDef[SL_SMOOTH] / 100.0; q.pyrEdge = kSlDef[SL_EDGES] / 100.0; q.pyrSelect = kSlDef[SL_REFL] / 100.0; q.pyrDetail = kSlDef[SL_DETAIL] / 100.0;
		q.showMotion = false; q.gateTarget = ACI_GT_CENTER;
	};
	switch (k)
	{
	// 24.12 (TASK_artus_studio_tracking_latency.md, 2.1): Steady - Motion 0 %, the rest as the old Sharp; Smooth - Motion 30 %
	case PRESET_STEADY: common(p); p.rule = ACI_RULE_PYRAMID_DB; p.geom = ACI_COMP_CORRECTED; p.motionComp = false; p.gateMax = 0.0; return true;
	case PRESET_SMOOTH: common(p); p.rule = ACI_RULE_PYRAMID_DB; p.geom = ACI_COMP_CORRECTED; p.motionComp = false; p.gateMax = 0.3; return true;
	case PRESET_TRACKING: common(p); p.rule = ACI_RULE_PYRAMID_DB; p.geom = ACI_COMP_CORRECTED; p.motionComp = true; p.gateMax = 1.0; return true;
	case PRESET_SDK_PYRAMID: common(p); p.rule = ACI_RULE_SDK_PYRAMID; p.geom = ACI_COMP_CORRECTED; p.motionComp = false; p.gateMax = 1.0; return true;
	case PRESET_SDK_ORIGINAL: common(p); p.rule = ACI_RULE_SDK_PYRAMID; p.geom = ACI_COMP_NAIVE; p.motionComp = false; p.gateMax = 1.0; return true;
	case PRESET_USER1: case PRESET_USER2: break;
	default: if (err) *err = L"unknown preset"; return false;
	}
	const std::wstring t = Trim(userText);
	if (t.empty()) { if (err) *err = L"empty"; return false; }
	AciCompParams q = p;
	size_t a = 0;
	while (a <= t.size())
	{
		size_t e = t.find(L';', a); if (e == std::wstring::npos) e = t.size();
		const std::wstring item = Trim(t.substr(a, e - a));
		a = e + 1;
		if (item.empty()) continue;
		const size_t eq = item.find(L'=');
		if (eq == std::wstring::npos) { if (err) *err = L"no '=' in \"" + item + L"\""; return false; }
		const std::wstring key = Trim(item.substr(0, eq)), val = Trim(item.substr(eq + 1));
		auto bad = [&](const wchar_t* range) { if (err) *err = key + L"=" + val + L" (" + range + L")"; return false; };
		auto num = [&](double lo, double hi, double& dst) -> bool
		{
			wchar_t* end = nullptr;
			const double v = wcstod(val.c_str(), &end);
			if (val.empty() || !end || *end != 0 || !(v >= lo && v <= hi)) return false;
			dst = v; return true;
		};
		auto flag = [&](bool& dst) -> bool { if (val == L"0") { dst = false; return true; } if (val == L"1") { dst = true; return true; } return false; };
		if (key == L"geometry") { const int g = AciCompGeomFromName(val.c_str()); if (g < 0) return bad(L"corrected | naive"); q.geom = g; }
		else if (key == L"rule") { const int r = AciCompRuleFromName(val.c_str()); if (r < 0) return bad(L"mean | sdk_pyramid | pyramid_db"); q.rule = r; }
		else if (key == L"gate_target") { const int g = AciCompTargetFromName(val.c_str()); if (g < 0) return bad(L"center | newest"); q.gateTarget = g; }
		else if (key == L"motion_comp") { if (!flag(q.motionComp)) return bad(L"0 | 1"); }
		else if (key == L"show_motion") { if (!flag(q.showMotion)) return bad(L"0 | 1"); }
		else if (key == L"gate_max") { if (!num(0, 1, q.gateMax)) return bad(L"0..1"); }
		else if (key == L"gate_sensitivity") { if (!num(0, 100, q.gateSens)) return bad(L"0..100"); }
		else if (key == L"gate_release_cycles") { if (!num(0.1, 50, q.gateReleaseCycles)) return bad(L"0.1..50"); }
		else if (key == L"pyr_smoothing") { if (!num(0, 1, q.pyrSpeckle)) return bad(L"0..1"); }
		else if (key == L"pyr_edges") { if (!num(0, 1, q.pyrEdge)) return bad(L"0..1"); }
		else if (key == L"pyr_reflectors") { if (!num(0, 1, q.pyrSelect)) return bad(L"0..1"); }
		else if (key == L"pyr_detail") { if (!num(0, 1.5, q.pyrDetail)) return bad(L"0..1.5"); }
		else { if (err) *err = L"unknown key \"" + key + L"\""; return false; }
	}
	p = q;
	return true;
}

bool CScCompPage::PresetMatches(int k, const std::wstring& userText, const AciCompParams& p)
{
	AciCompParams q = p;
	if (!PresetApply(k, userText, q, nullptr)) return false;
	return q == p && q.showMotion == p.showMotion;     // 22.12e: show motion is not part of == (display only) but of the preset
}

// ---------------------------------------------------------------------------------------------------------------------
// window
// ---------------------------------------------------------------------------------------------------------------------
BOOL CScCompPage::CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font)
{
	m_notify = notify;
	m_font = font;
	m_bg.CreateSolidBrush(GetSysColor(COLOR_WINDOW));
	CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
	// as the ACI / FA tabs: no WS_EX_CONTROLPARENT (BUGS item 1/3)
	if (!CreateEx(0, cls, L"Compound", WS_CHILD | WS_CLIPCHILDREN, rc, parentTab, 0x5CEF))
		return FALSE;
	CClientDC dc(this);
	const int dpi = s_testDpi > 0 ? s_testDpi : dc.GetDeviceCaps(LOGPIXELSY);
	auto S = [&](int v) { return MulDiv(v, dpi, 96); };
	LOGFONT lf{}; if (font) font->GetLogFont(&lf); else { lf.lfHeight = -S(12); wcscpy_s(lf.lfFaceName, L"Segoe UI"); }
	lf.lfHeight = -S(20); lf.lfWeight = FW_BOLD;
	m_big.CreateFontIndirect(&lf);
	m_tip = ::CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
		CW_USEDEFAULT, CW_USEDEFAULT, m_hWnd, NULL, AfxGetInstanceHandle(), NULL);
	if (m_tip) { ::SendMessage(m_tip, TTM_SETMAXTIPWIDTH, 0, S(420)); ::SendMessage(m_tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000); }

	const int M = S(10), W = rc.Width() - 2 * M, lh = S(20);
	int y = M;
	auto mk = [&](CStatic& st, const wchar_t* t, int x, int w, int h, CFont* f, DWORD align = SS_LEFT)
	{ st.Create(t, WS_CHILD | WS_VISIBLE | align | SS_NOPREFIX, CRect(x, y, x + w, y + h), this); st.SetFont(f); };
	auto chk = [&](CButton& b, const wchar_t* t, int x, int w, int h, UINT id)
	{ b.Create(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(x, y, x + w, y + h), this, id); b.SetFont(font); };
	auto btn = [&](CButton& b, const wchar_t* t, int x, int w, int h, UINT id)
	{ b.Create(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(x, y, x + w, y + h), this, id); b.SetFont(font); };
	auto combo = [&](CComboBox& c, int x, int w, UINT id)
	{ c.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(x, y, x + w, y + S(140)), this, id); c.SetFont(font); };

	mk(m_lHead, L"Rolling spatial compound of the B Compound subframes in the ACI chain (F2), before L.\n"
		L"Angles and number of subframes come from the scan type: shown here, not changed.", M, W, 2 * lh, font);
	y += 2 * lh + S(4);
	const int lw = (W * 36) / 100, cw = (W - lw - S(8)) / 2;
	// row: Compound | Geometry
	chk(m_chkComp, L"Compound (rolling)", M, lw, S(24), ID_COMP);
	mk(m_lGeom, L"Geometry (Shift+F3):", M + lw, cw, S(24), font, SS_RIGHT | SS_CENTERIMAGE);
	combo(m_cbGeom, M + lw + cw + S(8), W - lw - cw - S(8), ID_GEOM);
	m_cbGeom.AddString(AciCompGeomTitle(ACI_COMP_CORRECTED)); m_cbGeom.AddString(AciCompGeomTitle(ACI_COMP_NAIVE));     // index = ACI_COMP_*
	y += S(30);
	// row: Rule | Motion target
	mk(m_lRule, L"Rule (Ctrl+F3):", M, lw, S(24), font, SS_LEFT | SS_CENTERIMAGE);
	combo(m_cbRule, M + lw, cw, ID_RULE);
	for (int r = 0; r < ACI_RULE_COUNT; r++) m_cbRule.AddString(AciCompRuleTitle(r));                                    // index = ACI_RULE_*
	combo(m_cbTgt, M + lw + cw + S(8), W - lw - cw - S(8), ID_TGT);
	for (int t = 0; t < ACI_GT_COUNT; t++) m_cbTgt.AddString((std::wstring(L"Motion: ") + AciCompTargetTitle(t)).c_str());  // index = ACI_GT_*
	y += S(34);
	// presets
	mk(m_lPreset, L"Presets:", M, lw, S(20), font, SS_LEFT | SS_CENTERIMAGE);
	mk(m_lPresetCur, L"Preset: -", M + lw, W - lw, S(20), font, SS_RIGHT | SS_CENTERIMAGE);
	y += S(22);
	const int gap = S(4), bh = S(26);
	{
		const int bw = (W - 4 * gap) / 5;
		for (int k = 0; k < 5; k++)
		{
			const int x = M + k * (bw + gap);
			btn(m_btnPreset[k], kPresetTitle[k], x, k == 4 ? M + W - x : bw, bh, ID_PRESET0 + k);
		}
		y += bh + gap;
		const int big = S(12), uw = (W - 2 * gap - big) / 4;
		btn(m_btnPreset[PRESET_USER1], kPresetTitle[PRESET_USER1], M, uw, bh, ID_PRESET0 + PRESET_USER1);
		btn(m_btnSave[0], L"Save", M + uw + gap, uw, bh, ID_SAVE1);
		const int x2 = M + 2 * uw + gap + big;
		btn(m_btnPreset[PRESET_USER2], kPresetTitle[PRESET_USER2], x2, uw, bh, ID_PRESET0 + PRESET_USER2);
		btn(m_btnSave[1], L"Save", x2 + uw + gap, M + W - (x2 + uw + gap), bh, ID_SAVE2);
		y += bh + S(4);
	}
	mk(m_lNote, kSdkOriginalNote, M, W, 2 * S(16), font);
	y += 2 * S(16) + S(4);
	for (int k = 0; k < PRESET_COUNT; k++) AddTip(m_btnPreset[k], (std::wstring(kPresetTitle[k]) + L": " + PresetDescr(k)).c_str());
	AddTip(m_btnSave[0], L"Save the current settings of this tab as User 1 (ini [compound] preset_user1)");
	AddTip(m_btnSave[1], L"Save the current settings of this tab as User 2 (ini [compound] preset_user2)");
	// motion compensation | show motion
	chk(m_chkMc, L"Motion compensation", M, W / 2, S(24), ID_MC);
	chk(m_chkShow, L"Show motion (tint where m > 0.5)", M + W / 2, W - W / 2, S(24), ID_SHOW);
	AddTip(m_chkMc, L"Subframes moved to the time of the newest one before the sum (ini [compound] motion_comp)");
	AddTip(m_chkShow, L"Light amber tint of the blocks where the motion detector works (display only)");
	y += S(30);
	// sliders: name | slider | number
	{
		const int vw = S(70), sw = W - lw - vw, rh = S(30);
		for (int i = 0; i < SL_COUNT; i++)
		{
			mk(m_lSl[i], kSlName[i], M, lw, rh, font, SS_LEFT | SS_CENTERIMAGE);
			m_sl[i].Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, CRect(M + lw, y, M + lw + sw, y + rh), this, ID_SL0 + i);
			mk(m_lSlV[i], L"", M + lw + sw, vw, rh, &m_big, SS_RIGHT | SS_CENTERIMAGE);
			m_sl[i].SetRange(kSlMin[i], kSlMax[i], TRUE);
			const int span = kSlMax[i] - kSlMin[i];
			m_sl[i].SetTicFreq(span <= 10 ? 1 : 10); m_sl[i].SetLineSize(1); m_sl[i].SetPageSize(span <= 10 ? 1 : 10);
			AddTip(m_sl[i], kSlTip[i]);
			::SetWindowSubclass(m_sl[i].m_hWnd, SubProc, 1, (DWORD_PTR)this);
			y += rh + S(2);
		}
	}
	y += S(4);
	btn(m_btnHold, L"Hold to compare (0 deg only)", M, W / 2, S(28), ID_HOLD);
	AddTip(m_btnHold, L"While the mouse button is held down the output is the 0 deg subframe alone (no compound); release - compound again");
	::SetWindowSubclass(m_btnHold.m_hWnd, SubProc, 2, (DWORD_PTR)this);
	y += S(34);
	mk(m_lStatus, L"Compound: -", M, W, (std::max)(4 * S(16), rc.Height() - M - y), font);
	SetValues(m_p, L"-", false);
	return TRUE;
}

void CScCompPage::AddTip(CWnd& w, const wchar_t* text)
{
	if (!m_tip || !w.m_hWnd) return;
	TTTOOLINFOW ti{};
	ti.cbSize = TTTOOLINFOW_V2_SIZE;
	ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
	ti.hwnd = m_hWnd;
	ti.uId = (UINT_PTR)w.m_hWnd;
	ti.lpszText = (LPWSTR)text;
	::SendMessage(m_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
}

void CScCompPage::SetValues(const AciCompParams& p, const std::wstring& presetTitle, bool modified)
{
	m_p = p;
	if (!m_hWnd) return;
	m_chkComp.SetCheck(p.enabled ? BST_CHECKED : BST_UNCHECKED);
	m_cbGeom.SetCurSel(p.geom);
	m_cbRule.SetCurSel(p.rule);
	m_cbTgt.SetCurSel(p.gateTarget);
	m_chkMc.SetCheck(p.motionComp ? BST_CHECKED : BST_UNCHECKED);
	m_chkShow.SetCheck(p.showMotion ? BST_CHECKED : BST_UNCHECKED);
	for (int i = 0; i < SL_COUNT; i++)
	{
		const int pos = SliderPos(p, i);
		if (m_sl[i].GetPos() != pos) m_sl[i].SetPos(pos);
		m_lastPos[i] = pos;
		const std::wstring t = SliderText(i, pos);
		CString old; m_lSlV[i].GetWindowText(old);
		if (old != t.c_str()) m_lSlV[i].SetWindowText(t.c_str());
	}
	const std::wstring pt = L"Preset: " + presetTitle + (modified ? L" (changed since)" : L"");
	CString old; m_lPresetCur.GetWindowText(old);
	if (old != pt.c_str()) m_lPresetCur.SetWindowText(pt.c_str());
	UpdateEnable();
}

void CScCompPage::UpdateEnable()
{
	for (int i = 0; i < SL_COUNT; i++)
	{
		const BOOL on = SliderUsed(m_p, i) ? TRUE : FALSE;
		if ((m_sl[i].IsWindowEnabled() != FALSE) != (on != FALSE))
		{
			m_sl[i].EnableWindow(on); m_lSl[i].EnableWindow(on); m_lSlV[i].EnableWindow(on);
		}
	}
	const BOOL tg = (m_p.gate && m_p.rule != ACI_RULE_SDK_PYRAMID) ? TRUE : FALSE;     // motion target: not used by SDK pyramid / without the gate
	if ((m_cbTgt.IsWindowEnabled() != FALSE) != (tg != FALSE)) m_cbTgt.EnableWindow(tg);
}

void CScCompPage::SetStatus(const std::wstring& s)
{
	if (!m_hWnd) return;
	CString old; m_lStatus.GetWindowText(old);
	if (old != s.c_str()) m_lStatus.SetWindowText(s.c_str());
}

void CScCompPage::Notify(WPARAM w, LPARAM l)
{
	if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_ACI, w, l);
}

void CScCompPage::FocusBack() { if (GetParent()) GetParent()->SetFocus(); }

void CScCompPage::OnCheckComp() { m_p.enabled = m_chkComp.GetCheck() == BST_CHECKED; Notify(10, m_p.enabled ? 1 : 0); FocusBack(); }
void CScCompPage::OnGeom() { const int g = m_cbGeom.GetCurSel(); if (g >= 0) { m_p.geom = g; Notify(11, g); } FocusBack(); }
void CScCompPage::OnRule() { const int r = m_cbRule.GetCurSel(); if (r >= 0) { m_p.rule = r; UpdateEnable(); Notify(12, r); } FocusBack(); }
void CScCompPage::OnTarget() { const int t = m_cbTgt.GetCurSel(); if (t >= 0) { m_p.gateTarget = t; Notify(13, t); } FocusBack(); }
void CScCompPage::OnPreset(UINT id) { Notify(14, (LPARAM)(id - ID_PRESET0)); FocusBack(); }
void CScCompPage::OnSave(UINT id) { Notify(15, (LPARAM)(id - ID_SAVE1 + 1)); FocusBack(); }
void CScCompPage::OnCheckMc() { m_p.motionComp = m_chkMc.GetCheck() == BST_CHECKED; Notify(16, m_p.motionComp ? 1 : 0); FocusBack(); }
void CScCompPage::OnCheckShow() { m_p.showMotion = m_chkShow.GetCheck() == BST_CHECKED; Notify(18, m_p.showMotion ? 1 : 0); FocusBack(); }

void CScCompPage::OnHScroll(UINT code, UINT, CScrollBar* bar)
{
	const CWnd* w = (const CWnd*)bar;
	int i = -1;
	for (int k = 0; k < SL_COUNT; k++) if (w && w->m_hWnd == m_sl[k].m_hWnd) i = k;
	if (i < 0) return;
	const int pos = m_sl[i].GetPos();
	const bool end = code == TB_ENDTRACK;
	if (!end && pos == m_lastPos[i]) return;          // no flood: only real changes while moving
	m_lastPos[i] = pos;
	SliderApply(m_p, i, pos);
	m_lSlV[i].SetWindowText(SliderText(i, pos).c_str());
	Notify(17, (LPARAM)((i & 0xFF) | ((pos & 0xFFFF) << 8) | ((end ? 1 : 0) << 24)));
}

LRESULT CScCompPage::OnSliderDbl(WPARAM w, LPARAM)
{
	const int i = (int)w;
	if (i < 0 || i >= SL_COUNT || !m_sl[i].IsWindowEnabled()) return 0;
	const int pos = kSlDef[i];
	m_sl[i].SetPos(pos);
	m_lastPos[i] = pos;
	SliderApply(m_p, i, pos);
	m_lSlV[i].SetWindowText(SliderText(i, pos).c_str());
	Notify(17, (LPARAM)((i & 0xFF) | ((pos & 0xFFFF) << 8) | (2 << 24)));
	return 0;
}

void CScCompPage::HoldEdge(bool down)
{
	if (down == m_holdDown) return;
	m_holdDown = down;
	Notify(19, down ? 1 : 0);
}

// sliders (id 1): double click -> default (the trackbar class has no CS_DBLCLKS: two clicks within the double click time / distance);
// Hold button (id 2): pressed / released
LRESULT CALLBACK CScCompPage::SubProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
	CScCompPage* pg = (CScCompPage*)ref;
	if (msg == WM_NCDESTROY) { ::RemoveWindowSubclass(h, SubProc, id); return ::DefSubclassProc(h, msg, w, l); }
	if (id == 1)
	{
		const int i = ::GetDlgCtrlID(h) - ID_SL0;
		if (i >= 0 && i < SL_COUNT)
		{
			if (msg == WM_LBUTTONDBLCLK) { pg->PostMessage(WM_SC_COMP_SLDBL, (WPARAM)i, 0); return 0; }
			if (msg == WM_LBUTTONDOWN)
			{
				const DWORD t = (DWORD)::GetMessageTime();
				const POINT pt = { (short)LOWORD(l), (short)HIWORD(l) };
				const int dx = ::GetSystemMetrics(SM_CXDOUBLECLK) / 2, dy = ::GetSystemMetrics(SM_CYDOUBLECLK) / 2;
				if (pg->m_downT[i] && t - pg->m_downT[i] <= ::GetDoubleClickTime() && abs(pt.x - pg->m_downPt[i].x) <= dx && abs(pt.y - pg->m_downPt[i].y) <= dy)
				{
					pg->m_downT[i] = 0;
					pg->PostMessage(WM_SC_COMP_SLDBL, (WPARAM)i, 0);
					return 0;
				}
				pg->m_downT[i] = t; pg->m_downPt[i] = pt;
			}
		}
	}
	else if (id == 2)
	{
		if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK)
		{
			const LRESULT r = ::DefSubclassProc(h, msg, w, l);
			pg->HoldEdge(true);
			return r;
		}
		if (msg == WM_LBUTTONUP || msg == WM_CAPTURECHANGED || msg == WM_KILLFOCUS || msg == WM_CANCELMODE)
		{
			const bool was = pg->m_holdDown;
			const LRESULT r = ::DefSubclassProc(h, msg, w, l);
			pg->HoldEdge(false);
			if (was && msg == WM_LBUTTONUP) pg->FocusBack();
			return r;
		}
	}
	return ::DefSubclassProc(h, msg, w, l);
}

HBRUSH CScCompPage::OnCtlColor(CDC* pDC, CWnd*, UINT)
{
	pDC->SetBkColor(GetSysColor(COLOR_WINDOW));
	return (HBRUSH)m_bg.GetSafeHandle();
}

BOOL CScCompPage::OnEraseBkgnd(CDC* pDC)
{
	CRect rc; GetClientRect(&rc);
	pDC->FillSolidRect(rc, GetSysColor(COLOR_WINDOW));
	return TRUE;
}
