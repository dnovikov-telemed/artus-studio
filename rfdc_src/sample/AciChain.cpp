// AciChain.cpp — см. AciChain.h. Эталон: C:\rx\aci_chain\aci_chain.py.
#include "AciChain.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <thread>
#include <chrono>
#include <emmintrin.h>
#include "AciSimd.h"     // 24.12d (TASK_artus_studio_speed2.md): AVX2 kernels

bool AciConsts::operator==(const AciConsts& o) const
{
	return gainMin == o.gainMin && gainMax == o.gainMax && gainStep == o.gainStep && gainDefault == o.gainDefault && gainRef == o.gainRef &&
		drMin == o.drMin && drMax == o.drMax && drStep == o.drStep && drDefault == o.drDefault && pivotGray == o.pivotGray &&
		tgcCount == o.tgcCount && tgcRangeDb == o.tgcRangeDb && tgcSigmaFrac == o.tgcSigmaFrac && tgcBumpSigmaFrac == o.tgcBumpSigmaFrac &&
		linePitchMm == o.linePitchMm && samplePitchMm == o.samplePitchMm && aaFwhmFrac == o.aaFwhmFrac && levelFloor == o.levelFloor;
}

std::wstring AciConsts::Check() const
{
	std::wstring e;
	auto bad = [&](bool c, const wchar_t* t) { if (c) { if (!e.empty()) e += L"; "; e += t; } };
	bad(!(gainMin < gainMax) || !(gainStep > 0), L"need gain_min < gain_max, gain_step > 0");
	bad(!(drMin > 0 && drMin < drMax) || !(drStep > 0), L"need 0 < dr_min < dr_max, dr_step > 0");
	bad(tgcCount < 1 || tgcCount > ACI_TGC_MAX, L"need tgc_count 1..16");
	bad(!(tgcRangeDb > 0), L"need tgc_range_db > 0");
	bad(!(tgcSigmaFrac > 0) || !(tgcBumpSigmaFrac > 0), L"need tgc_sigma_frac > 0, tgc_bump_sigma_frac > 0");
	bad(!(linePitchMm > 0) || !(samplePitchMm > 0), L"need line_pitch_mm > 0, sample_pitch_mm > 0");
	bad(!(aaFwhmFrac >= 0 && aaFwhmFrac <= 10), L"need aa_fwhm_frac 0..10");
	bad(!(levelFloor > 0), L"need level_floor > 0");
	return e;
}

std::wstring AciConsts::Diff(const AciConsts& o) const
{
	std::wstring d;
	auto one = [&](const wchar_t* n, double a, double b) { if (a != b) { wchar_t t[128]; swprintf_s(t, L"%s%s: %.10g -> %.10g", d.empty() ? L"" : L"; ", n, a, b); d += t; } };
	one(L"gain_min", gainMin, o.gainMin); one(L"gain_max", gainMax, o.gainMax); one(L"gain_step", gainStep, o.gainStep);
	one(L"gain_default", gainDefault, o.gainDefault); one(L"gain_ref", gainRef, o.gainRef);
	one(L"dr_min", drMin, o.drMin); one(L"dr_max", drMax, o.drMax); one(L"dr_step", drStep, o.drStep); one(L"dr_default", drDefault, o.drDefault);
	one(L"pivot_gray", pivotGray, o.pivotGray); one(L"tgc_count", tgcCount, o.tgcCount); one(L"tgc_range_db", tgcRangeDb, o.tgcRangeDb);
	one(L"tgc_sigma_frac", tgcSigmaFrac, o.tgcSigmaFrac); one(L"tgc_bump_sigma_frac", tgcBumpSigmaFrac, o.tgcBumpSigmaFrac);
	one(L"line_pitch_mm", linePitchMm, o.linePitchMm); one(L"sample_pitch_mm", samplePitchMm, o.samplePitchMm);
	one(L"aa_fwhm_frac", aaFwhmFrac, o.aaFwhmFrac); one(L"level_floor", levelFloor, o.levelFloor);
	return d;
}

bool AciParams::operator==(const AciParams& o) const
{
	if (gain != o.gain || dr != o.dr || tgcMode != o.tgcMode || raster != o.raster || c != o.c || lcc != o.lcc || axialAvg != o.axialAvg || nrPct != o.nrPct) return false;
	for (int i = 0; i < ACI_TGC_MAX; i++) if (tgc[i] != o.tgc[i]) return false;
	return true;
}

// ---------- LCC constants ----------
bool LccConsts::operator==(const LccConsts& o) const
{
	return kMin == o.kMin && kMax == o.kMax && detailMin == o.detailMin && detailMax == o.detailMax && detailStep == o.detailStep && detailDefault == o.detailDefault &&
		kneeMin == o.kneeMin && kneeMax == o.kneeMax && kneeStep == o.kneeStep && kneeDefault == o.kneeDefault &&
		windowMin == o.windowMin && windowMax == o.windowMax && windowStep == o.windowStep && windowDefault == o.windowDefault;
}

std::wstring LccConsts::Check() const
{
	std::wstring e;
	auto bad = [&](bool c, const wchar_t* t) { if (c) { if (!e.empty()) e += L"; "; e += t; } };
	bad(!(kMin > 0 && kMin < kMax && kMax <= 2), L"need 0 < k_min < k_max <= 2");
	bad(!(detailMin > 0 && detailMin < detailMax && detailMax <= 300) || !(detailStep > 0) || !(detailDefault >= detailMin && detailDefault <= detailMax),
		L"need 0 < detail_min < detail_max <= 300, detail_step > 0, detail_min <= detail_default <= detail_max");
	bad(!(kneeMin > 0 && kneeMin < kneeMax && kneeMax < LCC_KNEE_OFF) || !(kneeStep > 0), L"need 0 < knee_min < knee_max < 99, knee_step > 0");
	bad(!(windowMin > 0 && windowMin < windowMax && windowMax <= 20) || !(windowStep > 0), L"need 0 < window_min < window_max <= 20, window_step > 0");
	return e;
}

std::wstring LccConsts::Diff(const LccConsts& o) const
{
	std::wstring d;
	auto one = [&](const wchar_t* n, double a, double b) { if (a != b) { wchar_t t[128]; swprintf_s(t, L"%s%s: %.10g -> %.10g", d.empty() ? L"" : L"; ", n, a, b); d += t; } };
	one(L"k_min", kMin, o.kMin); one(L"k_max", kMax, o.kMax);
	one(L"detail_min", detailMin, o.detailMin); one(L"detail_max", detailMax, o.detailMax); one(L"detail_step", detailStep, o.detailStep); one(L"detail_default", detailDefault, o.detailDefault);
	one(L"knee_min", kneeMin, o.kneeMin); one(L"knee_max", kneeMax, o.kneeMax); one(L"knee_step", kneeStep, o.kneeStep); one(L"knee_default", kneeDefault, o.kneeDefault);
	one(L"window_min", windowMin, o.windowMin); one(L"window_max", windowMax, o.windowMax); one(L"window_step", windowStep, o.windowStep); one(L"window_default", windowDefault, o.windowDefault);
	return d;
}

double LccConsts::KFor(double dr, double detailDr) const
{
	if (!(detailDr > 0) || !(dr > 0)) return kMax;
	const double k = dr / detailDr;
	return k < kMin ? kMin : (k > kMax ? kMax : k);
}

const wchar_t* LccKneeModeName(int m) { return m == LCC_KNEE_FLAT ? L"flat" : m == LCC_KNEE_RETURN ? L"return" : L"return_bright"; }
int LccKneeModeFromName(const wchar_t* s)
{
	if (!s) return -1;
	if (_wcsicmp(s, L"flat") == 0) return LCC_KNEE_FLAT;
	if (_wcsicmp(s, L"return") == 0) return LCC_KNEE_RETURN;
	if (_wcsicmp(s, L"return_bright") == 0) return LCC_KNEE_RETURN_BRIGHT;
	return -1;
}

