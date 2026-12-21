// ScAciPage.cpp — см. ScAciPage.h
#include "stdafx.h"
#include "ScAciPage.h"
#include <cmath>
#include <algorithm>

BEGIN_MESSAGE_MAP(CScAciPage, CWnd)
	ON_WM_HSCROLL()
	ON_WM_VSCROLL()
	ON_WM_CTLCOLOR()
	ON_WM_ERASEBKGND()
	ON_BN_CLICKED(3101, &CScAciPage::OnCheckOn)
	ON_BN_CLICKED(3102, &CScAciPage::OnCheckRaster)
	ON_CBN_SELCHANGE(3103, &CScAciPage::OnModeChange)
	ON_BN_CLICKED(3120, &CScAciPage::OnTgcZero)
	ON_BN_CLICKED(3121, &CScAciPage::OnCalib)
	ON_BN_CLICKED(3130, &CScAciPage::OnCheckLcc)
	ON_BN_CLICKED(3131, &CScAciPage::OnCheckBias)
	ON_CBN_SELCHANGE(3135, &CScAciPage::OnKneeMode)
	ON_CBN_SELCHANGE(3136, &CScAciPage::OnFaMode)
	ON_CBN_SELCHANGE(3138, &CScAciPage::OnFaOrder)
	ON_BN_CLICKED(3137, &CScAciPage::OnCheckTint)
	ON_BN_CLICKED(3139, &CScAciPage::OnCheckComp)
	ON_CBN_SELCHANGE(3140, &CScAciPage::OnCompGeom)
	ON_CBN_SELCHANGE(3141, &CScAciPage::OnCompRule)
	ON_CBN_SELCHANGE(3142, &CScAciPage::OnCompTarget)
END_MESSAGE_MAP()

const double CScAciPage::kTgcStep = 0.5;

// позиции ползунков <-> значения (диапазоны из AciConsts)
int CScAciPage::GainPos(double v) const { return (int)std::lround((v - m_p.c.gainMin) / m_p.c.gainStep); }
double CScAciPage::GainVal(int pos) const { return (std::min)(m_p.c.gainMin + pos * m_p.c.gainStep, m_p.c.gainMax); }
int CScAciPage::DrPos(double v) const { return (int)std::lround((v - m_p.c.drMin) / m_p.c.drStep); }
double CScAciPage::DrVal(int pos) const { return (std::min)(m_p.c.drMin + pos * m_p.c.drStep, m_p.c.drMax); }
int CScAciPage::TgcPos(double v) const { return (int)std::lround((m_p.c.tgcRangeDb - v) / kTgcStep); }   // 0 — верх (+range)
double CScAciPage::TgcVal(int pos) const { return (std::max)(m_p.c.tgcRangeDb - kTgcStep * pos, -m_p.c.tgcRangeDb); }
// LCC sliders (ranges from LccConsts, ini [lcc]); values rounded to the step grid
static double LccSnap(double v, double lo, double st) { return std::round((v - lo) / st) * st + lo; }
int CScAciPage::DetPos(double v) const { const LccConsts& c = m_p.lcc.c; return (int)std::lround(((std::min)((std::max)(v, c.detailMin), c.detailMax) - c.detailMin) / c.detailStep); }
double CScAciPage::DetVal(int pos) const { const LccConsts& c = m_p.lcc.c; return (std::min)(LccSnap(c.detailMin + pos * c.detailStep, c.detailMin, c.detailStep), c.detailMax); }
int CScAciPage::KneePos(double v) const
{
	const LccConsts& c = m_p.lcc.c;
	const int nOn = (int)std::lround((c.kneeMax - c.kneeMin) / c.kneeStep);
	if (v >= LCC_KNEE_OFF) return nOn + 1;
	return (int)std::lround(((std::min)((std::max)(v, c.kneeMin), c.kneeMax) - c.kneeMin) / c.kneeStep);
}
double CScAciPage::KneeVal(int pos) const
{
	const LccConsts& c = m_p.lcc.c;
	const int nOn = (int)std::lround((c.kneeMax - c.kneeMin) / c.kneeStep);
	if (pos > nOn) return LCC_KNEE_OFF;
	return (std::min)(LccSnap(c.kneeMin + pos * c.kneeStep, c.kneeMin, c.kneeStep), c.kneeMax);
}
int CScAciPage::WinPos(double v) const { const LccConsts& c = m_p.lcc.c; return (int)std::lround(((std::min)((std::max)(v, c.windowMin), c.windowMax) - c.windowMin) / c.windowStep); }
double CScAciPage::WinVal(int pos) const { const LccConsts& c = m_p.lcc.c; return (std::min)(LccSnap(c.windowMin + pos * c.windowStep, c.windowMin, c.windowStep), c.windowMax); }

