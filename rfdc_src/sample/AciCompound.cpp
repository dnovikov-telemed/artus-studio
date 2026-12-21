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

bool AciCompParams::operator==(const AciCompParams& o) const
{
	// show_motion is display only: not compared (changing it does not reset the buffer)
	return enabled == o.enabled && geom == o.geom && offsets == o.offsets && offsetsFreqHz == o.offsetsFreqHz && a0 == o.a0 && a1 == o.a1 && cycleTimeoutS == o.cycleTimeoutS
		&& gate == o.gate && gateBlockMm == o.gateBlockMm && gateCHi == o.gateCHi && gateCLo == o.gateCLo && gateReleaseCycles == o.gateReleaseCycles && gateSnrDb == o.gateSnrDb
		&& gateFill == o.gateFill && gateFillMm == o.gateFillMm && gateEdgeMm == o.gateEdgeMm;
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
	if (p == m_p && freqHz == m_freqHz && levelFloor == m_floor && bias == m_bias) return;
	const bool first = m_slots.empty() && !m_setKnown;
	m_p = p; m_freqHz = freqHz; m_floor = levelFloor; m_bias = bias;
	m_mapOk = false;
	if (!first) Reset(L"compound parameters, frequency, level floor or iq_bias_fix changed");
}

void AciCompound::Reset(const wchar_t* why)
{
	m_slots.clear(); m_set.clear(); m_setKnown = false; m_geoSet = false;
	m_gM.clear(); m_gC.clear(); m_ggOk = false; m_gateUse = false; m_gNoise = 0; m_gFillMed = 0;    // 21.12 motion gate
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
	m_gateUse = false;      // 21.12: one-shot - no history, no motion gate
	std::vector<const Slot*> v;
	for (const Slot& x : tmp) if (x.key == 0) { v.push_back(&x); break; }
	for (const Slot& x : tmp) if (x.key != 0) v.push_back(&x);
	const bool ok = Calc(v, L, n, why);
	m_lastMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	return ok;
}
