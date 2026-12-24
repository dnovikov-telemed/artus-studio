// trk_contact.cpp - TASK_artus_studio_tracking_contact.md (24.12.2026): checks of the compound without the device, old = 1cdc1f2
// (tools\trk_contact\ref, namespace ref) and new = rfdc_src\sample on the same subframes in one program (template: tools\trk_latency).
//   mode cmp   - presets other than Tracking new vs 1cdc1f2 bit for bit (Mean, Pyramid dB, Smooth 30 %, SDK pyramid, SDK original, Steady);
//                Intake / Output / CopyStateFrom split = one instance (all presets, Tracking ax 1 / 3);
//                Intake time of Tracking (ax 3, 8 threads) new vs 1cdc1f2, the two interleaved subframe by subframe
//   mode scen  - scenarios written by aci_chain\trk_contact_checks.py (results\tracking_contact\scen\<name>.trks, list in scen.txt:
//                "<name> <mc_axial_avg>"): Tracking outputs and the state of every subframe -> results\tracking_contact\dumps\<name>_ax<f>_<k>.f32 +
//                <name>_ax<f>_meta.txt (one line per subframe)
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
	std::vector<int16_t> iq;          // I [B][S] then Q [B][S]
	std::vector<uint8_t> conv; int dp = 0;
	std::vector<double> bx;
	double angle = 0, x0 = 0, xs = 0, z0 = 0, dz = 0.01925, t = 0;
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

// .trks of trk_synth.py: b'TRKS', int32 n; per subframe int32 S, B; float64 dz, z0, angle, t (s); float64 bx[B]; int16 I[B][S], Q[B][S]
static bool ReadTrks(const std::wstring& fn, std::vector<Frame>& out)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"rb") || !f) return false;
	char tag[4]; int n = 0;
	if (fread(tag, 1, 4, f) != 4 || memcmp(tag, "TRKS", 4) || fread(&n, 4, 1, f) != 1) { fclose(f); return false; }
	for (int k = 0; k < n; k++)
	{
		Frame fr; int sb[2]; double h[4];
		if (fread(sb, 4, 2, f) != 2 || fread(h, 8, 4, f) != 4) { fclose(f); return false; }
		fr.S = sb[0]; fr.B = sb[1]; fr.dz = h[0]; fr.z0 = h[1]; fr.angle = h[2]; fr.t = h[3]; fr.src = 4;
		fr.bx.resize(fr.B); if (fread(fr.bx.data(), 8, fr.B, f) != (size_t)fr.B) { fclose(f); return false; }
		fr.x0 = fr.bx[0]; fr.xs = (fr.bx[fr.B - 1] - fr.bx[0]) / (fr.B - 1);
		fr.iq.resize((size_t)2 * fr.S * fr.B);
		if (fread(fr.iq.data(), 2, fr.iq.size(), f) != fr.iq.size()) { fclose(f); return false; }
		out.push_back(std::move(fr));
	}
	fclose(f);
	return true;
}

