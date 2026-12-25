// AciCompound.cpp - see AciCompound.h (C:\rx\TASK_artus_studio_compound.md, 18.12.2026)
#include "AciCompound.h"
#include <cmath>
#include <algorithm>
#include <thread>
#include <chrono>
#include <cwchar>
#include <cstring>
#include <emmintrin.h>
#include "AciSimd.h"     // 24.12d (TASK_artus_studio_speed2.md): AVX2 kernels, chosen by the CPU (the SSE2 code below otherwise)

// 22.12d motion compensation constants (compound_mc.py): motion grid 0.16 mm, thresholds in motion, fade, surface ramp, hole, edge ramps
static const double kMcH = 0.16, kMcCHi = 0.75, kMcCLo = 0.30, kFade0 = 18.0, kFade1 = 28.0, kTop0 = 0.8, kTop1 = 2.5, kEpsHole = 0.35, kRampMc = 3.0, kEdgeGrow = 0.5;
// 24.12c (TASK_artus_studio_tracking_contact.md; compound_trk.py JUMP_MMS, LAT_DECAY, LAG_K, KX_MIN, KX_ABS, TPL_CONTACT; contact.py)
static const double kJumpMmS = 60.0, kKxMin = 0.08, kKxAbs = 0.010, kTplContact = 0.5;
static const int kLatDecay = 5, kLagK = 3;
static const int kConPts = 28; static const double kConR0 = 6.0, kConR1 = 20.0, kConPtMm = 0.5, kConAvgMm = 0.25;

// L = 20 lg(sqrt(p) + floor) for 4 values (SSE2, x64 baseline): log2 from the exponent + odd series in t = (m-1)/(m+1);
// error vs double <= 0.00002 dB (tools\compound_test). 3.4x faster than std::log10 + std::sqrt.
static inline __m128 Db20Sqrt4(__m128 p, __m128 fl)
{
	const __m128 x = _mm_add_ps(_mm_sqrt_ps(p), fl);
	const __m128i b = _mm_castps_si128(x);
	const __m128 e = _mm_cvtepi32_ps(_mm_sub_epi32(_mm_srli_epi32(b, 23), _mm_set1_epi32(127)));
	const __m128 m = _mm_castsi128_ps(_mm_or_si128(_mm_and_si128(b, _mm_set1_epi32(0x007FFFFF)), _mm_set1_epi32(0x3F800000)));
	const __m128 one = _mm_set1_ps(1.0f);
	const __m128 t = _mm_div_ps(_mm_sub_ps(m, one), _mm_add_ps(m, one)), t2 = _mm_mul_ps(t, t);
	__m128 pl = _mm_add_ps(_mm_set1_ps(0.4121985831111324f), _mm_mul_ps(t2, _mm_set1_ps(0.3205989f)));
	pl = _mm_add_ps(_mm_set1_ps(0.5770780163555854f), _mm_mul_ps(t2, pl));
	pl = _mm_add_ps(_mm_set1_ps(0.9617966939259756f), _mm_mul_ps(t2, pl));
	pl = _mm_add_ps(_mm_set1_ps(2.8853900817779268f), _mm_mul_ps(t2, pl));
	return _mm_mul_ps(_mm_add_ps(e, _mm_mul_ps(t, pl)), _mm_set1_ps(6.020599913279624f));
}

// 21.12 motion gate: 10 lg(x) for 4 values x > 0 (the same series as Db20Sqrt4)
static inline __m128 Db10_4(__m128 x)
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

// 22.12f (TASK_artus_studio_speed.md): loops of the row passes by hand in SSE (MSVC did not vectorize them, /Qvec-report:2 reasons
// 501 / 1200 / 1106). Every element gets the same operations in the same order as the scalar code it replaces (scalar tails are that
// code) -> the same float results bit for bit (tools\speed cmp).
namespace
{
	// w[j] = ((A[j] gi + Bq[j] fi) gj + (A[j+1] gi + Bq[j+1] fi) fj) lev, fj = frf + e[j], gj = 1 - fj; j = a..b
	inline void SseWarpFast(float* w, const float* A, const float* Bq, const float* e, int a, int b, float frf, float gi, float fi, float lev)
	{
		if (AciSimdAvx2On()) { AciAvx2::WarpFast(w, A, Bq, e, a, b, frf, gi, fi, lev); return; }     // 24.12d: same floats, 8 lanes
		int j = a;
		const __m128 vfr = _mm_set1_ps(frf), one = _mm_set1_ps(1.0f), vgi = _mm_set1_ps(gi), vfi = _mm_set1_ps(fi), vl = _mm_set1_ps(lev);
		for (; j + 3 <= b; j += 4)
		{
			const __m128 fj = _mm_add_ps(vfr, _mm_loadu_ps(e + j)), gj = _mm_sub_ps(one, fj);
			const __m128 t0 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(A + j), vgi), _mm_mul_ps(_mm_loadu_ps(Bq + j), vfi));
			const __m128 t1 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(A + j + 1), vgi), _mm_mul_ps(_mm_loadu_ps(Bq + j + 1), vfi));
			_mm_storeu_ps(w + j, _mm_mul_ps(_mm_add_ps(_mm_mul_ps(t0, gj), _mm_mul_ps(t1, fj)), vl));
		}
		for (; j <= b; j++)
		{
			const float fj = frf + e[j], gj = 1.0f - fj;
			w[j] = ((A[j] * gi + Bq[j] * fi) * gj + (A[j + 1] * gi + Bq[j + 1] * fi) * fj) * lev;
		}
	}
	// rule edge weight: cj = uf[j] + sf, d = min(cj, hi - cj) lat, d = min(ed, d), e = clip(d, wmin, 1); vv = 1; j = a..b
	inline void SseEdge(float* e, float* vv, const float* uf, int a, int b, float sf, float hif, float lat, float ed, float wmin)
	{
		if (AciSimdAvx2On()) { AciAvx2::Edge(e, vv, uf, a, b, sf, hif, lat, ed, wmin); return; }
		int j = a;
		const __m128 vs = _mm_set1_ps(sf), vh = _mm_set1_ps(hif), vl = _mm_set1_ps(lat), ve = _mm_set1_ps(ed), vw = _mm_set1_ps(wmin), one = _mm_set1_ps(1.0f);
		for (; j + 3 <= b; j += 4)
		{
			const __m128 cj = _mm_add_ps(_mm_loadu_ps(uf + j), vs);
			__m128 d = _mm_mul_ps(_mm_min_ps(cj, _mm_sub_ps(vh, cj)), vl);   // min_ps(a, b) = a < b ? a : b
			d = _mm_min_ps(ve, d);                                            // ed < d ? ed : d
			_mm_storeu_ps(e + j, _mm_min_ps(_mm_max_ps(vw, d), one));        // d > 1 ? 1 : (d < wmin ? wmin : d)
			_mm_storeu_ps(vv + j, one);
		}
		for (; j <= b; j++)
		{
			const float cj = uf[j] + sf;
			float d = (cj < hif - cj ? cj : hif - cj) * lat;
			if (ed < d) d = ed;
			e[j] = d > 1.0f ? 1.0f : (d < wmin ? wmin : d);
			vv[j] = 1.0f;
		}
	}
	// w[j] = (1 - m[j]) w[j] + m[j] p0[j]; j = a..b
	inline void SseCenter(float* w, const float* m, const float* p0, int a, int b)
	{
		if (AciSimdAvx2On()) { AciAvx2::Center(w, m, p0, a, b); return; }
		int j = a;
		const __m128 one = _mm_set1_ps(1.0f);
		for (; j + 3 <= b; j += 4)
		{
			const __m128 mv = _mm_loadu_ps(m + j);
			_mm_storeu_ps(w + j, _mm_add_ps(_mm_mul_ps(_mm_sub_ps(one, mv), _mm_loadu_ps(w + j)), _mm_mul_ps(mv, _mm_loadu_ps(p0 + j))));
		}
		for (; j <= b; j++) w[j] = (1.0f - m[j]) * w[j] + m[j] * p0[j];
	}
	// ur[j] = pivot + uk max(lv[j] + ox, xmin); j = a..b
	inline void SseU(float* ur, const float* lv, int a, int b, float pivot, float uk, float ox, float xmin)
	{
		if (AciSimdAvx2On()) { AciAvx2::U(ur, lv, a, b, pivot, uk, ox, xmin); return; }
		int j = a;
		const __m128 vp = _mm_set1_ps(pivot), vu = _mm_set1_ps(uk), vo = _mm_set1_ps(ox), vx = _mm_set1_ps(xmin);
		for (; j + 3 <= b; j += 4) _mm_storeu_ps(ur + j, _mm_add_ps(vp, _mm_mul_ps(vu, _mm_max_ps(_mm_add_ps(_mm_loadu_ps(lv + j), vo), vx))));
		for (; j <= b; j++) { const float x = lv[j] + ox; ur[j] = pivot + uk * (x > xmin ? x : xmin); }
	}
	// num[j] += e[j] a[j]; den[j] += e[j]; j = a..b
	inline void SseBase(float* num, float* den, const float* e, const float* ak, int a, int b)
	{
		if (AciSimdAvx2On()) { AciAvx2::Base(num, den, e, ak, a, b); return; }
		int j = a;
		for (; j + 3 <= b; j += 4)
		{
			const __m128 ev = _mm_loadu_ps(e + j);
			_mm_storeu_ps(num + j, _mm_add_ps(_mm_loadu_ps(num + j), _mm_mul_ps(ev, _mm_loadu_ps(ak + j))));
			_mm_storeu_ps(den + j, _mm_add_ps(_mm_loadu_ps(den + j), ev));
		}
		for (; j <= b; j++) { num[j] += e[j] * ak[j]; den[j] += e[j]; }
	}
	// s[j] += w a[j]; j = 0..n-1
	inline void SseAxpy(float* s, const float* a, float w, int n)
	{
		if (AciSimdAvx2On()) { AciAvx2::Axpy(s, a, w, n); return; }
		int j = 0;
		const __m128 vw = _mm_set1_ps(w);
		for (; j + 4 <= n; j += 4) _mm_storeu_ps(s + j, _mm_add_ps(_mm_loadu_ps(s + j), _mm_mul_ps(vw, _mm_loadu_ps(a + j))));
		for (; j < n; j++) s[j] += w * a[j];
	}
	// o[j] = a[j] / b[j]; j = 0..n-1
	inline void SseDiv(float* o, const float* a, const float* b, int n)
	{
		if (AciSimdAvx2On()) { AciAvx2::Div(o, a, b, n); return; }
		int j = 0;
		for (; j + 4 <= n; j += 4) _mm_storeu_ps(o + j, _mm_div_ps(_mm_loadu_ps(a + j), _mm_loadu_ps(b + j)));
		for (; j < n; j++) o[j] = a[j] / b[j];
	}
	// n[j]++ (bytes); j = a..b
	inline void SseInc8(uint8_t* n, int a, int b)
	{
		if (AciSimdAvx2On()) { AciAvx2::Inc8(n, a, b); return; }
		int j = a;
		const __m128i one = _mm_set1_epi8(1);
		for (; j + 15 <= b; j += 16) _mm_storeu_si128((__m128i*)(n + j), _mm_add_epi8(_mm_loadu_si128((const __m128i*)(n + j)), one));
		for (; j <= b; j++) n[j]++;
	}
}

const wchar_t* AciCompGeomName(int g) { return g == ACI_COMP_NAIVE ? L"naive" : L"corrected"; }
const wchar_t* AciCompGeomTitle(int g) { return g == ACI_COMP_NAIVE ? L"Naive" : L"Corrected"; }
int AciCompGeomFromName(const wchar_t* s)
{
	if (!s) return -1;
	if (_wcsicmp(s, L"corrected") == 0) return ACI_COMP_CORRECTED;
	if (_wcsicmp(s, L"naive") == 0) return ACI_COMP_NAIVE;
	return -1;
}

// 22.12b compound rules
const wchar_t* AciCompRuleName(int r) { return r == ACI_RULE_SDK_PYRAMID ? L"sdk_pyramid" : r == ACI_RULE_PYRAMID_DB ? L"pyramid_db" : L"mean"; }
const wchar_t* AciCompRuleTitle(int r) { return r == ACI_RULE_SDK_PYRAMID ? L"SDK pyramid" : r == ACI_RULE_PYRAMID_DB ? L"Pyramid dB" : L"Mean"; }
int AciCompRuleFromName(const wchar_t* s)
{
	if (!s) return -1;
	for (int r = 0; r < ACI_RULE_COUNT; r++) if (_wcsicmp(s, AciCompRuleName(r)) == 0) return r;
	return -1;
}
const wchar_t* AciCompTargetName(int t) { return t == ACI_GT_CENTER ? L"center" : L"newest"; }
const wchar_t* AciCompTargetTitle(int t) { return t == ACI_GT_CENTER ? L"Center" : L"Newest"; }
int AciCompTargetFromName(const wchar_t* s)
{
	if (!s) return -1;
	for (int t = 0; t < ACI_GT_COUNT; t++) if (_wcsicmp(s, AciCompTargetName(t)) == 0) return t;
	return -1;
}

bool AciCompParams::operator==(const AciCompParams& o) const
{
	// show_motion is display only: not compared (changing it does not reset the buffer)
	return enabled == o.enabled && geom == o.geom && offsets == o.offsets && offsetsFreqHz == o.offsetsFreqHz && a0 == o.a0 && a1 == o.a1 && cycleTimeoutS == o.cycleTimeoutS
		&& gate == o.gate && gateBlockMm == o.gateBlockMm && gateCHi == o.gateCHi && gateCLo == o.gateCLo && gateReleaseCycles == o.gateReleaseCycles && gateSnrDb == o.gateSnrDb
		&& gateFill == o.gateFill && gateFillMm == o.gateFillMm && gateEdgeMm == o.gateEdgeMm
		&& rule == o.rule && gateTarget == o.gateTarget && gateMax == o.gateMax     // 22.12b
		&& motionComp == o.motionComp && mcSearchMm == o.mcSearchMm && mcMinCorrTrack == o.mcMinCorrTrack && mcMinCorrFull == o.mcMinCorrFull && mcRefine == o.mcRefine   // 22.12d
		&& gateSens == o.gateSens && pyrSpeckle == o.pyrSpeckle && pyrEdge == o.pyrEdge && pyrSelect == o.pyrSelect && pyrDetail == o.pyrDetail
		&& mcAxialAvg == o.mcAxialAvg && axialAvg == o.axialAvg     // 24.12, 24.12 speed2
		&& contactOnDb == o.contactOnDb && contactOffDb == o.contactOffDb && contactMinLines == o.contactMinLines && mcEnterCount == o.mcEnterCount;   // 24.12c
}

// 24.12 (TASK_artus_studio_tracking_latency.md, 4.2): samples of the native beam averaged into one compound row (power, mean of f samples)
int AciCompound::AxialFactor(const AciCompParams& p)
{
	// 24.12 (TASK_artus_studio_speed2.md, 2.2): [aci] axial_avg for every preset; Tracking - the larger of it and mc_axial_avg
	const int a = (std::min)((std::max)(p.axialAvg, 1), 3);
	const int m = p.motionComp && p.mcAxialAvg > 1 ? (std::min)(p.mcAxialAvg, 8) : 1;
	return (std::max)(a, m);
}

std::wstring AciCompParams::OffsetsText() const
{
	std::wstring s;
	for (size_t i = 0; i < offsets.size(); i++) { wchar_t b[64]; swprintf_s(b, L"%s%g:%g", i ? L"," : L"", offsets[i].first, offsets[i].second); s += b; }
	return s;
}

bool AciCompParams::ParseOffsets(const std::wstring& s, std::vector<std::pair<double, double>>& out, std::wstring* err)
{
	out.clear();
	size_t a = 0;
	while (a < s.size())
	{
		size_t e = s.find(L',', a); if (e == std::wstring::npos) e = s.size();
		std::wstring it = s.substr(a, e - a);
		while (!it.empty() && iswspace(it.front())) it.erase(it.begin());
		while (!it.empty() && iswspace(it.back())) it.pop_back();
		a = e + 1;
		if (it.empty()) continue;
		const size_t c = it.find(L':');
		wchar_t* p1 = nullptr; wchar_t* p2 = nullptr;
		const double ang = c == std::wstring::npos ? 0 : wcstod(it.c_str(), &p1);
		const double d = c == std::wstring::npos ? 0 : wcstod(it.c_str() + c + 1, &p2);
		if (c == std::wstring::npos || p1 != it.c_str() + c || !p2 || *p2 != 0 || !(fabs(ang) > 0.05 && fabs(ang) <= 45) || !(fabs(d) <= 5))
		{
			if (err) *err = L"bad item \"" + it + L"\" (expected angle_deg:d_mm, angle 0.1..45 deg, |d| <= 5 mm)";
			out.clear();
			return false;
		}
		out.push_back({ ang, d });
	}
	return true;
}

// rows split over m_threads: part 0 in the calling thread, parts 1.. in worker threads that wait between calls
// (creating threads for every subframe cost ~0.3 ms per output)
void AciCompound::Par(int n, const std::function<void(int, int)>& f)
{
	const int nt = (std::max)(1, (std::min)(m_threads, n));
	if (nt <= 1) { f(0, n); return; }
	{
		std::unique_lock<std::mutex> lk(m_pm);
		while ((int)m_pool.size() < nt - 1)
		{
			const int id = (int)m_pool.size() + 1;
			m_pool.emplace_back([this, id]
			{
				long long seen = 0;
				for (;;)
				{
					const std::function<void(int, int)>* job; int jn, parts;
					{
						std::unique_lock<std::mutex> l(m_pm);
						m_pcv.wait(l, [&] { return m_poolStop || m_jobGen != seen; });
						if (m_poolStop) return;
						seen = m_jobGen; job = m_job; jn = m_jobN; parts = m_jobParts;
					}
					if (id < parts) (*job)((int)((long long)jn * id / parts), (int)((long long)jn * (id + 1) / parts));
					{
						std::lock_guard<std::mutex> l(m_pm);
						if (--m_jobLeft == 0) m_pdone.notify_one();
					}
				}
			});
		}
		m_job = &f; m_jobN = n; m_jobParts = nt; m_jobLeft = (int)m_pool.size(); m_jobGen++;
	}
	m_pcv.notify_all();
	f(0, (int)((long long)n / nt));
	std::unique_lock<std::mutex> lk(m_pm);
	m_pdone.wait(lk, [&] { return m_jobLeft == 0; });
	m_job = nullptr;
}

void AciCompound::StopPool()
{
	{ std::lock_guard<std::mutex> l(m_pm); m_poolStop = true; }
	m_pcv.notify_all();
	for (auto& t : m_pool) if (t.joinable()) t.join();
	m_pool.clear();
}

AciCompound::~AciCompound() { StopPool(); }

double g_aciCompTestDelayMs = 0;     // 22.12e: tests only (tools\compound_load): extra time of every compound output, ms

const char* AciCompound::StageName(int k)
{
	static const char* n[ST_COUNT] = { "P = I^2 + Q^2", "motion detector: L = 10 lg(P + 1)", "motion detector: blocks + map", "MC: motion grid images",
		"MC: shift search", "MC: previous L moved" };
	return k >= 0 && k < ST_COUNT ? n[k] : "?";
}
static double MsSince(const std::chrono::steady_clock::time_point& t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }

void AciCompound::Configure(const AciCompParams& p, double freqHz, float levelFloor, float bias)
{
	m_p.showMotion = p.showMotion;
	{	// 22.12b: rule / gate_target / gate_max act on the next output, no reset (the SDK motion detector starts anew on a rule change)
		// 22.12d: the same for the Compound tab settings (motion compensation, sensitivity, release, pyramid strengths, detail)
		auto live = [](AciCompParams& d, const AciCompParams& s)
		{
			d.rule = s.rule; d.gateTarget = s.gateTarget; d.gateMax = s.gateMax;
			d.motionComp = s.motionComp; d.mcSearchMm = s.mcSearchMm; d.mcMinCorrTrack = s.mcMinCorrTrack; d.mcMinCorrFull = s.mcMinCorrFull; d.mcRefine = s.mcRefine;
			d.gateSens = s.gateSens; d.gateReleaseCycles = s.gateReleaseCycles;
			d.pyrSpeckle = s.pyrSpeckle; d.pyrEdge = s.pyrEdge; d.pyrSelect = s.pyrSelect; d.pyrDetail = s.pyrDetail;
			d.contactOnDb = s.contactOnDb; d.contactOffDb = s.contactOffDb; d.contactMinLines = s.contactMinLines; d.mcEnterCount = s.mcEnterCount;   // 24.12c
		};
		AciCompParams q = p; live(q, m_p);
		if (q == m_p && freqHz == m_freqHz && levelFloor == m_floor && bias == m_bias)
		{
			if (p.rule != m_p.rule) m_sgG.clear();
			if (p.motionComp != m_p.motionComp) McModeChanged();     // 23.12: the gates of the two modes do not share state
			live(m_p, p);
			return;
		}
	}
	const bool first = m_slots.empty() && !m_setKnown;
	m_p = p; m_freqHz = freqHz; m_floor = levelFloor; m_bias = bias;
	m_mapOk = false;
	if (!first) Reset(L"compound parameters, frequency, level floor or iq_bias_fix changed");
}

void AciCompound::Reset(const wchar_t* why)
{
	m_slots.clear(); m_set.clear(); m_setKnown = false; m_geoSet = false;
	m_gM.clear(); m_gC.clear(); m_ggOk = false; m_gateUse = false; m_gNoise = 0; m_gFillMed = 0;    // 21.12 motion gate
	m_sgG.clear();      // 22.12b SDK motion detector
	m_est.ok = false; m_estLast.ok = false;     // 22.12d motion compensation
	m_estGood.ok = false; m_trkNb = kTrkNb; m_estThis = false;     // 23.12
	m_mcLastOk = false;                        // 24.12
	m_conState.clear(); TrkReset();            // 24.12c
	m_intakeOk = false;                       // 22.12e: Output only after the next Intake
	m_resets++;
	m_lastReset = why ? why : L"";
}

// =================================================================================================
// 21.12 motion gate (TASK_artus_studio_compound_motion_gate.md) = C:\rx\aci_chain\compound_motion.py
// =================================================================================================
void AciCompound::SetNoise(const std::vector<double>& z, const std::vector<double>& v)
{
	if (z == m_nz && v == m_nv) return;
	m_nz = z; m_nv = v;
	if (m_nz.size() != m_nv.size()) { m_nz.clear(); m_nv.clear(); }
	std::fill(m_gM.begin(), m_gM.end(), 0.0);
}

double AciCompound::NoiseAt(double r) const
{	// np.interp: linear, the end values outside
	const size_t n = m_nz.size();
	if (r <= m_nz[0]) return m_nv[0];
	if (r >= m_nz[n - 1]) return m_nv[n - 1];
	const size_t k = (size_t)(std::upper_bound(m_nz.begin(), m_nz.end(), r) - m_nz.begin()) - 1;
	const double dz = m_nz[k + 1] - m_nz[k];
	return dz > 0 ? m_nv[k] + (m_nv[k + 1] - m_nv[k]) * (r - m_nz[k]) / dz : m_nv[k];
}

// np.interp(f, c, 0..n-1): fractional index on the block centres, clamped to [0, n-1]
double AciCompound::FracIdx(const std::vector<double>& c, double f)
{
	const size_t n = c.size();
	if (n < 2 || f <= c[0]) return 0.0;
	if (f >= c[n - 1]) return (double)(n - 1);
	const size_t k = (size_t)(std::upper_bound(c.begin(), c.end(), f) - c.begin()) - 1;
	return k + (f - c[k]) / (c[k + 1] - c[k]);
}

void AciCompound::GateGridFor(int S, int B, double dz, double step, GateGrid& g) const
{
	const double blk = m_p.gateBlockMm;
	if (g.nbz > 0 && g.S == S && g.B == B && g.dz == dz && g.step == step && g.blk == blk) return;
	g = GateGrid();
	g.S = S; g.B = B; g.dz = dz; g.step = step; g.blk = blk;
	g.nbz = (std::max)(1, (int)floor(S * dz / blk + 0.5));
	g.nbx = step != 0 ? (std::max)(1, (int)floor(B * fabs(step) / blk + 0.5)) : 1;
	g.ez.resize(g.nbz + 1); g.ex.resize(g.nbx + 1);
	for (int k = 0; k <= g.nbz; k++) g.ez[k] = (int)((long long)k * S / g.nbz);
	for (int k = 0; k <= g.nbx; k++) g.ex[k] = (int)((long long)k * B / g.nbx);
	g.cz.resize(g.nbz); g.cx.resize(g.nbx);
	for (int k = 0; k < g.nbz; k++) g.cz[k] = (g.ez[k] + g.ez[k + 1] - 1) / 2.0;
	for (int k = 0; k < g.nbx; k++) g.cx[k] = (g.ex[k] + g.ex[k + 1] - 1) / 2.0;
	g.bj.resize(B);
	for (int q = 0; q < g.nbx; q++) for (int j = g.ex[q]; j < g.ex[q + 1]; j++) g.bj[j] = q;
	g.sigZ = blk / (dz * S / g.nbz);
	g.sigX = step != 0 ? blk / (fabs(step) * B / g.nbx) : 0.0;
	g.pi0.resize(S); g.pa.resize(S); g.pj0.resize(B); g.pb.resize(B);
	for (int i = 0; i < S; i++)
	{
		const double f = FracIdx(g.cz, i);
		const int i0 = g.nbz > 1 ? (std::min)((int)floor(f), g.nbz - 2) : 0;
		g.pi0[i] = i0; g.pa[i] = g.nbz > 1 ? (float)(f - i0) : 0.0f;
	}
	for (int j = 0; j < B; j++)
	{
		const double f = FracIdx(g.cx, j);
		const int j0 = g.nbx > 1 ? (std::min)((int)floor(f), g.nbx - 2) : 0;
		g.pj0[j] = j0; g.pb[j] = g.nbx > 1 ? (float)(f - j0) : 0.0f;
	}
}

static void GaussKernel(double sig, std::vector<double>& w)
{
	if (sig <= 0) { w.assign(1, 1.0); return; }
	const int R = (int)ceil(3.0 * sig);
	w.resize(2 * R + 1);
	double s = 0;
	for (int k = -R; k <= R; k++) { w[k + R] = exp(-0.5 * (k / sig) * (k / sig)); s += w[k + R]; }
	for (double& x : w) x /= s;
}

// bilinear on a block map G [nz][nx] at fractional block indices (already clamped), compound_motion.py bilin
static double Bilin(const std::vector<double>& G, int nz, int nx, double fz, double fx)
{
	int i0 = 0, j0 = 0; double a = 0, b = 0;
	if (nz > 1) { i0 = (std::min)((int)floor(fz), nz - 2); a = fz - i0; }
	if (nx > 1) { j0 = (std::min)((int)floor(fx), nx - 2); b = fx - j0; }
	const int i1 = (std::min)(i0 + 1, nz - 1), j1 = (std::min)(j0 + 1, nx - 1);
	return G[(size_t)i0 * nx + j0] * (1 - a) * (1 - b) + G[(size_t)i1 * nx + j0] * a * (1 - b) + G[(size_t)i0 * nx + j1] * (1 - a) * b + G[(size_t)i1 * nx + j1] * a * b;
}