BOOL CScAciPage::CreatePage(CWnd* parentTab, CWnd* notify, const CRect& rc, CFont* font)
{
	m_notify = notify;
	m_font = font;
	m_bg.CreateSolidBrush(GetSysColor(COLOR_WINDOW));
	CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
	// как вкладка FA: без WS_EX_CONTROLPARENT (BUGS п.1/п.3)
	if (!CreateEx(0, cls, L"ACI", WS_CHILD | WS_CLIPCHILDREN, rc, parentTab, 0x5CED))
		return FALSE;
	CClientDC dc(this);
	const int dpi = dc.GetDeviceCaps(LOGPIXELSY);
	auto S = [&](int v) { return MulDiv(v, dpi, 96); };
	LOGFONT lf{}; if (font) font->GetLogFont(&lf); else { lf.lfHeight = -S(12); wcscpy_s(lf.lfFaceName, L"Segoe UI"); }
	lf.lfHeight = -S(20); lf.lfWeight = FW_BOLD;
	m_big.CreateFontIndirect(&lf);
	m_S30 = S(30); m_S26 = S(26); m_S48 = S(48);
	const int M = S(10), W = rc.Width() - 2 * M, lh = S(20), sh = S(28);
	m_M = M; m_W = W;
	int y = M;
	auto mk = [&](CStatic& st, const wchar_t* t, int x, int w, int h, CFont* f, DWORD align = SS_LEFT)
	{ st.Create(t, WS_CHILD | WS_VISIBLE | align | SS_NOPREFIX, CRect(x, y, x + w, y + h), this); st.SetFont(f); };
	mk(m_lHead, L"ArtUs Calibrated Imaging (ACI) from Hilbert I+Q, shown in ScInterp output (F4)", M, W, lh, font);
	y += lh + S(4);
	m_chkOn.Create(L"ACI chain on  (F2)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M, y, M + W / 2, y + lh), this, 3101);
	m_chkOn.SetFont(font);
	m_chkRaster.Create(L"Reference raster", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M + W / 2, y, M + W, y + lh), this, 3102);
	m_chkRaster.SetFont(font);
	y += lh + S(10);
	const int vw = S(70);
	mk(m_lGain, L"Gain, dB", M, W - vw, lh, font);
	mk(m_lGainV, L"46", M + W - vw, vw, S(26), &m_big, SS_RIGHT);
	y += lh + S(2);
	m_sGain.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, CRect(M, y, M + W, y + sh), this, 3104);
	y += sh + S(8);
	mk(m_lDr, L"DR, dB", M, W - vw, lh, font);
	mk(m_lDrV, L"60", M + W - vw, vw, S(26), &m_big, SS_RIGHT);
	y += lh + S(2);
	m_sDr.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, CRect(M, y, M + W, y + sh), this, 3105);
	y += sh + S(10);
	mk(m_lTgc, L"TGC, dB", M, W, lh, font);
	y += lh + S(2);
	m_tgcY = y;
	const int th = S(72);     // 15.12c: 84 -> 72 (room for the FA position list)
	m_tgcH = th;
	for (int k = 0; k < ACI_TGC_MAX; k++)
	{
		m_lTgcV[k].Create(L"0", WS_CHILD | SS_CENTER | SS_NOPREFIX, CRect(0, y, 10, y + S(26)), this);
		m_sTgc[k].Create(WS_CHILD | WS_TABSTOP | TBS_VERT | TBS_BOTH | TBS_AUTOTICKS, CRect(0, y + S(28), 10, y + S(28) + th), this, 3110 + k);
	}
	y += S(28) + th + S(6);
	// 15.12b: one row - TGC = 0, Calibration, TGC mode
	const int w1 = W / 5, w2 = (W * 2) / 5;
	m_btnZero.Create(L"TGC = 0", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(M, y, M + w1, y + S(28)), this, 3120);
	m_btnZero.SetFont(font);
	m_btnCalib.Create(L"Calibration (CIRS): 20 frames", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, CRect(M + w1 + S(4), y, M + w1 + S(4) + w2, y + S(28)), this, 3121);
	m_btnCalib.SetFont(font);
	m_cbMode.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + w1 + w2 + S(8), y + S(2), M + W, y + S(120)), this, 3103);
	m_cbMode.SetFont(font);
	m_cbMode.AddString(L"TGC pou (as reference)");               // индекс 0 -> tgcMode 1
	m_cbMode.AddString(L"TGC bump (compare)");              // индекс 1 -> tgcMode 0
	y += S(34);
	// LCC group (15.12): Speckle contrast (LCC)
	mk(m_lLcc, L"Speckle contrast (LCC):", M, W / 3, lh, font);
	m_chkLcc.Create(L"LCC on  (F12)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M + W / 3, y, M + 2 * W / 3, y + lh), this, 3130);
	m_chkLcc.SetFont(font);
	m_chkBias.Create(L"iq_bias_fix", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M + 2 * W / 3, y, M + W, y + lh), this, 3131);
	m_chkBias.SetFont(font);
	y += lh + S(4);
	{
		const int lw = (W * 36) / 100, vw2 = S(64), sw2 = W - lw - vw2, rh = S(30);
		auto row = [&](CStatic& lab, const wchar_t* t, CSliderCtrl& sl, UINT id, CStatic& val)
		{
			mk(lab, t, M, lw, rh, font, SS_LEFT | SS_CENTERIMAGE);
			sl.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, CRect(M + lw, y, M + lw + sw2, y + rh), this, id);
			mk(val, L"", M + lw + sw2, vw2, rh, &m_big, SS_RIGHT | SS_CENTERIMAGE);
			y += rh + S(2);
		};
		row(m_lDet, L"Detail DR, dB", m_sDet, 3132, m_lDetV);
		m_lDet.ModifyStyle(SS_CENTERIMAGE, 0);       // 2 lines: name + small k
		row(m_lKnee, L"knee, dB", m_sKnee, 3133, m_lKneeV);
		row(m_lWin, L"window, mm", m_sWin, 3134, m_lWinV);
	}
	// 15.12b: knee mode + Cool tint; frame averaging
	{
		const int lw = (W * 36) / 100;
		mk(m_lKneeMode, L"knee mode:", M, lw, S(24), font, SS_LEFT | SS_CENTERIMAGE);
		m_cbKnee.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + lw, y, M + lw + W / 3, y + S(120)), this, 3135);
		m_cbKnee.SetFont(font);
		m_cbKnee.AddString(L"flat"); m_cbKnee.AddString(L"return"); m_cbKnee.AddString(L"return_bright");   // index = LCC_KNEE_*
		m_chkTint.Create(L"Cool tint", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M + lw + W / 3 + S(12), y, M + W, y + S(24)), this, 3137);
		m_chkTint.SetFont(font);
		y += S(28);
		// 15.12c: one row - frame averaging mode | FA position (Before LCC / After gray)
		mk(m_lFa, L"FA (Shift+F12), position:", M, lw, S(24), font, SS_LEFT | SS_CENTERIMAGE);
		const int cw = (W - lw - S(8)) / 2;
		m_cbFa.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + lw, y, M + lw + cw, y + S(160)), this, 3136);
		m_cbFa.SetFont(font);
		for (int m = 0; m < ACI_FA_MODES; m++) m_cbFa.AddString(AciFaModeTitle(m));
		m_cbFaOrd.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + lw + cw + S(8), y, M + W, y + S(100)), this, 3138);
		m_cbFaOrd.SetFont(font);
		m_cbFaOrd.AddString(AciFaOrderTitle(ACI_FA_BEFORE_LCC)); m_cbFaOrd.AddString(AciFaOrderTitle(ACI_FA_AFTER_GRAY));   // index = ACI_FA_*
		m_cbFaOrd.SetCurSel(m_faOrder); m_cbFa.SetCurSel(m_faMode);
		y += S(30);
		// 18.12: rolling spatial compound (before L) | geometry Corrected / Naive (Shift+F3)
		m_chkComp.Create(L"Compound (rolling)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, CRect(M, y, M + lw, y + S(24)), this, 3139);
		m_chkComp.SetFont(font);
		mk(m_lCompGeom, L"Geometry (Shift+F3):", M + lw, cw, S(24), font, SS_RIGHT | SS_CENTERIMAGE);
		m_cbCompGeom.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + lw + cw + S(8), y, M + W, y + S(100)), this, 3140);
		m_cbCompGeom.SetFont(font);
		m_cbCompGeom.AddString(AciCompGeomTitle(ACI_COMP_CORRECTED)); m_cbCompGeom.AddString(AciCompGeomTitle(ACI_COMP_NAIVE));   // index = ACI_COMP_*
		m_chkComp.SetCheck(m_comp ? BST_CHECKED : BST_UNCHECKED); m_cbCompGeom.SetCurSel(m_compGeom);
		y += S(30);
		// 22.12b (TASK_artus_studio_compound_rules.md): rule Mean / SDK pyramid / Pyramid dB (Ctrl+F3) | motion target Center / Newest
		mk(m_lCompRule, L"Compound rule (Ctrl+F3):", M, lw, S(24), font, SS_LEFT | SS_CENTERIMAGE);
		m_cbCompRule.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + lw, y, M + lw + cw, y + S(120)), this, 3141);
		m_cbCompRule.SetFont(font);
		for (int r = 0; r < ACI_RULE_COUNT; r++) m_cbCompRule.AddString(AciCompRuleTitle(r));      // index = ACI_RULE_*
		m_cbCompTgt.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(M + lw + cw + S(8), y, M + W, y + S(100)), this, 3142);
		m_cbCompTgt.SetFont(font);
		for (int t = 0; t < ACI_GT_COUNT; t++) m_cbCompTgt.AddString((std::wstring(L"Motion: ") + AciCompTargetTitle(t)).c_str());   // index = ACI_GT_*
		m_cbCompRule.SetCurSel(m_compRule); m_cbCompTgt.SetCurSel(m_compTgt);
		y += S(30);
	}
	mk(m_lConsts, L"", M, W, 2 * lh, font);
	y += 2 * lh + S(4);
	mk(m_lStatus, L"ACI: off", M, W, (std::max)(lh, rc.Height() - M - y), font);
	SetConsts(m_p.c);
	SetValues(m_p, m_on);
	return TRUE;
}

