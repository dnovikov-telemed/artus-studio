// AciHilbert.h - Hilbert transform on the PC for RF point 3 (Angle apodization output, 16 bit, I only)
// (C:\rx\tasks TASK_artus_studio_pc_hilbert.md, 22.12.2026). Reference: C:\rx\aci_chain\pc_hilbert.py (the same table and arithmetic).
//   FIR type III, 63 taps: non-zero at odd offsets m = 1, 3, ..., 31 from the centre (32 taps), h[-m] = -h[m];
//   band 0.05..0.45 of the sampling rate (2..18 MHz at 40 MHz), Parks-McClellan (aci_chain\pc_hilbert_design.py);
//   Q[n] = sum over m (fixed order) of g[m] * (x[n - m] - x[n + m]) in float32, x outside the beam = 0 (zero padding);
//   I[n] = x[n] (centred form: I is the input at the centre of the filter); Q = floor(q + 0.5), saturated to int16;
//   shift (ini [aci] hilbert_shift_samples, default 3): out[n] = (I, Q)[n + shift], beyond the beam - 0
//   (point 4 has the same signal 3 samples earlier, 0.058 mm: depth and calibration profiles as point 4).
// Output: the layout of the device Hilbert output (point 4): beam j at dst + j * dstPitch, int16[0..1] - time stamp of the source beam,
// int16[2 + 2n] = I, int16[3 + 2n] = Q. The rest of the ACI chain (L, compound, FA, LCC, calibration) reads it as point 4.
// Beams split over worker threads (kept between frames). No UI / SDK dependencies (built into ArtUs Studio and tools\pc_hilbert_test).
#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <atomic>

class AciHilbert
{
public:
	static const int kTaps = 63;               // filter length
	static const int kHalf = 31;               // centre / zero padding
	static const int kNz = 16;                 // non-zero taps per side (odd offsets 1..31)
	static const float kG[kNz];                // g[m] for m = 1, 3, ..., 31
	AciHilbert() = default;
	~AciHilbert();
	AciHilbert(const AciHilbert&) = delete;
	AciHilbert& operator=(const AciHilbert&) = delete;
	void SetThreads(int n) { m_threads = n < 1 ? 1 : (n > 8 ? 8 : n); }
	// src: beams of point 3 (beam j at src + j * srcPitch bytes, int16[0..1] time stamp, int16[2 + i] sample i < samples).
	// dst gets the point 4 layout, dstPitch = 4 * (samples + 2) bytes. false: sizes wrong (nothing written).
	bool Convert(const uint8_t* src, size_t len, int beams, int samples, int srcPitch, int shift, std::vector<uint8_t>& dst, int& dstPitch);
	// one beam (tests and the reference): x[samples] -> I[samples], Q[samples] (shift applied)
	static void Beam(const int16_t* x, ptrdiff_t xStride, int samples, int shift, int16_t* I, int16_t* Q, ptrdiff_t outStride, float* work, long long& sat);
	// timing (ms per frame) since the previous call for slot 0 (status) / 1 (log) / 2 (tests)
	void TakeTiming(int slot, double& avgMs, double& maxMs, long long& frames);
	double LastMs() const { return m_lastMs.load(); }
	long long Frames() const { return m_frames.load(); }
	long long Saturated() const { return m_sat.load(); }   // Q samples clipped to int16 (since start)
private:
	void Par(int n, const std::function<void(int, int)>& f);
	void StopPool();
	int m_threads = 4;
	std::vector<std::thread> m_pool;
	std::mutex m_pm; std::condition_variable m_pcv, m_pdone;
	const std::function<void(int, int)>* m_job = nullptr; int m_jobN = 0, m_jobParts = 0, m_jobLeft = 0; long long m_jobGen = 0; bool m_poolStop = false;
	std::vector<std::vector<float>> m_work;    // per part: padded beam + accumulator
	std::atomic<double> m_lastMs{ 0 };
	std::atomic<long long> m_frames{ 0 }, m_sat{ 0 };
	std::mutex m_tl;
	double m_sum[3] = { 0, 0, 0 }, m_max[3] = { 0, 0, 0 }; long long m_cnt[3] = { 0, 0, 0 };
};
