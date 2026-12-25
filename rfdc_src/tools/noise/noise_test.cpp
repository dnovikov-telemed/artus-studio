// noise_test.cpp - TASK_artus_studio_noise.md (25.12.2026), item 1: checks of Noise reduction without the device.
// Built from rfdc_src\sample (AciChain, AciCompound, AciHilbert, FrameAvg, AciSimd). Output: <out>\noise_test.txt, dumps in <out>\dump.
//   NOISE2 (air, point 4): 10 MHz (N from the active set 20261221_192213, noise_..._10MHz_High.csv) and 13 MHz (no 13 MHz in the set:
//     N measured from the record itself as the calibration does it: 10 lg(mean |Z(k+1) - Z(k)|^2 / 2), 1 mm mean, every 0.25 mm);
//     live order without compound: LevelL -> FA (Off / Traditional 3 / Adaptive) -> Render (Noise reduction, LCC, gray) with G 50, DR 72;
//     mean gray at 16-36 mm for Noise reduction 0 / 50 / 100 %, LCC off and on.
//   neck (HILB1 comp, point 3 -> AciHilbert): compound Steady and Tracking (ax3) as the live path; gray change between adjacent
//     outputs (all / transition zone) for 0 / 50 / 100 %, FA Off and Adaptive; dumps for aci_chain\noise_reduction.py (C++ = Python,
//     s > 15 dB, halo PNG).
//   time: NoiseReduce on 865 x 384 (dz 0.05775, dx 0.1003 mm), AVX2 / SSE2, threads 1 / 4 / 8; SSE2 = AVX2 bit for bit;
//   0 %: Render with N(z) set and 0 % = Render without N(z) (hash of every gray picture).
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <cstdarg>
#include <vector>
#include <string>
#include <algorithm>
#include <chrono>
#include <thread>
#include "AciCompound.h"
#include "AciHilbert.h"
#include "AciChain.h"
#include "AciSimd.h"
#include "FrameAvg.h"

static FILE* g_rep = nullptr;
static void P(const char* f, ...)
{
	va_list a; va_start(a, f); vprintf(f, a); va_end(a);
	if (g_rep) { va_start(a, f); vfprintf(g_rep, f, a); va_end(a); fflush(g_rep); }
}

struct Frame
{
	int S = 0, B = 0, src = 4;
	std::vector<uint8_t> buf; int pitch = 0;
	std::vector<double> bx;
	double angle = 0, x0 = 0, xs = 0, z0 = 0, dz = 0.01925;
};
struct Rec { std::string name; std::wstring path; double periodUs; std::vector<Frame> fr; std::vector<double> ox, og; };

static bool ReadAllF64(const std::wstring& fn, std::vector<double>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"rb") || !f) return false;
	fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
	v.resize(n / 8); const size_t r = fread(v.data(), 8, v.size(), f); fclose(f); return r == v.size();
}

