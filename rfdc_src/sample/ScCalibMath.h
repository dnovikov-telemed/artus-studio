// ScCalibMath.h - calculations of the Calibration tab (18.12.2026, TASK_artus_studio_calibration_tab.md). No MFC, no SDK:
// the same code runs in ArtUs Studio and in the offline checks (tools\calib_test).
//
// Phantom pass (one point, one probe position): K frames of Hilbert I+Q ->
//   L = 20*lg(|I+jQ| + 0.5) per sample;
//   per frame: m(z) = median over beams; cells (z, beam) whose level, averaged over 1 mm x 1 mm (depth x beams) in intensity |Z|^2,
//     differs from the median over beams of that average (moving average 1 mm in depth) by more than 3 dB are excluded
//     (targets: wires, cysts); m(z) is taken again over the remaining cells;
//   median over frames, moving average 1 mm, samples every 0.25 mm (AciChain::CalibFinish, as the calibration of 14.12).
//   QC: correlation of the envelopes of neighbouring frames > 0.99; excluded cells (z >= 2 mm) < 10 %; envelope max < 50 % of full scale.
// Positions: median of the position profiles (not the mean); spread = rms and max |position - median| over 2..39 mm.
// Air pass: noise P(z) = mean |Z(k+1) - Z(k)|^2 / 2 over frames and beams (complex noise power, counts^2);
//   per component sqrt(P/2) counts; layers of 1 mm; N(z) = 10*lg(P) on the 0.25 mm grid (1 mm moving average).
//   Lens echo: per beam max of |I+jQ| in the first 2 mm (median over frames), dB; one number = median over beams.
// Noise subtraction: P_cal = 10*lg(10^(P/10) - 10^(N/10)); where P - N < 0.05 dB the result is limited to N - 20 dB (marked).
// SNR(z) = P_cal - N; penetration = first depth >= 5 mm where SNR < 6 dB.
// Profile choice in a calibration set (index.csv): exact frequency and line density; focus - linear between the neighbouring
//   focuses; power - linear in dB between the neighbouring powers (P0 and -10 dB); outside - the nearest edge (marked).
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include "AciChain.h"

namespace ScCal
{
	static const double kFullScale = 32767.0;      // int16 per component

	struct LevelResult
	{
		std::vector<double> z, p;      // 0.25 mm grid, dB
		int frames = 0;
		double exclFrac = 0;           // excluded cells, z >= 2 mm, mean over frames
		double corrMin = 1;            // min correlation of the envelopes of neighbouring frames
		double maxEnvFrac = 0;         // envelope max / full scale
		bool qcOk = false;
		std::wstring qc;               // "" or the failed conditions
	};
	// frames: I+Q of one point; exclDb <= 0 - no exclusion (as 14.12)
	// mask0 (tests): excluded cells of the first frame [L][R], 1 = excluded
	bool Level(const std::vector<AciInput>& frames, LevelResult& r, double exclDb = 3.0, double levelFloor = 0.5, std::vector<uint8_t>* mask0 = nullptr);

	struct NoiseResult
	{
		std::vector<double> z, nDb;            // 0.25 mm grid: N(z) = 10*lg(P)
		std::vector<double> layerZ0, layerComp, layerDb;   // 1 mm layers from z0: counts per component, dB
		double lowFrom = -1, lowTo = -1;       // depths with noise < 1 count per component (-1: none)
		int frames = 0;
	};
	bool Noise(const std::vector<AciInput>& frames, NoiseResult& r);

	struct LensResult
	{
		std::vector<double> beamDb;            // per beam, dB (20*lg(max|Z| + 0.5)), median over frames
		double medianDb = 0;
	};
	bool Lens(const std::vector<AciInput>& frames, LensResult& r, double firstMm = 2.0);

	// ---------- 18.12d (TASK_artus_studio_calib_strip.md): calibration on a narrow central strip ----------
	// The phantom is not uniform over the whole width: P(z), the exclusion of cells and QC use only the beams of a vertical strip
	// (width stripMm, centre stripXmm from the centre of the array; beam c at x = (c - (R - 1) / 2) * dx). Noise and lens echo: full width.
	// StripBeams: beams [c0, c1) of the strip, clipped to the array; false - fewer than 4 beams.
	bool StripBeams(int R, double dxMm, double stripMm, double stripXmm, int& c0, int& c1);
	// the strip as a frame of its own: I, Q shifted to beam c0, R = c1 - c0 (I+Q input only)
	AciInput StripView(const AciInput& in, int c0, int c1);
	// live uniformity of the strip (one frame): excluded cells (Level, exclDb) on z1..z2 mm; level across the strip: per beam the mean
	// over z1..z2 of 20 lg(|I+jQ| + floor) -> least-squares slope dB/mm and max |beam - median of beams|; verdict 0 green (excluded < 5 %),
	// 1 yellow (5..10 %), 2 red (>= 10 %)
	struct StripStats { bool ok = false; double exclFrac = 0, slopeDbPerMm = 0, maxDevDb = 0; int verdict = 2; int beams = 0; };
	bool StripUniformity(const AciInput& strip, StripStats& s, double exclDb, double levelFloor, double z1, double z2);
	std::wstring StripVerdictText(const StripStats& s);    // "Strip uniform" / "Strip: target in view, move the probe"
	// random error of the profile for the strip width and positions: 0.14 dB rms at 3 positions over the full width (38.4 mm),
	// proportional to 1 / sqrt(width * positions) (report of the calibration tab, 7.1b)
	double StripRandomErrDb(double stripMm, int positions, double fullMm = 38.4);

