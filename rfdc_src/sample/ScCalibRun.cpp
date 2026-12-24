// ScCalibRun.cpp - Calibration tab of ArtUs Studio: grid, Phantom pass, Air pass, Verify, set folder, active.json
// (18.12.2026, C:\rx\TASK_artus_studio_calibration_tab.md, items 2-6). Member functions of CsampleDlg; state in ScCalibRun.h,
// calculations in ScCalibMath.cpp (checked offline by tools\calib_test).
// Rules kept here: only standard SDK values (get_Values lists, focal zones of the current focus set); transmit side not touched
// beyond these standard controls; every action and error -> visible message (tab, title) + beep; all controls restored after
// the end or Abort; an existing set folder is never written by a new pass.
#include "stdafx.h"
#include "sample.h"
#include "sampleDlg.h"
#include "CBControls.h"
#include "CRFControls.h"
#include "ScIniStore.h"
#include "ScWatchdog.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")

CString ScStudioTitle(const wchar_t* status);     // sampleDlg.cpp

static const UINT_PTR kCalTitleTimer = 0x5C08;    // = kScTitleTimer in sampleDlg.cpp (the title message timer)

static std::wstring CalIniStr(const std::wstring& ini, const wchar_t* key, const wchar_t* def)
{
	wchar_t b[2048]; GetPrivateProfileStringW(L"calib", key, def, b, 2048, ini.c_str()); return b;
}
static double CalIniD(const std::wstring& ini, const wchar_t* key, double def)
{
	const std::wstring v = CalIniStr(ini, key, L""); return v.empty() ? def : _wtof(v.c_str());
}
static std::vector<std::wstring> CalSplit(const std::wstring& s)
{
	std::vector<std::wstring> r; std::wstring c;
	for (wchar_t ch : s + L",") { if (ch == L',') { while (!c.empty() && c.back() == L' ') c.pop_back(); size_t a = c.find_first_not_of(L' '); if (a != std::wstring::npos) r.push_back(c.substr(a)); c.clear(); } else c += ch; }
	return r;
}
template <class T> static HRESULT CalValues(T* ctrl, std::vector<long>& out)
{
	out.clear();
	if (!ctrl) return E_POINTER;
	IUsgValues* vals = NULL;
	HRESULT hr = ctrl->get_Values(&vals);
	if (FAILED(hr) || !vals) return FAILED(hr) ? hr : E_POINTER;
	LONG n = 0; vals->get_Count(&n);
	for (LONG i = 0; i < n; i++)
	{
		VARIANT it; VariantInit(&it);
		if (SUCCEEDED(vals->Item(i, &it)) && SUCCEEDED(VariantChangeType(&it, &it, 0, VT_I4))) out.push_back(it.lVal);
		VariantClear(&it);
	}
	vals->Release();
	return S_OK;
}
static HRESULT CalFreqs(IUsgProbeFrequency3* ctrl, std::vector<FREQUENCY3>& out)
{
	out.clear();
	if (!ctrl) return E_POINTER;
	IUsgValues* vals = NULL;
	HRESULT hr = ctrl->get_Values(&vals);
	if (FAILED(hr) || !vals) return FAILED(hr) ? hr : E_POINTER;
	LONG n = 0; vals->get_Count(&n);
	for (LONG i = 0; i < n; i++)
	{
		VARIANT it; VariantInit(&it);
		if (SUCCEEDED(vals->Item(i, &it)) && it.pvRecord) out.push_back(*(FREQUENCY3*)it.pvRecord);
		VariantClear(&it);
	}
	vals->Release();
	return S_OK;
}
static long CalNearest(const std::vector<long>& v, double want)
{
	long b = v.empty() ? 0 : v[0];
	for (long x : v) if (std::fabs(x - want) < std::fabs(b - want) - 1e-9) b = x;
	return b;
}
static std::wstring CalTs(const SYSTEMTIME& t, bool file)
{
	wchar_t b[40];
	if (file) swprintf_s(b, L"%04d%02d%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	else swprintf_s(b, L"%04d-%02d-%02dT%02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	return b;
}
static std::wstring CalFileVer(const std::wstring& f)
{
	DWORD h = 0, n = GetFileVersionInfoSizeW(f.c_str(), &h);
	if (!n) return L"unavailable";
	std::vector<BYTE> buf(n);
	VS_FIXEDFILEINFO* fi = NULL; UINT len = 0;
	if (!GetFileVersionInfoW(f.c_str(), 0, n, buf.data()) || !VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) || !fi) return L"unavailable";
	wchar_t b[64]; swprintf_s(b, L"%u.%u.%u.%u", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
	return b;
}
static std::string U8(const std::wstring& s) { return ScUtf8(s); }
static std::wstring CalNum(double v) { wchar_t b[32]; swprintf_s(b, L"%g", v); return b; }   // 18.12d
static std::string J(const std::wstring& s) { return ScJsonStr(s); }
static std::string Jd(double v, const char* fmt = "%.4g") { if (!std::isfinite(v)) return "null"; char b[48]; sprintf_s(b, fmt, v); return b; }

// ---------------------------------------------------------------- texts
std::wstring CsampleDlg::ScCalPointName(const ScCalPoint& p, bool file)
{
	const long fhz = p.actSet ? p.freqAct : p.f.nFrequency;
	const double fo = p.actSet ? p.focusAct : p.focusTarget;
	wchar_t b[200];
	if (file)
	{
		if (p.actSet) swprintf_s(b, L"calib_%s_%sMHz_P%ld_F%.0f_%s", ScAciProbeFile(m_cal.probe).c_str(), ScCal::MHz(fhz).c_str(), p.powerAct, fo, p.dens.c_str());
		else swprintf_s(b, L"calib_%s_%sMHz_%s_F%.0f_%s", ScAciProbeFile(m_cal.probe).c_str(), ScCal::MHz(fhz).c_str(), p.powerTag == 0 ? L"P0" : p.powerTag == 1 ? L"Pm10" : L"Pm6", fo, p.dens.c_str());
		std::wstring s = b; for (auto& c : s) if (c == L' ') c = L'-';
		return s;
	}
	if (p.actSet) swprintf_s(b, L"%s MHz, P %ld dB, F %.0f mm, %s", ScCal::MHz(fhz).c_str(), p.powerAct, fo, p.dens.c_str());
	else swprintf_s(b, L"%s MHz, %s, F ~%.0f mm, %s", ScCal::MHz(fhz).c_str(), p.powerTag == 0 ? L"P0" : p.powerTag == 1 ? L"P0-10 dB" : L"P0-6 dB", fo, p.dens.c_str());
	return b;
}

void CsampleDlg::ScCalMsg(const std::wstring& s, bool error, bool beep)
{
	ScLog(L"[CALIB] %s%s", error ? L"ERROR: " : L"", s.c_str());
	m_cal_page.SetStatus(s, error);
	SetWindowText(ScStudioTitle(s.c_str()));
	m_sc_title_hold = GetTickCount64() + 6000;
	::SetTimer(CDialog::m_hWnd, kCalTitleTimer, 6000, &CsampleDlg::ScTitleTimerProc);
	if (m_cmp_wnd.GetSafeHwnd()) m_cmp_wnd.SetSeriesStatus(s.c_str());
	ScMsgLine(s, error ? SC_MSG_ERROR : SC_MSG_INFO);     // 24.12c (TASK_artus_studio_fa_single.md, item 7): message line
	if (beep || error) MessageBeep(error ? MB_ICONHAND : MB_OK);
	SYSTEMTIME t; GetLocalTime(&t);
	if (m_cal.Running() || error) m_cal.log.push_back(CalTs(t, false) + L" " + (error ? L"ERROR: " : L"") + s);
}

std::wstring CsampleDlg::ScCalHeaderText()
{
	std::wstring probeName, serial = L"unavailable";
	if (probe)
	{
		BSTR b = NULL; if (SUCCEEDED(probe->get_Name(&b)) && b) { probeName = b; SysFreeString(b); }
		b = NULL; if (SUCCEEDED(probe->get_SerialNumber(0, &b)) && b) { if (SysStringLen(b)) serial = b; SysFreeString(b); }
	}
	std::wstring t = L"Probe: " + (probeName.empty() ? std::wstring(m_test_no_device ? L"- (test mode, no device)" : L"- (not connected)") : probeName) + L";  serial number: " + serial;
	t += L"\nApodization in use ([aci] apodization_in_use): " + (m_aci_apod_in_use.empty() ? std::wstring(L"unknown") : m_aci_apod_in_use);
	// apodization keys with sha256: the device block of header.json (registry, read only)
	std::wstring keys;
	if (!probeName.empty())
	{
		const std::wstring dj = ScFromUtf8(ScDeviceJson());
		size_t a = 0;
		while ((a = dj.find(L"\"registry_key\": \"", a)) != std::wstring::npos)
		{
			a += 17; const size_t e = dj.find(L'"', a); const std::wstring k = dj.substr(a, e - a);
			std::wstring h = L"?"; const size_t s = dj.find(L"\"sha256\": ", e);
			if (s != std::wstring::npos) { size_t q = s + 10; if (dj[q] == L'"') { const size_t qe = dj.find(L'"', q + 1); h = dj.substr(q + 1, 12) + L"..."; (void)qe; } else h = L"unavailable"; }
			keys += (keys.empty() ? L"" : L"; ") + k + L" sha256 " + h;
			a = e;
		}
	}
	t += L"\nApodization keys: " + (keys.empty() ? std::wstring(L"- (probe not connected)") : keys);
	wchar_t wd[MAX_PATH]; GetWindowsDirectoryW(wd, MAX_PATH);
	t += L"\nUsgfw2 SDK: " + (m_usgfw_ver.empty() ? std::wstring(L"unavailable") : m_usgfw_ver) + L";  driver artus.sys: " + CalFileVer(std::wstring(wd) + L"\\System32\\drivers\\artus.sys");
	t += L"\nSets: " + m_cal_root + L"\\<probe>\\<serial>\\<date_time>;  active sets: " + m_cal_root + L"\\active.json";
	return t;
}

// ---------------------------------------------------------------- ini [calib]
void CsampleDlg::ScCalLoadIni()
{
	const std::wstring& f = m_sc_ini;
	m_cal_root = CalIniStr(f, L"dir", L"C:\\rx\\calib");
	m_cal.npos = (std::max)(1, (std::min)(8, (int)CalIniD(f, L"positions", 3)));	// 21.12: 1..8
	m_cal.raw = (std::max)(0, (std::min)(20, (int)CalIniD(f, L"raw_frames", 5)));
	m_cal.skip = (std::max)(0, (int)CalIniD(f, L"skip_frames", 10));
	m_cal.frames = (std::max)(2, (int)CalIniD(f, L"frames", 20));
	m_cal.vFrames = (std::max)(1, (int)CalIniD(f, L"verify_frames", 5));
	m_cal_depth_mm = CalIniD(f, L"depth_mm", 50);
	m_cal_qc_corr = CalIniD(f, L"qc_corr_min", 0.99); m_cal_qc_excl = CalIniD(f, L"qc_excl_max", 0.10); m_cal_qc_env = CalIniD(f, L"qc_env_max", 0.5);
	m_cal_excl_db = CalIniD(f, L"excl_db", 3.0);
	{	// 18.12d: strip (width 4..20 mm, centre within +-15 mm of the centre of the array); out of range -> clipped, logged
		const double w = CalIniD(f, L"strip_mm", 8), x = CalIniD(f, L"strip_x_mm", 0);
		m_cal_strip_mm = (std::max)(4.0, (std::min)(20.0, w)); m_cal_strip_x_mm = (std::max)(-15.0, (std::min)(15.0, x));
		if (m_cal_strip_mm != w || m_cal_strip_x_mm != x)
			ScLog(L"[CALIB] ERROR in ini [calib]: strip_mm=%g (4..20) / strip_x_mm=%g (-15..15) - %g / %g used", w, x, m_cal_strip_mm, m_cal_strip_x_mm);
	}
	m_cal_ini_freq_off = CalSplit(CalIniStr(f, L"freq_off", L""));
	m_cal_ini_focus = CalSplit(CalIniStr(f, L"focus_mm", L"8,13,18,25,32"));
	m_cal_ini_focus_on = CalSplit(CalIniStr(f, L"focus_on", L"1,1,1,1,1"));
	m_cal_ini_power_on = CalSplit(CalIniStr(f, L"power_on", L"1,1,1"));
	m_cal_ini_dens = CalSplit(CalIniStr(f, L"densities", L"High,Standard"));
	m_cal_page.SetInputs(CalIniStr(f, L"phantom", L"CIRS 040GSE"), CalIniStr(f, L"temperature_c", L""), CalIniStr(f, L"comment", L""));
}

void CsampleDlg::ScCalSaveIni()
{
	ScCalGridUi g; m_cal_page.GetGrid(g);
	std::wstring off, fon, pon, dens;
	for (auto& it : g.freq) if (!it.on) off += (off.empty() ? L"" : L",") + it.text.substr(0, it.text.find(L' '));
	for (auto& it : g.focus) fon += std::wstring(fon.empty() ? L"" : L",") + (it.on ? L"1" : L"0");
	for (auto& it : g.power) pon += std::wstring(pon.empty() ? L"" : L",") + (it.on ? L"1" : L"0");
	for (auto& it : g.dens) if (it.on) dens += (dens.empty() ? L"" : L",") + it.text;
	if (m_cal_grid_sdk || m_test_no_device)
	{
		ScCalSyncIniVals();		// 18.12c
		ScIni::Put(L"calib", L"freq_off", off.c_str());
		ScIni::Put(L"calib", L"focus_on", fon.c_str());
		ScIni::Put(L"calib", L"power_on", pon.c_str());
		ScIni::Put(L"calib", L"densities", dens.c_str());
	}
	wchar_t b[32];
	swprintf_s(b, L"%d", g.positions); ScIni::Put(L"calib", L"positions", b);
	swprintf_s(b, L"%d", g.rawFrames); ScIni::Put(L"calib", L"raw_frames", b);
	ScIni::Put(L"calib", L"phantom", m_cal_page.Phantom().c_str());
	ScIni::Put(L"calib", L"temperature_c", m_cal_page.Temperature().c_str());
	ScIni::Put(L"calib", L"comment", m_cal_page.Comment().c_str());
	ScIni::PutDefault(L"calib", L"dir", m_cal_root.c_str());
	ScIni::PutDefaultD(L"calib", L"depth_mm", m_cal_depth_mm);
	ScIni::PutDefault(L"calib", L"focus_mm", L"8,13,18,25,32");
	ScIni::PutDefaultD(L"calib", L"skip_frames", m_cal.skip); ScIni::PutDefaultD(L"calib", L"frames", m_cal.frames); ScIni::PutDefaultD(L"calib", L"verify_frames", m_cal.vFrames);
	ScIni::PutDefaultD(L"calib", L"qc_corr_min", m_cal_qc_corr); ScIni::PutDefaultD(L"calib", L"qc_excl_max", m_cal_qc_excl); ScIni::PutDefaultD(L"calib", L"qc_env_max", m_cal_qc_env);
	ScIni::PutDefaultD(L"calib", L"excl_db", m_cal_excl_db);
	ScIni::PutDefaultD(L"calib", L"strip_mm", m_cal_strip_mm); ScIni::PutDefaultD(L"calib", L"strip_x_mm", m_cal_strip_x_mm);   // 18.12d
	m_cal.npos = g.positions; m_cal.raw = g.rawFrames;
}

// ---------------------------------------------------------------- grid from the standard SDK values
// 18.12c: actual transmit frequency from the registry (read only): F = 1000 / ((Pulse Period + 1) * 12.5) MHz (REG-1); NaN if not found
static double CalActualMHz(const std::wstring& probeName, long hz)
{
	if (probeName.empty()) return NAN;
	const std::wstring base = L"SYSTEM\\CurrentControlSet\\Services\\ArtUs\\Parameters\\Probes Data\\" + probeName + L"\\Beamformer Udata\\Frequencies";
	auto rd = [](const std::wstring& k, const wchar_t* n, DWORD& v) { DWORD sz = sizeof(v), t = 0; return RegGetValueW(HKEY_LOCAL_MACHINE, k.c_str(), n, RRF_RT_REG_DWORD, &t, &v, &sz) == ERROR_SUCCESS; };
	DWORD nf = 0;
	if (!rd(base, L"Frequencies Number", nf)) return NAN;
	for (DWORD i = 0; i < nf && i < 64; i++)
	{
		wchar_t k[32]; swprintf_s(k, L"\\Frequency %04u", i);
		DWORD fr = 0, per = 0;
		if (rd(base + k, L"Frequency", fr) && (long)fr == hz && rd(base + k, L"Pulse Period", per)) return 1000.0 / ((per + 1) * 12.5);
	}
	return NAN;
}
// grid text of a frequency: actual (as transmitted), nominal in brackets; "10.00 MHz (10)", "8.00 MHz (7.5)"
static std::wstring CalFreqText(double act, long hz)
{
	wchar_t b[64];
	if (std::isfinite(act)) swprintf_s(b, L"%.2f MHz (%s)", act, ScCal::MHz(hz).c_str());
	else swprintf_s(b, L"%s MHz", ScCal::MHz(hz).c_str());
	return b;
}

void CsampleDlg::ScCalBuildGrid(const wchar_t* why)
{
	// 18.12c: the current check states are kept (by the item text; frequency by its number) - a rebuild (Phantom pass, Air pass,
	// controls change) no longer resets the user's clicks; the ini values only for items that were not in the grid yet
	ScCalGridUi g; m_cal_page.GetGrid(g);
	ScCalGridUi n;
	n.positions = m_cal.npos; n.rawFrames = m_cal.raw;
	m_cal_freqs.clear(); m_cal_focus_mm.clear(); m_cal_powers.clear(); m_cal_dens.clear();
	const bool sdk = b_frequency_ctrl && b_power_ctrl && b_focus_ctrl && b_lines_density_ctrl && depth_ctrl;
	// test mode: the values L15-7H40-A5 S/N 9X-015 gave on 18.12 (log C:\rx\run_20261218\sc_interp.log); the ini key is read here too,
	// the grid is built at startup before the device code sets m_test_no_device
	const bool testMode = m_test_no_device || (!m_sc_ini.empty() && GetPrivateProfileIntW(L"test", L"no_device", 0, m_sc_ini.c_str()) != 0);
	const bool sim = !sdk && testMode;
	std::vector<FREQUENCY3> fr; HRESULT hf = S_OK;
	std::vector<double> zones; LONG mode = 0, set = 0;
	std::vector<long> pw, dv, dep;
	std::wstring probeName;
	if (sdk)
	{
		hf = CalFreqs(b_frequency_ctrl, fr);
		LONG cnt = 0;
		b_focus_ctrl->get_CurrentMode(&mode); b_focus_ctrl->get_FocusSet(mode, &set); b_focus_ctrl->GetFocalZonesCount(mode, set, &cnt);
		for (LONG i = 0; i < cnt; i++) { FOCAL_ZONE z{}; if (SUCCEEDED(b_focus_ctrl->GetFocalZone(mode, set, i, &z))) zones.push_back(z.nFocusPoint); }
		CalValues(b_power_ctrl, pw); CalValues(b_lines_density_ctrl, dv); CalValues(depth_ctrl, dep);
		if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_Name(&b)) && b) { probeName = b; SysFreeString(b); } }
	}
	else if (sim)
	{
		const long fs[6][2] = { { 7500000, 1 }, { 10000000, 1 }, { 12000000, 1 }, { 15000000, 1 }, { 7502000, 2 }, { 7510000, 258 } };
		for (auto& f : fs) { FREQUENCY3 q{}; q.nFrequency = f[0]; q.nThiMode = (THI_MODE)f[1]; fr.push_back(q); }
		mode = 1; zones = { 2, 5, 8, 13, 18, 25, 34, 44 };
		for (long v = -20; v <= 0; v++) pw.push_back(v);
		dv = { LINE_DENSITY_LOW, LINE_DENSITY_MEDIUM, LINE_DENSITY_STANDARD_FAST, LINE_DENSITY_STANDARD, LINE_DENSITY_HIGH };
		dep = { 20, 30, 40, 50, 60, 70, 80, 90, 100 };
		probeName = L"L15-7H40-A5";
	}
	std::wstring logs;
	if (sdk || sim)
	{
		const wchar_t* src = sim ? L"TEST MODE, simulated SDK values of L15-7H40-A5 (18.12)" : L"SDK";
		// fundamental only: nThiMode THI_MODE1 (= 1); harmonic (THI_MODE2, ITHI 0x102 ...) left out
		for (auto& f : fr)
		{
			wchar_t b[64]; swprintf_s(b, L"%ld Hz thi %ld; ", (long)f.nFrequency, (long)f.nThiMode); logs += b;
			if (f.nThiMode != THI_MODE1) continue;
			bool dup = false; for (auto& q : m_cal_freqs) if (q.nFrequency == f.nFrequency) dup = true;
			if (!dup) m_cal_freqs.push_back(f);
		}
		std::sort(m_cal_freqs.begin(), m_cal_freqs.end(), [](const FREQUENCY3& a, const FREQUENCY3& b) { return a.nFrequency < b.nFrequency; });
		std::wstring acts;
		for (auto& f : m_cal_freqs) acts += CalFreqText(CalActualMHz(probeName, f.nFrequency), f.nFrequency) + L"; ";
		ScLog(L"[CALIB] [%s] (%s) frequency get_Values hr=0x%08X: %s-> %d fundamental frequencies used (thi 1; harmonic left out): %s(actual from Pulse Period, nominal in brackets)",
			why, src, (unsigned)hf, logs.c_str(), (int)m_cal_freqs.size(), acts.c_str());
		for (auto& s : m_cal_ini_focus)
		{
			const double want = _wtof(s.c_str()); double best = -1;
			for (double z : zones) if (best < 0 || std::fabs(z - want) < std::fabs(best - want)) best = z;
			m_cal_focus_mm.push_back(best < 0 ? want : best);
		}
		std::wstring zs; for (double z : zones) { wchar_t b[16]; swprintf_s(b, L"%g ", z); zs += b; }
		ScLog(L"[CALIB] [%s] focus mode %ld set %ld: %d zones (mm): %s", why, mode, set, (int)zones.size(), zs.c_str());
		std::sort(pw.begin(), pw.end());
		std::wstring ps; for (long v : pw) { wchar_t b[16]; swprintf_s(b, L"%ld ", v); ps += b; }
		ScLog(L"[CALIB] [%s] power get_Values (dB): %s", why, ps.c_str());
		if (!pw.empty()) { const long p0 = pw.back(); m_cal_powers = { p0, CalNearest(pw, p0 - 10.0), CalNearest(pw, p0 - 6.0) }; }
		std::wstring dss;
		for (long v : dv) { m_cal_dens.push_back({ ScPlanDensityName(v), v }); dss += ScPlanDensityName(v) + L" "; }
		ScLog(L"[CALIB] [%s] density get_Values: %d: %s", why, (int)dv.size(), dss.c_str());
		m_cal.depthVal = dep.empty() ? 0 : CalNearest(dep, m_cal_depth_mm);
		std::wstring ds; for (long v : dep) { wchar_t b[16]; swprintf_s(b, L"%ld ", v); ds += b; }
		ScLog(L"[CALIB] [%s] depth get_Values (mm): %s-> %ld mm (ini [calib] depth_mm %g)", why, ds.c_str(), m_cal.depthVal, m_cal_depth_mm);
	}
	m_cal_grid_sdk = sdk && !m_cal_freqs.empty() && !m_cal_powers.empty() && !m_cal_dens.empty();
	const bool filled = (sdk || sim) && !m_cal_freqs.empty() && !m_cal_powers.empty() && !m_cal_dens.empty();
	auto isOff = [&](const std::wstring& t) { for (auto& o : m_cal_ini_freq_off) if (std::fabs(_wtof(o.c_str()) - _wtof(t.c_str())) < 0.05) return true; return false; };
	// state kept from the grid on the screen (same text; frequency: same number), else the ini value
	auto kept = [](const std::vector<ScCalGridUi::Item>& v, const std::wstring& t, bool num, bool& on)
	{
		for (auto& it : v)
			if (num ? std::fabs(_wtof(it.text.c_str()) - _wtof(t.c_str())) < 0.005 : it.text == t) { on = it.on; return true; }
		return false;
	};
	if (filled)
	{
		for (auto& f : m_cal_freqs)
		{
			ScCalGridUi::Item it; it.text = CalFreqText(CalActualMHz(probeName, f.nFrequency), f.nFrequency);
			if (!kept(g.freq, it.text, true, it.on)) it.on = !isOff(it.text);
			n.freq.push_back(it);
		}
		for (size_t i = 0; i < m_cal_focus_mm.size() && i < (size_t)CScCalibPage::kMaxFocus; i++)
		{
			ScCalGridUi::Item it; wchar_t b[32]; swprintf_s(b, L"%g mm", m_cal_focus_mm[i]); it.text = b;
			if (!kept(g.focus, it.text, false, it.on)) it.on = i >= m_cal_ini_focus_on.size() || m_cal_ini_focus_on[i] != L"0";
			n.focus.push_back(it);
		}
		wchar_t b[96];
		swprintf_s(b, L"P0 (%ld dB)", m_cal_powers[0]); n.power.push_back({ b, true, true });
		swprintf_s(b, L"P0-10 (%ld dB)", m_cal_powers[1]); n.power.push_back({ b, true, true });
		swprintf_s(b, L"%ld dB at 10 MHz F18", m_cal_powers[2]); n.power.push_back({ b, true, true });
		for (size_t i = 0; i < n.power.size(); i++)
			if (!(i < g.power.size() && g.power[i].text == n.power[i].text && (n.power[i].on = g.power[i].on, true)))
				n.power[i].on = !(i < m_cal_ini_power_on.size() && m_cal_ini_power_on[i] == L"0");
		for (auto& d : m_cal_dens)
		{
			if (n.dens.size() >= (size_t)CScCalibPage::kMaxDens) break;
			ScCalGridUi::Item it; it.text = d.first; it.on = false;
			if (!kept(g.dens, it.text, false, it.on)) for (auto& w : m_cal_ini_dens) if (_wcsicmp(w.c_str(), d.first.c_str()) == 0) it.on = true;
			n.dens.push_back(it);
		}
		wchar_t dt[120];
		if (sim) swprintf_s(dt, L"Depth: %ld mm (ini depth_mm %g) - TEST MODE: simulated values of L15-7H40-A5, passes need the device", m_cal.depthVal, m_cal_depth_mm);
		else swprintf_s(dt, L"Depth: %ld mm (ini depth_mm %g)", m_cal.depthVal, m_cal_depth_mm);
		n.depthText = dt;
	}
	else
	{
		// no device: the expected values (marked), so the tab can be seen and set up; passes need the device
		for (const wchar_t* t : { L"8.00 MHz (7.5)", L"10.00 MHz (10)", L"11.43 MHz (12)", L"13.33 MHz (15)" })
		{ ScCalGridUi::Item it; it.text = t; if (!kept(g.freq, t, true, it.on)) it.on = !isOff(t); n.freq.push_back(it); }
		for (size_t i = 0; i < m_cal_ini_focus.size() && i < (size_t)CScCalibPage::kMaxFocus; i++)
		{
			ScCalGridUi::Item it; it.text = m_cal_ini_focus[i] + L" mm";
			if (!kept(g.focus, it.text, false, it.on)) it.on = i >= m_cal_ini_focus_on.size() || m_cal_ini_focus_on[i] != L"0";
			n.focus.push_back(it);
		}
		n.power = { { L"P0 (0 dB)", true, true }, { L"P0-10 dB", true, true }, { L"P0-6 at 10 MHz F18", true, true } };
		for (size_t i = 0; i < n.power.size(); i++)
			if (!(i < g.power.size() && g.power[i].text == n.power[i].text && (n.power[i].on = g.power[i].on, true)))
				n.power[i].on = !(i < m_cal_ini_power_on.size() && m_cal_ini_power_on[i] == L"0");
		for (const wchar_t* t : { L"Low", L"Medium", L"Standard S", L"Standard", L"High" })
		{
			ScCalGridUi::Item it; it.text = t; it.on = false;
			if (!kept(g.dens, t, false, it.on)) for (auto& w : m_cal_ini_dens) if (_wcsicmp(w.c_str(), t) == 0) it.on = true;
			n.dens.push_back(it);
		}
		wchar_t dt[96]; swprintf_s(dt, L"Depth: %g mm (ini depth_mm; expected values - no device)", m_cal_depth_mm); n.depthText = dt;
	}
	m_cal_page.SetGrid(n);
	// 18.12c item 7: the "expected values" note goes once the values are read from the SDK
	if (m_cal_grid_sdk && m_cal_status_expected)
	{
		m_cal_status_expected = false;
		m_cal_page.SetStatus(L"Ready (values read from the SDK). Phantom pass: probe on the phantom with gel; Air pass: probe in air. Esc aborts a pass.", false);
	}
	ScCalSyncIniVals();
	ScCalUpdateCounts();
}