void CScAciPage::LayoutTgc()
{
	const int n = (std::min)((std::max)(m_p.c.tgcCount, 1), ACI_TGC_MAX);
	const int cw = m_W / n;
	CFont* vf = cw >= m_S48 ? &m_big : m_font;                   // при многих ползунках — обычный шрифт
	for (int k = 0; k < ACI_TGC_MAX; k++)
	{
		const bool vis = k < n;
		if (vis)
		{
			const int x = m_M + k * cw;
			m_lTgcV[k].MoveWindow(x, m_tgcY, cw, m_S26, FALSE);
			m_lTgcV[k].SetFont(vf, FALSE);
			const int sw = (std::min)(m_S30, cw);
			m_sTgc[k].MoveWindow(x + (cw - sw) / 2, m_tgcY + m_S26 + 2, sw, m_tgcH, FALSE);
		}
		m_lTgcV[k].ShowWindow(vis ? SW_SHOW : SW_HIDE);
		m_sTgc[k].ShowWindow(vis ? SW_SHOW : SW_HIDE);
	}
	Invalidate();
}

void CScAciPage::SetConsts(const AciConsts& c)
{
	m_p.c = c;
	if (!m_hWnd) return;
	const int gN = (std::max)(1, GainPos(c.gainMax)), dN = (std::max)(1, DrPos(c.drMax)), tN = (std::max)(1, TgcPos(-c.tgcRangeDb));
	m_sGain.SetRange(0, gN, TRUE); m_sGain.SetTicFreq((std::max)(1, gN / 12)); m_sGain.SetPageSize((std::max)(1, gN / 12)); m_sGain.SetLineSize(1);
	m_sDr.SetRange(0, dN, TRUE); m_sDr.SetTicFreq(1); m_sDr.SetPageSize(1); m_sDr.SetLineSize(1);
	for (int k = 0; k < ACI_TGC_MAX; k++) { m_sTgc[k].SetRange(0, tN, TRUE); m_sTgc[k].SetTicFreq((std::max)(1, tN / 10)); m_sTgc[k].SetPageSize(2); m_sTgc[k].SetLineSize(1); }
	CString s;
	s.Format(L"Gain, dB (%g-%g, step %g, ref %g)", c.gainMin, c.gainMax, c.gainStep, c.gainRef); m_lGain.SetWindowText(s);
	s.Format(L"DR, dB (%g-%g, step %g)", c.drMin, c.drMax, c.drStep); m_lDr.SetWindowText(s);
	s.Format(L"TGC, dB (%d sliders, +/-%g, step %g; 1 = near surface)", c.tgcCount, c.tgcRangeDb, kTgcStep); m_lTgc.SetWindowText(s);
	s.Format(L"Reference raster (%g x %.4f mm)", c.linePitchMm, c.samplePitchMm); m_chkRaster.SetWindowText(s);
	s.Format(L"ini [aci] (F9 = reload): pivot gray %g; G ref %g; TGC sigma pou %g / bump %g; raster %g x %.10g mm; "
		L"anti-aliasing %g; envelope floor %g",
		c.pivotGray, c.gainRef, c.tgcSigmaFrac, c.tgcBumpSigmaFrac, c.linePitchMm, c.samplePitchMm, c.aaFwhmFrac, c.levelFloor);
	m_lConsts.SetWindowText(s);
	SetLccConsts(m_p.lcc.c);
	LayoutTgc();
}

