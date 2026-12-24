// speed2.cpp - TASK_artus_studio_speed2.md (24.12.2026): checks and stage times of the ACI chain without the device.
// old = 752155c (tools\speed2\ref, namespace ref), new = rfdc_src\sample with the SIMD level forced (AciSimdForce 0 = SSE2, 1 = AVX2).
// All subframes are given in the interleaved layout of the live path (I, Q pairs after 4 bytes of time stamp, pitch 4 (S + 2)).
//   mode cmp  - compound: old = new SSE2 = new AVX2 bit for bit (Mean, Pyramid dB, Smooth 30 %, SDK pyramid, SDK original, Steady,
//               Tracking ax 1 / 3; new with axial_avg 1); Hilbert SSE2 = AVX2; AciChain Render (L given, LCC) SSE2 = AVX2;
//               AciChain level (LevelL, I / Q) AVX2 vs SSE2 max |dL|
//   mode prof - time per stage, SSE2 and AVX2, 4 and 8 threads: Hilbert, compound Intake / Output (+ parts), AciChain Render (LCC)
//   mode ax   - axial_avg 1 / 2 / 3 (Steady, Tracking): outputs L for the quality checks (results\speed2\ax\<rec>_<preset>_ax<f>_<k>.f32)
// Records: Leeds a10 17.12 (point 4), COMP1 20.01.41 (point 4), HILB1 19.52.13 "20 frames comp" (neck, point 3 -> AciHilbert, shift 3).
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <cstdarg>
#include <vector>
#include <string>
#include <algorithm>
#include <chrono>
#include <memory>
#include <functional>
#include "AciCompound.h"
#include "AciHilbert.h"
#include "AciChain.h"
#include "AciSimd.h"
namespace ref {
#include "ref/AciCompound.h"
}

static FILE* g_rep = nullptr;
static int g_fail = 0;
static void P(const char* f, ...)
{
	va_list a; va_start(a, f); vprintf(f, a); va_end(a);
	if (g_rep) { va_start(a, f); vfprintf(g_rep, f, a); va_end(a); fflush(g_rep); }
}
static void Check(bool ok, const char* what) { P("   -> %s: %s\n", what, ok ? "OK" : "FAILED"); if (!ok) g_fail++; }
static double NowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

struct Frame
{
	int S = 0, B = 0, src = 4;
	std::vector<uint8_t> buf; int pitch = 0;     // interleaved: per beam int16 ts[2], then I, Q pairs
	std::vector<uint8_t> raw3; int pitch3 = 0;   // point 3: per beam int16 ts[2], then RF (Hilbert input)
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
			fr.pitch3 = 2 * (L + 2);
			fr.raw3.assign((size_t)fr.pitch3 * R, 0);
			for (int c = 0; c < R; c++)
			{
				int16_t* d = (int16_t*)(fr.raw3.data() + (size_t)c * fr.pitch3);
				memcpy(d, &ts[c], 4); memcpy(d + 2, x.data() + (size_t)c * L, 2 * (size_t)L);
			}
			std::vector<uint8_t> dst; int dp = 0;
			if (!hil.Convert(fr.raw3.data(), fr.raw3.size(), R, L, fr.pitch3, 3, dst, dp)) { fclose(f); return false; }
			fr.buf.swap(dst); fr.pitch = dp;
		}
		r.fr.push_back(std::move(fr));
	}
	fclose(f);
	return !r.fr.empty();
}

template <class Sub> static Sub SubOf(const Frame& fr)
{
	Sub s;
	const int16_t* b = (const int16_t*)fr.buf.data(); s.I = b + 2; s.Q = b + 3; s.beamStride = fr.pitch / 2; s.sampleStride = 2;
	s.S = fr.S; s.B = fr.B; s.dzMm = fr.dz; s.x0Mm = fr.x0; s.xStepMm = fr.xs; s.z0Mm = fr.z0; s.angleRad = fr.angle; s.beamX = fr.bx.data();
	return s;
}

static bool ReadNoise(std::vector<double>& z, std::vector<double>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\noise_L15-7H40-A5_10MHz_High.csv", L"r") || !f) return false;
	char ln[512];
	while (fgets(ln, sizeof ln, f)) { if (ln[0] == '#' || ln[0] == 'z') continue; double a, b; if (sscanf_s(ln, "%lf,%lf", &a, &b) == 2) { z.push_back(a); v.push_back(b); } }
	fclose(f);
	return z.size() >= 2;
}

