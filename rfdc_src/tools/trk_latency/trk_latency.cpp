// trk_latency.cpp - TASK_artus_studio_tracking_latency.md (24.12.2026): checks of the compound without the device, old = 48bb952
// (tools\trk_latency\ref, namespace ref) and new = rfdc_src\sample on the same subframes in one program (template: tools\speed\speed_test.cpp).
//   trk_latency.exe cmp  <out dir>  - presets with the same parameters bit for bit new vs 48bb952 (Mean, Pyramid dB, Smooth 30 %, SDK pyramid,
//                                     SDK original); Steady (gate_max 0, the detector not computed) vs 48bb952 Pyramid dB gate_max 0; time
//                                     before / after; Tracking mc_axial_avg 1 vs 48bb952 (compensated outputs bit for bit, the changed
//                                     transition after a loss)
//   trk_latency.exe prof <out dir>  - Tracking mc_axial_avg 1 / 3, threads 1 / 4 / 6 / 8: Intake, Output, stages (mean / 95 % / max)
//   trk_latency.exe dump <out dir>  - Tracking mc_axial_avg 1 and 3 outputs of every record (dumps\lat_<rec>_ax<f>_<k>.f32 + _meta.txt)
//                                     for aci_chain\trk_latency_checks.py (lag, detail, rms on the screen grid, Leeds wire widths)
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
#include <type_traits>
#include "AciCompound.h"
#include "AciHilbert.h"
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

// ------------------------------------------------------------------------------------------------ records (as speed_test)
struct Frame
{
	int S = 0, B = 0, src = 4;
	std::vector<int16_t> iq;
	std::vector<uint8_t> conv; int dp = 0;
	std::vector<double> bx;
	double angle = 0, x0 = 0, xs = 0, z0 = 0;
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
		if (src == 4) fr.iq.swap(x);
		else
		{
			const int pitch3 = 2 * (L + 2);
			std::vector<uint8_t> raw3((size_t)pitch3 * R, 0);
			for (int c = 0; c < R; c++)
			{
				int16_t* d = (int16_t*)(raw3.data() + (size_t)c * pitch3);
				memcpy(d, &ts[c], 4); memcpy(d + 2, x.data() + (size_t)c * L, 2 * (size_t)L);
			}
			std::vector<uint8_t> dst; int dp = 0;
			if (!hil.Convert(raw3.data(), raw3.size(), R, L, pitch3, 3, dst, dp)) { fclose(f); return false; }
			fr.conv.swap(dst); fr.dp = dp;
		}
		r.fr.push_back(std::move(fr));
	}
	fclose(f);
	return !r.fr.empty();
}