void CScAciPage::SetLccConsts(const LccConsts& c)
{
	m_p.lcc.c = c;
	if (!m_hWnd) return;
	const int kN = (std::max)(1, DetPos(c.detailMax)), wN = (std::max)(1, WinPos(c.windowMax));
	const int nN = (int)std::lround((c.kneeMax - c.kneeMin) / c.kneeStep) + 1;     // + "off"
	m_sDet.SetRange(0, kN, TRUE); m_sDet.SetTicFreq((std::max)(1, kN / 10)); m_sDet.SetPageSize((std::max)(1, kN / 10)); m_sDet.SetLineSize(1);
	m_sKnee.SetRange(0, nN, TRUE); m_sKnee.SetTicFreq((std::max)(1, nN / 9)); m_sKnee.SetPageSize(3); m_sKnee.SetLineSize(1);
	m_sWin.SetRange(0, wN, TRUE); m_sWin.SetTicFreq((std::max)(1, wN / 7)); m_sWin.SetPageSize(5); m_sWin.SetLineSize(1);
	CString s;

	s.Format(L"knee, dB (%g-%g, off)", c.kneeMin, c.kneeMax); m_lKnee.SetWindowText(s);
	s.Format(L"window, mm (%.1f-%.1f)", c.windowMin, c.windowMax); m_lWin.SetWindowText(s);
}

