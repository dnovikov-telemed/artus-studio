// calib_test.cpp - offline checks of the Calibration tab calculations (18.12.2026, TASK_artus_studio_calibration_tab.md, item 7):
//   1) synthetic phantom: speckle + wires + cysts + bright disks, known P(z), 3 positions -> error of the recovered profile;
//      the same without the exclusion of target cells; share of target cells excluded
//   2) noise in air on the NOISE2 recordings (10 and 13.3 MHz) vs NOISE-2 (noise_air.py)
//   3) level profile of the PH2 recordings vs the reference ref_ph2_level.py (no exclusion), and the effect of the exclusion
//   4) choice of the profile in a set and interpolation weights; active.json
//   5) Verify gray and the -6 dB check on synthetic data
//   6) 18.12d (TASK_artus_studio_calib_strip.md): strip beams, the strip view = a copied sub-frame (bitwise), excluded share in the
//      8 mm central strip vs the full width (ELEV1; CAL1 *calpos* if present), live uniformity verdict on synthetic speckle / wires
// Use: calib_test.exe <output folder>   (writes calib_test.txt there; exit code = number of failed checks)
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <random>
#include <string>
#include <vector>
#include <algorithm>
#include "ScCalibMath.h"

static FILE* g_out = nullptr;
static int g_fail = 0;
static void P(const char* fmt, ...)
{
	va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a);
	if (g_out) { va_start(a, fmt); vfprintf(g_out, fmt, a); va_end(a); }
}
static void Check(bool ok, const char* what) { P("   -> %s: %s\n", what, ok ? "OK" : "FAIL"); if (!ok) g_fail++; }

// device layout of one frame: per beam pitch int16 [ts0, ts1, I0, Q0, I1, Q1, ...]
struct Frm { std::vector<int16_t> d; int pitch = 0; };
static AciInput In(const Frm& f, int L, int R, double dz = 0.01925, double dx = 0.1)
{
	AciInput in; in.I = f.d.data() + 2; in.Q = f.d.data() + 3; in.beamStride = f.pitch; in.sampleStride = 2; in.L = L; in.R = R; in.dzMm = dz; in.dxMm = dx; in.z0Mm = 0;
	return in;
}
static bool LoadRf5(const std::wstring& file, std::vector<Frm>& frames, int& L, int& R)
{
	FILE* fp = nullptr; if (_wfopen_s(&fp, file.c_str(), L"rb") || !fp) return false;
	std::vector<char> d; fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET); d.resize(n); fread(d.data(), 1, n, fp); fclose(fp);
	if (d.size() < 6 || memcmp(d.data(), "RF0005", 6)) return false;
	size_t off = 6;
	while (off + 52 <= d.size())
	{
		const int32_t* A = (const int32_t*)(d.data() + off); off += 52;
		const int fL = A[7], fR = A[8], bits = A[10], Pp = (std::max)(1, A[12]), src = A[4];
		if (bits != 16 && bits != 32) break;
		off += 12 * (size_t)fR + 4 * (size_t)fR * Pp;
		const size_t npl = (size_t)fL * Pp * fR, nn = npl * (src == 4 ? 2 : 1);
		if (off + 2 * nn > d.size() || src != 4 || Pp != 1) break;
		const int16_t* x = (const int16_t*)(d.data() + off); off += 2 * nn;
		Frm f; f.pitch = 2 + 2 * fL + 6; f.d.assign((size_t)f.pitch * fR, 0);
		for (int c = 0; c < fR; c++) for (int l = 0; l < fL; l++) { f.d[(size_t)c * f.pitch + 2 + 2 * l] = x[(size_t)c * fL + l]; f.d[(size_t)c * f.pitch + 3 + 2 * l] = x[npl + (size_t)c * fL + l]; }
		frames.push_back(std::move(f)); L = fL; R = fR;
	}
	return !frames.empty();
}
static double TrueP(double z) { return 48.0 - 0.45 * z + 3.0 * std::sin(z / 6.0); }
// the level as the task defines it, 20 lg(|I+jQ| + 0.5), for this speckle: median |Z|^2 = s^2 + 2 sigma^2 ln2 (noise sigma 1.3 per component)
static double TrueLevel(double z) { const double s = std::pow(10.0, TrueP(z) / 20); return 20 * std::log10(std::sqrt(s * s + 2 * 1.69 * std::log(2.0)) + 0.5); }