static std::vector<Rec> g_recs;
static std::vector<double> g_nz, g_nv;
static const std::wstring kTv = L"C:\\rx\\aci_chain\\test_vectors_compound_rules\\";
static bool LoadOffsets(const std::string& on, int S, std::vector<double>& ox, std::vector<double>& og)
{
	const bool rd = ReadAllF64(kTv + L"offx_" + std::wstring(on.begin(), on.end()) + L".f64", ox) && ReadAllF64(kTv + L"offg_" + std::wstring(on.begin(), on.end()) + L".f64", og);
	if (!rd) return false;
	if ((int)ox.size() > S) ox.resize(S);
	if ((int)og.size() > S) og.resize(S);
	while ((int)ox.size() < S) ox.push_back(ox.back());
	while ((int)og.size() < S) og.push_back(og.back());
	return true;
}
static bool LoadRecs(int maxFrames)
{
	g_recs.resize(3);
	g_recs[0].name = "leeds"; g_recs[0].path = L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin"; g_recs[0].periodUs = 36000;
	g_recs[1].name = "vivo";  g_recs[1].path = L"C:\\rx\\recordings\\COMP1\\20.01.41_21-12-2026_L15-7H40-A5.bin"; g_recs[1].periodUs = 36000;
	g_recs[2].name = "neck";  g_recs[2].path = L"C:\\rx\\recordings\\HILB1\\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin"; g_recs[2].periodUs = 22200;
	for (Rec& r : g_recs)
	{
		if (!ReadRec(r, maxFrames)) { P("ERROR: cannot read %s\n", r.name.c_str()); return false; }
		if (!LoadOffsets(r.name == "leeds" ? "leeds" : "vivo", r.fr[0].S, r.ox, r.og)) { P("ERROR: row offsets for %s\n", r.name.c_str()); return false; }
		P("record %-5s: %zu subframes %d x %d, point %d, z0 %.1f mm, %.1f ms apart\n", r.name.c_str(), r.fr.size(), r.fr[0].S, r.fr[0].B, r.fr[0].src, r.fr[0].z0, r.periodUs / 1000);
	}
	return true;
}

static void OffsetsFor(const std::vector<double>& ox0, const std::vector<double>& og0, int Snat, int f, std::vector<double>& ox, std::vector<double>& og)
{
	const int S = Snat / f;
	ox.resize(S); og.resize(S);
	for (int k = 0; k < S; k++) { const int i = (std::min)((int)ox0.size() - 1, f * k + (f - 1) / 2); ox[k] = ox0[i]; og[k] = og0[i]; }
}

struct Preset { const char* name; int rule; double gmax; bool mc; int geom; int ax; int axAll; };
static const double kDr = 68;
template <class Params> static Params ParamsOf(const Preset& p)
{
	Params c; c.rule = p.rule; c.gateTarget = ACI_GT_CENTER; c.gateMax = p.gmax; c.motionComp = p.mc; c.geom = p.geom; c.gate = true; c.mcAxialAvg = p.ax;
	return c;
}
#ifdef ACI_HAS_AXIAL_AVG
static AciCompParams NewParams(const Preset& p) { AciCompParams c = ParamsOf<AciCompParams>(p); c.axialAvg = p.axAll; return c; }
#else
static AciCompParams NewParams(const Preset& p) { return ParamsOf<AciCompParams>(p); }
#endif
struct CNew
{
	AciCompound c; int simd;
	CNew(const Preset& p, const std::vector<double>& ox0, const std::vector<double>& og0, int Snat, int threads, int simd_) : simd(simd_)
	{
		AciCompParams q = NewParams(p);
		c.SetThreads(threads); c.Configure(q, 10e6, 0.5f, 0.0f); c.SetNoise(g_nz, g_nv);
		std::vector<double> ox, og; OffsetsFor(ox0, og0, Snat, AciCompound::AxialFactor(q), ox, og); c.SetRowOffsets(ox, og, kDr);
	}
	int Intake(const Frame& f, long long t) { AciSimdForce(simd); std::wstring w; return c.Intake(SubOf<AciCompSub>(f), t, &w); }
	int Output(std::vector<float>& L) { AciSimdForce(simd); std::wstring w; return c.Output(L, nullptr, &w); }
};
struct CRef
{
	ref::AciCompound c;
	CRef(const Preset& p, const std::vector<double>& ox0, const std::vector<double>& og0, int Snat, int threads)
	{
		ref::AciCompParams q = ParamsOf<ref::AciCompParams>(p);
		c.SetThreads(threads); c.Configure(q, 10e6, 0.5f, 0.0f); c.SetNoise(g_nz, g_nv);
		std::vector<double> ox, og; OffsetsFor(ox0, og0, Snat, ref::AciCompound::AxialFactor(q), ox, og); c.SetRowOffsets(ox, og, kDr);
	}
	int Intake(const Frame& f, long long t) { std::wstring w; return c.Intake(SubOf<ref::AciCompSub>(f), t, &w); }
	int Output(std::vector<float>& L) { std::wstring w; return c.Output(L, nullptr, &w); }
};