void CScAciPage::SetValues(const AciParams& p, bool on)
{
	const bool cch = p.c != m_p.c, lch = p.lcc.c != m_p.lcc.c;
	m_on = on;
	if (lch) m_p.lcc.c = p.lcc.c;
	if (cch) SetConsts(p.c);
	else if (lch) SetLccConsts(p.lcc.c);
	m_p = p;
	if (!m_hWnd) return;
	m_chkOn.SetCheck(on ? BST_CHECKED : BST_UNCHECKED);
	m_chkRaster.SetCheck(p.raster ? BST_CHECKED : BST_UNCHECKED);
	m_cbMode.SetCurSel(p.tgcMode == 1 ? 0 : 1);
	m_sGain.SetPos(GainPos(p.gain));
	m_sDr.SetPos(DrPos(p.dr));
	for (int k = 0; k < ACI_TGC_MAX; k++) m_sTgc[k].SetPos(TgcPos(p.tgc[k]));
	m_chkLcc.SetCheck(p.lcc.on ? BST_CHECKED : BST_UNCHECKED);
	m_chkBias.SetCheck(p.lcc.iqBias ? BST_CHECKED : BST_UNCHECKED);
	m_sDet.SetPos(DetPos(p.lcc.detailDr)); m_sKnee.SetPos(KneePos(p.lcc.kneeDb)); m_sWin.SetPos(WinPos(p.lcc.windowMm));
	m_cbKnee.SetCurSel((std::min)((std::max)(p.lcc.kneeMode, 0), 2));
	UpdateLabels();
}