// ---------- 1) synthetic phantom ----------
struct Target { double z, x, r, gainDb; };     // disk (r mm); gainDb -40 = anechoic
// variant: 0 - task case (wires at the same depths in every position, cysts at other depths, bright disks in one position only);
//          1 - speckle only; 2 - hard case: the same +6 dB disk (r 3 mm, 28 mm) in every position
static void MakePosition(int pos, int L, int R, double dz, double dx, std::vector<Frm>& frames, std::vector<uint8_t>& isTarget, int variant = 0, int seed = 0, int K = 20)
{
	std::mt19937 rng(1000 + pos + 100 * seed);     // the same speckle and noise for every variant of one seed
	std::normal_distribution<double> g(0.0, 1.0);
	// correlated complex speckle: white -> separable Gaussian (axial sigma 3 samples, lateral 1.2 beams), unit variance per component
	std::vector<double> wr((size_t)L * R), wi((size_t)L * R);
	for (size_t i = 0; i < wr.size(); i++) { wr[i] = g(rng); wi[i] = g(rng); }
	auto blur = [&](std::vector<double>& a, double sz, double sx)
	{
		auto ker = [](double s) { int h = (int)std::ceil(3 * s); std::vector<double> k(2 * h + 1); double t = 0; for (int i = -h; i <= h; i++) { k[i + h] = std::exp(-0.5 * i * i / (s * s)); t += k[i + h] * k[i + h]; } for (auto& v : k) v /= std::sqrt(t); return k; };
		auto kz = ker(sz), kx = ker(sx); const int hz = (int)kz.size() / 2, hx = (int)kx.size() / 2;
		std::vector<double> b(a.size());
		for (int l = 0; l < L; l++) for (int c = 0; c < R; c++) { double s = 0; for (int j = -hz; j <= hz; j++) { int ll = (std::min)(L - 1, (std::max)(0, l + j)); s += kz[j + hz] * a[(size_t)ll * R + c]; } b[(size_t)l * R + c] = s; }
		for (int l = 0; l < L; l++) for (int c = 0; c < R; c++) { double s = 0; for (int j = -hx; j <= hx; j++) { int cc = (std::min)(R - 1, (std::max)(0, c + j)); s += kx[j + hx] * b[(size_t)l * R + cc]; } a[(size_t)l * R + c] = s; }
	};
	blur(wr, 3.0, 2.0); blur(wi, 3.0, 2.0);
	// targets: one wire column per position, an anechoic cyst, a bright disk; a large bright disk (+10 dB, r 4 mm) in position 2
	std::vector<Target> t;
	const double wx = 8.0 + 10.0 * pos;
	if (variant == 0)
	{
		for (double wz : { 5.0, 10.0, 15.0, 20.0, 25.0, 30.0, 35.0 }) t.push_back({ wz, wx, 0.25, 25.0 });
		const double cz[3] = { 15.0, 25.0, 33.0 };
		t.push_back({ cz[pos], 14.0 + 6 * pos, 2.0, -40.0 });
		if (pos == 1) t.push_back({ 22.0, 20.0, 4.0, 10.0 });
		if (pos == 2) t.push_back({ 28.0, 25.0, 3.0, 6.0 });
	}
	if (variant == 2) t.push_back({ 28.0, 25.0 - 4 * pos, 3.0, 6.0 });
	isTarget.assign((size_t)L * R, 0);
	std::vector<double> gain((size_t)L * R, 1.0);
	for (int l = 0; l < L; l++)
		for (int c = 0; c < R; c++)
			for (auto& q : t)
			{
				const double dzz = l * dz - q.z, dxx = c * dx - q.x;
				if (dzz * dzz + dxx * dxx <= q.r * q.r) { gain[(size_t)l * R + c] = std::pow(10.0, q.gainDb / 20); isTarget[(size_t)l * R + c] = 1; }
			}
	const double k2 = std::sqrt(2 * std::log(2.0));
	frames.assign(K, Frm());
	for (int k = 0; k < K; k++)
	{
		Frm& f = frames[k]; f.pitch = 2 + 2 * L + 6; f.d.assign((size_t)f.pitch * R, 0);
		for (int c = 0; c < R; c++)
			for (int l = 0; l < L; l++)
			{
				const double s = std::pow(10.0, TrueP(l * dz) / 20) / k2 * gain[(size_t)l * R + c];
				const double I = s * wr[(size_t)l * R + c] + 1.3 * g(rng), Q = s * wi[(size_t)l * R + c] + 1.3 * g(rng);
				f.d[(size_t)c * f.pitch + 2 + 2 * l] = (int16_t)(std::max)(-32767.0, (std::min)(32767.0, std::round(I)));
				f.d[(size_t)c * f.pitch + 3 + 2 * l] = (int16_t)(std::max)(-32767.0, (std::min)(32767.0, std::round(Q)));
			}
	}
}