// RF0005 records (as tools\fa_single): point 4 -> interleaved I/Q, point 3 -> AciHilbert (shift 3)
static bool ReadRec(Rec& r, int maxFrames)
{
	FILE* f = nullptr; if (_wfopen_s(&f, r.path.c_str(), L"rb") || !f) return false;
	char tag[6]; if (fread(tag, 1, 6, f) != 6 || memcmp(tag, "RF0005", 6)) { fclose(f); return false; }
	AciHilbert hil; hil.SetThreads(4);
	while ((int)r.fr.size() < maxFrames)
	{
		int A[13]; if (fread(A, 4, 13, f) != 13) break;
		const int L = A[7], R = A[8], bits = A[10], src = A[4], Pp = (std::max)(1, A[12]);
		if (Pp != 1 || (src != 3 && src != 4) || (bits != 16 && bits != 32)) break;
		Frame fr; fr.S = L; fr.B = R; fr.src = src; fr.z0 = A[11];
		std::vector<int> pos(3 * (size_t)R);
		if (fread(pos.data(), 4, pos.size(), f) != pos.size()) break;
		std::vector<uint32_t> ts(R); if (fread(ts.data(), 4, ts.size(), f) != ts.size()) break;
		const size_t npl = (size_t)L * R, n = npl * (src == 4 ? 2 : 1);
		std::vector<int16_t> x(n); if (fread(x.data(), 2, n, f) != n) break;
		fr.bx.resize(R);
		for (int j = 0; j < R; j++) fr.bx[j] = pos[3 * j] / 10.0 / 100.0;
		fr.angle = pos[2] / 1e6; fr.x0 = pos[0] / 1000.0; fr.xs = (pos[3 * (R - 1)] - pos[0]) / 1000.0 / (R - 1);
		if (src == 4)
		{
			fr.pitch = 4 * (L + 2);
			fr.buf.assign((size_t)fr.pitch * R, 0);
			for (int c = 0; c < R; c++)
			{
				int16_t* d = (int16_t*)(fr.buf.data() + (size_t)c * fr.pitch);
				memcpy(d, &ts[c], 4);
				for (int l = 0; l < L; l++) { d[2 + 2 * l] = x[(size_t)c * L + l]; d[3 + 2 * l] = x[npl + (size_t)c * L + l]; }
			}
		}
		else
		{
			const int p3 = 2 * (L + 2);
			std::vector<uint8_t> raw3((size_t)p3 * R, 0);
			for (int c = 0; c < R; c++)
			{
				int16_t* d = (int16_t*)(raw3.data() + (size_t)c * p3);
				memcpy(d, &ts[c], 4); memcpy(d + 2, x.data() + (size_t)c * L, 2 * (size_t)L);
			}
			std::vector<uint8_t> dst; int dp = 0;
			if (!hil.Convert(raw3.data(), raw3.size(), R, L, p3, 3, dst, dp)) { fclose(f); return false; }
			fr.buf.swap(dst); fr.pitch = dp;
		}
		r.fr.push_back(std::move(fr));
	}
	fclose(f);
	return !r.fr.empty();
}

static AciCompSub SubOf(const Frame& fr)
{
	AciCompSub s;
	const int16_t* b = (const int16_t*)fr.buf.data(); s.I = b + 2; s.Q = b + 3; s.beamStride = fr.pitch / 2; s.sampleStride = 2;
	s.S = fr.S; s.B = fr.B; s.dzMm = fr.dz; s.x0Mm = fr.x0; s.xStepMm = fr.xs; s.z0Mm = fr.z0; s.angleRad = fr.angle; s.beamX = fr.bx.data();
	return s;
}
static AciInput InOf(const Frame& fr)
{
	AciInput in; const int16_t* b = (const int16_t*)fr.buf.data();
	in.I = b + 2; in.Q = b + 3; in.beamStride = fr.pitch / 2; in.sampleStride = 2; in.L = fr.S; in.R = fr.B; in.dzMm = fr.dz; in.dxMm = fabs(fr.xs); in.z0Mm = fr.z0;
	return in;
}

static const std::wstring kSet = L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\";
static const std::wstring kTv = L"C:\\rx\\aci_chain\\test_vectors_compound_rules\\";
static std::wstring g_out;
static AciProfile g_tgt;

static bool LoadOffsets(const std::string& on, int S, std::vector<double>& ox, std::vector<double>& og)
{
	const std::wstring w(on.begin(), on.end());
	if (!(ReadAllF64(kTv + L"offx_" + w + L".f64", ox) && ReadAllF64(kTv + L"offg_" + w + L".f64", og))) return false;
	if ((int)ox.size() > S) ox.resize(S);
	if ((int)og.size() > S) og.resize(S);
	while ((int)ox.size() < S) ox.push_back(ox.back());
	while ((int)og.size() < S) og.push_back(og.back());
	return true;
}
static void OffsetsFor(const std::vector<double>& ox0, const std::vector<double>& og0, int Snat, int f, std::vector<double>& ox, std::vector<double>& og)
{
	const int S = Snat / f;
	ox.resize(S); og.resize(S);
	for (int k = 0; k < S; k++) { const int i = (std::min)((int)ox0.size() - 1, f * k + (f - 1) / 2); ox[k] = ox0[i]; og[k] = og0[i]; }
}