	// median over positions (equal z grids); spread over [z1, z2] mm
	bool CombinePositions(const std::vector<std::vector<double>>& pos, const std::vector<double>& z, std::vector<double>& med,
	                      double& rmsDb, double& maxAbsDb, double z1 = 2.0, double z2 = 39.0);
	// P_cal = 10*lg(10^(P/10) - 10^(N/10)); nZ/nDb - noise profile (interpolated); limited - samples where P - N < 0.05 dB
	void SubtractNoise(const std::vector<double>& z, const std::vector<double>& p, const std::vector<double>& nZ, const std::vector<double>& nDb,
	                   std::vector<double>& out, int& limited);
	// SNR = p - N; penetration (mm) - first z >= 5 mm with SNR < 6 dB; -1 - not reached
	double Penetration(const std::vector<double>& z, const std::vector<double>& p, const std::vector<double>& nZ, const std::vector<double>& nDb,
	                   std::vector<double>* snr = nullptr, double minZ = 5.0, double snrDb = 6.0);
	double Interp(const std::vector<double>& x, const std::vector<double>& y, double xi);   // as np.interp

	// Verify: gray of tissue (median over beams and depths 12..20 mm) through the ACI chain at G, DR, TGC 0, LCC off, FA off,
	// full detail; expected = the same with x = T (tissue exactly at P_cal). errDb = (gray - expected) * DR / 256.
	bool VerifyGray(const AciInput& in, const AciProfile& calib, const AciProfile& target, double gain, double dr,
	                double& gray, double& expected, double& errDb, std::wstring* why = nullptr, double z1 = 12.0, double z2 = 20.0);
	// -6 dB check: P(pw) from P(p0) and P(p1) by a line in dB; max |predicted - measured| over [z1, z2]
	double PowerInterpCheck(const std::vector<double>& z, const std::vector<double>& pA, double powA, const std::vector<double>& pB, double powB,
	                        const std::vector<double>& pM, double powM, double z1 = 2.0, double z2 = 40.0);

	// ---------- calibration set: index and choice ----------
	struct Entry { long freqHz = 0; std::wstring density; double focusMm = 0, powerDb = 0; std::wstring file; std::vector<double> exclPos; };
	struct SetInfo
	{
		std::wstring dir, probe, serial, apodInUse, created, phantom;
		double stripMm = 0, stripXmm = 0;        // 18.12d: strip of the phantom pass (0 = full width, sets before 18.12d)
		std::vector<Entry> e;
	};
	bool LoadIndex(const std::wstring& setDir, SetInfo& s, std::wstring* err);      // <set>\index.csv
	bool SaveIndex(const SetInfo& s, std::wstring* err);
	struct Pick
	{
		std::wstring mode;                       // "exact" / "interpolated" / "fallback"
		std::vector<std::pair<std::wstring, double>> w;   // file (full path) -> weight
		std::wstring note;                       // edges, mismatches
	};
	// freqHz/density exact; focus and power interpolated. false -> no entry for this frequency and density (caller: fallback).
	bool Choose(const SetInfo& s, long freqHz, const std::wstring& density, double focusMm, double powerDb, Pick& pk);
	bool Blend(const Pick& pk, AciProfile& out, std::wstring* err);   // sum of weights * profiles (dB), on the grid of the first file
	std::wstring PickStr(const Pick& pk);                             // "interpolated: a.csv 0.60 + b.csv 0.40 (note)"

	// ---------- 21.12 (TASK_artus_studio_aci_noise_floor.md): floor of P_cal from noise ----------
	// Noise profile of the set: <set>\noise_<probe>_<MHz>MHz_<density>.csv (not *_layers_1mm.csv); density exact,
	// frequency exact or the nearest one (note says so). false - no noise file for this density.
	bool FindNoise(const std::wstring& setDir, long freqHz, const std::wstring& density, std::wstring& path, std::wstring& note);
	// P_use(z) = max(P_cal(z), N(z) + marginDb) at the z of cal (N as np.interp); in place, after Blend.
	// marginDb <= 0 or invalid noise - no change. Returns the number of raised samples; startMm - first z where P_use > P_cal (-1 - none).
	int NoiseFloor(AciProfile& cal, const AciProfile& noise, double marginDb, double& startMm);
	// 25.12 (TASK_artus_studio_noise.md, item 2; ini [aci] noise_band_fix=1): instead of NoiseFloor
	//   Ps = P_cal smoothed in depth (Gauss FWHM 4 mm, edges repeated, as scipy gaussian_filter1d mode nearest, truncate 4);
	//   w = smoothstep((15 - (Ps - N)) / 5); P' = (1 - w) P_cal + w Ps; P_use = max(P', N + marginDb, N + T + 24)  (= aci_chain/noise_band.py)
	// Returns the number of changed samples; startMm - first changed z (-1 - none).
	int NoiseBandFix(AciProfile& cal, const AciProfile& noise, const AciProfile& target, double marginDb, double& startMm);

	// active.json: { "<probe>": "<set dir>", ... } (C:\rx\calib\active.json)
	bool ActiveSet(const std::wstring& activeJson, const std::wstring& probe, std::wstring& setDir);
	bool SetActive(const std::wstring& activeJson, const std::wstring& probe, const std::wstring& setDir, std::wstring* err);

	// CSV "z_mm,<col>" with "#" lines
	bool WriteCsv(const std::wstring& file, const std::vector<std::wstring>& comments, const wchar_t* header,
	              const std::vector<std::vector<double>>& cols, std::wstring* err);
	std::wstring MHz(long hz);                   // 10000000 -> "10", 11430000 -> "11.4"
	std::wstring JsonEsc(const std::wstring& s); // for summary.json (UTF-8 written by the caller)
}