struct SynthRes { double rmsA, maxA, atA, rmsB, maxB, atB, spreadRms, spreadMax; };
static SynthRes RunSynth(int variant, bool print, std::vector<double>* zOut = nullptr, std::vector<double>* pOut = nullptr, std::vector<Frm>* keep = nullptr, int seed = 0, std::vector<double>* pNoEx = nullptr)
{
	const int L = 2075, R = 384; const double dz = 0.01925, dx = 0.1;
	std::vector<std::vector<double>> withEx, noEx; std::vector<double> z;
	for (int pos = 0; pos < 3; pos++)
	{
		std::vector<Frm> fr; std::vector<uint8_t> tg;
		MakePosition(pos, L, R, dz, dx, fr, tg, variant, seed);
		std::vector<AciInput> in; for (auto& f : fr) in.push_back(In(f, L, R, dz, dx));
		ScCal::LevelResult a, b; std::vector<uint8_t> m;
		ScCal::Level(in, a, 3.0, 0.5, &m); ScCal::Level(in, b, 0.0);
		long long tC = 0, tE = 0, sC = 0, sE = 0;
		for (int l = (int)(2 / dz); l < L; l++) for (int c = 0; c < R; c++) { const size_t i = (size_t)l * R + c; if (tg[i]) { tC++; tE += m[i]; } else { sC++; sE += m[i]; } }
		if (print) P("   position %d: QC %s (corr %.4f, excluded %.1f %%, envelope max %.1f %% FS%s%ls); target cells excluded %.1f %%, speckle cells excluded %.1f %%\n",
			pos + 1, a.qcOk ? "ok" : "FAILED", a.corrMin, 100 * a.exclFrac, 100 * a.maxEnvFrac, a.qc.empty() ? "" : "; ", a.qc.c_str(), tC ? 100.0 * tE / tC : 0.0, 100.0 * sE / (std::max)(1LL, sC));
		withEx.push_back(a.p); noEx.push_back(b.p); z = a.z;
		if (pos == 0 && keep) *keep = std::move(fr);
	}
	std::vector<double> mA, mB; SynthRes s{}; double r2, m2;
	ScCal::CombinePositions(withEx, z, mA, s.spreadRms, s.spreadMax); ScCal::CombinePositions(noEx, z, mB, r2, m2);
	auto err = [&](const std::vector<double>& m, double& rms, double& mx, double& at)
	{
		double q = 0; int n = 0; mx = 0; at = 0;
		for (size_t i = 0; i < z.size(); i++) { if (z[i] < 2 || z[i] > 39) continue; const double e = m[i] - TrueLevel(z[i]); q += e * e; n++; if (std::fabs(e) > mx) { mx = std::fabs(e); at = z[i]; } }
		rms = std::sqrt(q / n);
	};
	err(mA, s.rmsA, s.maxA, s.atA); err(mB, s.rmsB, s.maxB, s.atB);
	if (zOut) *zOut = z;
	if (pOut) *pOut = mA;
	if (pNoEx) *pNoEx = mB;
	return s;
}

static void Test1(std::vector<double>& zOut, std::vector<double>& pOut, std::vector<Frm>& keepFrames)
{
	P("\n1) synthetic phantom: P(z) = 48 - 0.45 z + 3 sin(z/6) dB (median |Z|; the known level is 20 lg(|Z| + 0.5) of it with the noise, as the task defines P), complex speckle (Gaussian correlation: axial sigma 3 samples, lateral 2 beams),\n"
	  "   noise 1.3 counts per component, 20 frames 2075 x 384 (dz 0.01925, dx 0.1 mm), 3 positions (probe shifted sideways);\n"
	  "   targets: wire column (+25 dB, r 0.25 mm) at 5..35 mm every 5 mm in every position (x 8 / 18 / 28 mm - the same depths, as in a phantom),\n"
	  "   anechoic cyst r 2 mm at 15 / 25 / 33 mm (one per position), position 2: disk +10 dB r 4 mm at 22 mm, position 3: disk +6 dB r 3 mm at 28 mm\n");
	std::vector<double> pB0;
	const SynthRes s = RunSynth(0, true, &zOut, &pOut, &keepFrames, 0, &pB0);
	std::vector<double> pS, pSB;
	const SynthRes q = RunSynth(1, false, nullptr, &pS, nullptr, 0, &pSB);
	const std::vector<double>& z = zOut;
	auto maxDiff = [&](const std::vector<double>& a, const std::vector<double>& b, double& at) { double m = 0; for (size_t i = 0; i < z.size(); i++) if (z[i] >= 2 && z[i] <= 39 && std::fabs(a[i] - b[i]) > m) { m = std::fabs(a[i] - b[i]); at = z[i]; } return m; };
	double at1 = 0, at2 = 0;
	const double dT = maxDiff(pOut, pS, at1), dTB = maxDiff(pB0, pSB, at2);
	P("   a) effect of the targets (the same speckle and noise without targets as reference), max over 2..39 mm:\n"
	  "      WITH exclusion %.3f dB (at %.2f mm), WITHOUT exclusion %.3f dB (at %.2f mm); spread of the 3 positions rms %.2f, max %.2f dB\n", dT, at1, dTB, at2, s.spreadRms, s.spreadMax);
	Check(dT <= 0.2, "targets (wires, cysts, disks) change the 3-position profile by <= 0.2 dB with the exclusion");
	Check(dTB > dT, "without the exclusion the targets change it more");
	// b) bias: speckle-only profile vs the true P(z), mean over independent speckle sets
	const int NS = 16;
	std::vector<double> acc(z.size(), 0.0), accB(z.size(), 0.0); double rmsOne = 0, maxOne = 0;
	for (int sd = 0; sd < NS; sd++)
	{
		std::vector<double> pp, pb; const SynthRes r = RunSynth(1, false, nullptr, &pp, nullptr, 10 + sd, &pb);
		for (size_t i = 0; i < z.size(); i++) { acc[i] += pp[i] / NS; accB[i] += pb[i] / NS; }
		rmsOne += r.rmsA / NS; maxOne = (std::max)(maxOne, r.maxA);
	}
	double bias = 0, atB = 0, biasB = 0, meanA = 0, meanB = 0; int nb = 0;
	for (size_t i = 0; i < z.size(); i++)
	{
		if (z[i] < 2 || z[i] > 39) continue;
		if (std::fabs(acc[i] - TrueLevel(z[i])) > bias) { bias = std::fabs(acc[i] - TrueLevel(z[i])); atB = z[i]; }
		biasB = (std::max)(biasB, std::fabs(accB[i] - TrueLevel(z[i]))); meanA += acc[i] - TrueLevel(z[i]); meanB += accB[i] - TrueLevel(z[i]); nb++;
	}
	P("   b) known P(z) vs recovered, speckle only, %d independent sets of 3 positions (with exclusion):\n"
	  "      mean of the %d profiles: max error %.3f dB (at %.2f mm) - the method has no bias;\n"
	  "      one set: error rms %.3f dB, max up to %.3f dB - random speckle error of one 3-position calibration\n"
	  "      (this synthetic speckle: ~ 540 independent cells per 1 mm layer and position; it falls as 1/sqrt(positions))\n", NS, NS, bias, atB, rmsOne, maxOne);
	P("      (mean over depth of the mean profile - true: with exclusion %+.3f dB, without %+.3f dB; max without exclusion %.3f dB)\n", meanA / nb, meanB / nb, biasB);
	Check(bias <= 0.2, "recovered P(z) within 0.2 dB of the known P(z) (mean of independent sets, 2..39 mm)");
	P("   c) the task case as one realization: with exclusion error rms %.3f, max %.3f dB (at %.2f mm); without exclusion rms %.3f, max %.3f dB;\n"
	  "      the same speckle without targets: rms %.3f, max %.3f dB - the remaining error is the speckle of this realization (b)\n", s.rmsA, s.maxA, s.atA, s.rmsB, s.maxB, q.rmsA, q.maxA);
	const SynthRes h = RunSynth(2, false);
	P("   d) for information - hard case, the same +6 dB disk (r 3 mm, 28 mm) in all 3 positions: error with exclusion max %.3f dB (at %.2f mm), without %.3f dB\n"
	  "      (a weak target present in every position is only partly excluded; the positions must differ in their targets)\n", h.maxA, h.atA, h.maxB);
}

