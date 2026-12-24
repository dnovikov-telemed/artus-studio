// AciHilbert.cpp - see AciHilbert.h (TASK_artus_studio_pc_hilbert.md, 22.12.2026)
#include "AciHilbert.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <emmintrin.h>
#include "AciSimd.h"

// = -h[31 + m] of scipy.signal.remez(63, [0.05, 0.45], [1], type='hilbert', fs=1), m = 1, 3, ..., 31 (even offsets set to 0);
// passband ripple 0.0002 dB on 0.05..0.45 fs; the same numbers as HT_G in C:\rx\aci_chain\pc_hilbert.py
const float AciHilbert::kG[AciHilbert::kNz] = {
	6.337675597e-01f, 2.037872940e-01f, 1.137363979e-01f, 7.281234410e-02f,
	4.884519728e-02f, 3.311303095e-02f, 2.224854267e-02f, 1.462636971e-02f,
	9.311441246e-03f, 5.684070004e-03f, 3.290844340e-03f, 1.782209341e-03f,
	8.853628544e-04f, 3.910272373e-04f, 1.447575768e-04f, 3.965369344e-05f,
};

AciHilbert::~AciHilbert() { StopPool(); }

// work: at least (samples + 2 * kHalf) + samples + 4 floats
void AciHilbert::Beam(const int16_t* x, ptrdiff_t xStride, int S, int shift, int16_t* I, int16_t* Q, ptrdiff_t os, float* work, long long& sat)
{
	const int H = kHalf;
	float* xf = work;                      // [S + 2H], zero padded
	float* acc = work + S + 2 * H + 4;     // [S]
	for (int k = 0; k < H; k++) { xf[k] = 0.0f; xf[S + H + k] = 0.0f; }
	for (int n = 0; n < S; n++) xf[H + n] = (float)x[(ptrdiff_t)n * xStride];
	for (int n = 0; n < S; n++) acc[n] = 0.0f;
	// Q = sum over m = 1, 3, ..., 31 (this order) of g * (x[n - m] - x[n + m]): float32, the same operations as pc_hilbert.py
	for (int t = 0; t < kNz; t++)
	{
		const int m = 2 * t + 1;
		const __m128 g = _mm_set1_ps(kG[t]);
		const float* a = xf + H - m; const float* b = xf + H + m;
		int n = 0;
		for (; n + 4 <= S; n += 4)
			_mm_storeu_ps(acc + n, _mm_add_ps(_mm_loadu_ps(acc + n), _mm_mul_ps(g, _mm_sub_ps(_mm_loadu_ps(a + n), _mm_loadu_ps(b + n)))));
		for (; n < S; n++) acc[n] = acc[n] + kG[t] * (a[n] - b[n]);
	}
	long long st = 0;
	for (int n = 0; n < S; n++)
	{
		const int src = n + shift;
		int16_t iv = 0, qv = 0;
		if (src >= 0 && src < S)
		{
			iv = (int16_t)xf[H + src];
			float q = std::floor(acc[src] + 0.5f);
			if (q > 32767.0f) { q = 32767.0f; st++; }
			else if (q < -32768.0f) { q = -32768.0f; st++; }
			qv = (int16_t)q;
		}
		I[(ptrdiff_t)n * os] = iv; Q[(ptrdiff_t)n * os] = qv;
	}
	sat += st;
}

bool AciHilbert::Convert(const uint8_t* src, size_t len, int beams, int samples, int srcPitch, int shift, std::vector<uint8_t>& dst, int& dstPitch)
{
	if (!src || beams < 1 || samples < 2 || srcPitch < 2 * (samples + 2) || (srcPitch & 1) || len < (size_t)srcPitch * beams) return false;
	const auto t0 = std::chrono::steady_clock::now();
	dstPitch = 4 * (samples + 2);
	dst.resize((size_t)dstPitch * beams);
	const int parts = (std::max)(1, (std::min)(m_threads, beams));
	if ((int)m_work.size() < parts) m_work.resize(parts);
	for (int p = 0; p < parts; p++) if (m_work[p].size() < (size_t)(2 * samples + 2 * kHalf + 8)) m_work[p].resize((size_t)(2 * samples + 2 * kHalf + 8));
	std::atomic<long long> sat{ 0 };
	const int dp = dstPitch;
	uint8_t* d = dst.data();
	const bool avx = AciSimdAvx2On();     // 24.12d (TASK_artus_studio_speed2.md)
	Par(beams, [&](int j0, int j1)
	{
		int part = 0;      // Par gives part p the beams [beams * p / parts, beams * (p + 1) / parts): find p of j0 (own work buffer)
		while (part + 1 < parts && (int)((long long)beams * (part + 1) / parts) <= j0) part++;
		float* w = m_work[part].data();
		long long s = 0;
		for (int j = j0; j < j1; j++)
		{
			const int16_t* x = (const int16_t*)(src + (size_t)j * srcPitch);
			int16_t* o = (int16_t*)(d + (size_t)j * dp);
			o[0] = x[0]; o[1] = x[1];            // time stamp of the beam
			if (avx) AciAvx2::HilbertBeam(x + 2, samples, shift, o + 2, w, s, kG, kNz, kHalf);     // 24.12d: the same floats, 8 lanes
			else Beam(x + 2, 1, samples, shift, o + 2, o + 3, 2, w, s);
			o[2 + 2 * samples] = 0; o[3 + 2 * samples] = 0;   // pad to the pitch (2 * samples + 4 int16 per beam)
		}
		sat += s;
	});
	m_sat += sat.load();
	m_frames++;
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	m_lastMs = ms;
	{
		std::lock_guard<std::mutex> l(m_tl);
		for (int s = 0; s < 3; s++) { m_sum[s] += ms; m_cnt[s]++; if (ms > m_max[s]) m_max[s] = ms; }
	}
	return true;
}

void AciHilbert::TakeTiming(int slot, double& avgMs, double& maxMs, long long& frames)
{
	slot = slot < 0 ? 0 : (slot > 2 ? 2 : slot);
	std::lock_guard<std::mutex> l(m_tl);
	avgMs = m_cnt[slot] ? m_sum[slot] / m_cnt[slot] : 0.0; maxMs = m_max[slot]; frames = m_cnt[slot];
	m_sum[slot] = 0; m_max[slot] = 0; m_cnt[slot] = 0;
}

// the same pool as AciCompound::Par: part 0 in the calling thread, parts 1.. in worker threads waiting between frames
void AciHilbert::Par(int n, const std::function<void(int, int)>& f)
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

void AciHilbert::StopPool()
{
	{ std::lock_guard<std::mutex> l(m_pm); m_poolStop = true; }
	m_pcv.notify_all();
	for (auto& t : m_pool) if (t.joinable()) t.join();
	m_pool.clear();
}