// 18.12c: m_cal_ini_* follow the grid (so a later rebuild of items not on the screen uses the user's latest choice, not the start values)
void CsampleDlg::ScCalSyncIniVals()
{
	ScCalGridUi g; m_cal_page.GetGrid(g);
	if (g.freq.empty()) return;
	std::vector<std::wstring> off, fon, pon, dens;
	for (auto& it : g.freq) if (!it.on) off.push_back(it.text.substr(0, it.text.find(L' ')));
	for (auto& it : g.focus) fon.push_back(it.on ? L"1" : L"0");
	for (auto& it : g.power) pon.push_back(it.on ? L"1" : L"0");
	for (auto& it : g.dens) if (it.on) dens.push_back(it.text);
	m_cal_ini_freq_off = off; m_cal_ini_focus_on = fon; m_cal_ini_power_on = pon; m_cal_ini_dens = dens;
}

void CsampleDlg::ScCalMakePoints(std::vector<ScCalPoint>& pts, std::vector<ScCalAir>& air)
{
	pts.clear(); air.clear();
	ScCalGridUi g; m_cal_page.GetGrid(g);
	if (!m_cal_grid_sdk) return;
	std::vector<FREQUENCY3> fr; for (size_t i = 0; i < g.freq.size() && i < m_cal_freqs.size(); i++) if (g.freq[i].on) fr.push_back(m_cal_freqs[i]);
	std::vector<double> fo; for (size_t i = 0; i < g.focus.size() && i < m_cal_focus_mm.size(); i++) if (g.focus[i].on) fo.push_back(m_cal_focus_mm[i]);
	std::sort(fo.begin(), fo.end()); fo.erase(std::unique(fo.begin(), fo.end()), fo.end());
	std::vector<std::pair<std::wstring, long>> ds; for (size_t i = 0; i < g.dens.size() && i < m_cal_dens.size(); i++) if (g.dens[i].on) ds.push_back(m_cal_dens[i]);
	const bool p0 = g.power.size() > 0 && g.power[0].on, p10 = g.power.size() > 1 && g.power[1].on, p6 = g.power.size() > 2 && g.power[2].on;
	for (auto& f : fr)
		for (auto& d : ds)
		{
			for (double x : fo)
				for (int tag : { 0, 1 })
				{
					if ((tag == 0 && !p0) || (tag == 1 && !p10)) continue;
					ScCalPoint p; p.f = f; p.densVal = d.second; p.dens = d.first; p.focusTarget = x; p.powerTag = tag; pts.push_back(p);
				}
			ScCalAir a; a.f = f; a.densVal = d.second; a.dens = d.first; air.push_back(a);
		}
	if (p6 && !fr.empty() && !ds.empty())
	{
		// the -6 dB point: 10 MHz (or the nearest selected), High (or the first selected), focus nearest to 18 mm
		const FREQUENCY3* bf = &fr[0]; for (auto& f : fr) if (std::fabs(f.nFrequency - 1e7) < std::fabs(bf->nFrequency - 1e7)) bf = &f;
		const std::pair<std::wstring, long>* bd = &ds[0]; for (auto& d : ds) if (d.first == L"High") bd = &d;
		double bfo = 18; if (!fo.empty()) { bfo = fo[0]; for (double x : fo) if (std::fabs(x - 18) < std::fabs(bfo - 18)) bfo = x; }
		ScCalPoint p; p.f = *bf; p.densVal = bd->second; p.dens = bd->first; p.focusTarget = bfo; p.powerTag = 2;
		// right after its P0 / -10 neighbours (one switch less)
		size_t at = pts.size();
		for (size_t i = 0; i < pts.size(); i++) if (pts[i].f.nFrequency == p.f.nFrequency && pts[i].densVal == p.densVal && pts[i].focusTarget == bfo) at = i + 1;
		pts.insert(pts.begin() + at, p);
	}
}