// one new subframe of angle sl.th (P and bx already of the new subframe, Lg - L of the previous subframe of this angle)
void AciCompound::GateUpdate(const Slot& sl, const std::vector<float>& Lnew, const Slot* ref)
{
	const int S = m_geo.S, B = m_geo.B;
	const double dz = m_geo.dz;
	const std::vector<double>& bx = sl.bx;
	const double step = (bx[B - 1] - bx[0]) / (B - 1);
	GateGridFor(S, B, dz, step, m_gg);
	const GateGrid& g = m_gg;
	const int nbz = g.nbz, nbx = g.nbx, nb = nbz * nbx;
	if ((int)m_gM.size() != nb) m_gM.assign(nb, 0.0);
	m_ggOk = true;
	const std::vector<float>& Lprev = m_gPrev ? *m_gPrev : sl.Lg;      // 22.12d: moved by the motion estimate (gate after the shift)
	if (Lprev.size() != Lnew.size() || sl.P.size() != Lnew.size()) return;     // no previous subframe of this angle
	// block sums of L_new, L_prev, their squares and product, P_new (double; threads by block rows)
	m_gS.assign((size_t)6 * nb, 0.0);
	double* SA = m_gS.data(); double* SB = SA + nb; double* SAA = SB + nb; double* SBB = SAA + nb; double* SAB = SBB + nb; double* SP = SAB + nb;
	Par(nbz, [&](int k0, int k1)
	{
		for (int k = k0; k < k1; k++)
			for (int i = g.ez[k]; i < g.ez[k + 1]; i++)
			{
				const float* a = &Lnew[(size_t)i * B]; const float* b = &Lprev[(size_t)i * B]; const float* p = &sl.P[(size_t)i * B];
				for (int q = 0; q < nbx; q++)
				{
					double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0, sp = 0;
					for (int j = g.ex[q]; j < g.ex[q + 1]; j++)
					{
						const double x = a[j], y = b[j];
						sa += x; sb += y; saa += x * x; sbb += y * y; sab += x * y; sp += p[j];
					}
					const size_t o = (size_t)k * nbx + q;
					SA[o] += sa; SB[o] += sb; SAA[o] += saa; SBB[o] += sbb; SAB[o] += sab; SP[o] += sp;
				}
			}
	});
	// correlation, noise, raw m
	std::vector<double> m(nb);
	std::vector<char> isNoise(nb, 0);
	m_gC.assign(nb, 1.0);
	m_gNoise = 0; m_gFillMed = 0;
	const bool noiseOn = NoiseOn();
	const double chi = m_gOv ? m_gChiOv : m_p.gateCHi + m_p.SensShift(), clo = m_gOv ? m_gCloOv : m_p.gateCLo + m_p.SensShift();     // 22.12d Sensitivity (0 at 50); after the shift
	for (int k = 0; k < nbz; k++)
	{
		const double Nk = noiseOn ? NoiseAt(m_geo.z0 + g.cz[k] * dz) : 0.0;
		for (int q = 0; q < nbx; q++)
		{
			const size_t o = (size_t)k * nbx + q;
			const double n = (double)(g.ez[k + 1] - g.ez[k]) * (g.ex[q + 1] - g.ex[q]);
			const double va = SAA[o] - SA[o] * SA[o] / n, vb = SBB[o] - SB[o] * SB[o] / n, cv = SAB[o] - SA[o] * SB[o] / n;
			const double den = va * vb;
			double c = den > 1e-12 ? cv / sqrt(den) : 1.0;
			if (noiseOn)
			{
				const double lev = 10.0 * log10((std::max)(SP[o] / n, 1e-30));
				if (lev < Nk + m_p.gateSnrDb) { c = 1.0; m_gNoise++; isNoise[o] = 1; }
			}
			m_gC[o] = c;
			m[o] = (std::min)(1.0, (std::max)(0.0, (chi - c) / (chi - clo)));
		}
	}
	// 22.12 gate_fill (compound_motion.py fill_noise): noise blocks are not stationary - m = sum(w m) / sum(w) over the reliable blocks
	// with d <= 2 gate_fill_mm, w = exp(-d^2 / (2 gate_fill_mm^2)), d - distance of the block centres, mm; none there -> median of reliable
	if (m_p.gateFill && noiseOn && m_gNoise > 0 && m_gNoise < nb) GateFill(m, isNoise, fabs(step));
	GateSmooth(m);
	// onto the block grid of the 0 deg subframe: centre (x, z) -> r = z / cos(th), x_beam = x - z tan(th) + d (naive: r = z, x - z sin(th))
	const std::vector<double>& rbx = ref ? ref->bx : bx;
	const double step0 = (rbx[B - 1] - rbx[0]) / (B - 1);
	const double th = sl.th;
	const bool corr = m_p.geom == ACI_COMP_CORRECTED;
	double d = 0;
	if (corr)
	{
		const bool freqOk = m_freqHz > 0 && fabs(m_freqHz - m_p.offsetsFreqHz) < 1000.0;
		bool found = false;
		const double dOff = OffsetFor(sl.key / 10.0, found);
		if (freqOk && found) d = dOff;
	}
	const double a = exp(-1.0 / ((std::max)(0.01, m_p.gateReleaseCycles) * (std::max)((size_t)1, m_set.size())));
	for (int k = 0; k < nbz; k++)
	{
		const double Z = m_geo.z0 + g.cz[k] * dz;      // 23.12: absolute depth (z0 = 0: as before)
		const double r = corr ? Z / cos(th) : Z;
		const double fz = FracIdx(g.cz, (r - m_geo.z0) / dz);
		for (int q = 0; q < nbx; q++)
		{
			const double X = rbx[0] + g.cx[q] * step0;
			const double xo = corr ? X - Z * tan(th) + d : X - Z * sin(th);
			const double fx = FracIdx(g.cx, step != 0 ? (xo - bx[0]) / step : 0.0);
			const double mm = Bilin(m, nbz, nbx, fz, fx);
			double& M = m_gM[(size_t)k * nbx + q];
			M = mm >= M ? mm : mm + (M - mm) * a;       // attack at once, release exp(-1 / (release_cycles * n_angles)) per subframe
		}
	}
}

// 22.12 gate_fill and the Gaussian of the motion gate (moved out of GateUpdate 23.12 without changes: GateUpdate and McGate)
void AciCompound::GateFill(std::vector<double>& m, const std::vector<char>& isNoise, double stepAbs)
{
	const GateGrid& g = m_gg;
	const int nbz = g.nbz, nbx = g.nbx, nb = nbz * nbx;
	const double dz = m_geo.dz;
	{
		std::vector<double> Zc(nbz), Xc(nbx), rel;
		for (int k = 0; k < nbz; k++) Zc[k] = g.cz[k] * dz;
		for (int q = 0; q < nbx; q++) Xc[q] = g.cx[q] * stepAbs;
		rel.reserve(nb - m_gNoise);
		for (int o = 0; o < nb; o++) if (!isNoise[o]) rel.push_back(m[o]);
		std::vector<double> srt(rel);
		const size_t nr = srt.size(), h = nr / 2;
		std::nth_element(srt.begin(), srt.begin() + h, srt.end());
		double med = srt[h];
		if (nr % 2 == 0) { const double lo = *std::max_element(srt.begin(), srt.begin() + h); med = (lo + med) / 2.0; }
		const double sig = m_p.gateFillMm, rad2 = (2.0 * sig) * (2.0 * sig), k2 = -0.5 / (sig * sig);
		std::vector<double> mf(m);
		const double rad = 2.0 * sig;
		for (int o = 0; o < nb; o++)
		{
			if (!isNoise[o]) continue;
			const int k = o / nbx, q = o % nbx;
			const double z = Zc[k], x = Xc[q];
			// window of block rows / columns within rad (centres increase), row-major: the same order as over all reliable blocks
			int k0 = k, k1 = k, q0 = q, q1 = q;
			while (k0 > 0 && z - Zc[k0 - 1] <= rad) k0--;
			while (k1 < nbz - 1 && Zc[k1 + 1] - z <= rad) k1++;
			while (q0 > 0 && x - Xc[q0 - 1] <= rad) q0--;
			while (q1 < nbx - 1 && Xc[q1 + 1] - x <= rad) q1++;
			double sw = 0, swm = 0;
			for (int kk = k0; kk <= k1; kk++)
			{
				const double dzm = z - Zc[kk];
				for (int qq = q0; qq <= q1; qq++)
				{
					const int oo = kk * nbx + qq;
					if (isNoise[oo]) continue;
					const double dxm = x - Xc[qq];
					const double d2 = dzm * dzm + dxm * dxm;
					if (d2 <= rad2) { const double w = exp(d2 * k2); sw += w; swm += w * m[oo]; }
				}
			}
			if (sw > 0) mf[o] = swm / sw;
			else { mf[o] = med; m_gFillMed++; }
		}
		m.swap(mf);
	}
}

void AciCompound::GateSmooth(std::vector<double>& m)
{
	const GateGrid& g = m_gg;
	const int nbz = g.nbz, nbx = g.nbx, nb = nbz * nbx;
	// Gaussian sigma = gate_block_mm (separable, z then x, edge = nearest block)
	{
		std::vector<double> w, t(nb);
		GaussKernel(g.sigZ, w);
		int R = ((int)w.size() - 1) / 2;
		for (int k = 0; k < nbz; k++)
			for (int q = 0; q < nbx; q++)
			{
				double s = 0;
				for (int d = -R; d <= R; d++) { const int kk = (std::min)(nbz - 1, (std::max)(0, k + d)); s += w[d + R] * m[(size_t)kk * nbx + q]; }
				t[(size_t)k * nbx + q] = s;
			}
		GaussKernel(g.sigX, w);
		R = ((int)w.size() - 1) / 2;
		for (int k = 0; k < nbz; k++)
			for (int q = 0; q < nbx; q++)
			{
				double s = 0;
				for (int d = -R; d <= R; d++) { const int qq = (std::min)(nbx - 1, (std::max)(0, q + d)); s += w[d + R] * t[(size_t)k * nbx + qq]; }
				m[(size_t)k * nbx + q] = s;
			}
	}
}

double AciCompound::GateMean() const
{
	if (m_gM.empty()) return 0.0;
	double s = 0; for (double v : m_gM) s += v;
	return s / m_gM.size();
}

void AciCompound::GetGateMap(AciGateMap& o) const
{
	o.S = m_gg.S; o.B = m_gg.B; o.nbz = m_gg.nbz; o.nbx = m_gg.nbx; o.ez = m_gg.ez; o.ex = m_gg.ex;
	o.M.resize(m_gM.size());
	for (size_t k = 0; k < m_gM.size(); k++) o.M[k] = (float)m_gM[k];
	if (!m_ggOk) o.nbz = o.nbx = 0;
}

double AciCompound::OffsetFor(double deg, bool& found) const
{
	for (const auto& o : m_p.offsets) if (fabs(o.first - deg) < 0.05) { found = true; return o.second; }
	found = false;
	return 0.0;
}

std::vector<double> AciCompound::AnglesDeg() const
{
	std::vector<double> a;
	for (int k : m_set) a.push_back(k / 10.0);
	return a;
}

static void BeamX(const AciCompSub& s, std::vector<double>& bx)
{
	bx.resize(s.B);
	for (int j = 0; j < s.B; j++) bx[j] = s.beamX ? s.beamX[j] : s.x0Mm + j * s.xStepMm;
}

void AciCompound::ToP(const AciCompSub& s, std::vector<float>& P, int f)
{
	const int B = s.B;
	const float bias = m_bias;
	if (AciSimdAvx2On() && s.sampleStride == 2 && s.Q == s.I + 1)
	{	// 24.12d (TASK_artus_studio_speed2.md): interleaved I / Q (the live buffer) - AVX2, 8 beams per gather, the same floats
		const int So = f > 1 ? s.S / f : s.S;
		P.resize((size_t)So * B);
		const float inv = 1.0f / (float)(f > 1 ? f : 1);
		Par(So, [&](int r0, int r1) { AciAvx2::ToPInterleaved(s.I, s.beamStride, B, r0, r1, f, bias, inv, P.data() + (size_t)r0 * B); });
		return;
	}
	if (f > 1)
	{	// 24.12 (TASK_artus_studio_tracking_latency.md, 4.2): row r = mean of P over the samples f r .. f r + f - 1
		const int So = s.S / f;
		P.resize((size_t)So * B);
		const float inv = 1.0f / (float)f;
		Par(So, [&](int r0, int r1)
		{
			for (int c = 0; c < B; c++)
			{
				const int16_t* pi = s.I + c * s.beamStride;
				const int16_t* pq = s.Q + c * s.beamStride;
				for (int r = r0; r < r1; r++)
				{
					float acc = 0.0f;
					for (int t = 0; t < f; t++)
					{
						const ptrdiff_t l = (ptrdiff_t)(r * f + t) * s.sampleStride;
						const float a = (float)pi[l] + bias, b = (float)pq[l] + bias;
						acc += a * a + b * b;
					}
					P[(size_t)r * B + c] = acc * inv;
				}
			}
		});
		return;
	}
	const int S = s.S;
	P.resize((size_t)S * B);
	Par(S, [&](int l0, int l1)
	{
		for (int lb = l0; lb < l1; lb += 32)
		{
			const int le = (std::min)(lb + 32, l1);
			for (int c = 0; c < B; c++)
			{
				const int16_t* pi = s.I + c * s.beamStride;
				const int16_t* pq = s.Q + c * s.beamStride;
				for (int l = lb; l < le; l++)
				{
					const float a = (float)pi[l * s.sampleStride] + bias, b = (float)pq[l * s.sampleStride] + bias;
					P[(size_t)l * B + c] = a * a + b * b;
				}
			}
		}
	});
}

// row maps of the steered subframes (compound.py warp): once per geometry / set of angles / parameters
void AciCompound::PrepMaps(const std::vector<const Slot*>& sl)
{
	std::vector<int> keys;
	for (const Slot* s : sl) keys.push_back(s->key);
	const Slot* ref = nullptr;
	for (const Slot* s : sl) if (s->key == 0) { ref = s; break; }
	if (m_mapOk && keys == m_mapKeys && m_mapGeo == m_geo && ref && ref->bx == m_mapBx) return;
	const int S = m_geo.S;
	const double dz = m_geo.dz;
	const bool corr = m_p.geom == ACI_COMP_CORRECTED;
	const bool freqOk = m_freqHz > 0 && fabs(m_freqHz - m_p.offsetsFreqHz) < 1000.0;
	m_levelOn = false; m_offOn = false; m_calNote.clear();
	m_maps.assign(sl.size(), {});
	m_mapStep.assign(sl.size(), 0.0);
	m_mapLat.assign(sl.size(), 0.0); m_rEOk = false; m_wpOk = false;    // 22.12b
	const double edge = m_p.gateEdgeMm;
	for (size_t k = 0; k < sl.size(); k++)
	{
		const double th = sl[k]->th, deg = sl[k]->key / 10.0;
		if (sl[k]->key == 0) continue;
		bool found = false;
		const double dOff = OffsetFor(deg, found);
		const bool cal = corr && freqOk && found;
		if (corr && !cal)
		{
			wchar_t b[160]; swprintf_s(b, L"%snot calibrated for %.3g MHz / %+g deg", m_calNote.empty() ? L"" : L"; ", m_freqHz / 1e6, deg);
			m_calNote += b;
		}
		if (cal) { m_offOn = true; m_levelOn = true; }
		const double d = cal ? dOff : 0.0;
		// compound.py: cj = (x_j - z tan(th) + d - xb[0]) / step, step = (xb[B-1] - xb[0]) / (B-1) of the steered subframe
		const std::vector<double>& xb = sl[k]->bx;
		const double step = (xb[m_geo.B - 1] - xb[0]) / (m_geo.B - 1);
		m_mapStep[k] = fabs(step);
		// 22.12b rule edge weights (compound_rules.py edge_weight): lateral distance across the slanted beam edge = beams * |step| * cl
		m_mapLat[k] = fabs(step) * (corr ? cos(th) : 1.0 / sqrt(1.0 + sin(th) * sin(th)));
		std::vector<RowMap>& mp = m_maps[k];
		mp.resize(S);
		for (int i = 0; i < S; i++)
		{
			// 23.12 (TASK_artus_studio_tracking_fast.md): Z - absolute depth z0 + i dz, sample index (r - z0) / dz (z0 = 0: as before)
			const double z0 = m_geo.z0, Z = z0 + i * dz;
			double ci, shiftMm;
			if (corr) { const double r = Z / cos(th); ci = (r - z0) / dz; shiftMm = -Z * tan(th) + d; }
			else { ci = (Z - z0) / dz; shiftMm = -Z * sin(th); }
			RowMap& m = mp[i];
			m.ok = ci >= 0 && ci <= S - 1;
			// 22.12 edge weight of the depth edge (compound_motion.py edge_weight): clip((S - 1 - ci) dz / gate_edge_mm, 0, 1)
			m.wr = edge > 0 ? (float)(std::min)(1.0, (std::max)(0.0, ((S - 1) - ci) * dz / edge)) : 1.0f;
			m.dd = (float)(((S - 1) - ci) * dz * (corr ? cos(th) : 1.0));   // 22.12b
			int i0 = (int)floor(ci); i0 = (std::max)(0, (std::min)(i0, S - 2));
			double fi = ci - i0; fi = (std::max)(0.0, (std::min)(fi, 1.0));
			m.i0 = i0; m.fi = (float)fi;
			m.shift = step != 0 ? (shiftMm + ref->bx[0] - xb[0]) / step : 0.0;
			m.levd = cal ? pow(10.0, (m_p.a0 + m_p.a1 * (m_geo.z0 + i * dz)) / 10.0) : 1.0;
			m.lev = (float)m.levd;
			m.ci = ci;     // 22.12b: exact warp of single pixels (sdk_pyramid gray at a rounding boundary)
		}
	}
	{	// u_j: beam j of the 0 deg subframe in beams of the steered ones (all steered subframes have the same beams: geometry check)
		const Slot* st = nullptr; for (const Slot* s : sl) if (s->key != 0) { st = s; break; }
		const std::vector<double>& xb = st ? st->bx : ref->bx;
		const double step = (xb[m_geo.B - 1] - xb[0]) / (m_geo.B - 1);
		m_u.resize(m_geo.B);
		for (int j = 0; j < m_geo.B; j++) m_u[j] = step != 0 ? (ref->bx[j] - ref->bx[0]) / step : j;
		m_uf.resize(m_geo.B); for (int j = 0; j < m_geo.B; j++) m_uf[j] = (float)m_u[j];     // 22.12f: (float)u[j] of the rule edge weights
		m_e.resize(m_geo.B); m_eMax = 0;
		for (int j = 0; j < m_geo.B; j++) { m_e[j] = (float)(m_u[j] - j); m_eMax = (std::max)(m_eMax, fabs(m_u[j] - j)); }
	}
	m_mapKeys = keys; m_mapGeo = m_geo; m_mapOk = true; m_mapBx = ref->bx;
}

bool AciCompound::Calc(const std::vector<const Slot*>& sl, std::vector<float>& L, std::vector<uint8_t>* nOut, std::wstring* why)
{
	const int S = m_geo.S, B = m_geo.B;
	if (S < 2 || B < 2 || m_geo.dz <= 0) { if (why) *why = L"compound: bad subframe geometry"; return false; }
	const Slot* ref = nullptr;
	for (const Slot* s : sl) if (s->key == 0) { ref = s; break; }
	if (!ref) { if (why) *why = L"compound: no 0 deg subframe"; return false; }
	for (const Slot* s : sl) if ((int)s->bx.size() != B || (int)s->P.size() != S * B) { if (why) *why = L"compound: subframe buffers of different size"; return false; }
	PrepMaps(sl);
	L.resize((size_t)S * B);
	if (nOut) nOut->resize((size_t)S * B);
	const float fl = m_floor;
	const double* u = m_u.data();
	// 21.12 motion gate: P_out = (1 - m) P_compound + m P_newest (P_newest - the newest subframe covering the pixel, warped as in the compound)
	const bool gate = m_gateUse && m_gg.S == S && m_gg.B == B && (int)m_gM.size() == m_gg.nbz * m_gg.nbx;
	const long long tRef = ref->t;
	// steered subframes newer than the 0 deg one, in the order of time: buffer b = rank (nwBuf[k] = b, -1 - not newer)
	std::vector<size_t> nwOrd; std::vector<int> nwBuf(sl.size(), -1);
	if (gate)
	{
		for (size_t k = 0; k < sl.size(); k++) if (sl[k]->key != 0 && sl[k]->t > tRef) nwOrd.push_back(k);
		std::stable_sort(nwOrd.begin(), nwOrd.end(), [&](size_t a, size_t b) { return sl[a]->t < sl[b]->t; });
		for (size_t b = 0; b < nwOrd.size(); b++) nwBuf[nwOrd[b]] = (int)b;
	}
	if (m_mOut) m_mOut->assign((size_t)S * B, 0.0f);
	Par(S, [&](int r0, int r1)
	{
		std::vector<float> acc(B), inv(4);
		std::vector<uint8_t> n(B);
		std::vector<float> nw, wv, mr, rowM; std::vector<int> wja, wjb;
		const double edge = m_p.gateEdgeMm;     // 22.12
		if (gate) { nw.resize(B); wv.resize((nwOrd.size() + 1) * (size_t)B); mr.resize(B); rowM.resize(m_gg.nbx); wja.resize(nwOrd.size() + 1); wjb.resize(nwOrd.size() + 1); }
		inv[1] = 1.0f; inv[2] = 0.5f; inv[3] = 1.0f / 3.0f;
		for (int i = r0; i < r1; i++)
		{
			const float* p0 = &ref->P[(size_t)i * B];
			for (int j = 0; j < B; j++) { acc[j] = p0[j]; n[j] = 1; }
			if (gate) for (size_t b = 0; b < wja.size(); b++) { wja[b] = -1; wjb[b] = -2; }
			for (size_t k = 0; k < sl.size(); k++)
			{
				if (sl[k]->key == 0) continue;
				const RowMap& m = m_maps[k][i];
				if (!m.ok) continue;
				const bool newer = gate && nwBuf[k] >= 0;
				const float* Pa = &sl[k]->P[(size_t)m.i0 * B];
				const float* Pb = Pa + B;
				const float fi = m.fi, gi = 1.0f - m.fi, lev = m.lev;
				const double s = m.shift, hi = B - 1;
				// compound.py: valid 0 <= cj <= B-1, bilinear, no extrapolation; u increases -> the valid j are one run
				int ja = 0, jb = B - 1;
				while (ja < B && u[ja] + s < 0) ja++;
				while (jb >= ja && u[jb] + s > hi) jb--;
				if (jb < ja) continue;
				for (int j = ja; j <= jb; j++) n[j]++;
				// fast path: u_j = j + e_j with |e_j| <= m_eMax (0.01 beam for the COMP1 beams) -> if the fraction of s stays away from
				// 0 and 1 by more than m_eMax, j0 = j + floor(s) for all j and fj = frac(s) + e_j: one contiguous loop (vectorized)
				const double kf = floor(s), fr = s - kf;
				const int kk = (int)kf;
				if (fr > m_eMax + 1e-9 && fr < 1.0 - m_eMax - 1e-9 && ja + kk >= 0 && jb + kk + 1 <= B - 1)
				{
					const float* A = Pa + kk; const float* Bq = Pb + kk; const float* e = m_e.data();
					float* ac = acc.data();
					const float frf = (float)fr;
					if (!newer)
					{
						for (int j = ja; j <= jb; j++)
						{
							const float fj = frf + e[j], gj = 1.0f - fj;
							ac[j] += ((A[j] * gi + Bq[j] * fi) * gj + (A[j + 1] * gi + Bq[j + 1] * fi) * fj) * lev;
						}
						continue;
					}
					float* w = &wv[(size_t)nwBuf[k] * B];
					for (int j = ja; j <= jb; j++)
					{
						const float fj = frf + e[j], gj = 1.0f - fj;
						w[j] = ((A[j] * gi + Bq[j] * fi) * gj + (A[j + 1] * gi + Bq[j + 1] * fi) * fj) * lev;
					}
					for (int j = ja; j <= jb; j++) ac[j] += w[j];
					wja[nwBuf[k]] = ja; wjb[nwBuf[k]] = jb;
					continue;
				}
				float* w = newer ? &wv[(size_t)nwBuf[k] * B] : nullptr;
				for (int j = ja; j <= jb; j++)
				{
					const double cj = u[j] + s;
					int j0 = (int)cj; if (j0 > B - 2) j0 = B - 2;
					const float fj = (float)(cj - j0), gj = 1.0f - fj;
					const float wj = (Pa[j0] * gi + Pb[j0] * fi) * gj + (Pa[j0 + 1] * gi + Pb[j0 + 1] * fi) * fj;
					acc[j] += wj * lev;
					if (w) w[j] = wj * lev;
				}
				if (w) { wja[nwBuf[k]] = ja; wjb[nwBuf[k]] = jb; }
			}
			float* Lr = &L[(size_t)i * B];
			for (int j = 0; j < B; j++) acc[j] = n[j] < 4 ? acc[j] * inv[n[j]] : acc[j] / n[j];
			if (gate)
			{
				// P_newest: the 0 deg subframe, then the newer steered ones in the order of time (the newest covering the pixel wins)
				memcpy(nw.data(), p0, (size_t)B * sizeof(float));
				for (size_t b = 0; b < nwOrd.size(); b++)
				{
					if (!(wja[b] >= 0 && wjb[b] >= wja[b])) continue;
					if (edge <= 0) { memcpy(&nw[wja[b]], &wv[b * B + wja[b]], (size_t)(wjb[b] - wja[b] + 1) * sizeof(float)); continue; }
					// 22.12 gate_edge_mm (compound_motion.py edge_weight): newest += w (W - newest), w = min(depth weight of the row,
					// clip(min(cj, B-1-cj) |step| / gate_edge_mm, 0, 1)) - smooth to the next newest subframe covering the pixel
					const size_t k = nwOrd[b];
					const RowMap& rm = m_maps[k][i];
					const double s = rm.shift, hi = B - 1, ks = m_mapStep[k] / edge;
					const float wr = rm.wr;
					const float* wk = &wv[b * B];
					auto blend = [&](int j)
					{
						const double cj = u[j] + s;
						float w = (float)((std::min)(1.0, (std::max)(0.0, (std::min)(cj, hi - cj) * ks)));
						if (w > wr) w = wr;
						nw[j] += w * (wk[j] - nw[j]);
					};
					if (wr < 1.0f) { for (int j = wja[b]; j <= wjb[b]; j++) blend(j); continue; }
					// u increases: the ramp is only at the two ends of the run, w = 1 between them (copy)
					int a = wja[b], e = wjb[b];
					while (a <= e && (u[a] + s) * ks < 1.0) blend(a++);
					while (e >= a && (hi - (u[e] + s)) * ks < 1.0) blend(e--);
					if (e >= a) memcpy(&nw[a], &wk[a], (size_t)(e - a + 1) * sizeof(float));
				}
				// pixel map m: bilinear on the 0 deg block centres (compound_motion.py pixel_map)
				const GateGrid& g = m_gg;
				const int i0 = g.pi0[i], i1 = (std::min)(i0 + 1, g.nbz - 1);
				const double a = g.pa[i];
				const double* M0 = &m_gM[(size_t)i0 * g.nbx]; const double* M1 = &m_gM[(size_t)i1 * g.nbx];
				bool any = false;
				for (int q = 0; q < g.nbx; q++) { rowM[q] = (float)(M0[q] * (1 - a) + M1[q] * a); if (rowM[q] != 0.0f) any = true; }
				if (any)
				{
					const int* pj0 = g.pj0.data(); const float* pb = g.pb.data(); const float* rm = rowM.data(); float* m = mr.data();
					const int last = g.nbx - 1;
					for (int j = 0; j < B; j++) { const int j0 = pj0[j], j1 = j0 < last ? j0 + 1 : last; m[j] = rm[j0] * (1.0f - pb[j]) + rm[j1] * pb[j]; }
					float* ac = acc.data(); const float* nwp = nw.data();
					for (int j = 0; j < B; j++) ac[j] = ac[j] * (1.0f - m[j]) + m[j] * nwp[j];
				}
				else std::fill(mr.begin(), mr.end(), 0.0f);
				if (m_mOut) memcpy(&(*m_mOut)[(size_t)i * B], mr.data(), (size_t)B * sizeof(float));
			}
			const __m128 vfl = _mm_set1_ps(fl);
			int j = 0;
			for (; j + 4 <= B; j += 4) _mm_storeu_ps(Lr + j, Db20Sqrt4(_mm_loadu_ps(&acc[j]), vfl));
			if (j < B)
			{
				float t4[4] = { 0, 0, 0, 0 }, o4[4];
				for (int q = 0; j + q < B; q++) t4[q] = acc[j + q];
				_mm_storeu_ps(o4, Db20Sqrt4(_mm_loadu_ps(t4), vfl));
				for (int q = 0; j + q < B; q++) Lr[j + q] = o4[q];
			}
			if (nOut) memcpy(&(*nOut)[(size_t)i * B], n.data(), B);
		}
	});
	return true;
}

// 22.12e (TASK_artus_studio_pc_hilbert.md, section 3): Add = Intake + Output, the same operations in the same order as before (bit for bit)
int AciCompound::Add(const AciCompSub& s, long long tUs, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why)
{
	if (Intake(s, tUs, why) < 0) return -1;
	return Output(L, n, why);
}

