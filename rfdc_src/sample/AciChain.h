// AciChain.h — тракт отображения «как reference» поверх Hilbert I+Q ArtUs (GDR-1, шаг 2; задание ACI chain task of 11.12).
// Эталон: C:\rx\aci_chain\aci_chain.py (render). Порядок операций тот же:
// Все числа цепочки — AciConsts (ini [aci]); ниже — значения по умолчанию.
//   1) L = 20·lg(|I + jQ| + 0,5);  2) x = L − P_cal(z) + T(z);
//   3) гаусс (sigma = шаг выхода / шаг входа / 2,355 по каждой оси, края — повтор) + билинейная выборка на растр reference
//      (считается только в узлах выхода: разделимое ядро «гаусс ⊗ билинейные веса»);
//   4) TGC(z): pou (по умолчанию: линейная интерполяция по узлам + гаусс σ = 0,5 интервала) или bump (сумма гауссов, для сравнения);
//   5) серый = clip(round(68,5 + 256/DR·(x + (G − 46) + TGC(z))), 0, 255).
// Без зависимостей от UI и SDK: тот же файл собирается в ArtUs Studio и в офлайн-тест (tools\acitest).
#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>
#include "AciPool.h"       // 22.12f: persistent worker threads (TASK_artus_studio_speed.md)
#include "FrameAvg.h"      // 15.12b: frame averaging in the ACI chain, mode adaptive (FrameAverager::ProcessF)

static const int ACI_TGC_MAX = 16;                       // предел числа ползунков (ini [aci] tgc_count — 1..16)

// Константы цепочки (задание п.7): все — из ini [aci], здесь только значения по умолчанию, как в aci_chain.py.
struct AciConsts
{
	double gainMin = 20, gainMax = 80, gainStep = 1, gainDefault = 46;
	double gainRef = 46;                // G_REF: опорное G, 1 ед. = 1 дБ
	double drMin = 36, drMax = 102, drStep = 6, drDefault = 60;
	double pivotGray = 68.5;            // PIVOT_GRAY: серый опорной точки DR
	int tgcCount = 8;                   // число ползунков TGC
	double tgcRangeDb = 27.5;           // TGC_SLIDER_RANGE_DB: ход каждого ползунка ±
	double tgcSigmaFrac = 0.5;          // pou: σ сглаживания в долях интервала
	double tgcBumpSigmaFrac = 0.68;     // bump: σ горба в долях интервала
	double linePitchMm = 0.151;         // ACI_LINE_PITCH_MM
	double samplePitchMm = 40.0 / 624.0;// ACI_SAMPLE_PITCH_MM = 40/624 = 0,0641025641 мм (не округлять: иначе сдвигаются узлы растра)
	double aaFwhmFrac = 1.0;            // FWHM антиалиасинга в шагах выходного растра (σ = frac·шаг_выхода/шаг_входа/2,355); 0 — без сглаживания
	double levelFloor = 0.5;            // добавка к огибающей перед логарифмом: 20·lg(|I+jQ| + floor)
	bool operator==(const AciConsts& o) const;
	bool operator!=(const AciConsts& o) const { return !(*this == o); }
	std::wstring Check() const;         // пусто — допустимо; иначе текст ошибки
	std::wstring Diff(const AciConsts& o) const;   // «имя: было -> стало; …» для сообщения
};