struct Stat { std::vector<double> v; void Add(double x) { v.push_back(x); }
	double Mean() const { double s = 0; for (double x : v) s += x; return v.empty() ? 0 : s / v.size(); }
	double Pct(double p) const { if (v.empty()) return 0; std::vector<double> s(v); std::sort(s.begin(), s.end()); return s[(std::min)(s.size() - 1, (size_t)floor(p * (s.size() - 1) + 0.5))]; } };

static AciProfile g_cal, g_tgt;
static AciParams ChainParams()
{
	AciParams p; p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.windowMm = 2.5; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr);
	return p;
}

static void WriteF32(const std::wstring& fn, const std::vector<float>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"wb") || !f) return;
	fwrite(v.data(), 4, v.size(), f); fclose(f);
}

static const Preset kAll[] = {
	{ "mean", ACI_RULE_MEAN, 1.0, false, ACI_COMP_CORRECTED, 1, 1 },
	{ "pyramid_db", ACI_RULE_PYRAMID_DB, 1.0, false, ACI_COMP_CORRECTED, 1, 1 },
	{ "smooth_30", ACI_RULE_PYRAMID_DB, 0.3, false, ACI_COMP_CORRECTED, 1, 1 },
	{ "sdk_pyramid", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_CORRECTED, 1, 1 },
	{ "sdk_original", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_NAIVE, 1, 1 },
	{ "steady", ACI_RULE_PYRAMID_DB, 0.0, false, ACI_COMP_CORRECTED, 1, 1 },
	{ "tracking_ax1", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, 1, 1 },
	{ "tracking_ax3", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, 3, 1 } };

