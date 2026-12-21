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
		&& rule == o.rule && gateTarget == o.gateTarget && gateMax == o.gateMax;     // 22.12b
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
	m_p.showMotion = p.showMotion;
	{	// 22.12b: rule / gate_target / gate_max act on the next output, no reset (the SDK motion detector starts anew on a rule change)
		AciCompParams q = p; q.rule = m_p.rule; q.gateTarget = m_p.gateTarget; q.gateMax = m_p.gateMax;
		if (q == m_p && freqHz == m_freqHz && levelFloor == m_floor && bias == m_bias)
		{
			if (p.rule != m_p.rule) m_sgG.clear();
			m_p.rule = p.rule; m_p.gateTarget = p.gateTarget; m_p.gateMax = p.gateMax;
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
	if (sl.Lg.size() != Lnew.size() || sl.P.size() != Lnew.size()) return;     // no previous subframe of this angle
	// block sums of L_new, L_prev, their squares and product, P_new (double; threads by block rows)
	m_gS.assign((size_t)6 * nb, 0.0);
	double* SA = m_gS.data(); double* SB = SA + nb; double* SAA = SB + nb; double* SBB = SAA + nb; double* SAB = SBB + nb; double* SP = SAB + nb;
	Par(nbz, [&](int k0, int k1)
	{
		for (int k = k0; k < k1; k++)
			for (int i = g.ez[k]; i < g.ez[k + 1]; i++)
			{
				const float* a = &Lnew[(size_t)i * B]; const float* b = &sl.Lg[(size_t)i * B]; const float* p = &sl.P[(size_t)i * B];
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
	const double chi = m_p.gateCHi, clo = m_p.gateCLo;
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
	if (m_p.gateFill && noiseOn && m_gNoise > 0 && m_gNoise < nb)
	{
		std::vector<double> Zc(nbz), Xc(nbx), rel;
		for (int k = 0; k < nbz; k++) Zc[k] = g.cz[k] * dz;
		for (int q = 0; q < nbx; q++) Xc[q] = g.cx[q] * fabs(step);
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
		const double Z = g.cz[k] * dz;
		const double r = corr ? Z / cos(th) : Z;
		const double fz = FracIdx(g.cz, r / dz);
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
			const double Z = i * dz;
			double ci, shiftMm;
			if (corr) { const double r = Z / cos(th); ci = r / dz; shiftMm = -Z * tan(th) + d; }
			else { ci = Z / dz; shiftMm = -Z * sin(th); }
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
	const auto tp = std::chrono::steady_clock::now();
	m_msP = std::chrono::duration<double, std::milli>(tp - t0).count();
	// 21.12 motion gate: L = 10 lg(P + 1) of the new subframe; with the previous one of this angle -> block map (compound_motion.py update)
	m_msGate = 0;
	if (m_p.gate)
	{
		const int S = s.S, B = s.B;
		m_Lnew.resize((size_t)S * B);
		Par(S, [&](int l0, int l1)
		{
			const __m128 one = _mm_set1_ps(1.0f);
			const size_t a = (size_t)l0 * B, e = (size_t)l1 * B;
			size_t k = a;
			const float* P = sl->P.data(); float* Lo = m_Lnew.data();
			for (; k + 4 <= e; k += 4) _mm_storeu_ps(Lo + k, Db10_4(_mm_add_ps(_mm_loadu_ps(P + k), one)));
			if (k < e)
			{
				float t4[4] = { 0, 0, 0, 0 }, o4[4];
				for (size_t q = 0; k + q < e; q++) t4[q] = P[k + q];
				_mm_storeu_ps(o4, Db10_4(_mm_add_ps(_mm_loadu_ps(t4), one)));
				for (size_t q = 0; k + q < e; q++) Lo[k + q] = o4[q];
			}
		});
		if (m_setKnown)
		{
			const Slot* ref = nullptr;
			for (const Slot& x : m_slots) if (x.key == 0) { ref = &x; break; }
			GateUpdate(*sl, m_Lnew, ref);
		}
		sl->Lg.swap(m_Lnew);
		m_msGate = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tp).count();
	}
	else { sl->Lg.clear(); m_gM.clear(); m_ggOk = false; }
	m_gateUse = m_p.gate && m_ggOk && m_gg.S == s.S && m_gg.B == s.B && (int)m_gM.size() == m_gg.nbz * m_gg.nbx;
	const auto t1 = std::chrono::steady_clock::now();
	if (!m_setKnown) { m_waiting++; return 0; }
	if (std::find(m_set.begin(), m_set.end(), 0) == m_set.end()) return 2;
	if (m_slots.size() < m_set.size()) { m_waiting++; return 0; }
	std::vector<const Slot*> v;
	for (const Slot& x : m_slots) if (x.key == 0) v.push_back(&x);
	for (const Slot& x : m_slots) if (x.key != 0) v.push_back(&x);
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
			for (int t = 0; t < m_lzN[k]; t++)
			{
				const float wz = m_lzW[m_lzO[k] + t];
				if (wz <= 0) continue;
				const float* a = img + (size_t)(m_lzA[k] + t) * B;
				for (int j = 0; j < B; j++) sp[j] += wz * a[j];
			}
			float* o = out.Row(k);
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
// one row y of expand(b) of width w (compound_pyramid.py expand): even positions copy, odd 0.5 (left + right), last duplicated
static void PyrExpandRow(const AciCompound::Img& b, int y, int w, float* d, float* tmp)
{
	const int h2 = b.h, w2 = b.w;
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
			for (int k = 0; k < n; k++) { const float* wk = m_WP[k][0].Row(y); const float* sk = sub[k]->Row(y); for (int x = 0; x < W; x++) f[x] += wk[x] * sk[x]; }
			for (int x = 0; x < W; x++) f[x] *= iv[x];
		}
	});
	const auto tf1 = std::chrono::steady_clock::now();
	m_rt[6] = std::chrono::duration<double, std::milli>(tf1 - tf0).count();
	m_pG.resize(n); m_pn.resize(n); m_pd.resize(n); m_pmx.resize(n); m_pL.resize(n);
	Par(n, [&](int j0, int j1)
	{
		for (int j = j0; j < j1; j++)
		{
			const std::vector<Img>& wp = m_WP[j];
			std::vector<Img>& G = m_pG[j];
			G.resize(K);
			G[0].Set(H, W);
			for (int y = 0; y < H; y++)
			{
				const float* a = sub[j]->Row(y); const float* w0 = wp[0].Row(y); const float* f = fill.Row(y); float* g = G[0].Row(y);
				for (int x = 0; x < W; x++) g[x] = w0[x] > 0.0f ? a[x] : f[x];
			}
			for (int k = 1; k < K; k++) PyrReduce(G[k - 1], G[k]);
			m_pn[j].resize(K); m_pd[j].resize(K); m_pmx[j].resize(K);
			Img& Lk = m_pL[j]; std::vector<float> tmp(W);
			for (int k = 0; k < K; k++)
			{
				const int h = sz[k].first, w = sz[k].second;
				const size_t N = (size_t)h * w;
				std::vector<float>& num = m_pn[j][k]; std::vector<float>& den = m_pd[j][k]; std::vector<float>& mx = m_pmx[j][k];
				num.resize(N); den.resize(N);
				const Img& Gk = G[k]; const Img& Wk = wp[k];
				if (k == K - 1)
				{
					for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const size_t o = (size_t)y * w + x; num[o] = Wk.Row(y)[x] * Gk.Row(y)[x]; den[o] = Wk.Row(y)[x]; }
					mx.clear();
					continue;
				}
				const double q = kEDGE * Lerp8(kQB, k + ss);
				const bool sel = Lerp8(kST, k + ss) > 0;
				if (sel) mx.assign(N, 0.0f); else mx.clear();
				Lk.Set(h, w);
				for (int y = 0; y < h; y++)
				{
					float* l = Lk.Row(y);
					PyrExpandRow(G[k + 1], y, w, l, tmp.data());
					const float* g = Gk.Row(y);
					for (int x = 0; x < w; x++) l[x] = g[x] - l[x];
				}
				const float qf = (float)q, actf = (float)kACT;
				std::vector<float> vs(w), ee(w);
				for (int y = 0; y < h; y++)
				{
					const float* l = Lk.Row(y); const float* wr = Wk.Row(y);
					float* nr = &num[(size_t)y * w]; float* dr = &den[(size_t)y * w];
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
					if (sel) { float* mr = &mx[(size_t)y * w]; for (int x = 0; x < w; x++) mr[x] = (wr[x] > 0.05f && l[x] > 0.0f) ? l[x] : 0.0f; }
				}
			}
		}
	});
	const auto tf2 = std::chrono::steady_clock::now();
	m_rt[7] = std::chrono::duration<double, std::milli>(tf2 - tf1).count();
	// reconstruction: num, den, mx summed over the subframes in their order (as the reference)
	{
		const int h = sz[K - 1].first, w = sz[K - 1].second;
		F.Set(h, w);
		for (size_t o = 0; o < (size_t)h * w; o++)
		{
			float nm = 0, dn = 0;
			for (int j = 0; j < n; j++) { nm += m_pn[j][K - 1][o]; dn += m_pd[j][K - 1][o]; }
			F.d[o] = dn > 1e-6f ? nm / dn : 0.0f;
		}
	}
	for (int k = K - 2; k >= 0; k--)
	{
		const int h = sz[k].first, w = sz[k].second;
		const double r = k + ss;
		const double gS = 1 + kSPECKLE * (Lerp8(kSG, r) - 1), gE = 1 + kEDGE * (Lerp8(kEG, r) - 1), T2 = Lerp8(kCT, r) * Lerp8(kCT, r), TS = Lerp8(kST, r);
		m_pyrT.Set(h, w);
		const float fgS = (float)gS, fgE = (float)gE, fT2 = (float)T2, fTS = (float)TS, fDP = (float)kDP, fDHI = (float)kDHI, fDinv = (float)(1.0 / (kDHI - kDLO)), fSEL = (float)kSEL;
		const bool useMx = TS > 0;
		Rows(h, [&](int y0, int y1)
		{
			std::vector<float> tmp(w), nm(w), dn(w), mm(w);
			for (int y = y0; y < y1; y++)
			{
				float* f = m_pyrT.Row(y);
				PyrExpandRow(F, y, w, f, tmp.data());
				const size_t o0 = (size_t)y * w;
				for (int x = 0; x < w; x++) { nm[x] = 0.0f; dn[x] = 0.0f; mm[x] = 0.0f; }
				for (int j = 0; j < n; j++)
				{
					const float* a = &m_pn[j][k][o0]; const float* b = &m_pd[j][k][o0];
					for (int x = 0; x < w; x++) { nm[x] += a[x]; dn[x] += b[x]; }
					if (useMx && !m_pmx[j][k].empty()) { const float* c = &m_pmx[j][k][o0]; for (int x = 0; x < w; x++) mm[x] = mm[x] > c[x] ? mm[x] : c[x]; }
				}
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
	auto blk = [&](const Img& a, const std::vector<uint8_t>& v, std::vector<double>& A, std::vector<char>& C)
	{
		A.assign(nb, 0.0); C.assign(nb, 0);
		for (int by = 0; by < hb; by++)
			for (int bx = 0; bx < wb; bx++)
			{
				const int y0 = by * Bk, y1 = (std::min)(y0 + Bk, H), x0 = bx * Bk, x1 = (std::min)(x0 + Bk, W);
				double s = 0, c = 0;
				for (int y = y0; y < y1; y++) { const float* r = a.Row(y); const uint8_t* vr = v.data() + (size_t)y * W; for (int x = x0; x < x1; x++) if (vr[x]) { s += r[x]; c += 1; } }
				A[by * wb + bx] = s / (std::max)(c, 1.0);
				C[by * wb + bx] = 2 * c >= (double)(y1 - y0) * (x1 - x0);
			}
	};
	std::vector<double> Ac, Aj; std::vector<char> Cc, Cj;
	blk(*sub[jc], *val[jc], Ac, Cc);
	double gsum = 0; int gn = 0;
	for (int j = 0; j < n; j++)
	{
		if (j == jc) continue;
		blk(*sub[j], *val[j], Aj, Cj);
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
					const double fx = (std::max)(0.0, (std::min)((double)(wb - 1), (x + 0.5) / Bk - 0.5));
					const int xa = (std::min)((int)floor(fx), (std::max)(wb - 2, 0)), xb = (std::min)(xa + 1, wb - 1);
					const double tx = fx - xa;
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
	auto job = [&](int r0, int r1, int o0, int o1, int c0, int c1)
	{
		std::vector<std::vector<float>> Wk(ns, std::vector<float>(B)), Ek(ns, std::vector<float>(B, 0.0f)), Vk(ns, std::vector<float>(B, 0.0f));
		std::vector<int> ja(ns, 0), jb(ns, B - 1);
		std::vector<float> mrow(B, 0.0f), rowM(m_gg.nbx > 0 ? m_gg.nbx : 1), lv(B), num(B), den(B), acc(B), urS(B), nwS(B), bsS(B), mS(B);
		std::vector<std::vector<float>> cs(ns, std::vector<float>((size_t)(std::max)(0, c1 - c0) * B, 0.0f));   // lo row sums over the beams
		std::vector<uint8_t> n(B);
		for (int i = r0; i < r1; i++)
		{
			const bool own = i >= o0 && i < o1;
			const float* p0 = &ref->P[(size_t)i * B];
			for (int j = 0; j < B; j++) n[j] = 1;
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
				for (int j = a; j <= b; j++) n[j]++;
				const float* Pa = &sl[k]->P[(size_t)m.i0 * B]; const float* Pb = Pa + B;
				const float fi = m.fi, gi = 1.0f - m.fi, lev = m.lev;
				float* w = Wk[k].data();
				// fast path as in Calc (u_j = j + e_j): one contiguous loop when the fraction of s stays away from 0 and 1
				const double kf = floor(s), fr = s - kf;
				const int kk = (int)kf;
				if (fr > m_eMax + 1e-9 && fr < 1.0 - m_eMax - 1e-9 && a + kk >= 0 && b + kk + 1 <= B - 1)
				{
					const float* A = Pa + kk; const float* Bq = Pb + kk; const float* e = m_e.data();
					const float frf = (float)fr;
					for (int j = a; j <= b; j++)
					{
						const float fj = frf + e[j], gj = 1.0f - fj;
						w[j] = ((A[j] * gi + Bq[j] * fi) * gj + (A[j + 1] * gi + Bq[j + 1] * fi) * fj) * lev;
					}
				}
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
					const float sf = (float)s;
					for (int j = a; j <= b; j++)
					{
						const float cj = (float)u[j] + sf;
						float d = (cj < hif - cj ? cj : hif - cj) * lat;
						if (ed < d) d = ed;
						e[j] = d > 1.0f ? 1.0f : (d < wmin ? wmin : d);
						vv[j] = 1.0f;
					}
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
				for (int j = 0; j < B; j++)
				{
					const int j0 = g.pj0[j], j1 = j0 < last ? j0 + 1 : last;
					float mv = rowM[j0] * (1.0f - g.pb[j]) + rowM[j1] * g.pb[j];
					if (gmax < 1.0 && mv > (float)gmax) mv = (float)gmax;
					mrow[j] = mv;
				}
				if (m_mOut && own) memcpy(&(*m_mOut)[(size_t)i * B], mrow.data(), (size_t)B * sizeof(float));
			}
			if (center)     // P_j' = (1 - m) P_j + m P_0
				for (int k = 1; k < ns; k++) { float* w = Wk[k].data(); for (int j = ja[k]; j <= jb[k]; j++) w[j] = (1.0f - mrow[j]) * w[j] + mrow[j] * p0[j]; }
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
					if (!sdk)
						for (int j = a; j <= b; j++) { const float x = lv[j] + ox_f; ur[j] = (float)kPivot + uk * (x > (float)kUXMin ? x : (float)kUXMin); }
					else
						for (int j = a; j <= b; j++)
						{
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
				if (k == 0) { const float* a0 = sdk ? ur : p0; for (int j = 0; j < B; j++) { num[j] = a0[j]; den[j] = 1.0f; } }
				else { const float* e = Ek[k].data(); const float* ak = sdk ? ur : p; for (int j = a; j <= b; j++) { num[j] += e[j] * ak[j]; den[j] += e[j]; } }
				if (wNeed && k > 0 && own)
				{	// geometry images (coverage 0/1, edge weights) for the cached lo weights and lo coverage
					memcpy(&m_hc[k][(size_t)i * B], Vk[k].data(), (size_t)B * sizeof(float));
					memcpy(&m_hE[k][(size_t)i * B], Ek[k].data(), (size_t)B * sizeof(float));
				}
				// vertical part of the area sum: the row into the lo rows of the chunk that contain it (at most 2)
				for (int c = c0; c < c1; c++)
				{
					const int t = i - m_lzA[c];
					if (t < 0) break;
					if (t >= m_lzN[c]) continue;
					const float wz = m_lzW[m_lzO[c] + t];
					if (wz <= 0) continue;
					float* sp = &cs[k][(size_t)(c - c0) * B];
					for (int j = 0; j < B; j++) sp[j] += wz * ur[j];
				}
			}
			if (own)
			{
				float* bs = &m_base[(size_t)i * B];
				for (int j = 0; j < B; j++) acc[j] = num[j] / den[j];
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
				for (int j = 0; j < B; j++) { const double g = (std::max)(0.0, (std::min)(255.0, (double)bs[j] + c[j])); Lr[j] = (float)((g - kPivot) * dr / 256.0 - og); }
				continue;
			}
			for (int j = 0; j < B; j++) Lr[j] = bs[j] + c[j] * (float)(kUDr / 256.0);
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