// ---------- 15.12b: frame averaging ----------
const wchar_t* AciFaModeName(int m)
{
	static const wchar_t* n[ACI_FA_MODES] = { L"off", L"trad1", L"trad2", L"trad3", L"adaptive" };
	return (m >= 0 && m < ACI_FA_MODES) ? n[m] : L"off";
}
const wchar_t* AciFaModeTitle(int m)
{
	static const wchar_t* n[ACI_FA_MODES] = { L"Off", L"Traditional 1", L"Traditional 2", L"Traditional 3", L"Adaptive" };
	return (m >= 0 && m < ACI_FA_MODES) ? n[m] : L"Off";
}
int AciFaModeFromName(const wchar_t* s)
{
	if (!s) return -1;
	for (int m = 0; m < ACI_FA_MODES; m++) if (_wcsicmp(s, AciFaModeName(m)) == 0) return m;
	return -1;
}
const wchar_t* AciFaOrderName(int o) { return o == ACI_FA_AFTER_GRAY ? L"after_gray" : L"before_lcc"; }
const wchar_t* AciFaOrderTitle(int o) { return o == ACI_FA_AFTER_GRAY ? L"After gray" : L"Before LCC"; }
int AciFaOrderFromName(const wchar_t* s)
{
	if (!s) return -1;
	if (_wcsicmp(s, L"before_lcc") == 0) return ACI_FA_BEFORE_LCC;
	if (_wcsicmp(s, L"after_gray") == 0) return ACI_FA_AFTER_GRAY;
	return -1;
}
bool AciFaParams::operator==(const AciFaParams& o) const
{
	return mode == o.mode && order == o.order && tauMs[0] == o.tauMs[0] && tauMs[1] == o.tauMs[1] && tauMs[2] == o.tauMs[2] &&
		tauAdS == o.tauAdS && thrAdDb == o.thrAdDb && winAdMm == o.winAdMm;
}
FaParams AciFaParams::AdParams(double dr) const
{
	FaParams a;
	a.on = true; a.mode = 0;                    // simple: threshold in levels, the same for the whole frame
	a.tauS = tauAdS; a.winMm = winAdMm;
	a.thrLevels = order == ACI_FA_BEFORE_LCC ? thrAdDb * FA_DB_LEVELS : thrAdDb * 256.0 / (dr > 0 ? dr : 60.0);
	return a;
}

void AciFa::SetParams(const AciFaParams& p)
{
	if (p.mode != m_p.mode || p.order != m_p.order) m_reset = true;
	m_p = p;
	m_ad.SetParams(p.AdParams(60));
}

// 22.12f: conversion loops with restrict pointers (vectorised), parts of the rows in parallel
static void FaToX256(const float* __restrict x, uint16_t* __restrict u, size_t n) { for (size_t i = 0; i < n; i++) u[i] = FaDbToX256(x[i]); }
static void FaFromX256(const uint16_t* __restrict S, float* __restrict la, float* __restrict x, size_t n)
{
	for (size_t i = 0; i < n; i++) { const float v = FaX256ToDb(S[i]); la[i] = v; x[i] = v; }     // one pass instead of + memcpy
}