static void RunCmp()
{
	P("\n== cmp 1: compound old (752155c) = new SSE2 = new AVX2 (axial_avg 1), 4 threads, every subframe (Intake + Output)\n");
	for (const Rec& r : g_recs)
		for (const Preset& p : kAll)
		{
			CRef a(p, r.ox, r.og, r.fr[0].S, 4); CNew b(p, r.ox, r.og, r.fr[0].S, 4, 0), c(p, r.ox, r.og, r.fr[0].S, 4, 1);
			std::vector<float> La, Lb, Lc;
			long long outs = 0, sameB = 0, sameC = 0, mism = 0; double mxB = 0, mxC = 0;
			for (size_t k = 0; k < r.fr.size(); k++)
			{
				const long long t = (long long)(r.periodUs * k);
				a.Intake(r.fr[k], t); const int ra = a.Output(La);
				b.Intake(r.fr[k], t); const int rb = b.Output(Lb);
				c.Intake(r.fr[k], t); const int rc = c.Output(Lc);
				if (ra != rb || ra != rc) mism++;
				if (ra != 1 || rb != 1 || rc != 1 || La.size() != Lb.size() || La.size() != Lc.size()) continue;
				outs++;
				if (memcmp(La.data(), Lb.data(), La.size() * 4) == 0) sameB++;
				if (memcmp(La.data(), Lc.data(), La.size() * 4) == 0) sameC++;
				for (size_t q = 0; q < La.size(); q++) { mxB = (std::max)(mxB, (double)fabs(La[q] - Lb[q])); mxC = (std::max)(mxC, (double)fabs(La[q] - Lc[q])); }
			}
			P("   %-5s %-13s outputs %3lld, bit for bit SSE2 %3lld AVX2 %3lld, codes differ %lld, max |dL| SSE2 %.6f AVX2 %.6f dB\n", r.name.c_str(), p.name, outs, sameB, sameC, mism, mxB, mxC);
			char w[200];
			if (p.mc)
			{	// Tracking: the AVX2 shift of the subframes is float (task 2.1: |dL| <= 0.02 dB)
				sprintf_s(w, "%s %s: old = new SSE2 bit for bit, AVX2 |dL| <= 0.02 dB", r.name.c_str(), p.name);
				Check(outs > 0 && sameB == outs && mxC <= 0.02 && mism == 0, w);
			}
			else
			{
				sprintf_s(w, "%s %s: old = new SSE2 = new AVX2 bit for bit", r.name.c_str(), p.name);
				Check(outs > 0 && sameB == outs && sameC == outs && mism == 0, w);
			}
		}
	P("\n== cmp 2: Hilbert (neck, point 3, shift 3) SSE2 = AVX2, 4 threads\n");
	{
		const Rec& r = g_recs[2];
		AciHilbert h; h.SetThreads(4);
		long long fr = 0, same = 0;
		for (const Frame& f : r.fr)
		{
			if (f.raw3.empty()) continue;
			std::vector<uint8_t> d0, d1; int p0 = 0, p1 = 0;
			AciSimdForce(0); h.Convert(f.raw3.data(), f.raw3.size(), f.B, f.S, f.pitch3, 3, d0, p0);
			AciSimdForce(1); h.Convert(f.raw3.data(), f.raw3.size(), f.B, f.S, f.pitch3, 3, d1, p1);
			fr++; if (p0 == p1 && d0 == d1) same++;
		}
		P("   frames %lld, bit for bit %lld, saturated samples %lld\n", fr, same, h.Saturated());
		Check(fr > 0 && same == fr, "Hilbert SSE2 = AVX2 bit for bit");
	}
	P("\n== cmp 3: AciChain Render (LCC on, L given = Steady compound output) SSE2 = AVX2, 4 threads; level from I / Q AVX2 vs SSE2\n");
	for (const Rec& r : g_recs)
	{
		CNew b(kAll[5], r.ox, r.og, r.fr[0].S, 4, 1);
		std::vector<float> L;
		AciChain c0, c1; c0.SetProfiles(g_cal, g_tgt); c1.SetProfiles(g_cal, g_tgt); c0.SetThreads(4); c1.SetThreads(4);
		const AciParams pp = ChainParams();
		long long outs = 0, same = 0, sameT = 0, iqSame = 0, iqN = 0, iqPx = 0, iqDiff = 0, same8 = 0; double lmx = 0;
		for (size_t k = 0; k < r.fr.size(); k++)
		{
			b.Intake(r.fr[k], (long long)(r.periodUs * k));
			if (b.Output(L) == 1)
			{
				AciInput in; in.L = b.c.OutS(); in.R = r.fr[0].B; in.dzMm = b.c.OutDzMm(); in.dxMm = fabs(r.fr[0].xs); in.z0Mm = b.c.OutZ0Mm(); in.Lsrc = L.data();
				std::vector<uint8_t> o0, o1, t0, t1; int nz = 0, nx = 0; std::wstring why;
				AciSimdForce(0); c0.Render(in, pp, o0, nz, nx, &t0, &why);
				AciSimdForce(1); c1.Render(in, pp, o1, nz, nx, &t1, &why);
				outs++; if (o0 == o1) same++; if (t0 == t1) sameT++;
				{	// 24.12: threads of the chain 4 -> 8 (the output thread takes the compound threads) - the same bytes
					AciChain c8; c8.SetProfiles(g_cal, g_tgt); c8.SetThreads(8);
					std::vector<uint8_t> o8, t8; c8.Render(in, pp, o8, nz, nx, &t8, &why);
					if (o8 == o1 && t8 == t1) same8++;
				}
			}
			// the subframe alone from I / Q (ACI without the compound): level SSE2 (std::log10) vs AVX2 (series), gray
			const Frame& f = r.fr[k];
			AciInput iq; const int16_t* bb = (const int16_t*)f.buf.data(); iq.I = bb + 2; iq.Q = bb + 3; iq.beamStride = f.pitch / 2; iq.sampleStride = 2;
			iq.L = f.S; iq.R = f.B; iq.dzMm = f.dz; iq.dxMm = fabs(f.xs); iq.z0Mm = f.z0;
			std::vector<float> x0, x1;
			AciSimdForce(0); c0.LevelL(iq, pp, x0);
			AciSimdForce(1); c1.LevelL(iq, pp, x1);
			for (size_t q = 0; q < x0.size(); q++) lmx = (std::max)(lmx, (double)fabs(x0[q] - x1[q]));
			std::vector<uint8_t> g0, g1; int nz = 0, nx = 0; std::wstring why;
			AciSimdForce(0); c0.Render(iq, pp, g0, nz, nx, nullptr, &why);
			AciSimdForce(1); c1.Render(iq, pp, g1, nz, nx, nullptr, &why);
			iqN++; if (g0 == g1) iqSame++;
			for (size_t q = 0; q < g0.size() && q < g1.size(); q++) { iqPx++; if (g0[q] != g1[q]) iqDiff++; }
		}
		P("   %-5s L given: renders %lld, gray bit for bit %lld (transposed %lld) | from I / Q: frames %lld, gray equal %lld, pixels differing %lld of %lld (%.4f %%), level max |dL| %.6f dB\n",
			r.name.c_str(), outs, same, sameT, iqN, iqSame, iqDiff, iqPx, iqPx ? 100.0 * iqDiff / iqPx : 0.0, lmx);
		char w[200]; sprintf_s(w, "%s: AciChain Render SSE2 = AVX2 bit for bit (compound L)", r.name.c_str());
		Check(outs > 0 && same == outs && sameT == outs, w);
		sprintf_s(w, "%s: AciChain Render 8 threads = 4 threads bit for bit (%lld of %lld)", r.name.c_str(), same8, outs);
		Check(outs > 0 && same8 == outs, w);
		sprintf_s(w, "%s: level AVX2 vs SSE2 |dL| <= 0.02 dB (%.6f)", r.name.c_str(), lmx);
		Check(lmx <= 0.02, w);
	}
	AciSimdForce(-1);
}