int AciCompound::Intake(const AciCompSub& s, long long tUs, std::wstring* why)
{
	m_intakeOk = false;
	if (!s.I || !s.Q || s.S < 2 || s.B < 2 || s.dzMm <= 0) { if (why) *why = L"compound: bad subframe"; return -1; }
	const auto t0 = std::chrono::steady_clock::now();
	m_tIntake0 = t0;
	Geo g; g.S = s.S; g.B = s.B; g.dz = s.dzMm; g.x0 = s.x0Mm; g.xs = s.xStepMm; g.z0 = s.z0Mm;
	const int fAx = AxialFactor(m_p);     // 24.12: compound grid S / f rows, dz f, centre of the first f samples
	if (fAx > 1) { g.S = s.S / fAx; g.dz = s.dzMm * fAx; g.z0 = s.z0Mm + s.dzMm * (fAx - 1) / 2.0; }
	if (g.S < 2) { if (why) *why = L"compound: too few samples for mc_axial_avg"; return -1; }
	if (m_geoSet && !(g == m_geo)) Reset(fAx > 1 || m_geo.S != s.S ? L"subframe geometry changed (beams, samples, depth step, beam positions or mc_axial_avg with motion compensation)"
	                                                          : L"subframe geometry changed (beams, samples, depth step or beam positions)");
	m_geo = g; m_geoSet = true;
	const int key = (int)std::lround(s.angleRad * 180.0 / 3.14159265358979323846 * 10.0);
	if (!m_slots.empty())
	{
		long long oldest = tUs;
		for (const Slot& x : m_slots) oldest = (std::min)(oldest, x.t);
		if ((double)(tUs - oldest) > m_p.cycleTimeoutS * 1e6)
		{
			wchar_t b[160]; swprintf_s(b, L"gap %.0f ms > cycle_timeout_s between the newest and the oldest subframe", (tUs - oldest) / 1000.0);
			Reset(b); m_geo = g; m_geoSet = true;
		}
	}
	if (m_setKnown && std::find(m_set.begin(), m_set.end(), key) == m_set.end())
	{
		wchar_t b[160]; swprintf_s(b, L"set of angles changed (new angle %+g deg)", key / 10.0);
		Reset(b); m_geo = g; m_geoSet = true;
	}
	Slot* sl = nullptr;
	for (Slot& x : m_slots) if (x.key == key) { sl = &x; break; }
	if (!m_setKnown && sl)
	{	// an angle came again: one cycle is complete -> the set of angles is the angles in the buffer
		m_set.clear();
		for (const Slot& x : m_slots) m_set.push_back(x.key);
		std::sort(m_set.begin(), m_set.end());
		m_setKnown = true;
	}
	const bool existed = sl != nullptr;
	if (!sl) { m_slots.push_back(Slot()); sl = &m_slots.back(); sl->key = key; }
	// 22.12d: the motion grid images of the previous subframe of this angle become "prev" (compound_mc.py: prev = old slot)
	if (m_p.motionComp && sl->mcOk) { sl->b2p.swap(sl->b2); sl->Lmp.swap(sl->Lm); sl->vmp.swap(sl->vm); sl->tp = sl->t; sl->mcPrev = true; }
	else sl->mcPrev = false;
	sl->mcOk = false;
	sl->th = s.angleRad; sl->t = tUs;
	BeamX(s, sl->bx);
	for (double& x : m_stg) x = -1.0;
	ToP(s, sl->P, fAx);
	// 24.12c (TASK_artus_studio_tracking_contact.md): contact of this subframe (every subframe, motion compensation only)
	if (m_p.motionComp) ContactUpdate(key, sl->P, sl->cl);
	else sl->cl = 0xFFFFu;
	m_msP = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	m_stg[ST_P] = m_msP;
	// 22.12d motion compensation (compound_mc.py run, hook_pre - before the gate update): motion grid images of every slot,
	// same-angle estimate of the new subframe
	m_mcUsed = false; m_msMc = 0;
	const bool hasZero = std::find_if(m_slots.begin(), m_slots.end(), [](const Slot& x) { return x.key == 0; }) != m_slots.end();
	(void)existed;
	m_msGate = 0;
	if (m_p.motionComp && m_setKnown && hasZero && m_slots.size() >= m_set.size())
	{	// 23.12 (TASK_artus_studio_tracking_fast.md, compound_trk.py run): motion images, estimate (tracking / full), fallback steps,
		// motion gate on the motion grid only while the compensation is not available (the ordinary detector is not computed)
		const auto tm = std::chrono::steady_clock::now();
		const Slot* z = nullptr;
		for (const Slot& x : m_slots) if (x.key == 0) z = &x;
		McGridPrep(m_geo.S, m_geo.B, m_geo.dz, (z->bx[m_geo.B - 1] - z->bx[0]) / (m_geo.B - 1), m_geo.z0);
		const auto tg = std::chrono::steady_clock::now();
		for (Slot& x : m_slots) if (!x.mcOk) McPrepSlot(x);
		m_stg[ST_MC_GRID] = MsSince(tg);
		const auto ts = std::chrono::steady_clock::now();
		McEst e; m_estThis = false;
		// 25.12 (TASK_artus_studio_noise.md, item 5): at a high subframe rate the shift is estimated on every m_mcEvery-th set of angles only
		// (cycle counted at the 0 deg subframe); the other sets keep the tracking state as it is (no estimate is not a loss). 1 - every set, as before
		if (key == 0) m_cycCnt++;
		const bool thinSkip = m_mcEvery > 1 && (m_cycCnt % m_mcEvery) != 0;
		if (thinSkip) m_mcThinned++;
		// 24.12c: no estimate while fewer than contact_min_lines of the lines of the newest subframe are in contact
		if (!thinSkip && ContactOk() && sl->mcPrev && tUs > sl->tp) { McEstimate(*sl, tUs, e); m_estThis = true; m_stg[ST_MC_SEARCH] = MsSince(ts); }
		if (!thinSkip) {
		const bool ok = m_estThis && e.ok;
		// 24.12c (compound_trk.py run): entry run of consecutive accepted estimates with the centre velocity changing <= 60 mm/s
		if (ok)
		{
			const double vx = e.px[0] / e.dt, vz = e.pz[0] / e.dt;
			if (m_trkRunV && m_trkRun > 0 && hypot(vx - m_trkRunVx, vz - m_trkRunVz) <= kJumpMmS) m_trkRun++;
			else m_trkRun = 1;
			m_trkRunV = true; m_trkRunVx = vx; m_trkRunVz = vz;
		}
		else { m_trkRun = 0; m_trkRunV = false; }
		if (ok && e.latObs) { m_latConfOk = true; for (int a = 0; a < 4; a++) m_latConf[a] = e.px[a] / e.dt; m_latN = 0; }
		else m_latN++;
		m_trkEngaged = ok && m_trkRun >= (std::max)(1, m_p.mcEnterCount);
		m_trkNb = m_trkEngaged ? (std::max)(0, m_trkNb - 1) : (std::min)((int)kTrkNb, m_trkNb + 1);
		if (ok) { m_estLast = e; if (m_trkEngaged) m_estGood = e; }
		else m_estLast.ok = false;
		if (m_estThis)
		{
			m_est = e;
			m_mcCorr = e.corr; m_mcDx = e.px[0]; m_mcDz = e.pz[0]; m_mcDt = e.dt;
			m_mcSpeed = e.dt > 0 ? hypot(e.px[0], e.pz[0]) / e.dt : 0.0;
			m_cycleMs = e.dt * 1000.0;
			for (int a = 0; a < 4; a++) { m_mcPar[a] = e.px[a]; m_mcPar[4 + a] = e.pz[a]; }
		}
		}     // !thinSkip
		// 24.12c (TASK_artus_studio_tracking_contact.md, 2.4): no motion gate in Tracking at all - the output without the compensation is Steady
		m_gM.clear(); m_ggOk = false;
		m_msGate = 0;
		m_msMc = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tm).count();
	}
	else if (!m_p.motionComp) { m_est.ok = false; m_estLast.ok = false; }
	const auto tp = std::chrono::steady_clock::now();
	// 21.12 motion gate: L = 10 lg(P + 1) of the new subframe; with the previous one of this angle -> block map (compound_motion.py update)
	// 23.12: not in the motion compensation mode (its own gate above)
	// 24.12 (TASK_artus_studio_tracking_latency.md, 2.2): gate_max = 0 (Motion 0 %) - the motion detector is not computed at all
	if (m_p.motionComp) { sl->Lg.clear(); if (!m_p.gate || m_p.gateMax <= 0) { m_gM.clear(); m_ggOk = false; } }
	else if (m_p.gate && m_p.gateMax > 0)
	{
		const int S = m_geo.S, B = m_geo.B;
		m_Lnew.resize((size_t)S * B);
		Par(S, [&](int l0, int l1)
		{
			const __m128 one = _mm_set1_ps(1.0f);
			const size_t a = (size_t)l0 * B, e = (size_t)l1 * B;
			size_t k = a;
			const float* P = sl->P.data(); float* Lo = m_Lnew.data();
			if (AciSimdAvx2On()) { AciAvx2::Db10P1(P + a, Lo + a, e - a); return; }     // 24.12d
			for (; k + 4 <= e; k += 4) _mm_storeu_ps(Lo + k, Db10_4(_mm_add_ps(_mm_loadu_ps(P + k), one)));
			if (k < e)
			{
				float t4[4] = { 0, 0, 0, 0 }, o4[4];
				for (size_t q = 0; k + q < e; q++) t4[q] = P[k + q];
				_mm_storeu_ps(o4, Db10_4(_mm_add_ps(_mm_loadu_ps(t4), one)));
				for (size_t q = 0; k + q < e; q++) Lo[k + q] = o4[q];
			}
		});
		m_stg[ST_GATE_L] = MsSince(tp);
		if (m_setKnown)
		{
			const Slot* ref = nullptr;
			for (const Slot& x : m_slots) if (x.key == 0) { ref = &x; break; }
			const auto tq = std::chrono::steady_clock::now();
			GateUpdate(*sl, m_Lnew, ref);
			m_stg[ST_GATE_MAP] = MsSince(tq);
			m_gPrev = nullptr; m_gOv = false;
		}
		sl->Lg.swap(m_Lnew);
		m_msGate = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tp).count();
	}
	else { sl->Lg.clear(); m_gM.clear(); m_ggOk = false; }
	m_gateUse = m_p.gate && m_p.gateMax > 0 && m_ggOk && m_gg.S == m_geo.S && m_gg.B == m_geo.B && (int)m_gM.size() == m_gg.nbz * m_gg.nbx;
	sl->ver = ++m_verCtr;     // 24.12 (4.6): the slot changed
	m_newestKey = key;
	m_intakeOk = true;
	m_intakes++;
	m_msIntake = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	return 0;
}

long long AciCompound::NewestUs() const
{
	long long b = 0;
	for (const Slot& x : m_slots) b = (std::max)(b, x.t);
	return b;
}

// 24.12 (TASK_artus_studio_tracking_latency.md, 4.6): state for Output from the Intake instance (see the header)
void AciCompound::CopyStateFrom(const AciCompound& o)
{
	if (this == &o) return;
	// parameters as Configure does it (live ones without a reset; others reset this instance - its slots are replaced below anyway)
	Configure(o.m_p, o.m_freqHz, o.m_floor, o.m_bias);
	if (o.m_resets != m_inResets)
	{	// the Intake instance was reset: the Output side state starts anew (as Reset on one instance)
		m_sgG.clear(); m_mcLastOk = false; m_inResets = o.m_resets;
	}
	if (o.m_offX != m_offX || o.m_offG != m_offG || o.m_dr != m_dr) { m_offX = o.m_offX; m_offG = o.m_offG; m_dr = o.m_dr; }
	if (o.m_nz != m_nz || o.m_nv != m_nv) { m_nz = o.m_nz; m_nv = o.m_nv; }
	// slots: same key and version - kept (moved), else copied
	std::vector<Slot> ns(o.m_slots.size());
	for (size_t i = 0; i < o.m_slots.size(); i++)
	{
		const Slot& s = o.m_slots[i];
		Slot* mine = nullptr;
		for (Slot& x : m_slots) if (x.key == s.key && x.ver == s.ver && x.ver > 0) { mine = &x; break; }
		if (mine) { ns[i] = std::move(*mine); mine->ver = -1; }
		else ns[i] = s;
	}
	m_slots.swap(ns);
	m_set = o.m_set; m_setKnown = o.m_setKnown;
	m_geo = o.m_geo; m_geoSet = o.m_geoSet;
	// motion gate (ordinary and motion grid)
	m_gg = o.m_gg;      // a few kB (vectors of S and B)
	m_ggOk = o.m_ggOk; m_gM = o.m_gM; m_gC = o.m_gC; m_gNoise = o.m_gNoise; m_gFillMed = o.m_gFillMed; m_gateUse = o.m_gateUse; m_msGate = o.m_msGate;
	// motion compensation: estimates, fallback step, grid
	m_estLast = o.m_estLast; m_est = o.m_est; m_estGood = o.m_estGood; m_trkNb = o.m_trkNb; m_estThis = o.m_estThis;
	// 24.12c contact and entry state
	m_conState = o.m_conState; m_conN = o.m_conN; m_conMed = o.m_conMed; m_conMeas = o.m_conMeas; m_conProf = o.m_conProf; m_conMask = o.m_conMask;
	m_trkRun = o.m_trkRun; m_trkRunV = o.m_trkRunV; m_trkRunVx = o.m_trkRunVx; m_trkRunVz = o.m_trkRunVz; m_trkEngaged = o.m_trkEngaged;
	m_latConfOk = o.m_latConfOk; for (int a = 0; a < 4; a++) m_latConf[a] = o.m_latConf[a]; m_latN = o.m_latN;
	m_mcCorr = o.m_mcCorr; m_mcSpeed = o.m_mcSpeed; m_mcDx = o.m_mcDx; m_mcDz = o.m_mcDz; m_mcDt = o.m_mcDt; m_cycleMs = o.m_cycleMs; m_msMc = o.m_msMc;
	for (int a = 0; a < 8; a++) m_mcPar[a] = o.m_mcPar[a];
	if (o.m_mgS != m_mgS || o.m_mgB != m_mgB || o.m_mgNz != m_mgNz || o.m_mgNx != m_mgNx || o.m_mgDz != m_mgDz || o.m_mgStep != m_mgStep || o.m_mgZ0 != m_mgZ0
		|| o.m_mgNoise != m_mgNoise || o.m_mg2Nz != m_mg2Nz || o.m_mg2Nx != m_mg2Nx)
	{
		m_mgS = o.m_mgS; m_mgB = o.m_mgB; m_mgNz = o.m_mgNz; m_mgNx = o.m_mgNx; m_mgDz = o.m_mgDz; m_mgStep = o.m_mgStep; m_mgZ0 = o.m_mgZ0;
		m_mzA = o.m_mzA; m_mzN = o.m_mzN; m_mzO = o.m_mzO; m_mxA = o.m_mxA; m_mxN = o.m_mxN; m_mxO = o.m_mxO; m_mzW = o.m_mzW; m_mxW = o.m_mxW; m_mzS = o.m_mzS; m_mxS = o.m_mxS;
		m_muI0 = o.m_muI0; m_muJ0 = o.m_muJ0; m_muTi = o.m_muTi; m_muTj = o.m_muTj; m_mgNoise = o.m_mgNoise;
		m_mg2Nz = o.m_mg2Nz; m_mg2Nx = o.m_mg2Nx; m_mu2I0 = o.m_mu2I0; m_mu2J0 = o.m_mu2J0; m_mu2Ti = o.m_mu2Ti; m_mu2Tj = o.m_mu2Tj;
		m_mgBz = o.m_mgBz; m_mgBx = o.m_mgBx;
	}
	// intake state and times
	m_intakeOk = o.m_intakeOk; m_newestKey = o.m_newestKey; m_intakes = o.m_intakes; m_msIntake = o.m_msIntake; m_tIntake0 = o.m_tIntake0; m_msP = o.m_msP;
	for (int k = 0; k < ST_COUNT; k++) m_stg[k] = o.m_stg[k];
	m_resets = o.m_resets; m_lastReset = o.m_lastReset; m_waiting = o.m_waiting; m_holdZero = o.m_holdZero;
}

int AciCompound::OutputReady(std::wstring* why)
{
	if (!m_intakeOk) { if (why) *why = L"compound: no subframe taken"; return -1; }
	bool found = false;
	for (const Slot& x : m_slots) if (x.key == m_newestKey) found = true;
	if (!found) { if (why) *why = L"compound: newest subframe not in the buffer"; return -1; }
	if (!m_setKnown) { m_waiting++; return 0; }
	if (std::find(m_set.begin(), m_set.end(), 0) == m_set.end()) return 2;
	if (m_slots.size() < m_set.size()) { m_waiting++; return 0; }
	return 1;
}

long long AciCompound::SpanUs() const
{
	if (m_slots.empty()) return 0;
	long long a = m_slots[0].t, b = m_slots[0].t;
	for (const Slot& x : m_slots) { a = (std::min)(a, x.t); b = (std::max)(b, x.t); }
	return b - a;
}

int AciCompound::Output(std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why)
{
	if (!m_intakeOk) { if (why) *why = L"compound: no subframe taken"; return -1; }
	const auto t0 = m_tIntake0;        // times of the output include the intake of the newest subframe (as Add before 22.12e)
	const auto t1 = std::chrono::steady_clock::now();
	const auto tOut0 = t1;
	struct OutMs { AciCompound* c; std::chrono::steady_clock::time_point a; ~OutMs() { c->m_msOutput = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); } } outMs_{ this, tOut0 };
	const int key = m_newestKey;
	Slot* sl = nullptr;
	for (Slot& x : m_slots) if (x.key == key) { sl = &x; break; }
	if (!sl) { if (why) *why = L"compound: newest subframe not in the buffer"; return -1; }
	const AciCompSub s{ nullptr, nullptr, 0, 0, m_geo.S, m_geo.B };     // sizes of the newest subframe (= m_geo)
	const bool mcMode = m_p.motionComp && m_mgNz > 0 && !m_slots.empty() && std::all_of(m_slots.begin(), m_slots.end(), [](const Slot& x) { return x.mcOk; });
	if (!m_setKnown) { m_waiting++; return 0; }
	if (std::find(m_set.begin(), m_set.end(), 0) == m_set.end()) return 2;
	if (m_slots.size() < m_set.size()) { m_waiting++; return 0; }
	if (g_aciCompTestDelayMs > 0) std::this_thread::sleep_for(std::chrono::microseconds((long long)(g_aciCompTestDelayMs * 1000)));   // tests only (tools\compound_load)
	std::vector<const Slot*> v;
	for (const Slot& x : m_slots) if (x.key == 0) v.push_back(&x);
	for (const Slot& x : m_slots) if (x.key != 0) v.push_back(&x);
	if (m_holdZero)
	{	// 22.12d Hold to compare: the 0 deg subframe alone
		const Slot* z = v[0];
		L.resize((size_t)s.S * s.B);
		if (n) n->assign((size_t)s.S * s.B, 1);
		const __m128 vfl = _mm_set1_ps(m_floor);
		const size_t N = L.size(); size_t k = 0;
		for (; k + 4 <= N; k += 4) _mm_storeu_ps(&L[k], Db20Sqrt4(_mm_loadu_ps(&z->P[k]), vfl));
		for (; k < N; k++) L[k] = (float)(20.0 * log10(sqrt((double)z->P[k]) + m_floor));
		m_outputs++;
		m_lastMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		return 1;
	}
	m_mcUsed = false;
	if (mcMode)
	{	// 23.12 (compound_trk.py run): m_trkNb = 0 - compensated, 3 - ordinary rule with the motion grid gate, 1 / 2 - blend
		// L = (1 - beta) L_mc + beta L_rule, beta = m_trkNb / 3 (the change to the ordinary rule after a loss over 3 subframes)
		std::sort(v.begin() + 1, v.end(), [](const Slot* a, const Slot* b) { return a->key < b->key; });     // compound_trk: [0] + sorted
		int jn = 0;
		for (size_t k = 0; k < v.size(); k++) if (v[k] == sl) jn = (int)k;
		// 24.12c (TASK_artus_studio_tracking_contact.md, 2.4): nb = 0 - compensated output only; nb = 3 - Steady (the rule without any
		// motion gate: m_gateUse is false in Tracking); 1 / 2 - entry or exit over 3 subframes: both computed,
		// L = (1 - nb / 3) L_mc + nb / 3 L_steady (double, as compound_trk.py)
		const int nb = m_trkNb;
		const auto tm = std::chrono::steady_clock::now();
		m_gateUse = false;
		if (nb == 0)
		{
			if (!CalcMc(v, jn, L, n, why)) return -1;
			m_mcUsed = true;
		}
		else if (nb >= kTrkNb || !m_estGood.ok)
		{
			if (!CalcRules(v, L, n, why)) return -1;
		}
		else
		{
			if (!CalcRules(v, m_mcLs, n, why)) return -1;
			const int ruleU = m_ruleUsed; const bool cenU = m_centerUsed; const std::wstring noteU = m_ruleNote; const double msR = m_msRule;
			if (!CalcMc(v, jn, L, n, why)) return -1;
			m_ruleUsed = ruleU; m_centerUsed = cenU; m_ruleNote = noteU; m_msRule += msR;
			if (m_dbgSteady) *m_dbgSteady = m_mcLs;     // tests only
			if (m_dbgMc) *m_dbgMc = L;
			if (m_dbgBase) *m_dbgBase = m_base;
			const double beta = nb / (double)kTrkNb;
			if (m_mcLs.size() == L.size())
				for (size_t q = 0; q < L.size(); q++) L[q] = (float)((1.0 - beta) * (double)L[q] + beta * (double)m_mcLs[q]);
		}
		m_mcLastOk = false;
		m_msMc += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tm).count();
		m_outputs++;
		const auto t2 = std::chrono::steady_clock::now();
		m_msW = std::chrono::duration<double, std::milli>(t2 - t1).count();
		m_lastMs = std::chrono::duration<double, std::milli>(t2 - t0).count();
		return 1;
	}
	// 22.12b: rule = mean with gate_target = newest (or without an active gate) - the old path, bit for bit; else the rules
	const bool rules = !(m_p.rule == ACI_RULE_MEAN && (m_p.gateTarget == ACI_GT_NEWEST || !m_gateUse));
	if (rules) { if (!CalcRules(v, L, n, why)) return -1; }
	else
	{
		if (!Calc(v, L, n, why)) return -1;
		m_ruleUsed = ACI_RULE_MEAN; m_centerUsed = false; m_msRule = 0; m_ruleNote.clear(); m_sgMean = 0;
	}
	m_outputs++;
	const auto t2 = std::chrono::steady_clock::now();
	m_msW = std::chrono::duration<double, std::milli>(t2 - t1).count();
	m_lastMs = std::chrono::duration<double, std::milli>(t2 - t0).count();
	return 1;
}

bool AciCompound::Compute(const std::vector<AciCompSub>& subs, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why)
{
	if (subs.empty()) { if (why) *why = L"compound: no subframes"; return false; }
	const auto t0 = std::chrono::steady_clock::now();
	std::vector<Slot> tmp(subs.size());
	Geo g; g.S = subs[0].S; g.B = subs[0].B; g.dz = subs[0].dzMm; g.x0 = subs[0].x0Mm; g.xs = subs[0].xStepMm; g.z0 = subs[0].z0Mm;
	for (size_t k = 0; k < subs.size(); k++)
	{
		const AciCompSub& s = subs[k];
		Geo gk; gk.S = s.S; gk.B = s.B; gk.dz = s.dzMm; gk.x0 = s.x0Mm; gk.xs = s.xStepMm; gk.z0 = s.z0Mm;
		if (!(gk == g)) { if (why) *why = L"compound: subframes of different geometry"; return false; }
		tmp[k].key = (int)std::lround(s.angleRad * 180.0 / 3.14159265358979323846 * 10.0);
		tmp[k].th = s.angleRad;
		BeamX(s, tmp[k].bx);
		ToP(s, tmp[k].P);
	}
	m_geo = g; m_geoSet = true;
	m_gateUse = false;      // 21.12: one-shot - no history, no motion gate
	std::vector<const Slot*> v;
	for (const Slot& x : tmp) if (x.key == 0) { v.push_back(&x); break; }
	for (const Slot& x : tmp) if (x.key != 0) v.push_back(&x);
	const bool ok = Calc(v, L, n, why);
	m_lastMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	return ok;
}

// =================================================================================================
// 22.12b compound rules (TASK_artus_studio_compound_rules.md) = C:\rx\aci_chain\compound_rules.py + compound_pyramid.py
// Pyramid and its motion detector: CScanConverter2D::FinishScanConversion (Usgfw2 ScanConverter2D.cpp l. 947-1922)
// =================================================================================================
namespace
{
	const double kSG[8] = { .30, .40, .45, .60, 1, 1, 1, 1 };     // SMALL_GAIN
	const double kCT[8] = { 18, 15, 12, 8, 0, 0, 0, 0 };          // CORE_T
	const double kST[8] = { 70, 55, 40, 28, 0, 0, 0, 0 };         // SEL_T
	const double kQB[8] = { 0, 0, 0, 0, 1.5, 1.5, 0, 0 };         // Q_BASE
	const double kEG[8] = { 1, 1, 1, 1, 1.6, 1.4, 1, 1 };         // EDGE_GAIN
	const double kDLO = 15.0, kDHI = 45.0, kDP = 0.5, kSPECKLE = 0.20, kEDGE = 1.0, kSEL = 1.0, kACT = 1.0;
	const int kMaxLevels = 7;
	const double kPyrMm = 0.08, kRampMm = 32 * 0.04, kWMin = 0.3, kPivot = 68.5, kUDr = 60.0, kUXMin = -32.0;
	const double kMBlockMm = 1.5, kMT = 0.25, kMFloor = 10.0, kMRelease = 0.25;
	const float kK5[5] = { 1.0f / 16, 4.0f / 16, 6.0f / 16, 4.0f / 16, 1.0f / 16 };
	inline double Lerp8(const double* row, double r)
	{
		r = (std::max)(0.0, (std::min)(7.0, r));
		const int i = (int)r, j = (std::min)(i + 1, 7);
		return row[i] + (row[j] - row[i]) * (r - i);
	}
	inline int Clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
	void LevelSizes(int H, int W, std::vector<std::pair<int, int>>& sz)
	{
		sz.clear(); int h = H, w = W;
		while ((int)sz.size() < kMaxLevels)
		{
			sz.push_back({ h, w });
			if (w < 16 || h < 16) break;
			w = (w + 1) / 2; h = (h + 1) / 2;
		}
	}
}

void AciCompound::SetRowOffsets(const std::vector<double>& offX, const std::vector<double>& offG, double dr)
{
	m_offX = offX; m_offG = offG;
	m_dr = dr > 1.0 ? dr : 60.0;
}

void AciCompound::Rows(int n, const std::function<void(int, int)>& f)
{
	if (n < 64 || m_threads <= 1) f(0, n);
	else Par(n, f);
}

// lo grid of kPyrMm over the native grid S x B (compound_rules.py LoGrid): overlaps of the cells, up maps of the native pixel centres
void AciCompound::LoPrep(int S, int B, double dz, double step)
{
	step = fabs(step);
	if (m_loNz > 0 && S == m_loS && B == m_loB && dz == m_loDz && step == m_loStep) return;
	m_loS = S; m_loB = B; m_loDz = dz; m_loStep = step; m_wpOk = false;
	const double h = kPyrMm;
	m_loNz = (std::max)(1, (int)floor(S * dz / h + 1e-6)); m_loNx = (std::max)(1, (int)floor(B * step / h + 1e-6));
	auto ov = [&](int n, double p, int nl, std::vector<int>& A, std::vector<int>& N, std::vector<int>& O, std::vector<float>& W, std::vector<double>& Sm)
	{
		A.resize(nl); N.resize(nl); O.resize(nl); Sm.resize(nl); W.clear();
		for (int k = 0; k < nl; k++)
		{
			const double a = k * h / p, b = (k + 1) * h / p;
			const int i0 = (int)floor(a), i1 = (std::min)((int)ceil(b), n);
			A[k] = i0; O[k] = (int)W.size(); N[k] = (std::max)(0, i1 - i0);
			double s = 0;
			for (int i = i0; i < i1; i++) { const double o = (std::min)(b, (double)i + 1) - (std::max)(a, (double)i); const double oo = o > 0 ? o : 0.0; W.push_back((float)oo); s += oo; }
			Sm[k] = s;
		}
	};
	ov(S, dz, m_loNz, m_lzA, m_lzN, m_lzO, m_lzW, m_lzS);
	ov(B, step, m_loNx, m_lxA, m_lxN, m_lxO, m_lxW, m_lxS);
	auto up = [&](int n, double p, int nl, std::vector<int>& I0, std::vector<float>& T)
	{
		I0.resize(n); T.resize(n);
		for (int i = 0; i < n; i++)
		{
			const double f = (std::max)(0.0, (std::min)((double)(nl - 1), (i + 0.5) * p / h - 0.5));
			const int i0 = (std::min)((int)floor(f), (std::max)(nl - 2, 0));
			I0[i] = i0; T[i] = (float)(f - i0);
		}
	};
	up(S, dz, m_loNz, m_upI0, m_upTi);
	up(B, step, m_loNx, m_upJ0, m_upTj);
	// lo columns as fixed taps (beam index, weight; padding: weight 0 on a valid beam)
	m_lxNT = 1;
	for (int q = 0; q < m_loNx; q++) m_lxNT = (std::max)(m_lxNT, m_lxN[q]);
	m_lxT.assign((size_t)m_loNx * m_lxNT, 0); m_lxTw.assign((size_t)m_loNx * m_lxNT, 0.0f);
	for (int q = 0; q < m_loNx; q++)
		for (int t = 0; t < m_lxNT; t++)
		{
			const bool in = t < m_lxN[q];
			m_lxT[(size_t)q * m_lxNT + t] = in ? m_lxA[q] + t : Clampi(m_lxA[q], 0, B - 1);
			m_lxTw[(size_t)q * m_lxNT + t] = in ? m_lxW[m_lxO[q] + t] : 0.0f;
		}
}