// P_use = max(P_cal, N + 10) (ini [aci] noise_margin_db = 10, as the program)
static AciProfile PUse(const AciProfile& cal, const AciProfile& n, double margin = 10)
{
	AciProfile u = cal;
	for (size_t k = 0; k < u.z.size(); k++) { const double fl = n.At(u.z[k]) + margin; if (fl > u.v[k]) u.v[k] = fl; }
	return u;
}

// N(z) of an air record as the calibration: 10 lg(mean over beams and frame pairs |Z(k+1) - Z(k)|^2 / 2), 1 mm mean (reflect), every 0.25 mm
static AciProfile NoiseOfRecord(const Rec& r)
{
	const Frame& f0 = r.fr[0];
	const int L = f0.S, B = f0.B;
	std::vector<double> m(L, 0.0);
	long long cnt = 0;
	for (size_t k = 0; k + 1 < r.fr.size(); k++)
	{
		const int16_t* a = (const int16_t*)r.fr[k].buf.data(); const int16_t* b = (const int16_t*)r.fr[k + 1].buf.data();
		for (int c = 0; c < B; c++)
			for (int l = 0; l < L; l++)
			{
				const size_t o = (size_t)c * (f0.pitch / 2) + 2 + 2 * (size_t)l;
				const double di = (double)b[o] - a[o], dq = (double)b[o + 1] - a[o + 1];
				m[l] += (di * di + dq * dq) / 2.0;
			}
		cnt += B;
	}
	for (double& v : m) v = 10.0 * log10(v / cnt);
	const int N = (std::max)(1, (int)std::lround(1.0 / f0.dz));
	auto refl = [&](long long j) { while (j < 0 || j >= L) { if (j < 0) j = -j - 1; if (j >= L) j = 2LL * L - j - 1; } return m[(size_t)j]; };
	std::vector<double> s(L);
	for (int i = 0; i < L; i++) { double t = 0; for (long long j = (long long)i - N / 2; j <= (long long)i + N - N / 2 - 1; j++) t += refl(j); s[i] = t / N; }
	AciProfile p;
	for (int q = 0; q * 0.25 < (L - 1) * f0.dz; q++)
	{
		const double z = q * 0.25, fi = z / f0.dz; const int i = (int)fi;
		p.z.push_back(z + f0.z0); p.v.push_back(i >= L - 1 ? s[L - 1] : s[i] + (fi - i) * (s[i + 1] - s[i]));
	}
	return p;
}

static void WriteF32(const std::wstring& fn, const float* d, size_t n) { FILE* f = nullptr; if (!_wfopen_s(&f, fn.c_str(), L"wb") && f) { fwrite(d, 4, n, f); fclose(f); } }
static void WriteU8(const std::wstring& fn, const uint8_t* d, size_t n) { FILE* f = nullptr; if (!_wfopen_s(&f, fn.c_str(), L"wb") && f) { fwrite(d, 1, n, f); fclose(f); } }
static void WriteCsv(const std::wstring& fn, const AciProfile& p)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"w") || !f) return;
	fprintf(f, "z_mm,N_dB\n"); for (size_t i = 0; i < p.z.size(); i++) fprintf(f, "%.4f,%.6f\n", p.z[i], p.v[i]); fclose(f);
}
static unsigned long long Fnv(const void* d, size_t n, unsigned long long h = 1469598103934665603ULL)
{
	const uint8_t* p = (const uint8_t*)d; for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; } return h;
}
static std::wstring W(const std::string& s) { return std::wstring(s.begin(), s.end()); }

static AciParams Params(double g, double dr, bool lcc, double nr)
{
	AciParams p; p.gain = g; p.dr = dr; p.nrPct = nr;
	p.lcc.on = lcc; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.windowMm = 2.5; p.lcc.k = p.lcc.c.KFor(dr, 86);
	return p;
}
static double MeanGray(const std::vector<uint8_t>& o, int nz, int nx, double dzO, double z0, double za, double zb)
{
	double s = 0; long long c = 0;
	for (int k = 0; k < nz; k++) { const double z = z0 + k * dzO; if (z < za || z > zb) continue; for (int j = 0; j < nx; j++) { s += o[(size_t)k * nx + j]; c++; } }
	return c ? s / c : -1;
}