static void RunProf()
{
	P("\n== prof: times in ms, mean / 95 %% (subframes 0..5 warm-up, then 3 rounds of the record); SIMD level per line\n");
	for (int simd = 0; simd <= 1; simd++)
	{
		AciSimdForce(simd);
		P("\n-- %ls\n", AciSimdName());
		{	// Hilbert
			const Rec& r = g_recs[2];
			for (int thr : { 4, 8 })
			{
				AciHilbert h; h.SetThreads(thr);
				Stat s;
				for (int k = 0; k < 60; k++)
				{
					const Frame& f = r.fr[k % r.fr.size()];
					std::vector<uint8_t> d; int dp = 0;
					const double t0 = NowMs(); h.Convert(f.raw3.data(), f.raw3.size(), f.B, f.S, f.pitch3, 3, d, dp);
					if (k >= 6) s.Add(NowMs() - t0);
				}
				P("   Hilbert neck %d x %d, %d threads: %.2f / %.2f\n", r.fr[0].S, r.fr[0].B, thr, s.Mean(), s.Pct(0.95));
			}
		}
		for (const Rec& r : g_recs)
		{
			if (r.name == "leeds") continue;
			const Preset pr[] = { kAll[5], kAll[6], kAll[7] };
			for (const Preset& p : pr)
				for (int thr : { 4, 8 })
				{
					CNew c(p, r.ox, r.og, r.fr[0].S, thr, simd);
					std::vector<float> L;
					Stat ti, to, tc; double rt[10] = { 0 }, stg[AciCompound::ST_COUNT] = { 0 }; int nrt = 0;
					AciChain ch; ch.SetProfiles(g_cal, g_tgt); ch.SetThreads(4);
					const AciParams pp = ChainParams();
					const size_t nk = 3 * r.fr.size();
					for (size_t k = 0; k < nk; k++)
					{
						const double t0 = NowMs();
						c.Intake(r.fr[k % r.fr.size()], (long long)(r.periodUs * k));
						const double t1 = NowMs();
						const int ro = c.Output(L);
						const double t2 = NowMs();
						if (k < 6 || ro != 1) continue;
						ti.Add(t1 - t0); to.Add(t2 - t1);
						const double* q = c.c.RuleParts(); for (int i = 0; i < 10; i++) rt[i] += q[i]; nrt++;
						for (int i = 0; i < AciCompound::ST_COUNT; i++) stg[i] += (std::max)(0.0, c.c.StageMs(i));
						AciInput in; in.L = c.c.OutS(); in.R = r.fr[0].B; in.dzMm = c.c.OutDzMm(); in.dxMm = fabs(r.fr[0].xs); in.z0Mm = c.c.OutZ0Mm(); in.Lsrc = L.data();
						std::vector<uint8_t> o, oT; int nz = 0, nx = 0; std::wstring why;
						const double t3 = NowMs(); ch.Render(in, pp, o, nz, nx, &oT, &why); tc.Add(NowMs() - t3);
					}
					for (double& x : rt) x /= (std::max)(1, nrt);
					for (double& x : stg) x /= (std::max)(1, nrt);
					P("   %-5s %-12s %d thr: Intake %.2f / %.2f, Output %.2f / %.2f | Render (LCC, 4 thr) %.2f / %.2f (LCC %.2f) | parts %.2f %.2f %.2f %.2f %.2f %.2f | fuse %.2f %.2f %.2f %.2f"
						" | intake P %.2f grid %.2f search %.2f\n",
						r.name.c_str(), p.name, thr, ti.Mean(), ti.Pct(0.95), to.Mean(), to.Pct(0.95), tc.Mean(), tc.Pct(0.95), ch.LastLccMs(),
						rt[0], rt[1], rt[2], rt[3], rt[4], rt[5], rt[6], rt[7], rt[8], rt[9], stg[AciCompound::ST_P], stg[AciCompound::ST_MC_GRID], stg[AciCompound::ST_MC_SEARCH]);
				}
		}
	}
	AciSimdForce(-1);
}