void CsampleDlg::ScCalUpdateCounts()
{
	ScCalGridUi g; m_cal_page.GetGrid(g);
	int nf = 0, nfo = 0, nd = 0;
	for (auto& i : g.freq) nf += i.on; for (auto& i : g.focus) nfo += i.on; for (auto& i : g.dens) nd += i.on;
	const int np2 = (g.power.size() > 0 && g.power[0].on) + (g.power.size() > 1 && g.power[1].on);
	const int six = (g.power.size() > 2 && g.power[2].on && nf && nd) ? 1 : 0;
	const int pts = nf * nd * nfo * np2 + six, airPts = nf * nd;
	const double fps = m_plan_fps > 1 ? m_plan_fps : 25.0;
	const double perPt = 0.8 + (m_cal.skip + m_cal.frames) / fps + 1.5;
	const double tPh = pts * g.positions * perPt + g.positions * 20.0, tAir = airPts * perPt + 20, tVer = pts * (0.8 + (m_cal.skip + m_cal.vFrames) / fps + 1.0) + 20;
	const double frameMb = 3.2 * (m_cal_depth_mm / 40.0);
	const double rawGb = pts * g.positions * g.rawFrames * frameMb / 1024.0;
	wchar_t b[800];
	// 18.12d: random error of the profile for the strip width and positions (0.14 dB rms at 3 positions over the full width 38.4 mm)
	swprintf_s(b, L"Phantom pass: %d points x %d positions = %d recordings (%d+%d frames each), about %.0f min; raw I+Q: %s%.1f GB\n"
		L"Strip %g mm at %+g mm: random error of the profile ~%.2f dB rms with %d position(s) (full width, 3 positions: 0.14 dB)\n"
		L"Air pass: %d points (about %.0f min); Verify: %d points, 1 position (about %.0f min)%s",
		pts, g.positions, pts * g.positions, m_cal.skip, m_cal.frames, tPh / 60, g.rawFrames ? L"~" : L"off, ", g.rawFrames ? rawGb : 0.0,
		m_cal_strip_mm, m_cal_strip_x_mm, ScCal::StripRandomErrDb(m_cal_strip_mm, g.positions), g.positions,
		airPts, tAir / 60, pts, tVer / 60, m_plan_fps > 1 ? L"" : L"  (time at 25 frames/s - not measured yet)");
	m_cal_page.SetCounts(b);
	m_cal_npoints = pts;
}

void CsampleDlg::ScCalUpdateActive(const wchar_t* why)
{
	m_cal_active_ok = false; m_cal_active_dir.clear(); m_cal_active = ScCal::SetInfo();
	std::wstring probeName;
	if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_Name(&b)) && b) { probeName = b; SysFreeString(b); } }
	std::wstring t;
	const std::wstring aj = m_cal_root + L"\\active.json";
	if (GetFileAttributesW(aj.c_str()) == INVALID_FILE_ATTRIBUTES) t = L"Active set: none (" + aj + L" not found) - ACI uses the single profiles in " + m_aci_dir + L" (fallback)";
	else if (probeName.empty()) t = L"Active set: probe not connected - read when it is";
	else if (!ScCal::ActiveSet(aj, probeName, m_cal_active_dir)) t = L"Active set: none for " + probeName + L" in active.json - fallback to " + m_aci_dir;
	else
	{
		std::wstring err;
		m_cal_active_ok = ScCal::LoadIndex(m_cal_active_dir, m_cal_active, &err);
		wchar_t b[64]; swprintf_s(b, L" (%d profiles)", (int)m_cal_active.e.size());
		t = m_cal_active_ok ? L"Active set: " + m_cal_active_dir + b : L"Active set ERROR: " + err + L" - fallback";
	}
	m_cal_active_note = t;
	m_cal_page.SetActiveText(t);
	ScLog(L"[CALIB] [%s] %s", why, t.c_str());
}

// ---------------------------------------------------------------- start
void CsampleDlg::ScCalInit()
{
	ScCalLoadIni();
	TCITEM tc; tc.mask = TCIF_TEXT; tc.pszText = (LPWSTR)L"Calibration";
	m_cal_tab_idx = m_main_tab_ctrl.GetItemCount();
	m_main_tab_ctrl.InsertItem(m_cal_tab_idx, &tc);
	CRect pr; m_b_controls->GetWindowRect(&pr); m_main_tab_ctrl.ScreenToClient(&pr);
	m_cal_page.CreatePage(&m_main_tab_ctrl, this, pr, GetFont());
	m_cal_page.ShowWindow(SW_HIDE);
	m_cal_page.SetHeader(ScCalHeaderText());
	ScCalLoadIni();
	ScCalBuildGrid(L"startup");
	ScCalUpdateActive(L"startup");
	m_cal_page.SetProgress(L"idle");
	m_cal_status_expected = !m_cal_grid_sdk;
	m_cal_page.SetStatus(m_cal_grid_sdk ? L"Ready. Phantom pass: probe on the phantom with gel; Air pass: probe in air. Esc aborts a pass." :
		(m_test_no_device || GetPrivateProfileIntW(L"test", L"no_device", 0, m_sc_ini.c_str()) != 0) ? L"TEST MODE (no device): grid filled with the simulated SDK values of L15-7H40-A5 (18.12). The passes need the device and B scanning." :
		L"Grid shows the expected values: the probe is not connected. The passes need the device and B scanning.", false);
	ScCalSaveIni();
}

bool CsampleDlg::ScCalRfFull(std::wstring& note)
{
	note.clear();
	if (!m_pUsgWindowRF) { note = L"RF window control not available"; return false; }
	ScRfWin cur, full; long depth = 0;
	if (!ScRfWinRead(cur, full, depth)) { note = L"RF window not read"; return false; }
	if (cur == full) return true;
	const HRESULT hr = m_pUsgWindowRF->SetWindow(full.l1, full.l2, full.d1, full.d2);
	ScRfWin got, f2; long d2 = 0; ScRfWinRead(got, f2, d2);
	if (FAILED(hr) || !(got == full)) { wchar_t b[200]; swprintf_s(b, L"the SDK did not accept the full-frame RF window (hr 0x%08X), window %s", (unsigned)hr, got.Str().c_str()); note = b; return false; }
	m_nLineIndex = (full.l2 - full.l1) / 2; number_of_RF_rows = full.l2 - full.l1;
	note = L"RF window " + cur.Str() + L" -> full frame " + full.Str();
	ScLog(L"[CALIB] %s", note.c_str());
	return true;
}

bool CsampleDlg::ScCalSave(std::wstring& err)
{
	ScCalSaved& s = m_cal.saved;
	s = ScCalSaved();
	if (b_frequency_ctrl) s.fOk = SUCCEEDED(b_frequency_ctrl->get_Current(&s.f));
	if (b_focus_ctrl)
	{
		LONG cnt = 0;
		if (SUCCEEDED(b_focus_ctrl->get_CurrentMode(&s.focusMode)) && SUCCEEDED(b_focus_ctrl->get_FocusSet(s.focusMode, &s.focusSet)) && SUCCEEDED(b_focus_ctrl->GetFocalZonesCount(s.focusMode, s.focusSet, &cnt)) && cnt > 0)
		{ s.focusState.assign(cnt, 0); s.focusOk = SUCCEEDED(b_focus_ctrl->GetFocusState(s.focusMode, s.focusSet, cnt, s.focusState.data())); }
	}
	if (b_power_ctrl) s.powerOk = SUCCEEDED(b_power_ctrl->get_Current(&s.power));
	if (b_lines_density_ctrl) s.densOk = SUCCEEDED(b_lines_density_ctrl->get_Current(&s.dens));
	if (depth_ctrl) s.depthOk = SUCCEEDED(depth_ctrl->get_Current(&s.depth));
	if (scan_type_ctrl) s.scanOk = SUCCEEDED(scan_type_ctrl->get_Current(&s.scan));
	if (b_icontrast_ctrl) s.iconOk = SUCCEEDED(b_icontrast_ctrl->get_Current(&s.icon));
	s.src = rf_data_source_point_id;
	{ ScRfWin full; long d = 0; s.winOk = ScRfWinRead(s.win, full, d); }
	s.aci = m_aci_on; s.own = m_own_on;
	s.ok = s.fOk && s.focusOk && s.powerOk && s.densOk && s.depthOk;
	if (!s.ok) err = L"current frequency / focus / power / density / depth not read - nothing changed";
	wchar_t b[400];
	swprintf_s(b, L"saved: %s MHz thi %ld, focus mode %ld set %ld, power %ld dB, density %s, depth %ld mm, scan type %ld, iContrast %ld, RF source %d, RF window %s, ACI %s, F4 %s",
		ScCal::MHz(s.f.nFrequency).c_str(), (long)s.f.nThiMode, s.focusMode, s.focusSet, s.power, ScPlanDensityName(s.dens).c_str(), s.depth, s.scan, s.icon, s.src,
		s.winOk ? s.win.Str().c_str() : L"?", s.aci ? L"on" : L"off", s.own ? L"on" : L"off");
	ScLog(L"[CALIB] controls %s", b);
	return s.ok;
}