// ---- NOISE2: mean gray 16-36 mm ----
static void RunAir(const Rec& r, const AciProfile& cal, const AciProfile& noise, const char* nNote)
{
	P("\n== %s: %zu frames %d x %d, z0 %.1f mm, %.1f ms apart (assumed); P_use = max(P_cal, N + 10); N: %s\n", r.name.c_str(), r.fr.size(), r.fr[0].S, r.fr[0].B, r.fr[0].z0, r.periodUs / 1000, nNote);
	P("   mean gray at 16-36 mm, G 50, DR 72, frames 11.. of the record (FA settled); columns Noise reduction 0 / 50 / 100 %%\n");
	P("   %-5s %-14s %8s %8s %8s\n", "LCC", "FA", "0 %", "50 %", "100 %");
	const AciProfile pu = PUse(cal, noise);
	for (int lcc = 0; lcc < 2; lcc++)
		for (int m : { ACI_FA_OFF, ACI_FA_TRAD3, ACI_FA_ADAPTIVE })
		{
			double res[3];
			for (int q = 0; q < 3; q++)
			{
				const double nr = q * 50.0;
				AciChain ch; ch.SetThreads(4); ch.SetProfiles(pu, g_tgt); ch.SetNoise(noise);
				AciChain lev; lev.SetThreads(4);
				AciFa fa; fa.SetThreads(4); AciFaParams fp; fp.mode = m; fa.SetParams(fp);
				const AciParams p = Params(50, 72, lcc != 0, nr);
				double s = 0; int c = 0;
				for (size_t k = 0; k < r.fr.size(); k++)
				{
					const AciInput in0 = InOf(r.fr[k]);
					std::vector<float> x; lev.LevelL(in0, p, x);
					const long long t = (long long)(r.periodUs * k);
					if (m != ACI_FA_OFF) fa.ProcessL(x.data(), in0.L, in0.R, in0.dzMm, in0.dxMm, t);
					AciInput in = in0; in.I = in.Q = nullptr; in.Lsrc = x.data();
					std::vector<uint8_t> o; int nz = 0, nx = 0; std::wstring why;
					if (!ch.Render(in, p, o, nz, nx, nullptr, &why)) { P("ERROR %ls\n", why.c_str()); return; }
					if (k >= 10) { s += MeanGray(o, nz, nx, ch.OutDzMm(), in.z0Mm, 16, 36); c++; }
					if (k == 12 && lcc == 1 && (m == ACI_FA_OFF || m == ACI_FA_ADAPTIVE))
					{
						char nm[96]; sprintf_s(nm, "%s_%s_nr%d_g.u8", r.name.c_str(), m == ACI_FA_OFF ? "off" : "adaptive", (int)nr);
						WriteU8(g_out + L"\\dump\\" + W(nm), o.data(), o.size());
						FILE* mf = nullptr; _wfopen_s(&mf, (g_out + L"\\dump\\gray_meta.txt").c_str(), L"a");
						if (mf) { fprintf(mf, "%s %d %d %.6f %.6f %.4f\n", nm, nz, nx, ch.OutDzMm(), ch.OutDxMm(), in.z0Mm); fclose(mf); }
					}
				}
				res[q] = s / (std::max)(c, 1);
			}
			P("   %-5s %-14ls %8.2f %8.2f %8.2f\n", lcc ? "on" : "off", AciFaModeTitle(m), res[0], res[1], res[2]);
		}
	// dump for C++ = Python: L after FA Off of frame 12, Noise reduction 50 and 100 %
	{
		AciChain lev; lev.SetThreads(4);
		const AciInput in0 = InOf(r.fr[12]);
		std::vector<float> x; lev.LevelL(in0, Params(50, 72, true, 0), x);
		const std::string base = r.name + "_f12";
		WriteF32(g_out + L"\\dump\\" + W(base) + L"_Lin.f32", x.data(), x.size());
		WriteCsv(g_out + L"\\dump\\" + W(base) + L"_N.csv", noise);
		for (int pct : { 50, 100 })
		{
			AciChain ch; ch.SetThreads(4); ch.SetNoise(noise);
			std::vector<float> y = x; ch.NoiseReduce(y.data(), in0.L, in0.R, in0.dzMm, in0.dxMm, in0.z0Mm, pct);
			char sfx[32]; sprintf_s(sfx, "_Lout%d.f32", pct);
			WriteF32(g_out + L"\\dump\\" + W(base) + W(sfx), y.data(), y.size());
		}
		FILE* mf = nullptr; _wfopen_s(&mf, (g_out + L"\\dump\\meta.txt").c_str(), L"a");
		if (mf) { fprintf(mf, "%s %d %d %.8f %.8f %.6f\n", base.c_str(), in0.L, in0.R, in0.dzMm, in0.dxMm, in0.z0Mm); fclose(mf); }
	}
}