static void RunAx(const std::wstring& out)
{
	const std::wstring dd = out + L"\\ax";
	CreateDirectoryW(dd.c_str(), nullptr);
	P("\n== ax: axial_avg 1 / 2 / 3, Steady and Tracking (mc_axial_avg 3), outputs -> %ls\n", dd.c_str());
	FILE* meta = nullptr; _wfopen_s(&meta, (dd + L"\\meta.txt").c_str(), L"w");
	for (const Rec& r : g_recs)
		for (int pi = 0; pi < 2; pi++)
			for (int f = 1; f <= 3; f++)
			{
				Preset p = pi == 0 ? kAll[5] : kAll[7];
				p.axAll = f;
				CNew c(p, r.ox, r.og, r.fr[0].S, 8, -1);
				std::vector<float> L; int outs = 0;
				AciChain ch; ch.SetProfiles(g_cal, g_tgt); ch.SetThreads(4);
				AciParams pp = ChainParams(); pp.axialAvg = f;
				for (size_t k = 0; k < r.fr.size(); k++)
				{
					c.Intake(r.fr[k], (long long)(r.periodUs * k));
					if (c.Output(L) != 1) continue;
					wchar_t fn[300]; swprintf_s(fn, L"%s\\%S_%S_ax%d_%03zu.f32", dd.c_str(), r.name.c_str(), pi == 0 ? "steady" : "tracking", f, k);
					WriteF32(fn, L);
					// gray on the reference raster (screen grid of the ACI output): the chain with LCC from the compound L
					AciInput in; in.L = c.c.OutS(); in.R = r.fr[0].B; in.dzMm = c.c.OutDzMm(); in.dxMm = fabs(r.fr[0].xs); in.z0Mm = c.c.OutZ0Mm(); in.Lsrc = L.data();
					std::vector<uint8_t> o, oT; int nz = 0, nx = 0; std::wstring why;
					ch.Render(in, pp, o, nz, nx, &oT, &why);
					swprintf_s(fn, L"%s\\%S_%S_ax%d_%03zu_g.u8", dd.c_str(), r.name.c_str(), pi == 0 ? "steady" : "tracking", f, k);
					{ FILE* g = nullptr; if (!_wfopen_s(&g, fn, L"wb") && g) { fwrite(o.data(), 1, o.size(), g); fclose(g); } }
					if (meta) fprintf(meta, "%s %s %d %zu %d %d %.6f %.6f %.6f %d %d %d %.6f %.6f\n", r.name.c_str(), pi == 0 ? "steady" : "tracking", f, k, c.c.OutS(), r.fr[0].B, c.c.OutDzMm(), c.c.OutZ0Mm(), fabs(r.fr[0].xs), (int)c.c.McActive(), nz, nx, ch.OutDzMm(), ch.OutDxMm());
					outs++;
				}
				P("   %-5s %-8s axial_avg %d: outputs %d, rows %d\n", r.name.c_str(), pi == 0 ? "steady" : "tracking", f, outs, c.c.OutS());
			}
	// ACI without compound: the 0 deg subframes alone, AciChain from I/Q with p.axialAvg (the live non-compound path)
	for (const Rec& r : g_recs)
		for (int f = 1; f <= 3; f++)
		{
			AciChain ch; ch.SetProfiles(g_cal, g_tgt); ch.SetThreads(4);
			AciParams pp = ChainParams(); pp.axialAvg = f;
			int outs = 0;
			for (size_t k = 0; k < r.fr.size(); k++)
			{
				const Frame& fr = r.fr[k];
				if (fabs(fr.angle) > 1e-3) continue;
				AciInput in; const int16_t* b = (const int16_t*)fr.buf.data();
				in.I = b + 2; in.Q = b + 3; in.beamStride = fr.pitch / 2; in.sampleStride = 2;
				in.L = fr.S; in.R = fr.B; in.dzMm = fr.dz; in.dxMm = fabs(fr.xs); in.z0Mm = fr.z0;
				std::vector<uint8_t> o, oT; int nz = 0, nx = 0; std::wstring why;
				if (!ch.Render(in, pp, o, nz, nx, &oT, &why)) { P("   chain render failed: %ls\n", why.c_str()); g_fail++; continue; }
				wchar_t fn[300]; swprintf_s(fn, L"%s\\%S_chain_ax%d_%03zu_g.u8", dd.c_str(), r.name.c_str(), f, k);
				{ FILE* g = nullptr; if (!_wfopen_s(&g, fn, L"wb") && g) { fwrite(o.data(), 1, o.size(), g); fclose(g); } }
				if (meta) fprintf(meta, "%s chain %d %zu %d %d %.6f %.6f %.6f %d %d %d %.6f %.6f\n", r.name.c_str(), f, k, fr.S / f, fr.B, fr.dz * f, fr.z0 + fr.dz * (f - 1) / 2.0, fabs(fr.xs), 0, nz, nx, ch.OutDzMm(), ch.OutDxMm());
				outs++;
			}
			P("   %-5s chain    axial_avg %d: frames %d\n", r.name.c_str(), f, outs);
		}
	if (meta) fclose(meta);
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 3) { printf("usage: speed2.exe cmp|prof|ax <out dir>\n"); return 2; }
	const std::wstring mode = argv[1], out = argv[2];
	CreateDirectoryW(out.c_str(), nullptr);
	_wfopen_s(&g_rep, (out + L"\\speed2_" + mode + L".txt").c_str(), L"w");
	SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
	P("speed2 %ls (TASK_artus_studio_speed2.md): old = 752155c (tools\\speed2\\ref), new = rfdc_src\\sample; CPU threads %u, CPU AVX2 %s\n", mode.c_str(),
		std::thread::hardware_concurrency(), AciSimdCpuAvx2() ? "yes" : "NO");
	if (!ReadNoise(g_nz, g_nv)) { P("ERROR: noise profile\n"); return 2; }
	std::wstring err;
	if (!g_cal.Load(L"C:\\rx\\calib\\active\\calib_L15-7H40-A5_10MHz_P0_F18.csv", &err) || !g_tgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err)) { P("ERROR: profiles\n"); return 2; }
	if (!LoadRecs(mode == L"ax" ? 20 : 60)) return 2;
	if (mode == L"cmp") RunCmp();
	else if (mode == L"prof") RunProf();
	else if (mode == L"ax") RunAx(out);
	P("\nRESULT: %s (failures %d)\n", g_fail ? "FAILED" : "ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