// real speckle: CIRS recording of 10.12 (20 frames), level with and without the exclusion
static void Test1b()
{
	P("\n1b) real speckle, C:\\rx\\recordings\\ELEV1\\ArtUs_20261210\\16.30.17_..._Hilbert.bin (20 frames, CIRS 040GSE): exclusion vs none\n");
	std::vector<Frm> fr; int L = 0, R = 0;
	if (!LoadRf5(L"C:\\rx\\recordings\\ELEV1\\ArtUs_20261210\\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin", fr, L, R)) { P("   cannot read the recording\n"); return; }
	std::vector<AciInput> in; for (auto& f : fr) in.push_back(In(f, L, R));
	ScCal::LevelResult a, b; std::vector<uint8_t> mask;
	LARGE_INTEGER t0, t1, fq; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0);
	ScCal::Level(in, a, 3.0, 0.5, &mask);
	QueryPerformanceCounter(&t1);
	{	// excluded cells of frame 1 -> elev1_mask.bin ([sample][beam] bytes), picture: mask_png.py
		FILE* f = nullptr; if (_wfopen_s(&f, L"C:\\rx\\results\\calibration_tab\\elev1_mask.bin", L"wb") == 0 && f) { fwrite(mask.data(), 1, mask.size(), f); fclose(f); }
		std::vector<long long> perDepth(8, 0), cnt(8, 0);
		for (int l = 0; l < L; l++) { const int band = (std::min)(7, (int)(l * 0.01925 / 5)); for (int c = 0; c < R; c++) { cnt[band]++; perDepth[band] += mask[(size_t)l * R + c]; } }
		P("   excluded cells of frame 1 per 5 mm band:");
		for (int i = 0; i < 8; i++) P(" %d-%d mm %.1f %%;", 5 * i, 5 * i + 5, cnt[i] ? 100.0 * perDepth[i] / cnt[i] : 0.0);
		P("\n");
	}
	ScCal::NoiseResult nz; ScCal::LensResult ln; LARGE_INTEGER t2, t3; QueryPerformanceCounter(&t2); ScCal::Noise(in, nz); ScCal::Lens(in, ln); QueryPerformanceCounter(&t3);
	P("   time of one point (20 frames 2075 x 384, this PC, one thread): level + QC %.0f ms, noise + lens echo %.0f ms\n",
		(t1.QuadPart - t0.QuadPart) * 1000.0 / fq.QuadPart, (t3.QuadPart - t2.QuadPart) * 1000.0 / fq.QuadPart);
	ScCal::Level(in, b, 0.0);
	double mx = 0, mean = 0, at = 0; int n = 0;
	for (size_t i = 0; i < a.z.size(); i++) { if (a.z[i] < 2 || a.z[i] > 39) continue; const double d = a.p[i] - b.p[i]; mean += d; n++; if (std::fabs(d) > mx) { mx = std::fabs(d); at = a.z[i]; } }
	P("   %d frames %d x %d: QC %s (corr %.4f, excluded %.1f %%, envelope max %.1f %% FS%s%ls); with - without exclusion: mean %+.3f dB, max %.3f dB (at %.2f mm)\n",
		(int)fr.size(), L, R, a.qcOk ? "ok" : "FAILED", a.corrMin, 100 * a.exclFrac, 100 * a.maxEnvFrac, a.qc.empty() ? "" : "; ", a.qc.c_str(), mean / (std::max)(1, n), mx, at);
}