void CScAciPage::UpdateLabels()
{
	if (!m_hWnd) return;
	CString s;
	s.Format(L"%g", m_p.gain); m_lGainV.SetWindowText(s);
	s.Format(L"%g", m_p.dr); m_lDrV.SetWindowText(s);
	for (int k = 0; k < ACI_TGC_MAX; k++)
	{
		const double v = m_p.tgc[k];
		if (v == 0) s = L"0"; else s.Format(L"%+g", v);
		m_lTgcV[k].SetWindowText(s);
	}
	{
		const LccConsts& c = m_p.lcc.c;
		const double k = c.KFor(m_p.dr, m_p.lcc.detailDr);
		s.Format(L"%g", m_p.lcc.detailDr); m_lDetV.SetWindowText(s);
		if (k >= 1.0) s.Format(L"Detail DR, dB (%g-%g)\nk = 1.00: LCC has no effect", c.detailMin, c.detailMax);
		else s.Format(L"Detail DR, dB (%g-%g)\nk = DR / Detail DR = %.2f", c.detailMin, c.detailMax, k);
		m_lDet.SetWindowText(s);
	}
	if (m_p.lcc.kneeDb >= LCC_KNEE_OFF) s = L"off"; else s.Format(L"%g", m_p.lcc.kneeDb);
	m_lKneeV.SetWindowText(s);
	s.Format(L"%.1f", m_p.lcc.windowMm); m_lWinV.SetWindowText(s);
}

void CScAciPage::ReadControls()
{
	m_p.gain = GainVal(m_sGain.GetPos());
	m_p.dr = DrVal(m_sDr.GetPos());
	for (int k = 0; k < ACI_TGC_MAX; k++) m_p.tgc[k] = k < m_p.c.tgcCount ? TgcVal(m_sTgc[k].GetPos()) : 0.0;
	m_p.raster = m_chkRaster.GetCheck() == BST_CHECKED;
	m_p.tgcMode = m_cbMode.GetCurSel() == 1 ? 0 : 1;
	m_p.lcc.on = m_chkLcc.GetCheck() == BST_CHECKED;
	m_p.lcc.iqBias = m_chkBias.GetCheck() == BST_CHECKED;
	m_p.lcc.detailDr = DetVal(m_sDet.GetPos()); m_p.lcc.kneeDb = KneeVal(m_sKnee.GetPos()); m_p.lcc.windowMm = WinVal(m_sWin.GetPos());
	m_p.lcc.k = m_p.lcc.c.KFor(m_p.dr, m_p.lcc.detailDr);       // derived (15.12b)
	if (m_cbKnee.GetCurSel() >= 0) m_p.lcc.kneeMode = m_cbKnee.GetCurSel();
}

void CScAciPage::Notify(WPARAM w, LPARAM l)
{
	if (m_notify) m_notify->PostMessage(WM_MESSAGE_SC_ACI, w, l);
}

void CScAciPage::SetStatus(const std::wstring& s)
{
	if (!m_hWnd) return;
	CString old; m_lStatus.GetWindowText(old);
	if (old != s.c_str()) m_lStatus.SetWindowText(s.c_str());
}

void CScAciPage::SetCalibButton(const wchar_t* text, bool enabled)
{
	if (!m_hWnd) return;
	CString old; m_btnCalib.GetWindowText(old);
	if (old != text) m_btnCalib.SetWindowText(text);
	m_btnCalib.EnableWindow(enabled);
}