// LCC (14.12, C:\rx\TASK_artus_studio_lcc.md): local speckle contrast compression on level L (dB), native I+Q grid,
// before x = L - P_cal + T. Reference: C:\rx\aci_chain\lcc.py. Ranges/defaults come from ini [lcc]; values here are defaults only.
static const double LCC_KNEE_OFF = 99.0;                   // knee_db >= 99 -> no knee (y = m + k*d everywhere)
// 15.12b knee mode (lcc.py knee_mode): flat |d| > knee -> m + sign(d)*(k*knee + |d| - knee);
// return: knee < |d| <= 2*knee -> m + sign(d)*(k*knee + (2-k)*(|d| - knee)), |d| > 2*knee -> m + d; return_bright: return for d > 0, flat for d < 0
enum { LCC_KNEE_FLAT = 0, LCC_KNEE_RETURN = 1, LCC_KNEE_RETURN_BRIGHT = 2 };
const wchar_t* LccKneeModeName(int m);     // "flat" / "return" / "return_bright"
int LccKneeModeFromName(const wchar_t* s); // -1 - unknown
struct LccConsts
{
	double kMin = 0.40, kMax = 1.00;   // k = DR / Detail DR, limited to kMin..kMax (15.12b: k is derived, no k slider)
	double detailMin = 36, detailMax = 150, detailStep = 2, detailDefault = 78;   // Detail DR, dB
	double kneeMin = 3, kneeMax = 30, kneeStep = 1, kneeDefault = 12;   // slider position after kneeMax = "off" (99)
	double windowMin = 0.5, windowMax = 4.0, windowStep = 0.1, windowDefault = 1.5;   // mm (FWHM of the local mean)
	bool operator==(const LccConsts& o) const;
	bool operator!=(const LccConsts& o) const { return !(*this == o); }
	std::wstring Check() const;         // empty = valid
	std::wstring Diff(const LccConsts& o) const;
	double KFor(double dr, double detailDr) const;     // k = DR / Detail DR within kMin..kMax (Detail DR <= DR -> kMax = 1)
};
struct LccParams
{
	bool on = false;                    // ini [lcc] enabled (default 0)
	double k = 0.68;                    // contrast factor for |d| <= knee (application: = c.KFor(DR, detailDr); tests: set directly)
	double detailDr = 78;               // Detail DR, dB (ini [lcc] detail_dr)
	int kneeMode = LCC_KNEE_RETURN_BRIGHT;   // ini [lcc] knee_mode
	double kneeDb = 12;                 // >= LCC_KNEE_OFF: no knee
	double windowMm = 1.5;              // FWHM of the local mean, mm
	bool iqBias = false;                // iq_bias_fix: I,Q += 0.5 before L (FPGA truncation, NOISE-2)
	LccConsts c;
	bool operator==(const LccParams& o) const { return on == o.on && k == o.k && detailDr == o.detailDr && kneeMode == o.kneeMode && kneeDb == o.kneeDb && windowMm == o.windowMm && iqBias == o.iqBias && c == o.c; }
	bool operator!=(const LccParams& o) const { return !(*this == o); }
};

struct AciParams
{
	double gain = 46;                   // gain_min..gain_max, 1 ед. = 1 дБ
	double dr = 60;                     // dr_min..dr_max
	double tgc[ACI_TGC_MAX] = {};      // ±tgc_range_db; используются первые c.tgcCount
	int tgcMode = 1;                    // 1 — pou (по умолчанию, как reference по снимкам 10.12), 0 — bump (для сравнения)
	bool raster = true;                 // true — растр reference (сглаживание + выборка), false — полная детализация
	AciConsts c;                       // константы цепочки (ini [aci])
	LccParams lcc;                      // LCC (ini [lcc])
	// 24.12 (TASK_artus_studio_speed2.md, 2.2): ini [aci] axial_avg 1..3 - the power I^2 + Q^2 averaged over f consecutive samples of
	// the beam before the log (mean, not decimation); the chain then runs on S / f rows, dz f, z0 + dz (f - 1) / 2. 1 - as before.
	int axialAvg = 1;
	// 25.12 (TASK_artus_studio_noise.md, item 1): Noise reduction 0..100 % (ini [aci] noise_reduction), on level L after FA, before LCC:
	// s = 10 lg[gauss(10^(L/10))] - N(z) (gauss FWHM 0.6 mm in depth, 0.8 mm across), L' = L + 10 lg max(1 - a 10^(-s/10), 0.001),
	// a = 2 * nrPct / 100; N(z) - AciChain::SetNoise (noise_*.csv of the active set); 0 or no N(z) - as before, bit for bit
	double nrPct = 0;
	bool operator==(const AciParams& o) const;
	bool operator!=(const AciParams& o) const { return !(*this == o); }
};

struct AciProfile                     // профиль z_mm -> дБ (CSV «z_mm,P_dB», комментарии «#»)
{
	std::vector<double> z, v;
	std::wstring path;
	bool Load(const std::wstring& file, std::wstring* err);
	bool Valid() const { return z.size() >= 2 && z.size() == v.size(); }
	double At(double zmm) const;        // как np.interp: линейно, за краями — крайнее значение
};