template <class Sub> static Sub SubOf(const Frame& fr)
{
	Sub s;
	if (fr.src == 4) { const size_t npl = (size_t)fr.S * fr.B; s.I = fr.iq.data(); s.Q = fr.iq.data() + npl; s.beamStride = fr.S; s.sampleStride = 1; }
	else { const int16_t* b = (const int16_t*)fr.conv.data(); s.I = b + 2; s.Q = b + 3; s.beamStride = fr.dp / 2; s.sampleStride = 2; }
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

// row offsets on the rows of the compound: factor f -> native row f k + (f - 1) / 2
static void OffsetsFor(const std::vector<double>& ox0, const std::vector<double>& og0, int Snat, int f, std::vector<double>& ox, std::vector<double>& og)
{
	const int S = Snat / f;
	ox.resize(S); og.resize(S);
	for (int k = 0; k < S; k++) { const int i = (std::min)((int)ox0.size() - 1, f * k + (f - 1) / 2); ox[k] = ox0[i]; og[k] = og0[i]; }
}

struct Preset { const char* name; int rule; double gmax; bool mc; int geom; int ax; };
static const double kDr = 68;
template <class Params> static Params ParamsOf(const Preset& p)
{
	Params c; c.rule = p.rule; c.gateTarget = ACI_GT_CENTER; c.gateMax = p.gmax; c.motionComp = p.mc; c.geom = p.geom; c.gate = true; c.mcAxialAvg = p.ax;
	return c;
}
template <class C, class Params, class Sub> struct CompT
{
	C c;
	CompT(const Preset& p, const std::vector<double>& ox0, const std::vector<double>& og0, int Snat, int threads)
	{
		Params q = ParamsOf<Params>(p);
		c.SetThreads(threads); c.Configure(q, 10e6, 0.5f, 0.0f); c.SetNoise(g_nz, g_nv);
		std::vector<double> ox, og; OffsetsFor(ox0, og0, Snat, C::AxialFactor(q), ox, og); c.SetRowOffsets(ox, og, kDr);
	}
	int Intake(const Frame& f, long long t) { std::wstring w; return c.Intake(SubOf<Sub>(f), t, &w); }
	int Output(std::vector<float>& L) { std::wstring w; return c.Output(L, nullptr, &w); }
};
typedef CompT<AciCompound, AciCompParams, AciCompSub> CNew;
typedef CompT<ref::AciCompound, ref::AciCompParams, ref::AciCompSub> CRef;

struct Stat { std::vector<double> v; void Add(double x) { v.push_back(x); }
	double Mean() const { double s = 0; for (double x : v) s += x; return v.empty() ? 0 : s / v.size(); }
	double Pct(double p) const { if (v.empty()) return 0; std::vector<double> s(v); std::sort(s.begin(), s.end()); return s[(std::min)(s.size() - 1, (size_t)floor(p * (s.size() - 1) + 0.5))]; } };

static void WriteF32(const std::wstring& fn, const std::vector<float>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"wb") || !f) return;
	fwrite(v.data(), 4, v.size(), f); fclose(f);
}

