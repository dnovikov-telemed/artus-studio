// AciCompound.h - rolling spatial compound of Hilbert I+Q subframes in the ACI chain, before L
// (C:\rx\TASK_artus_studio_compound.md, 18.12.2026). Reference: C:\rx\aci_chain\compound.py (the same formulas):
//   grid of the output = grid of the 0 deg subframe (its beams, its samples);
//   steered subframe at an output point (x, z): corrected r = z / cos(th), x_beam = x - z tan(th) + d(th);
//                                              naive     r = z,          x_beam = x - z sin(th), no d, no level correction;
//   bilinear interpolation of the intensity P = I^2 + Q^2 (I, Q + 0.5 with iq_bias_fix); outside the beams / samples - not used;
//   level correction of steered subframes (corrected, calibrated frequency): P *= 10^((a0 + a1 z) / 10);
//   Pc = sum(P) / n, n - subframes covering the point; L = 20 lg(sqrt(Pc) + level_floor).
// No UI / SDK dependencies: the same file is built into ArtUs Studio and tools\compound_test.
#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>
#include <utility>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>

enum { ACI_COMP_CORRECTED = 0, ACI_COMP_NAIVE = 1 };
const wchar_t* AciCompGeomName(int g);        // "corrected" / "naive" (ini)
const wchar_t* AciCompGeomTitle(int g);       // "Corrected" / "Naive" (interface)
int AciCompGeomFromName(const wchar_t* s);    // -1 - unknown

struct AciCompParams
{
	bool enabled = true;                       // ini [compound] enabled
	int geom = ACI_COMP_CORRECTED;             // ini [compound] geometry
	std::vector<std::pair<double, double>> offsets{ { -10.0, 0.234 }, { 10.0, -0.206 } };   // angle deg -> d mm (ini offsets_mm)
	double offsetsFreqHz = 10000000;           // offsets and level correction are valid at this frequency only
	double a0 = 0.417, a1 = 0.05657;          // level correction of steered subframes, dB = a0 + a1 * z (mm)
	double cycleTimeoutS = 0.5;                // gap between the newest and the oldest subframe -> buffer reset
	bool operator==(const AciCompParams& o) const;
	bool operator!=(const AciCompParams& o) const { return !(*this == o); }
	std::wstring OffsetsText() const;          // "-10:0.234,10:-0.206"
	static bool ParseOffsets(const std::wstring& s, std::vector<std::pair<double, double>>& out, std::wstring* err);
};

// one subframe: sample (l, beam c) in I[c*beamStride + l*sampleStride] (int16), as AciInput
struct AciCompSub
{
	const int16_t* I = nullptr;
	const int16_t* Q = nullptr;
	ptrdiff_t beamStride = 0, sampleStride = 0;
	int S = 0, B = 0;                          // samples per beam, beams
	double dzMm = 0, x0Mm = 0, xStepMm = 0, z0Mm = 0;   // x of beam j = x0 + j * xStep (signed step)
	double angleRad = 0;
	const double* beamX = nullptr;             // x of each beam, mm (B values; the device gives them per beam, they are not exactly
	                                           // uniform: up to 0.001 mm); null - x0 + j * xStep
};

class AciCompound
{
public:
	AciCompound() = default;
	~AciCompound();
	AciCompound(const AciCompound&) = delete;
	AciCompound& operator=(const AciCompound&) = delete;
	void SetThreads(int n) { m_threads = n < 1 ? 1 : (n > 8 ? 8 : n); }
	// parameters, transmit frequency (Hz; 0 - unknown), level floor, I/Q bias (0.5 with iq_bias_fix): any change resets the buffer
	void Configure(const AciCompParams& p, double freqHz, float levelFloor, float bias);
	void Reset(const wchar_t* why);
	// rolling buffer: keeps the last subframe of each angle (key = angle rounded to 0.1 deg). Returns
	//   1 - output computed: L [S][B] (and n [S][B] if not null) on the grid of the 0 deg subframe;
	//   0 - the set of angles is not complete yet (no output for this subframe);
	//   2 - the set has no 0 deg subframe: compound not possible, the caller shows the subframe alone;
	//  -1 - error (why).
	int Add(const AciCompSub& s, long long tUs, std::vector<float>& L, std::vector<uint8_t>* n = nullptr, std::wstring* why = nullptr);
	// one-shot (tests): subs - one 0 deg subframe and steered ones, same geometry
	bool Compute(const std::vector<AciCompSub>& subs, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why);