static const double kDz = 0.01925;
template <class Sub> static Sub SubOf(const Frame& fr)
{
	Sub s;
	if (fr.src == 4) { const size_t npl = (size_t)fr.S * fr.B; s.I = fr.iq.data(); s.Q = fr.iq.data() + npl; s.beamStride = fr.S; s.sampleStride = 1; }
	else { const int16_t* b = (const int16_t*)fr.conv.data(); s.I = b + 2; s.Q = b + 3; s.beamStride = fr.dp / 2; s.sampleStride = 2; }
	s.S = fr.S; s.B = fr.B; s.dzMm = kDz; s.x0Mm = fr.x0; s.xStepMm = fr.xs; s.z0Mm = fr.z0; s.angleRad = fr.angle; s.beamX = fr.bx.data();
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
static bool LoadRecs(int maxFrames)
{
	const std::wstring tv = L"C:\\rx\\aci_chain\\test_vectors_compound_rules\\";
	g_recs.resize(3);
	g_recs[0].name = "leeds"; g_recs[0].path = L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin"; g_recs[0].periodUs = 36000;
	g_recs[1].name = "vivo";  g_recs[1].path = L"C:\\rx\\recordings\\COMP1\\20.01.41_21-12-2026_L15-7H40-A5.bin"; g_recs[1].periodUs = 36000;
	g_recs[2].name = "neck";  g_recs[2].path = L"C:\\rx\\recordings\\HILB1\\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin"; g_recs[2].periodUs = 22200;
	for (Rec& r : g_recs)
	{
		if (!ReadRec(r, maxFrames)) { P("ERROR: cannot read %s\n", r.name.c_str()); return false; }
		const std::string on = r.name == "leeds" ? "leeds" : "vivo";
		const bool rd = ReadAllF64(tv + L"offx_" + std::wstring(on.begin(), on.end()) + L".f64", r.ox) && ReadAllF64(tv + L"offg_" + std::wstring(on.begin(), on.end()) + L".f64", r.og);
		if (rd && (int)r.ox.size() > r.fr[0].S && (int)r.og.size() > r.fr[0].S) { r.ox.resize(r.fr[0].S); r.og.resize(r.fr[0].S); }
		if (!rd || (int)r.ox.size() != r.fr[0].S) { P("ERROR: row offsets for %s\n", r.name.c_str()); return false; }
		P("record %-5s: %zu subframes %d x %d, point %d, z0 %.1f mm, %.1f ms apart\n", r.name.c_str(), r.fr.size(), r.fr[0].S, r.fr[0].B, r.fr[0].src, r.fr[0].z0, r.periodUs / 1000);
	}
	if (!ReadNoise(g_nz, g_nv)) { P("ERROR: noise profile\n"); return false; }
	return true;
}

// row offsets on the rows of the compound: factor f -> native row f k + (f - 1) / 2 (the program computes them at the same depth)
static void OffsetsFor(const Rec& r, int f, std::vector<double>& ox, std::vector<double>& og)
{
	const int S = r.fr[0].S / f;
	ox.resize(S); og.resize(S);
	for (int k = 0; k < S; k++) { const int i = (std::min)((int)r.ox.size() - 1, f * k + (f - 1) / 2); ox[k] = r.ox[i]; og[k] = r.og[i]; }
}

// ------------------------------------------------------------------------------------------------ presets
struct Preset { const char* name; int rule; double gmax; bool mc; int geom; int ax; };
static const double kDr = 68;
template <class Params> static Params ParamsOf(const Preset& p)
{
	Params c; c.rule = p.rule; c.gateTarget = ACI_GT_CENTER; c.gateMax = p.gmax; c.motionComp = p.mc; c.geom = p.geom; c.gate = true;
	return c;
}
struct Comp
{
	virtual ~Comp() {}
	virtual int Intake(const Frame& f, long long t) = 0;
	virtual int Output(std::vector<float>& L) = 0;
	virtual bool McActive() = 0; virtual int Step() = 0;
	virtual double Stage(int k) { (void)k; return -1; }
	virtual const double* Parts() = 0;
};
struct CompNew : Comp
{
	AciCompound c;
	CompNew(const Preset& p, const Rec& r, int threads)
	{
		AciCompParams q = ParamsOf<AciCompParams>(p); q.mcAxialAvg = p.ax;
		c.SetThreads(threads); c.Configure(q, 10e6, 0.5f, 0.0f); c.SetNoise(g_nz, g_nv);
		std::vector<double> ox, og; OffsetsFor(r, AciCompound::AxialFactor(q), ox, og); c.SetRowOffsets(ox, og, kDr);
	}
	int Intake(const Frame& f, long long t) override { std::wstring w; return c.Intake(SubOf<AciCompSub>(f), t, &w); }
	int Output(std::vector<float>& L) override { std::wstring w; return c.Output(L, nullptr, &w); }
	bool McActive() override { return c.McActive(); }
	int Step() override { return c.McStep(); }
	double Stage(int k) override { return c.StageMs(k); }
	const double* Parts() override { return c.RuleParts(); }
};
// 24.12 (4.6): as in the program - Intake on one instance, its state to a stage instance, from there to the Output instance
struct CompSplit : Comp
{
	AciCompound ci, cs, co;
	CompSplit(const Preset& p, const Rec& r, int threads)
	{
		AciCompParams q = ParamsOf<AciCompParams>(p); q.mcAxialAvg = p.ax;
		ci.SetThreads(threads); ci.Configure(q, 10e6, 0.5f, 0.0f); ci.SetNoise(g_nz, g_nv);
		std::vector<double> ox, og; OffsetsFor(r, AciCompound::AxialFactor(q), ox, og); ci.SetRowOffsets(ox, og, kDr);
		co.SetThreads(threads);
	}
	int Intake(const Frame& f, long long t) override { std::wstring w; return ci.Intake(SubOf<AciCompSub>(f), t, &w); }
	int Output(std::vector<float>& L) override
	{
		std::wstring w;
		const int pre = ci.OutputReady(&w);
		if (pre != 1) return pre;
		cs.CopyStateFrom(ci); co.CopyStateFrom(cs);
		return co.Output(L, nullptr, &w);
	}
	bool McActive() override { return co.McActive(); }
	int Step() override { return co.McStep(); }
	const double* Parts() override { return co.RuleParts(); }
};
struct CompRef : Comp
{
	ref::AciCompound c;
	CompRef(const Preset& p, const Rec& r, int threads)
	{
		c.SetThreads(threads); c.Configure(ParamsOf<ref::AciCompParams>(p), 10e6, 0.5f, 0.0f); c.SetNoise(g_nz, g_nv); c.SetRowOffsets(r.ox, r.og, kDr);
	}
	int Intake(const Frame& f, long long t) override { std::wstring w; return c.Intake(SubOf<ref::AciCompSub>(f), t, &w); }
	int Output(std::vector<float>& L) override { std::wstring w; return c.Output(L, nullptr, &w); }
	bool McActive() override { return c.McActive(); }
	int Step() override { return c.McStep(); }
	const double* Parts() override { return c.RuleParts(); }
};

struct Stat { std::vector<double> v; void Add(double x) { v.push_back(x); }
	double Mean() const { double s = 0; for (double x : v) s += x; return v.empty() ? 0 : s / v.size(); }
	double Pct(double p) const { if (v.empty()) return 0; std::vector<double> s(v); std::sort(s.begin(), s.end()); return s[(std::min)(s.size() - 1, (size_t)floor(p * (s.size() - 1) + 0.5))]; }
	double Max() const { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()); } };