// ---- neck: compound Steady / Tracking, temporal change, dumps ----
struct Preset { const char* name; double gmax; bool mc; int ax; };
static void RunNeck(const Rec& r, const AciProfile& cal, const AciProfile& noise)
{
	const Preset pr[2] = { { "Steady", 0.0, false, 1 }, { "Tracking", 1.0, true, 3 } };
	const AciProfile pu = PUse(cal, noise);
	std::vector<double> nz0, nv0; nz0 = noise.z; nv0 = noise.v;
	P("\n== neck (HILB1 comp, 10 MHz High; N: noise_L15-7H40-A5_10MHz_High.csv), G 50, DR 72, LCC on (Detail DR 86, knee 14 return_bright, 2.5 mm)\n");
	P("   change between adjacent outputs = mean |gray_k - gray_(k-1)| on the reference raster (outputs 3..), levels; NR ms = NoiseReduce in Render\n");
	P("   %-8s %-9s %5s %8s %10s %10s %8s %8s\n", "preset", "FA", "NR %", "outputs", "change", "ratio/0%", "NR ms", "gray 2-30");
	for (const Preset& p : pr)
		for (int m : { ACI_FA_OFF, ACI_FA_ADAPTIVE })
		{
			double base = 0;
			for (int nr : { 0, 50, 100 })
			{
				AciCompound c; AciCompParams q; q.rule = ACI_RULE_PYRAMID_DB; q.gateTarget = ACI_GT_CENTER; q.gateMax = p.gmax; q.motionComp = p.mc; q.geom = ACI_COMP_CORRECTED; q.gate = true; q.mcAxialAvg = p.ax;
				c.SetThreads(4); c.Configure(q, 10e6, 0.5f, 0.0f); c.SetNoise(nz0, nv0);
				{ std::vector<double> ox, og; OffsetsFor(r.ox, r.og, r.fr[0].S, AciCompound::AxialFactor(q), ox, og); c.SetRowOffsets(ox, og, 72); }
				AciFa fa; fa.SetThreads(4); AciFaParams fp; fp.mode = m; fa.SetParams(fp);
				AciChain ch; ch.SetProfiles(pu, g_tgt); ch.SetThreads(4); ch.SetNoise(noise);
				const AciParams pp = Params(50, 72, true, nr);
				std::vector<float> L; std::vector<uint8_t> prev;
				double chg = 0, nrMs = 0, gm = 0; int nch = 0, outs = 0;
				for (size_t k = 0; k < r.fr.size(); k++)
				{
					const long long t = (long long)(r.periodUs * k);
					std::wstring w;
					c.Intake(SubOf(r.fr[k]), t, &w);
					if (c.Output(L, nullptr, &w) != 1) continue;
					const int rows = c.OutS(), cols = r.fr[0].B;
					if (m != ACI_FA_OFF) fa.ProcessL(L.data(), rows, cols, c.OutDzMm(), fabs(r.fr[0].xs), t);
					AciInput in; in.L = rows; in.R = cols; in.dzMm = c.OutDzMm(); in.dxMm = fabs(r.fr[0].xs); in.z0Mm = c.OutZ0Mm(); in.Lsrc = L.data();
					std::vector<uint8_t> o; int nz = 0, nx = 0; std::wstring why;
					ch.Render(in, pp, o, nz, nx, nullptr, &why);
					outs++; nrMs += ch.LastNrMs(); gm += MeanGray(o, nz, nx, ch.OutDzMm(), in.z0Mm, 2, 30);
					if (outs >= 3 && prev.size() == o.size())
					{
						double s = 0; for (size_t i = 0; i < o.size(); i++) s += abs((int)o[i] - (int)prev[i]);
						chg += s / o.size(); nch++;
					}
					prev = o;
					// dumps: Steady, FA off: outputs 5, 10, 15 - L given to Noise reduction (+ its outputs), gray 0 / 100 %
					if (p.mc == false && m == ACI_FA_OFF && (outs == 5 || outs == 10 || outs == 15))
					{
						char nm[64]; sprintf_s(nm, "neck_o%02d", outs);
						if (nr == 0)
						{
							WriteF32(g_out + L"\\dump\\" + W(nm) + L"_Lin.f32", L.data(), L.size());
							WriteCsv(g_out + L"\\dump\\" + W(nm) + L"_N.csv", noise);
							for (int pc : { 50, 100 })
							{
								AciChain nc; nc.SetThreads(4); nc.SetNoise(noise);
								std::vector<float> y = L; nc.NoiseReduce(y.data(), rows, cols, in.dzMm, in.dxMm, in.z0Mm, pc);
								char sfx[32]; sprintf_s(sfx, "_Lout%d.f32", pc);
								WriteF32(g_out + L"\\dump\\" + W(nm) + W(sfx), y.data(), y.size());
							}
							FILE* mf = nullptr; _wfopen_s(&mf, (g_out + L"\\dump\\meta.txt").c_str(), L"a");
							if (mf) { fprintf(mf, "%s %d %d %.8f %.8f %.6f\n", nm, rows, cols, in.dzMm, in.dxMm, in.z0Mm); fclose(mf); }
						}
						char gn[64]; sprintf_s(gn, "%s_nr%d_g.u8", nm, nr);
						WriteU8(g_out + L"\\dump\\" + W(gn), o.data(), o.size());
						FILE* mf = nullptr; _wfopen_s(&mf, (g_out + L"\\dump\\gray_meta.txt").c_str(), L"a");
						if (mf) { fprintf(mf, "%s %d %d %.6f %.6f %.4f\n", gn, nz, nx, ch.OutDzMm(), ch.OutDxMm(), in.z0Mm); fclose(mf); }
					}
				}
				const double cm = nch ? chg / nch : 0;
				if (nr == 0) base = cm;
				P("   %-8s %-9ls %5d %8d %10.3f %10.3f %8.2f %8.2f\n", p.name, AciFaModeTitle(m), nr, outs, cm, base > 0 ? cm / base : 0.0, nrMs / (std::max)(outs, 1), gm / (std::max)(outs, 1));
			}
		}
}