// vertical part of the area mean: hs [S][nx] = sum over the beams of a cell w a v, hc = sum w v (null: all valid)
// vlo != null: mean over the valid pixels and its flag; vlo == null: mean over all pixels (weights)
void AciCompound::LoVert(const std::vector<float>& hs, const std::vector<float>* hc, Img& lo, std::vector<uint8_t>* vlo)
{
	const int nz = m_loNz, nx = m_loNx;
	lo.Set(nz, nx);
	if (vlo) vlo->assign((size_t)nz * nx, 0);
	Rows(nz, [&](int k0, int k1)
	{
		std::vector<float> s(nx), c(nx);
		for (int k = k0; k < k1; k++)
		{
			std::fill(s.begin(), s.end(), 0.0f); std::fill(c.begin(), c.end(), 0.0f);
			for (int t = 0; t < m_lzN[k]; t++)
			{
				const int i = m_lzA[k] + t;
				const float wz = m_lzW[m_lzO[k] + t];
				if (wz <= 0) continue;
				const float* a = &hs[(size_t)i * nx]; float* sp = s.data();
				for (int q = 0; q < nx; q++) sp[q] += wz * a[q];
				if (hc) { const float* b = &(*hc)[(size_t)i * nx]; float* cp = c.data(); for (int q = 0; q < nx; q++) cp[q] += wz * b[q]; }
			}
			float* lr = lo.Row(k);
			uint8_t* vr = vlo ? vlo->data() + (size_t)k * nx : nullptr;
			for (int q = 0; q < nx; q++)
			{
				const double cc = hc ? c[q] : m_lzS[k] * m_lxS[q];
				lr[q] = cc > 0 ? (float)(s[q] / cc) : 0.0f;
				if (vr) vr[q] = cc > 0;
			}
		}
	});
}

// area sum on the lo grid: vertical part over the native rows of a cell (contiguous over the beams), then the horizontal taps
void AciCompound::LoSum(const float* img, Img& out)
{
	const int nz = m_loNz, nx = m_loNx, B = m_loB, T = m_lxNT;
	out.Set(nz, nx);
	const int* tj = m_lxT.data(); const float* tw = m_lxTw.data();
	Rows(nz, [&](int k0, int k1)
	{
		std::vector<float> s(B);
		for (int k = k0; k < k1; k++)
		{
			float* sp = s.data();
			for (int j = 0; j < B; j++) sp[j] = 0.0f;
			const bool avx = AciSimdAvx2On();     // 24.12d
			for (int t = 0; t < m_lzN[k]; t++)
			{
				const float wz = m_lzW[m_lzO[k] + t];
				if (wz <= 0) continue;
				const float* a = img + (size_t)(m_lzA[k] + t) * B;
				if (avx) { AciAvx2::Axpy(sp, a, wz, B); continue; }
				for (int j = 0; j < B; j++) sp[j] += wz * a[j];
			}
			float* o = out.Row(k);
			if (avx) { AciAvx2::HTaps(sp, o, tj, tw, nx, T, nullptr); continue; }
			for (int q = 0; q < nx; q++) { float v = 0; for (int t = 0; t < T; t++) v += tw[q * T + t] * sp[tj[q * T + t]]; o[q] = v; }
		}
	});
}

// ---- pyramid helpers (serial: called inside the per-subframe jobs) ----
// [1 4 6 4 1]/16 along rows then columns, edges clamped, every 2nd sample (compound_pyramid.py reduce)
static void PyrReduce(const AciCompound::Img& a, AciCompound::Img& b)
{
	const int h = a.h, w = a.w;
	b.Set((h + 1) / 2, (w + 1) / 2);
	const int bw = b.w;
	// horizontal pass once per input row, then the vertical one (same sums as row-by-row: v = sum_dx k r, o = sum_dy ky v)
	std::vector<float> hx((size_t)h * bw);
	for (int y = 0; y < h; y++)
	{
		const float* r = a.Row(y); float* hr = &hx[(size_t)y * bw];
		for (int x = 0; x < bw; x++)
		{
			const int c = 2 * x;
			float v;
			if (c >= 2 && c + 2 <= w - 1) v = kK5[0] * r[c - 2] + kK5[1] * r[c - 1] + kK5[2] * r[c] + kK5[3] * r[c + 1] + kK5[4] * r[c + 2];
			else { v = 0.0f; for (int dx = 0; dx < 5; dx++) v += kK5[dx] * r[Clampi(c + dx - 2, 0, w - 1)]; }
			hr[x] = v;
		}
	}
	for (int y = 0; y < b.h; y++)
	{
		float* o = b.Row(y);
		for (int dy = 0; dy < 5; dy++)
		{
			const float* hr = &hx[(size_t)Clampi(2 * y + dy - 2, 0, h - 1) * bw];
			const float ky = kK5[dy];
			for (int x = 0; x < bw; x++) o[x] += ky * hr[x];
		}
	}
}
// 22.12f: the two passes of PyrReduce separately (rows y0..y1-1), for the split over (subframe x rows) in Fuse; same sums
static void PyrReduceH(const AciCompound::Img& a, float* hx, int bw, int y0, int y1)
{
	const int w = a.w;
	const bool avx = AciSimdAvx2On();     // 24.12d
	for (int y = y0; y < y1; y++)
	{
		const float* r = a.Row(y); float* hr = hx + (size_t)y * bw;
		if (avx) { AciAvx2::PyrReduceHRow(r, hr, w, bw, kK5); continue; }
		for (int x = 0; x < bw; x++)
		{
			const int c = 2 * x;
			float v;
			if (c >= 2 && c + 2 <= w - 1) v = kK5[0] * r[c - 2] + kK5[1] * r[c - 1] + kK5[2] * r[c] + kK5[3] * r[c + 1] + kK5[4] * r[c + 2];
			else { v = 0.0f; for (int dx = 0; dx < 5; dx++) v += kK5[dx] * r[Clampi(c + dx - 2, 0, w - 1)]; }
			hr[x] = v;
		}
	}
}
static void PyrReduceV(const float* hx, int h, AciCompound::Img& b, int y0, int y1)
{
	const int bw = b.w;
	const bool avx = AciSimdAvx2On();     // 24.12d
	for (int y = y0; y < y1; y++)
	{
		float* o = b.Row(y);     // zero after Set
		for (int dy = 0; dy < 5; dy++)
		{
			const float* hr = hx + (size_t)Clampi(2 * y + dy - 2, 0, h - 1) * bw;
			const float ky = kK5[dy];
			if (avx) { AciAvx2::Axpy(o, hr, ky, bw); continue; }
			for (int x = 0; x < bw; x++) o[x] += ky * hr[x];
		}
	}
}
// one row y of expand(b) of width w (compound_pyramid.py expand): even positions copy, odd 0.5 (left + right), last duplicated
static void PyrExpandRow(const AciCompound::Img& b, int y, int w, float* d, float* tmp)
{
	const int h2 = b.h, w2 = b.w;
	if (AciSimdAvx2On()) { AciAvx2::PyrExpandRowK(b.Row(y >> 1), b.Row((std::min)((y >> 1) + 1, h2 - 1)), w, w2, (y & 1) != 0, d); return; }     // 24.12d
	auto hrow = [&](int yy, float* r)
	{
		const float* s = b.Row(yy);
		for (int x = 0; x < w; x++) { const int t = x >> 1; r[x] = (x & 1) ? 0.5f * (s[t] + s[(std::min)(t + 1, w2 - 1)]) : s[t]; }
	};
	const int t = y >> 1;
	hrow(t, d);
	if (!(y & 1)) return;
	hrow((std::min)(t + 1, h2 - 1), tmp);
	for (int x = 0; x < w; x++) d[x] = 0.5f * (d[x] + tmp[x]);
}

// pyramid fusion (compound_pyramid.py fuse); sub[k] - images in the order of m_WP (sl order: 0 deg first).
// The pyramid of every subframe is built in its own thread (Par over the subframes); fill and the reconstruction - over rows.
void AciCompound::Fuse(const std::vector<Img*>& sub, Img& F, Img& fill)
{
	const int H = sub[0]->h, W = sub[0]->w, n = (int)sub.size();
	std::vector<std::pair<int, int>> sz; LevelSizes(H, W, sz);
	const int K = (int)sz.size();
	const double ss = (std::max)(-2.0, (std::min)(2.0, log2(kPyrMm / 0.06)));
	const auto tf0 = std::chrono::steady_clock::now();
	fill.Set(H, W);
	Rows(H, [&](int y0, int y1)
	{
		for (int y = y0; y < y1; y++)
		{
			float* f = fill.Row(y); const float* iv = m_inv0.Row(y);
			for (int x = 0; x < W; x++) f[x] = 0.0f;
			if (AciSimdAvx2On())
			{	// 24.12d
				for (int k = 0; k < n; k++) AciAvx2::AxpyV(f, m_WP[k][0].Row(y), sub[k]->Row(y), W);
				AciAvx2::MulV(f, iv, W);
				continue;
			}
			for (int k = 0; k < n; k++) { const float* wk = m_WP[k][0].Row(y); const float* sk = sub[k]->Row(y); for (int x = 0; x < W; x++) f[x] += wk[x] * sk[x]; }
			for (int x = 0; x < W; x++) f[x] *= iv[x];
		}
	});
	const auto tf1 = std::chrono::steady_clock::now();
	m_rt[6] = std::chrono::duration<double, std::milli>(tf1 - tf0).count();
	m_pG.resize(n); m_pL.resize(n);
	// 22.12f (TASK_artus_studio_speed.md): the pyramids of all subframes level by level, each pass split over (subframe x rows) -
	// before: one subframe per thread (3 subframes - 3 threads, 4 ms at any number of threads). The same operations per element.
	auto parJ = [&](int perJ, const std::function<void(int, int, int)>& f)     // f(j, y0, y1) over j = 0..n-1, rows 0..perJ-1
	{
		auto run = [&](int u0, int u1)
		{
			int u = u0;
			while (u < u1) { const int j = u / perJ, y0 = u % perJ, y1 = (std::min)(perJ, y0 + (u1 - u)); f(j, y0, y1); u += y1 - y0; }
		};
		if (n * perJ < 64 || m_threads <= 1) run(0, n * perJ); else Par(n * perJ, run);
	};
	// 24.12: sizes only, the memory kept (every element is written below; the reduced levels are zeroed row by row in the jobs)
	auto sizeImg = [](Img& m, int hh, int ww) { m.h = hh; m.w = ww; m.d.resize((size_t)hh * ww); };
	for (int j = 0; j < n; j++)
	{
		m_pG[j].resize(K); sizeImg(m_pG[j][0], H, W);
		if ((int)m_pHx.size() < n) m_pHx.resize(n);
	}
	parJ(H, [&](int j, int y0, int y1)
	{
		const std::vector<Img>& wp = m_WP[j];
		for (int y = y0; y < y1; y++)
		{
			const float* a = sub[j]->Row(y); const float* w0 = wp[0].Row(y); const float* f = fill.Row(y); float* g = m_pG[j][0].Row(y);
			if (AciSimdAvx2On()) { AciAvx2::SelectPos(g, w0, a, f, W); continue; }     // 24.12d
			for (int x = 0; x < W; x++) g[x] = w0[x] > 0.0f ? a[x] : f[x];
		}
	});
	for (int k = 1; k < K; k++)
	{	// PyrReduce of every subframe: horizontal pass of the input rows, then the vertical pass of the output rows
		const int h = sz[k - 1].first, bw = sz[k].second;
		for (int j = 0; j < n; j++) { sizeImg(m_pG[j][k], sz[k].first, bw); m_pHx[j].resize((size_t)h * bw); }
		parJ(h, [&](int j, int y0, int y1) { PyrReduceH(m_pG[j][k - 1], m_pHx[j].data(), bw, y0, y1); });
		parJ(sz[k].first, [&](int j, int y0, int y1)
		{
			for (int y = y0; y < y1; y++) memset(m_pG[j][k].Row(y), 0, (size_t)bw * sizeof(float));
			PyrReduceV(m_pHx[j].data(), h, m_pG[j][k], y0, y1);
		});
	}
	for (int k = 0; k < K; k++)
	{
		const int h = sz[k].first, w = sz[k].second;
		const size_t N = (size_t)h * w;
		const double q = m_p.pyrEdge * Lerp8(kQB, k + ss);     // 22.12d: EDGE_STRENGTH from the Compound tab (default kEDGE = 1)
		const bool sel = Lerp8(kST, k + ss) > 0;
		// 22.12f: num, den, mx of each subframe are added at once in the subframe order (0 + a0 + a1 + ... - the same sums as the
		// reconstruction made from the stored per-subframe arrays): 3 arrays per level instead of 3 per subframe
		if ((int)m_sN.size() < K) { m_sN.resize(K); m_sD.resize(K); m_sM.resize(K); }
		m_sN[k].resize(N); m_sD[k].resize(N);
		if (k == K - 1 || !sel) m_sM[k].clear(); else m_sM[k].resize(N);
		if (k == K - 1)
		{
			std::vector<float>& num = m_sN[k]; std::vector<float>& den = m_sD[k];
			for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
			{
				const size_t o = (size_t)y * w + x; float nm = 0, dn = 0;
				for (int j = 0; j < n; j++) { const float wv = m_WP[j][k].Row(y)[x]; nm += wv * m_pG[j][k].Row(y)[x]; dn += wv; }
				num[o] = nm; den[o] = dn;
			}
			continue;
		}
		for (int j = 0; j < n; j++) sizeImg(m_pL[j], h, w);     // 24.12: every element written (l = g - expand)
		parJ(h, [&](int j, int y0, int y1)
		{	// Laplacian rows
			std::vector<float> tmp(w);
			Img& Lk = m_pL[j]; const Img& Gk = m_pG[j][k];
			for (int y = y0; y < y1; y++)
			{
				float* l = Lk.Row(y);
				PyrExpandRow(m_pG[j][k + 1], y, w, l, tmp.data());
				const float* g = Gk.Row(y);
				if (AciSimdAvx2On()) { AciAvx2::Sub(l, g, w); continue; }     // 24.12d
				for (int x = 0; x < w; x++) l[x] = g[x] - l[x];
			}
		});
		auto job = [&](int y0, int y1)
		{
			const float qf = (float)q, actf = (float)kACT;
			std::vector<float> vs(w), ee(w), nrv(w), drv(w);
			for (int y = y0; y < y1; y++)
			{
				float* sn = &m_sN[k][(size_t)y * w]; float* sd = &m_sD[k][(size_t)y * w]; float* sm = sel ? &m_sM[k][(size_t)y * w] : nullptr;
				for (int x = 0; x < w; x++) { sn[x] = 0.0f; sd[x] = 0.0f; }
				if (sel) for (int x = 0; x < w; x++) sm[x] = 0.0f;
				for (int j = 0; j < n; j++)
				{
					const Img& Lk = m_pL[j]; const Img& Wk = m_WP[j][k];
					const float* l = Lk.Row(y); const float* wr = Wk.Row(y);
					float* nr = nrv.data(); float* dr = drv.data();
					if (AciSimdAvx2On())
					{	// 24.12d: the same per element (exp / log stay scalar, as below)
						const float* ep = nullptr;
						if (q > 0)
						{
							const float* la = Lk.Row((std::max)(y - 1, 0)); const float* lb = Lk.Row((std::min)(y + 1, h - 1));
							float* v = vs.data(); float* e = ee.data();
							AciAvx2::SqSum3(v, la, l, lb, w);
							if (w == 1) e[0] = 3.0f * v[0]; else AciAvx2::Box3(e, v, w);
							for (int x = 0; x < w; x++) e[x] = expf(qf * logf(sqrtf(e[x] * (1.0f / 9.0f)) + actf));
							ep = e;
						}
						AciAvx2::FuseSum(sn, sd, sel ? sm : nullptr, l, wr, ep, w);
						continue;
					}
					if (q > 0)
					{	// weight (sqrt(box3(L^2)) + ACT)^q, box3 separable, float
						const float* la = Lk.Row((std::max)(y - 1, 0)); const float* lb = Lk.Row((std::min)(y + 1, h - 1));
						float* v = vs.data(); float* e = ee.data();
						for (int x = 0; x < w; x++) v[x] = la[x] * la[x] + l[x] * l[x] + lb[x] * lb[x];
						if (w == 1) e[0] = 3.0f * v[0];
						else
						{
							e[0] = v[0] + v[0] + v[1]; e[w - 1] = v[w - 2] + v[w - 1] + v[w - 1];
							for (int x = 1; x < w - 1; x++) e[x] = v[x - 1] + v[x] + v[x + 1];
						}
						for (int x = 0; x < w; x++) e[x] = expf(qf * logf(sqrtf(e[x] * (1.0f / 9.0f)) + actf));
						for (int x = 0; x < w; x++) { const float wf = wr[x] * e[x]; nr[x] = wf * l[x]; dr[x] = wf; }
					}
					else
						for (int x = 0; x < w; x++) { nr[x] = wr[x] * l[x]; dr[x] = wr[x]; }
					for (int x = 0; x < w; x++) { sn[x] += nr[x]; sd[x] += dr[x]; }
					if (sel) for (int x = 0; x < w; x++) { const float c = (wr[x] > 0.05f && l[x] > 0.0f) ? l[x] : 0.0f; sm[x] = sm[x] > c ? sm[x] : c; }
				}
			}
		};
		if (h < 16 || m_threads <= 1) job(0, h); else Par(h, job);
	}
	const auto tf2 = std::chrono::steady_clock::now();
	m_rt[7] = std::chrono::duration<double, std::milli>(tf2 - tf1).count();
	// reconstruction: num, den, mx summed over the subframes in their order (as the reference)
	{
		const int h = sz[K - 1].first, w = sz[K - 1].second;
		F.Set(h, w);
		for (size_t o = 0; o < (size_t)h * w; o++)
		{
			const float nm = m_sN[K - 1][o], dn = m_sD[K - 1][o];
			F.d[o] = dn > 1e-6f ? nm / dn : 0.0f;
		}
	}
	for (int k = K - 2; k >= 0; k--)
	{
		const int h = sz[k].first, w = sz[k].second;
		const double r = k + ss;
		const double gS = 1 + m_p.pyrSpeckle * (Lerp8(kSG, r) - 1), gE = 1 + m_p.pyrEdge * (Lerp8(kEG, r) - 1), T2 = Lerp8(kCT, r) * Lerp8(kCT, r), TS = Lerp8(kST, r);
		m_pyrT.Set(h, w);
		const float fgS = (float)gS, fgE = (float)gE, fT2 = (float)T2, fTS = (float)TS, fDP = (float)kDP, fDHI = (float)kDHI, fDinv = (float)(1.0 / (kDHI - kDLO)), fSEL = (float)m_p.pyrSelect;
		const bool useMx = TS > 0;
		Rows(h, [&](int y0, int y1)
		{
			std::vector<float> tmp(w), nm(w), dn(w), mm(w);
			for (int y = y0; y < y1; y++)
			{
				float* f = m_pyrT.Row(y);
				PyrExpandRow(F, y, w, f, tmp.data());
				const size_t o0 = (size_t)y * w;
				{	// 22.12f: the sums over the subframes are made in the build (same order)
					const float* a = &m_sN[k][o0]; const float* b = &m_sD[k][o0];
					for (int x = 0; x < w; x++) { nm[x] = a[x]; dn[x] = b[x]; mm[x] = 0.0f; }
					if (useMx && !m_sM[k].empty()) { const float* c = &m_sM[k][o0]; for (int x = 0; x < w; x++) mm[x] = c[x]; }
				}
				if (AciSimdAvx2On()) { AciAvx2::FuseRecon(f, nm.data(), dn.data(), mm.data(), w, fgS, fgE, fT2, fTS, fDP, fDHI, fDinv, fSEL, useMx); continue; }     // 24.12d
				for (int x = 0; x < w; x++)
				{
					if (!(dn[x] > 1e-6f)) continue;
					const float v = nm[x] / dn[x];
					float d = (fDHI - f[x]) * fDinv; d = (d < 0.0f ? 0.0f : (d > 1.0f ? 1.0f : d)) * fDP;
					float g = fgE;
					if (fT2 > 0)
					{
						const float Tv = v > 0 ? fT2 * (1 + 8 * d) : fT2;
						const float s = v * v / (v * v + Tv);
						const float sm = v < 0 ? fgS + (1 - fgS) * d : fgS;
						g = sm + (fgE - sm) * s;
					}
					float ov = g * v;
					if (useMx)
					{
						const float m = mm[x];
						if (m > 0 && m > ov)
						{
							const float TS2 = fTS * fTS * (1 + 8 * d), m4 = m * m * m * m;
							ov = ov + (m - ov) * fSEL * m4 / (m4 + TS2 * TS2);
						}
					}
					f[x] += ov;
				}
			}
		});
		std::swap(F, m_pyrT);
	}
	m_rt[8] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tf2).count();
}

// motion detector of the SDK pyramid (compound_pyramid.py SdkGate, ScanConverter2D.cpp step A2)
void AciCompound::SdkGateApply(std::vector<Img*>& sub, const std::vector<std::vector<uint8_t>*>& val, const std::vector<int>& keys, int jc)
{
	const int n = (int)sub.size();
	m_sgMean = 0;
	if (!(n >= 2 && n % 2 == 1)) return;
	const int Bk = Clampi((int)(kMBlockMm / (std::max)(kPyrMm, 1e-3) + 0.5), 2, 32);
	const int H = sub[0]->h, W = sub[0]->w, hb = (H + Bk - 1) / Bk, wb = (W + Bk - 1) / Bk, nb = hb * wb;
	if (hb != m_sgHb || wb != m_sgWb || n != m_sgN) { m_sgG.clear(); m_sgHb = hb; m_sgWb = wb; m_sgN = n; }
	// 22.12f (TASK_artus_studio_speed.md): block means of all subframes at once, in parallel over (subframe x block row) - was serial
	std::vector<std::vector<double>> Aall(n, std::vector<double>(nb, 0.0)); std::vector<std::vector<char>> Call(n, std::vector<char>(nb, 0));
	auto blkRows = [&](int u0, int u1)
	{
		for (int u = u0; u < u1; u++)
		{
			const int j = u / hb, by = u % hb;
			const Img& a = *sub[j]; const std::vector<uint8_t>& v = *val[j]; std::vector<double>& A = Aall[j]; std::vector<char>& C = Call[j];
			for (int bx = 0; bx < wb; bx++)
			{
				const int y0 = by * Bk, y1 = (std::min)(y0 + Bk, H), x0 = bx * Bk, x1 = (std::min)(x0 + Bk, W);
				double s = 0, c = 0;
				for (int y = y0; y < y1; y++) { const float* r = a.Row(y); const uint8_t* vr = v.data() + (size_t)y * W; for (int x = x0; x < x1; x++) if (vr[x]) { s += r[x]; c += 1; } }
				A[by * wb + bx] = s / (std::max)(c, 1.0);
				C[by * wb + bx] = 2 * c >= (double)(y1 - y0) * (x1 - x0);
			}
		}
	};
	if (n * hb < 16 || m_threads <= 1) blkRows(0, n * hb); else Par(n * hb, blkRows);
	const std::vector<double>& Ac = Aall[jc]; const std::vector<char>& Cc = Call[jc];
	std::vector<int> XA(W), XB(W); std::vector<double> TX(W);     // 22.12f: the x part of the bilinear block map once (same values)
	for (int x = 0; x < W; x++)
	{
		const double fx = (std::max)(0.0, (std::min)((double)(wb - 1), (x + 0.5) / Bk - 0.5));
		XA[x] = (std::min)((int)floor(fx), (std::max)(wb - 2, 0)); XB[x] = (std::min)(XA[x] + 1, wb - 1);
		TX[x] = fx - XA[x];
	}
	double gsum = 0; int gn = 0;
	for (int j = 0; j < n; j++)
	{
		if (j == jc) continue;
		const std::vector<double>& Aj = Aall[j]; const std::vector<char>& Cj = Call[j];
		double sc = 0, sj = 0;
		for (int b = 0; b < nb; b++) if (Cj[b] && Cc[b]) { sc += Ac[b]; sj += Aj[b]; }
		const double gain = sj > 1.0 ? (std::max)(0.7, (std::min)(1.4, sc / sj)) : 1.0;
		std::vector<double> R(nb, 0.0), okf(nb, 0.0);
		for (int b = 0; b < nb; b++) if (Cj[b] && Cc[b]) { const double a = gain * Aj[b]; R[b] = fabs(a - Ac[b]) / (0.5 * (a + Ac[b]) + kMFloor); okf[b] = 1.0; }
		std::vector<double>* st = nullptr;
		for (auto& p : m_sgG) if (p.first == keys[j]) { st = &p.second; break; }
		if (!st) { m_sgG.push_back({ keys[j], std::vector<double>(nb, 1.0) }); st = &m_sgG.back().second; }
		std::vector<double>& gg = *st;
		for (int by = 0; by < hb; by++)
			for (int bx = 0; bx < wb; bx++)
			{
				double nn = 0, rs = 0;
				for (int yy = by - 1; yy <= by + 1; yy++) for (int xx = bx - 1; xx <= bx + 1; xx++)
				{
					if (yy < 0 || yy >= hb || xx < 0 || xx >= wb) continue;
					nn += okf[yy * wb + xx]; rs += R[yy * wb + xx] * okf[yy * wb + xx];
				}
				const double r = rs / (std::max)(nn, 1.0) / kMT;
				const double raw = nn > 0 ? 1.0 / (1.0 + r * r * r * r) : 1.0;
				double& gp = gg[by * wb + bx];
				gp = raw < gp ? raw : gp + kMRelease * (raw - gp);
				gsum += 1.0 - gp; gn++;
			}
		// apply: bilinear block map (fy = (y + 0.5) / Bk - 0.5, clamped) where both subframes are valid and g < 0.999
		Img& sj_ = *sub[j]; const Img& sc_ = *sub[jc];
		const std::vector<uint8_t>& vj = *val[j]; const std::vector<uint8_t>& vc = *val[jc];
		Rows(H, [&](int y0, int y1)
		{
			for (int y = y0; y < y1; y++)
			{
				const double fy = (std::max)(0.0, (std::min)((double)(hb - 1), (y + 0.5) / Bk - 0.5));
				const int ya = (std::min)((int)floor(fy), (std::max)(hb - 2, 0)), yb = (std::min)(ya + 1, hb - 1);
				const double ty = fy - ya;
				float* a = sj_.Row(y); const float* c = sc_.Row(y);
				for (int x = 0; x < W; x++)
				{
					const size_t o = (size_t)y * W + x;
					if (!(vj[o] && vc[o])) continue;
					const int xa = XA[x], xb = XB[x];
					const double tx = TX[x];
					const double G = gg[ya * wb + xa] * (1 - ty) * (1 - tx) + gg[yb * wb + xa] * ty * (1 - tx) + gg[ya * wb + xb] * (1 - ty) * tx + gg[yb * wb + xb] * ty * tx;
					if (G < 0.999) a[x] = (float)(c[x] + G * ((double)a[x] - c[x]));
				}
			}
		});
	}
	m_sgMean = gn ? gsum / gn : 0.0;
}