// Геометрия входного кадра I/Q. Отсчёт (точка l, луч c) лежит в I[c*beamStride + l*sampleStride] (в int16).
struct AciInput
{
	const int16_t* I = nullptr;
	const int16_t* Q = nullptr;
	ptrdiff_t beamStride = 0, sampleStride = 0;
	int L = 0, R = 0;                   // точек на луч, лучей
	double dzMm = 0.01925, dxMm = 0.1;  // шаг по глубине и по лучам
	double z0Mm = 0;                    // глубина первой точки (для P_cal и T)
	const float* Lsrc = nullptr;        // 15.12c: level L [L][R] (dB, without -P + T) instead of I/Q (Freeze: averaged L recomputed)
};

// ---------- frame averaging in the ACI chain ----------
// 15.12c order (ini [aci_fa] order):
//   before_lcc (default): L -> FA -> LCC -> x -> gray. FA on level L (dB, float) on the native I+Q grid [L][R].
//   after_gray (15.12b, for A/B): L -> LCC -> x -> gray -> FA on float gray of the output raster [nx][nz], then 8 bits.
// mode off | trad1..3: y <- y + a*(x - y), a = 1 - exp(-dt/tau), dt - actual interval between I+Q frames |
// adaptive: FrameAverager (FrameAvg.cpp, mode simple) with ini [aci_fa] tau_adaptive_s / thr_adaptive_db / win_adaptive_mm.
//   before_lcc: input FaDbToX256(L) (FrameAvg.h), threshold thr_db * 2.56 levels, window on the I+Q grid (dz, dx).
//   after_gray: input = gray (ProcessF), threshold thr_db * 256 / DR levels, window on the output raster.
enum { ACI_FA_OFF = 0, ACI_FA_TRAD1 = 1, ACI_FA_TRAD2 = 2, ACI_FA_TRAD3 = 3, ACI_FA_ADAPTIVE = 4, ACI_FA_MODES = 5 };
enum { ACI_FA_BEFORE_LCC = 0, ACI_FA_AFTER_GRAY = 1 };
const wchar_t* AciFaOrderName(int o);         // "before_lcc" / "after_gray" (ini)
const wchar_t* AciFaOrderTitle(int o);        // "Before LCC" / "After gray" (interface)
int AciFaOrderFromName(const wchar_t* s);     // -1 - unknown
const wchar_t* AciFaModeName(int m);          // "off" "trad1" "trad2" "trad3" "adaptive" (ini)
const wchar_t* AciFaModeTitle(int m);         // "Off" "Traditional 1" ... "Adaptive" (interface)
int AciFaModeFromName(const wchar_t* s);      // -1 - unknown
struct AciFaParams
{
	int mode = ACI_FA_OFF;
	int order = ACI_FA_BEFORE_LCC;     // ini [aci_fa] order
	double tauMs[3] = { 16, 27, 50 };   // ini [aci_fa] tau_trad1_ms .. tau_trad3_ms
	double tauAdS = 0.20;               // adaptive: ini [aci_fa] tau_adaptive_s
	double thrAdDb = 2.34;              // adaptive: ini [aci_fa] thr_adaptive_db (2.34 dB = 10 levels at DR 60)
	double winAdMm = 1.00;              // adaptive: ini [aci_fa] win_adaptive_mm
	FaParams AdParams(double dr) const; // FrameAverager parameters (simple); dr - DR for after_gray
	bool operator==(const AciFaParams& o) const;
	bool operator!=(const AciFaParams& o) const { return !(*this == o); }
};
class AciFa
{
public:
	void SetParams(const AciFaParams& p);      // other mode or order -> reset
	void SetThreads(int n) { m_threads = n < 1 ? 1 : (n > 8 ? 8 : n); }   // 22.12f (TASK_artus_studio_speed.md): adaptive before_lcc split over rows
	const AciFaParams& Params() const { return m_p; }
	bool Active() const { return m_p.mode != ACI_FA_OFF; }
	bool BeforeLcc() const { return m_p.order == ACI_FA_BEFORE_LCC; }
	void Reset() { m_reset = true; }
	// after_gray: gT float gray [nx][nz] (0..255, beam rows), outT: bytes [nx][nz]; dr - DR (threshold of adaptive in levels);
	// tUs - acquisition time of the frame, us
	void Process(const float* gT, int nx, int nz, double dxMm, double dzMm, long long tUs, uint8_t* outT, double dr = 60);
	// before_lcc: x - level L [L][R] (dB, rows = depth), replaced by the averaged L; dz - depth step, dx - beam step
	void ProcessL(float* x, int L, int R, double dzMm, double dxMm, long long tUs);
	// averaged L [L][R] of the last ProcessL (Freeze: recompute from it); empty - none
	const std::vector<float>& AvgL() const { return m_p.mode == ACI_FA_ADAPTIVE ? m_lAd : m_y; }
	bool HasAvgL() const { return m_haveL && m_frames > 0; }
	int AvgLRows() const { return m_nz; }       // L of AvgL
	int AvgLCols() const { return m_nx; }       // R of AvgL
	long long Frames() const { return m_frames; }   // since the last reset
	double LastDtMs() const { return m_dtMs; }
	double LastAlpha() const { return m_alpha; }
	double LastMs() const { return m_ms; }
	FaStats AdStats() const { return m_ad.Stats(); }
	// 24.12c (TASK_artus_studio_fa_single.md, item 4): motion flags of the adaptive mode (1 - m > T), FrameAverager layout:
	// ProcessL - [L][R] (rows = depth samples), Process (after gray) - [nx][nz]; valid after a frame of the adaptive mode
	const std::vector<uint8_t>& AdMotion() const { return m_ad.Motion(); }
	const std::vector<float>& TradState() const { return m_y; }
private:
	AciFaParams m_p;
	bool m_reset = true, m_haveL = false;
	std::vector<uint16_t> m_x16; std::vector<uint8_t> m_o8; std::vector<float> m_lAd;   // before_lcc adaptive
	int m_nx = 0, m_nz = 0;
	long long m_tPrev = 0, m_frames = 0;
	double m_dtMs = 0, m_alpha = 1, m_ms = 0;
	std::vector<float> m_y;
	FrameAverager m_ad;
	int m_threads = 1;
	AciPool::Ref m_pool;     // 22.12f: persistent threads of the adaptive FA (FrameAverager passes split over rows)
};