std::wstring CsampleDlg::ScCalRestore()
{
	ScWdScope wd_(L"ScCalRestore (SDK controls)");
	ScCalSaved& s = m_cal.saved;
	if (!s.ok) return L"";
	std::wstring bad;
	auto setL = [&](auto* ctrl, const wchar_t* name, bool ok, LONG v)
	{
		if (!ok || !ctrl) return;
		LONG c = 0; ctrl->get_Current(&c);
		if (c != v) ctrl->put_Current(v);
		LONG bk = 0; ctrl->get_Current(&bk);
		if (bk != v) { wchar_t b[96]; swprintf_s(b, L"%s %ld (read %ld); ", name, v, bk); bad += b; }
	};
	setL(scan_type_ctrl, L"scan type", s.scanOk, s.scan);
	setL(b_lines_density_ctrl, L"density", s.densOk, s.dens);
	setL(depth_ctrl, L"depth", s.depthOk, s.depth);
	if (s.fOk && b_frequency_ctrl)
	{
		FREQUENCY3 c{}; b_frequency_ctrl->get_Current(&c);
		if (c.nFrequency != s.f.nFrequency || c.nThiMode != s.f.nThiMode) b_frequency_ctrl->put_Current(s.f);
		FREQUENCY3 bk{}; b_frequency_ctrl->get_Current(&bk);
		if (bk.nFrequency != s.f.nFrequency) bad += L"frequency; ";
	}
	if (s.focusOk && b_focus_ctrl)
	{
		b_focus_ctrl->put_CurrentMode(s.focusMode); b_focus_ctrl->put_FocusSet(s.focusMode, s.focusSet);
		b_focus_ctrl->SetFocusState(s.focusMode, s.focusSet, (LONG)s.focusState.size(), s.focusState.data());
		std::vector<LONG> bk(s.focusState.size(), 0);
		b_focus_ctrl->GetFocusState(s.focusMode, s.focusSet, (LONG)bk.size(), bk.data());
		if (bk != s.focusState) bad += L"focus; ";
	}
	setL(b_power_ctrl, L"power", s.powerOk, s.power);
	setL(b_icontrast_ctrl, L"iContrast", s.iconOk, s.icon);
	if (rf_data_source_point_id != s.src) { SetRfDataSourceByPointId(s.src); if (m_rf_controls) m_rf_controls->RfDataSourcePointUpdateGui(); }
	if (s.winOk && m_pUsgWindowRF)
	{
		ScRfWin cur, full; long d = 0;
		if (ScRfWinRead(cur, full, d) && !(cur == s.win))
		{
			m_pUsgWindowRF->SetWindow(s.win.l1, s.win.l2, s.win.d1, s.win.d2);
			ScRfWin got; ScRfWinRead(got, full, d);
			if (!(got == s.win)) bad += L"RF window " + s.win.Str() + L" (now " + got.Str() + L"); ";
			else { m_nLineIndex = (s.win.l2 - s.win.l1) / 2; number_of_RF_rows = s.win.l2 - s.win.l1; }
		}
	}
	if (s.own != m_own_on) { m_own_on = s.own; ScOwnApply(L"calibration: restore"); }
	if (s.aci && !m_aci_on) ScAciSetOn(true, L"calibration: restore");
	B_FrequencyUpdateGUI(); B_PowerUpdateGUI(); B_FocusUpdateGUI(); B_LinesDensityUpdateGUI(); DepthUpdateGUI(); ScanTypeUpdateGUI(); B_iContrastUpdateGUI();
	ScMetaUpdate(L"calibration: restore", true);
	s.ok = false;
	std::wstring t = bad.empty() ? L"all controls restored (frequency, focus, power, density, depth, scan type, iContrast, RF source and window, ACI, F4)"
		: L"controls restored EXCEPT: " + bad;
	ScLog(L"[CALIB] %s", t.c_str());
	return t;
}

bool CsampleDlg::ScCalForce(std::wstring& err)
{
	ScWdScope wd_(L"ScCalForce (SDK controls)");
	std::wstring done;
	if (m_aci_on) { ScAciSetOn(false, L"calibration"); done += L"ACI chain off; "; }
	if (scan_type_ctrl)
	{
		LONG v = 0; scan_type_ctrl->get_Current(&v);
		if (v != SCAN_TYPE_NORMAL) { scan_type_ctrl->put_Current(SCAN_TYPE_NORMAL); LONG bk = 0; scan_type_ctrl->get_Current(&bk); if (bk != SCAN_TYPE_NORMAL) { err = L"scan type B Standard not accepted"; return false; } done += L"B Standard (no compound); "; }
	}
	ForcePostprocOff(L"calibration");
	if (m_pp_bad) { err = L"SDK post-processing (FrameAvg etc.) not off: " + m_pp_text; return false; }
	if (b_icontrast_ctrl)
	{
		std::vector<long> v; CalValues(b_icontrast_ctrl, v);
		const long want = v.empty() ? 0 : CalNearest(v, 0);
		LONG c = 0; b_icontrast_ctrl->get_Current(&c);
		if (c != want) { b_icontrast_ctrl->put_Current(want); LONG bk = 0; b_icontrast_ctrl->get_Current(&bk); if (bk != want) { err = L"iContrast 0 not accepted"; return false; } done += L"iContrast 0; "; }
	}
	if (!ScIqPointOk())     // 22.12e (TASK_artus_studio_pc_hilbert.md): point 3 (Hilbert on PC) and 4 (device I+Q) both accepted; else iq_source
	{
		const int want = ScIqPoint();
		SetRfDataSourceByPointId(want); if (m_rf_controls) m_rf_controls->RfDataSourcePointUpdateGui();
		done += L"RF source " + ScIqPointName(want) + L"; ";
	}
	if (depth_ctrl && m_cal.depthVal > 0)
	{
		LONG c = 0; depth_ctrl->get_Current(&c);
		if (c != m_cal.depthVal) { depth_ctrl->put_Current(m_cal.depthVal); LONG bk = 0; depth_ctrl->get_Current(&bk); if (bk != m_cal.depthVal) { err = L"depth not accepted"; return false; } wchar_t b[48]; swprintf_s(b, L"depth %ld mm; ", m_cal.depthVal); done += b; }
	}
	std::wstring note;
	if (!ScCalRfFull(note)) { err = note; return false; }
	if (!note.empty()) done += L"full-frame RF window; ";
	ScanTypeUpdateGUI(); B_iContrastUpdateGUI(); DepthUpdateGUI();
	ScLog(L"[CALIB] forced: %s", done.empty() ? L"(all already as needed)" : done.c_str());
	return true;
}

bool CsampleDlg::ScCalApplyPoint(const FREQUENCY3& fw, long dens, double focusMm, int powerTag, long& powerAct, double& focusAct, std::wstring& err)
{
	ScWdScope wd_(L"ScCalApplyPoint (SDK controls)");
	if (!b_lines_density_ctrl || !b_frequency_ctrl || !b_power_ctrl || !b_focus_ctrl) { err = L"SDK controls not created"; return false; }
	wchar_t b[300];
	LONG cur = 0; b_lines_density_ctrl->get_Current(&cur);
	if (cur != dens)
	{
		const HRESULT hr = b_lines_density_ctrl->put_Current(dens); LONG bk = 0; b_lines_density_ctrl->get_Current(&bk);
		if (FAILED(hr) || bk != dens) { swprintf_s(b, L"line density %s not accepted (read %s, hr 0x%08X)", ScPlanDensityName(dens).c_str(), ScPlanDensityName(bk).c_str(), (unsigned)hr); err = b; return false; }
	}
	FREQUENCY3 fc{}; b_frequency_ctrl->get_Current(&fc);
	if (fc.nFrequency != fw.nFrequency || fc.nThiMode != fw.nThiMode)
	{
		const HRESULT hr = b_frequency_ctrl->put_Current(fw); FREQUENCY3 bk{}; b_frequency_ctrl->get_Current(&bk);
		if (FAILED(hr) || bk.nFrequency != fw.nFrequency) { swprintf_s(b, L"frequency %s MHz not accepted (read %s MHz, hr 0x%08X)", ScCal::MHz(fw.nFrequency).c_str(), ScCal::MHz(bk.nFrequency).c_str(), (unsigned)hr); err = b; return false; }
	}
	LONG mode = 0, set = 0, cnt = 0;
	b_focus_ctrl->get_CurrentMode(&mode); b_focus_ctrl->get_FocusSet(mode, &set); b_focus_ctrl->GetFocalZonesCount(mode, set, &cnt);
	if (cnt <= 0) { err = L"no focal zones"; return false; }
	int bi = -1; double bmm = 0;
	for (LONG i = 0; i < cnt; i++) { FOCAL_ZONE z{}; if (SUCCEEDED(b_focus_ctrl->GetFocalZone(mode, set, i, &z)) && (bi < 0 || std::fabs(z.nFocusPoint - focusMm) < std::fabs(bmm - focusMm))) { bi = i; bmm = z.nFocusPoint; } }
	if (bi < 0) { err = L"focal zones not read"; return false; }
	std::vector<LONG> st(cnt, 0), now(cnt, 0); st[bi] = 1;
	b_focus_ctrl->GetFocusState(mode, set, cnt, now.data());
	if (now != st) b_focus_ctrl->SetFocusState(mode, set, cnt, st.data());
	focusAct = B_FocusGet();
	if (std::fabs(focusAct - bmm) > 0.01) { swprintf_s(b, L"focus %g mm not accepted (read %g mm)", bmm, focusAct); err = b; return false; }
	std::vector<long> pv; CalValues(b_power_ctrl, pv);
	if (pv.empty()) { err = L"power values not read"; return false; }
	const long p0 = *std::max_element(pv.begin(), pv.end());
	const long want = powerTag == 0 ? p0 : CalNearest(pv, p0 - (powerTag == 1 ? 10.0 : 6.0));
	LONG pc = 0; b_power_ctrl->get_Current(&pc);
	if (pc != want) b_power_ctrl->put_Current(want);
	LONG pb = 0; b_power_ctrl->get_Current(&pb);
	if (pb != want) { swprintf_s(b, L"power %ld dB not accepted (read %ld dB)", want, pb); err = b; return false; }
	powerAct = pb;
	B_FrequencyUpdateGUI(); B_PowerUpdateGUI(); B_FocusUpdateGUI(); B_LinesDensityUpdateGUI();
	ScLog(L"[CALIB] set: %s MHz thi %ld, %s, focus %g mm (zone %d of %ld, mode %ld set %ld), power %ld dB", ScCal::MHz(fw.nFrequency).c_str(), (long)fw.nThiMode,
		ScPlanDensityName(dens).c_str(), focusAct, bi, cnt, mode, set, powerAct);
	return true;
}

std::wstring CsampleDlg::ScCalProgress()
{
	wchar_t b[200];
	const int n = m_cal.kind == CK_AIR ? (int)m_cal.air.size() : (int)m_cal.pts.size();
	const wchar_t* kd = m_cal.kind == CK_PHANTOM ? L"Phantom" : m_cal.kind == CK_AIR ? L"Air" : L"Verify";
	if (m_cal.kind == CK_PHANTOM) swprintf_s(b, L"%s: point %d / %d, position %d / %d", kd, (std::min)(m_cal.k + 1, n), n, m_cal.pos + 1, m_cal.npos);
	else swprintf_s(b, L"%s: point %d / %d", kd, (std::min)(m_cal.k + 1, n), n);
	return b;
}

// 18.12d: strip on the image - lines at strip_x_mm +- strip_mm / 2 and the live verdict (green / yellow / red), or off
void CsampleDlg::ScCalStripOverlay(bool on)
{
	if (!on) { m_own.SetStripOverlay(false, 0, 0, L"", 0); return; }
	const double x1 = m_cal_strip_x_mm - m_cal_strip_mm / 2, x2 = m_cal_strip_x_mm + m_cal_strip_mm / 2;
	wchar_t b[300];
	if (m_cal.st != CST_CONTINUE) { swprintf_s(b, L"Calibration strip %g mm: recording", m_cal_strip_mm); m_own.SetStripOverlay(true, x1, x2, b, RGB(120, 200, 255)); return; }
	if (!m_cal_strip.ok) { swprintf_s(b, L"Calibration strip %g mm: waiting for a frame (I+Q)", m_cal_strip_mm); m_own.SetStripOverlay(true, x1, x2, b, RGB(200, 200, 200)); return; }
	const COLORREF col = m_cal_strip.verdict == 0 ? RGB(60, 220, 60) : m_cal_strip.verdict == 1 ? RGB(255, 210, 0) : RGB(255, 70, 60);
	m_own.SetStripOverlay(true, x1, x2, ScCal::StripVerdictText(m_cal_strip), col);
}

LRESULT CsampleDlg::OnScCalStrip(WPARAM w, LPARAM l)
{
	ScCalRun& c = m_cal;
	if ((int)l != m_cal_strip_id) return 0;
	m_cal_strip_wait = false;
	if (!c.Running() || c.st != CST_CONTINUE || c.kind == CK_AIR) return 0;     // the pass went on: its own capture is not touched
	std::vector<std::vector<BYTE>> frames; AciIqGeom g; std::wstring err;
	if (!m_own.TakeGrab(frames, g, err) || !w || frames.empty()) { m_cal_strip.ok = false; ScCalStripOverlay(true); return 0; }
	AciInput a;
	a.I = (const int16_t*)frames[0].data() + 2; a.Q = (const int16_t*)frames[0].data() + 3;
	a.beamStride = g.pitchBytes / 2; a.sampleStride = 2; a.L = g.samples; a.R = g.beams; a.dzMm = g.dzMm; a.dxMm = g.dxMm; a.z0Mm = g.z0Mm;
	int s0 = 0, s1 = 0;
	ScCal::StripStats s;
	if (ScCal::StripBeams(g.beams, g.dxMm, m_cal_strip_mm, m_cal_strip_x_mm, s0, s1))
	{
		const double zEnd = g.z0Mm + (g.samples - 1) * g.dzMm;
		const double z2 = m_cal.depthVal > 0 ? (std::min)((double)m_cal.depthVal, zEnd) : zEnd;
		ScCal::StripUniformity(ScCal::StripView(a, s0, s1), s, m_cal_excl_db, m_aci.c.levelFloor, 2.0, z2);
	}
	m_cal_strip = s; m_cal_strip_c0 = s0; m_cal_strip_c1 = s1;
	ScCalStripOverlay(true);
	if (s.ok && s.verdict != m_cal_strip_last)
	{
		m_cal_strip_last = s.verdict;
		ScLog(L"[CALIB] strip %g mm at %+g mm (beams %d..%d): %s", m_cal_strip_mm, m_cal_strip_x_mm, s0, s1 - 1, ScCal::StripVerdictText(s).c_str());
	}
	return 0;
}