// one pass over the native rows: warp of the steered subframes, n, m, center / P_newest; mean: L; pyramid rules: u or gray of every
// subframe, the weighted base and the horizontal part of the 0.08 mm area mean. Then the 0.08 mm grid, the SDK detector, the pyramid
// and the output pass (correction F - fill bilinear on the native grid).
bool AciCompound::CalcRules(const std::vector<const Slot*>& sl, std::vector<float>& L, std::vector<uint8_t>* nOut, std::wstring* why)
{
	const auto tA = std::chrono::steady_clock::now();
	auto tlast = tA;
	auto tmark = [&](int k) { const auto t = std::chrono::steady_clock::now(); m_rt[k] += std::chrono::duration<double, std::milli>(t - tlast).count(); tlast = t; };
	for (double& x : m_rt) x = 0;
	const int S = m_geo.S, B = m_geo.B;
	if (S < 2 || B < 2 || m_geo.dz <= 0) { if (why) *why = L"compound: bad subframe geometry"; return false; }
	const Slot* ref = sl.empty() ? nullptr : sl[0];
	if (!ref || ref->key != 0) { if (why) *why = L"compound: no 0 deg subframe"; return false; }
	for (const Slot* s : sl) if ((int)s->bx.size() != B || (int)s->P.size() != S * B) { if (why) *why = L"compound: subframe buffers of different size"; return false; }
	PrepMaps(sl);
	LoPrep(S, B, m_geo.dz, (ref->bx[B - 1] - ref->bx[0]) / (B - 1));
	L.resize((size_t)S * B);
	if (nOut) nOut->resize((size_t)S * B);
	const int rule = m_p.rule;
	const bool gate = m_gateUse && m_gg.S == S && m_gg.B == B && (int)m_gM.size() == m_gg.nbz * m_gg.nbx;
	const bool center = gate && m_p.gateTarget == ACI_GT_CENTER && rule != ACI_RULE_SDK_PYRAMID;
	const bool blendNewest = gate && !center && rule != ACI_RULE_SDK_PYRAMID;
	const bool useM = gate && rule != ACI_RULE_SDK_PYRAMID;
	const bool pyr = rule != ACI_RULE_MEAN, sdk = rule == ACI_RULE_SDK_PYRAMID;
	m_ruleUsed = rule; m_centerUsed = center;
	m_ruleNote.clear();
	const bool offOk = (int)m_offX.size() == S && (int)m_offG.size() == S;
	if (!offOk && pyr) m_ruleNote = L"no P_cal / T profiles for the rule: row offsets 0";
	const double* offX = offOk ? m_offX.data() : nullptr; const double* offG = offOk ? m_offG.data() : nullptr;
	const float fl = m_floor;
	const double* u = m_u.data();
	const int ns = (int)sl.size();
	const long long tRef = ref->t;
	const double dr = m_dr;
	const int nx = m_loNx, T = m_lxNT;
	// steered subframes newer than the 0 deg one in the order of time -> P_newest (compound_rules.py: sorted by t)
	std::vector<int> st;
	for (int k = 1; k < ns; k++) if (sl[k]->t > tRef) st.push_back(k);
	std::stable_sort(st.begin(), st.end(), [&](int a, int b) { return sl[a]->t < sl[b]->t; });
	const bool wNeed = pyr && !m_wpOk;
	if (pyr)
	{
		m_hc.resize(ns);
		if (wNeed) { m_hE.resize(ns); for (int k = 1; k < ns; k++) { m_hE[k].resize((size_t)S * B); m_hc[k].resize((size_t)S * B); } }
		m_base.resize((size_t)S * B);
		m_loA.resize(ns); m_loV.resize(ns);
		for (int k = 0; k < ns; k++) m_loA[k].Set(m_loNz, nx);     // area sums of u / gray, filled in the row pass
	}
	if (blendNewest) { m_nwAll.resize((size_t)S * B); m_mpix.resize((size_t)S * B); }
	if (m_mOut) m_mOut->assign((size_t)S * B, 0.0f);
	const double gmax = m_p.gateMax;
	const double edge = m_p.gateEdgeMm;
	const int* tj = m_lxT.data(); const float* tw = m_lxTw.data();
	auto L20 = [&](const float* p, float* o, int nn)     // o = 20 lg(sqrt(p) + floor), SSE
	{
		if (AciSimdAvx2On()) { AciAvx2::L20(p, o, nn, fl); return; }     // 24.12d
		const __m128 vfl = _mm_set1_ps(fl);
		int j = 0;
		for (; j + 4 <= nn; j += 4) _mm_storeu_ps(o + j, Db20Sqrt4(_mm_max_ps(_mm_loadu_ps(p + j), _mm_setzero_ps()), vfl));
		if (j < nn)
		{
			float t4[4] = { 0, 0, 0, 0 }, o4[4];
			for (int q = 0; j + q < nn; q++) t4[q] = (std::max)(0.0f, p[j + q]);
			_mm_storeu_ps(o4, Db20Sqrt4(_mm_loadu_ps(t4), vfl));
			for (int q = 0; j + q < nn; q++) o[j + q] = o4[q];
		}
	};
	// rows r0..r1-1 are computed, outputs written for the own rows o0..o1-1; pyramid rules: u / gray summed into the lo rows c0..c1-1
	// (vertical part of the 0.08 mm area sum in the cache; a native row on the border of two chunks is computed by both, written by one)
	// 22.12f: beams j of each segment segA[s] .. segA[s + 1] - 1 have the same left block column of the motion map (pj0 does not decrease)
	std::vector<int> segA;
	if (useM) { segA.push_back(0); for (int j = 1; j < B; j++) if (m_gg.pj0[j] != m_gg.pj0[j - 1]) segA.push_back(j); segA.push_back(B); }
	auto job = [&](int r0, int r1, int o0, int o1, int c0, int c1)
	{
		std::vector<std::vector<float>> Wk(ns, std::vector<float>(B)), Ek(ns, std::vector<float>(B, 0.0f)), Vk(ns, std::vector<float>(B, 0.0f));
		std::vector<int> ja(ns, 0), jb(ns, B - 1);
		std::vector<float> mrow(B, 0.0f), rowM(m_gg.nbx > 0 ? m_gg.nbx : 1), lv(B), num(B), den(B), acc(B), urS(B), nwS(B), bsS(B), mS(B);
		std::vector<std::vector<float>> cs(ns, std::vector<float>((size_t)(std::max)(0, c1 - c0) * B, 0.0f));   // lo row sums over the beams
		std::vector<uint8_t> n(B);
		const bool needN = nOut || !pyr;     // 22.12f: n only for the output n and the mean
		int cFirst = c0;
		for (int i = r0; i < r1; i++)
		{
			const bool own = i >= o0 && i < o1;
			const float* p0 = &ref->P[(size_t)i * B];
			while (cFirst < c1 && m_lzA[cFirst] + m_lzN[cFirst] <= i) cFirst++;
			if (needN) memset(n.data(), 1, B);
			for (int k = 1; k < ns; k++)
			{
				const RowMap& m = m_maps[k][i];
				int& a = ja[k]; int& b = jb[k];
				a = 0; b = -1;
				if (pyr) { std::fill(Ek[k].begin(), Ek[k].end(), 0.0f); std::fill(Vk[k].begin(), Vk[k].end(), 0.0f); }
				if (!m.ok) continue;
				const double s = m.shift, hi = B - 1;
				while (a < B && u[a] + s < 0) a++;
				b = B - 1;
				while (b >= a && u[b] + s > hi) b--;
				if (b < a) { a = 0; b = -1; continue; }
				if (needN) SseInc8(n.data(), a, b);
				const float* Pa = &sl[k]->P[(size_t)m.i0 * B]; const float* Pb = Pa + B;
				const float fi = m.fi, gi = 1.0f - m.fi, lev = m.lev;
				float* w = Wk[k].data();
				// fast path as in Calc (u_j = j + e_j): one contiguous loop when the fraction of s stays away from 0 and 1
				const double kf = floor(s), fr = s - kf;
				const int kk = (int)kf;
				if (fr > m_eMax + 1e-9 && fr < 1.0 - m_eMax - 1e-9 && a + kk >= 0 && b + kk + 1 <= B - 1)
					SseWarpFast(w, Pa + kk, Pb + kk, m_e.data(), a, b, (float)fr, gi, fi, lev);
				else
					for (int j = a; j <= b; j++)
					{
						const double cj = u[j] + s;
						int j0 = (int)cj; if (j0 > B - 2) j0 = B - 2;
						const float fj = (float)(cj - j0), gj = 1.0f - fj;
						w[j] = ((Pa[j0] * gi + Pb[j0] * fi) * gj + (Pa[j0 + 1] * gi + Pb[j0 + 1] * fi) * fj) * lev;
					}
				if (pyr)
				{	// edge weight (compound_rules.py edge_weight): clip(min(lateral, depth distance) / 1.28 mm, 0.3, 1) inside, 0 outside
					float* e = Ek[k].data(); float* vv = Vk[k].data();
					const float lat = (float)(m_mapLat[k] / kRampMm), ed = (float)(m.dd / kRampMm), wmin = (float)kWMin, hif = (float)hi;
					SseEdge(e, vv, m_uf.data(), a, b, (float)s, hif, lat, ed, wmin);
				}
			}
			if (nOut && own) memcpy(&(*nOut)[(size_t)i * B], n.data(), B);
			if (useM)
			{	// pixel map m (compound_motion.py pixel_map), m = min(m, gate_max)
				const GateGrid& g = m_gg;
				const int i0 = g.pi0[i], i1 = (std::min)(i0 + 1, g.nbz - 1);
				const double aa = g.pa[i];
				const double* M0 = &m_gM[(size_t)i0 * g.nbx]; const double* M1 = &m_gM[(size_t)i1 * g.nbx];
				for (int q = 0; q < g.nbx; q++) rowM[q] = (float)(M0[q] * (1 - aa) + M1[q] * aa);
				const int last = g.nbx - 1;
				// segments of beams with the same left block column (pj0 does not decrease): rowM[j0], rowM[j1] constant in a segment
				const float gm = (float)gmax; const bool clip = gmax < 1.0;
				const __m128 one = _mm_set1_ps(1.0f), vg = _mm_set1_ps(gm);
				for (size_t sg = 0; sg + 1 < segA.size(); sg++)
				{
					const int s0 = segA[sg], s1 = segA[sg + 1], j0 = g.pj0[s0], j1 = j0 < last ? j0 + 1 : last;
					const float r0 = rowM[j0], r1 = rowM[j1];
					const __m128 v0 = _mm_set1_ps(r0), v1 = _mm_set1_ps(r1);
					int j = s0;
					for (; j + 4 <= s1; j += 4)
					{
						const __m128 pb = _mm_loadu_ps(&g.pb[j]);
						__m128 mv = _mm_add_ps(_mm_mul_ps(v0, _mm_sub_ps(one, pb)), _mm_mul_ps(v1, pb));
						if (clip) mv = _mm_min_ps(mv, vg);     // mv < gmax ? mv : gmax (= mv > gmax ? gmax : mv)
						_mm_storeu_ps(&mrow[j], mv);
					}
					for (; j < s1; j++)
					{
						float mv = r0 * (1.0f - g.pb[j]) + r1 * g.pb[j];
						if (clip && mv > gm) mv = gm;
						mrow[j] = mv;
					}
				}
				if (m_mOut && own) memcpy(&(*m_mOut)[(size_t)i * B], mrow.data(), (size_t)B * sizeof(float));
			}
			if (center)     // P_j' = (1 - m) P_j + m P_0
				for (int k = 1; k < ns; k++) SseCenter(Wk[k].data(), mrow.data(), p0, ja[k], jb[k]);
			if (blendNewest && own)
			{	// P_newest (as Calc): the 0 deg row, then the newer steered subframes in the order of time, edge blend gate_edge_mm
				float* nw = &m_nwAll[(size_t)i * B];
				memcpy(nw, p0, (size_t)B * sizeof(float));
				memcpy(&m_mpix[(size_t)i * B], mrow.data(), (size_t)B * sizeof(float));
				for (int k : st)
				{
					const int a = ja[k], b = jb[k];
					if (b < a) continue;
					const float* wk = Wk[k].data();
					if (edge <= 0) { memcpy(&nw[a], &wk[a], (size_t)(b - a + 1) * sizeof(float)); continue; }
					const RowMap& rm = m_maps[k][i];
					const double s = rm.shift, hi = B - 1, ks = m_mapStep[k] / edge;
					const float wr = rm.wr;
					for (int j = a; j <= b; j++)
					{
						const double cj = u[j] + s;
						float w = (float)((std::min)(1.0, (std::max)(0.0, (std::min)(cj, hi - cj) * ks)));
						if (w > wr) w = wr;
						nw[j] += w * (wk[j] - nw[j]);
					}
				}
			}
			if (!pyr)
			{	// mean with center: P = (P_0 + sum P_j') / n
				for (int j = 0; j < B; j++) acc[j] = p0[j];
				for (int k = 1; k < ns; k++) { const float* w = Wk[k].data(); for (int j = ja[k]; j <= jb[k]; j++) acc[j] += w[j]; }
				for (int j = 0; j < B; j++) acc[j] /= n[j];
				L20(acc.data(), &L[(size_t)i * B], B);
				continue;
			}
			// pyramid rules: u (pyramid_db) or gray (sdk_pyramid) of every subframe, base, horizontal part of the 0.08 mm area mean
			const double ox = offX ? offX[i] : 0.0, og = offG ? offG[i] : 0.0;
			const float uk = (float)(256.0 / kUDr), ox_f = (float)ox, gk = (float)(256.0 / dr), og_f = (float)og;
			for (int k = 0; k < ns; k++)
			{
				const float* p = k == 0 ? p0 : Wk[k].data();
				const int a = k == 0 ? 0 : ja[k], b = k == 0 ? B - 1 : jb[k];
				float* ur = urS.data();     // u / gray of the native pixels (0 outside the coverage)
				if (k > 0) { for (int j = 0; j < a; j++) ur[j] = 0.0f; for (int j = (std::max)(b + 1, 0); j < B; j++) ur[j] = 0.0f; }
				if (b >= a)
				{
					L20(p + a, lv.data() + a, b - a + 1);
					if (!sdk) SseU(ur, lv.data(), a, b, (float)kPivot, uk, ox_f, (float)kUXMin);
					else
						for (int j = a; j <= b; j++)
						{
							if (((j - a) & 3) == 0 && j + 3 <= b)
							{	// 22.12f: 4 pixels at once when none is near a rounding boundary (the same float operations as below)
								const __m128 y4 = _mm_add_ps(_mm_add_ps(_mm_set1_ps((float)kPivot), _mm_mul_ps(_mm_set1_ps(gk), _mm_add_ps(_mm_loadu_ps(&lv[j]), _mm_set1_ps(og_f)))), _mm_set1_ps(0.5f));
								const __m128i t4 = _mm_cvttps_epi32(y4);
								const __m128 tf = _mm_cvtepi32_ps(t4), fy = _mm_sub_ps(y4, tf);
								const __m128 nearB = _mm_and_ps(_mm_cmpgt_ps(y4, _mm_set1_ps(-2e-3f)),
									_mm_or_ps(_mm_cmplt_ps(fy, _mm_set1_ps(2e-3f)), _mm_cmpgt_ps(fy, _mm_set1_ps(1.0f - 2e-3f))));
								if (_mm_movemask_ps(nearB) == 0)
								{
									_mm_storeu_ps(&ur[j], _mm_min_ps(_mm_max_ps(tf, _mm_setzero_ps()), _mm_set1_ps(255.0f)));   // integers: clip of ti as float
									j += 3;
									continue;
								}
							}
							const float y = (float)kPivot + gk * (lv[j] + og_f) + 0.5f;     // gray = floor(y), clipped 0..255
							const int ti = (int)y;                                           // trunc: = floor for y >= 0; y < 0 -> 0 after the clip
							const float fy = y - (float)ti;
							if (y > -2e-3f && (fy < 2e-3f || fy > 1.0f - 2e-3f))
							{	// near a rounding boundary: the warp and the level in double, as the reference (compound.py warp: bilinear in
								// float64, result as float32, level correction in float64)
								double pd = p[j];
								if (k > 0)
								{
									const RowMap& m = m_maps[k][i];
									const int i0 = m.i0; const double fi = (std::max)(0.0, (std::min)(1.0, m.ci - i0));
									const double cj = u[j] + m.shift;
									int j0 = (int)floor(cj); j0 = (std::max)(0, (std::min)(j0, B - 2));
									const double fj = (std::max)(0.0, (std::min)(1.0, cj - j0));
									const float* P = sl[k]->P.data();
									pd = (double)(float)((double)P[(size_t)i0 * B + j0] * (1 - fi) * (1 - fj) + (double)P[(size_t)(i0 + 1) * B + j0] * fi * (1 - fj)
										+ (double)P[(size_t)i0 * B + j0 + 1] * (1 - fi) * fj + (double)P[(size_t)(i0 + 1) * B + j0 + 1] * fi * fj) * m.levd;
								}
								const double xd = kPivot + 256.0 / dr * (20.0 * log10(sqrt((std::max)(0.0, pd)) + fl) + og);
								ur[j] = (float)(std::max)(0.0, (std::min)(255.0, floor(xd + 0.5)));
							}
							else ur[j] = (float)(ti < 0 ? 0 : (ti > 255 ? 255 : ti));
						}
				}
				// base: sum e_k a_k / sum e_k (0 deg: e = 1); pyramid_db - of the intensities P_j', sdk - of the gray levels
				if (k == 0) { const float* a0 = sdk ? ur : p0; memcpy(num.data(), a0, (size_t)B * sizeof(float)); std::fill(den.begin(), den.end(), 1.0f); }
				else SseBase(num.data(), den.data(), Ek[k].data(), sdk ? ur : p, a, b);
				if (wNeed && k > 0 && own)
				{	// geometry images (coverage 0/1, edge weights) for the cached lo weights and lo coverage
					memcpy(&m_hc[k][(size_t)i * B], Vk[k].data(), (size_t)B * sizeof(float));
					memcpy(&m_hE[k][(size_t)i * B], Ek[k].data(), (size_t)B * sizeof(float));
				}
				// vertical part of the area sum: the row into the lo rows of the chunk that contain it (at most 2);
				// 22.12f: from the first lo row not yet ended (the earlier ones were skipped by "t >= N" anyway)
				for (int c = cFirst; c < c1; c++)
				{
					const int t = i - m_lzA[c];
					if (t < 0) break;
					if (t >= m_lzN[c]) continue;
					const float wz = m_lzW[m_lzO[c] + t];
					if (wz <= 0) continue;
					SseAxpy(&cs[k][(size_t)(c - c0) * B], ur, wz, B);
				}
			}
			if (own)
			{
				float* bs = &m_base[(size_t)i * B];
				SseDiv(acc.data(), num.data(), den.data(), B);
				if (sdk) memcpy(bs, acc.data(), (size_t)B * sizeof(float));
				else L20(acc.data(), bs, B);
			}
		}
		// horizontal taps of the lo rows of the chunk -> area sums m_loA (division by the coverage after the pass)
		for (int k = 0; k < ns && c1 > c0; k++)
			for (int c = c0; c < c1; c++)
			{
				const float* sp = &cs[k][(size_t)(c - c0) * B]; float* o = m_loA[k].Row(c);
				const float* iv = wNeed ? nullptr : m_loInv[k].Row(c);     // 1 / coverage (cached; first frame: after the pass)
				if (AciSimdAvx2On()) { AciAvx2::HTaps(sp, o, tj, tw, nx, T, iv); continue; }     // 24.12d
				for (int q = 0; q < nx; q++) { float v = 0; for (int t = 0; t < T; t++) v += tw[q * T + t] * sp[tj[q * T + t]]; o[q] = iv ? v * iv[q] : v; }
			}
	};
	if (!pyr) Par(S, [&](int r0, int r1) { job(r0, r1, r0, r1, 0, 0); });
	else
	{
		const int nz = m_loNz;
		Par(nz, [&](int c0, int c1)
		{
			if (c1 <= c0) return;
			const int o0 = c0 == 0 ? 0 : m_lzA[c0], o1 = c1 == nz ? S : m_lzA[c1];
			const int r1 = (std::min)(S, (std::max)(o1, m_lzA[c1 - 1] + m_lzN[c1 - 1]));
			job(o0, r1, o0, o1, c0, c1);
		});
	}
	tmark(0);
	if (!pyr)
	{
		m_msRule = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tA).count();
		return true;
	}
	// weights on the lo grid and their pyramids (geometry only: cached)
	if (wNeed)
	{
		m_loWt.resize(ns); m_WP.assign(ns, {});
		m_loWt[0].Set(m_loNz, nx); std::fill(m_loWt[0].d.begin(), m_loWt[0].d.end(), 1.0f);
		m_loC.resize(ns);
		for (int k = 1; k < ns; k++)
		{	// edge weights: mean over the cell (all pixels); coverage: sum w v
			LoSum(m_hE[k].data(), m_loWt[k]);
			for (int r = 0; r < m_loNz; r++) { float* w = m_loWt[k].Row(r); for (int q = 0; q < nx; q++) { const double cc = m_lzS[r] * m_lxS[q]; w[q] = cc > 0 ? (float)(w[q] / cc) : 0.0f; } }
			LoSum(m_hc[k].data(), m_loC[k]);
		}
		std::vector<std::pair<int, int>> sz; LevelSizes(m_loNz, nx, sz);
		for (int k = 0; k < ns; k++)
		{
			m_WP[k].resize(sz.size());
			m_WP[k][0] = m_loWt[k];
			for (size_t l = 1; l < sz.size(); l++) PyrReduce(m_WP[k][l - 1], m_WP[k][l]);
		}
		m_inv0.Set(m_loNz, nx);
		for (size_t o = 0; o < m_inv0.d.size(); o++) { double s = 0; for (int k = 0; k < ns; k++) s += m_loWt[k].d[o]; m_inv0.d[o] = s > 1e-6 ? (float)(1.0 / s) : 0.0f; }
		m_wpOk = true;
	}
	// lo images (0 deg: all valid), order of m_WP (sl order)
	if (wNeed)
	{	// 1 / coverage and the valid flags of the lo cells (geometry only: cached with m_WP); first frame: division here
		m_loInv.resize(ns);
		for (int k = 0; k < ns; k++)
		{
			m_loV[k].assign((size_t)m_loNz * nx, 0);
			m_loInv[k].Set(m_loNz, nx);
			for (int r = 0; r < m_loNz; r++)
			{
				float* a = m_loA[k].Row(r); float* iv = m_loInv[k].Row(r); uint8_t* v = &m_loV[k][(size_t)r * nx];
				const float* c = k > 0 ? m_loC[k].Row(r) : nullptr;
				for (int q = 0; q < nx; q++)
				{
					const double cc = c ? (double)c[q] : m_lzS[r] * m_lxS[q];
					iv[q] = cc > 0 ? (float)(1.0 / cc) : 0.0f; v[q] = cc > 0;
					a[q] *= iv[q];
				}
			}
		}
	}
	std::vector<Img*> subs(ns);
	for (int k = 0; k < ns; k++) subs[k] = &m_loA[k];
	tmark(1);
	if (sdk)
	{
		std::vector<std::vector<uint8_t>*> vals(ns); std::vector<int> keys(ns);
		for (int k = 0; k < ns; k++) { vals[k] = &m_loV[k]; keys[k] = sl[k]->key; }
		SdkGateApply(subs, vals, keys, 0);
	}
	else m_sgMean = 0;
	tmark(3);
	Fuse(subs, m_F, m_fill);
	for (size_t o = 0; o < m_F.d.size(); o++) m_F.d[o] -= m_fill.d[o];     // correction F - fill
	tmark(4);
	// output: correction bilinear on the native grid, added to the base
	const float* D = m_F.d.data();
	const int nz = m_loNz;
	Par(S, [&](int r0, int r1)
	{
		std::vector<float> c(B), tmp(B);
		for (int i = r0; i < r1; i++)
		{
			const int ia = m_upI0[i], ib = (std::min)(ia + 1, nz - 1); const float ti = m_upTi[i];
			const float* Da = D + (size_t)ia * nx; const float* Db = D + (size_t)ib * nx;
			if (AciSimdAvx2On()) AciAvx2::UpRow(c.data(), Da, Db, m_upJ0.data(), m_upTj.data(), ti, B, nx);     // 24.12d
			else
			for (int j = 0; j < B; j++)
			{
				const int a = m_upJ0[j], b = (std::min)(a + 1, nx - 1); const float tj2 = m_upTj[j];
				c[j] = (Da[a] * (1 - tj2) + Da[b] * tj2) * (1 - ti) + (Db[a] * (1 - tj2) + Db[b] * tj2) * ti;
			}
			float* Lr = &L[(size_t)i * B];
			const float* bs = &m_base[(size_t)i * B];
			if (sdk)
			{
				const double og = offG ? offG[i] : 0.0;
				const double det = m_p.pyrDetail;     // 22.12d Detail (1: as before, c * 1.0 exact)
				for (int j = 0; j < B; j++) { const double g = (std::max)(0.0, (std::min)(255.0, (double)bs[j] + c[j] * det)); Lr[j] = (float)((g - kPivot) * dr / 256.0 - og); }
				continue;
			}
			const float ku = (float)(kUDr / 256.0 * m_p.pyrDetail);
			if (AciSimdAvx2On()) AciAvx2::Madd(Lr, bs, c.data(), ku, B); else     // 24.12d
			for (int j = 0; j < B; j++) Lr[j] = bs[j] + c[j] * ku;
			if (blendNewest)
			{	// P_out = (1 - m) P_rule + m P_newest
				const float* mr = &m_mpix[(size_t)i * B]; const float* nw = &m_nwAll[(size_t)i * B];
				for (int j = 0; j < B; j++)
				{
					const float a = expf(Lr[j] * 0.11512925465f) - fl;     // 10^(L/20) - floor
					const float p = a > 0 ? a * a : 0.0f;
					tmp[j] = (1.0f - mr[j]) * p + mr[j] * nw[j];
				}
				L20(tmp.data(), Lr, B);
			}
		}
	});
	tmark(5);
	m_msRule = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tA).count();
	return true;
}

