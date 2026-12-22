// FrameAvg.h — адаптивное усреднение кадров (FA) ArtUs Studio, шаг 2 (C:\rx, TASK_artus_studio_step2_frame_averaging.md, 26.11.2026).
// Без зависимостей от UI и SDK: тот же код в программе и в офлайн-утилите fa_offline.exe (результат побитно одинаков
// при одинаковых входных кадрах, метках времени и параметрах).
//
// Работает на сетке лучей (лучи x точки), на каждом кадре сбора, до скан-конвертера.
// Состояние S — uint16 на отсчёт, фиксированная точка 8.8. На отсчёт: d = x*256 - S; A = |d|>>8;
// D = среднее A по окну wb лучей x wp точек (скользящие суммы, края — повтор крайнего); m = D/σt (через множитель раз на кадр);
// k = k(m) из таблицы на 256 значений (k = kmin при m <= T, линейно до 1 при m >= 2T; kmin = 1 - exp(-Δt/τ), Δt — сглаженный
// интервал между кадрами); S += k*d/256 (целочисленно, с округлением); флаг движения m > T; выход (S+128)>>8.
// σt — 20-й процентиль D по подвыборке, раз в 4 кадра, EMA ~1 с.
#pragma once

#include <cstdint>
#include <vector>

struct FaParams
{
	bool on = true;
	double tauS = 0.30;     // τ в покое, с (0.05..1.5)
	double thr = 3.0;       // порог движения T, единиц σt (1..10)
	double winMm = 1.0;     // окно сглаживания, мм (0.5..3)
	int sigmaPct = 20;      // процентиль D для σt, % (задание: 20; [fa] sigma_pct, 5..80)
	// BUGS п.4 (26.11): режим. 0 simple — порог T в уровнях яркости, одинаковый для кадра, σt не оценивается (по умолчанию);
	// 1 sigma — T в единицах σt, один σt на кадр; 2 zones — σt по 16 зонам глубины (п.2а). [fa] mode=simple|sigma|zones
	int mode = 0;
	double thrLevels = 10;  // простой режим: порог T, уровней яркости (1..40)
};

// 15.12c (C:\rx\TASK_artus_studio_fa_order.md): input in dB (ACI chain, FA before LCC on the native I+Q grid).
// Level L = 20*lg(|I+jQ| + 0.5) lies in -6.03..+93.33 dB (int16 I, Q). Mapping to the 8.8 input of the algorithm:
// u = (L + FA_DB_OFFSET) * FA_DB_LEVELS "levels" (0.59..254.9 for that range, no clipping), x256 = round(u * 256).
// 1 level = 1/2.56 = 0.390625 dB; threshold thr_db -> thrLevels = thr_db * 2.56; quantisation step 1/655.36 dB.
static const float FA_DB_OFFSET = 6.25f;        // dB
static const float FA_DB_LEVELS = 2.56f;        // levels per dB
static const float FA_DB_X256 = 655.36f;        // FA_DB_LEVELS * 256
inline uint16_t FaDbToX256(float L)
{
	float v = (L + FA_DB_OFFSET) * FA_DB_X256;
	v = v < 0.0f ? 0.0f : (v > 65280.0f ? 65280.0f : v);
	return (uint16_t)(int)(v + 0.5f);       // v >= 0: round half up
}
inline float FaX256ToDb(int s) { return (float)s / FA_DB_X256 - FA_DB_OFFSET; }

struct FaGeom
{
	double beamPitchMm = 0.15;  // шаг лучей, мм
	double dzMm = 0.0385;       // шаг точек по глубине, мм
};

static const int FA_ZONES = 16;     // BUGS п.2а: зоны по глубине (точкам) для σt и метрик

struct FaStats
{
	long long frames = 0;       // кадров с последнего сброса
	double motionPct = 0;       // доля отсчётов с m > T в последнем кадре, %
	double suppression = 0;     // во сколько раз временной шум выхода меньше входа — по S/256, без округления до 8 бит (0 — неизвестно)
	double flicker = 0;         // «мерцание на экране»: то же по 8-битному выходу (больше suppression из-за округления)
	double settleS = -1;        // последнее «время успокоения», с (-1 — не было)
	double sigma = 0;           // σt (единицы яркости 0..255)
	double kmin = 0;            // текущий kmin
	double dtMs = 0;            // сглаженный интервал между кадрами, мс
	double msAvg = 0, msMax = 0;    // время Process за период (с прошлого TakeTiming)
	int wb = 0, wp = 0;         // окно в лучах и точках
	int beams = 0, points = 0;
	// BUGS п.2а (26.11): по зонам глубины (зона z — точки [z*P/16, (z+1)*P/16))
	double kMean = 0, kLo = 0, kHi = 0; // 15.12c: weight of the new frame in the last frame (k/256): mean, min, max over all samples
	double sigmaZ[FA_ZONES] = {};       // σt зоны (0 — ещё не оценён)
	double motionZ[FA_ZONES] = {};      // доля движения в зоне в последнем кадре, %
	double suppressionZ[FA_ZONES] = {}; // подавление шума в зоне (0 — неизвестно)
};