void CsampleDlg::ScCalPrompt()
{
	m_cal.st = CST_CONTINUE;
	// 18.12d: live strip uniformity from now on (phantom, verify)
	m_cal_strip = ScCal::StripStats(); m_cal_strip_last = -1; m_cal_strip_t = 0;
	if (m_cal.kind != CK_AIR) ScCalStripOverlay(true); else ScCalStripOverlay(false);
	std::wstring t;
	if (m_cal.kind == CK_PHANTOM)
	{
		wchar_t b[200];
		if (m_cal.pos == 0) swprintf_s(b, L"Position 1 / %d: probe on the phantom (%s) with gel, hold it still, then press Continue", m_cal.npos, m_cal.phantom.c_str());
		else swprintf_s(b, L"Move the probe to position %d / %d (shift sideways ~1 cm), then press Continue", m_cal.pos + 1, m_cal.npos);
		t = b;
	}
	else if (m_cal.kind == CK_AIR) t = L"Wipe the gel off, probe in air face up, then press Continue";
	else t = L"Verify: probe on the phantom (one position, gel), then press Continue";
	m_cal_page.SetProgress(L">>> " + t);
	m_cal_page.SetRunning(true, true, false);
	m_main_tab_ctrl.SetCurSel(m_cal_tab_idx); { NMHDR nm{}; LRESULT r = 0; OnSelchangeTabcontrol(&nm, &r); }
	ScCalMsg(t, false, false);
	MessageBeep(MB_ICONASTERISK);
}

void CsampleDlg::ScCalStart(ScCalKind kind)
{
	const wchar_t* kd = kind == CK_PHANTOM ? L"Phantom pass" : kind == CK_AIR ? L"Air pass" : L"Verify";
	if (m_cal.Running()) { ScCalMsg(std::wstring(kd) + L": a pass is running - Abort (Esc) first", true); return; }
	if (m_test_no_device) { ScCalMsg(std::wstring(kd) + L" not started: test mode (ini [test] no_device=1) - no device", true); return; }
	std::wstring why;
	if (!PlanScanning(&why)) { ScCalMsg(std::wstring(kd) + L" not started: " + why + L" - start B scanning", true); return; }
	if (m_plan_state != PS_IDLE) { ScCalMsg(std::wstring(kd) + L" not started: a plan is running", true); return; }
	if (m_rec.Active()) { ScCalMsg(std::wstring(kd) + L" not started: input recording is running", true); return; }
	if (m_own.CalibBusy()) { ScCalMsg(std::wstring(kd) + L" not started: ACI tab calibration (CIRS) is running", true); return; }
	ScCalSaveIni();
	ScCalBuildGrid(kd);
	ScCalRun& c = m_cal;
	std::vector<ScCalPoint> pts; std::vector<ScCalAir> air;
	ScCalMakePoints(pts, air);
	if (!m_cal_grid_sdk) { ScCalMsg(std::wstring(kd) + L" not started: SDK values not read (frequency / power / density / focus)", true); return; }
	if (kind == CK_PHANTOM && pts.empty()) { ScCalMsg(L"Phantom pass not started: no points selected in the grid", true); return; }
	if (kind == CK_AIR && air.empty()) { ScCalMsg(L"Air pass not started: no frequency / density selected", true); return; }
	std::wstring probeName, serial;
	if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_Name(&b)) && b) { probeName = b; SysFreeString(b); } b = NULL; if (SUCCEEDED(probe->get_SerialNumber(0, &b)) && b) { serial = b; SysFreeString(b); } }
	if (probeName.empty()) { ScCalMsg(std::wstring(kd) + L" not started: probe name not read", true); return; }
	// set for Verify: this run's set with profiles, else the active set
	ScCal::SetInfo vs;
	if (kind == CK_VERIFY)
	{
		std::wstring err, dir = (!c.setDir.empty() && c.setHasPhantom) ? c.setDir : L"";
		if (dir.empty()) { if (!ScCal::ActiveSet(m_cal_root + L"\\active.json", probeName, dir)) { ScCalMsg(L"Verify not started: no set - run Phantom pass or Make active", true); return; } }
		if (!ScCal::LoadIndex(dir, vs, &err)) { ScCalMsg(L"Verify not started: " + err, true); return; }
		AciProfile t; if (!t.Load(m_aci_target_file, &err)) { ScCalMsg(L"Verify not started: target T not loaded - " + err, true); return; }
		c.verifyDir = dir;
		// Verify points: the set's own points (exact profiles)
		pts.clear();
		for (auto& e : vs.e)
		{
			ScCalPoint p; bool found = false;
			for (auto& f : m_cal_freqs) if (std::labs((long)f.nFrequency - e.freqHz) < 1000) { p.f = f; found = true; }
			for (auto& d : m_cal_dens) if (_wcsicmp(d.first.c_str(), e.density.c_str()) == 0) { p.densVal = d.second; p.dens = d.first; }
			if (!found || !p.densVal) continue;
			p.focusTarget = e.focusMm;
			p.powerTag = -1; p.powerAct = (long)std::lround(e.powerDb); p.file = vs.dir + L"\\" + e.file;
			pts.push_back(p);
		}
		if (pts.empty()) { ScCalMsg(L"Verify not started: no set point matches the SDK values of this probe", true); return; }
	}
	std::wstring err;
	if (!ScCalSave(err)) { ScCalMsg(std::wstring(kd) + L" not started: " + err, true); return; }
	// set folder (a new one; never an existing set)
	SYSTEMTIME st; GetLocalTime(&st);
	const bool needSet = kind != CK_VERIFY && (c.setDir.empty() || (kind == CK_PHANTOM && c.setHasPhantom) || (kind == CK_AIR && c.setHasAir));
	if (kind == CK_PHANTOM)
	{
		const double frameMb = 3.2 * (m_cal_depth_mm / 40.0), needGb = pts.size() * c.npos * c.raw * frameMb / 1024.0 + 0.5;
		ULARGE_INTEGER fr{}; CreateDirectoryW(m_cal_root.c_str(), NULL);
		if (GetDiskFreeSpaceExW(m_cal_root.c_str(), &fr, NULL, NULL) && fr.QuadPart / 1073741824.0 < needGb)
		{ wchar_t b[200]; swprintf_s(b, L"Phantom pass not started: %.1f GB free on the disk of %s, needed ~%.1f GB (raw frames: set 0 or fewer)", fr.QuadPart / 1073741824.0, m_cal_root.c_str(), needGb); ScCalMsg(b, true); m_cal.saved.ok = false; return; }
	}
	if (needSet)
	{
		const std::wstring sdir = m_cal_root + L"\\" + ScAciProbeFile(probeName) + L"\\" + (serial.empty() ? L"no_serial" : ScAciProbeFile(serial));
		std::wstring dir = sdir + L"\\" + CalTs(st, true);
		for (int i = 2; GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES && i < 100; i++) { wchar_t b[16]; swprintf_s(b, L"_%d", i); dir = sdir + L"\\" + CalTs(st, true) + b; }
		SHCreateDirectoryExW(NULL, (dir + L"\\parts").c_str(), NULL);
		if (GetFileAttributesW((dir + L"\\parts").c_str()) == INVALID_FILE_ATTRIBUTES) { ScCalMsg(L"cannot create the set folder " + dir, true); m_cal.saved.ok = false; return; }
		c.setDir = dir; c.setHasPhantom = c.setHasAir = false; c.created = CalTs(st, false);
		c.probe = probeName; c.serial = serial; c.apod = m_aci_apod_in_use; c.minus6.clear(); c.minus6Max = -1; c.vRows.clear(); c.vTitle.clear();
		c.log.clear(); c.pts.clear(); c.air.clear();
	}
	c.phantom = m_cal_page.Phantom(); c.temp = m_cal_page.Temperature(); c.comment = m_cal_page.Comment();
	if (kind == CK_PHANTOM) { c.pts = pts; for (auto& p : c.pts) { p.posP.assign(c.npos, {}); p.pos.assign(c.npos, ScCalPosRes()); } }
	if (kind == CK_AIR) c.air = air;
	if (kind == CK_VERIFY) { c.vPts = pts; c.vRows.clear(); }
	if (!ScCalForce(err))
	{
		const std::wstring r = ScCalRestore();
		ScCalMsg(std::wstring(kd) + L" not started: " + err + L"; " + r, true);
		return;
	}
	c.kind = kind; c.k = 0; c.pos = 0; c.tries = 0; c.tStart = GetTickCount64();
	if (kind == CK_PHANTOM && c.raw > 0) CreateDirectoryW((c.setDir + L"\\raw").c_str(), NULL);
	wchar_t b[300];
	swprintf_s(b, L"%s started: %d points%s; set %s", kd, kind == CK_AIR ? (int)c.air.size() : kind == CK_VERIFY ? (int)c.vPts.size() : (int)c.pts.size(),
		kind == CK_PHANTOM ? (L" x " + std::to_wstring(c.npos) + L" positions").c_str() : L"", kind == CK_VERIFY ? c.verifyDir.c_str() : c.setDir.c_str());
	ScCalMsg(b, false);
	ScCalPrompt();
}

void CsampleDlg::ScCalAbort(const wchar_t* why)
{
	if (!m_cal.Running()) { ScCalMsg(L"Abort: no pass is running", false); return; }
	m_own.CancelGrab();
	if (m_cal.worker.joinable()) { ScWdScope wd_(L"ScCalAbort (join calculation)"); m_cal.worker.join(); }
	m_cal.id++;     // late messages of the aborted step are ignored
	ScCalFinish(true, why);
}

// one step done (phantom point at a position, air point, verify point) -> the next or the end
void CsampleDlg::ScCalNext()
{
	ScCalRun& c = m_cal;
	c.k++; c.tries = 0;
	const int n = c.kind == CK_AIR ? (int)c.air.size() : c.kind == CK_VERIFY ? (int)c.vPts.size() : (int)c.pts.size();
	if (c.k < n) { c.st = CST_SET; return; }
	if (c.kind == CK_PHANTOM && c.pos + 1 < c.npos) { c.pos++; c.k = 0; ScCalPrompt(); return; }
	ScCalFinish(false, L"");
}

void CsampleDlg::ScCalTick()
{
	ScCalRun& c = m_cal;
	const ULONGLONG now = GetTickCount64();
	if (!c.Running())
	{
		// idle, once a second: probe connected / changed or SDK controls created -> grid, header and active set again
		if (now - m_cal_idle_t < 1000 || !m_cal_page.GetSafeHwnd()) return;
		m_cal_idle_t = now;
		std::wstring pn;
		if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_Name(&b)) && b) { pn = b; SysFreeString(b); } }
		const bool sdk = b_frequency_ctrl && b_power_ctrl && b_focus_ctrl && b_lines_density_ctrl && depth_ctrl;
		if (pn != m_cal_probe_seen || (sdk && !m_cal_grid_sdk))
		{
			m_cal_probe_seen = pn;
			ScCalBuildGrid(L"probe / controls");
			ScCalUpdateActive(L"probe / controls");
			m_cal_page.SetHeader(ScCalHeaderText());
			if (m_cal_active_ok) ScAciSelectCalib(L"active set", true);
		}
		return;
	}
	if (c.st != CST_CONTINUE)
	{
		std::wstring why;
		if (PlanCheckAnomaly(why, true)) { ScCalAbort((L"stopped: " + why).c_str()); return; }
	}
	else if (c.kind != CK_AIR)
	{
		// 18.12d: live uniformity of the strip while Continue is awaited: one I+Q frame every 0.5 s (ScOwnDisplay::StartGrab)
		if (m_cal_strip_wait && now - m_cal_strip_t > 3000) { m_own.CancelGrab(); m_cal_strip_wait = false; ScCalStripOverlay(true); }
		if (!m_cal_strip_wait && now - m_cal_strip_t >= 500)
		{
			std::wstring why;
			m_cal_strip_t = now;
			if (m_own.StartGrab(0, 1, CDialog::m_hWnd, WM_MESSAGE_SC_CALSTRIP, ++m_cal_strip_id, &why)) m_cal_strip_wait = true;
		}
	}
	switch (c.st)
	{
	case CST_SET:
	{
		std::wstring err; long pw = 0; double fo = 0;
		const FREQUENCY3& f = c.kind == CK_AIR ? c.air[c.k].f : c.kind == CK_VERIFY ? c.vPts[c.k].f : c.pts[c.k].f;
		const long d = c.kind == CK_AIR ? c.air[c.k].densVal : c.kind == CK_VERIFY ? c.vPts[c.k].densVal : c.pts[c.k].densVal;
		double foc = 18; int tag = 1;
		if (c.kind == CK_PHANTOM) { foc = c.pts[c.k].focusTarget; tag = c.pts[c.k].powerTag; }
		if (c.kind == CK_VERIFY)
		{
			foc = c.vPts[c.k].focusTarget;
			// the set's power: tag by its value relative to P0 of this probe
			std::vector<long> pv; CalValues(b_power_ctrl, pv);
			const long p0 = pv.empty() ? 0 : *std::max_element(pv.begin(), pv.end());
			tag = c.vPts[c.k].powerAct == p0 ? 0 : (c.vPts[c.k].powerAct == CalNearest(pv, p0 - 10.0) ? 1 : 2);
		}
		if (!ScCalApplyPoint(f, d, foc, tag, pw, fo, err)) { ScCalAbort((L"control not set: " + err).c_str()); return; }
		if (c.kind == CK_PHANTOM)
		{
			ScCalPoint& p = c.pts[c.k];
			if (!p.actSet) { p.actSet = true; p.powerAct = pw; p.focusAct = fo; p.freqAct = f.nFrequency; }
			else if (p.powerAct != pw || std::fabs(p.focusAct - fo) > 0.01) ScLog(L"[CALIB] WARNING: position %d: power %ld / focus %g differ from position 1 (%ld / %g)", c.pos + 1, pw, fo, p.powerAct, p.focusAct);
		}
		else if (c.kind == CK_AIR) { c.air[c.k].powerAct = pw; c.air[c.k].focusAct = fo; }
		else { c.vPts[c.k].focusAct = fo; c.vPts[c.k].actSet = true; c.vPts[c.k].freqAct = f.nFrequency; }
		c.st = CST_SETTLE; c.t0 = now;
		m_cal_page.SetProgress(ScCalProgress() + L": settling");
		break;
	}
	case CST_SETTLE:
		if (now - c.t0 >= 600)
		{
			std::wstring why;
			if (!m_own.StartGrab(c.skip, c.kind == CK_VERIFY ? c.vFrames : c.frames, CDialog::m_hWnd, WM_MESSAGE_SC_CALGRAB, ++c.id, &why)) { ScCalAbort((L"capture not started: " + why).c_str()); return; }
			c.st = CST_GRAB; c.t0 = now;
		}
		break;
	case CST_GRAB:
	{
		const int got = m_own.GrabCollected(), need = c.kind == CK_VERIFY ? c.vFrames : c.frames;
		wchar_t b[96]; swprintf_s(b, L": recording %d / %d frames", got, need);
		m_cal_page.SetProgress(ScCalProgress() + b);
		if (now - c.t0 > 30000) { ScCalAbort(L"no I+Q frames for 30 s (scanning stopped or RF source not point 3 / 4)"); return; }
		break;
	}
	default: break;
	}
}