// ---------- 2) noise ----------
static void Test2()
{
	P("\n2) noise in air, NOISE2 recordings (20 frames each) vs NOISE-2 (noise_air.py, 14.12): counts per component\n");
	struct C { const wchar_t* f; const char* name; double ref06, ref3339; } cs[] = {
		{ L"C:\\rx\\recordings\\NOISE2\\14.00.42_14-12-2026_L15-7H40-A5-noise_air_10MHz_F18_P0.bin", "10 MHz", 1.30, 3.30 },
		{ L"C:\\rx\\recordings\\NOISE2\\14.03.21_14-12-2026_L15-7H40-A5-noise_air_13MHz_F18_P0.bin", "13.3 MHz", 1.01, 2.65 } };
	for (auto& c : cs)
	{
		std::vector<Frm> fr; int L = 0, R = 0;
		if (!LoadRf5(c.f, fr, L, R)) { P("   %s: cannot read %ls\n", c.name, c.f); g_fail++; continue; }
		std::vector<AciInput> in; for (auto& f : fr) in.push_back(In(f, L, R));
		ScCal::NoiseResult n; ScCal::LensResult le;
		ScCal::Noise(in, n); ScCal::Lens(in, le);
		auto band = [&](double a, double b) { double s = 0; int k = 0; for (size_t i = 0; i < n.layerZ0.size(); i++) if (n.layerZ0[i] >= a - 1e-9 && n.layerZ0[i] + 1 <= b + 1e-9) { s += n.layerComp[i]; k++; } return k ? s / k : 0; };
		const double b1 = band(0, 6), b2 = band(33, 39);
		P("   %s: %d frames %d x %d; 0-6 mm %.3f (NOISE-2 %.2f, %+.1f %%), 33-39 mm %.3f (NOISE-2 %.2f, %+.1f %%); noise < 1 count: %s; lens echo median %.1f dB\n",
			c.name, n.frames, L, R, b1, c.ref06, 100 * (b1 / c.ref06 - 1), b2, c.ref3339, 100 * (b2 / c.ref3339 - 1),
			n.lowFrom < 0 ? "none" : (std::to_string(n.lowFrom).substr(0, 4) + ".." + std::to_string(n.lowTo).substr(0, 4) + " mm").c_str(), le.medianDb);
		P("     layers (mm: counts/comp, dB):");
		for (size_t i = 0; i < n.layerZ0.size(); i += 3) P(" %g:%.2f/%.1f", n.layerZ0[i], n.layerComp[i], n.layerDb[i]);
		P("\n");
		Check(std::fabs(b1 / c.ref06 - 1) <= 0.05 && std::fabs(b2 / c.ref3339 - 1) <= 0.05, "noise within 5 % of NOISE-2 at 0-6 and 33-39 mm");
	}
}

// ---------- 3) PH2 profile ----------
static void Test3()
{
	P("\n3) level profile, PH2 ArtUs_20261216 (3 frames, Leeds phantom) vs reference ref_ph2_level.py (lateral median, 1 mm, no exclusion)\n");
	const wchar_t* fs[] = { L"C:\\rx\\recordings\\PH2\\ArtUs_20261216\\19.09.41_16-12-2026_L15-7H40-A5-1.bin", L"C:\\rx\\recordings\\PH2\\ArtUs_20261216\\19.09.41_16-12-2026_L15-7H40-A5-2.bin",
		L"C:\\rx\\recordings\\PH2\\ArtUs_20261216\\19.11.56_16-12-2026_L15-7H40-A5-3.bin" };
	std::vector<Frm> fr; int L = 0, R = 0;
	for (auto f : fs) if (!LoadRf5(f, fr, L, R)) { P("   cannot read %ls\n", f); g_fail++; return; }
	std::vector<AciInput> in; for (auto& f : fr) in.push_back(In(f, L, R));
	AciProfile ref; std::wstring err;
	if (!ref.Load(L"C:\\rx\\results\\tmp_20261217\\ph2_ref_level.csv", &err)) { P("   reference not found: %ls (run ref_ph2_level.py)\n", err.c_str()); g_fail++; return; }
	ScCal::LevelResult a, b;
	ScCal::Level(in, a, 0.0); ScCal::Level(in, b, 3.0);
	auto cmp = [&](const ScCal::LevelResult& r, double& mx, double& mean, double& at)
	{
		mx = 0; mean = 0; int n = 0;
		for (size_t i = 0; i < r.z.size(); i++) { if (r.z[i] < 2 || r.z[i] > 39) continue; const double d = r.p[i] - ref.At(r.z[i]); mean += d; n++; if (std::fabs(d) > mx) { mx = std::fabs(d); at = r.z[i]; } }
		mean /= (std::max)(1, n);
	};
	double m0, e0, a0, m3, e3, a3;
	cmp(a, m0, e0, a0); cmp(b, m3, e3, a3);
	P("   %d frames %d x %d; without exclusion: max |C++ - reference| %.4f dB (at %.2f mm), mean %+.4f dB over 2..39 mm\n", (int)fr.size(), L, R, m0, a0, e0);
	Check(m0 <= 0.1, "C++ level profile = reference within 0.1 dB on 2..39 mm");
	P("   with the exclusion (3 dB, 1x1 mm): excluded %.1f %% of cells; difference to the reference max %.3f dB (at %.2f mm), mean %+.3f dB\n", 100 * b.exclFrac, m3, a3, e3);
	P("     depth:  ref   excl-ref  (every 2 mm)\n");
	for (size_t i = 0; i < b.z.size(); i++) if (std::fmod(b.z[i] + 1e-9, 2.0) < 0.01 && b.z[i] >= 2 && b.z[i] <= 38) P("     %5.1f  %6.2f  %+6.2f\n", b.z[i], ref.At(b.z[i]), b.p[i] - ref.At(b.z[i]));
	P("   note: the 3 frames are 3 different views (wires, cylinders), so the frame correlation QC does not apply here (%.3f)\n", b.corrMin);
}