// ---- time and SSE2 = AVX2 ----
static void RunTime(const AciProfile& noise)
{
	const int L = 865, R = 384; const double dz = 0.05775, dx = 0.1003, z0 = 0;
	std::vector<float> x0((size_t)L * R);
	unsigned s = 12345;
	for (size_t i = 0; i < x0.size(); i++) { s = s * 1103515245u + 12345u; const double u = ((s >> 8) & 0xFFFF) / 65536.0; const int l = (int)(i / R); x0[i] = (float)(10.0 + 50.0 * exp(-l / 400.0) + 12.0 * (u - 0.5)); }
	P("\n== time of NoiseReduce on %d x %d (dz %.5f, dx %.4f mm; kernels 0.6 / 0.8 mm FWHM), 300 runs, Noise reduction 100 %%\n", L, R, dz, dx);
	P("   %-5s %7s %10s %10s %10s\n", "SIMD", "threads", "mean ms", "95 % ms", "max ms");
	std::vector<float> ya, yb;
	for (int simd : { 1, 0 })
	{
		AciSimdForce(simd);
		if (simd == 1 && !AciSimdAvx2On()) { P("   AVX2 not available on this CPU\n"); continue; }
		for (int th : { 1, 4, 8 })
		{
			AciChain ch; ch.SetThreads(th); ch.SetNoise(noise);
			std::vector<double> t;
			std::vector<float> y;
			for (int k = 0; k < 320; k++)
			{
				y = x0;
				const auto a = std::chrono::steady_clock::now();
				ch.NoiseReduce(y.data(), L, R, dz, dx, z0, 100);
				const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
				if (k >= 20) t.push_back(ms);
			}
			std::vector<double> u = t; std::sort(u.begin(), u.end());
			double m = 0; for (double v : t) m += v; m /= t.size();
			P("   %-5s %7d %10.3f %10.3f %10.3f\n", simd ? "AVX2" : "SSE2", th, m, u[(size_t)(u.size() * 0.95)], u.back());
			if (th == 4) { if (simd) ya = y; else yb = y; }
		}
	}
	AciSimdForce(-1);
	if (!ya.empty() && !yb.empty())
	{
		size_t diff = 0; double mx = 0;
		for (size_t i = 0; i < ya.size(); i++) { if (memcmp(&ya[i], &yb[i], 4)) diff++; mx = (std::max)(mx, (double)fabs(ya[i] - yb[i])); }
		P("   SSE2 vs AVX2: %zu of %zu values differ (max |dL| %.3g dB) -> %s\n", diff, ya.size(), mx, diff == 0 ? "bit for bit" : "DIFFERENT");
	}
	{	// threads 1 vs 8: the same values
		std::vector<float> y1 = x0, y8 = x0;
		AciChain c1; c1.SetThreads(1); c1.SetNoise(noise); c1.NoiseReduce(y1.data(), L, R, dz, dx, z0, 100);
		AciChain c8; c8.SetThreads(8); c8.SetNoise(noise); c8.NoiseReduce(y8.data(), L, R, dz, dx, z0, 100);
		P("   threads 1 vs 8: %s\n", memcmp(y1.data(), y8.data(), y1.size() * 4) == 0 ? "bit for bit" : "DIFFERENT");
	}
}