LRESULT CsampleDlg::OnScCalGrab(WPARAM w, LPARAM l)
{
	ScCalRun& c = m_cal;
	if (!c.Running() || (int)l != c.id || c.st != CST_GRAB) return 0;
	std::vector<std::vector<BYTE>> frames; AciIqGeom g; std::wstring err;
	const bool ok = m_own.TakeGrab(frames, g, err) && w != 0;
	if (!ok)
	{
		if (c.tries < 1) { c.tries++; ScCalMsg(ScCalProgress() + L": capture failed (" + err + L") - repeating", true); c.st = CST_SET; return 0; }
		ScCalAbort((L"capture failed twice: " + err).c_str());
		return 0;
	}
	c.st = CST_CALC;
	m_cal_page.SetProgress(ScCalProgress() + L": calculating");
	// what the worker needs
	const ScCalKind kind = c.kind; const int id = c.id;
	const double excl = m_cal_excl_db, floorDb = m_aci.c.levelFloor;
	const double stripMm = m_cal_strip_mm, stripX = m_cal_strip_x_mm;     // 18.12d
	std::wstring rawFile;
	if (kind == CK_PHANTOM && c.raw > 0) rawFile = c.setDir + L"\\raw\\" + ScCalPointName(c.pts[c.k], true) + L"_pos" + std::to_wstring(c.pos + 1) + L".iq";
	const int nRaw = c.raw;
	AciProfile cal, tgt;
	if (kind == CK_VERIFY) { std::wstring e; cal.Load(c.vPts[c.k].file, &e); tgt.Load(m_aci_target_file, &e); }
	HWND hw = CDialog::m_hWnd;
	if (c.worker.joinable()) c.worker.join();
	c.worker = std::thread([this, kind, id, excl, floorDb, stripMm, stripX, rawFile, nRaw, cal, tgt, hw, g, fr = std::move(frames)]() mutable
	{
		ScCalRun& r = m_cal;
		std::vector<AciInput> in(fr.size());
		for (size_t i = 0; i < fr.size(); i++)
		{
			AciInput& a = in[i];
			a.I = (const int16_t*)fr[i].data() + 2; a.Q = (const int16_t*)fr[i].data() + 3;
			a.beamStride = g.pitchBytes / 2; a.sampleStride = 2; a.L = g.samples; a.R = g.beams; a.dzMm = g.dzMm; a.dxMm = g.dxMm; a.z0Mm = g.z0Mm;
		}
		r.rOk = false; r.rErr.clear(); r.rRaw.clear();
		// 18.12d: P(z), exclusion and QC (phantom) and the Verify gray only over the beams of the strip; noise and lens echo: full width
		int s0 = 0, s1 = g.beams;
		r.rStripNote.clear();
		if (!ScCal::StripBeams(g.beams, g.dxMm, stripMm, stripX, s0, s1)) { s0 = 0; s1 = g.beams; r.rStripNote = L"strip outside the frame - full width used"; }
		r.rStripC0 = s0; r.rStripC1 = s1;
		std::vector<AciInput> sv; for (auto& a : in) sv.push_back(ScCal::StripView(a, s0, s1));
		if (kind == CK_PHANTOM)
		{
			r.rOk = ScCal::Level(sv, r.rLev, excl, floorDb);
			if (!r.rOk) r.rErr = r.rLev.qc;
			if (!rawFile.empty() && nRaw > 0)
			{
				// raw I+Q: text header line (geometry) + int16 I, Q per frame [beam][sample]
				FILE* f = nullptr;
				if (_wfopen_s(&f, rawFile.c_str(), L"wb") == 0 && f)
				{
					const int n = (std::min)(nRaw, (int)in.size());
					char h[400]; const int hl = sprintf_s(h, "SCIQ1 frames=%d samples=%d beams=%d dz_mm=%.6f dx_mm=%.6f z0_mm=%.6f layout=int16 [frame][I|Q][beam][sample]\n", n, g.samples, g.beams, g.dzMm, g.dxMm, g.z0Mm);
					fwrite(h, 1, hl, f);
					std::vector<int16_t> buf((size_t)g.samples * g.beams);
					for (int k = 0; k < n; k++)
						for (int q = 0; q < 2; q++)
						{
							const int16_t* s = q ? in[k].Q : in[k].I;
							for (int b = 0; b < g.beams; b++) for (int l = 0; l < g.samples; l++) buf[(size_t)b * g.samples + l] = s[b * in[k].beamStride + l * 2];
							fwrite(buf.data(), 2, buf.size(), f);
						}
					const bool ok = ferror(f) == 0; fclose(f);
					r.rRaw = ok ? rawFile : L"write error " + rawFile;
				}
				else r.rRaw = L"cannot create " + rawFile;
			}
		}
		else if (kind == CK_AIR)
		{
			r.rOk = ScCal::Noise(in, r.rNoise) && ScCal::Lens(in, r.rLens);
			if (!r.rOk) r.rErr = L"noise not computed (fewer than 2 frames or different sizes)";
		}
		else
		{
			std::vector<double> gs, es, ds; std::wstring why;
			for (auto& a : sv) { double gy = 0, ex = 0, er = 0; if (ScCal::VerifyGray(a, cal, tgt, 46, 60, gy, ex, er, &why)) { gs.push_back(gy); es.push_back(ex); ds.push_back(er); } }
			if (gs.empty()) r.rErr = L"ACI render failed: " + why;
			else
			{
				auto med = [](std::vector<double> v) { std::sort(v.begin(), v.end()); return v.size() % 2 ? v[v.size() / 2] : 0.5 * (v[v.size() / 2 - 1] + v[v.size() / 2]); };
				r.rGray = med(gs); r.rExp = med(es); r.rErrDb = med(ds); r.rOk = true;
			}
		}
		::PostMessage(hw, WM_MESSAGE_SC_CALCALC, 0, id);
	});
	return 0;
}

LRESULT CsampleDlg::OnScCalCalc(WPARAM, LPARAM l)
{
	ScCalRun& c = m_cal;
	if (c.worker.joinable()) c.worker.join();
	if (!c.Running() || (int)l != c.id || c.st != CST_CALC) return 0;
	wchar_t b[600];
	if (c.kind == CK_PHANTOM)
	{
		ScCalPoint& p = c.pts[c.k];
		const ScCal::LevelResult& r = c.rLev;
		std::wstring qc;
		if (!c.rOk) qc = L"level not computed: " + c.rErr;
		else
		{
			if (r.corrMin <= m_cal_qc_corr) { swprintf_s(b, L"frame correlation %.4f <= %g (moved?); ", r.corrMin, m_cal_qc_corr); qc += b; }
			if (r.exclFrac >= m_cal_qc_excl) { swprintf_s(b, L"excluded %.1f %% >= %.0f %% (many targets in view); ", 100 * r.exclFrac, 100 * m_cal_qc_excl); qc += b; }
			if (r.maxEnvFrac >= m_cal_qc_env) { swprintf_s(b, L"envelope max %.0f %% of full scale >= %.0f %%; ", 100 * r.maxEnvFrac, 100 * m_cal_qc_env); qc += b; }
			if (qc.size() >= 2) qc.resize(qc.size() - 2);
		}
		if (!qc.empty() && c.tries < 1)
		{
			c.tries++;
			ScCalMsg(ScCalProgress() + L": QC failed (" + qc + L") - repeating once", true);
			c.st = CST_SET;
			return 0;
		}
		ScCalPosRes& pr = p.pos[c.pos];
		pr.done = true; pr.qcOk = qc.empty(); pr.qc = qc.empty() ? L"ok" : L"QC failed: " + qc; pr.corr = r.corrMin; pr.excl = r.exclFrac; pr.env = r.maxEnvFrac; pr.tries = c.tries + 1;
		if (c.rOk)
		{
			p.posP[c.pos] = r.p; p.z = r.z;
			std::vector<std::wstring> cm = { L"part: one position (" + std::to_wstring(c.pos + 1) + L" of " + std::to_wstring(c.npos) + L"), " + ScCalPointName(p, false),
				L"P = 20 lg(|I+jQ| + 0.5), lateral median after exclusion of cells > " + std::to_wstring((int)m_cal_excl_db) + L" dB (1 x 1 mm), median of " + std::to_wstring(r.frames) + L" frames, 1 mm, every 0.25 mm",
				L"strip (18.12d): beams " + std::to_wstring(c.rStripC0) + L".." + std::to_wstring(c.rStripC1 - 1) + L" (strip_mm " + CalNum(m_cal_strip_mm) + L", strip_x_mm " + CalNum(m_cal_strip_x_mm) + L")" + (c.rStripNote.empty() ? L"" : L" - " + c.rStripNote),
				L"QC: " + pr.qc };
			ScCal::WriteCsv(c.setDir + L"\\parts\\" + ScCalPointName(p, true) + L"_pos" + std::to_wstring(c.pos + 1) + L".csv", cm, L"z_mm,P_dB", { r.z, r.p }, nullptr);
		}
		swprintf_s(b, L"%s: %s; corr %.4f, excluded in the strip %.1f %%, envelope max %.0f %% FS%s%s", ScCalProgress().c_str(), ScCalPointName(p, false).c_str(), r.corrMin, 100 * r.exclFrac, 100 * r.maxEnvFrac,
			pr.qcOk ? L"" : (L"; " + pr.qc).c_str(), c.rRaw.empty() ? L"" : (L"; raw " + c.rRaw.substr(c.rRaw.find_last_of(L'\\') + 1)).c_str());
		ScCalMsg(b, !pr.qcOk, false);
	}
	else if (c.kind == CK_AIR)
	{
		ScCalAir& a = c.air[c.k];
		if (!c.rOk && c.tries < 1) { c.tries++; ScCalMsg(ScCalProgress() + L": " + c.rErr + L" - repeating", true); c.st = CST_SET; return 0; }
		a.done = c.rOk; a.n = c.rNoise; a.lens = c.rLens; a.tries = c.tries + 1;
		double c06 = 0; int n06 = 0; for (size_t i = 0; i < a.n.layerZ0.size(); i++) if (a.n.layerZ0[i] < 6) { c06 += a.n.layerComp[i]; n06++; }
		swprintf_s(b, L"%s: %s MHz %s: noise %.2f counts/comp at 0-6 mm, lens echo %.1f dB%s", ScCalProgress().c_str(), ScCal::MHz(a.f.nFrequency).c_str(), a.dens.c_str(),
			n06 ? c06 / n06 : 0.0, a.lens.medianDb, c.rOk ? L"" : (L"; ERROR " + c.rErr).c_str());
		ScCalMsg(b, !c.rOk, false);
	}
	else
	{
		ScCalPoint& p = c.vPts[c.k];
		p.vDone = c.rOk; p.vGray = c.rGray; p.vExp = c.rExp; p.vErr = c.rErrDb; p.vNote = c.rOk ? L"" : c.rErr;
		ScCalVRow row; wchar_t t[64];
		row.point = ScCalPointName(p, false);
		if (c.rOk) { swprintf_s(t, L"%.1f", p.vGray); row.gray = t; swprintf_s(t, L"%.1f", p.vExp); row.expected = t; swprintf_s(t, L"%+.2f", p.vErr); row.err = t; row.state = std::fabs(p.vErr) <= 1.0 ? 1 : 2; }
		else { row.gray = L"-"; row.expected = L"-"; row.err = c.rErr; row.state = 2; }
		c.vRows.push_back(row);
		int okN = 0; for (auto& rr : c.vRows) okN += rr.state == 1;
		swprintf_s(t, L"Verify: %d / %d within 1 dB", okN, (int)c.vRows.size());
		c.vTitle = t;
		m_cal_page.SetVerify(c.vRows, c.vTitle + L" (tissue gray 12-20 mm, G 46, DR 60, TGC 0, LCC off, FA off)");
		ScCalMsg(ScCalProgress() + L": " + row.point + L": gray " + row.gray + L", expected " + row.expected + L", error " + row.err + L" dB", row.state != 1, false);
	}
	ScCalNext();
	return 0;
}

// ---------------------------------------------------------------- end of a pass, set files
void CsampleDlg::ScCalFinish(bool aborted, const wchar_t* why)
{
	ScCalRun& c = m_cal;
	const ScCalKind kind = c.kind;
	const wchar_t* kd = kind == CK_PHANTOM ? L"Phantom pass" : kind == CK_AIR ? L"Air pass" : L"Verify";
	c.kind = CK_NONE; c.st = CST_IDLE;
	if (m_cal_strip_wait) { m_own.CancelGrab(); m_cal_strip_wait = false; }
	ScCalStripOverlay(false);     // 18.12d
	const std::wstring rest = ScCalRestore();
	std::wstring res;
	{
		ScWdScope wd_(L"ScCalFinish (set files)");
		if (kind == CK_PHANTOM) { c.setHasPhantom = true; res = ScCalFinishPhantom(aborted); }
		else if (kind == CK_AIR) { c.setHasAir = true; res = ScCalWriteAir(aborted); if (c.setHasPhantom) res += L"; " + ScCalFinishPhantom(false); }
		else
		{
			// verify table -> verify_<time>.csv in the verified set (new file) and in summary.json of this run's set
			SYSTEMTIME st; GetLocalTime(&st);
			std::vector<double> col; std::string t = "# Verify " + U8(CalTs(st, false)) + ", set " + U8(c.verifyDir) + ", G 46, DR 60, TGC 0, LCC off, FA off, tissue gray median 12-20 mm\r\npoint,gray,expected,error_db,result\r\n";
			for (auto& r : c.vRows) t += U8(r.point) + "," + U8(r.gray) + "," + U8(r.expected) + "," + U8(r.err) + "," + (r.state == 1 ? "OK" : "OUT") + "\r\n";
			const std::wstring vf = c.verifyDir + L"\\verify_" + CalTs(st, true) + L".csv";
			FILE* f = nullptr; if (_wfopen_s(&f, vf.c_str(), L"wb") == 0 && f) { fwrite(t.data(), 1, t.size(), f); fclose(f); res = L"table " + vf; } else res = L"cannot write " + vf;
		}
		if (!c.setDir.empty() && kind != CK_NONE) ScCalWriteSummary(kd, aborted);
	}
	m_cal_page.SetRunning(false, false, !c.setDir.empty() && c.setHasPhantom);
	m_cal_page.SetProgress(aborted ? std::wstring(kd) + L": ABORTED" : std::wstring(kd) + L": done");
	const ULONGLONG s = (GetTickCount64() - c.tStart) / 1000;
	wchar_t b[96]; swprintf_s(b, L" (%llu min %llu s)", s / 60, s % 60);
	ScCalMsg(std::wstring(kd) + (aborted ? L" ABORTED: " + std::wstring(why) : std::wstring(L" done")) + b + L". " + res + L". " + rest, aborted, true);
}