// ---------- 4) choice and interpolation ----------
static void Test4(const std::wstring& tmp)
{
	P("\n4) profile choice in a set (index.csv) and interpolation weights; profile value = 1000 + 10*focus + power, so a blend must give\n"
	  "   exactly 1000 + 10*focus_used + power_used\n");
	CreateDirectoryW(tmp.c_str(), NULL);
	ScCal::SetInfo s; s.dir = tmp; s.probe = L"L15-7H40-A5"; s.serial = L"TEST"; s.apodInUse = L"L15-7H40-A5,ver.2"; s.created = L"test"; s.phantom = L"CIRS 040GSE";
	auto add = [&](long f, const wchar_t* d, double fo, double pw)
	{
		wchar_t n[160]; swprintf_s(n, L"calib_T_%sMHz_P%g_F%g_%s.csv", ScCal::MHz(f).c_str(), pw, fo, d);
		std::vector<double> z, v; for (int i = 0; i <= 160; i++) { z.push_back(i * 0.25); v.push_back(1000 + 10 * fo + pw); }
		ScCal::WriteCsv(tmp + L"\\" + n, { L"test" }, L"z_mm,P_dB", { z, v }, nullptr);
		s.e.push_back({ f, d, fo, pw, n });
	};
	for (double fo : { 8.0, 13.0, 18.0, 25.0, 32.0 }) for (double pw : { 0.0, -10.0 }) add(10000000, L"High", fo, pw);
	add(10000000, L"High", 18, -6);
	add(10000000, L"Standard", 18, 0);
	ScCal::SaveIndex(s, nullptr);
	ScCal::SetInfo s2; std::wstring err;
	Check(ScCal::LoadIndex(tmp, s2, &err) && s2.e.size() == s.e.size() && s2.apodInUse == s.apodInUse, "index.csv written and read back");
	struct K { const char* what; long f; const wchar_t* d; double fo, pw; const char* mode; int nfiles; double fUsed, pUsed; } ks[] = {
		{ "exact", 10000000, L"High", 18, 0, "exact", 1, 18, 0 },
		{ "between focuses 13 / 18", 10000000, L"High", 15.5, 0, "interpolated", 2, 15.5, 0 },
		{ "between powers 0 / -10 (focus 13)", 10000000, L"High", 13, -4, "interpolated", 2, 13, -4 },
		{ "between powers 0 / -6 (focus 18 has -6)", 10000000, L"High", 18, -3, "interpolated", 2, 18, -3 },
		{ "between focuses and powers", 10000000, L"High", 10.5, -5, "interpolated", 4, 10.5, -5 },
		{ "focus outside (40 mm) -> edge 32", 10000000, L"High", 40, 0, "interpolated", 1, 32, 0 },
		{ "power outside (+3 dB) -> edge 0", 10000000, L"High", 25, 3, "interpolated", 1, 25, 0 },
		{ "Standard: one point, other focus -> edge", 10000000, L"Standard", 13, 0, "interpolated", 1, 18, 0 },
		{ "frequency not in the set -> fallback", 13300000, L"High", 18, 0, "fallback", 0, 0, 0 },
		{ "density not in the set -> fallback", 10000000, L"Low", 18, 0, "fallback", 0, 0, 0 } };
	P("   | case | request (MHz, density, focus, power) | result | expected | check |\n   |---|---|---|---|---|\n");
	for (auto& k : ks)
	{
		ScCal::Pick pk; const bool ok = ScCal::Choose(s2, k.f, k.d, k.fo, k.pw, pk);
		bool good = pk.mode == std::wstring(k.mode, k.mode + strlen(k.mode)) && (int)pk.w.size() == k.nfiles;
		double val = 0, sw = 0;
		if (ok) { AciProfile b; if (ScCal::Blend(pk, b, &err)) val = b.At(10); for (auto& w : pk.w) sw += w.second; good = good && std::fabs(sw - 1) < 1e-9 && std::fabs(val - (1000 + 10 * k.fUsed + k.pUsed)) < 1e-6; }
		P("   | %s | %ls %ls %g %g | %ls -> %.4f | %s, %d files, %.4f | %s |\n", k.what, ScCal::MHz(k.f).c_str(), k.d, k.fo, k.pw, ScCal::PickStr(pk).c_str(), val,
			k.mode, k.nfiles, k.nfiles ? 1000 + 10 * k.fUsed + k.pUsed : 0.0, good ? "OK" : "FAIL");
		if (!good) g_fail++;
	}
	const std::wstring aj = tmp + L"\\active.json"; DeleteFileW(aj.c_str());
	std::wstring d1, d2;
	ScCal::SetActive(aj, L"L15-7H40-A5", L"C:\\rx\\calib\\X\\1", nullptr); ScCal::SetActive(aj, L"L12-3", L"C:\\rx\\calib\\Y", nullptr); ScCal::SetActive(aj, L"L15-7H40-A5", L"C:\\rx\\calib\\X\\2", nullptr);
	Check(ScCal::ActiveSet(aj, L"L15-7H40-A5", d1) && d1 == L"C:\\rx\\calib\\X\\2" && ScCal::ActiveSet(aj, L"L12-3", d2) && d2 == L"C:\\rx\\calib\\Y" && !ScCal::ActiveSet(aj, L"none", d2),
		"active.json: set, replace, read; unknown probe -> no set (fallback)");
	Check(!ScCal::ActiveSet(tmp + L"\\missing.json", L"L15-7H40-A5", d1), "no active.json -> no set (fallback)");
}