static void WriteF32(const std::wstring& fn, const std::vector<float>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"wb") || !f) return;
	fwrite(v.data(), 4, v.size(), f); fclose(f);
}

// ------------------------------------------------------------------------------------------------ cmp
static void RunCmp()
{
	P("\n== cmp: new vs 48bb952 with the same parameters, 4 threads, every subframe (Intake + Output), z0 from the header for both\n");
	const Preset same[] = {
		{ "mean", ACI_RULE_MEAN, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "pyramid_db", ACI_RULE_PYRAMID_DB, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "smooth_30", ACI_RULE_PYRAMID_DB, 0.3, false, ACI_COMP_CORRECTED, 1 },
		{ "sdk_pyramid", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "sdk_original", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_NAIVE, 1 },
		{ "steady", ACI_RULE_PYRAMID_DB, 0.0, false, ACI_COMP_CORRECTED, 1 },      // new: no detector; old: detector, m = min(m, 0)
		{ "tracking", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, 1 } };
	for (const Rec& r : g_recs)
		for (const Preset& p : same)
		{
			std::unique_ptr<Comp> a(new CompRef(p, r, 4)), b(new CompNew(p, r, 4));
			std::vector<float> La, Lb;
			long long outs = 0, same_ = 0, mism = 0, mcBoth = 0, mcSame = 0, trans = 0; double mx = 0;
			Stat ta, tb;
			const size_t nk = p.mc ? 2 * r.fr.size() : r.fr.size();     // Tracking: twice (loop splice: loss, transition, recovery)
			for (size_t k = 0; k < nk; k++)
			{
				const long long t = (long long)(r.periodUs * k);
				double t0 = NowMs(); a->Intake(r.fr[k % r.fr.size()], t); const int ra = a->Output(La); double t1 = NowMs();
				b->Intake(r.fr[k % r.fr.size()], t); const int rb = b->Output(Lb); double t2 = NowMs();
				if (k >= 6) { ta.Add(t1 - t0); tb.Add(t2 - t1); }
				if (ra != rb) mism++;
				if (ra != 1 || rb != 1 || La.size() != Lb.size()) continue;
				outs++;
				const bool eq = memcmp(La.data(), Lb.data(), La.size() * 4) == 0;
				if (eq) same_++;
				for (size_t q = 0; q < La.size(); q++) mx = (std::max)(mx, (double)fabs(La[q] - Lb[q]));
				if (p.mc) { if (a->McActive() && b->McActive()) { mcBoth++; mcSame += eq; } if (b->Step() > 0 && b->Step() < 3) trans++; }
			}
			P("   %-5s %-12s outputs %3lld, bit for bit %3lld, result codes differ %lld, max |dL| %.5f dB; time per subframe 48bb952 %.2f / %.2f ms, new %.2f / %.2f ms (mean / 95 %%)\n",
				r.name.c_str(), p.name, outs, same_, mism, mx, ta.Mean(), ta.Pct(0.95), tb.Mean(), tb.Pct(0.95));
			char w[200];
			if (!p.mc) { sprintf_s(w, "%s %s: new = 48bb952 bit for bit", r.name.c_str(), p.name); Check(outs > 0 && same_ == outs && mism == 0, w); }
			else
			{
				P("         compensated in both %lld, of them bit for bit %lld; transition / ordinary-rule outputs (changed 24.12) %lld\n", mcBoth, mcSame, trans);
				sprintf_s(w, "%s tracking mc_axial_avg 1: compensated outputs bit for bit", r.name.c_str()); Check(mcBoth > 0 && mcSame == mcBoth, w);
			}
		}
	// 24.12 (4.6): Intake / Output on different instances (CopyStateFrom, as the program) = one instance, bit for bit, all presets
	P("\n== split: Intake -> stage -> Output instances (CopyStateFrom) vs one instance (new code), every subframe\n");
	const Preset sp[] = {
		{ "mean", ACI_RULE_MEAN, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "pyramid_db", ACI_RULE_PYRAMID_DB, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "sdk_pyramid", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "sdk_original", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_NAIVE, 1 },
		{ "steady", ACI_RULE_PYRAMID_DB, 0.0, false, ACI_COMP_CORRECTED, 1 },
		{ "tracking_ax1", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, 1 },
		{ "tracking_ax3", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, 3 } };
	for (const Rec& r : g_recs)
		for (const Preset& p : sp)
		{
			std::unique_ptr<Comp> a(new CompNew(p, r, 4)), b(new CompSplit(p, r, 4));
			std::vector<float> La, Lb;
			long long outs = 0, same_ = 0, mism = 0;
			const size_t nk = p.mc ? 2 * r.fr.size() : r.fr.size();
			for (size_t k = 0; k < nk; k++)
			{
				const long long t = (long long)(r.periodUs * k);
				a->Intake(r.fr[k % r.fr.size()], t); const int ra = a->Output(La);
				b->Intake(r.fr[k % r.fr.size()], t); const int rb = b->Output(Lb);
				if (ra != rb) mism++;
				if (ra != 1 || rb != 1 || La.size() != Lb.size()) continue;
				outs++;
				if (memcmp(La.data(), Lb.data(), La.size() * 4) == 0) same_++;
			}
			P("   %-5s %-12s outputs %3lld, bit for bit %3lld, result codes differ %lld\n", r.name.c_str(), p.name, outs, same_, mism);
			char w[200]; sprintf_s(w, "%s %s: split = one instance bit for bit", r.name.c_str(), p.name);
			Check(outs > 0 && same_ == outs && mism == 0, w);
		}
}