std::wstring CsampleDlg::ScCalFinishPhantom(bool aborted)
{
	ScCalRun& c = m_cal;
	ScCal::SetInfo si; si.dir = c.setDir; si.probe = c.probe; si.stripMm = m_cal_strip_mm; si.stripXmm = m_cal_strip_x_mm;   // 18.12d
	si.dir = c.setDir; si.serial = c.serial.empty() ? L"unavailable" : c.serial; si.apodInUse = c.apod.empty() ? L"unknown" : c.apod;
	si.created = c.created; si.phantom = c.phantom;
	int written = 0, qcBad = 0, noNoise = 0;
	for (auto& p : c.pts)
	{
		std::vector<std::vector<double>> ps;
		for (size_t k = 0; k < p.posP.size(); k++) if (!p.posP[k].empty() && p.posP[k].size() == p.z.size()) ps.push_back(p.posP[k]);
		for (auto& r : p.pos) if (r.done && !r.qcOk) { qcBad++; break; }
		if (ps.empty()) continue;
		ScCal::CombinePositions(ps, p.z, p.pMed, p.spreadRms, p.spreadMax);
		// noise of the same frequency and density (air pass of this set)
		const ScCalAir* na = nullptr;
		for (auto& a : c.air) if (a.done && a.f.nFrequency == p.f.nFrequency && a.densVal == p.densVal) na = &a;
		std::vector<std::wstring> cm = { std::wstring(L"ArtUs Studio Calibration tab, set ") + c.setDir, L"probe " + c.probe + L", serial " + si.serial + L", apodization in use " + si.apodInUse,
			ScCalPointName(p, false) + L", depth " + std::to_wstring(m_cal.depthVal) + L" mm, B Standard, iContrast 0, SDK post-processing off, I+Q " + ScIqPointName(rf_data_source_point_id)
				+ (rf_data_source_point_id == 3 ? L" shift " + std::to_wstring(m_hilb_shift) + L" samples" : std::wstring()) + L", full-frame RF window",
			L"phantom " + c.phantom + L", room " + (c.temp.empty() ? std::wstring(L"?") : c.temp) + L" C; " + c.comment,
			L"P = 20 lg(|I+jQ| + 0.5): lateral median after cell exclusion (> 3 dB, 1 x 1 mm), median of frames, 1 mm, median of " + std::to_wstring(ps.size()) + L" positions" };
		wchar_t b[300];
		swprintf_s(b, L"spread of positions over 2-39 mm: rms %.2f dB, max %.2f dB; QC: ", p.spreadRms, p.spreadMax);
		std::wstring q = b; for (size_t k = 0; k < p.pos.size(); k++) q += L"pos" + std::to_wstring(k + 1) + L" " + p.pos[k].qc + L"; ";
		cm.push_back(q);
		if (na)
		{
			ScCal::SubtractNoise(p.z, p.pMed, na->n.z, na->n.nDb, p.pCal, p.limited);
			p.noiseSub = true;
			p.penetration = ScCal::Penetration(p.z, p.pMed, na->n.z, na->n.nDb, nullptr);
			swprintf_s(b, L"noise subtracted: P_cal = 10 lg(10^(P/10) - 10^(N/10)), N from %s; %d samples limited (P - N < 0.05 dB); penetration (SNR 6 dB) %s",
				na->file.c_str(), p.limited, p.penetration < 0 ? L"beyond the depth" : (std::to_wstring((int)std::lround(p.penetration)) + L" mm").c_str());
			cm.push_back(b);
		}
		else { p.pCal = p.pMed; p.noiseSub = false; noNoise++; cm.push_back(L"noise not subtracted (no air pass for this frequency and density yet)"); }
		p.file = ScCalPointName(p, true) + L".csv";
		// a median profile without the noise subtraction too (recompute after an air pass without re-recording)
		ScCal::WriteCsv(c.setDir + L"\\parts\\" + ScCalPointName(p, true) + L"_median.csv", cm, L"z_mm,P_dB", { p.z, p.pMed }, nullptr);
		std::wstring err;
		if (ScCal::WriteCsv(c.setDir + L"\\" + p.file, cm, L"z_mm,P_dB", { p.z, p.pCal }, &err)) written++;
		else ScLog(L"[CALIB] ERROR %s", err.c_str());
		si.e.push_back({ p.freqAct, p.dens, p.focusAct, (double)p.powerAct, p.file });
		for (auto& pr : p.pos) si.e.back().exclPos.push_back(pr.done ? pr.excl : NAN);   // 18.12d
	}
	std::wstring err;
	if (!si.e.empty() && !ScCal::SaveIndex(si, &err)) ScLog(L"[CALIB] ERROR %s", err.c_str());
	// -6 dB check: P0 / -10 / -6 at the -6 point
	c.minus6.clear(); c.minus6Max = -1;
	for (auto& m : c.pts)
	{
		if (m.powerTag != 2 || m.pCal.empty()) continue;
		const ScCalPoint* a = nullptr; const ScCalPoint* bq = nullptr;
		for (auto& q : c.pts) if (q.f.nFrequency == m.f.nFrequency && q.densVal == m.densVal && q.focusTarget == m.focusTarget && !q.pCal.empty()) { if (q.powerTag == 0) a = &q; if (q.powerTag == 1) bq = &q; }
		if (!a || !bq) { c.minus6 = L"-6 dB check: P0 or -10 profile missing"; break; }
		c.minus6Max = ScCal::PowerInterpCheck(m.z, a->pCal, a->powerAct, bq->pCal, bq->powerAct, m.pCal, m.powerAct);
		wchar_t b[300]; swprintf_s(b, L"-6 dB check (%s): linear dB interpolation P%ld..P%ld predicts P%ld within %.2f dB over 2-40 mm - %s", ScCalPointName(m, false).c_str(),
			a->powerAct, bq->powerAct, m.powerAct, c.minus6Max, c.minus6Max <= 0.5 ? L"PASS (<= 0.5 dB)" : L"FAIL (> 0.5 dB)");
		c.minus6 = b;
	}
	std::wstring png;
	if (written) ScCalReportPng(png);
	wchar_t b[400];
	swprintf_s(b, L"%d profiles in %s%s%s; %s%s", written, c.setDir.c_str(), qcBad ? (L", QC failed at " + std::to_wstring(qcBad) + L" points").c_str() : L"",
		noNoise ? L", noise not subtracted (run Air pass)" : L", noise subtracted", c.minus6.empty() ? L"" : (c.minus6 + L"; ").c_str(), png.c_str());
	(void)aborted;
	return b;
}

std::wstring CsampleDlg::ScCalWriteAir(bool aborted)
{
	ScCalRun& c = m_cal;
	int n = 0;
	std::string lens = "# lens echo: max envelope in the first 2 mm per beam, median over frames, 20 lg(. + 0.5) dB\r\nfreq_mhz,density,beam,lens_db\r\n";
	std::string lensSum;
	for (auto& a : c.air)
	{
		if (!a.done) continue;
		const std::wstring base = ScAciProbeFile(c.probe) + L"_" + ScCal::MHz(a.f.nFrequency) + L"MHz_" + a.dens;
		a.file = L"noise_" + base + L".csv"; a.layersFile = L"noise_" + base + L"_layers_1mm.csv";
		std::vector<double> comp; for (double d : a.n.nDb) comp.push_back(std::sqrt(std::pow(10.0, d / 10) / 2));
		wchar_t b[300];
		swprintf_s(b, L"air pass: %s MHz, %s, power %ld dB, focus %g mm, %d frames; N = 10 lg(mean |Z(k+1) - Z(k)|^2 / 2) over beams and frame pairs, 1 mm, every 0.25 mm",
			ScCal::MHz(a.f.nFrequency).c_str(), a.dens.c_str(), a.powerAct, a.focusAct, a.n.frames);
		std::wstring low = a.n.lowFrom < 0 ? L"noise >= 1 count per component at all depths" : L"noise < 1 count per component at " + std::to_wstring(a.n.lowFrom).substr(0, 5) + L".." + std::to_wstring(a.n.lowTo).substr(0, 5) + L" mm";
		ScCal::WriteCsv(c.setDir + L"\\" + a.file, { b, low }, L"z_mm,N_dB,counts_per_component", { a.n.z, a.n.nDb, comp }, nullptr);
		ScCal::WriteCsv(c.setDir + L"\\" + a.layersFile, { b, L"1 mm layers from z0: mean of sqrt(P/2) per layer (counts per component), 10 lg(mean P)" }, L"z0_mm,counts_per_component,N_dB", { a.n.layerZ0, a.n.layerComp, a.n.layerDb }, nullptr);
		for (size_t i = 0; i < a.lens.beamDb.size(); i++) { char lb[96]; sprintf_s(lb, "%s,%s,%d,%.2f\r\n", U8(ScCal::MHz(a.f.nFrequency)).c_str(), U8(a.dens).c_str(), (int)i, a.lens.beamDb[i]); lens += lb; }
		char sb[96]; sprintf_s(sb, "# median %s MHz %s: %.2f dB\r\n", U8(ScCal::MHz(a.f.nFrequency)).c_str(), U8(a.dens).c_str(), a.lens.medianDb); lensSum += sb;
		n++;
	}
	if (n) { FILE* f = nullptr; if (_wfopen_s(&f, (c.setDir + L"\\lens_echo.csv").c_str(), L"wb") == 0 && f) { const std::string t = lensSum + lens; fwrite(t.data(), 1, t.size(), f); fclose(f); } }
	(void)aborted;
	return std::to_wstring(n) + L" noise profiles + lens_echo.csv in " + c.setDir;
}