// ---- 0 %: N(z) set + 0 % = no N(z), with / without FA and LCC, on NOISE2 10 MHz and the neck (no compound) ----
static void RunZero(const std::vector<Rec*>& recs, const AciProfile& cal, const AciProfile& noise)
{
	P("\n== 0 %%: Render with N(z) set and Noise reduction 0 %% = Render without N(z) (hash of every gray picture)\n");
	int bad = 0, n = 0;
	for (Rec* r : recs)
		for (int lcc = 0; lcc < 2; lcc++)
			for (int fl = 0; fl < 2; fl++)
			{
				AciChain a, b; a.SetThreads(4); b.SetThreads(4); a.SetProfiles(cal, g_tgt); b.SetProfiles(cal, g_tgt); a.SetNoise(noise);
				AciFa fa1, fa2; fa1.SetThreads(4); fa2.SetThreads(4); AciFaParams fp; fp.mode = fl ? ACI_FA_TRAD3 : ACI_FA_OFF; fa1.SetParams(fp); fa2.SetParams(fp);
				const AciParams p = Params(50, 72, lcc != 0, 0);
				for (size_t k = 0; k < (std::min)(r->fr.size(), (size_t)12); k++)
				{
					const AciInput in = InOf(r->fr[k]);
					std::vector<uint8_t> o1, o2; int nz, nx; std::wstring why;
					a.Render(in, p, o1, nz, nx, nullptr, &why, &fa1, (long long)(r->periodUs * k));
					b.Render(in, p, o2, nz, nx, nullptr, &why, &fa2, (long long)(r->periodUs * k));
					n++; if (Fnv(o1.data(), o1.size()) != Fnv(o2.data(), o2.size())) bad++;
				}
			}
	P("   %d pictures, %d differ -> %s\n", n, bad, bad == 0 ? "OK" : "FAILED");
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 2) { printf("usage: noise_test.exe <out dir>\n"); return 2; }
	g_out = argv[1];
	CreateDirectoryW(g_out.c_str(), nullptr);
	CreateDirectoryW((g_out + L"\\dump").c_str(), nullptr);
	DeleteFileW((g_out + L"\\dump\\meta.txt").c_str()); DeleteFileW((g_out + L"\\dump\\gray_meta.txt").c_str());
	_wfopen_s(&g_rep, (g_out + L"\\noise_test.txt").c_str(), L"w");
	P("noise_test (TASK_artus_studio_noise.md, item 1): rfdc_src\\sample; CPU threads %u, SIMD %ls\n", std::thread::hardware_concurrency(), AciSimdName());
	std::wstring err;
	AciProfile cal10, cal12, n10;
	if (!g_tgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err) || !cal10.Load(kSet + L"calib_L15-7H40-A5_10MHz_P0_F18_High.csv", &err) ||
	    !cal12.Load(kSet + L"calib_L15-7H40-A5_12MHz_P0_F18_High.csv", &err) || !n10.Load(kSet + L"noise_L15-7H40-A5_10MHz_High.csv", &err)) { P("ERROR %ls\n", err.c_str()); return 2; }
	Rec a10, a13, neck;
	a10.name = "air10"; a10.path = L"C:\\rx\\recordings\\NOISE2\\14.00.42_14-12-2026_L15-7H40-A5-noise_air_10MHz_F18_P0.bin"; a10.periodUs = 30000;
	a13.name = "air13"; a13.path = L"C:\\rx\\recordings\\NOISE2\\14.03.21_14-12-2026_L15-7H40-A5-noise_air_13MHz_F18_P0.bin"; a13.periodUs = 30000;
	neck.name = "neck"; neck.path = L"C:\\rx\\recordings\\HILB1\\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin"; neck.periodUs = 22200;
	for (Rec* r : { &a10, &a13, &neck })
	{
		if (!ReadRec(*r, 400)) { P("ERROR: cannot read %s\n", r->name.c_str()); return 2; }
		P("record %-5s: %zu frames %d x %d, point %d, z0 %.1f mm, dz %.5f, dx %.4f mm\n", r->name.c_str(), r->fr.size(), r->fr[0].S, r->fr[0].B, r->fr[0].src, r->fr[0].z0, r->fr[0].dz, fabs(r->fr[0].xs));
	}
	if (!LoadOffsets("vivo", neck.fr[0].S, neck.ox, neck.og)) { P("ERROR: row offsets\n"); return 2; }
	// N of the records themselves (calibration method) against the set file
	const AciProfile m10 = NoiseOfRecord(a10), m13 = NoiseOfRecord(a13);
	P("\nN(z), dB: set file 10 MHz High | NOISE2 10 MHz measured | NOISE2 13 MHz measured\n");
	for (double z : { 5.0, 10.0, 16.0, 20.0, 26.0, 30.0, 36.0, 39.0 }) P("   z %5.1f mm: %7.2f | %7.2f | %7.2f\n", z, n10.At(z), m10.At(z), m13.At(z));
	WriteCsv(g_out + L"\\noise_air13_measured.csv", m13);
	WriteCsv(g_out + L"\\noise_air10_measured.csv", m10);
	RunAir(a10, cal10, n10, "noise_L15-7H40-A5_10MHz_High.csv (active set)");
	RunAir(a13, cal12, m13, "measured from this record (no 13 MHz profile in the set; P_cal 12 MHz P0 F18 High)");
	RunNeck(neck, cal10, n10);
	RunZero({ &a10, &neck }, PUse(cal10, n10), n10);
	RunTime(n10);
	if (g_rep) fclose(g_rep);
	return 0;
}