// ---------- 5) Verify and -6 dB ----------
static void Test5(const std::vector<double>& z, const std::vector<double>& p, const std::vector<Frm>& fr)
{
	P("\n5) Verify on synthetic frames (position 1) with the recovered P_cal; -6 dB check on exact profiles\n");
	AciProfile cal; cal.z = z; cal.v = p;
	AciProfile tgt; std::wstring err;
	if (!tgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err)) { P("   target not found\n"); g_fail++; return; }
	double g = 0, e = 0, d = 0;
	const AciInput in = In(fr[0], 2075, 384);
	const bool ok = ScCal::VerifyGray(in, cal, tgt, 46, 60, g, e, d, &err);
	P("   gray 12-20 mm %.1f, expected %.1f, error %+.2f dB (tolerance 1 dB = 4.3 levels at DR 60)%s\n", g, e, d, ok ? "" : " - render failed");
	Check(ok && std::fabs(d) <= 1.0, "Verify within 1 dB");
	std::vector<double> a = p, b = p, m = p;
	for (auto& v : b) v -= 10; for (auto& v : m) v -= 6;
	const double x = ScCal::PowerInterpCheck(z, a, 0, b, -10, m, -6);
	P("   -6 dB check with P(-10) = P0 - 10, P(-6) = P0 - 6: max |predicted - measured| %.4f dB\n", x);
	Check(x < 1e-9, "-6 dB check: linear case gives 0");
	for (size_t i = 0; i < m.size(); i++) m[i] += 0.3 * std::sin(z[i]);
	const double y = ScCal::PowerInterpCheck(z, a, 0, b, -10, m, -6);
	P("   with +-0.3 dB ripple added to the measured -6 profile: %.3f dB (<= 0.5 -> pass)\n", y);
	Check(y > 0.29 && y <= 0.3001, "-6 dB check sees a 0.3 dB deviation");
}

// ---------- 6) strip (18.12d) ----------
static void StripLevelCompare(const wchar_t* name, const std::vector<Frm>& fr, int L, int R)
{
	std::vector<AciInput> in; for (auto& f : fr) in.push_back(In(f, L, R));
	ScCal::LevelResult a; ScCal::Level(in, a, 3.0, 0.5);
	int c0 = 0, c1 = 0; ScCal::StripBeams(R, 0.1, 8, 0, c0, c1);
	std::vector<AciInput> sv; for (auto& x : in) sv.push_back(ScCal::StripView(x, c0, c1));
	ScCal::LevelResult b; ScCal::Level(sv, b, 3.0, 0.5);
	double mean = 0, mx = 0; int n = 0;
	for (size_t i = 0; i < a.z.size() && i < b.z.size(); i++) { if (a.z[i] < 2 || a.z[i] > 39) continue; const double d = b.p[i] - a.p[i]; mean += d; n++; mx = (std::max)(mx, std::fabs(d)); }
	P("   %ls, %d frames: excluded full width %.1f %% (QC %s), strip 8 mm centre (beams %d..%d) %.1f %% (QC %s); P strip - P full, 2-39 mm: mean %+.2f dB, max %.2f dB\n",
		name, (int)fr.size(), 100 * a.exclFrac, a.qcOk ? "ok" : "failed", c0, c1 - 1, 100 * b.exclFrac, b.qcOk ? "ok" : "failed", n ? mean / n : 0.0, mx);
	P("   strip 8 mm moved across the width (frame 1, live uniformity on 2..%.0f mm):\n", L * 0.01925);
	for (double xs = -15; xs <= 15.01; xs += 5)
	{
		int s0, s1; if (!ScCal::StripBeams(R, 0.1, 8, xs, s0, s1)) continue;
		ScCal::StripStats st; ScCal::StripUniformity(ScCal::StripView(in[0], s0, s1), st, 3.0, 0.5, 2.0, L * 0.01925);
		P("      x %+5.1f mm: %ls\n", xs, ScCal::StripVerdictText(st).c_str());
	}
}