// ------------------------------------------------------------------------------------------------ prof
static void RunProf(int nSub)
{
	P("\n== prof: Tracking, time per subframe (Intake + Output of every subframe), ms: mean / 95 %% / max; subframes 0..5 warm-up, then %d\n", nSub);
	for (const Rec& r : g_recs)
	{
		if (r.name == "leeds") continue;
		const int nf = (int)r.fr.size(), c0 = 3, cn = ((nf - c0) / 3) * 3;
		for (int ax : { 1, 2, 3 })
			for (int th : { 1, 4, 6, 8 })
			{
				if (ax == 2 && th != 8) continue;     // 24.12: mc_axial_avg 2 - only for the choice of the factor (8 threads)
				const Preset p = { "tracking", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, ax };
				CompNew c(p, r, th);
				std::vector<float> L;
				for (int k = 0; k < 6; k++) { c.Intake(r.fr[k], (long long)(r.periodUs * k)); c.Output(L); }
				Stat in, outp, st[AciCompound::ST_COUNT], mcRef, mcRow, mcRest, part[10];
				int nmc = 0;
				for (int k = 0; k < nSub; k++)
				{
					const Frame& f = r.fr[c0 + (k % cn)];
					const double t0 = NowMs();
					c.Intake(f, (long long)(r.periodUs * (k + 6)));
					const double t1 = NowMs();
					for (int s = 0; s < AciCompound::ST_COUNT; s++) { const double v = c.Stage(s); if (v >= 0) st[s].Add(v); }
					const int res = c.Output(L);
					const double t2 = NowMs();
					in.Add(t1 - t0); outp.Add(t2 - t1);
					if (res == 1 && c.McActive()) { nmc++; const double* q = c.Parts(); mcRef.Add(q[0]); mcRow.Add(q[1]); mcRest.Add(c.c.RuleMs() - q[0] - q[1]); for (int u = 2; u < 10; u++) part[u].Add(q[u]); }
				}
				P("   %-5s ax %d, %d thread(s): Intake %.2f / %.2f / %.2f, Output %.2f / %.2f / %.2f (compensated %d of %d)\n", r.name.c_str(), ax, th,
					in.Mean(), in.Pct(0.95), in.Max(), outp.Mean(), outp.Pct(0.95), outp.Max(), nmc, nSub);
				if (th == 8 || th == 4)
				{
					for (int s = 0; s < AciCompound::ST_COUNT; s++) if (!st[s].v.empty()) P("      [%-36s] %6.2f / %6.2f / %6.2f\n", AciCompound::StageName(s), st[s].Mean(), st[s].Pct(0.95), st[s].Max());
					P("      [MC: refinement + misregistration    ] %6.2f / %6.2f / %6.2f\n", mcRef.Mean(), mcRef.Pct(0.95), mcRef.Max());
					P("      [MC: row pass (shift, lo sums)       ] %6.2f / %6.2f / %6.2f\n", mcRow.Mean(), mcRow.Pct(0.95), mcRow.Max());
					P("      [MC: lo images + pyramid + output    ] %6.2f / %6.2f / %6.2f\n", mcRest.Mean(), mcRest.Pct(0.95), mcRest.Max());
					P("        means: maps %.2f, refinement scores %.2f, misregistration %.2f | lo images + weight pyramids %.2f, fuse fill %.2f, fuse build %.2f, "
						"fuse reconstruction %.2f, clamp + output %.2f\n", part[2].Mean(), part[3].Mean(), part[4].Mean(), part[5].Mean(), part[6].Mean(), part[7].Mean(), part[8].Mean(), part[9].Mean());
				}
			}
	}
}