// before_lcc: FA on level L of the native I+Q grid (rows = depth, columns = beams)
void AciFa::ProcessL(float* x, int L, int R, double dzMm, double dxMm, long long tUs)
{
	const auto t0 = std::chrono::steady_clock::now();
	const size_t n = (size_t)L * R;
	if (L != m_nz || R != m_nx) { m_reset = true; m_nz = L; m_nx = R; }
	m_haveL = true;
	if (m_p.mode == ACI_FA_ADAPTIVE)
	{
		if (m_reset) { m_ad.Reset(); m_reset = false; m_frames = 0; m_tPrev = 0; }
		m_ad.SetParams(m_p.AdParams(0));
		m_x16.resize(n); m_o8.resize(n); m_lAd.resize(n);
		uint16_t* __restrict u = m_x16.data();
		// 22.12f (TASK_artus_studio_speed.md): conversions and the FrameAverager passes split over rows (m_threads), same values
		const int nt = (m_threads > 1 && L >= 64) ? m_threads : 1;
		m_ad.SetPool(m_pool.get(), nt);
		auto rowsPar = [&](const std::function<void(size_t, size_t)>& f)
		{
			if (nt <= 1) { f(0, n); return; }
			m_pool->Run(L, nt, [&](int l0, int l1) { f((size_t)l0 * R, (size_t)l1 * R); });
		};
		rowsPar([&](size_t i0, size_t i1) { FaToX256(x + i0, u + i0, i1 - i0); });
		// FrameAverager rows = depth samples of the I+Q grid (contiguous over beams): "beam pitch" = dz, "point step" = dx.
		// The box window and the update are separable and integer -> the same result as rows = beams.
		FaGeom g; g.beamPitchMm = dzMm; g.dzMm = dxMm;
		m_ad.ProcessX16(u, L, R, R, g, tUs, m_o8.data());
		const uint16_t* S = m_ad.State().data();
		float* __restrict la = m_lAd.data();
		rowsPar([&](size_t i0, size_t i1) { FaFromX256(S + i0, la + i0, x + i0, i1 - i0); });
		m_dtMs = m_tPrev ? (tUs - m_tPrev) / 1000.0 : 0; m_tPrev = tUs;
		m_alpha = m_ad.Stats().kMean;
		m_frames++;
	}
	else if (m_p.mode >= ACI_FA_TRAD1 && m_p.mode <= ACI_FA_TRAD3)
	{
		if (m_reset || m_y.size() != n)
		{
			m_y.assign(x, x + n);
			m_reset = false; m_frames = 1; m_tPrev = tUs; m_dtMs = 0; m_alpha = 1;
		}
		else
		{
			long long dt = tUs - m_tPrev;
			if (dt <= 0) dt = m_dtMs > 0 ? (long long)(m_dtMs * 1000.0) : 30000;     // same time stamp: last interval
			m_tPrev = tUs;
			m_dtMs = dt / 1000.0;
			const double tau = (std::max)(m_p.tauMs[m_p.mode - ACI_FA_TRAD1], 0.1);
			m_alpha = 1.0 - std::exp(-m_dtMs / tau);
			const float a = (float)m_alpha;
			float* __restrict y = m_y.data();
			for (size_t i = 0; i < n; i++) { y[i] += a * (x[i] - y[i]); x[i] = y[i]; }
			m_frames++;
		}
	}
	else { m_reset = true; m_frames = 0; m_haveL = false; }
	m_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void AciFa::Process(const float* gT, int nx, int nz, double dxMm, double dzMm, long long tUs, uint8_t* outT, double dr)
{
	m_haveL = false;
	const auto t0 = std::chrono::steady_clock::now();
	const size_t n = (size_t)nx * nz;
	auto round8 = [](float g) { g = g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g); return (uint8_t)_mm_cvtss_si32(_mm_set_ss(g)); };   // as xgray (round half to even)
	if (nx != m_nx || nz != m_nz) { m_reset = true; m_nx = nx; m_nz = nz; }
	if (m_p.mode == ACI_FA_ADAPTIVE)
	{
		if (m_reset) { m_ad.Reset(); m_reset = false; m_frames = 0; m_tPrev = 0; }
		m_ad.SetParams(m_p.AdParams(dr));
		FaGeom g; g.beamPitchMm = dxMm; g.dzMm = dzMm;
		m_ad.ProcessF(gT, nx, nz, nz, g, tUs, outT);
		m_dtMs = m_tPrev ? (tUs - m_tPrev) / 1000.0 : 0; m_tPrev = tUs;
		m_alpha = m_ad.Stats().kMean;
		m_frames++;
	}
	else if (m_p.mode >= ACI_FA_TRAD1 && m_p.mode <= ACI_FA_TRAD3)
	{
		if (m_reset || m_y.size() != n)
		{
			m_y.assign(gT, gT + n);
			m_reset = false; m_frames = 1; m_tPrev = tUs; m_dtMs = 0; m_alpha = 1;
		}
		else
		{
			long long dt = tUs - m_tPrev;
			if (dt <= 0) dt = m_dtMs > 0 ? (long long)(m_dtMs * 1000.0) : 30000;     // same time stamp: last interval
			m_tPrev = tUs;
			m_dtMs = dt / 1000.0;
			const double tau = (std::max)(m_p.tauMs[m_p.mode - ACI_FA_TRAD1], 0.1);
			m_alpha = 1.0 - std::exp(-m_dtMs / tau);
			const float a = (float)m_alpha;
			float* __restrict y = m_y.data();
			for (size_t i = 0; i < n; i++) y[i] += a * (gT[i] - y[i]);
			m_frames++;
		}
		for (size_t i = 0; i < n; i++) outT[i] = round8(m_y[i]);
	}
	else
	{
		for (size_t i = 0; i < n; i++) outT[i] = round8(gT[i]);
		m_reset = true; m_frames = 0;
	}
	m_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

int AciChain::LccBoxWidth(double windowMm, double stepMm)
{
	if (!(windowMm > 0) || !(stepMm > 0)) return 1;
	const double s = windowMm / 2.3548 / stepMm;
	int w = (int)std::nearbyint(std::sqrt(4.0 * s * s + 1.0));    // round half to even, as Python round()
	return (w % 2 == 1) ? w : w + 1;
}

// ---------- профиль ----------
bool AciProfile::Load(const std::wstring& file, std::wstring* err)
{
	z.clear(); v.clear(); path = file;
	FILE* f = nullptr;
	if (_wfopen_s(&f, file.c_str(), L"rt") != 0 || !f) { if (err) *err = L"cannot open: " + file; return false; }
	char line[512];
	while (fgets(line, sizeof(line), f))
	{
		const char* p = line;
		while (*p == ' ' || *p == '\t' || *p == '\xEF' || *p == '\xBB' || *p == '\xBF') p++;   // пробелы и BOM
		if (*p == '#' || *p == '\r' || *p == '\n' || !*p) continue;
		double a, b;
		if (sscanf_s(p, "%lf , %lf", &a, &b) == 2) { z.push_back(a); v.push_back(b); }
	}
	fclose(f);
	for (size_t i = 1; i < z.size(); i++)
		if (!(z[i] > z[i - 1])) { if (err) *err = L"z is not increasing: " + file; z.clear(); v.clear(); return false; }
	if (!Valid()) { if (err) *err = L"fewer than 2 data rows: " + file; return false; }
	return true;
}

double AciProfile::At(double zmm) const
{
	if (z.empty()) return 0;
	if (zmm <= z.front()) return v.front();
	if (zmm >= z.back()) return v.back();
	size_t hi = std::upper_bound(z.begin(), z.end(), zmm) - z.begin();
	size_t lo = hi - 1;
	double t = (zmm - z[lo]) / (z[hi] - z[lo]);
	return v[lo] + t * (v[hi] - v[lo]);
}

// ---------- веса (как scipy.ndimage) ----------
static void GaussKernel(double sigma, int& radius, std::vector<double>& w)
{
	if (!(sigma > 0)) { radius = 0; w.assign(1, 1.0); return; }   // aa_fwhm_frac = 0: без сглаживания
	radius = (int)(4.0 * sigma + 0.5);                 // truncate = 4,0
	w.assign(2 * radius + 1, 0.0);
	double s = 0;
	for (int i = -radius; i <= radius; i++) { w[i + radius] = std::exp(-0.5 / (sigma * sigma) * i * i); s += w[i + radius]; }
	for (double& x : w) x /= s;
}

// узлы выхода pos_k = k*f; ядро = (1−t)·g(a) + t·g(a−1), индекс i0+a с повтором края
static void BuildTaps(int nIn, int nOut, double f, double sigma, bool raster, int& taps, std::vector<int>& idx, std::vector<float>& w)
{
	if (!raster)
	{
		taps = 1; idx.resize(nOut); w.assign(nOut, 1.0f);
		for (int k = 0; k < nOut; k++) idx[k] = k;
		return;
	}
	int r; std::vector<double> g;
	GaussKernel(sigma, r, g);
	taps = 2 * r + 2;
	idx.resize((size_t)nOut * taps); w.resize((size_t)nOut * taps);
	for (int k = 0; k < nOut; k++)
	{
		const double pos = k * f;
		const int i0 = (int)std::floor(pos);
		const double t = pos - i0;
		for (int a = -r; a <= r + 1; a++)
		{
			double ww = 0;
			if (a <= r) ww += (1.0 - t) * g[a + r];
			if (a - 1 >= -r) ww += t * g[a - 1 + r];
			const int j = (std::min)((std::max)(i0 + a, 0), nIn - 1);
			idx[(size_t)k * taps + a + r] = j;
			w[(size_t)k * taps + a + r] = (float)ww;
		}
	}
}

AciChain::AciChain() {}

void AciChain::SetProfiles(const AciProfile& calib, const AciProfile& target)
{
	m_calib = calib; m_target = target;
	m_rowOffValid = false;
}

void AciChain::PrepGeom(const AciInput& in, const AciParams& p)
{
	const bool raster = p.raster;
	const AciConsts& c = p.c;
	if (in.L == m_L && in.R == m_R && in.dzMm == m_dz && in.dxMm == m_dx && raster == m_raster && !m_zIdx.empty() &&
	    c.linePitchMm == m_gLine && c.samplePitchMm == m_gSample && c.aaFwhmFrac == m_gAa) return;
	m_L = in.L; m_R = in.R; m_dz = in.dzMm; m_dx = in.dxMm; m_raster = raster;
	m_gLine = c.linePitchMm; m_gSample = c.samplePitchMm; m_gAa = c.aaFwhmFrac;
	if (raster)
	{
		const double fz = c.samplePitchMm / in.dzMm, fx = c.linePitchMm / in.dxMm;
		m_nz = (int)std::floor((in.L - 1) / fz) + 1;
		m_nx = (int)std::floor((in.R - 1) / fx) + 1;
		// σ = FWHM/2,355, FWHM = aa_fwhm_frac · шаг выхода в отсчётах входа (эталон: frac = 1)
		BuildTaps(in.L, m_nz, fz, c.aaFwhmFrac * fz / 2.355, true, m_zTaps, m_zIdx, m_zW);
		BuildTaps(in.R, m_nx, fx, c.aaFwhmFrac * fx / 2.355, true, m_xTaps, m_xIdx, m_xW);
		m_outDz = c.samplePitchMm; m_outDx = c.linePitchMm;
	}
	else
	{
		m_nz = in.L; m_nx = in.R;
		BuildTaps(in.L, m_nz, 1, 0, false, m_zTaps, m_zIdx, m_zW);
		BuildTaps(in.R, m_nx, 1, 0, false, m_xTaps, m_xIdx, m_xW);
		m_outDz = in.dzMm; m_outDx = in.dxMm;
	}
	m_pValid = false;           // TGC зависит от nz
	m_rowOffValid = false;
}

void AciChain::PrepRows(const AciInput& in)
{
	if (m_rowOffValid && in.z0Mm == m_z0 && (int)m_rowOff.size() == in.L) return;
	m_z0 = in.z0Mm;
	m_rowOff.resize(in.L);
	for (int l = 0; l < in.L; l++)
	{
		const double z = in.z0Mm + l * in.dzMm;
		m_rowOff[l] = (float)(-m_calib.At(z) + m_target.At(z));
	}
	m_rowOffValid = true;
}

void AciChain::TgcCurve(const std::vector<double>& z, const double* s, int n, double depthMm, int mode, std::vector<double>& out,
                         double sigmaFrac, double bumpSigmaFrac)
{
	const size_t N = z.size();
	out.assign(N, 0.0);
	if (N == 0 || n <= 0) return;
	const double sp = depthMm / n;
	if (mode == 0)                                    // bump
	{
		const double sig = bumpSigmaFrac * sp;
		for (size_t i = 0; i < N; i++)
		{
			double t = 0;
			for (int k = 0; k < n; k++) { const double d = (z[i] - (k + 0.5) * sp) / sig; t += s[k] * std::exp(-0.5 * d * d); }
			out[i] = t;
		}
		return;
	}
	// pou: np.interp по узлам (за краями — крайнее значение), затем gaussian_filter1d(sigma = 0,5·sp/dz, mode nearest)
	std::vector<double> lin(N);
	for (size_t i = 0; i < N; i++)
	{
		const double zz = z[i];
		const double n0 = 0.5 * sp, n1 = (n - 0.5) * sp;
		if (zz <= n0) lin[i] = s[0];
		else if (zz >= n1) lin[i] = s[n - 1];
		else { int k = (int)std::floor(zz / sp - 0.5); k = (std::min)(k, n - 2); const double t = (zz - (k + 0.5) * sp) / sp; lin[i] = s[k] + t * (s[k + 1] - s[k]); }
	}
	if (N < 2) { out = lin; return; }
	const double dz = z[1] - z[0];
	int r; std::vector<double> g;
	GaussKernel(sigmaFrac * sp / dz, r, g);
	for (size_t i = 0; i < N; i++)
	{
		double t = 0;
		for (int a = -r; a <= r; a++) { long long j = (long long)i + a; j = j < 0 ? 0 : (j >= (long long)N ? N - 1 : j); t += g[a + r] * lin[(size_t)j]; }
		out[i] = t;
	}
}

// 1) + 2): x[l][c] = 20·lg(sqrt(I²+Q²) + 0,5) − P + T
void AciChain::LevelRows(const AciInput& in, int l0, int l1, float bias, bool addOff)
{
	const int R = in.R;
	if (AciSimdAvx2On() && in.sampleStride == 2 && in.Q == in.I + 1 && l1 > l0)
		AciAvx2::ToPInterleaved(in.I, in.beamStride, R, l0, l1, 1, bias, 1.0f, &m_x[(size_t)l0 * R]);     // 24.12d: the same floats
	else if (in.sampleStride <= in.beamStride || R == 1)
	{
		// ближние отсчёты — вдоль луча (буфер прибора): блоки по 16 точек, внутри — по лучам
		for (int lb = l0; lb < l1; lb += 16)
		{
			const int le = (std::min)(lb + 16, l1);
			for (int c = 0; c < R; c++)
			{
				const int16_t* pi = in.I + c * in.beamStride;
				const int16_t* pq = in.Q + c * in.beamStride;
				for (int l = lb; l < le; l++)
				{
					const float a = pi[l * in.sampleStride] + bias, b = pq[l * in.sampleStride] + bias;
					m_x[(size_t)l * R + c] = a * a + b * b;
				}
			}
		}
	}
	else
	{
		for (int l = l0; l < l1; l++)
		{
			const int16_t* pi = in.I + l * in.sampleStride;
			const int16_t* pq = in.Q + l * in.sampleStride;
			float* xr = &m_x[(size_t)l * R];
			for (int c = 0; c < R; c++) { const float a = pi[c * in.beamStride] + bias, b = pq[c * in.beamStride] + bias; xr[c] = a * a + b * b; }
		}
	}
	const bool avx = AciSimdAvx2On();     // 24.12d (TASK_artus_studio_speed2.md): log10 by the series of Db20Sqrt, |dL| <= 0.0001 dB
	for (int l = l0; l < l1; l++)
	{
		float* xr = &m_x[(size_t)l * R];
		const float off = addOff ? m_rowOff[l] : 0.0f;   // LCC: L without (-P + T); the offset is added after LCC
		const float fl = m_floor;
		if (avx) { AciAvx2::L20Off(xr, R, fl, off); continue; }
		for (int c = 0; c < R; c++) xr[c] = 20.0f * std::log10(std::sqrt(xr[c]) + fl) + off;
	}
}

// 24.12 (TASK_artus_studio_speed2.md, 2.2): axial power mean, the same sums as AciCompound::ToP (acc += I^2 + Q^2, then acc / f)
void AciChain::AxialL(const AciInput& in, int f, float bias, std::vector<float>& dst)
{
	const int So = in.L / f, R = in.R;
	dst.resize((size_t)So * R);
	const float inv = 1.0f / (float)f, fl = m_floor;
	const bool avx = AciSimdAvx2On();
	const int nt = m_threads;
	auto work = [&](int part)
	{
		const int r0 = (int)((long long)So * part / nt), r1 = (int)((long long)So * (part + 1) / nt);
		if (r1 <= r0) return;
		if (avx && in.sampleStride == 2 && in.Q == in.I + 1) AciAvx2::ToPInterleaved(in.I, in.beamStride, R, r0, r1, f, bias, inv, &dst[(size_t)r0 * R]);
		else
			for (int c = 0; c < R; c++)
			{
				const int16_t* pi = in.I + (ptrdiff_t)c * in.beamStride;
				const int16_t* pq = in.Q + (ptrdiff_t)c * in.beamStride;
				for (int r = r0; r < r1; r++)
				{
					float acc = 0.0f;
					for (int q = 0; q < f; q++)
					{
						const ptrdiff_t l = (ptrdiff_t)(r * f + q) * in.sampleStride;
						const float a = pi[l] + bias, b = pq[l] + bias;
						acc += a * a + b * b;
					}
					dst[(size_t)r * R + c] = acc * inv;
				}
			}
		for (int r = r0; r < r1; r++)
		{
			float* xr = &dst[(size_t)r * R];
			if (avx) { AciAvx2::L20Off(xr, R, fl, 0.0f); continue; }
			for (int c = 0; c < R; c++) xr[c] = 20.0f * std::log10(std::sqrt(xr[c]) + fl);
		}
	};
	if (nt <= 1) work(0);
	else m_pool->Parts(nt, work);
}

// 15.12d: L for FA before_lcc in the FA thread (the same LevelRows and row split as Render, phase 1 with rawL)
void AciChain::LevelL(const AciInput& in, const AciParams& p, std::vector<float>& x)
{
	const int L = in.L, R = in.R;
	m_floor = (float)p.c.levelFloor;
	const float bias = (p.lcc.on && p.lcc.iqBias) ? 0.5f : 0.0f;
	{	// 24.12 (speed2, 2.2): axial_avg > 1 - L on S / f rows (the caller sets the geometry: AxialGeom)
		const int fA = (std::min)((std::max)(p.axialAvg, 1), 3);
		if (fA > 1 && L / fA >= 2) { AxialL(in, fA, bias, x); return; }
	}
	m_x.resize((size_t)L * R);
	const int nt = m_threads;
	auto work = [&](int part)
	{
		const int l0 = (int)((long long)L * part / nt), l1 = (int)((long long)L * (part + 1) / nt);
		LevelRows(in, l0, l1, bias, false);
	};
	if (nt <= 1) work(0);
	else m_pool->Parts(nt, work);     // 22.12f: persistent threads, same parts
	x.swap(m_x);
}

// 3a) проход по z: y[k][c] = Σ_t wz[k][t] · x[iz[k][t]][c]
void AciChain::ZPass(int k0, int k1, int R)
{
	for (int k = k0; k < k1; k++)
	{
		float* yr = &m_y[(size_t)k * R];
		const int* id = &m_zIdx[(size_t)k * m_zTaps];
		const float* w = &m_zW[(size_t)k * m_zTaps];
		if (AciSimdAvx2On())
		{	// 24.12d: the same per element
			AciAvx2::Scale(yr, &m_x[(size_t)id[0] * R], w[0], R);
			for (int t = 1; t < m_zTaps; t++) { if (w[t] == 0.0f) continue; AciAvx2::Axpy(yr, &m_x[(size_t)id[t] * R], w[t], R); }
			continue;
		}
		{
			const float* xr = &m_x[(size_t)id[0] * R]; const float ww = w[0];
			for (int c = 0; c < R; c++) yr[c] = ww * xr[c];
		}
		for (int t = 1; t < m_zTaps; t++)
		{
			const float* xr = &m_x[(size_t)id[t] * R]; const float ww = w[t];
			if (ww == 0.0f) continue;
			for (int c = 0; c < R; c++) yr[c] += ww * xr[c];
		}
	}
}

// ---------- LCC (lcc.py) ----------
// local_mean = 3 moving-average passes of odd width w per axis, edge replication (np.pad 'edge'), running sums in double,
// every pass output rounded to float32 (as lcc.movavg). The 3 passes are cascaded in one sweep over the first index of a
// [N][M] array (columns c0..c1, vectorised across columns): stage outputs live in ring buffers of w+1 rows (fit in cache),
// so the array is read once. Order of additions is the same as 3 separate passes -> identical float results.
// sink(i, row) receives the final row i (n = c1 - c0 values).
static void LccAccAdd(double* __restrict a, const float* __restrict s, int n) { if (AciSimdAvx2On()) { AciAvx2::LccAccAdd(a, s, n); return; } for (int c = 0; c < n; c++) a[c] += s[c]; }
static void LccAccUpd(double* __restrict a, const float* __restrict si, const float* __restrict so, int n)
{ if (AciSimdAvx2On()) { AciAvx2::LccAccUpd(a, si, so, n); return; } for (int c = 0; c < n; c++) a[c] += (double)si[c] - (double)so[c]; }
static void LccAccOut(const double* __restrict a, float* __restrict d, int n, double inv) { if (AciSimdAvx2On()) { AciAvx2::LccAccOut(a, d, n, inv); return; } for (int c = 0; c < n; c++) d[c] = (float)(a[c] * inv); }

template <class Sink>
static void LccCascade3(const float* src, int N, int M, int c0, int c1, int w, Sink sink)
{
	const int n = c1 - c0;
	if (n <= 0 || N <= 0) return;
	if (w <= 1) { for (int i = 0; i < N; i++) sink(i, src + (size_t)i * M + c0); return; }
	const int r = w / 2, W = w + 1;
	const double inv = 1.0 / w;
	std::vector<float> r1((size_t)W * n), r2((size_t)W * n), out(n);
	std::vector<double> a1(n), a2(n), a3(n);
	const float* const s0 = src + c0;
	float* const p1 = r1.data(); float* const p2 = r2.data();
	auto cl = [N](int j) { return j < 0 ? 0 : (j >= N ? N - 1 : j); };
	// stage: output row i of a moving average over rows of the previous stage (base + (cl(q) % mod) * stride)
	auto stage = [&](int i, double* acc, const float* base, int mod, size_t stride, float* dst)
	{
		auto row = [&](int q) { const int j = cl(q); return base + (size_t)(mod ? j % mod : j) * stride; };
		if (i == 0)
		{
			std::fill(acc, acc + n, 0.0);
			for (int q = -r; q <= r; q++) LccAccAdd(acc, row(q), n);
		}
		else LccAccUpd(acc, row(i + r), row(i - r - 1), n);
		LccAccOut(acc, dst, n, inv);
	};
	for (int j = 0; j < N + 2 * r; j++)
	{
		if (j < N) stage(j, a1.data(), s0, 0, (size_t)M, p1 + (size_t)(j % W) * n);
		const int i2 = j - r;
		if (i2 >= 0 && i2 < N) stage(i2, a2.data(), p1, W, (size_t)n, p2 + (size_t)(i2 % W) * n);
		const int i3 = j - 2 * r;
		if (i3 >= 0 && i3 < N) { stage(i3, a3.data(), p2, W, (size_t)n, out.data()); sink(i3, (const float*)out.data()); }
	}
}

// depth: columns c0..c1 of m_x [L][R] -> local mean along depth -> m_t [L][R]
void AciChain::LccMeanZ(int c0, int c1, int L, int R, int w)
{
	float* T = m_t.data();
	const size_t nb = sizeof(float) * (size_t)(c1 - c0);
	LccCascade3(m_x.data(), L, R, c0, c1, w, [&](int i, const float* row) { memcpy(T + (size_t)i * R + c0, row, nb); });
}

// compression of one row (contiguous, branch-free -> vectorised): y = m + f(L - m) + off
static void LccCompressRow(float* __restrict x, const float* __restrict m, int n, float k, float knee, float kk, bool noKnee, float off, int mode, float k2, float knee2)
{
	if (AciSimdAvx2On()) { AciAvx2::LccCompressRow(x, m, n, k, knee, kk, noKnee, off, mode, k2, knee2); return; }     // 24.12d
	if (noKnee) { for (int c = 0; c < n; c++) { const float d = x[c] - m[c]; x[c] = (m[c] + k * d) + off; } return; }
	if (mode != LCC_KNEE_FLAT)
	{
		// 15.12b return / return_bright (lcc.py): ret = |d| <= 2*knee ? sign(d)*(k*knee + (2-k)*(|d|-knee)) : d; flat as below;
		// return_bright: d > 0 -> ret, d <= 0 -> flat
		const __m128 K = _mm_set1_ps(k), KN = _mm_set1_ps(knee), KK = _mm_set1_ps(kk), OF = _mm_set1_ps(off), SG = _mm_set1_ps(-0.0f);
		const __m128 K2 = _mm_set1_ps(k2), KN2 = _mm_set1_ps(knee2), Z = _mm_setzero_ps();
		const __m128 ALLRET = mode == LCC_KNEE_RETURN ? _mm_castsi128_ps(_mm_set1_epi32(-1)) : Z;
		int c = 0;
		for (; c + 4 <= n; c += 4)
		{
			const __m128 mv = _mm_loadu_ps(m + c), d = _mm_sub_ps(_mm_loadu_ps(x + c), mv);
			const __m128 sg = _mm_and_ps(d, SG), a = _mm_andnot_ps(SG, d);
			const __m128 lin = _mm_mul_ps(K, d);
			const __m128 flat = _mm_xor_ps(_mm_sub_ps(_mm_add_ps(KK, a), KN), sg);
			const __m128 r1 = _mm_xor_ps(_mm_add_ps(KK, _mm_mul_ps(K2, _mm_sub_ps(a, KN))), sg);
			const __m128 le2 = _mm_cmple_ps(a, KN2);
			const __m128 ret = _mm_or_ps(_mm_and_ps(le2, r1), _mm_andnot_ps(le2, d));
			const __m128 useRet = _mm_or_ps(ALLRET, _mm_cmpgt_ps(d, Z));
			const __m128 sat = _mm_or_ps(_mm_and_ps(useRet, ret), _mm_andnot_ps(useRet, flat));
			const __m128 le = _mm_cmple_ps(a, KN);
			const __m128 y = _mm_or_ps(_mm_and_ps(le, lin), _mm_andnot_ps(le, sat));
			_mm_storeu_ps(x + c, _mm_add_ps(_mm_add_ps(mv, y), OF));
		}
		for (; c < n; c++)
		{
			const float d = x[c] - m[c], a = std::fabs(d);
			float y;
			if (a <= knee) y = k * d;
			else if (mode == LCC_KNEE_RETURN || d > 0.0f) { const float r = kk + k2 * (a - knee); y = a <= knee2 ? (d < 0.0f ? -r : r) : d; }
			else { const float s = kk + a - knee; y = d < 0.0f ? -s : s; }
			x[c] = (m[c] + y) + off;
		}
		return;
	}
	// SSE2: same operations as the scalar tail, select via masks (MSVC does not vectorise ?:)
	const __m128 K = _mm_set1_ps(k), KN = _mm_set1_ps(knee), KK = _mm_set1_ps(kk), OF = _mm_set1_ps(off), SG = _mm_set1_ps(-0.0f);
	int c = 0;
	for (; c + 4 <= n; c += 4)
	{
		const __m128 mv = _mm_loadu_ps(m + c), d = _mm_sub_ps(_mm_loadu_ps(x + c), mv);
		const __m128 a = _mm_andnot_ps(SG, d);
		const __m128 lin = _mm_mul_ps(K, d);
		const __m128 s = _mm_sub_ps(_mm_add_ps(KK, a), KN);
		const __m128 sat = _mm_xor_ps(s, _mm_and_ps(d, SG));            // sign of d (s > 0 when a > knee)
		const __m128 le = _mm_cmple_ps(a, KN);
		const __m128 y = _mm_or_ps(_mm_and_ps(le, lin), _mm_andnot_ps(le, sat));
		_mm_storeu_ps(x + c, _mm_add_ps(_mm_add_ps(mv, y), OF));
	}
	for (; c < n; c++)
	{
		const float d = x[c] - m[c], a = std::fabs(d);
		const float lin = k * d, s = kk + a - knee, sat = d < 0.0f ? -s : s;
		x[c] = (m[c] + (a <= knee ? lin : sat)) + off;
	}
}

// beams: rows l0..l1 in blocks of 16 rows: tile [R][16] (in L1) -> 3 passes across beams (vectorised over the 16 rows)
// -> local mean m (tile [R][16]); then per row y = m + f(L - m) + (-P + T) -> m_x
void AciChain::LccRows(int l0, int l1, int L, int R, int w, const LccParams& p)
{
	(void)L;
	const float k = (float)p.k, knee = (float)p.kneeDb, kk = (float)(p.k * p.kneeDb);
	const float k2 = (float)(2.0 - p.k), knee2 = (float)(2.0 * p.kneeDb);
	const bool noKnee = p.kneeDb >= LCC_KNEE_OFF;
	const int B = 16;
	std::vector<float> tile((size_t)R * B), tm((size_t)R * B), mrow(R);
	for (int lb = l0; lb < l1; lb += B)
	{
		const int nb = (std::min)(B, l1 - lb);
		for (int q = 0; q < nb; q++) { const float* s = &m_t[(size_t)(lb + q) * R]; for (int c = 0; c < R; c++) tile[(size_t)c * nb + q] = s[c]; }
		float* TM = tm.data();
		LccCascade3(tile.data(), R, nb, 0, nb, w, [&](int c, const float* row) { memcpy(TM + (size_t)c * nb, row, sizeof(float) * nb); });
		for (int q = 0; q < nb; q++)
		{
			for (int c = 0; c < R; c++) mrow[c] = TM[(size_t)c * nb + q];
			LccCompressRow(&m_x[(size_t)(lb + q) * R], mrow.data(), R, k, knee, kk, noKnee, m_rowOff[lb + q], p.kneeMode, k2, knee2);
		}
	}
}

// ---------- 25.12 Noise reduction (TASK_artus_studio_noise.md, item 1) ----------
// SSE2 / scalar kernels; AciAvx2::Nr* do the same float operations in 8 lanes (bit for bit). Reference: aci_chain\noise_reduction.py.
static float NrExp10S(float x)       // 10^(x / 10) = 2^y, y = x lg2(10) / 10: n = round(y), 2^(y - n) by the Cephes exp2f polynomial
{
	float y = x * 0.33219280948873623f;
	y = y < -126.0f ? -126.0f : (y > 126.0f ? 126.0f : y);
	const int n = _mm_cvtss_si32(_mm_set_ss(y));
	const float f = y - (float)n;
	float p = 1.535336188319500e-4f;
	p = p * f + 1.339887440266574e-3f; p = p * f + 9.618437357674640e-3f; p = p * f + 5.550332471162809e-2f;
	p = p * f + 2.402264791363012e-1f; p = p * f + 6.931472028550421e-1f; p = p * f;
	const float e = 1.0f + p;
	return e * _mm_cvtss_f32(_mm_castsi128_ps(_mm_cvtsi32_si128((n + 127) << 23)));
}
static float NrDb10S(float x)        // 10 lg(x), x > 0: the series of Db10_4 (AciCompound.cpp)
{
	const __m128i b = _mm_castps_si128(_mm_set_ss(x));
	const float e = (float)((_mm_cvtsi128_si32(b) >> 23) - 127);
	const float m = _mm_cvtss_f32(_mm_castsi128_ps(_mm_cvtsi32_si128((_mm_cvtsi128_si32(b) & 0x007FFFFF) | 0x3F800000)));
	const float t = (m - 1.0f) / (m + 1.0f), t2 = t * t;
	float pl = 0.4121985831111324f + t2 * 0.3205989f;
	pl = 0.5770780163555854f + t2 * pl; pl = 0.9617966939259756f + t2 * pl; pl = 2.8853900817779268f + t2 * pl;
	return (e + t * pl) * 3.010299956639812f;
}
static inline __m128 NrDb10_4(__m128 x)
{
	const __m128i b = _mm_castps_si128(x);
	const __m128 e = _mm_cvtepi32_ps(_mm_sub_epi32(_mm_srli_epi32(b, 23), _mm_set1_epi32(127)));
	const __m128 m = _mm_castsi128_ps(_mm_or_si128(_mm_and_si128(b, _mm_set1_epi32(0x007FFFFF)), _mm_set1_epi32(0x3F800000)));
	const __m128 one = _mm_set1_ps(1.0f);
	const __m128 t = _mm_div_ps(_mm_sub_ps(m, one), _mm_add_ps(m, one)), t2 = _mm_mul_ps(t, t);
	__m128 pl = _mm_add_ps(_mm_set1_ps(0.4121985831111324f), _mm_mul_ps(t2, _mm_set1_ps(0.3205989f)));
	pl = _mm_add_ps(_mm_set1_ps(0.5770780163555854f), _mm_mul_ps(t2, pl));
	pl = _mm_add_ps(_mm_set1_ps(0.9617966939259756f), _mm_mul_ps(t2, pl));
	pl = _mm_add_ps(_mm_set1_ps(2.8853900817779268f), _mm_mul_ps(t2, pl));
	return _mm_mul_ps(_mm_add_ps(e, _mm_mul_ps(t, pl)), _mm_set1_ps(3.010299956639812f));
}
static void NrExp10(const float* x, float* p, int n)
{
	if (AciSimdAvx2On()) { AciAvx2::NrExp10(x, p, n); return; }
	const __m128 k = _mm_set1_ps(0.33219280948873623f), lo = _mm_set1_ps(-126.0f), hi = _mm_set1_ps(126.0f), one = _mm_set1_ps(1.0f);
	int i = 0;
	for (; i + 4 <= n; i += 4)
	{
		__m128 y = _mm_mul_ps(_mm_loadu_ps(x + i), k);
		y = _mm_min_ps(_mm_max_ps(y, lo), hi);
		const __m128i ni = _mm_cvtps_epi32(y);
		const __m128 f = _mm_sub_ps(y, _mm_cvtepi32_ps(ni));
		__m128 q = _mm_set1_ps(1.535336188319500e-4f);
		q = _mm_add_ps(_mm_mul_ps(q, f), _mm_set1_ps(1.339887440266574e-3f));
		q = _mm_add_ps(_mm_mul_ps(q, f), _mm_set1_ps(9.618437357674640e-3f));
		q = _mm_add_ps(_mm_mul_ps(q, f), _mm_set1_ps(5.550332471162809e-2f));
		q = _mm_add_ps(_mm_mul_ps(q, f), _mm_set1_ps(2.402264791363012e-1f));
		q = _mm_add_ps(_mm_mul_ps(q, f), _mm_set1_ps(6.931472028550421e-1f));
		q = _mm_mul_ps(q, f);
		const __m128 e = _mm_add_ps(one, q);
		const __m128 s = _mm_castsi128_ps(_mm_slli_epi32(_mm_add_epi32(ni, _mm_set1_epi32(127)), 23));
		_mm_storeu_ps(p + i, _mm_mul_ps(e, s));
	}
	for (; i < n; i++) p[i] = NrExp10S(x[i]);
}
static void NrSym(float* o, const float* a, const float* b, float w, int n)
{
	if (AciSimdAvx2On()) { AciAvx2::NrSym(o, a, b, w, n); return; }
	const __m128 W = _mm_set1_ps(w);
	int i = 0;
	for (; i + 4 <= n; i += 4) _mm_storeu_ps(o + i, _mm_add_ps(_mm_loadu_ps(o + i), _mm_mul_ps(W, _mm_add_ps(_mm_loadu_ps(a + i), _mm_loadu_ps(b + i)))));
	for (; i < n; i++) o[i] = o[i] + w * (a[i] + b[i]);
}
static void NrRowX(const float* tp, float* o, const float* g, int r, int n)
{
	if (AciSimdAvx2On()) { AciAvx2::NrRowX(tp, o, g, r, n); return; }
	int c = 0;
	for (; c + 4 <= n; c += 4)
	{
		const float* q = tp + c + r;
		__m128 s = _mm_mul_ps(_mm_set1_ps(g[0]), _mm_loadu_ps(q));
		for (int t = 1; t <= r; t++) s = _mm_add_ps(s, _mm_mul_ps(_mm_set1_ps(g[t]), _mm_add_ps(_mm_loadu_ps(q - t), _mm_loadu_ps(q + t))));
		_mm_storeu_ps(o + c, s);
	}
	for (; c < n; c++)
	{
		const float* q = tp + c + r;
		float s = g[0] * q[0];
		for (int t = 1; t <= r; t++) s = s + g[t] * (q[-t] + q[t]);
		o[c] = s;
	}
}
static void NrApply(float* x, const float* ps, int n, float na)
{
	if (AciSimdAvx2On()) { AciAvx2::NrApply(x, ps, n, na); return; }
	const __m128 NA = _mm_set1_ps(na), one = _mm_set1_ps(1.0f), fl = _mm_set1_ps(0.001f);
	int i = 0;
	for (; i + 4 <= n; i += 4)
	{
		const __m128 g = _mm_max_ps(_mm_sub_ps(one, _mm_div_ps(NA, _mm_loadu_ps(ps + i))), fl);
		_mm_storeu_ps(x + i, _mm_add_ps(_mm_loadu_ps(x + i), NrDb10_4(g)));
	}
	for (; i < n; i++)
	{
		float g = 1.0f - na / ps[i];
		g = g > 0.001f ? g : 0.001f;
		x[i] = x[i] + NrDb10S(g);
	}
}
// Gauss of FWHM fwhmMm on a grid of step stepMm (as scipy gaussian_filter1d, truncate 4): half kernel g[0..r] (g[0] - centre)
static void NrHalfKernel(double fwhmMm, double stepMm, std::vector<float>& h)
{
	const double sigma = (stepMm > 0) ? fwhmMm / 2.354820045 / stepMm : 0;
	int r; std::vector<double> w;
	GaussKernel(sigma, r, w);
	h.resize((size_t)r + 1);
	for (int t = 0; t <= r; t++) h[t] = (float)w[(size_t)(r + t)];
}

void AciChain::NoiseReduce(float* x, int L, int R, double dzMm, double dxMm, double z0Mm, double pct)
{
	const long long t0n = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	m_lastNrMs = 0;
	if (!(pct > 0) || !m_noise.Valid() || L < 1 || R < 1) return;
	const float a = (float)(2.0 * (std::min)(pct, 100.0) / 100.0);
	if (dzMm != m_nrKdz) { NrHalfKernel(0.6, dzMm, m_nrKz); m_nrKdz = dzMm; }
	if (dxMm != m_nrKdx) { NrHalfKernel(0.8, dxMm, m_nrKx); m_nrKdx = dxMm; }
	if (m_nrRowsL != L || m_nrRz0 != z0Mm || m_nrRdz != dzMm)
	{
		m_nrN.resize(L);
		for (int l = 0; l < L; l++) m_nrN[l] = (float)std::pow(10.0, m_noise.At(z0Mm + l * dzMm) / 10.0);
		m_nrRowsL = L; m_nrRz0 = z0Mm; m_nrRdz = dzMm;
	}
	m_nrP.resize((size_t)L * R);
	float* P = m_nrP.data();
	const int rz = (int)m_nrKz.size() - 1, rx = (int)m_nrKx.size() - 1;
	const float* gz = m_nrKz.data(); const float* gx = m_nrKx.data();
	const int nt = m_threads;
	auto pwork = [&](int part)       // P = 10^(L / 10)
	{
		const int l0 = (int)((long long)L * part / nt), l1 = (int)((long long)L * (part + 1) / nt);
		if (l1 > l0) NrExp10(x + (size_t)l0 * R, P + (size_t)l0 * R, (l1 - l0) * R);
	};
	auto swork = [&](int part)       // per row: Gauss along depth (columns), Gauss across beams (edges repeated), attenuation
	{
		const int l0 = (int)((long long)L * part / nt), l1 = (int)((long long)L * (part + 1) / nt);
		std::vector<float> tp((size_t)R + 2 * rx), ps(R);
		float* tz = tp.data() + rx;
		for (int l = l0; l < l1; l++)
		{
			const float* pc = P + (size_t)l * R;
			const float g0 = gz[0];
			for (int c = 0; c < R; c++) tz[c] = g0 * pc[c];
			for (int t = 1; t <= rz; t++)
			{
				const int la = l - t < 0 ? 0 : l - t, lb = l + t >= L ? L - 1 : l + t;
				NrSym(tz, P + (size_t)la * R, P + (size_t)lb * R, gz[t], R);
			}
			for (int q = 1; q <= rx; q++) { tz[-q] = tz[0]; tz[R - 1 + q] = tz[R - 1]; }
			NrRowX(tp.data(), ps.data(), gx, rx, R);
			NrApply(x + (size_t)l * R, ps.data(), R, a * m_nrN[l]);
		}
	};
	if (nt <= 1) { pwork(0); swork(0); }
	else { m_pool->Parts(nt, pwork); m_pool->Parts(nt, swork); }
	const long long t1n = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	m_lastNrMs = (t1n - t0n) / 1000.0;
}

static long long EcNowUs()
{
	using namespace std::chrono;
	return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

bool AciChain::Render(const AciInput& in, const AciParams& p, std::vector<uint8_t>& out, int& nz, int& nx,
                       std::vector<uint8_t>* outT, std::wstring* why, AciFa* fa, long long tUs)
{
	const long long t0 = EcNowUs();
	if (((!in.I || !in.Q) && !in.Lsrc) || in.L < 2 || in.R < 2 || in.dzMm <= 0 || in.dxMm <= 0) { if (why) *why = L"ACI: no I/Q frame"; return false; }
	if (!HasProfiles()) { if (why) *why = L"ACI: P_cal / T profiles not loaded"; return false; }
	if (!(p.dr > 0)) { if (why) *why = L"ACI: DR <= 0"; return false; }
	{ std::wstring ce = p.c.Check(); if (!ce.empty()) { if (why) *why = L"ACI: invalid ini [aci] constants: " + ce; return false; } }
	{	// 24.12 (TASK_artus_studio_speed2.md, 2.2): axial_avg > 1 on I/Q - averaged L on S / f rows, then as a given L
		const int fA = (std::min)((std::max)(p.axialAvg, 1), 3);
		if (fA > 1 && !in.Lsrc && in.L / fA >= 2)
		{
			m_floor = (float)p.c.levelFloor;
			AxialL(in, fA, (p.lcc.on && p.lcc.iqBias) ? 0.5f : 0.0f, m_axL);
			AciInput a = in;
			a.I = a.Q = nullptr; a.Lsrc = m_axL.data();
			a.L = in.L / fA; a.dzMm = in.dzMm * fA; a.z0Mm = in.z0Mm + in.dzMm * (fA - 1) / 2.0;
			return Render(a, p, out, nz, nx, outT, why, fa, tUs);
		}
	}
	PrepGeom(in, p);
	PrepRows(in);
	m_floor = (float)p.c.levelFloor;
	const int L = in.L, R = in.R;
	nz = m_nz; nx = m_nx;
	// 4) TGC + gain по выходным строкам
	if (!m_pValid || p != m_pPrev)
	{
		std::vector<double> z(m_nz), t;
		for (int k = 0; k < m_nz; k++) z[k] = k * m_outDz;
		const double depth = m_nz * m_outDz;              // как aci_chain.gray: z[-1] + dz
		TgcCurve(z, p.tgc, p.c.tgcCount, depth, p.tgcMode, t, p.c.tgcSigmaFrac, p.c.tgcBumpSigmaFrac);
		m_rowAdd.resize(m_nz);
		for (int k = 0; k < m_nz; k++) m_rowAdd[k] = (float)((p.gain - p.c.gainRef) + t[k]);
		m_pPrev = p; m_pValid = true;
	}
	m_x.resize((size_t)L * R);
	m_y.resize((size_t)m_nz * R);

	out.resize((size_t)m_nz * m_nx);
	if (outT) outT->resize((size_t)m_nz * m_nx);
	const bool faL = fa && fa->Active() && fa->BeforeLcc();     // 15.12c: L -> FA -> LCC (native I+Q grid, dB)
	const bool fromL = in.Lsrc != nullptr;                      // 15.12c: L given (Freeze: averaged L)
	const bool useFa = fa && fa->Active() && !faL;              // 15.12b after_gray: gray stays float [nx][nz] -> FA -> 8 bits
	if (useFa) m_gT.resize((size_t)m_nz * m_nx);
	const float sc = (float)(256.0 / p.dr);
	// 3b) проход по лучам + 5) серый (+ транспонирование для вывода) — для выходных строк k0..k1
	auto xgray = [&](int k0, int k1)
	{
		for (int k = k0; k < k1; k++)
		{
			const float* yr = &m_y[(size_t)k * R];
			uint8_t* orow = &out[(size_t)k * m_nx];
			const float base = (float)p.c.pivotGray + sc * m_rowAdd[k];
			if (useFa)
			{
				float* gt = m_gT.data() + k;
				for (int j = 0; j < m_nx; j++)
				{
					const int* id = &m_xIdx[(size_t)j * m_xTaps];
					const float* w = &m_xW[(size_t)j * m_xTaps];
					float s = 0;
					for (int t = 0; t < m_xTaps; t++) s += w[t] * yr[id[t]];
					float g = base + sc * s;
					gt[(size_t)j * m_nz] = g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g);
				}
				continue;
			}
			if (AciSimdAvx2On()) AciAvx2::GrayRow(yr, m_xIdx.data(), m_xW.data(), m_xTaps, m_nx, base, sc, orow);     // 24.12d: the same per element
			else
			for (int j = 0; j < m_nx; j++)
			{
				const int* id = &m_xIdx[(size_t)j * m_xTaps];
				const float* w = &m_xW[(size_t)j * m_xTaps];
				float s = 0;
				for (int t = 0; t < m_xTaps; t++) s += w[t] * yr[id[t]];
				float g = base + sc * s;
				g = g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g);
				orow[j] = (uint8_t)_mm_cvtss_si32(_mm_set_ss(g));   // округление к ближайшему чётному (как np.round)
			}
			if (outT) { uint8_t* tp = outT->data() + k; for (int j = 0; j < m_nx; j++) tp[(size_t)j * m_nz] = orow[j]; }
		}
	};

	// по полосам строк в m_threads потоках: фаза 1 — 1)+2) по входным строкам; фаза 2 — 3a)+3b)+5) по выходным строкам
	const int nt = m_threads;
	// LCC (lcc.py): L without offset -> local mean (3 passes along depth, then 3 across beams) -> compression -> + (-P + T)
	const bool lcc = p.lcc.on;
	const float bias = (lcc && p.lcc.iqBias) ? 0.5f : 0.0f;
	int wz = 1, wx = 1;
	if (lcc)
	{
		wz = LccBoxWidth(p.lcc.windowMm, in.dzMm); wx = LccBoxWidth(p.lcc.windowMm, in.dxMm);
		m_t.resize((size_t)L * R);
		m_lccWz = wz; m_lccWx = wx;
	}
	else { m_lccWz = m_lccWx = 0; }
	// 25.12 (TASK_artus_studio_noise.md, item 1): Noise reduction after FA, before LCC; off (0 % or no N(z)) - the code before, bit for bit
	const bool nr = p.nrPct > 0 && m_noise.Valid();
	m_lastNrMs = 0;
	const bool rawL = lcc || faL || fromL || nr;     // phase 1 gives L without (-P + T)
	auto work = [&](int part)
	{
		const int l0 = (int)((long long)L * part / nt), l1 = (int)((long long)L * (part + 1) / nt);
		if (fromL) memcpy(&m_x[(size_t)l0 * R], in.Lsrc + (size_t)l0 * R, sizeof(float) * (size_t)(l1 - l0) * R);
		else if (rawL) LevelRows(in, l0, l1, bias, false); else LevelRows(in, l0, l1);
	};
	auto offwork = [&](int part)     // no LCC, L given / averaged: + (-P + T) per row
	{
		const int l0 = (int)((long long)L * part / nt), l1 = (int)((long long)L * (part + 1) / nt);
		for (int l = l0; l < l1; l++) { float* xr = &m_x[(size_t)l * R]; const float off = m_rowOff[l]; for (int c = 0; c < R; c++) xr[c] += off; }
	};
	auto runAll = [&](auto& f)
	{
		if (nt <= 1) { f(0); return; }
		m_pool->Parts(nt, f);     // 22.12f: persistent threads (before: std::thread per part per phase), same parts
	};
	double faMsL = 0;
	auto lzwork = [&](int part)
	{
		const int c0 = (int)((long long)R * part / nt), c1 = (int)((long long)R * (part + 1) / nt);
		LccMeanZ(c0, c1, L, R, wz);
	};
	auto lxwork = [&](int part)
	{
		const int l0 = (int)((long long)L * part / nt), l1 = (int)((long long)L * (part + 1) / nt);
		LccRows(l0, l1, L, R, wx, p.lcc);
	};
	long long tl0 = 0, tl1 = 0, tlz = 0;
	auto zwork = [&](int part)
	{
		const int k0 = (int)((long long)m_nz * part / nt), k1 = (int)((long long)m_nz * (part + 1) / nt);
		ZPass(k0, k1, R);
		xgray(k0, k1);
	};
	auto faStep = [&]
	{
		if (faL)
		{
			if (m_keepL) m_keepL->assign(m_x.begin(), m_x.end());
			const long long tf = EcNowUs();
			fa->ProcessL(m_x.data(), L, R, in.dzMm, in.dxMm, tUs);
			faMsL = (EcNowUs() - tf) / 1000.0;
		}
		if (nr) NoiseReduce(m_x.data(), L, R, in.dzMm, in.dxMm, in.z0Mm, p.nrPct);
		if (!lcc && (faL || fromL || nr)) runAll(offwork);
	};
	if (nt <= 1) { work(0); faStep(); tl0 = EcNowUs(); if (lcc) { lzwork(0); tlz = EcNowUs(); lxwork(0); } tl1 = EcNowUs(); zwork(0); }
	else
	{	// 22.12f (TASK_artus_studio_speed.md): the same parts in persistent threads
		runAll(work);
		faStep();
		tl0 = EcNowUs();
		if (lcc)
		{
			runAll(lzwork);
			tlz = EcNowUs();
			runAll(lxwork);
		}
		tl1 = EcNowUs();
		runAll(zwork);
	}
	m_lastFaMs = faMsL;
	if (useFa)
	{
		const long long tf = EcNowUs();
		uint8_t* ot;
		if (outT) ot = outT->data(); else { m_o8T.resize((size_t)m_nz * m_nx); ot = m_o8T.data(); }
		fa->Process(m_gT.data(), m_nx, m_nz, m_outDx, m_outDz, tUs, ot, p.dr);
		for (int k = 0; k < m_nz; k++) { uint8_t* orow = &out[(size_t)k * m_nx]; for (int j = 0; j < m_nx; j++) orow[j] = ot[(size_t)j * m_nz + k]; }
		m_lastFaMs = (EcNowUs() - tf) / 1000.0;
	}
	m_lastMs = (EcNowUs() - t0) / 1000.0;
	m_lastLccMs = lcc ? (tl1 - tl0) / 1000.0 : 0.0;
	m_lastLccZMs = lcc ? (tlz - tl0) / 1000.0 : 0.0;
	return true;
}