	// state (for the status line, header.json and the log)
	std::vector<double> AnglesDeg() const;     // learned set of angles, deg (sorted); empty - not learned yet
	bool SetKnown() const { return m_setKnown; }
	bool LevelOn() const { return m_levelOn; } // level correction applied in the last output
	bool OffsetsOn() const { return m_offOn; } // calibrated offsets applied in the last output
	const std::wstring& CalibNote() const { return m_calNote; }   // "not calibrated for 13.3 MHz / 10 deg" or empty
	double LastMs() const { return m_lastMs; } // last output: P of the subframe + warp + mean + L
	double LastPMs() const { return m_msP; }   // parts of LastMs: P = I^2 + Q^2 of the new subframe, warp + mean + L
	double LastWarpMs() const { return m_msW; }
	long long Outputs() const { return m_outputs; }
	long long Waiting() const { return m_waiting; }   // subframes without output (set not complete)
	long long Resets() const { return m_resets; }
	const std::wstring& LastReset() const { return m_lastReset; }
	const AciCompParams& Params() const { return m_p; }
	double FreqHz() const { return m_freqHz; }

private:
	struct Geo { int S = 0, B = 0; double dz = 0, x0 = 0, xs = 0, z0 = 0; bool operator==(const Geo& o) const { return S == o.S && B == o.B && dz == o.dz && x0 == o.x0 && xs == o.xs && z0 == o.z0; } };
	struct Slot { int key = 0; double th = 0; std::vector<float> P; std::vector<double> bx; long long t = 0; };
	struct RowMap { int i0; float fi; double shift; float lev; bool ok; };   // per output row of one steered subframe
	void ToP(const AciCompSub& s, std::vector<float>& P);
	bool Calc(const std::vector<const Slot*>& sl, std::vector<float>& L, std::vector<uint8_t>* n, std::wstring* why);
	void PrepMaps(const std::vector<const Slot*>& sl);
	double OffsetFor(double deg, bool& found) const;
	void Par(int n, const std::function<void(int, int)>& f);   // rows 0..n split over m_threads (worker threads kept between calls)
	void StopPool();
	std::vector<std::thread> m_pool;
	std::mutex m_pm; std::condition_variable m_pcv, m_pdone;
	const std::function<void(int, int)>* m_job = nullptr; int m_jobN = 0, m_jobParts = 0, m_jobLeft = 0; long long m_jobGen = 0; bool m_poolStop = false;

	AciCompParams m_p;
	double m_freqHz = 0;
	float m_floor = 0.5f, m_bias = 0.0f;
	int m_threads = 4;
	Geo m_geo; bool m_geoSet = false;
	std::vector<Slot> m_slots;
	std::vector<int> m_set; bool m_setKnown = false;
	// maps (rebuilt on geometry / angle / parameter change)
	std::vector<int> m_mapKeys; Geo m_mapGeo; bool m_mapOk = false; std::vector<double> m_mapBx;
	std::vector<std::vector<RowMap>> m_maps;   // [steered k][row]
	bool m_levelOn = false, m_offOn = false;
	std::wstring m_calNote;
	std::vector<double> m_acc; std::vector<uint8_t> m_n;
	double m_lastMs = 0, m_msP = 0, m_msW = 0;
	std::vector<double> m_u;                   // beam j of the 0 deg subframe in beam units of the steered ones: (x_j - x_0) / step
	std::vector<float> m_e; double m_eMax = 0; // e_j = u_j - j (beam positions not exactly uniform), its max |e_j|
	long long m_outputs = 0, m_waiting = 0, m_resets = 0;
	std::wstring m_lastReset;
};