// =================================================================================================
// 22.12d motion compensation (TASK_artus_studio_compound_panel.md) = C:\rx\aci_chain\compound_mc.py (the same operations, double)
// =================================================================================================
namespace
{
	const int kBlk = 19, kBsr = 6;
	struct DI
	{
		int h = 0, w = 0; std::vector<double> d;
		void Set(int hh, int ww, double v = 0.0) { h = hh; w = ww; d.assign((size_t)hh * ww, v); }
		double* R(int y) { return d.data() + (size_t)y * w; }
		const double* R(int y) const { return d.data() + (size_t)y * w; }
		double at(int y, int x) const { return d[(size_t)y * w + x]; }
	};
	DI Wrap(const std::vector<double>& v, int h, int w) { DI a; a.h = h; a.w = w; a.d = v; return a; }
	int BoxR(double s) { return (int)floor((sqrt(4.0 * s * s + 1.0) - 1.0) / 2.0 + 0.5); }
	// sum over [i - r, i + r], zero outside, by prefix sums (= np.cumsum of the zero padded line: the same additions)
	// 22.12f (TASK_artus_studio_speed.md): the scratch images are thread_local and keep their memory - before every call allocated
	// 0.6 MB images anew (page faults of tens of MB per subframe). Same operations; o must not be a.
	void BoxSum(const DI& a, int r, int axis, DI& o)
	{
		if (r <= 0) { o = a; return; }
		DI& t = o; t.Set(a.h, a.w);
		if (axis == 1)
		{
			thread_local std::vector<double> c; c.resize(a.w + 1);
			for (int y = 0; y < a.h; y++)
			{
				const double* s = a.R(y); c[0] = 0.0;
				for (int x = 0; x < a.w; x++) c[x + 1] = c[x] + s[x];
				double* d = t.R(y);
				for (int x = 0; x < a.w; x++) d[x] = c[(std::min)(a.w, x + r + 1)] - c[(std::max)(0, x - r)];
			}
		}
		else
		{
			thread_local std::vector<double> c; c.assign((size_t)(a.h + 1) * a.w, 0.0);
			for (int y = 0; y < a.h; y++) { const double* s = a.R(y); const double* p = &c[(size_t)y * a.w]; double* q = &c[(size_t)(y + 1) * a.w]; for (int x = 0; x < a.w; x++) q[x] = p[x] + s[x]; }
			for (int y = 0; y < a.h; y++)
			{
				const double* hi = &c[(size_t)(std::min)(a.h, y + r + 1) * a.w]; const double* lo = &c[(size_t)(std::max)(0, y - r) * a.w];
				double* d = t.R(y);
				for (int x = 0; x < a.w; x++) d[x] = hi[x] - lo[x];
			}
		}
	}
	void G3(const DI& a, double s, DI& o)
	{
		const int r = BoxR(s);
		thread_local DI t, u;
		t = a;
		for (int ax = 0; ax < 2; ax++) for (int k = 0; k < 3; k++) { BoxSum(t, r, ax, u); std::swap(t, u); }
		o = t;
	}
	void NBlur(const DI& a, const std::vector<uint8_t>& v, double s, DI& o)
	{
		thread_local DI av, vv, num, den; av.Set(a.h, a.w); vv.Set(a.h, a.w);
		for (size_t k = 0; k < a.d.size(); k++) { const double f = v[k] ? 1.0 : 0.0; av.d[k] = a.d[k] * f; vv.d[k] = f; }
		G3(av, s, num); G3(vv, s, den);
		o.Set(a.h, a.w);
		for (size_t k = 0; k < a.d.size(); k++) o.d[k] = den.d[k] > 1e-9 ? num.d[k] / den.d[k] : 0.0;
	}
	void Band(const DI& a, const std::vector<uint8_t>& v, double s1, double s2, DI& o)
	{
		thread_local DI n1, n2; NBlur(a, v, s1, n1); NBlur(a, v, s2, n2);
		o.Set(a.h, a.w);
		for (size_t k = 0; k < a.d.size(); k++) o.d[k] = v[k] ? n1.d[k] - n2.d[k] : 0.0;
	}
	void BoxMean(const DI& a, int k, DI& o)
	{
		const int r = k / 2;
		thread_local DI s1, s, o1, n, one; one.Set(a.h, a.w, 1.0);
		BoxSum(a, r, 0, s1); BoxSum(s1, r, 1, s);
		BoxSum(one, r, 0, o1); BoxSum(o1, r, 1, n);
		o.Set(a.h, a.w);
		for (size_t q = 0; q < a.d.size(); q++) o.d[q] = s.d[q] / n.d[q];
	}
	void CorrBlk(const DI& a, const DI& b, int k, DI& c)
	{
		thread_local DI aa, bb, ab;
		aa = a; bb = b; ab = a;
		for (size_t q = 0; q < a.d.size(); q++) { aa.d[q] = a.d[q] * a.d[q]; bb.d[q] = b.d[q] * b.d[q]; ab.d[q] = a.d[q] * b.d[q]; }
		thread_local DI ma, mb, maa, mbb, mab; BoxMean(a, k, ma); BoxMean(b, k, mb); BoxMean(aa, k, maa); BoxMean(bb, k, mbb); BoxMean(ab, k, mab);
		c.Set(a.h, a.w);
		for (size_t q = 0; q < a.d.size(); q++)
		{
			const double va = maa.d[q] - ma.d[q] * ma.d[q], vb = mbb.d[q] - mb.d[q] * mb.d[q];
			c.d[q] = (mab.d[q] - ma.d[q] * mb.d[q]) / sqrt((std::max)(va * vb, 1e-3));
		}
	}
	void DownN(const DI& a, int n, DI& o)
	{
		const int h = a.h / n, w = a.w / n;
		o.Set(h, w);
		for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
		{
			double s = 0; for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) s += a.at(y * n + i, x * n + j);
			o.R(y)[x] = s / (n * n);
		}
	}
	double Parab(double l, double m, double r) { const double d = l - 2 * m + r; return d == 0 ? 0.0 : 0.5 * (l - r) / d; }
	struct Tpl { int z0 = 0, x0 = 0, th = 0, tw = 0; std::vector<double> T; double tt = 0; };
	Tpl MakeTpl(const DI& b, int z0, int x0, int th, int tw)
	{	// numpy slice b[z0:z0+th, x0:x0+tw] (truncated at the image end)
		Tpl t; t.z0 = z0; t.x0 = x0;
		t.th = (std::max)(0, (std::min)(th, b.h - z0)); t.tw = (std::max)(0, (std::min)(tw, b.w - x0));
		t.T.resize((size_t)t.th * t.tw);
		for (int i = 0; i < t.th; i++) for (int j = 0; j < t.tw; j++) { const double v = b.at(z0 + i, x0 + j); t.T[(size_t)i * t.tw + j] = v; t.tt += v * v; }
		return t;
	}
	// scores of compound_mc.py: mean over the templates of sum(T A_s) / sqrt(sum T^2 sum A_s^2), A zero outside; rows a of R in [a0, a1)
	void ScoreRows(const std::vector<Tpl>& Ts, const DI& A, int Rz, int Rx, int cz, int cx, std::vector<double>& R, int a0, int a1)
	{
		const int W = 2 * Rx + 1;
		for (int a = a0; a < a1; a++)
			for (int b = 0; b < W; b++)
			{
				const int sz = cz + a - Rz, sx = cx + b - Rx;
				double acc = 0.0;
				for (const Tpl& t : Ts)
				{
					if (t.tt <= 1e-12) continue;
					double num = 0, aa = 0;
					for (int i = 0; i < t.th; i++)
					{
						const int y = t.z0 + sz + i;
						if (y < 0 || y >= A.h) continue;
						const double* ar = A.R(y); const double* tr = &t.T[(size_t)i * t.tw];
						const int xa = t.x0 + sx;
						const int j0 = (std::max)(0, -xa), j1 = (std::min)(t.tw, A.w - xa);
						for (int j = j0; j < j1; j++) { const double v = ar[xa + j]; num += tr[j] * v; aa += v * v; }
					}
					const double den = sqrt(t.tt * aa);
					acc += den > 1e-12 ? num / den : 0.0;
				}
				R[(size_t)a * W + b] = acc;
			}
	}
	// 23.12: the same scores for the cells p = a * W + b in [p0, p1) (threads over the cells, not the rows: the tracking window has 9 rows)
	void ScoreCells(const std::vector<Tpl>& Ts, const DI& A, int Rz, int Rx, int cz, int cx, std::vector<double>& R, int p0, int p1)
	{
		const int W = 2 * Rx + 1;
		for (int p = p0; p < p1; p++)
		{
			const int a = p / W, b = p % W;
			const int sz = cz + a - Rz, sx = cx + b - Rx;
			double acc = 0.0;
			for (const Tpl& t : Ts)
			{
				if (t.tt <= 1e-12) continue;
				double num = 0, aa = 0;
				for (int i = 0; i < t.th; i++)
				{
					const int y = t.z0 + sz + i;
					if (y < 0 || y >= A.h) continue;
					const double* ar = A.R(y); const double* tr = &t.T[(size_t)i * t.tw];
					const int xa = t.x0 + sx;
					const int j0 = (std::max)(0, -xa), j1 = (std::min)(t.tw, A.w - xa);
					for (int j = j0; j < j1; j++) { const double v = ar[xa + j]; num += tr[j] * v; aa += v * v; }
				}
				const double den = sqrt(t.tt * aa);
				acc += den > 1e-12 ? num / den : 0.0;
			}
			R[(size_t)p] = acc;
		}
	}
	struct Pk { double sz = 0, sx = 0, v = 0; int iz = 0, ix = 0; bool inner = false; };
	Pk Peak(const std::vector<double>& R, int Rz, int Rx)
	{
		const int H = 2 * Rz + 1, W = 2 * Rx + 1;
		int bi = 0;
		for (int k = 1; k < H * W; k++) if (R[k] > R[bi]) bi = k;
		const int a = bi / W, b = bi % W;
		Pk p; p.v = R[bi];
		double dz_ = 0, dx_ = 0;
		if (a > 0 && a < H - 1) dz_ = Parab(R[(a - 1) * W + b], p.v, R[(a + 1) * W + b]);
		if (b > 0 && b < W - 1) dx_ = Parab(R[a * W + b - 1], p.v, R[a * W + b + 1]);
		p.iz = a - Rz; p.ix = b - Rx; p.sz = p.iz + dz_; p.sx = p.ix + dx_;
		p.inner = a > 0 && a < H - 1 && b > 0 && b < W - 1;
		return p;
	}
	void BilDI(const DI& img, const DI& fi, const DI& fj, DI& o)
	{	// bilinear sample, 0 outside [0, n-1] (compound_mc.py bil)
		const int S = img.h, B = img.w;
		o.Set(fi.h, fi.w);
		for (size_t k = 0; k < fi.d.size(); k++)
		{
			const double a_ = fi.d[k], b_ = fj.d[k];
			if (!(a_ >= 0 && a_ <= S - 1 && b_ >= 0 && b_ <= B - 1)) { o.d[k] = 0.0; continue; }
			const int i0 = (std::min)((int)a_, S - 2), j0 = (std::min)((int)b_, B - 2);     // 22.12f: a_, b_ >= 0, (int) = floor
			const double a = (std::min)(1.0, (std::max)(0.0, a_ - i0)), b = (std::min)(1.0, (std::max)(0.0, b_ - j0));
			o.d[k] = img.at(i0, j0) * (1 - a) * (1 - b) + img.at(i0 + 1, j0) * a * (1 - b) + img.at(i0, j0 + 1) * (1 - a) * b + img.at(i0 + 1, j0 + 1) * a * b;
		}
	}
	double Med(std::vector<double> v)
	{
		if (v.empty()) return 0.0;
		std::sort(v.begin(), v.end());
		const size_t n = v.size();
		return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
	}
	bool Solve4(double A[4][4], double b[4], double x[4])
	{
		int p[4] = { 0, 1, 2, 3 };
		for (int c = 0; c < 4; c++)
		{
			int m = c; for (int r = c + 1; r < 4; r++) if (fabs(A[r][c]) > fabs(A[m][c])) m = r;
			if (fabs(A[m][c]) < 1e-300) return false;
			if (m != c) { for (int k = 0; k < 4; k++) std::swap(A[m][k], A[c][k]); std::swap(b[m], b[c]); std::swap(p[m], p[c]); }
			for (int r = c + 1; r < 4; r++) { const double f = A[r][c] / A[c][c]; for (int k = c; k < 4; k++) A[r][k] -= f * A[c][k]; b[r] -= f * b[c]; }
		}
		for (int r = 3; r >= 0; r--) { double s = b[r]; for (int k = r + 1; k < 4; k++) s -= A[r][k] * x[k]; x[r] = s / A[r][r]; }
		return true;
	}
	inline double ModelEval(const double* p, double zn, double xn) { return p[0] + p[1] * zn + p[2] * zn * zn + p[3] * xn; }
}

// =================================================================================================
// 23.12 motion compensation "Tracking" v2 (TASK_artus_studio_tracking_fast.md) = C:\rx\aci_chain\compound_trk.py
// (the 22.12d version is in compound_mc.py and the git history)
// =================================================================================================
static const double kMcH2 = 0.32, kTrkX = 3.0, kTrkZ = 0.6, kConfirmRc = 0.6, kRefRc = 0.5, kRampHole = 3.0, kBlackDb = 3.0;
static const int kBsrTrack = 4, kBsrFull = 6;
static inline int RndI(double v) { return (int)floor(v + 0.5); }

void AciCompound::McModeChanged()
{	// motion_comp switched without a reset: the ordinary detector and the motion grid gate do not share state
	for (Slot& x : m_slots) { x.Lg.clear(); x.mcOk = false; x.mcPrev = false; x.ver = ++m_verCtr; }
	m_gM.clear(); m_ggOk = false; m_gateUse = false;
	m_est.ok = false; m_estLast.ok = false; m_estGood.ok = false; m_trkNb = kTrkNb; m_estThis = false; m_mcUsed = false; m_mcLastOk = false;
	TrkReset(); m_conState.clear();
}

void AciCompound::TrkReset()
{
	m_trkRun = 0; m_trkRunV = false; m_trkRunVx = m_trkRunVz = 0; m_trkEngaged = false;
	m_latConfOk = false; for (double& x : m_latConf) x = 0; m_latN = 0;
}

// 24.12c (TASK_artus_studio_tracking_contact.md, 2.1; C:\rx\aci_chain\contact.py): contact of the 16 lines of the subframe P (the compound
// grid: m_geo.S rows, dz, z0 = range of row 0). Line l = beam floor((l + 0.5) B / 16); 28 points at r = 6 + (k + 0.5) 0.5 mm, a point =
// 10 lg of the mean P over n = max(1, round(0.25 mm / dz)) samples from i_k - n / 2 (i_k = round((r - z0) / dz)) minus N(r); line = median.
// Without the noise profile or a depth < 20 mm: points 6 mm .. 0.6 depth, N = median over the lines of 10 lg of the mean P of the
// lowest 10 % of the samples; fewer than 4 points - not measurable (all lines in contact). Hysteresis per angle: > on - in, < off - out.
void AciCompound::ContactUpdate(int key, const std::vector<float>& P, unsigned& lines)
{
	const int S = m_geo.S, B = m_geo.B, NL = kContactLines;
	const double dz = m_geo.dz, z0 = m_geo.z0;
	const int n = (std::max)(1, (int)floor(kConAvgMm / dz + 0.5));
	const double rlast = z0 + (S - 1) * dz;
	int beams[kContactLines];
	for (int l = 0; l < NL; l++) beams[l] = (int)floor((l + 0.5) * B / NL);
	double rk[kConPts * 4]; double Nk[kConPts * 4]; int npt = 0;
	m_conProf = false;
	if (NoiseOn() && rlast >= kConR1)
	{
		npt = kConPts;
		for (int k = 0; k < npt; k++) { rk[k] = kConR0 + (k + 0.5) * kConPtMm; Nk[k] = NoiseAt(rk[k]); }
		m_conProf = true;
	}
	else
	{
		const double r1 = 0.6 * rlast;
		npt = (int)floor((r1 - kConR0) / kConPtMm + 1e-9);
		if (npt > kConPts * 4) npt = kConPts * 4;
		if (npt >= 4)
		{
			const int nb = (std::max)(1, (int)floor(0.1 * S));
			std::vector<double> lv(NL);
			for (int l = 0; l < NL; l++)
			{
				double s = 0; for (int i = S - nb; i < S; i++) s += (double)P[(size_t)i * B + beams[l]];
				lv[l] = 10.0 * log10((std::max)(s / nb, 1e-30));
			}
			std::sort(lv.begin(), lv.end());
			const double med = 0.5 * (lv[NL / 2 - 1] + lv[NL / 2]);
			for (int k = 0; k < npt; k++) { rk[k] = kConR0 + (k + 0.5) * kConPtMm; Nk[k] = med; }
		}
	}
	unsigned st = 0xFFFFu;
	if (npt < 4)
	{
		m_conMeas = false; m_conMed = -999;
	}
	else
	{
		m_conMeas = true;
		unsigned prev = 0;
		bool found = false;
		for (auto& c : m_conState) if (c.first == key) { prev = c.second; found = true; }
		(void)found;
		double lm[kContactLines];
		std::vector<double> v(npt);
		for (int l = 0; l < NL; l++)
		{
			const int j = beams[l];
			for (int k = 0; k < npt; k++)
			{
				const int i = (int)floor((rk[k] - z0) / dz + 0.5);
				const int a = (std::max)(0, i - n / 2), b = (std::min)(S, a + n);
				if (b <= a) { v[k] = -1e9; continue; }
				double s = 0; for (int q = a; q < b; q++) s += (double)P[(size_t)q * B + j];
				v[k] = 10.0 * log10((std::max)(s / (b - a), 1e-30)) - Nk[k];
			}
			std::vector<double> w(v); std::sort(w.begin(), w.end());
			lm[l] = (npt & 1) ? w[npt / 2] : 0.5 * (w[npt / 2 - 1] + w[npt / 2]);
		}
		st = prev;
		for (int l = 0; l < NL; l++)
		{
			if (lm[l] > m_p.contactOnDb) st |= 1u << l;
			if (lm[l] < m_p.contactOffDb) st &= ~(1u << l);
		}
		std::vector<double> w(lm, lm + NL); std::sort(w.begin(), w.end());
		m_conMed = 0.5 * (w[NL / 2 - 1] + w[NL / 2]);
	}
	bool put = false;
	for (auto& c : m_conState) if (c.first == key) { c.second = st; put = true; }
	if (!put) m_conState.push_back({ key, st });
	lines = st;
	m_conMask = st;
	int cnt = 0; for (int l = 0; l < NL; l++) cnt += (st >> l) & 1u;
	m_conN = cnt;
}

void AciCompound::McGridPrep(int S, int B, double dz, double step, double z0)
{
	step = fabs(step);
	if (m_mgNz > 0 && S == m_mgS && B == m_mgB && dz == m_mgDz && step == m_mgStep && z0 == m_mgZ0) return;
	m_mgS = S; m_mgB = B; m_mgDz = dz; m_mgStep = step; m_mgZ0 = z0;
	const double h = kMcH;
	m_mgNz = (std::max)(1, (int)floor(S * dz / h + 1e-6)); m_mgNx = (std::max)(1, (int)floor(B * step / h + 1e-6));
	auto ov = [&](int n, double p, int nl, std::vector<int>& A, std::vector<int>& N, std::vector<int>& O, std::vector<double>& W, std::vector<double>& Sm)
	{	// compound_rules.py LoGrid._ov
		A.resize(nl); N.resize(nl); O.resize(nl); Sm.resize(nl); W.clear();
		for (int k = 0; k < nl; k++)
		{
			const double a = k * h / p, b = (k + 1) * h / p;
			const int i0 = (int)floor(a), i1 = (std::min)((int)ceil(b), n);
			A[k] = i0; O[k] = (int)W.size(); N[k] = (std::max)(0, i1 - i0);
			double s = 0;
			for (int i = i0; i < i1; i++) { const double o = (std::min)(b, (double)i + 1) - (std::max)(a, (double)i); const double oo = o > 0 ? o : 0.0; W.push_back(oo); s += oo; }
			Sm[k] = s;
		}
	};
	ov(S, dz, m_mgNz, m_mzA, m_mzN, m_mzO, m_mzW, m_mzS);
	ov(B, step, m_mgNx, m_mxA, m_mxN, m_mxO, m_mxW, m_mxS);
	auto up = [&](int n, double p, int nl, double hh, std::vector<int>& I0, std::vector<double>& T)
	{	// compound_rules.py bilin_up maps: f = clip((i + 0.5) p / hh - 0.5, 0, nl - 1), i0 = min(floor f, nl - 2)
		I0.resize(n); T.resize(n);
		for (int i = 0; i < n; i++)
		{
			const double f = (std::max)(0.0, (std::min)((double)(nl - 1), (i + 0.5) * p / hh - 0.5));
			const int i0 = (std::max)(0, (std::min)((int)floor(f), nl - 2));
			I0[i] = i0; T[i] = f - i0;
		}
	};
	up(S, dz, m_mgNz, h, m_muI0, m_muTi);
	up(B, step, m_mgNx, h, m_muJ0, m_muTj);
	m_mg2Nz = m_mgNz / 2; m_mg2Nx = m_mgNx / 2;
	up(S, dz, (std::max)(1, m_mg2Nz), kMcH2, m_mu2I0, m_mu2Ti);
	up(B, step, (std::max)(1, m_mg2Nx), kMcH2, m_mu2J0, m_mu2Tj);
	m_mgNoise.assign(m_mgNz, -1e9);
	if (NoiseOn()) for (int k = 0; k < m_mgNz; k++) m_mgNoise[k] = NoiseAt(z0 + (k + 0.5) * h - dz / 2);
	for (Slot& s : m_slots) { s.mcOk = false; s.mcPrev = false; s.ver = ++m_verCtr; }
	m_est.ok = false; m_estLast.ok = false; m_estGood.ok = false; m_trkNb = kTrkNb;
	TrkReset();     // 24.12c
}

// motion images of a slot on the 0 deg motion grid (compound_trk.py prep): Pd = area mean of P over the cells on the own grid of the
// subframe; steered: bilinear in Pd at the cell centre mapped by the geometry, level correction at the cell depth
void AciCompound::McPrepSlot(Slot& s)
{
	s.ver = ++m_verCtr;     // 24.12 (4.6)
	const int B = m_geo.B, nz = m_mgNz, nx = m_mgNx;
	const double h = kMcH, dz = m_geo.dz, z0 = m_geo.z0;
	const Slot* ref = nullptr;
	for (const Slot& x : m_slots) if (x.key == 0) { ref = &x; break; }
	if (!ref) return;
	DI Pd; Pd.Set(nz, nx);
	const float* P = s.P.data();
	Par(nz, [&](int k0, int k1)
	{
		std::vector<double> rs(B);
		for (int kk = k0; kk < k1; kk++)
		{
			std::fill(rs.begin(), rs.end(), 0.0);
			for (int t = 0; t < m_mzN[kk]; t++)
			{
				const double wz = m_mzW[m_mzO[kk] + t];
				if (wz <= 0) continue;
				const float* a = P + (size_t)(m_mzA[kk] + t) * B;
				for (int j = 0; j < B; j++) rs[j] += wz * a[j];
			}
			double* o = Pd.R(kk);
			for (int q = 0; q < nx; q++)
			{
				double ss = 0;
				for (int t = 0; t < m_mxN[q]; t++) ss += m_mxW[m_mxO[q] + t] * rs[m_mxA[q] + t];
				o[q] = ss / (m_mzS[kk] * m_mxS[q]);
			}
		}
	});
	DI Pm; std::vector<uint8_t> vm((size_t)nz * nx, 1);
	if (s.key == 0) Pm = Pd;
	else
	{
		Pm.Set(nz, nx);
		const bool corr = m_p.geom == ACI_COMP_CORRECTED;
		const bool freqOk = m_freqHz > 0 && fabs(m_freqHz - m_p.offsetsFreqHz) < 1000.0;
		bool found = false; const double dOff = OffsetFor(s.key / 10.0, found);
		const bool cal = corr && freqOk && found;
		const double d = cal ? dOff : 0.0;
		const double th = s.th, ct = cos(th), tt = tan(th), st = sin(th);
		const double bxk0 = s.bx[0], stk = (s.bx[B - 1] - s.bx[0]) / (B - 1), ast = fabs(stk);
		const double bx00 = ref->bx[0], step0 = m_mgStep;
		Par(nz, [&](int k0, int k1)
		{
			for (int k = k0; k < k1; k++)
			{
				const double Z = z0 + (k + 0.5) * h - dz / 2;
				const double r = corr ? Z / ct : Z;
				const double ci = (r - z0) / dz;
				const double fa = (ci + 0.5) * dz / h - 0.5;
				const double lev = cal ? pow(10.0, (m_p.a0 + m_p.a1 * Z) / 10.0) : 1.0;
				double* o = Pm.R(k); uint8_t* v = &vm[(size_t)k * nx];
				for (int q = 0; q < nx; q++)
				{
					const double X = bx00 + (q + 0.5) * h - step0 / 2;
					const double xo = corr ? X - Z * tt + d : X - Z * st;
					const double cj = (xo - bxk0) / stk;
					const double fb = (cj + 0.5) * ast / h - 0.5;
					const bool ok = fa >= 0 && fa <= nz - 1 && fb >= 0 && fb <= nx - 1;
					v[q] = ok;
					if (!ok) { o[q] = 0.0; continue; }
					const int i0 = (std::min)((int)fa, nz - 2), j0 = (std::min)((int)fb, nx - 2);
					const double a = (std::min)(1.0, (std::max)(0.0, fa - i0)), b = (std::min)(1.0, (std::max)(0.0, fb - j0));
					o[q] = (Pd.at(i0, j0) * (1 - a) * (1 - b) + Pd.at(i0 + 1, j0) * a * (1 - b) + Pd.at(i0, j0 + 1) * (1 - a) * b + Pd.at(i0 + 1, j0 + 1) * a * b) * lev;
				}
			}
		});
	}
	// 24.12c (compound_trk.py prep): cells of the lines not in contact are not covered (line = floor(round(cj) * 16 / B), cj - beam of the
	// cell centre in the subframe's own beams)
	s.cmk.clear();
	if ((s.cl & 0xFFFFu) != 0xFFFFu)
	{
		s.cmk.assign((size_t)nz * nx, 1);
		const bool corr = m_p.geom == ACI_COMP_CORRECTED;
		double d = 0, th = 0, bxk0 = 0, stk = 1;
		if (s.key != 0)
		{
			const bool freqOk = m_freqHz > 0 && fabs(m_freqHz - m_p.offsetsFreqHz) < 1000.0;
			bool found = false; const double dOff = OffsetFor(s.key / 10.0, found);
			d = (corr && freqOk && found) ? dOff : 0.0;
			th = s.th; bxk0 = s.bx[0]; stk = (s.bx[B - 1] - s.bx[0]) / (B - 1);
		}
		const double tt = tan(th), st = sin(th), bx00 = ref->bx[0], step0 = m_mgStep;
		for (int k = 0; k < nz; k++)
		{
			const double Z = z0 + (k + 0.5) * h - dz / 2;
			for (int q = 0; q < nx; q++)
			{
				double cj;
				if (s.key == 0) cj = ((q + 0.5) * h - step0 / 2) / step0;
				else
				{
					const double X = bx00 + (q + 0.5) * h - step0 / 2;
					const double xo = corr ? X - Z * tt + d : X - Z * st;
					cj = (xo - bxk0) / stk;
				}
				int jb = (int)floor(cj + 0.5); jb = (std::max)(0, (std::min)(B - 1, jb));
				const int ln = jb * kContactLines / B;
				if (!((s.cl >> ln) & 1u)) { const size_t o = (size_t)k * nx + q; vm[o] = 0; Pm.d[o] = 0.0; s.cmk[o] = 0; }
			}
		}
	}
	DI Lm; Lm.Set(nz, nx);
	for (size_t q = 0; q < Lm.d.size(); q++) Lm.d[q] = vm[q] ? 10.0 * log10(Pm.d[q] + 1.0) : 0.0;
	// b2 = band(Lm, vm, 2, 14) (compound_mc.py band = Band): the four Gaussians in parallel, the same operations
	DI b2, b2h;
	{
		DI av, vv; av.Set(nz, nx); vv.Set(nz, nx);
		for (size_t k = 0; k < Lm.d.size(); k++) { const double f = vm[k] ? 1.0 : 0.0; av.d[k] = Lm.d[k] * f; vv.d[k] = f; }
		DI gs[4];
		Par(4, [&](int q0, int q1) { for (int q = q0; q < q1; q++) G3((q & 1) ? vv : av, q < 2 ? 2.0 : 14.0, gs[q]); });
		b2.Set(nz, nx);
		for (size_t k = 0; k < Lm.d.size(); k++)
		{
			const double n1 = gs[1].d[k] > 1e-9 ? gs[0].d[k] / gs[1].d[k] : 0.0, n2 = gs[3].d[k] > 1e-9 ? gs[2].d[k] / gs[3].d[k] : 0.0;
			b2.d[k] = vm[k] ? n1 - n2 : 0.0;
		}
	}
	DownN(b2, 2, b2h);
	s.b2.swap(b2.d); s.b2h.swap(b2h.d); s.Lm.swap(Lm.d); s.Pm.swap(Pm.d); s.vm.swap(vm);
	s.mcOk = true;
}

namespace
{
	// compound_trk.py ref_match2: displacement (mm) of N relative to A on the 0.32 mm grid, rows 2..20 mm of N, +-4 mm lateral,
	// +-1 mm axial, exhaustive
	void RefMatch2(const DI& A, const DI& N, double& rx, double& rz, double& rc)
	{
		const double h = kMcH2;
		const int nz = N.h, nx = N.w;
		const int X = (int)(4 / h), Z = (int)(1 / h);
		const int z0 = (std::max)((int)(2 / h), Z), z1 = (std::min)((int)(20 / h), nz - Z);
		std::vector<Tpl> Tf(1, MakeTpl(N, z0, X, z1 - z0, nx - 2 * X));
		std::vector<double> R((size_t)(2 * Z + 1) * (2 * X + 1));
		ScoreRows(Tf, A, Z, X, 0, 0, R, 0, 2 * Z + 1);
		const Pk p = Peak(R, Z, X);
		rx = -p.sx * h; rz = -p.sz * h; rc = p.v;
	}
}

// b2h of a slot moved by the displacement model (Kx, Kz) + (rx, rz) on the 0.32 mm grid (compound_trk.py moved_b2h)
void AciCompound::McMoved2(const Slot& s, const double* Kx, const double* Kz, double rx, double rz, bool ramp, std::vector<double>& o) const
{
	const int nz2 = m_mg2Nz, nx2 = m_mg2Nx;
	const double h = kMcH, dz = m_geo.dz, Zn = m_mgNz * h, Xn = m_mgNx * h;
	o.assign((size_t)nz2 * nx2, 0.0);
	const double* b = s.b2h.data();
	for (int a = 0; a < nz2; a++)
	{
		const double zc = (a + 0.5) * kMcH2 - dz / 2, zn = zc / Zn * 2 - 1;
		const double rm = ramp ? (std::min)(1.0, (std::max)(0.0, (m_geo.z0 + zc - kTop0) / (kTop1 - kTop0))) : 1.0;
		const double ax = Kx[0] + Kx[1] * zn + Kx[2] * zn * zn + rx, az = Kz[0] + Kz[1] * zn + Kz[2] * zn * zn + rz;
		for (int q = 0; q < nx2; q++)
		{
			const double xn = ((q + 0.5) * kMcH2 - m_mgStep / 2) / Xn * 2 - 1;
			const double Dx = (ax + Kx[3] * xn) * rm, Dz = (az + Kz[3] * xn) * rm;
			const double fa = a - Dz / kMcH2, fb = q - Dx / kMcH2;
			if (!(fa >= 0 && fa <= nz2 - 1 && fb >= 0 && fb <= nx2 - 1)) continue;
			const int i0 = (std::min)((int)fa, nz2 - 2), j0 = (std::min)((int)fb, nx2 - 2);
			const double u = (std::min)(1.0, (std::max)(0.0, fa - i0)), w = (std::min)(1.0, (std::max)(0.0, fb - j0));
			const double* r0 = b + (size_t)i0 * nx2 + j0; const double* r1 = r0 + nx2;
			o[(size_t)a * nx2 + q] = r0[0] * (1 - u) * (1 - w) + r1[0] * u * (1 - w) + r0[1] * (1 - u) * w + r1[1] * u * w;
		}
	}
}