void CScAciPage::OnHScroll(UINT code, UINT, CScrollBar* bar)
{
	const LccParams was = m_p.lcc;
	ReadControls(); UpdateLabels();
	const CWnd* w = (const CWnd*)bar;
	const bool lccSlider = w && (w->m_hWnd == m_sDet.m_hWnd || w->m_hWnd == m_sKnee.m_hWnd || w->m_hWnd == m_sWin.m_hWnd);
	if (lccSlider) { if (m_p.lcc != was) Notify(5, 0); }
	else Notify(1, 0);
	if (code == TB_ENDTRACK || code == TB_THUMBPOSITION) Notify(9, 0);     // 15.12d: slider released - write the ini now
}

void CScAciPage::OnVScroll(UINT code, UINT pos, CScrollBar* bar) { OnHScroll(code, pos, bar); }

void CScAciPage::OnCheckOn()
{
	// вкл/выкл решает главное окно (нужен источник Hilbert I+Q); галка вернётся к фактическому состоянию через SetValues
	Notify(2, m_chkOn.GetCheck() == BST_CHECKED ? 1 : 0);
	if (GetParent()) GetParent()->SetFocus();
}

void CScAciPage::OnCheckRaster() { ReadControls(); Notify(1, 0); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnModeChange() { ReadControls(); Notify(1, 0); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnTgcZero() { Notify(3, 0); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnCalib() { Notify(4, 0); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnCheckLcc() { ReadControls(); UpdateLabels(); Notify(5, 1); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnCheckBias() { ReadControls(); Notify(5, 2); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnKneeMode() { ReadControls(); Notify(5, 3); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnFaMode() { const int m = m_cbFa.GetCurSel(); if (m >= 0) { m_faMode = m; Notify(6, m); } if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnCheckTint() { m_tint = m_chkTint.GetCheck() == BST_CHECKED; Notify(7, m_tint ? 1 : 0); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::SetFaMode(int mode) { m_faMode = mode; if (m_hWnd) m_cbFa.SetCurSel(mode); }
void CScAciPage::OnFaOrder() { const int o = m_cbFaOrd.GetCurSel(); if (o >= 0) { m_faOrder = o; Notify(8, o); } if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::SetFaOrder(int order) { m_faOrder = order; if (m_hWnd) m_cbFaOrd.SetCurSel(order); }
void CScAciPage::SetTint(bool on) { m_tint = on; if (m_hWnd) m_chkTint.SetCheck(on ? BST_CHECKED : BST_UNCHECKED); }
// 18.12 compound
void CScAciPage::OnCheckComp() { m_comp = m_chkComp.GetCheck() == BST_CHECKED; Notify(10, m_comp ? 1 : 0); if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnCompGeom() { const int g = m_cbCompGeom.GetCurSel(); if (g >= 0) { m_compGeom = g; Notify(11, g); } if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnCompRule() { const int r = m_cbCompRule.GetCurSel(); if (r >= 0) { m_compRule = r; Notify(12, r); } if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::OnCompTarget() { const int t = m_cbCompTgt.GetCurSel(); if (t >= 0) { m_compTgt = t; Notify(13, t); } if (GetParent()) GetParent()->SetFocus(); }
void CScAciPage::SetCompoundRule(int rule, int target)
{
	m_compRule = rule; m_compTgt = target;
	if (m_hWnd) { m_cbCompRule.SetCurSel(rule); m_cbCompTgt.SetCurSel(target); }
}
void CScAciPage::SetCompound(bool on, int geom)
{
	m_comp = on; m_compGeom = geom;
	if (m_hWnd) { m_chkComp.SetCheck(on ? BST_CHECKED : BST_UNCHECKED); m_cbCompGeom.SetCurSel(geom); }
}

HBRUSH CScAciPage::OnCtlColor(CDC* pDC, CWnd*, UINT)
{
	pDC->SetBkColor(GetSysColor(COLOR_WINDOW));
	return (HBRUSH)m_bg.GetSafeHandle();
}

BOOL CScAciPage::OnEraseBkgnd(CDC* pDC)
{
	CRect rc; GetClientRect(&rc);
	pDC->FillSolidRect(rc, GetSysColor(COLOR_WINDOW));
	return TRUE;
}