static void RunCmp()
{
	P("\n== cmp: presets other than Tracking, new vs 1cdc1f2 with the same parameters, 4 threads, every subframe (Intake + Output)\n");
	const Preset same[] = {
		{ "mean", ACI_RULE_MEAN, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "pyramid_db", ACI_RULE_PYRAMID_DB, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "smooth_30", ACI_RULE_PYRAMID_DB, 0.3, false, ACI_COMP_CORRECTED, 1 },
		{ "sdk_pyramid", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "sdk_original", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_NAIVE, 1 },
		{ "steady", ACI_RULE_PYRAMID_DB, 0.0, false, ACI_COMP_CORRECTED, 1 } };
	for (const Rec& r : g_recs)
		for (const Preset& p : same)
		{
			CRef a(p, r.ox, r.og, r.fr[0].S, 4); CNew b(p, r.ox, r.og, r.fr[0].S, 4);
			std::vector<float> La, Lb;
			long long outs = 0, same_ = 0, mism = 0; double mx = 0;
			for (size_t k = 0; k < r.fr.size(); k++)
			{
				const long long t = (long long)(r.periodUs * k);
				a.Intake(r.fr[k], t); const int ra = a.Output(La);
				b.Intake(r.fr[k], t); const int rb = b.Output(Lb);
				if (ra != rb) mism++;
				if (ra != 1 || rb != 1 || La.size() != Lb.size()) continue;
				outs++;
				if (memcmp(La.data(), Lb.data(), La.size() * 4) == 0) same_++;
				for (size_t q = 0; q < La.size(); q++) mx = (std::max)(mx, (double)fabs(La[q] - Lb[q]));
			}
			P("   %-5s %-12s outputs %3lld, bit for bit %3lld, result codes differ %lld, max |dL| %.5f dB\n", r.name.c_str(), p.name, outs, same_, mism, mx);
			char w[200]; sprintf_s(w, "%s %s: new = 1cdc1f2 bit for bit", r.name.c_str(), p.name);
			Check(outs > 0 && same_ == outs && mism == 0, w);
		}
	P("\n== split: Intake -> stage -> Output instances (CopyStateFrom, as the program) vs one instance (new code), every subframe, twice round\n");
	const Preset sp[] = {
		{ "mean", ACI_RULE_MEAN, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "pyramid_db", ACI_RULE_PYRAMID_DB, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "sdk_pyramid", ACI_RULE_SDK_PYRAMID, 1.0, false, ACI_COMP_CORRECTED, 1 },
		{ "steady", ACI_RULE_PYRAMID_DB, 0.0, false, ACI_COMP_CORRECTED, 1 },
		{ "tracking_ax1", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, 1 },
		{ "tracking_ax3", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, 3 } };
	for (const Rec& r : g_recs)
		for (const Preset& p : sp)
		{
			CNew a(p, r.ox, r.og, r.fr[0].S, 4), ci(p, r.ox, r.og, r.fr[0].S, 4);
			AciCompound cs, co; co.SetThreads(4);
			std::vector<float> La, Lb;
			long long outs = 0, same_ = 0, mism = 0, mcn = 0, blend = 0;
			const size_t nk = 2 * r.fr.size();
			for (size_t k = 0; k < nk; k++)
			{
				const long long t = (long long)(r.periodUs * k);
				a.Intake(r.fr[k % r.fr.size()], t); const int ra = a.Output(La);
				ci.Intake(r.fr[k % r.fr.size()], t);
				std::wstring w; int rb = ci.c.OutputReady(&w);
				if (rb == 1) { cs.CopyStateFrom(ci.c); co.CopyStateFrom(cs); rb = co.Output(Lb, nullptr, &w); }
				if (ra != rb) mism++;
				if (ra != 1 || rb != 1 || La.size() != Lb.size()) continue;
				outs++;
				if (memcmp(La.data(), Lb.data(), La.size() * 4) == 0) same_++;
				mcn += a.c.McActive(); blend += a.c.McStep() > 0 && a.c.McStep() < 3;
			}
			P("   %-5s %-12s outputs %3lld, bit for bit %3lld, result codes differ %lld (compensated %lld, blend %lld)\n", r.name.c_str(), p.name, outs, same_, mism, mcn, blend);
			char w[200]; sprintf_s(w, "%s %s: split = one instance bit for bit", r.name.c_str(), p.name);
			Check(outs > 0 && same_ == outs && mism == 0, w);
		}
	P("\n== intake time, Tracking mc_axial_avg 3, 8 threads, new and 1cdc1f2 interleaved subframe by subframe (each its own instance), 3 rounds of the record\n");
	for (const Rec& r : g_recs)
	{
		if (r.name == "leeds") continue;
		const Preset p = { "tracking", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, 3 };
		CRef a(p, r.ox, r.og, r.fr[0].S, 8); CNew b(p, r.ox, r.og, r.fr[0].S, 8);
		std::vector<float> La, Lb;
		Stat ta, tb, sa, sb;
		const size_t nk = 3 * r.fr.size();
		for (size_t k = 0; k < nk; k++)
		{
			const long long t = (long long)(r.periodUs * k);
			const Frame& f = r.fr[k % r.fr.size()];
			const bool first = (k & 1) == 0;
			for (int o = 0; o < 2; o++)
			{
				const bool doRef = (o == 0) == first;
				const double t0 = NowMs();
				if (doRef) a.Intake(f, t); else b.Intake(f, t);
				const double t1 = NowMs();
				if (k >= 6) (doRef ? ta : tb).Add(t1 - t0);
				if (doRef) a.Output(La); else b.Output(Lb);
			}
			if (k >= 6) { if (a.c.StageMs(4) >= 0) sa.Add(a.c.StageMs(4)); if (b.c.StageMs(4) >= 0) sb.Add(b.c.StageMs(4)); }
		}
		P("   %-5s intake 1cdc1f2 %.2f / %.2f ms, new %.2f / %.2f ms (mean / 95 %%), difference of the means %+.2f ms; shift search %.2f -> %.2f ms\n",
			r.name.c_str(), ta.Mean(), ta.Pct(0.95), tb.Mean(), tb.Pct(0.95), tb.Mean() - ta.Mean(), sa.Mean(), sb.Mean());
		char w[200]; sprintf_s(w, "%s: intake new <= 1cdc1f2 + 0.3 ms (%+.2f ms)", r.name.c_str(), tb.Mean() - ta.Mean());
		Check(tb.Mean() <= ta.Mean() + 0.3, w);
	}
}