void CsampleDlg::ScCalWriteSummary(const wchar_t* stage, bool aborted)
{
	ScCalRun& c = m_cal;
	SYSTEMTIME st; GetLocalTime(&st);
	wchar_t wd[MAX_PATH]; GetWindowsDirectoryW(wd, MAX_PATH);
	std::string j = "{\r\n";
	j += "  \"task\": \"TASK_artus_studio_calibration_tab.md\",\r\n  \"written\": " + J(CalTs(st, false)) + ", \"last_stage\": " + J(stage) + ", \"last_stage_aborted\": " + (aborted ? "true" : "false") + ",\r\n";
	j += "  \"set_dir\": " + J(c.setDir) + ", \"created\": " + J(c.created) + ",\r\n";
	j += "  \"probe\": " + J(c.probe) + ", \"serial\": " + J(c.serial.empty() ? L"unavailable" : c.serial) + ", \"apodization_in_use\": " + J(c.apod.empty() ? L"unknown" : c.apod) + ",\r\n";
	j += "  \"phantom\": " + J(c.phantom) + ", \"room_temperature_c\": " + J(c.temp) + ", \"comment\": " + J(c.comment) + ",\r\n";
	j += "  \"usgfw2_version\": " + J(m_usgfw_ver) + ", \"driver_artus_sys_version\": " + J(CalFileVer(std::wstring(wd) + L"\\System32\\drivers\\artus.sys")) + ",\r\n";
	j += "  \"device\": " + ScDeviceJson() + ",\r\n";
	char b[600];
	char rs[96];     // 22.12e: I+Q source of the set (point 3 + PC Hilbert with its shift, or point 4)
	if (rf_data_source_point_id == 3) sprintf_s(rs, "Hilbert on PC (point 3), shift %d samples", m_hilb_shift);
	else if (rf_data_source_point_id == 4) sprintf_s(rs, "Device I+Q (point 4)");
	else sprintf_s(rs, "point %d", (int)rf_data_source_point_id);
	sprintf_s(b, "  \"conditions\": {\"depth_mm\": %ld, \"scan_type\": \"B Standard (no compound)\", \"icontrast\": 0, \"sdk_postprocessing\": \"off\", \"rf_source\": \"%s\", \"rf_window\": \"full frame\", \"aci\": \"not used\", "
		"\"skip_frames\": %d, \"frames\": %d, \"positions\": %d, \"raw_frames\": %d, \"exclusion_db\": %g, \"qc\": {\"corr_min\": %g, \"excl_max\": %g, \"env_max\": %g}, \"level\": \"20 lg(|I+jQ| + %g)\"},\r\n",
		m_cal.depthVal, rs, c.skip, c.frames, c.npos, c.raw, m_cal_excl_db, m_cal_qc_corr, m_cal_qc_excl, m_cal_qc_env, m_aci.c.levelFloor);
	j += b;
	sprintf_s(b, "  \"strip\": {\"strip_mm\": %g, \"strip_x_mm\": %g, \"beams\": [%d, %d], \"used_for\": \"phantom P(z), exclusion, QC, verify gray (noise and lens echo: full width)\", \"note\": %s},\r\n",
		m_cal_strip_mm, m_cal_strip_x_mm, c.rStripC0, c.rStripC1 - 1, J(c.rStripNote).c_str());   // 18.12d
	j += b;
	j += "  \"points\": [";
	bool first = true;
	for (auto& p : c.pts)
	{
		j += first ? "\r\n    " : ",\r\n    "; first = false;
		sprintf_s(b, "{\"freq_hz\": %ld, \"thi\": %ld, \"density\": %s, \"focus_target_mm\": %g, \"focus_mm\": %g, \"power_db\": %ld, \"power_tag\": \"%s\", ",
			p.actSet ? p.freqAct : (long)p.f.nFrequency, (long)p.f.nThiMode, J(p.dens).c_str(), p.focusTarget, p.focusAct, p.powerAct, p.powerTag == 0 ? "P0" : p.powerTag == 1 ? "P0-10" : "P0-6");
		j += b;
		j += "\"file\": " + J(p.file) + ", \"positions\": [";
		for (size_t k = 0; k < p.pos.size(); k++)
		{
			const ScCalPosRes& r = p.pos[k];
			sprintf_s(b, "%s{\"done\": %s, \"qc\": %s, \"corr_min\": %s, \"excluded\": %s, \"env_max_fs\": %s, \"tries\": %d}", k ? ", " : "", r.done ? "true" : "false", J(r.qc).c_str(),
				Jd(r.corr, "%.5f").c_str(), Jd(r.excl, "%.4f").c_str(), Jd(r.env, "%.4f").c_str(), r.tries);
			j += b;
		}
		sprintf_s(b, "], \"spread_rms_db\": %s, \"spread_max_db\": %s, \"noise_subtracted\": %s, \"noise_limited_samples\": %d, \"penetration_mm\": %s}",
			Jd(p.spreadRms).c_str(), Jd(p.spreadMax).c_str(), p.noiseSub ? "true" : "false", p.limited, p.penetration < 0 ? "null" : Jd(p.penetration).c_str());
		j += b;
	}
	j += "\r\n  ],\r\n  \"air\": [";
	first = true;
	for (auto& a : c.air)
	{
		j += first ? "\r\n    " : ",\r\n    "; first = false;
		double c06 = 0, c3339 = 0; int n1 = 0, n2 = 0;
		for (size_t i = 0; i < a.n.layerZ0.size(); i++) { if (a.n.layerZ0[i] < 6) { c06 += a.n.layerComp[i]; n1++; } if (a.n.layerZ0[i] >= 33 && a.n.layerZ0[i] < 39) { c3339 += a.n.layerComp[i]; n2++; } }
		sprintf_s(b, "{\"freq_hz\": %ld, \"density\": %s, \"power_db\": %ld, \"focus_mm\": %g, \"done\": %s, \"frames\": %d, \"noise_counts_0_6mm\": %s, \"noise_counts_33_39mm\": %s, \"noise_below_1_count_mm\": %s, \"lens_echo_median_db\": %s, \"file\": %s}",
			(long)a.f.nFrequency, J(a.dens).c_str(), a.powerAct, a.focusAct, a.done ? "true" : "false", a.n.frames, n1 ? Jd(c06 / n1).c_str() : "null", n2 ? Jd(c3339 / n2).c_str() : "null",
			a.n.lowFrom < 0 ? "null" : ("[" + Jd(a.n.lowFrom) + ", " + Jd(a.n.lowTo) + "]").c_str(), a.done ? Jd(a.lens.medianDb).c_str() : "null", J(a.file).c_str());
		j += b;
	}
	j += "\r\n  ],\r\n  \"minus6_check\": {\"text\": " + J(c.minus6) + ", \"max_abs_db\": " + (c.minus6Max < 0 ? std::string("null") : Jd(c.minus6Max)) + ", \"tolerance_db\": 0.5},\r\n";
	j += "  \"verify\": {\"set\": " + J(c.verifyDir) + ", \"title\": " + J(c.vTitle) + ", \"rows\": [";
	for (size_t i = 0; i < c.vRows.size(); i++)
		j += std::string(i ? ", " : "") + "{\"point\": " + J(c.vRows[i].point) + ", \"gray\": " + J(c.vRows[i].gray) + ", \"expected\": " + J(c.vRows[i].expected) + ", \"error_db\": " + J(c.vRows[i].err) + ", \"ok\": " + (c.vRows[i].state == 1 ? "true" : "false") + "}";
	j += "]},\r\n  \"log\": [";
	for (size_t i = 0; i < c.log.size(); i++) j += std::string(i ? ",\r\n    " : "\r\n    ") + J(c.log[i]);
	j += "\r\n  ]\r\n}\r\n";
	FILE* f = nullptr;
	if (_wfopen_s(&f, (c.setDir + L"\\summary.json").c_str(), L"wb") == 0 && f) { fwrite(j.data(), 1, j.size(), f); fclose(f); }
	else ScLog(L"[CALIB] ERROR cannot write %s\\summary.json", c.setDir.c_str());
}

// report.png: P_cal and N per frequency (P0, focus nearest 18 mm, High or the first density), SNR with the 6 dB line
bool CsampleDlg::ScCalReportPng(std::wstring& note)
{
	using namespace Gdiplus;
	static ULONG_PTR tok = 0;
	if (!tok) { GdiplusStartupInput si; GdiplusStartup(&tok, &si, NULL); }
	ScCalRun& c = m_cal;
	struct Cur { std::wstring name; std::vector<double> z, p, n, snr; double pen = -1; };
	std::vector<Cur> cs;
	std::set<long> freqs; for (auto& p : c.pts) if (!p.pCal.empty()) freqs.insert((long)p.f.nFrequency);
	for (long fq : freqs)
	{
		const ScCalPoint* best = nullptr;
		for (auto& p : c.pts)
		{
			if ((long)p.f.nFrequency != fq || p.pCal.empty() || p.powerTag != 0) continue;
			auto score = [](const ScCalPoint& q) { return std::fabs(q.focusAct - 18) + (q.dens == L"High" ? 0 : 100); };
			if (!best || score(p) < score(*best)) best = &p;
		}
		if (!best) continue;
		Cur cu; cu.name = ScCalPointName(*best, false); cu.z = best->z; cu.p = best->pCal;
		for (auto& a : c.air) if (a.done && a.f.nFrequency == best->f.nFrequency && a.densVal == best->densVal)
		{ for (double z : cu.z) cu.n.push_back(ScCal::Interp(a.n.z, a.n.nDb, z)); cu.pen = ScCal::Penetration(best->z, best->pMed, a.n.z, a.n.nDb, &cu.snr); }
		cs.push_back(cu);
	}
	if (cs.empty()) { note = L"report.png: no P0 profiles"; return false; }
	const int W = 1400, H = 1000;
	Bitmap bmp(W, H, PixelFormat24bppRGB);
	Graphics g(&bmp);
	g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAlias);
	g.Clear(Color(255, 255, 255));
	FontFamily ff(L"Segoe UI"); Gdiplus::Font fnt(&ff, 14, FontStyleRegular, UnitPixel), fb(&ff, 18, FontStyleBold, UnitPixel);
	SolidBrush tb(Color(30, 30, 30));
	const Color cols[] = { Color(31, 119, 180), Color(214, 39, 40), Color(44, 160, 44), Color(148, 103, 189), Color(255, 127, 14), Color(140, 86, 75), Color(23, 190, 207), Color(127, 127, 127) };
	double zmax = 0, pmin = 1e9, pmax = -1e9, smax = 0;
	for (auto& cu : cs)
	{
		zmax = (std::max)(zmax, cu.z.empty() ? 0 : cu.z.back());
		for (double v : cu.p) { pmin = (std::min)(pmin, v); pmax = (std::max)(pmax, v); }
		for (double v : cu.n) pmin = (std::min)(pmin, v);
		for (double v : cu.snr) smax = (std::max)(smax, v);
	}
	pmin = std::floor(pmin / 10) * 10; pmax = std::ceil(pmax / 10) * 10; smax = std::ceil((std::max)(10.0, smax) / 10) * 10;
	auto panel = [&](int top, int h, double y0, double y1, const wchar_t* title, const wchar_t* yl, bool snr)
	{
		const int L0 = 90, R0 = W - 330, T0 = top + 30, B0 = top + h - 40;
		g.DrawString(title, -1, &fb, PointF((REAL)L0, (REAL)top + 2), &tb);
		Pen ax(Color(120, 120, 120), 1), gr(Color(225, 225, 225), 1);
		for (int zz = 0; zz <= (int)zmax; zz += 5) { const REAL x = (REAL)(L0 + (R0 - L0) * zz / zmax); g.DrawLine(&gr, x, (REAL)T0, x, (REAL)B0); wchar_t t[16]; swprintf_s(t, L"%d", zz); g.DrawString(t, -1, &fnt, PointF(x - 8, (REAL)B0 + 4), &tb); }
		for (double v = y0; v <= y1 + 1e-9; v += 10) { const REAL y = (REAL)(B0 - (B0 - T0) * (v - y0) / (y1 - y0)); g.DrawLine(&gr, (REAL)L0, y, (REAL)R0, y); wchar_t t[16]; swprintf_s(t, L"%.0f", v); g.DrawString(t, -1, &fnt, PointF((REAL)L0 - 40, y - 9), &tb); }
		g.DrawRectangle(&ax, L0, T0, R0 - L0, B0 - T0);
		g.DrawString(L"depth, mm", -1, &fnt, PointF((REAL)(L0 + R0) / 2 - 30, (REAL)B0 + 20), &tb);
		g.DrawString(yl, -1, &fnt, PointF(4, (REAL)T0 - 22), &tb);
		auto X = [&](double z) { return (REAL)(L0 + (R0 - L0) * z / zmax); };
		auto Y = [&](double v) { return (REAL)(B0 - (B0 - T0) * ((std::min)((std::max)(v, y0), y1) - y0) / (y1 - y0)); };
		if (snr) { Pen p6(Color(0, 0, 0), 1); p6.SetDashStyle(DashStyleDash); g.DrawLine(&p6, (REAL)L0, Y(6), (REAL)R0, Y(6)); g.DrawString(L"SNR 6 dB", -1, &fnt, PointF((REAL)R0 - 70, Y(6) - 18), &tb); }
		int ly = T0;
		for (size_t i = 0; i < cs.size(); i++)
		{
			const Cur& cu = cs[i];
			Pen pp(cols[i % 8], 2), pn(cols[i % 8], 1.5f); pn.SetDashStyle(DashStyleDash);
			auto curve = [&](const std::vector<double>& v, Pen& pen) { std::vector<PointF> pt; for (size_t k = 0; k < v.size() && k < cu.z.size(); k++) pt.push_back(PointF(X(cu.z[k]), Y(v[k]))); if (pt.size() > 1) g.DrawLines(&pen, pt.data(), (INT)pt.size()); };
			if (!snr) { curve(cu.p, pp); curve(cu.n, pn); }
			else curve(cu.snr, pp);
			SolidBrush cb(cols[i % 8]);
			g.FillRectangle(&cb, R0 + 15, ly + 5, 18, 6);
			std::wstring t = cu.name;
			if (snr) t += cu.n.empty() ? L"\n  no air pass" : (cu.pen < 0 ? L"\n  SNR >= 6 dB to the depth" : L"\n  penetration " + std::to_wstring((int)std::lround(cu.pen)) + L" mm");
			g.DrawString(t.c_str(), -1, &fnt, PointF((REAL)R0 + 38, (REAL)ly - 2), &tb);
			ly += snr ? 42 : 24;
		}
		if (!snr) g.DrawString(L"solid: P_cal (noise subtracted if air pass)\ndashed: noise N", -1, &fnt, PointF((REAL)R0 + 15, (REAL)ly + 8), &tb);
	};
	panel(0, 520, pmin, pmax, (L"P_cal(z) and noise N(z), dB  -  " + c.probe + L", set " + c.setDir.substr(c.setDir.find_last_of(L'\\') + 1)).c_str(), L"dB", false);
	panel(520, 480, 0, smax, L"SNR(z) = P - N, dB", L"dB", true);
	CLSID png{}; UINT num = 0, sz = 0; GetImageEncodersSize(&num, &sz);
	std::vector<BYTE> eb(sz); ImageCodecInfo* ci = (ImageCodecInfo*)eb.data(); GetImageEncoders(num, sz, ci);
	for (UINT i = 0; i < num; i++) if (wcscmp(ci[i].MimeType, L"image/png") == 0) png = ci[i].Clsid;
	const std::wstring file = c.setDir + L"\\report.png";
	const bool ok = bmp.Save(file.c_str(), &png, NULL) == Ok;
	note = ok ? L"report.png" : L"report.png not written";
	return ok;
}

// ---------------------------------------------------------------- messages from the tab
LRESULT CsampleDlg::OnScCalTab(WPARAM w, LPARAM)
{
	switch (w)
	{
	case 1: ScCalStart(CK_PHANTOM); break;
	case 2: ScCalStart(CK_AIR); break;
	case 3: ScCalStart(CK_VERIFY); break;
	case 4: ScCalAbort(L"Abort button"); break;
	case 5:
		if (m_cal.Running() && m_cal.st == CST_CONTINUE)
		{
			// 18.12d: Continue is always allowed; with the strip red - a warning with sound (recorded in the pass log)
			const bool red = m_cal.kind != CK_AIR && m_cal_strip.ok && m_cal_strip.verdict == 2;
			const std::wstring sv = ScCal::StripVerdictText(m_cal_strip);
			if (m_cal_strip_wait) { m_own.CancelGrab(); m_cal_strip_wait = false; }
			m_cal.st = CST_SET; m_cal.tries = 0;
			if (m_cal.kind != CK_AIR) ScCalStripOverlay(true);
			m_cal_page.SetRunning(true, false, false);
			if (red) ScCalMsg(ScCalProgress() + L": WARNING - Continue with the strip not uniform (" + sv + L"); recording anyway", true);
			else ScCalMsg(ScCalProgress() + L": Continue - recording", false);
		}
		break;
	case 6:
	{
		if (m_cal.setDir.empty() || !m_cal.setHasPhantom) { ScCalMsg(L"Make active: no set with profiles in this run", true); break; }
		std::wstring err;
		if (!ScCal::SetActive(m_cal_root + L"\\active.json", m_cal.probe, m_cal.setDir, &err)) { ScCalMsg(L"Make active failed: " + err, true); break; }
		ScCalUpdateActive(L"Make active");
		ScAciSelectCalib(L"Make active", true);
		ScCalMsg(L"Active set for " + m_cal.probe + L": " + m_cal.setDir + L" (active.json); ACI profile now " + m_aci_pick_str, false);
		break;
	}
	case 7: ScCalSaveIni(); ScCalUpdateCounts(); break;
	}
	return 0;
}