class AciChain
{
public:
	AciChain();
	void SetProfiles(const AciProfile& calib, const AciProfile& target);
	bool HasProfiles() const { return m_calib.Valid() && m_target.Valid(); }
	// 25.12 (TASK_artus_studio_noise.md, item 1): N(z) of Noise reduction (z_mm -> dB, the level units of L); empty - no Noise reduction
	void SetNoise(const AciProfile& noise) { m_noise = noise; m_nrRowsL = -1; }
	bool HasNoise() const { return m_noise.Valid(); }
	double LastNrMs() const { return m_lastNrMs; }    // time of Noise reduction in the last Render (0 - not applied)
	// Noise reduction on L [L][R] (rows = depth z0 + l dz, columns = beams dx) in place; pct 0..100; the threads of the chain.
	// Public for the tests (tools\noise); Render calls it after FA, before LCC.
	void NoiseReduce(float* x, int L, int R, double dzMm, double dxMm, double z0Mm, double pct);
	void SetThreads(int n) { m_threads = n < 1 ? 1 : (n > 8 ? 8 : n); }

	// Кадр -> 8 бит. outRowMajor: [nz][nx] (как test_out_*.u8). Если outT != nullptr — ещё и [nx][nz] (луч-major, для вывода ScInterp).
	bool Render(const AciInput& in, const AciParams& p, std::vector<uint8_t>& out, int& nz, int& nx,
	            std::vector<uint8_t>* outT, std::wstring* why, AciFa* fa = nullptr, long long tUs = 0);   // fa: frame averaging (null / off - none)
	double LastFaMs() const { return m_lastFaMs; }
	// 15.12d: level L [L][R] of an I+Q frame without (-P + T), exactly as Render gives it to FA before_lcc
	// (LCC on with iq_bias_fix: I, Q + 0.5). x is resized. Used by the FA thread of ScOwnDisplay (FA at the acquisition rate).
	void LevelL(const AciInput& in, const AciParams& p, std::vector<float>& x);
	void KeepLevel(std::vector<float>* dst) { m_keepL = dst; }     // 15.12c tests: copy of L [L][R] given to FA before_lcc (null - none)
	const std::vector<float>& LastGrayT() const { return m_gT; }   // float gray [nx][nz] of the last Render with frame averaging
	double OutDzMm() const { return m_outDz; }  // шаг выхода по глубине и по лучам (после Render)
	double OutDxMm() const { return m_outDx; }
	double LastMs() const { return m_lastMs; }
	// LCC: box width of one moving-average pass (as lcc.box_width): odd integer nearest to sqrt(4*s^2 + 1), s = window/2.3548/step
	static int LccBoxWidth(double windowMm, double stepMm);
	int LccWz() const { return m_lccWz; }   // widths used in the last Render with LCC on (0 — LCC off)
	int LccWx() const { return m_lccWx; }
	double LastLccMs() const { return m_lastLccMs; }
	double LastLccZMs() const { return m_lastLccZMs; }   // depth part of LastLccMs