static void RunScen(const std::wstring& out)
{
	const std::wstring sd = out + L"\\scen", dd = out + L"\\dumps";
	CreateDirectoryW(dd.c_str(), nullptr);
	FILE* lst = nullptr;
	if (_wfopen_s(&lst, L"C:\\rx\\rfdc_src\\tools\\trk_contact\\scen.txt", L"r") || !lst) { P("ERROR: scen.txt\n"); g_fail++; return; }
	char ln[256];
	std::vector<double> vox, vog; LoadOffsets("vivo", 4000, vox, vog);
	while (fgets(ln, sizeof ln, lst))
	{
		char nm[128] = { 0 }, ps[32] = { 0 }; int ax = 3, dumpL = 1;
		if (sscanf_s(ln, "%127s %d %d %31s", nm, (unsigned)sizeof nm, &ax, &dumpL, ps, (unsigned)sizeof ps) < 1 || nm[0] == '#') continue;
		std::vector<Frame> fr;
		const std::string sn(nm), pn(ps[0] ? ps : "trk");
		if (!ReadTrks(sd + L"\\" + std::wstring(sn.begin(), sn.end()) + L".trks", fr) || fr.empty()) { P("ERROR: cannot read scenario %s\n", nm); g_fail++; continue; }
		const Preset p = pn == "steady" ? Preset{ "steady", ACI_RULE_PYRAMID_DB, 0.0, false, ACI_COMP_CORRECTED, 1 }
		                                : Preset{ "tracking", ACI_RULE_PYRAMID_DB, 1.0, true, ACI_COMP_CORRECTED, ax };
		if (pn == "steady") ax = 0;     // file names: <name>_ax0_* = Steady
		CNew c(p, vox, vog, fr[0].S, 4);
		std::string meta;
		int outs = 0, mc = 0;
		std::vector<float> dbS, dbM, dbB;
		c.c.SetBlendPartsOut(&dbS, &dbM, &dbB);
		for (size_t k = 0; k < fr.size(); k++)
		{
			std::vector<float> L;
			dbS.clear(); dbM.clear(); dbB.clear();
			c.Intake(fr[k], (long long)floor(fr[k].t * 1e6 + 0.5));
			const int r = c.Output(L);
			const AciCompound& a = c.c;
			const double* m = a.McModel();
			char b[512];
			sprintf_s(b, "%zu %d %d %d %.6f %.6f %d %d %.4f %d %d %d %d %d %.5f %.5f %.5f %.6f %.6f %d %d %u\n", k, r, a.OutS(), fr[0].B, a.OutDzMm(), a.OutZ0Mm(),
				(int)a.McActive(), a.McStep(), a.ContactMedianDb(), a.ContactLines(), (int)a.McEstimated(), a.McEstimated() ? a.McMode() : 0, (int)a.McAccepted(),
				(int)a.McLatObservable(), a.McCorr(), a.McKx(), a.McKz(), m[0], m[4], a.McRun(), (int)a.McEngaged(), a.ContactMask());
			meta += b;
			if (r != 1) continue;
			if (dumpL)
			{
				wchar_t fn[300]; swprintf_s(fn, L"%s\\%S_ax%d_%03zu.f32", dd.c_str(), nm, ax, k); WriteF32(fn, L);
				if (!dbS.empty()) { swprintf_s(fn, L"%s\\%S_ax%d_%03zu_steady.f32", dd.c_str(), nm, ax, k); WriteF32(fn, dbS); }
				if (!dbM.empty()) { swprintf_s(fn, L"%s\\%S_ax%d_%03zu_mc.f32", dd.c_str(), nm, ax, k); WriteF32(fn, dbM); }
				if (!dbB.empty()) { swprintf_s(fn, L"%s\\%S_ax%d_%03zu_base.f32", dd.c_str(), nm, ax, k); WriteF32(fn, dbB); }
			}
			outs++; mc += a.McActive();
		}
		wchar_t fn[300]; swprintf_s(fn, L"%s\\%S_ax%d_meta.txt", dd.c_str(), nm, ax);
		FILE* f = nullptr; if (!_wfopen_s(&f, fn, L"w") && f) { fputs(meta.c_str(), f); fclose(f); }
		P("   %-24s ax %d: subframes %zu, outputs %d (compensated %d)\n", nm, ax, fr.size(), outs, mc);
	}
	fclose(lst);
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 3) { printf("usage: trk_contact.exe cmp|scen <out dir>\n"); return 2; }
	const std::wstring mode = argv[1], out = argv[2];
	CreateDirectoryW(out.c_str(), nullptr);
	_wfopen_s(&g_rep, (out + L"\\trk_contact_" + mode + L".txt").c_str(), L"w");
	SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
	P("trk_contact %ls (TASK_artus_studio_tracking_contact.md): old = 1cdc1f2 (tools\\trk_contact\\ref), new = rfdc_src\\sample; CPU threads %u\n", mode.c_str(), std::thread::hardware_concurrency());
	if (!ReadNoise(g_nz, g_nv)) { P("ERROR: noise profile\n"); return 2; }
	if (mode == L"cmp") { if (!LoadRecs(60)) return 2; RunCmp(); }
	else if (mode == L"scen") RunScen(out);
	P("\nRESULT: %s (failures %d)\n", g_fail ? "FAILED" : "ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