// same-angle estimate (compound_trk.py estimate) of the new subframe s against its previous one (b2): tracking around the
// prediction from the last accepted estimate, else the full search with confirmation; blocks, model fit, speed, acceleration
void AciCompound::McEstimate(const Slot& s, long long t, McEst& e)
{
	const int nz = m_mgNz, nx = m_mgNx;
	const double h = kMcH;
	const DI bn = Wrap(s.b2, nz, nx), bp = Wrap(s.b2p, nz, nx);
	const double Zn = nz * h, Xn = nx * h;
	const int th = (int)(8 / h), tw = (int)(12 / h);
	const int zs[3] = { (int)(2 / h), (int)(8 / h), (int)(14 / h) };
	int xs[5]; for (int k = 0; k < 5; k++) xs[k] = (int)(k * (nx - tw) / 4.0);
	// 24.12c (compound_trk.py tpl_pos): with lines out of contact only the templates with >= 50 % of their cells in contact lines
	std::vector<std::pair<int, int>> pos;
	for (int z0 : zs) for (int x0 : xs)
	{
		if (!s.cmk.empty())
		{
			const int z1 = (std::min)(nz, z0 + th), x1 = (std::min)(nx, x0 + tw);
			long long c = 0, a = 0;
			for (int i = z0; i < z1; i++) for (int j = x0; j < x1; j++) { c += s.cmk[(size_t)i * nx + j]; a++; }
			if (a == 0 || (double)c / a < kTplContact - 1e-12) continue;
		}
		pos.push_back({ z0, x0 });
	}
	std::vector<Tpl> Tf;
	for (const auto& p : pos) Tf.push_back(MakeTpl(bn, p.first, p.second, th, tw));
	const double dt = (t - s.tp) / 1e6;
	e.ntpl = (int)pos.size();
	if (pos.empty())
	{	// no template in contact lines: not accepted
		e = McEst(); e.key = s.key; e.dt = dt; e.tc = t / 1e6 - dt / 2; e.ok = false; e.latObs = false; e.mode = 0; e.rc = -1; e.corr = 0;
		return;
	}
	int gz = 0, gx = 0, bsr = kBsrFull;
	bool ok = false;
	if (m_estLast.ok)
	{	// tracking: prediction D = V dt + A dt (tm - tc), mean of the model over the template centres; window +-3 mm, +-0.6 mm
		const McEst& el = m_estLast;
		const double tm = 0.5 * (t + s.tp) / 1e6;
		double kx[4], kz[4];
		for (int a = 0; a < 4; a++) { kx[a] = el.px[a] / el.dt * dt + el.ax[a] * dt * (tm - el.tc); kz[a] = el.pz[a] / el.dt * dt + el.az[a] * dt * (tm - el.tc); }
		double sx_ = 0, sz_ = 0; int nt = 0;
		for (int z0 : zs) for (int x0 : xs)
		{
			const double zn = ((z0 + 0.5 * th) * h) / Zn * 2 - 1, xn = ((x0 + 0.5 * tw) * h) / Xn * 2 - 1;
			sx_ += ModelEval(kx, zn, xn); sz_ += ModelEval(kz, zn, xn); nt++;
		}
		const double pdx = sx_ / nt, pdz = sz_ / nt;
		const int Rx = RndI(kTrkX / h), Rz = RndI(kTrkZ / h);
		const int cz = RndI(-pdz / h), cx = RndI(-pdx / h);
		std::vector<double> R((size_t)(2 * Rz + 1) * (2 * Rx + 1));
		Par((int)R.size(), [&](int p0, int p1) { ScoreCells(Tf, bp, Rz, Rx, cz, cx, R, p0, p1); });
		for (double& x : R) x /= (double)(std::max)((size_t)1, Tf.size());
		const Pk p = Peak(R, Rz, Rx);
		e.gdx = -(p.sx + cx) * h; e.gdz = -(p.sz + cz) * h; e.corr = p.v;
		gz = cz + p.iz; gx = cx + p.ix;
		e.mode = 1; bsr = kBsrTrack;
		ok = e.corr >= m_p.mcMinCorrTrack && p.inner;
	}
	else
	{	// full search (compound_mc.py global_shift on b2): coarse on the 0.64 mm grid, +-4 points on 0.16 mm
		const int Rx = (int)floor(m_p.mcSearchMm / h + 0.5), Rz = (int)floor(m_p.mcSearchMm / 4 / h + 0.5);
		const int q = 4;
		DI bn4, bp4; DownN(bn, q, bn4); DownN(bp, q, bp4);
		std::vector<Tpl> Tc;
		for (const auto& p : pos) Tc.push_back(MakeTpl(bn4, p.first / q, p.second / q, th / q, tw / q));
		const int Rzc = (Rz + q - 1) / q, Rxc = (Rx + q - 1) / q;
		std::vector<double> Rc((size_t)(2 * Rzc + 1) * (2 * Rxc + 1));
		Par((int)Rc.size(), [&](int p0, int p1) { ScoreCells(Tc, bp4, Rzc, Rxc, 0, 0, Rc, p0, p1); });
		for (double& x : Rc) x /= (double)(std::max)((size_t)1, Tc.size());
		const Pk pc = Peak(Rc, Rzc, Rxc);
		const int cz = (std::max)(-Rz, (std::min)(Rz, pc.iz * q)), cx = (std::max)(-Rx, (std::min)(Rx, pc.ix * q));
		std::vector<double> Rf(81);
		Par(81, [&](int p0, int p1) { ScoreCells(Tf, bp, 4, 4, cz, cx, Rf, p0, p1); });
		for (double& x : Rf) x /= (double)(std::max)((size_t)1, Tf.size());
		const Pk pf = Peak(Rf, 4, 4);
		e.gdx = -(pf.sx + cx) * h; e.gdz = -(pf.sz + cz) * h; e.corr = pf.v;
		gz = cz + pf.iz; gx = cx + pf.ix;
		e.mode = 2; bsr = kBsrFull;
		ok = e.corr >= m_p.mcMinCorrFull;
	}
	{	// 24.12c (compound_trk.py curvature): scores at (gz, gx), (gz, gx -+ 3), (gz -+ 3, gx) with the same templates;
		// kx = R0 - (R(gz, gx-3) + R(gz, gx+3)) / 2, kz the same axially; lateral observable if kx >= 0.08 kz and kx >= 0.010
		const int K = kLagK, W = 2 * K + 1;
		std::vector<double> Rl(W, 0.0), Ra(W, 0.0);
		const int cellsL[3] = { 0, K, 2 * K }, cellsA[2] = { 0, 2 * K };
		Par(5, [&](int u0, int u1)
		{
			for (int u = u0; u < u1; u++)
			{
				if (u < 3) ScoreCells(Tf, bp, 0, K, gz, gx, Rl, cellsL[u], cellsL[u] + 1);
				else ScoreCells(Tf, bp, K, 0, gz, gx, Ra, cellsA[u - 3], cellsA[u - 3] + 1);
			}
		});
		const double nT = (double)(std::max)((size_t)1, Tf.size());
		const double R0 = Rl[K] / nT;
		e.kx = R0 - 0.5 * (Rl[0] / nT + Rl[2 * K] / nT);
		e.kz = R0 - 0.5 * (Ra[0] / nT + Ra[2 * K] / nT);
		e.latObs = e.kx >= kKxMin * e.kz && e.kx >= kKxAbs;
	}
	// local blocks 19 x 19 around the integer global peak (compound_trk.py local_field)
	const int r = kBlk / 2;
	std::vector<int> csz, csx;
	for (int k = r; k < nz - r; k += kBlk) csz.push_back(k);
	for (int k = r; k < nx - r; k += kBlk) csx.push_back(k);
	const int nb = (int)(csz.size() * csx.size());
	std::vector<double> bz(nb), bxx(nb), bdx(nb, 0.0), bdz(nb, 0.0), bw(nb, 0.0);
	const std::vector<uint8_t>& vmn = s.vm; const std::vector<uint8_t>& vmp = s.vmp;
	Par(nb, [&](int o0, int o1)
	{
		std::vector<double> R((size_t)(2 * bsr + 1) * (2 * bsr + 1));
		for (int o = o0; o < o1; o++)
		{
			const int kz = csz[o / csx.size()], kx = csx[o % csx.size()];
			bz[o] = (kz + 0.5) * h; bxx[o] = (kx + 0.5) * h;
			bool ins = true;
			for (int i = kz - r; i <= kz + r && ins; i++) for (int j = kx - r; j <= kx + r; j++) if (!vmn[(size_t)i * nx + j]) { ins = false; break; }
			const int az = kz + gz - r - bsr, ax = kx + gx - r - bsr, L_ = kBlk + 2 * bsr;
			for (int i = az; i < az + L_ && ins; i++) for (int j = ax; j < ax + L_; j++)
				if (i < 0 || i >= nz || j < 0 || j >= nx || !vmp[(size_t)i * nx + j]) { ins = false; break; }
			const bool snr = s.Lm[(size_t)kz * nx + kx] - m_mgNoise[kz] > 10.0;
			if (!ins || !snr) continue;
			std::vector<Tpl> one(1, MakeTpl(bn, kz - r, kx - r, kBlk, kBlk));
			if (one[0].tt <= 1e-12) continue;
			ScoreRows(one, bp, bsr, bsr, gz, gx, R, 0, 2 * bsr + 1);
			const Pk p = Peak(R, bsr, bsr);
			if (!p.inner) continue;
			bw[o] = std::pow((std::min)(1.0, (std::max)(0.0, p.v)), 2.0);
			bdx[o] = -(p.sx + gx) * h; bdz[o] = -(p.sz + gz) * h;
		}
	});
	// robust fit (compound_mc.py fit_model)
	double wsum = 0; for (double w : bw) wsum += w;
	double px[4] = { e.gdx, 0, 0, 0 }, pz[4] = { e.gdz, 0, 0, 0 };
	if (nb > 0 && wsum > 0)
	{
		const double rg[4] = { 1e-3 * nb, .02 * nb, .05 * nb, .02 * nb };
		for (int ci = 0; ci < 2; ci++)
		{
			const std::vector<double>& y = ci == 0 ? bdx : bdz;
			const double g0 = ci == 0 ? e.gdx : e.gdz;
			double pc4[4] = { g0, 0, 0, 0 };
			for (int it = 0; it < 6; it++)
			{
				const double lim = it < 2 ? 0.96 : 0.32;
				double A[4][4] = { { 0 } }, b[4] = { 0, 0, 0, 0 };
				for (int o = 0; o < nb; o++)
				{
					const double zn = bz[o] / Zn * 2 - 1, xn = bxx[o] / Xn * 2 - 1;
					const double bb[4] = { 1.0, zn, zn * zn, xn };
					const double res = y[o] - ModelEval(pc4, zn, xn);
					const double tq = 1 + (res / lim) * (res / lim);
					const double rw = bw[o] / (tq * tq);
					for (int a = 0; a < 4; a++) { for (int c = 0; c < 4; c++) A[a][c] += bb[a] * rw * bb[c]; b[a] += bb[a] * rw * (y[o] - g0); }
				}
				for (int a = 0; a < 4; a++) A[a][a] += rg[a];
				double x[4];
				if (!Solve4(A, b, x)) break;
				pc4[0] = x[0] + g0; pc4[1] = x[1]; pc4[2] = x[2]; pc4[3] = x[3];
			}
			for (int a = 0; a < 4; a++) (ci == 0 ? px : pz)[a] = pc4[a];
		}
	}
	if (!e.latObs)
	{	// 24.12c: lateral not observable - the lateral model of the last observable accepted estimate (velocity) decaying to 0 over 5 subframes
		const double f = (std::max)(0.0, 1.0 - (m_latN + 1) / (double)kLatDecay);
		for (int a = 0; a < 4; a++) px[a] = m_latConfOk ? m_latConf[a] * dt * f : 0.0;
	}
	e.dt = dt;
	if (nb > 0)
	{
		std::vector<double> sp(nb);
		for (int o = 0; o < nb; o++) { const double zn = bz[o] / Zn * 2 - 1, xn = bxx[o] / Xn * 2 - 1; sp[o] = hypot(ModelEval(px, zn, xn), ModelEval(pz, zn, xn)); }
		e.s = Med(sp);
	}
	else e.s = hypot(e.gdx, e.gdz);
	for (int a = 0; a < 4; a++) { e.px[a] = px[a]; e.pz[a] = pz[a]; e.ax[a] = 0; e.az[a] = 0; }
	e.nblk = 0; for (double w : bw) e.nblk += w > 0;
	e.key = s.key;
	e.tc = t / 1e6 - dt / 2;
	e.rc = -1;
	if (ok && e.mode == 2)
	{	// confirmation: the newest other-angle subframe moved by the new velocity registers to the new subframe (rc >= 0.6)
		const Slot* qs = nullptr;
		for (const Slot& x : m_slots) if (x.key != s.key && x.mcOk && x.t < t && (!qs || x.t > qs->t)) qs = &x;
		if (qs)
		{
			const double age = (t - qs->t) / 1e6;
			double kx[4], kz[4]; for (int a = 0; a < 4; a++) { kx[a] = px[a] / dt * age; kz[a] = pz[a] / dt * age; }
			DI A; A.h = m_mg2Nz; A.w = m_mg2Nx; McMoved2(*qs, kx, kz, 0.0, 0.0, false, A.d);
			const DI N = Wrap(s.b2h, m_mg2Nz, m_mg2Nx);
			double rx, rz, rc; RefMatch2(A, N, rx, rz, rc);
			e.rc = rc;
			ok = rc >= kConfirmRc;
		}
		else ok = false;
	}
	if (ok && m_estLast.ok && e.tc - m_estLast.tc >= 0.012 && e.tc - m_estLast.tc <= 0.2)
	{
		const double dtc = e.tc - m_estLast.tc;
		for (int a = 0; a < 4; a++)
		{
			e.ax[a] = e.latObs ? (px[a] / dt - m_estLast.px[a] / m_estLast.dt) / dtc : 0.0;     // 24.12c: lateral 0 when not observable
			e.az[a] = (pz[a] / dt - m_estLast.pz[a] / m_estLast.dt) / dtc;
		}
	}
	e.ok = ok;
}

// motion gate on the motion grid while the compensation is not available (compound_trk.py GridGate.update): block correlation of Lm
// and the previous Lm of the angle over the motion cells of the 2 mm blocks of the 0 deg grid where both are covered; noise -> stationary,
// fill, Gaussian, release as compound_motion.py; the map m_gM is that of the ordinary gate (CalcRules uses it)
void AciCompound::McGate(const Slot& s)
{
	const int S = m_geo.S, B = m_geo.B, nz = m_mgNz, nx = m_mgNx;
	const double dz = m_geo.dz, h = kMcH, step0 = m_mgStep;
	if (s.Lmp.size() != (size_t)nz * nx || s.vmp.size() != (size_t)nz * nx) return;
	GateGridFor(S, B, dz, step0, m_gg);
	const GateGrid& g = m_gg;
	const int nbz = g.nbz, nbx = g.nbx, nb = nbz * nbx;
	if ((int)m_gM.size() != nb) m_gM.assign(nb, 0.0);
	m_ggOk = true;
	if ((int)m_mgBz.size() != nz || (int)m_mgBx.size() != nx || m_mgBz.empty() || m_mgBz.back() >= nbz || m_mgBx.back() >= nbx)
	{
		std::vector<int> rowB(S, 0);
		for (int k = 0; k < nbz; k++) for (int i = g.ez[k]; i < g.ez[k + 1]; i++) rowB[i] = k;
		m_mgBz.resize(nz); m_mgBx.resize(nx);
		for (int k = 0; k < nz; k++) { const int ra = (std::max)(0, (std::min)(S - 1, (int)floor(((k + 0.5) * h - dz / 2) / dz + 0.5))); m_mgBz[k] = rowB[ra]; }
		for (int q = 0; q < nx; q++) { const int cb = (std::max)(0, (std::min)(B - 1, (int)floor(((q + 0.5) * h - step0 / 2) / step0 + 0.5))); m_mgBx[q] = g.bj[cb]; }
	}
	std::vector<double> N(nb, 0.0), SA(nb, 0.0), SB(nb, 0.0), SAA(nb, 0.0), SBB(nb, 0.0), SAB(nb, 0.0), SP(nb, 0.0);
	for (int k = 0; k < nz; k++)
	{
		const size_t ob = (size_t)m_mgBz[k] * nbx;
		const double* a = &s.Lm[(size_t)k * nx]; const double* b = &s.Lmp[(size_t)k * nx]; const double* p = &s.Pm[(size_t)k * nx];
		const uint8_t* va = &s.vm[(size_t)k * nx]; const uint8_t* vb = &s.vmp[(size_t)k * nx];
		for (int q = 0; q < nx; q++)
		{
			if (!(va[q] && vb[q])) continue;
			const size_t o = ob + m_mgBx[q];
			N[o] += 1; SA[o] += a[q]; SB[o] += b[q]; SAA[o] += a[q] * a[q]; SBB[o] += b[q] * b[q]; SAB[o] += a[q] * b[q]; SP[o] += p[q];
		}
	}
	std::vector<double> m(nb);
	std::vector<char> isNoise(nb, 0);
	m_gC.assign(nb, 1.0);
	m_gNoise = 0; m_gFillMed = 0;
	const bool noiseOn = NoiseOn();
	const double chi = m_p.gateCHi + m_p.SensShift(), clo = m_p.gateCLo + m_p.SensShift();
	for (int k = 0; k < nbz; k++)
	{
		const double Nk = noiseOn ? NoiseAt(m_geo.z0 + g.cz[k] * dz) : 0.0;
		for (int q = 0; q < nbx; q++)
		{
			const size_t o = (size_t)k * nbx + q;
			const double nn = (std::max)(N[o], 1.0);
			const double va = SAA[o] - SA[o] * SA[o] / nn, vb = SBB[o] - SB[o] * SB[o] / nn, cv = SAB[o] - SA[o] * SB[o] / nn;
			const double den = va * vb;
			double c = den > 1e-12 ? cv / sqrt((std::max)(den, 1e-300)) : 1.0;
			bool nzf = N[o] < 4;
			if (noiseOn && 10.0 * log10((std::max)(SP[o] / nn, 1e-30)) < Nk + m_p.gateSnrDb) nzf = true;
			if (nzf) { c = 1.0; m_gNoise++; isNoise[o] = 1; }
			m_gC[o] = c;
			m[o] = (std::min)(1.0, (std::max)(0.0, (chi - c) / (chi - clo)));
		}
	}
	if (m_p.gateFill && m_gNoise > 0 && m_gNoise < nb) GateFill(m, isNoise, step0);
	GateSmooth(m);
	const double a = exp(-1.0 / ((std::max)(0.01, m_p.gateReleaseCycles) * (std::max)((size_t)1, m_set.size())));
	for (int o = 0; o < nb; o++) { double& M = m_gM[o]; const double mm = m[o]; M = mm >= M ? mm : mm + (M - mm) * a; }
}