// ------------------------------------------------------------------------------------------------ dump
static void RunDump(const std::wstring& out)
{
	CreateDirectoryW((out + L"\\dumps").c_str(), nullptr);
	P("\n== dump: Tracking outputs, mc_axial_avg 1, 2 and 3, every record once from subframe 0 (4 threads)\n");
	for (const Rec& r : g_recs)
		for (int ax : { 1, 2, 3 })
		{
			const Preset p = { "tracking", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, ax };
			CompNew c(p, r, 4);
			std::string meta;
			int outs = 0, mc = 0;
			for (size_t k = 0; k < r.fr.size(); k++)
			{
				std::vector<float> L;
				c.Intake(r.fr[k], (long long)(r.periodUs * k));
				if (c.Output(L) != 1) continue;
				wchar_t fn[260]; swprintf_s(fn, L"%s\\dumps\\lat_%S_ax%d_%02zu.f32", out.c_str(), r.name.c_str(), ax, k); WriteF32(fn, L);
				char b[160]; sprintf_s(b, "%zu %d %d %.6f %.6f %d\n", k, c.c.OutS(), r.fr[0].B, c.c.OutDzMm(), c.c.OutZ0Mm(), (int)c.McActive()); meta += b;
				outs++; mc += c.McActive();
			}
			wchar_t fn[260]; swprintf_s(fn, L"%s\\dumps\\lat_%S_ax%d_meta.txt", out.c_str(), r.name.c_str(), ax);
			FILE* f = nullptr; if (!_wfopen_s(&f, fn, L"w") && f) { fputs(meta.c_str(), f); fclose(f); }
			P("   %-5s ax %d: outputs %d (compensated %d), rows %d\n", r.name.c_str(), ax, outs, mc, c.c.OutS());
		}
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 3) { printf("usage: trk_latency.exe cmp|prof|dump <out dir> [n]\n"); return 2; }
	const std::wstring mode = argv[1], out = argv[2];
	CreateDirectoryW(out.c_str(), nullptr);
	_wfopen_s(&g_rep, (out + L"\\trk_latency_" + mode + L".txt").c_str(), L"w");
	SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
	P("trk_latency %ls (TASK_artus_studio_tracking_latency.md): old = 48bb952 (tools\\trk_latency\\ref), new = rfdc_src\\sample; CPU threads %u\n", mode.c_str(), std::thread::hardware_concurrency());
	if (!LoadRecs(mode == L"prof" ? 40 : 60)) return 2;
	if (mode == L"cmp") RunCmp();
	else if (mode == L"prof") RunProf(argc > 3 ? _wtoi(argv[3]) : 90);
	else if (mode == L"dump") RunDump(out);
	P("\nRESULT: %s (failures %d)\n", g_fail ? "FAILED" : "ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
