// FrameAvg.cpp — см. FrameAvg.h. Только стандартная библиотека C++.
#include "FrameAvg.h"
#include "AciPool.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

void FrameAverager::SetParams(const FaParams& p)
{
	FaParams q = p;
	q.tauS = std::min(std::max(q.tauS, 0.05), 1.5);
	q.thr = std::min(std::max(q.thr, 1.0), 10.0);
	q.winMm = std::min(std::max(q.winMm, 0.5), 3.0);
	q.sigmaPct = std::min(std::max(q.sigmaPct, 5), 80);
	q.mode = std::min(std::max(q.mode, 0), 2);
	q.thrLevels = std::min(std::max(q.thrLevels, 1.0), 40.0);
	if (q.on && !m_p.on) m_reset = true;    // включили — начать с текущего кадра
	m_p = q;
}

void FrameAverager::TakeTiming(double& avgMs, double& maxMs)
{
	avgMs = m_tCnt ? m_tSum / m_tCnt : 0;
	maxMs = m_tMax;
	m_tSum = 0; m_tMax = 0; m_tCnt = 0;
}

static int FaClampI(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 15.12: input sample -> 8.8 (x*256) and -> 8 bits; uint8_t - as before, uint16_t - 8.8 input (ProcessF)
static inline int FaX256(uint8_t v) { return (int)v << 8; }
static inline int FaX256(uint16_t v) { return (int)v; }
static inline uint8_t FaX8(uint8_t v) { return v; }
static inline uint8_t FaX8(uint16_t v) { const int y = ((int)v + 128) >> 8; return (uint8_t)(y > 255 ? 255 : y); }
static inline void FaCopy(const uint8_t* in, uint8_t* out, size_t n) { if (out != in) memcpy(out, in, n); }
static inline void FaCopy(const uint16_t* in, uint8_t* out, size_t n) { for (size_t i = 0; i < n; i++) out[i] = FaX8(in[i]); }

void FrameAverager::Process(const uint8_t* in, int B, int P, int pitch, const FaGeom& g, long long tUs, uint8_t* out)
{
	ProcessT(in, B, P, pitch, g, tUs, out);
}

void FrameAverager::ProcessF(const float* in, int B, int P, int pitch, const FaGeom& g, long long tUs, uint8_t* out)
{
	const size_t n = (size_t)B * pitch;
	m_x16.resize(n);
	for (size_t i = 0; i < n; i++)
	{
		float v = in[i] * 256.0f;
		v = v < 0.0f ? 0.0f : (v > 65280.0f ? 65280.0f : v);
		m_x16[i] = (uint16_t)std::lrint(v);
	}
	ProcessT(m_x16.data(), B, P, pitch, g, tUs, out);
}

void FrameAverager::ProcessX16(const uint16_t* in, int B, int P, int pitch, const FaGeom& g, long long tUs, uint8_t* out)
{
	ProcessT(in, B, P, pitch, g, tUs, out);
}

template<class T>
void FrameAverager::InitT(const T* in, int B, int P, int pitch, long long tUs, uint8_t* out)
{
	m_B = B; m_P = P;
	const size_t N = (size_t)B * P;
	m_S.resize(N); m_A.resize(N); m_R.resize(N); m_flag.assign(N, 0); m_C.resize(P);
	for (int b = 0; b < B; b++)
	{
		const T* x = in + (size_t)b * pitch;
		uint16_t* S = m_S.data() + (size_t)b * P;
		for (int p = 0; p < P; p++) S[p] = (uint16_t)FaX256(x[p]);
		FaCopy(x, out + (size_t)b * pitch, pitch);
	}
	m_tPrev = tUs; m_dtEma = 0; m_n = 1;
	m_sigma = 0; m_sigmaInit = false;
	for (int z = 0; z < FA_ZONES; z++) { m_sigZ[z] = 0; m_sigZInit[z] = false; m_eInZ[z] = m_eOutZ[z] = 0; m_subDZ[z].clear(); }
	m_mulRow.assign(P, 0); m_capRow.assign(P, 0); m_motCol.assign(P, 0);
	m_kmin256 = 0; m_tabThr = -1;
	// подвыборка ~40 x 50 отсчётов
	const int sb = std::max(1, B / 40), sp = std::max(1, P / 50);
	m_sub.clear();
	for (int b = 0; b < B; b += sb) for (int p = 0; p < P; p += sp) m_sub.push_back(b * P + p);
	m_subD.assign(m_sub.size(), 0.f);
	m_subPrevX.resize(m_sub.size()); m_subPrevY.resize(m_sub.size()); m_subPrevF.assign(m_sub.size(), 0); m_subPrevS.resize(m_sub.size());
	for (size_t i = 0; i < m_sub.size(); i++)
	{
		int b = m_sub[i] / P, p = m_sub[i] % P;
		m_subPrevX[i] = m_subPrevY[i] = FaX8(in[(size_t)b * pitch + p]);
		m_subPrevS[i] = (uint16_t)FaX256(in[(size_t)b * pitch + p]);
	}
	m_eIn = m_eOut = 0; m_eOut8 = 0; m_outNow = m_rest = 0;
	m_movingSince = -1; m_stopT = -1; m_armed = m_pending = false;
	m_st = FaStats();
	m_st.frames = 1; m_st.beams = B; m_st.points = P;
	m_st.kMean = m_st.kLo = m_st.kHi = 1.0;     // first frame taken as is
	m_reset = false;
}

template<class T>
void FrameAverager::ProcessT(const T* in, int B, int P, int pitch, const FaGeom& g, long long tUs, uint8_t* out)
{
	if (!m_p.on || B < 1 || P < 2)
	{
		FaCopy(in, out, (size_t)B * pitch);
		m_reset = true;
		return;
	}
	auto t0 = std::chrono::steady_clock::now();
	m_g = g;
	// окно в лучах и точках (пересчёт на каждом кадре — дёшево; меняется с геометрией и win)
	m_wb = std::min(B, std::max(1, (int)std::lround(m_p.winMm / std::max(g.beamPitchMm, 1e-3))));
	m_wp = std::min(P, std::max(1, (int)std::lround(m_p.winMm / std::max(g.dzMm, 1e-4))));
	if (m_reset || B != m_B || P != m_P)
	{
		InitT(in, B, P, pitch, tUs, out);
		m_st.wb = m_wb; m_st.wp = m_wp;
	}
	else
	{
		// --- раз на кадр: Δt, kmin, таблица k(m), множитель для m ---
		long long dt = tUs - m_tPrev;
		m_tPrev = tUs;
		if (dt <= 0) dt = m_dtEma > 0 ? m_dtEma : 16667;
		m_dtEma = (m_dtEma == 0) ? dt : m_dtEma + (dt - m_dtEma) / 8;
		const double kmin = 1.0 - std::exp(-(m_dtEma * 1e-6) / m_p.tauS);
		const int k256 = FaClampI((int)std::lround(kmin * 256.0), 1, 256);
		if (k256 != m_kmin256 || m_tabThr != m_p.thr)
		{
			// индекс m: шаг T/64; idx <= 64 -> kmin; idx >= 128 -> 1; между — линейно
			for (int i = 0; i < 256; i++)
				m_k[i] = (uint16_t)(i <= 64 ? k256 : i >= 128 ? 256 : k256 + ((256 - k256) * (i - 64)) / 64);
			m_kmin256 = k256; m_tabThr = m_p.thr;
		}
		const int N = m_wb * m_wp;
		// m = D/σt в шагах T/64: mi = min(sum, cap) * mul >> 16; значим только диапазон [64, 128] (k линейно) и признак mi > 64
		// BUGS п.2а (26.11): σt по зонам глубины -> множитель и ограничение на КАЖДУЮ строку точек (линейно между центрами зон).
		// Зона без оценки берёт σt всего кадра. Раз на кадр, P значений — копейки.
		if (m_p.mode == 0)
		{
			// BUGS п.4: простой режим — T в уровнях яркости, одинаковый для всего кадра; σt не используется.
			// m = D/T: mi = D_sum*64/(T*N) — тот же целочисленный путь (множитель и ограничение одинаковы для всех строк)
			const double mm = 65536.0 * 64.0 / (m_p.thrLevels * N);
			const uint32_t mulp = (uint32_t)std::max(1.0, std::min(mm, 1.0e9));
			const uint32_t capp = (uint32_t)std::min(4.0e9 / std::max(1u, mulp), std::ceil(129.0 * 65536.0 / mulp) + 1.0);
			for (int p = 0; p < P; p++) { m_mulRow[p] = mulp; m_capRow[p] = capp; }
		}
		else if (m_p.mode == 1)
		{
			// σt на кадр (как до зон): один множитель из σt всего кадра
			uint32_t mulp = 0, capp = 0;
			if (m_sigmaInit)
			{
				const double mm = 65536.0 * 64.0 / (m_p.thr * m_sigma * N);
				mulp = (uint32_t)std::max(1.0, std::min(mm, 1.0e9));
				capp = (uint32_t)std::min(4.0e9 / std::max(1u, mulp), std::ceil(129.0 * 65536.0 / mulp) + 1.0);
			}
			for (int p = 0; p < P; p++) { m_mulRow[p] = mulp; m_capRow[p] = capp; }
		}
		else
		{
			double sz[FA_ZONES]; bool any = m_sigmaInit;
			for (int z = 0; z < FA_ZONES; z++) { sz[z] = m_sigZInit[z] ? m_sigZ[z] : m_sigma; any = any || m_sigZInit[z]; }
			const double zw = (double)P / FA_ZONES;
			for (int p = 0; p < P; p++)
			{
				uint32_t mulp = 0, capp = 0;
				if (any)
				{
					double pos = (p + 0.5) / zw - 0.5;                  // в единицах зон от центра зоны 0
					int z0 = (int)std::floor(pos); double f = pos - z0;
					if (z0 < 0) { z0 = 0; f = 0; }
					if (z0 >= FA_ZONES - 1) { z0 = FA_ZONES - 1; f = 0; }
					const double s = (z0 < FA_ZONES - 1) ? sz[z0] * (1.0 - f) + sz[z0 + 1] * f : sz[z0];
					if (s > 0)
					{
						const double mm = 65536.0 * 64.0 / (m_p.thr * s * N);
						mulp = (uint32_t)std::max(1.0, std::min(mm, 1.0e9));
						capp = (uint32_t)std::min(4.0e9 / std::max(1u, mulp), std::ceil(129.0 * 65536.0 / mulp) + 1.0);
					}
				}
				m_mulRow[p] = mulp; m_capRow[p] = capp;
			}
		}
		const uint32_t* __restrict mulRow = m_mulRow.data();
		const uint32_t* __restrict capRow = m_capRow.data();
		uint32_t* __restrict motCol = m_motCol.data();
		memset(motCol, 0, sizeof(uint32_t) * P);
		const int h1p = (m_wp - 1) / 2, h1b = (m_wb - 1) / 2, h2b = m_wb - 1 - h1b;

		// --- проходы 1+2: A = |x*256 - S| >> 8 прямо в строку с полями (края — повтор крайнего), затем суммы по окну точек ---
		// 22.12f (TASK_artus_studio_speed.md): both passes split over beam rows (m_pool, m_nt threads); integer sums -> same result
		const int nt = (m_pool && m_nt > 1 && B >= 64) ? (std::min)(m_nt, B / 16) : 1;
		auto runParts = [&](const std::function<void(int)>& f) { if (nt <= 1) f(0); else m_pool->Parts(nt, f); };
		m_rowPad.resize((size_t)P + m_wp);
		runParts([&, B, P, pitch, h1p, in](int part)
		{
		const int bb0 = (int)((long long)B * part / nt), bb1 = (int)((long long)B * (part + 1) / nt);
		std::vector<uint8_t> padOwn;
		if (part > 0) padOwn.resize((size_t)P + m_wp);
		for (int b = bb0; b < bb1; b++)
		{
			const T* __restrict x = in + (size_t)b * pitch;
			const uint16_t* __restrict S = m_S.data() + (size_t)b * P;
			uint8_t* __restrict pad = part > 0 ? padOwn.data() : m_rowPad.data();
			uint8_t* __restrict mid = pad + h1p;
			for (int p = 0; p < P; p++)
			{
				int d = FaX256(x[p]) - (int)S[p];
				mid[p] = (uint8_t)((d < 0 ? -d : d) >> 8);
			}
			for (int j = 0; j < h1p; j++) pad[j] = mid[0];
			for (int j = h1p + P; j < P + m_wp - 1; j++) pad[j] = mid[P - 1];
			uint16_t* __restrict R = m_R.data() + (size_t)b * P;
			uint32_t s = 0;
			for (int j = 0; j < m_wp; j++) s += pad[j];
			R[0] = (uint16_t)s;
			for (int p = 1; p < P; p++) { s += pad[p + m_wp - 1]; s -= pad[p - 1]; R[p] = (uint16_t)s; }
		}
		});
		// --- проход 3: сумма по окну лучей (скользящая) + обновление состояния ---
		const int sb = std::max(1, B / 40), sp = std::max(1, P / 50);
		m_subD.clear();
		for (int z = 0; z < FA_ZONES; z++) m_subDZ[z].clear();
		const float invN = 1.0f / N;
		long long motion = 0;
		long long kSum = 0; int kLo = 256, kHi = 0;     // 15.12c: statistics of k only (the state update is unchanged)
		struct Part { std::vector<uint32_t> C, mot; std::vector<float> d, dz[FA_ZONES]; long long motion = 0, kSum = 0; int kLo = 256, kHi = 0; };
		std::vector<Part> parts(nt);
		runParts([&, B, P, pitch, mulRow, capRow, h1b, h2b, sb, sp, invN, in, out](int part)     // scalars by value: loads hoisted as before
		{
		Part& pt = parts[part];
		const int bb0 = (int)((long long)B * part / nt), bb1 = (int)((long long)B * (part + 1) / nt);
		uint32_t* C; uint32_t* __restrict motColP;
		if (part == 0) { C = m_C.data(); motColP = motCol; }
		else { pt.C.resize(P); pt.mot.assign(P, 0); C = pt.C.data(); motColP = pt.mot.data(); }
		std::vector<float>& subD = part == 0 ? m_subD : pt.d;
		std::vector<float>* subDZ = part == 0 ? m_subDZ : pt.dz;
		memset(C, 0, sizeof(uint32_t) * P);
		for (int j = -h1b; j <= h2b; j++)
		{	// window sum of the first row of the part (part 0: as before; others: the same sum as the sliding one, integer)
			const uint16_t* R = m_R.data() + (size_t)FaClampI(bb0 + j, 0, B - 1) * P;
			for (int p = 0; p < P; p++) C[p] += R[p];
		}
		long long motion = 0;
		long long kSum = 0; int kLo = 256, kHi = 0;
		for (int b = bb0; b < bb1; b++)
		{
			if (b > bb0)
			{
				const uint16_t* Ra = m_R.data() + (size_t)FaClampI(b + h2b, 0, B - 1) * P;
				const uint16_t* Rs = m_R.data() + (size_t)FaClampI(b - 1 - h1b, 0, B - 1) * P;
				for (int p = 0; p < P; p++) C[p] = C[p] + Ra[p] - Rs[p];
			}
			if (b % sb == 0)        // D на подвыборке (до обновления S) — для σt; только отсчёты с сигналом (яркость 12..245):
			{                       // тёмные области (анэхогенные, без сигнала) почти без шума занижали σt (записи 26.11)
				const uint16_t* Sv = m_S.data() + (size_t)b * P;
				for (int p = 0; p < P; p += sp)
				{
					const int lv = Sv[p] >> 8;
					if (lv >= 12 && lv <= 245) { const float dv = C[p] * invN; subD.push_back(dv); subDZ[p * FA_ZONES / P].push_back(dv); }
				}
			}
			const T* __restrict x = in + (size_t)b * pitch;
			uint8_t* __restrict o = out + (size_t)b * pitch;
			uint16_t* __restrict S = m_S.data() + (size_t)b * P;
			uint8_t* __restrict F = m_flag.data() + (size_t)b * P;
			const uint32_t* __restrict Cc = C;
			const int kmin = m_kmin256, kspan = 256 - m_kmin256;
			int mrow = 0, krow = 0, klo = 256, khi = 0;
			// без таблицы и ветвлений (векторизуется): k = kmin + (256-kmin)*(clamp(mi,64,128)-64)/64 — то же, что таблица m_k
			for (int p = 0; p < P; p++)
			{
				uint32_t s = Cc[p];
				const uint32_t cp = capRow[p];
				s = s < cp ? s : cp;
				int mi = (int)((s * mulRow[p]) >> 16);
				const int f = mi > 64 ? 1 : 0;
				mi = mi < 64 ? 64 : (mi > 128 ? 128 : mi);
				const int k = kmin + ((kspan * (mi - 64)) >> 6);
				F[p] = (uint8_t)f; mrow += f; motColP[p] += (uint32_t)f;
				krow += k; klo = k < klo ? k : klo; khi = k > khi ? k : khi;
				const int sv = S[p];
				const int d = FaX256(x[p]) - sv;
				int sn = sv + ((k * d + 128) >> 8);       // остаётся между S и x*256 (см. отчёт) — в диапазоне 0..65280
				sn = sn < 0 ? 0 : (sn > 65535 ? 65535 : sn);
				S[p] = (uint16_t)sn;
				const int y = (sn + 128) >> 8;
				o[p] = (uint8_t)(y > 255 ? 255 : y);
			}
			motion += mrow; kSum += krow; kLo = klo < kLo ? klo : kLo; kHi = khi > kHi ? khi : kHi;
			if ((const void*)out != (const void*)in && pitch > P) FaCopy(x + P, o + P, pitch - P);
		}
		pt.motion = motion; pt.kSum = kSum; pt.kLo = kLo; pt.kHi = kHi;
		});
		for (int part = 0; part < nt; part++)
		{	// parts in the row order: the subsample in the same order as one pass, integer sums
			const Part& pt = parts[part];
			motion += pt.motion; kSum += pt.kSum; kLo = pt.kLo < kLo ? pt.kLo : kLo; kHi = pt.kHi > kHi ? pt.kHi : kHi;
			if (part == 0) continue;
			for (int p = 0; p < P; p++) motCol[p] += pt.mot[p];
			m_subD.insert(m_subD.end(), pt.d.begin(), pt.d.end());
			for (int z = 0; z < FA_ZONES; z++) m_subDZ[z].insert(m_subDZ[z].end(), pt.dz[z].begin(), pt.dz[z].end());
		}
		m_n++;
		// --- σt: 20-й процентиль D по подвыборке, раз в 4 кадра (и сразу, если ещё не оценён), EMA ~1 с ---
		// Отступление от задания (защита от движения всего кадра): при доле движения > 50 % σt не пересчитывается;
		// рост σt медленный (EMA ~10 с), спад быстрый (EMA ~1 с); σt <= 12 уровней яркости.
		const double fracNow = (double)motion / ((double)B * P);
		bool anyZoneUninit = false;
		for (int z = 0; z < FA_ZONES; z++) anyZoneUninit = anyZoneUninit || !m_sigZInit[z];
		if (m_p.mode == 1)          // σt на кадр — только общий (как до зон)
		{
			if (!m_sigmaInit || ((m_n % 4) == 0 && fracNow <= 0.5)) SigmaUpdate(m_sigma, m_sigmaInit, m_subD, 100);
		}
		else if (m_p.mode == 2 && (!m_sigmaInit || anyZoneUninit || ((m_n % 4) == 0 && fracNow <= 0.5)))   // зоны (п.2а); простой режим σt не оценивает
		{
			const bool regular = (m_n % 4) == 0 && fracNow <= 0.5;
			if (!m_sigmaInit || regular) SigmaUpdate(m_sigma, m_sigmaInit, m_subD, 100);   // весь кадр (показ и запас)
			for (int z = 0; z < FA_ZONES; z++)                                              // BUGS п.2а: по зонам, те же правила
				if (!m_sigZInit[z] || regular) SigmaUpdate(m_sigZ[z], m_sigZInit[z], m_subDZ[z], 20);
		}
		// движение по зонам (из суммы по столбцам точек)
		for (int z = 0; z < FA_ZONES; z++)
		{
			const int p0 = z * P / FA_ZONES, p1 = (z + 1) * P / FA_ZONES;
			uint64_t s = 0;
			for (int p = p0; p < p1; p++) s += motCol[p];
			m_st.motionZ[z] = p1 > p0 ? 100.0 * (double)s / ((double)B * (p1 - p0)) : 0;
			m_st.sigmaZ[z] = m_sigZInit[z] ? m_sigZ[z] : 0;
		}
		m_st.frames = m_n; m_st.sigma = m_sigma; m_st.kmin = m_kmin256 / 256.0; m_st.dtMs = m_dtEma / 1000.0;
		m_st.wb = m_wb; m_st.wp = m_wp; m_st.beams = B; m_st.points = P;
		m_st.kMean = (double)kSum / ((double)B * P * 256.0); m_st.kLo = kLo / 256.0; m_st.kHi = kHi / 256.0;
		MetricsT(in, out, pitch, tUs, motion);
	}
	double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	m_tSum += ms; m_tCnt++; if (ms > m_tMax) m_tMax = ms;
}

// σt по подвыборке v: процентиль sigmaPct, 0.25..12 уровней; первый раз — сразу, дальше EMA: рост ~10 с, спад ~1 с.
// Меньше minN отсчётов с сигналом — не трогаем.
void FrameAverager::SigmaUpdate(double& sig, bool& init, std::vector<float>& v, size_t minN)
{
	if (v.size() < minN || v.empty()) return;
	size_t q = v.size() * (size_t)m_p.sigmaPct / 100;
	if (q >= v.size()) q = v.size() - 1;
	std::nth_element(v.begin(), v.begin() + q, v.end());
	const double sf = std::min(12.0, std::max(0.25, (double)v[q]));
	if (!init) { sig = sf; init = true; return; }
	const double tc = sf > sig ? 10.0 : 1.0;
	const double a = std::min(1.0, 4.0 * m_dtEma * 1e-6 / tc);
	sig += a * (sf - sig);
}

// метрики: движение, подавление шума, время успокоения (только из данных кадров и меток времени — одинаково офлайн)
template<class T>
void FrameAverager::MetricsT(const T* in, const uint8_t* out, int pitch, long long tUs, long long motion)
{
	const double frac = (double)motion / ((double)m_B * m_P);
	m_st.motionPct = frac * 100.0;
	// BUGS п.4: подавление шума — по S/256 (без округления до 8 бит); «мерцание на экране» — по 8-битному выходу y
	double sIn = 0, sOut = 0, sOut8 = 0; long long cnt = 0;
	double sInZ[FA_ZONES] = {}, sOutZ[FA_ZONES] = {}; long long cntZ[FA_ZONES] = {};
	for (size_t i = 0; i < m_sub.size(); i++)
	{
		const int idx = m_sub[i], b = idx / m_P, p = idx % m_P;
		const int x = FaX8(in[(size_t)b * pitch + p]), y = out[(size_t)b * pitch + p];
		const uint16_t sv = m_S[idx];
		const uint8_t f = m_flag[idx];
		if (!f && !m_subPrevF[i])
		{
			const double dx = x - m_subPrevX[i], dy = y - m_subPrevY[i], ds = ((double)sv - (double)m_subPrevS[i]) / 256.0;
			sIn += dx * dx; sOut += ds * ds; sOut8 += dy * dy; cnt++;
			const int z = p * FA_ZONES / m_P;
			sInZ[z] += dx * dx; sOutZ[z] += ds * ds; cntZ[z]++;
		}
		m_subPrevX[i] = (uint8_t)x; m_subPrevY[i] = (uint8_t)y; m_subPrevF[i] = f; m_subPrevS[i] = sv;
	}
	if (cnt > 0)
	{
		const double m8 = sOut8 / cnt;
		m_eOut8 = (m_eOut8 == 0 && m_eIn == 0) ? m8 : m_eOut8 + (m8 - m_eOut8) / 32;
	}
	// BUGS п.2а: подавление шума по зонам глубины
	for (int z = 0; z < FA_ZONES; z++)
	{
		if (cntZ[z] == 0) continue;
		const double mi = sInZ[z] / cntZ[z], mo = sOutZ[z] / cntZ[z];
		if (m_eInZ[z] == 0 && m_eOutZ[z] == 0) { m_eInZ[z] = mi; m_eOutZ[z] = mo; }
		else { m_eInZ[z] += (mi - m_eInZ[z]) / 32; m_eOutZ[z] += (mo - m_eOutZ[z]) / 32; }
		m_st.suppressionZ[z] = m_eOutZ[z] > 1e-9 ? std::sqrt(m_eInZ[z] / m_eOutZ[z]) : 999.0;
	}
	if (cnt > 0)
	{
		const double mIn = sIn / cnt, mOut = sOut / cnt;
		const double a = 1.0 / 32;
		if (m_eIn == 0 && m_eOut == 0) { m_eIn = mIn; m_eOut = mOut; }
		else { m_eIn += a * (mIn - m_eIn); m_eOut += a * (mOut - m_eOut); }
		m_st.suppression = m_eOut > 1e-9 ? std::sqrt(m_eIn / m_eOut) : 999.0;
		m_st.flicker = m_eOut8 > 1e-9 ? std::sqrt(m_eIn / m_eOut8) : 999.0;
		m_outNow = (m_outNow == 0) ? mOut : m_outNow + 0.25 * (mOut - m_outNow);
	}
	// «время успокоения»: движение > 30 % дольше 0.3 с, затем < 5 % -> остановка; конец — шум выхода <= 1.5 x уровня покоя
	if (frac > 0.30)
	{
		if (m_movingSince < 0) m_movingSince = tUs;
		if (tUs - m_movingSince >= 300000) m_armed = true;
		m_pending = false;
	}
	else
		m_movingSince = -1;
	if (m_armed && frac < 0.05) { m_stopT = tUs; m_armed = false; m_pending = true; }
	if (!m_pending && !m_armed && frac < 0.05 && cnt > 0)
		m_rest = (m_rest == 0) ? m_outNow : m_rest + (1.0 / 32) * (m_outNow - m_rest);
	if (m_pending && m_rest > 0 && m_outNow <= 2.25 * m_rest)   // (1.5)^2 — сравнение дисперсий
	{
		m_st.settleS = (tUs - m_stopT) * 1e-6;
		m_pending = false;
	}
}