// output of the motion compensated compound (compound_trk.py mc_output); sl[0] - 0 deg, the steered ones sorted by angle,
// jn - index of the newest subframe in sl; estimate - the last accepted one (m_estGood)
bool AciCompound::CalcMc(const std::vector<const Slot*>& sl, int jn, std::vector<float>& L, std::vector<uint8_t>* nOut, std::wstring* why)
{
	(void)why;
	const auto tA = std::chrono::steady_clock::now();
	for (double& x : m_rt) x = 0;
	const int S = m_geo.S, B = m_geo.B;
	const Slot* ref = sl[0];
	PrepMaps(sl);
	LoPrep(S, B, m_geo.dz, (ref->bx[B - 1] - ref->bx[0]) / (B - 1));
	m_rt[2] = MsSince(tA);     // 24.12 parts (tests): 2 maps, 3 refinement scores, 4 misregistration, 5 lo images + weight pyramids, 9 clamp + output
	L.resize((size_t)S * B);
	if (nOut) nOut->assign((size_t)S * B, (uint8_t)sl.size());
	const int rule = m_p.rule;
	const bool pyr = rule != ACI_RULE_MEAN, sdk = rule == ACI_RULE_SDK_PYRAMID;
	m_ruleUsed = rule; m_centerUsed = false; m_ruleNote.clear();     // 23.12: no motion gate to 0 deg in the compensated output
	if (m_mOut) m_mOut->assign((size_t)S * B, 0.0f);
	const bool offOk = (int)m_offX.size() == S && (int)m_offG.size() == S;
	if (!offOk && pyr) m_ruleNote = L"no P_cal / T profiles for the rule: row offsets 0";
	const double* offX = offOk ? m_offX.data() : nullptr; const double* offG = offOk ? m_offG.data() : nullptr;
	const float fl = m_floor;
	const int ns = (int)sl.size(), nsH = ns + 1;     // + hole fill layer
	const double dz = m_geo.dz, h = kMcH, dr = m_dr, z0 = m_geo.z0;
	const int nzm = m_mgNz, nxm = m_mgNx, nz2 = m_mg2Nz, nx2 = m_mg2Nx;
	const McEst& e = m_estGood;
	const double act = (std::min)(1.0, (std::max)(0.0, (e.s - 0.1) / 0.3)), act0 = (std::min)(1.0, (std::max)(0.0, (e.s - 0.05) / 0.1));
	double Vx[4], Vz[4]; for (int a = 0; a < 4; a++) { Vx[a] = e.dt > 0 ? e.px[a] / e.dt : 0.0; Vz[a] = e.dt > 0 ? e.pz[a] / e.dt : 0.0; }
	const double step0 = (ref->bx[B - 1] - ref->bx[0]) / (B - 1);
	const double Zn = nzm * h, Xn = nxm * h;
	const long long tNow = sl[jn]->t;
	const double sh = m_p.SensShift(), chi = kMcCHi + sh, clo = kMcCLo + sh, gmax = m_p.gateMax;
	const bool corr = m_p.geom == ACI_COMP_CORRECTED;
	const bool freqOk = m_freqHz > 0 && fabs(m_freqHz - m_p.offsetsFreqHz) < 1000.0;
	const DI bN2 = Wrap(sl[jn]->b2h, nz2, nx2);
	std::vector<double> rxk(ns, 0.0), rzk(ns, 0.0), dk(ns, 0.0), sk(ns, 0.0); std::vector<char> calk(ns, 0);
	std::vector<DI> mzk(ns);
	std::vector<double> Kx((size_t)ns * 4, 0.0), Kz((size_t)ns * 4, 0.0);     // model coefficients of the displacement of each subframe, mm
	for (int k = 0; k < ns; k++)
	{
		const Slot* s = sl[k];
		{	// displacement from the subframe time to now: (V age + A (age (t - tc) - age^2 / 2)) act0
			const double age = (tNow - s->t) / 1e6, qa = (age * (tNow / 1e6 - e.tc) - age * age / 2) * act0;
			for (int a = 0; a < 4; a++) { Kx[(size_t)k * 4 + a] = Vx[a] * age * act0 + e.ax[a] * qa; Kz[(size_t)k * 4 + a] = Vz[a] * age * act0 + e.az[a] * qa; }
		}
		if (s->key != 0)
		{
			bool found = false; const double dOff = OffsetFor(s->key / 10.0, found);
			calk[k] = corr && freqOk && found; dk[k] = calk[k] ? dOff : 0.0;
			sk[k] = (s->bx[B - 1] - s->bx[0]) / (B - 1);
		}
	}
	// refinement to the newest and misregistration map on the 0.32 mm grid (one subframe per thread)
	std::vector<double> mmk(ns, 0.0); std::vector<char> mmOn(ns, 0);
	// 24.12 (TASK_artus_studio_tracking_latency.md, 4): the refinement (RefMatch2) was one subframe per thread - 2 threads busy;
	// now the moved images per subframe, then the scores over (subframe x cell) in all threads (ScoreCells = the same sums per cell)
	const auto tR = std::chrono::steady_clock::now();
	if (m_p.mcRefine && act > 0)
	{
		std::vector<int> rk;
		for (int k = 0; k < ns; k++) if (k != jn) rk.push_back(k);
		const int nr = (int)rk.size();
		if (nr > 0)
		{
			std::vector<DI> Ak(nr);
			auto movJob = [&](int u0, int u1) { for (int u = u0; u < u1; u++) { const int k = rk[u]; Ak[u].h = nz2; Ak[u].w = nx2; McMoved2(*sl[k], &Kx[(size_t)k * 4], &Kz[(size_t)k * 4], 0.0, 0.0, false, Ak[u].d); } };
			if (m_threads <= 1) movJob(0, nr); else Par(nr, movJob);
			const double h2 = kMcH2;     // RefMatch2: rows 2..20 mm of the newest, +-4 mm lateral, +-1 mm axial
			const int X = (int)(4 / h2), Z = (int)(1 / h2);
			const int zr0 = (std::max)((int)(2 / h2), Z), zr1 = (std::min)((int)(20 / h2), bN2.h - Z);
			const std::vector<Tpl> Tf(1, MakeTpl(bN2, zr0, X, zr1 - zr0, bN2.w - 2 * X));
			const int cells = (2 * Z + 1) * (2 * X + 1);
			std::vector<std::vector<double>> Rk(nr, std::vector<double>(cells));
			auto scJob = [&](int p0, int p1)
			{
				int p = p0;
				while (p < p1)
				{
					const int u = p / cells, c0 = p % cells, c1 = (std::min)(cells, c0 + (p1 - p));
					ScoreCells(Tf, Ak[u], Z, X, 0, 0, Rk[u], c0, c1);
					p += c1 - c0;
				}
			};
			if (m_threads <= 1) scJob(0, nr * cells); else Par(nr * cells, scJob);
			for (int u = 0; u < nr; u++)
			{
				const Pk pk = Peak(Rk[u], Z, X);
				const double rx = -pk.sx * h2, rz = -pk.sz * h2, rc = pk.v;
				if (rc >= kRefRc) { rxk[rk[u]] = e.latObs ? rx * act : 0.0; rzk[rk[u]] = rz * act; }     // 24.12c: no lateral refinement when not observable
			}
		}
	}
	auto refineJob = [&](int k0, int k1)
	{
		for (int k = k0; k < k1; k++)
		{
			const Slot* s = sl[k];
			if (k == jn || act <= 0) continue;
			DI A; A.h = nz2; A.w = nx2;
			McMoved2(*s, &Kx[(size_t)k * 4], &Kz[(size_t)k * 4], rxk[k], rzk[k], true, A.d);
			DI c2; CorrBlk(A, bN2, (int)(4.0 / kMcH2) | 1, c2);
			DI mzr; mzr.Set(nz2, nx2);
			for (size_t q = 0; q < c2.d.size(); q++) mzr.d[q] = (std::min)(1.0, (std::max)(0.0, (chi - c2.d[q]) / (chi - clo)));
			std::vector<uint8_t> ones((size_t)nz2 * nx2, 1);
			NBlur(mzr, ones, 2.0 / kMcH2, mzk[k]);
			double s_ = 0; for (double v : mzk[k].d) s_ += v;
			mmk[k] = mzk[k].d.empty() ? 0.0 : s_ / mzk[k].d.size() * act; mmOn[k] = 1;
		}
	};
	const auto tM = std::chrono::steady_clock::now();
	m_rt[3] = std::chrono::duration<double, std::milli>(tM - tR).count();
	if (m_threads <= 1) refineJob(0, ns);
	else if (act > 0)
	{	// 24.12 (TASK_artus_studio_tracking_latency.md, 4): refineJob in phases over all threads, the same operations per element:
		// the box means of CorrBlk as separate jobs (those of the newest - b, b^2 - and the counts once for all subframes),
		// the two Gaussians of NBlur as jobs (the denominator - mask of ones - once)
		std::vector<int> rk;
		for (int k = 0; k < ns; k++) if (k != jn) rk.push_back(k);
		const int nr = (int)rk.size();
		if (nr > 0)
		{
			const int kb = (int)(4.0 / kMcH2) | 1, rb = kb / 2;
			std::vector<DI> Ak(nr), aa(nr), ab(nr), ma(nr), maa(nr), mab(nr), mz(nr), num(nr);
			DI bb, mb, mbb, nOne, den;
			bb = bN2; for (size_t q = 0; q < bN2.d.size(); q++) bb.d[q] = bN2.d[q] * bN2.d[q];
			{ DI one, o1; one.Set(bN2.h, bN2.w, 1.0); BoxSum(one, rb, 0, o1); BoxSum(o1, rb, 1, nOne); }
			auto boxMean = [&](const DI& a, DI& o)
			{	// BoxMean with the counts nOne (= BoxMean: s / n)
				DI s1, s; BoxSum(a, rb, 0, s1); BoxSum(s1, rb, 1, s);
				o.Set(a.h, a.w);
				for (size_t q = 0; q < a.d.size(); q++) o.d[q] = s.d[q] / nOne.d[q];
			};
			auto movJob = [&](int u0, int u1)
			{
				for (int u = u0; u < u1; u++)
				{
					const int k = rk[u];
					Ak[u].h = nz2; Ak[u].w = nx2;
					McMoved2(*sl[k], &Kx[(size_t)k * 4], &Kz[(size_t)k * 4], rxk[k], rzk[k], true, Ak[u].d);
					aa[u] = Ak[u]; ab[u] = Ak[u];
					for (size_t q = 0; q < Ak[u].d.size(); q++) { aa[u].d[q] = Ak[u].d[q] * Ak[u].d[q]; ab[u].d[q] = Ak[u].d[q] * bN2.d[q]; }
				}
			};
			Par(nr, movJob);
			const int nb = 3 * nr + 2;
			Par(nb, [&](int t0, int t1)
			{
				for (int t = t0; t < t1; t++)
				{
					if (t == 3 * nr) boxMean(bN2, mb);
					else if (t == 3 * nr + 1) boxMean(bb, mbb);
					else { const int u = t / 3, w = t % 3; if (w == 0) boxMean(Ak[u], ma[u]); else if (w == 1) boxMean(aa[u], maa[u]); else boxMean(ab[u], mab[u]); }
				}
			});
			for (int u = 0; u < nr; u++)
			{	// CorrBlk -> c, then the misregistration m before the blur
				mz[u].Set(nz2, nx2);
				for (size_t q = 0; q < Ak[u].d.size(); q++)
				{
					const double va = maa[u].d[q] - ma[u].d[q] * ma[u].d[q], vb = mbb.d[q] - mb.d[q] * mb.d[q];
					const double c = (mab[u].d[q] - ma[u].d[q] * mb.d[q]) / sqrt((std::max)(va * vb, 1e-3));
					mz[u].d[q] = (std::min)(1.0, (std::max)(0.0, (chi - c) / (chi - clo)));
				}
			}
			const double sB = 2.0 / kMcH2;
			Par(nr + 1, [&](int t0, int t1)
			{
				for (int t = t0; t < t1; t++)
				{
					if (t == nr) { DI vv; vv.Set(nz2, nx2, 1.0); G3(vv, sB, den); }
					else { DI av; av.Set(nz2, nx2); for (size_t q = 0; q < mz[t].d.size(); q++) av.d[q] = mz[t].d[q] * 1.0; G3(av, sB, num[t]); }
				}
			});
			for (int u = 0; u < nr; u++)
			{
				const int k = rk[u];
				DI& o = mzk[k]; o.Set(nz2, nx2);
				for (size_t q = 0; q < o.d.size(); q++) o.d[q] = den.d[q] > 1e-9 ? num[u].d[q] / den.d[q] : 0.0;
				double s_ = 0; for (double v : o.d) s_ += v;
				mmk[k] = o.d.empty() ? 0.0 : s_ / o.d.size() * act; mmOn[k] = 1;
			}
		}
	}
	m_rt[4] = MsSince(tM);
	double mmSum = 0; int mmN = 0;
	for (int k = 0; k < ns; k++) if (mmOn[k]) { mmSum += mmk[k]; mmN++; }
	m_mcMean = mmN ? mmSum / mmN : 0.0;
	// order of the hole fill layers: oldest first, the newest last
	std::vector<int> ordOld(ns);
	for (int k = 0; k < ns; k++) ordOld[k] = k;
	std::stable_sort(ordOld.begin(), ordOld.end(), [&](int a, int b) { return sl[a]->t < sl[b]->t; });
	m_rt[0] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tA).count();
	const double kl = log(10.0) / 10.0;
	const int lnz = m_loNz, lnx = m_loNx, T = m_lxNT;
	if (pyr)
	{
		m_mcLoU.resize(nsH); m_mcLoV.resize(nsH); m_mcLoW.resize(nsH);
		// 24.12: sizes only - every lo cell is written by the row pass (rows of the lo grid split over the threads, all of them)
		for (int k = 0; k < nsH; k++)
			for (Img* m : { &m_mcLoU[k], &m_mcLoV[k], &m_mcLoW[k] }) { m->h = lnz; m->w = lnx; m->d.resize((size_t)lnz * lnx); }
		m_base.resize((size_t)S * B);
	}
	const int* tj = m_lxT.data(); const float* tw = m_lxTw.data();
	const double xw0 = (B - 1) * step0;
	auto L20 = [&](const float* p, float* o, int nn)
	{
		if (AciSimdAvx2On()) { AciAvx2::L20(p, o, nn, fl); return; }     // 24.12d
		const __m128 vfl = _mm_set1_ps(fl);
		int j = 0;
		for (; j + 4 <= nn; j += 4) _mm_storeu_ps(o + j, Db20Sqrt4(_mm_max_ps(_mm_loadu_ps(p + j), _mm_setzero_ps()), vfl));
		if (j < nn)
		{
			float t4[4] = { 0, 0, 0, 0 }, o4[4];
			for (int q = 0; j + q < nn; q++) t4[q] = (std::max)(0.0f, p[j + q]);
			_mm_storeu_ps(o4, Db20Sqrt4(_mm_loadu_ps(t4), vfl));
			for (int q = 0; j + q < nn; q++) o[j + q] = o4[q];
		}
	};
	std::vector<double> tCos(ns), tTan(ns), tSin(ns), tCl(ns);
	for (int k = 0; k < ns; k++) { const double th = sl[k]->th; tCos[k] = cos(th); tTan[k] = tan(th); tSin[k] = sin(th); tCl[k] = 1.0 / sqrt(1.0 + sin(th) * sin(th)); }
	auto job = [&](int r0, int r1, int o0, int o1, int c0, int c1)
	{
		// 24.12: scratch kept per thread (before: allocated every output - page faults); the row buffers are written in full for every
		// row, the lo sums cU / cV / cW are zeroed as before
		thread_local std::vector<std::vector<float>> Ph, C, Wk, Dh, cU, cV, cW;
		thread_local std::vector<std::vector<uint8_t>> vh;
		thread_local std::vector<float> lv, ur, acc, sw;
		auto rowBuf = [](auto& v, int n, size_t len) { v.resize(n); for (auto& x : v) x.resize(len); };
		rowBuf(Ph, nsH, B); rowBuf(C, nsH, B); rowBuf(Wk, nsH, B); rowBuf(Dh, ns, B); rowBuf(vh, nsH, B);
		lv.resize(B); ur.resize(B); acc.resize(B); sw.resize(B);
		const int nc = (std::max)(0, c1 - c0);
		for (auto* cc : { &cU, &cV, &cW }) { cc->resize(nsH); for (auto& x : *cc) x.assign((size_t)nc * B, 0.0f); }
		std::vector<double> xn(B);
		std::vector<double> Xj(B);     // uniform beams of the 0 deg grid (compound_trk.py: x = bx0[0] + j step0)
		for (int j = 0; j < B; j++) { xn[j] = (j * step0) / Xn * 2 - 1; Xj[j] = ref->bx[0] + j * step0; }
		for (int i = r0; i < r1; i++)
		{
			const bool own = i >= o0 && i < o1;
			const double zr = i * dz, Zabs = z0 + zr, zn = zr / Zn * 2 - 1;
			const double ramp = (std::min)(1.0, (std::max)(0.0, (Zabs - kTop0) / (kTop1 - kTop0)));
			const double fade = (std::min)(1.0, (std::max)(0.0, (kFade1 - Zabs) / (kFade1 - kFade0)));
			const double levRow = exp(kl * (m_p.a0 + m_p.a1 * Zabs));     // level correction at the output depth
			for (int k = 0; k < ns; k++)
			{
				const Slot* s = sl[k];
				const double* kx = &Kx[(size_t)k * 4]; const double* kz = &Kz[(size_t)k * 4];
				const double ax = kx[0] + kx[1] * zn + kx[2] * zn * zn + rxk[k], bxs = kx[3];
				const double az = kz[0] + kz[1] * zn + kz[2] * zn * zn + rzk[k], bzs = kz[3];
				float* ph = Ph[k].data(); float* c = C[k].data(); uint8_t* v = vh[k].data(); float* dh = Dh[k].data();
				const float* P = s->P.data();
				const bool lev = s->key != 0 && calk[k] && corr;
				if (AciSimdAvx2On() && B >= 2)
				{	// 24.12 (speed2): AVX2 float - the coordinates are linear in j; ok range by the same double formulas
					auto cij = [&](int j, double& ci, double& cj)
					{
						const double Dx = (ax + bxs * xn[j]) * ramp, Dz = (az + bzs * xn[j]) * ramp;
						if (s->key == 0) { ci = i - Dz / dz; cj = j - Dx / step0; return; }
						const double Zs = Zabs - Dz, xsrc = Xj[j] - Dx;
						double xo;
						if (corr) { ci = (Zs / tCos[k] - z0) / dz; xo = xsrc - Zs * tTan[k] + dk[k]; }
						else { ci = (Zs - z0) / dz; xo = xsrc - Zs * tSin[k]; }
						cj = (xo - s->bx[0]) / sk[k];
					};
					auto okAt = [&](int j) { double ci, cj; cij(j, ci, cj); return ci >= 0 && ci <= S - 1 && cj >= 0 && cj <= B - 1; };
					double ciA, cjA, ciB, cjB; cij(0, ciA, cjA); cij(B - 1, ciB, cjB);
					const double ci1 = (ciB - ciA) / (B - 1), cj1 = (cjB - cjA) / (B - 1);
					double lo = 0, hi = B - 1;
					auto cut = [&](double f0, double f1, double M)
					{
						if (fabs(f1) < 1e-12) { if (f0 < 0 || f0 > M) { lo = 1; hi = 0; } return; }
						double u = (0 - f0) / f1, w = (M - f0) / f1; if (u > w) std::swap(u, w);
						lo = (std::max)(lo, u); hi = (std::min)(hi, w);
					};
					cut(ciA, ci1, S - 1); cut(cjA, cj1, B - 1);
					int ja = 0, jb = -1;
					if (lo <= hi)
					{
						ja = (std::max)(0, (int)ceil(lo)); jb = (std::min)(B - 1, (int)floor(hi));
						if (ja > jb) { ja = (std::max)(0, (std::min)(B - 1, ja)); jb = ja; }
						while (ja <= jb && !okAt(ja)) ja++;
						while (ja > 0 && ja <= jb && okAt(ja - 1)) ja--;
						while (jb >= ja && !okAt(jb)) jb--;
						while (jb >= ja && jb < B - 1 && okAt(jb + 1)) jb++;
					}
					McShiftK q;
					const double fiA = floor(ciA), fjA = floor(cjA);
					q.ciI = (int)fiA; q.cjI = (int)fjA;
					q.ci0 = (float)(ciA - fiA); q.ci1 = (float)ci1; q.cj0 = (float)(cjA - fjA); q.cj1 = (float)cj1;
					q.ja = ja; q.jb = jb; q.S = S; q.B = B; q.zero = s->key == 0;
					q.dx0 = (float)((ax + bxs * xn[0]) * ramp); q.dx1 = (float)(((ax + bxs * xn[B - 1]) * ramp - (ax + bxs * xn[0]) * ramp) / (B - 1));
					q.dz = (float)dz; q.step0 = (float)step0; q.xw0 = (float)xw0;
					const double cl = corr ? tCos[k] : tCl[k], cr = corr ? tCos[k] : 1.0;
					q.skAbsCl = (float)(fabs(sk[k]) * cl); q.dzcr = (float)(dz * cr);
					q.ruleMean = rule == ACI_RULE_MEAN; q.levOn = lev; q.act = (float)act; q.lev = (float)levRow;
					q.edgeGrow = (float)kEdgeGrow; q.rampMc = (float)kRampMc; q.wmin = (float)kWMin; q.rampMm = (float)kRampMm; q.rampHole = (float)kRampHole;
					q.P = P;
					AciAvx2::McShiftRow(q, ph, c, v, dh);
					continue;
				}
				for (int j = 0; j < B; j++)
				{
					const double Dx = (ax + bxs * xn[j]) * ramp, Dz = (az + bzs * xn[j]) * ramp;
					double ci, cj, E = 0, Emc = 0, val = 0, din = 0; bool ok;
					if (s->key == 0)
					{
						ci = i - Dz / dz; cj = j - Dx / step0;
						ok = ci >= 0 && ci <= S - 1 && cj >= 0 && cj <= B - 1;
						if (ok)
						{
							E = 1.0;
							const double xr = cj * step0;
							const double gL = (std::min)(1.0, (std::max)(0.0, Dx / kEdgeGrow)), gR = (std::min)(1.0, (std::max)(0.0, -Dx / kEdgeGrow));
							const double eL = gL > 0 ? (std::min)(1.0, (std::max)(0.0, xr / (kRampMc * gL))) : 1.0;
							const double eR = gR > 0 ? (std::min)(1.0, (std::max)(0.0, (xw0 - xr) / (kRampMc * gR))) : 1.0;
							Emc = (std::min)(eL, eR);
							din = (std::min)((std::min)(cj, (B - 1) - cj) * step0, (std::min)(ci, (S - 1) - ci) * dz);
						}
					}
					else
					{
						const double Zs = Zabs - Dz, xsrc = Xj[j] - Dx;
						double xo, cl, cr;
						if (corr) { ci = (Zs / tCos[k] - z0) / dz; xo = xsrc - Zs * tTan[k] + dk[k]; cl = tCos[k]; cr = tCos[k]; }
						else { ci = (Zs - z0) / dz; xo = xsrc - Zs * tSin[k]; cl = tCl[k]; cr = 1.0; }
						cj = (xo - s->bx[0]) / sk[k];
						ok = ci >= 0 && ci <= S - 1 && cj >= 0 && cj <= B - 1;
						if (ok)
						{
							const double Dl = (std::min)(cj, (B - 1) - cj) * fabs(sk[k]) * cl;
							if (rule == ACI_RULE_MEAN) E = 1.0;
							else E = (std::min)(1.0, (std::max)(kWMin, (std::min)(Dl, ((S - 1) - ci) * dz * cr) / kRampMm));
							Emc = (std::min)(1.0, (std::max)(0.0, Dl / kRampMc));
							din = (std::min)(Dl, (std::min)(((S - 1) - ci) * dz * cr, ci * dz * cr));
						}
					}
					if (ok)
					{
						const int i0 = (std::min)((int)ci, S - 2), j0 = (std::min)((int)cj, B - 2);
						const double a = (std::min)(1.0, (std::max)(0.0, ci - i0)), b = (std::min)(1.0, (std::max)(0.0, cj - j0));
						const float* pa = P + (size_t)i0 * B + j0; const float* pb = pa + B;
						val = pa[0] * (1 - a) * (1 - b) + pb[0] * a * (1 - b) + pa[1] * (1 - a) * b + pb[1] * a * b;
						if (lev) val *= levRow;
					}
					ph[j] = ok ? (float)val : 0.0f; v[j] = ok;
					c[j] = ok ? (float)((1 - act) * E + act * Emc) : 0.0f;
					dh[j] = ok ? (float)(std::min)(1.0, (std::max)(0.0, din / kRampHole)) : 0.0f;
				}
			}
			// weights: misregistration of the moved subframes against the newest (surface layer, in motion)
			const int mi0 = m_mu2I0[i], mi1 = (std::min)(mi0 + 1, nz2 - 1); const double mti = m_mu2Ti[i];
			std::fill(sw.begin(), sw.end(), 0.0f);
			for (int k = 0; k < ns; k++)
			{
				float* w = Wk[k].data(); const float* c = C[k].data();
				if (k == jn || mzk[k].d.empty() || fade <= 0) { memcpy(w, c, (size_t)B * sizeof(float)); }
				else
				{
					const double* M0 = mzk[k].R(mi0); const double* M1 = mzk[k].R(mi1);
					const float* cn = C[jn].data();
					for (int j = 0; j < B; j++)
					{
						const int q0 = m_mu2J0[j], q1 = (std::min)(q0 + 1, nx2 - 1); const double t = m_mu2Tj[j];
						const double mz = ((M0[q0] * (1 - t) + M0[q1] * t) * (1 - mti) + (M1[q0] * (1 - t) + M1[q1] * t) * mti) * act;
						const double gf = 1.0 - mz * cn[j] * gmax * fade;     // 24.12c: below 1e-6 -> 0 (compound_trk.py GF_EPS)
						w[j] = (float)(c[j] * (gf < 1e-6 ? 0.0 : gf));
					}
				}
				for (int j = 0; j < B; j++) sw[j] += w[j];
			}
			{	// holes (tot < 0.35): fill layer Pf = the last 0 deg not moved, then every moved subframe from the oldest to the newest
				// over it with the weight clip(d_in / 3 mm) - the newest where it is, else the next in time, unmoved 0 deg only where nothing else
				float* w = Wk[ns].data(); float* ph = Ph[ns].data(); uint8_t* v = vh[ns].data();
				const float* p0 = &ref->P[(size_t)i * B];
				for (int j = 0; j < B; j++) acc[j] = p0[j];
				for (int q = 0; q < ns; q++)
				{
					const int k = ordOld[q];
					const float* dh = Dh[k].data(); const float* p = Ph[k].data();
					for (int j = 0; j < B; j++) acc[j] = (float)((double)acc[j] + (double)dh[j] * ((double)p[j] - (double)acc[j]));
				}
				for (int j = 0; j < B; j++) { const double t = sw[j]; w[j] = (float)(t < kEpsHole ? (kEpsHole - t) / kEpsHole : 0.0); ph[j] = acc[j]; v[j] = 1; sw[j] += w[j]; }
			}
			// weighted mean of the intensities
			for (int j = 0; j < B; j++) acc[j] = 0.0f;
			for (int k = 0; k < nsH; k++) { const float* w = Wk[k].data(); const float* p = Ph[k].data(); for (int j = 0; j < B; j++) acc[j] += w[j] * p[j]; }
			for (int j = 0; j < B; j++) acc[j] /= (std::max)(sw[j], 1e-6f);
			if (!pyr) { if (own) L20(acc.data(), &L[(size_t)i * B], B); continue; }
			if (own && !sdk) L20(acc.data(), &m_base[(size_t)i * B], B);
			const double ox = offX ? offX[i] : 0.0, og = offG ? offG[i] : 0.0;
			const float uk = (float)(256.0 / kUDr), ox_f = (float)ox;
			if (own && sdk) std::fill(acc.begin(), acc.end(), 0.0f);
			for (int k = 0; k < nsH; k++)
			{
				const float* p = Ph[k].data(); const uint8_t* v = vh[k].data(); const float* w = Wk[k].data();
				L20(p, lv.data(), B);
				if (!sdk) for (int j = 0; j < B; j++) { const float x = lv[j] + ox_f; ur[j] = v[j] ? (float)kPivot + uk * (x > (float)kUXMin ? x : (float)kUXMin) : 0.0f; }
				else
					for (int j = 0; j < B; j++)
					{
						if (!v[j]) { ur[j] = 0.0f; continue; }
						const double y = floor(kPivot + 256.0 / dr * ((double)lv[j] + og) + 0.5);
						ur[j] = (float)(std::max)(0.0, (std::min)(255.0, y));
					}
				if (own && sdk) for (int j = 0; j < B; j++) acc[j] += w[j] * ur[j];
				for (int c = c0; c < c1; c++)
				{
					const int t = i - m_lzA[c];
					if (t < 0) break;
					if (t >= m_lzN[c]) continue;
					const float wz = m_lzW[m_lzO[c] + t];
					if (wz <= 0) continue;
					float* su = &cU[k][(size_t)(c - c0) * B]; float* sv = &cV[k][(size_t)(c - c0) * B]; float* sww = &cW[k][(size_t)(c - c0) * B];
					for (int j = 0; j < B; j++) { su[j] += wz * ur[j]; sv[j] += v[j] ? wz : 0.0f; sww[j] += wz * w[j]; }
				}
			}
			if (own && sdk) { float* bs = &m_base[(size_t)i * B]; for (int j = 0; j < B; j++) bs[j] = acc[j] / (std::max)(sw[j], 1e-6f); }
		}
		for (int k = 0; k < nsH && nc > 0; k++)
			for (int c = c0; c < c1; c++)
			{
				const float* su = &cU[k][(size_t)(c - c0) * B]; const float* sv = &cV[k][(size_t)(c - c0) * B]; const float* sww = &cW[k][(size_t)(c - c0) * B];
				float* oU = m_mcLoU[k].Row(c); float* oV = m_mcLoV[k].Row(c); float* oW = m_mcLoW[k].Row(c);
				for (int q = 0; q < lnx; q++)
				{
					float a = 0, b = 0, d = 0;
					for (int t = 0; t < T; t++) { const float wx = tw[q * T + t]; const int jj = tj[q * T + t]; a += wx * su[jj]; b += wx * sv[jj]; d += wx * sww[jj]; }
					oU[q] = a; oV[q] = b; oW[q] = d;
				}
			}
	};
	if (!pyr) Par(S, [&](int r0, int r1) { job(r0, r1, r0, r1, 0, 0); });
	else
		Par(lnz, [&](int c0, int c1)
		{
			if (c1 <= c0) return;
			const int o0 = c0 == 0 ? 0 : m_lzA[c0], o1 = c1 == lnz ? S : m_lzA[c1];
			const int r1 = (std::min)(S, (std::max)(o1, m_lzA[c1 - 1] + m_lzN[c1 - 1]));
			job(o0, r1, o0, o1, c0, c1);
		});
	m_rt[1] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tA).count() - m_rt[0];
	if (!pyr) { m_msRule = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tA).count(); return true; }
	// lo images (mean over the moved coverage), weights (area mean), weight pyramids (dynamic: not cached)
	m_loA.resize(nsH); m_loV.resize(nsH); m_loWt.resize(nsH); m_WP.resize(nsH);     // 24.12: memory kept (was assign - freed every output)
	std::vector<std::pair<int, int>> szl; LevelSizes(lnz, lnx, szl);
	// 24.12 (TASK_artus_studio_tracking_latency.md, 4): before - one layer per thread (4 layers, 4 threads busy); now the rows of all
	// layers over all threads, the weight pyramids by the two passes of PyrReduce (PyrReduceH / V, the same sums as in Fuse)
	// sizes only (every element is written below; the memory is kept between outputs - no zeroing / page faults in this thread)
	auto sizeImg = [](Img& m, int hh, int ww) { m.h = hh; m.w = ww; m.d.resize((size_t)hh * ww); };
	for (int k = 0; k < nsH; k++)
	{
		sizeImg(m_loA[k], lnz, lnx); m_loV[k].resize((size_t)lnz * lnx); sizeImg(m_loWt[k], lnz, lnx);
		m_WP[k].resize(szl.size());
		for (size_t l = 0; l < szl.size(); l++) sizeImg(m_WP[k][l], szl[l].first, szl[l].second);
	}
	auto parK = [&](int perK, const std::function<void(int, int, int)>& f)     // f(k, y0, y1) over k = 0..nsH-1, rows 0..perK-1
	{
		auto run = [&](int u0, int u1)
		{
			int u = u0;
			while (u < u1) { const int k = u / perK, y0 = u % perK, y1 = (std::min)(perK, y0 + (u1 - u)); f(k, y0, y1); u += y1 - y0; }
		};
		if (nsH * perK < 64 || m_threads <= 1) run(0, nsH * perK); else Par(nsH * perK, run);
	};
	parK(lnz, [&](int k, int r0, int r1)
	{
		for (int r = r0; r < r1; r++)
		{
			const float* su = m_mcLoU[k].Row(r); const float* sv = m_mcLoV[k].Row(r); const float* sww = m_mcLoW[k].Row(r);
			float* a = m_loA[k].Row(r); float* wt = m_loWt[k].Row(r); uint8_t* vv = &m_loV[k][(size_t)r * lnx];
			for (int q = 0; q < lnx; q++)
			{
				a[q] = sv[q] > 0 ? su[q] / (std::max)(sv[q], 1e-12f) : 0.0f; vv[q] = sv[q] > 0;
				const double cc = m_lzS[r] * m_lxS[q];
				wt[q] = cc > 0 ? (float)(sww[q] / cc) : 0.0f;
			}
			memcpy(m_WP[k][0].Row(r), wt, (size_t)lnx * sizeof(float));
		}
	});
	{
		std::vector<std::vector<float>> hxk(nsH);
		for (size_t l = 1; l < szl.size(); l++)
		{
			const int h = szl[l - 1].first, bw = szl[l].second;
			for (int k = 0; k < nsH; k++) hxk[k].resize((size_t)h * bw);
			parK(h, [&](int k, int y0, int y1) { PyrReduceH(m_WP[k][l - 1], hxk[k].data(), bw, y0, y1); });
			parK(szl[l].first, [&](int k, int y0, int y1)
			{	// rows zeroed here (as Set before PyrReduce), then the vertical pass adds onto them
				for (int y = y0; y < y1; y++) memset(m_WP[k][l].Row(y), 0, (size_t)bw * sizeof(float));
				PyrReduceV(hxk[k].data(), h, m_WP[k][l], y0, y1);
			});
		}
	}
	m_inv0.Set(lnz, lnx);
	Rows(lnz, [&](int r0, int r1)
	{
		for (size_t o = (size_t)r0 * lnx; o < (size_t)r1 * lnx; o++) { double s = 0; for (int k = 0; k < nsH; k++) s += m_loWt[k].d[o]; m_inv0.d[o] = s > 1e-6 ? (float)(1.0 / s) : 0.0f; }
	});
	m_wpOk = false;      // the rules path rebuilds its cached weights
	std::vector<Img*> subs(nsH);
	for (int k = 0; k < nsH; k++) subs[k] = &m_loA[k];
	{	// 24.12 (4.4): the hole fill layer with all weights 0 (no holes) is left out of the pyramid fusion - its terms are exact zeros
		// there (w * x = +-0 added; max with 0 of the select part; fill with weight 0), so the result is the same
		bool empty = true;
		for (float wv : m_loWt[ns].d) if (wv != 0.0f) { empty = false; break; }
		if (empty) subs.resize(ns);
	}
	m_rt[5] = MsSince(tA) - m_rt[0] - m_rt[1];
	const auto tF = std::chrono::steady_clock::now();
	if (sdk)
	{
		std::vector<Img*> s3(subs.begin(), subs.begin() + ns);
		std::vector<std::vector<uint8_t>*> vals(ns); std::vector<int> keys(ns);
		for (int k = 0; k < ns; k++) { vals[k] = &m_loV[k]; keys[k] = sl[k]->key; }
		SdkGateApply(s3, vals, keys, 0);
	}
	else m_sgMean = 0;
	Fuse(subs, m_F, m_fill);
	if (act0 > 0)
	{	// 23.12 (task 2.4): F >= (3 x 3 minimum over the cells, edges clamped, of the minimum over the layers with weight > 0 of their
		// lo images) - 3 dB (pyramid_db: 3 * 256 / 60 u, sdk_pyramid: 3 * 256 / DR gray)
		const float lim = (float)(kBlackDb * 256.0 / (sdk ? dr : kUDr)), big = 1e30f;
		std::vector<float> mn((size_t)lnz * lnx, big);
		Rows(lnz, [&](int r0, int r1)
		{
			for (size_t o = (size_t)r0 * lnx; o < (size_t)r1 * lnx; o++)
			{
				float x = big;
				for (int k = 0; k < nsH; k++) if (m_loWt[k].d[o] > 1e-6f) x = (std::min)(x, m_loA[k].d[o]);
				mn[o] = x;
			}
		});
		std::vector<int> nclr(lnz, 0);
		Rows(lnz, [&](int r0, int r1)
		{
			for (int r = r0; r < r1; r++)
			{
				float* F = m_F.Row(r);
				for (int q = 0; q < lnx; q++)
				{
					float m3 = big;
					for (int a = -1; a <= 1; a++)
					{
						const int rr = (std::max)(0, (std::min)(lnz - 1, r + a));
						const float* mr = &mn[(size_t)rr * lnx];
						for (int b = -1; b <= 1; b++) m3 = (std::min)(m3, mr[(std::max)(0, (std::min)(lnx - 1, q + b))]);
					}
					if (act0 > 0 && m3 < big * 0.5f && F[q] < m3 - lim)
					{	// only with moved subframes: F + act0 (limit - F) (at rest the pyramid as without compensation)
						F[q] = act0 >= 1.0 ? m3 - lim : (float)((double)F[q] + act0 * ((double)(m3 - lim) - (double)F[q]));
						nclr[r]++;
					}
				}
			}
		});
		int ncl = 0; for (int x : nclr) ncl += x;
		m_mcClamp = ncl;
	}
	else m_mcClamp = 0;
	for (size_t o = 0; o < m_F.d.size(); o++) m_F.d[o] -= m_fill.d[o];
	const float* D = m_F.d.data();
	Par(S, [&](int r0, int r1)
	{
		std::vector<float> c(B);
		for (int i = r0; i < r1; i++)
		{
			const int ia = m_upI0[i], ib = (std::min)(ia + 1, lnz - 1); const float ti = m_upTi[i];
			const float* Da = D + (size_t)ia * lnx; const float* Db = D + (size_t)ib * lnx;
			if (AciSimdAvx2On()) AciAvx2::UpRow(c.data(), Da, Db, m_upJ0.data(), m_upTj.data(), ti, B, lnx);     // 24.12d
			else
			for (int j = 0; j < B; j++)
			{
				const int a = m_upJ0[j], b = (std::min)(a + 1, lnx - 1); const float tj2 = m_upTj[j];
				c[j] = (Da[a] * (1 - tj2) + Da[b] * tj2) * (1 - ti) + (Db[a] * (1 - tj2) + Db[b] * tj2) * ti;
			}
			float* Lr = &L[(size_t)i * B]; const float* bs = &m_base[(size_t)i * B];
			if (sdk)
			{
				const double og = offG ? offG[i] : 0.0, det = m_p.pyrDetail;
				for (int j = 0; j < B; j++) { const double g = (std::max)(0.0, (std::min)(255.0, (double)bs[j] + c[j] * det)); Lr[j] = (float)((g - kPivot) * dr / 256.0 - og); }
				continue;
			}
			const float ku = (float)(kUDr / 256.0 * m_p.pyrDetail);
			if (AciSimdAvx2On()) AciAvx2::Madd(Lr, bs, c.data(), ku, B); else     // 24.12d
			for (int j = 0; j < B; j++) Lr[j] = bs[j] + c[j] * ku;
		}
	});
	m_msRule = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tA).count();
	m_rt[9] = MsSince(tF) - m_rt[6] - m_rt[7] - m_rt[8];
	return true;
}