// ---------- калибровка ----------
static float MedianOf(std::vector<float>& a)       // как np.median: для чётного числа — среднее двух средних
{
	const size_t n = a.size();
	if (!n) return 0;
	std::nth_element(a.begin(), a.begin() + n / 2, a.end());
	const float hi = a[n / 2];
	if (n & 1) return hi;
	const float lo = *std::max_element(a.begin(), a.begin() + n / 2);
	return 0.5f * (lo + hi);
}

void AciChain::CalibFrameProfile(const AciInput& in, std::vector<float>& prof, double levelFloor)
{
	prof.assign(in.L, 0.0f);
	std::vector<float> row(in.R);
	for (int l = 0; l < in.L; l++)
	{
		for (int c = 0; c < in.R; c++)
		{
			const double a = in.I[c * in.beamStride + l * in.sampleStride], b = in.Q[c * in.beamStride + l * in.sampleStride];
			row[c] = (float)(20.0 * std::log10(std::sqrt(a * a + b * b) + levelFloor));
		}
		prof[l] = MedianOf(row);
	}
}

bool AciChain::CalibFinish(const std::vector<std::vector<float>>& frames, double dzMm, double z0Mm,
                            std::vector<double>& zq, std::vector<double>& pq)
{
	zq.clear(); pq.clear();
	if (frames.empty() || dzMm <= 0) return false;
	const size_t L = frames[0].size();
	for (auto& f : frames) if (f.size() != L) return false;
	if (L < 2) return false;
	std::vector<double> p(L);
	std::vector<float> col(frames.size());
	for (size_t l = 0; l < L; l++)
	{
		for (size_t i = 0; i < frames.size(); i++) col[i] = frames[i][l];
		p[l] = MedianOf(col);
	}
	// uniform_filter1d(size N, mode 'reflect', origin 0): окно [i − N/2, i + N − N/2 − 1]; reflect: d c b a | a b c d
	const int N = (std::max)(1, (int)std::lround(1.0 / dzMm));
	auto refl = [&](long long j) -> double
	{
		const long long n = (long long)L;
		while (j < 0 || j >= n) { if (j < 0) j = -j - 1; if (j >= n) j = 2 * n - j - 1; }
		return p[(size_t)j];
	};
	std::vector<double> ps(L);
	for (size_t i = 0; i < L; i++)
	{
		double s = 0;
		for (long long j = (long long)i - N / 2; j <= (long long)i + N - N / 2 - 1; j++) s += refl(j);
		ps[i] = s / N;
	}
	const double zEnd = (L - 1) * dzMm;
	for (int q = 0; q * 0.25 < zEnd; q++)
	{
		const double z = q * 0.25;
		double f = z / dzMm;
		size_t i = (size_t)std::floor(f);
		if (i >= L - 1) { zq.push_back(z + z0Mm); pq.push_back(ps[L - 1]); continue; }
		const double t = f - i;
		zq.push_back(z + z0Mm);
		pq.push_back(ps[i] + t * (ps[i + 1] - ps[i]));
	}
	return true;
}