static void Test6()
{
	P("\n6) strip (18.12d): StripBeams, StripView, excluded share strip vs full width, live verdict\n");
	int c0, c1;
	const bool b1 = ScCal::StripBeams(384, 0.1, 8, 0, c0, c1);
	P("   StripBeams(384 beams, 0.1 mm, 8 mm, x 0) -> beams %d..%d (%d)\n", c0, c1 - 1, c1 - c0);
	Check(b1 && c0 == 152 && c1 == 232, "8 mm at the centre = 80 beams 152..231 (x -3.95..+3.95 mm)");
	int d0, d1; const bool b2 = ScCal::StripBeams(384, 0.1, 8, -17, d0, d1), b3 = ScCal::StripBeams(384, 0.1, 8, 25, c0, c1);
	P("   x -17 mm -> beams %d..%d (clipped at the edge); x +25 mm -> %s\n", d0, d1 - 1, b3 ? "accepted" : "refused (outside the array)");
	Check(b2 && d0 == 0 && d1 == 62 && !b3, "strip clipped at the array edge, refused outside");
	const double e3 = ScCal::StripRandomErrDb(38.4, 3), e8 = ScCal::StripRandomErrDb(8, 3), e81 = ScCal::StripRandomErrDb(8, 1);
	P("   random error of the profile: full width 3 positions %.3f dB, 8 mm 3 positions %.3f dB, 8 mm 1 position %.3f dB\n", e3, e8, e81);
	Check(std::fabs(e3 - 0.14) < 1e-9 && std::fabs(e8 - 0.14 * std::sqrt(38.4 / 8)) < 1e-9, "error scale 0.14 dB * sqrt(38.4 * 3 / (width * positions))");
	// strip view = copied sub-frame (bitwise)
	{
		const int L = 2075, R = 384;
		std::vector<Frm> fr; std::vector<uint8_t> tg; MakePosition(0, L, R, 0.01925, 0.1, fr, tg, 0, 0, 3);
		ScCal::StripBeams(R, 0.1, 8, -11.15, c0, c1);
		std::vector<AciInput> sv; std::vector<Frm> cp(fr.size()); std::vector<AciInput> ci;
		for (size_t k = 0; k < fr.size(); k++)
		{
			sv.push_back(ScCal::StripView(In(fr[k], L, R), c0, c1));
			cp[k].pitch = fr[k].pitch; cp[k].d.assign(fr[k].d.begin() + (size_t)c0 * fr[k].pitch, fr[k].d.begin() + (size_t)c1 * fr[k].pitch);
			ci.push_back(In(cp[k], L, c1 - c0));
		}
		ScCal::LevelResult a, b; std::vector<uint8_t> ma, mb;
		ScCal::Level(sv, a, 3.0, 0.5, &ma); ScCal::Level(ci, b, 3.0, 0.5, &mb);
		const bool same = a.p == b.p && a.exclFrac == b.exclFrac && ma == mb;
		Check(same, "Level on the strip view = Level on a copied sub-frame, bitwise (profile, mask, excluded share)");
		// verdict: strip over the wire column (synthetic x 8 mm = -11.15 from the centre) vs speckle only
		ScCal::StripStats w; ScCal::StripUniformity(sv[0], w, 3.0, 0.5, 2.0, 39.0);
		std::vector<Frm> f1; MakePosition(0, L, R, 0.01925, 0.1, f1, tg, 1, 0, 1);
		ScCal::StripBeams(R, 0.1, 8, 0, c0, c1);
		ScCal::StripStats u; ScCal::StripUniformity(ScCal::StripView(In(f1[0], L, R), c0, c1), u, 3.0, 0.5, 2.0, 39.0);
		P("   synthetic, strip over the wire column: %ls\n   synthetic speckle only, centre strip: %ls\n", ScCal::StripVerdictText(w).c_str(), ScCal::StripVerdictText(u).c_str());
		Check(u.ok && u.verdict == 0 && w.ok && w.exclFrac > u.exclFrac, "speckle only -> \"Strip uniform\"; wires in the strip -> more cells excluded");
	}
	std::vector<Frm> fr; int L = 0, R = 0;
	if (LoadRf5(L"C:\\rx\\recordings\\ELEV1\\ArtUs_20261210\\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin", fr, L, R))
		StripLevelCompare(L"ELEV1 focus13 (CIRS 040GSE, 10.12)", fr, L, R);
	else P("   ELEV1 recording not readable\n");
	WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(L"C:\\rx\\recordings\\CAL1\\ArtUs_20261218\\*calpos*", &fd);
	if (h == INVALID_HANDLE_VALUE) P("   CAL1: no C:\\rx\\recordings\\CAL1\\ArtUs_20261218\\*calpos* recordings yet - skipped\n");
	else
	{
		do
		{
			std::vector<Frm> f2; int L2 = 0, R2 = 0;
			const std::wstring p = std::wstring(L"C:\\rx\\recordings\\CAL1\\ArtUs_20261218\\") + fd.cFileName;
			if (LoadRf5(p, f2, L2, R2)) StripLevelCompare(fd.cFileName, f2, L2, R2);
		} while (FindNextFileW(h, &fd));
		FindClose(h);
	}
}

int wmain(int argc, wchar_t** argv)
{
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\calibration_tab";
	CreateDirectoryW(out.c_str(), NULL);
	_wfopen_s(&g_out, (out + L"\\calib_test.txt").c_str(), L"w");
	P("calib_test - offline checks of ScCalibMath (TASK_artus_studio_calibration_tab.md, item 7)\n");
	std::vector<double> z, p; std::vector<Frm> fr;
	Test1(z, p, fr);
	Test1b();
	Test2();
	Test3();
	Test4(L"C:\\rx\\results\\tmp_20261218\\calib_set_test");
	Test5(z, p, fr);
	Test6();
	P("\nRESULT: %s (failures %d)\n", g_fail ? "FAILURES" : "ALL CHECKS PASSED", g_fail);
	if (g_out) fclose(g_out);
	return g_fail;
}