	// Калибровка: 20·lg(|I+jQ|+0,5), медиана по лучам (на кадр); Finish — медиана по кадрам, скользящее среднее 1 мм
	// (как scipy uniform_filter1d, size = round(1/dz), mode reflect), выборка с шагом 0,25 мм от 0 до (L−1)·dz (без конца).
	static void CalibFrameProfile(const AciInput& in, std::vector<float>& prof, double levelFloor = 0.5);
	static bool CalibFinish(const std::vector<std::vector<float>>& frames, double dzMm, double z0Mm,
	                        std::vector<double>& zq, std::vector<double>& pq);

	// TGC-кривая (как aci_chain.tgc_curve): z — узлы, depth — глубина кадра; sigmaFrac — pou, bumpSigmaFrac — bump
	static void TgcCurve(const std::vector<double>& z, const double* s, int n, double depthMm, int mode, std::vector<double>& out,
	                     double sigmaFrac = 0.5, double bumpSigmaFrac = 0.68);

private:
	void PrepGeom(const AciInput& in, const AciParams& p);
	void PrepRows(const AciInput& in);
	void LevelRows(const AciInput& in, int l0, int l1, float bias = 0.0f, bool addOff = true);
	// 24.12 (speed2, 2.2): L without (-P + T) on S / f rows, power mean of f samples (I, Q + bias) before the log
	void AxialL(const AciInput& in, int f, float bias, std::vector<float>& dst);
	std::vector<float> m_axL;            // axial_avg > 1: L [S / f][R] given to Render as Lsrc
	void ZPass(int k0, int k1, int R);
	void LccMeanZ(int c0, int c1, int L, int R, int w);              // 3 passes along depth, columns c0..c1: m_x -> m_t
	void LccRows(int l0, int l1, int L, int R, int w, const LccParams& p);  // 3 passes across beams on m_t (16-row tiles), compression + (-P + T): -> m_x

	AciProfile m_calib, m_target;
	int m_threads = 2;
	AciPool::Ref m_pool;     // 22.12f: persistent threads of Render / LevelL (before: std::thread per part per phase every frame)
	// геометрия (кэш)
	int m_L = 0, m_R = 0; double m_dz = 0, m_dx = 0, m_z0 = -1; bool m_raster = true;
	double m_gLine = 0, m_gSample = 0, m_gAa = -1;   // константы, по которым построены веса
	float m_floor = 0.5f;
	int m_nz = 0, m_nx = 0; double m_outDz = 0, m_outDx = 0;
	int m_zTaps = 0, m_xTaps = 0;
	std::vector<int> m_zIdx, m_xIdx;     // nz*m_zTaps, nx*m_xTaps (индексы с повтором края)
	std::vector<float> m_zW, m_xW;
	// профили по входным строкам (−P + T)
	std::vector<float> m_rowOff; bool m_rowOffValid = false;
	// TGC + gain по выходным строкам
	AciParams m_pPrev; bool m_pValid = false;
	std::vector<float> m_rowAdd;         // (G − 46) + TGC(z_k)
	// рабочие буферы
	std::vector<float> m_x;              // L x R
	std::vector<float> m_y;              // nz x R (после прохода по z)
	std::vector<float> m_t;              // LCC: local mean along depth [L][R]
	int m_lccWz = 0, m_lccWx = 0;
	double m_lastMs = 0, m_lastLccMs = 0, m_lastLccZMs = 0, m_lastFaMs = 0;
	std::vector<float> m_gT;             // frame averaging: float gray [nx][nz]
	std::vector<uint8_t> m_o8T;          // frame averaging without outT
	std::vector<float>* m_keepL = nullptr;
	// 25.12 Noise reduction: N(z), Gauss kernels (cached by step), N of the rows (linear power), power of L
	AciProfile m_noise;
	std::vector<float> m_nrKz, m_nrKx, m_nrN, m_nrP;
	double m_nrKdz = -1, m_nrKdx = -1, m_nrRz0 = 0, m_nrRdz = 0;
	int m_nrRowsL = -1;
	double m_lastNrMs = 0;
};
