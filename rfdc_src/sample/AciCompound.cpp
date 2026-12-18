// AciCompound.cpp - see AciCompound.h (C:\rx\TASK_artus_studio_compound.md, 18.12.2026)
#include "AciCompound.h"
#include <cmath>
#include <algorithm>
#include <thread>
#include <chrono>
#include <cwchar>
#include <cstring>
#include <emmintrin.h>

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

const wchar_t* AciCompGeomName(int g) { return g == ACI_COMP_NAIVE ? L"naive" : L"corrected"; }
const wchar_t* AciCompGeomTitle(int g) { return g == ACI_COMP_NAIVE ? L"Naive" : L"Corrected"; }
int AciCompGeomFromName(const wchar_t* s)
{
	if (!s) return -1;
	if (_wcsicmp(s, L"corrected") == 0) return ACI_COMP_CORRECTED;
	if (_wcsicmp(s, L"naive") == 0) return ACI_COMP_NAIVE;
	return -1;
}

bool AciCompParams::operator==(const AciCompParams& o) const
{
	return enabled == o.enabled && geom == o.geom && offsets == o.offsets && offsetsFreqHz == o.offsetsFreqHz && a0 == o.a0 && a1 == o.a1 && cycleTimeoutS == o.cycleTimeoutS;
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

void AciCompound::Configure(const AciCompParams& p, double freqHz, float levelFloor, float bias)
{
	if (p == m_p && freqHz == m_freqHz && levelFloor == m_floor && bias == m_bias) return;
	const bool first = m_slots.empty() && !m_setKnown;
	m_p = p; m_freqHz = freqHz; m_floor = levelFloor; m_bias = bias;
	m_mapOk = false;
	if (!first) Reset(L"compound parameters, frequency, level floor or iq_bias_fix changed");
}

void AciCompound::Reset(const wchar_t* why)
{
	m_slots.clear(); m_set.clear(); m_setKnown = false; m_geoSet = false;
	m_resets++;
	m_lastReset = why ? why : L"";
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

void AciCompound::ToP(const AciCompSub& s, std::vector<float>& P)
{
	const int S = s.S, B = s.B;
	P.resize((size_t)S * B);
	const float bias = m_bias;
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
		std::vector<RowMap>& mp = m_maps[k];
		mp.resize(S);
		for (int i = 0; i < S; i++)
		{
			const double Z = i * dz;
			double ci, shiftMm;
			if (corr) { const double r = Z / cos(th); ci = r / dz; shiftMm = -Z * tan(th) + d; }
			else { ci = Z / dz; shiftMm = -Z * sin(th); }
			RowMap& m = mp[i];
			m.ok = ci >= 0 && ci <= S - 1;
			int i0 = (int)floor(ci); i0 = (std::max)(0, (std::min)(i0, S - 2));
			double fi = ci - i0; fi = (std::max)(0.0, (std::min)(fi, 1.0));
			m.i0 = i0; m.fi = (float)fi;
			m.shift = step != 0 ? (shiftMm + ref->bx[0] - xb[0]) / step : 0.0;
			m.lev = cal ? (float)pow(10.0, (m_p.a0 + m_p.a1 * (m_geo.z0 + i * dz)) / 10.0) : 1.0f;
		}
	}
	{	// u_j: beam j of the 0 deg subframe in beams of the steered ones (all steered subframes have the same beams: geometry check)
		const Slot* st = nullptr; for (const Slot* s : sl) if (s->key != 0) { st = s; break; }
		const std::vector<double>& xb = st ? st->bx : ref->bx;
		const double step = (xb[m_geo.B - 1] - xb[0]) / (m_geo.B - 1);
		m_u.resize(m_geo.B);
		for (int j = 0; j < m_geo.B; j++) m_u[j] = step != 0 ? (ref->bx[j] - ref->bx[0]) / step : j;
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
	Par(S, [&](int r0, int r1)
	{
		std::vector<float> acc(B), inv(4);
		std::vector<uint8_t> n(B);
		inv[1] = 1.0f; inv[2] = 0.5f; inv[3] = 1.0f / 3.0f;
		for (int i = r0; i < r1; i++)
		{
			const float* p0 = &ref->P[(size_t)i * B];
			for (int j = 0; j < B; j++) { acc[j] = p0[j]; n[j] = 1; }
			for (size_t k = 0; k < sl.size(); k++)
			{
				if (sl[k]->key == 0) continue;
				const RowMap& m = m_maps[k][i];
				if (!m.ok) continue;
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
					for (int j = ja; j <= jb; j++)
					{
						const float fj = frf + e[j], gj = 1.0f - fj;
						ac[j] += ((A[j] * gi + Bq[j] * fi) * gj + (A[j + 1] * gi + Bq[j + 1] * fi) * fj) * lev;
					}
					continue;
				}
				for (int j = ja; j <= jb; j++)
				{
					const double cj = u[j] + s;
					int j0 = (int)cj; if (j0 > B - 2) j0 = B - 2;
					const float fj = (float)(cj - j0), gj = 1.0f - fj;
					const float w = (Pa[j0] * gi + Pb[j0] * fi) * gj + (Pa[j0 + 1] * gi + Pb[j0 + 1] * fi) * fj;
					acc[j] += w * lev;
				}
			}
			float* Lr = &L[(size_t)i * B];
			for (int j = 0; j < B; j++) acc[j] = n[j] < 4 ? acc[j] * inv[n[j]] : acc[j] / n[j];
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

int AciCompound::Add(const AciCompSub& s, long long tUs, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why)
{
	if (!s.I || !s.Q || s.S < 2 || s.B < 2 || s.dzMm <= 0) { if (why) *why = L"compound: bad subframe"; return -1; }
	const auto t0 = std::chrono::steady_clock::now();
	Geo g; g.S = s.S; g.B = s.B; g.dz = s.dzMm; g.x0 = s.x0Mm; g.xs = s.xStepMm; g.z0 = s.z0Mm;
	if (m_geoSet && !(g == m_geo)) Reset(L"subframe geometry changed (beams, samples, depth step or beam positions)");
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
	if (!sl) { m_slots.push_back(Slot()); sl = &m_slots.back(); sl->key = key; }
	sl->th = s.angleRad; sl->t = tUs;
	BeamX(s, sl->bx);
	ToP(s, sl->P);
	const auto t1 = std::chrono::steady_clock::now();
	m_msP = std::chrono::duration<double, std::milli>(t1 - t0).count();
	if (!m_setKnown) { m_waiting++; return 0; }
	if (std::find(m_set.begin(), m_set.end(), 0) == m_set.end()) return 2;
	if (m_slots.size() < m_set.size()) { m_waiting++; return 0; }
	std::vector<const Slot*> v;
	for (const Slot& x : m_slots) if (x.key == 0) v.push_back(&x);
	for (const Slot& x : m_slots) if (x.key != 0) v.push_back(&x);
	if (!Calc(v, L, n, why)) return -1;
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
	std::vector<const Slot*> v;
	for (const Slot& x : tmp) if (x.key == 0) { v.push_back(&x); break; }
	for (const Slot& x : tmp) if (x.key != 0) v.push_back(&x);
	const bool ok = Calc(v, L, n, why);
	m_lastMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	return ok;
}