class AciPool;     // AciPool.h
class FrameAverager
{
public:
	void SetParams(const FaParams& p);
	FaParams Params() const { return m_p; }
	void Reset() { m_reset = true; }
	// in/out: beams строк по pitch байт (как input Usgfw2); в out пишутся первые points байт каждой строки, остальное копируется.
	// tUs — метка времени кадра, мкс (важны только разности). При p.on == false — копия и сброс состояния.
	void Process(const uint8_t* in, int beams, int points, int pitch, const FaGeom& g, long long tUs, uint8_t* out);
	// 15.12 (ACI chain, mode adaptive): float gray 0..255 (before rounding to 8 bits). Input in 8.8 fixed point:
	// x256 = round(g*256) (0..65280); for integer g the result is bitwise the same as Process on uint8 input.
	// in/out: beams rows of pitch elements (in - float, out - bytes).
	void ProcessF(const float* in, int beams, int points, int pitch, const FaGeom& g, long long tUs, uint8_t* out);
	// 15.12c: input already in 8.8 (0..65280), e.g. FaDbToX256(L); State() - averaged 8.8 value S per sample (beams*points)
	void ProcessX16(const uint16_t* in, int beams, int points, int pitch, const FaGeom& g, long long tUs, uint8_t* out);
	const std::vector<uint16_t>& State() const { return m_S; }
	const std::vector<uint8_t>& Motion() const { return m_flag; }   // beams*points, 1 — движение (m > T)
	FaStats Stats() const { return m_st; }
	void TakeTiming(double& avgMs, double& maxMs);                  // среднее/макс времени Process с прошлого вызова (сброс)
	// 22.12f (TASK_artus_studio_speed.md): passes split over beam rows in nt threads of pool (null / 1 - one thread); same result
	void SetPool(AciPool* pool, int nt) { m_pool = pool; m_nt = nt < 1 ? 1 : nt; }
private:
	AciPool* m_pool = nullptr;
	int m_nt = 1;
	// T = uint8_t (x*256) or uint16_t (8.8 input, ProcessF)
	template<class T> void ProcessT(const T* in, int beams, int points, int pitch, const FaGeom& g, long long tUs, uint8_t* out);
	template<class T> void InitT(const T* in, int beams, int points, int pitch, long long tUs, uint8_t* out);
	template<class T> void MetricsT(const T* in, const uint8_t* out, int pitch, long long tUs, long long motion);
	std::vector<uint16_t> m_x16;        // ProcessF: 8.8 input
	FaParams m_p;
	bool m_reset = true;
	int m_B = 0, m_P = 0;
	FaGeom m_g;
	int m_wb = 1, m_wp = 1;
	std::vector<uint16_t> m_S;          // B*P
	std::vector<uint8_t> m_A;           // B*P
	std::vector<uint16_t> m_R;          // B*P: суммы по точкам
	std::vector<uint32_t> m_C;          // P: сумма по окну лучей
	std::vector<uint8_t> m_flag;        // B*P
	std::vector<uint8_t> m_rowPad;      // P + wp
	uint16_t m_k[256] = {};
	int m_kmin256 = 0;
	double m_tabThr = -1;
	long long m_tPrev = 0, m_dtEma = 0; // мкс
	long long m_n = 0;                  // кадров с сброса
	double m_sigma = 0;                 // σt по всему кадру (для показа и запаса, если зона ещё не оценена)
	bool m_sigmaInit = false;
	// BUGS п.2а: σt по зонам глубины; множитель m — на строку точек (линейно между центрами зон)
	double m_sigZ[FA_ZONES] = {};
	bool m_sigZInit[FA_ZONES] = {};
	std::vector<float> m_subDZ[FA_ZONES];   // D подвыборки по зонам (текущий кадр)
	std::vector<uint32_t> m_mulRow, m_capRow;   // P
	std::vector<uint32_t> m_motCol;          // P: число отсчётов с движением в столбце точек (за кадр)
	double m_eInZ[FA_ZONES] = {}, m_eOutZ[FA_ZONES] = {};
	void SigmaUpdate(double& sig, bool& init, std::vector<float>& v, size_t minN);
	// подвыборка ~2000 отсчётов (сетка) для σt и метрик
	std::vector<int> m_sub;             // индексы b*P+p
	std::vector<float> m_subD;          // D на подвыборке (текущий кадр)
	std::vector<uint8_t> m_subPrevX, m_subPrevY, m_subPrevF;
	std::vector<uint16_t> m_subPrevS;   // S на подвыборке (подавление шума по S/256)
	double m_eOut8 = 0;                 // EMA (y-yprev)^2 по 8-битному выходу — «мерцание»
	double m_eIn = 0, m_eOut = 0;       // EMA (x-xprev)^2 и (y-yprev)^2 в точках без движения
	double m_outNow = 0, m_rest = 0;    // текущий (EMA 1/4) и «покой» (EMA) шум выхода
	long long m_movingSince = -1, m_stopT = -1;
	bool m_armed = false, m_pending = false;
	FaStats m_st;
	double m_tSum = 0, m_tMax = 0; long long m_tCnt = 0;
};
