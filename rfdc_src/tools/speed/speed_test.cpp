// speed_test.cpp - TASK_artus_studio_speed.md (22.12.2026): profile and "before / after" of the ACI chain without the device.
// The old code (727adb9, TASK_artus_studio_pc_hilbert: tools\speed\ref, namespace ref) and the current sources (rfdc_src\sample)
// run on the same subframes in one program:
//   speed_test.exe cmp   <out dir>  - every preset x record: |dL| new vs old (gray 1..254 at Gain 52 / DR 68 with the row offsets
//                                      of the test vectors), estimates of the motion compensation; Tracking outputs dumped for the
//                                      Python metrics (dumps\trk_<rec>_<ref|new>_<k>.f32)
//   speed_test.exe prof  <out dir>  - time per stage, mean / 95 % / max, 1, 4 and 8 threads, old and new code
//   speed_test.exe chain <out dir>  - LCC + level + raster (AciChain::Render), FA adaptive (AciFa::ProcessL), Hilbert: time and equality
//   speed_test.exe synth <out dir>  - synthetic lateral motion (frames made by aci_chain\speed_synth.py): error of the found shift
//   speed_test.exe decim <out dir>  - study: power decimated along depth x2 / x3 after the Hilbert (not in the program)
// Records: Leeds a10 17.12 (point 4), COMP1 20.01.41 (point 4), HILB1 19.52.13 "20 frames comp" (point 3 -> AciHilbert, shift 3).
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
#include "AciChain.h"
#include "AciHilbert.h"
namespace ref {
#include "ref/AciCompound.h"
#include "ref/AciChain.h"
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

// ------------------------------------------------------------------------------------------------ records
struct Frame
{
	int S = 0, B = 0, src = 4;
	std::vector<int16_t> iq;          // point 4: I plane [B][S] then Q plane
	std::vector<uint8_t> raw3;        // point 3: device layout (beam j at j * pitch3: int16[0..1] time stamp, int16[2 + i] sample)
	int pitch3 = 0;
	std::vector<uint8_t> conv;        // point 3 after AciHilbert (point 4 layout, pitch dp)
	int dp = 0;
	std::vector<double> bx;
	double angle = 0, x0 = 0, xs = 0, z0 = 0;
};
static bool g_z0Header = true;     // 23.12 (TASK_artus_studio_tracking_fast.md, 1.2): z0 from the header for the new code; the old code gets 0 as before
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
		Frame fr; fr.S = L; fr.B = R; fr.src = src; fr.z0 = A[11];     // 23.12: start depth of the RF window, mm (header start_depth)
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
			fr.pitch3 = 2 * (L + 2);
			fr.raw3.assign((size_t)fr.pitch3 * R, 0);
			for (int c = 0; c < R; c++)
			{
				int16_t* d = (int16_t*)(fr.raw3.data() + (size_t)c * fr.pitch3);
				memcpy(d, &ts[c], 4); memcpy(d + 2, x.data() + (size_t)c * L, 2 * (size_t)L);
			}
			std::vector<uint8_t> dst; int dp = 0;
			if (!hil.Convert(fr.raw3.data(), fr.raw3.size(), R, L, fr.pitch3, 3, dst, dp)) { fclose(f); return false; }
			fr.conv.swap(dst); fr.dp = dp;
		}
		r.fr.push_back(std::move(fr));
	}
	fclose(f);
	return !r.fr.empty();
}

static const double kDz = 0.01925;
static double g_dz = kDz;     // decim study: kDz * factor
template <class Sub> static Sub SubOf(const Frame& fr)
{
	Sub s;
	if (fr.src == 4)
	{
		const size_t npl = (size_t)fr.S * fr.B;
		s.I = fr.iq.data(); s.Q = fr.iq.data() + npl; s.beamStride = fr.S; s.sampleStride = 1;
	}
	else
	{
		const int16_t* b = (const int16_t*)fr.conv.data();
		s.I = b + 2; s.Q = b + 3; s.beamStride = fr.dp / 2; s.sampleStride = 2;
	}
	s.S = fr.S; s.B = fr.B; s.dzMm = g_dz; s.x0Mm = fr.x0; s.xStepMm = fr.xs; s.z0Mm = 0; s.angleRad = fr.angle; s.beamX = fr.bx.data();
	if (std::is_same<Sub, AciCompSub>::value && g_z0Header) s.z0Mm = fr.z0;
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
	g_recs[2].name = "hilb";  g_recs[2].path = L"C:\\rx\\recordings\\HILB1\\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin"; g_recs[2].periodUs = 22200;
	for (Rec& r : g_recs)
	{
		if (!ReadRec(r, maxFrames)) { P("ERROR: cannot read %s\n", r.name.c_str()); return false; }
		const std::string on = r.name == "leeds" ? "leeds" : "vivo";
		const bool rd = ReadAllF64(tv + L"offx_" + std::wstring(on.begin(), on.end()) + L".f64", r.ox) && ReadAllF64(tv + L"offg_" + std::wstring(on.begin(), on.end()) + L".f64", r.og);
		// HILB1 (point 3) has fewer samples (2491): the same depth profile (dz equal), its first rows
		if (rd && (int)r.ox.size() > r.fr[0].S && (int)r.og.size() > r.fr[0].S) { r.ox.resize(r.fr[0].S); r.og.resize(r.fr[0].S); }
		if (!rd || (int)r.ox.size() != r.fr[0].S || (int)r.og.size() != r.fr[0].S)
		{ P("ERROR: row offsets for %s (S %d)\n", r.name.c_str(), r.fr[0].S); return false; }
		std::string ang; for (size_t k = 0; k < r.fr.size() && k < 6; k++) { char b[32]; sprintf_s(b, "%s%+.1f", k ? " " : "", r.fr[k].angle * 180 / 3.14159265358979); ang += b; }
		P("record %-5s: %zu subframes %d x %d, point %d, %.1f ms apart, angles %s ...\n", r.name.c_str(), r.fr.size(), r.fr[0].S, r.fr[0].B, r.fr[0].src, r.periodUs / 1000, ang.c_str());
	}
	if (!ReadNoise(g_nz, g_nv)) { P("ERROR: noise profile\n"); return false; }
	return true;
}

// ------------------------------------------------------------------------------------------------ presets
struct Preset { const char* name; int rule, target; double gmax; bool mc; int geom; };
static const Preset kPresets[] = {
	{ "mean", ACI_RULE_MEAN, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },
	{ "sharp", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },
	{ "smooth", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 0.6, false, ACI_COMP_CORRECTED },
	{ "tracking", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 1.0, true, ACI_COMP_CORRECTED },
	{ "sdk_pyramid", ACI_RULE_SDK_PYRAMID, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },
	{ "sdk_original", ACI_RULE_SDK_PYRAMID, ACI_GT_CENTER, 1.0, false, ACI_COMP_NAIVE } };
static const int kNP = (int)(sizeof(kPresets) / sizeof(kPresets[0]));
template <class Params> static Params ParamsOf(const Preset& p)
{
	Params c; c.rule = p.rule; c.gateTarget = p.target; c.gateMax = p.gmax; c.motionComp = p.mc; c.geom = p.geom; c.gate = true;
	return c;
}
static const double kGain = 52, kDr = 68;

// one wrapper for the old and the new compound (the same interface)
struct Comp
{
	virtual ~Comp() {}
	virtual int Intake(const Frame& f, long long t) = 0;
	virtual int Output(std::vector<float>& L) = 0;
	virtual void Threads(int n) = 0;
	virtual double P() = 0; virtual double Gate() = 0; virtual double Mc() = 0; virtual double RuleMs() = 0; virtual const double* Parts() = 0;
	virtual bool McActive() = 0; virtual double McCorr() = 0; virtual double McDx() = 0; virtual double McDz() = 0; virtual const double* Model() = 0;
	virtual double Stage(int k) { (void)k; return -1; }
};
template <class C, class Sub, class Params> struct CompT : Comp
{
	C c;
	CompT(const Preset& p, const Rec& r, int threads)
	{
		c.SetThreads(threads); c.Configure(ParamsOf<Params>(p), 10e6, 0.5f, 0.0f); c.SetNoise(g_nz, g_nv); c.SetRowOffsets(r.ox, r.og, kDr);
	}
	int Intake(const Frame& f, long long t) override { std::wstring w; return c.Intake(SubOf<Sub>(f), t, &w); }
	int Output(std::vector<float>& L) override { std::wstring w; return c.Output(L, nullptr, &w); }
	void Threads(int n) override { c.SetThreads(n); }
	double P() override { return c.LastPMs(); }
	double Gate() override { return c.GateMs(); }
	double Mc() override { return c.McMs(); }
	double RuleMs() override { return c.RuleMs(); }
	const double* Parts() override { return c.RuleParts(); }
	bool McActive() override { return c.McActive(); }
	double McCorr() override { return c.McCorr(); }
	double McDx() override { return c.McDxMm(); }
	double McDz() override { return c.McDzMm(); }
	const double* Model() override { return c.McModel(); }
};
struct CompNew : CompT<AciCompound, AciCompSub, AciCompParams>
{
	using CompT::CompT;
	double Stage(int k) override { return c.StageMs(k); }
};
typedef CompT<ref::AciCompound, ref::AciCompSub, ref::AciCompParams> CompRef;
static Comp* MakeComp(bool isNew, const Preset& p, const Rec& r, int threads)
{
	if (isNew) return new CompNew(p, r, threads);
	return new CompRef(p, r, threads);
}

// ------------------------------------------------------------------------------------------------ cmp
static void WriteF32(const std::wstring& fn, const std::vector<float>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"wb") || !f) return;
	fwrite(v.data(), 4, v.size(), f); fclose(f);
}

static void RunCmp(const std::wstring& out)
{
	P("\n== cmp: new code vs 727adb9 (old), 4 threads, every subframe of the record (Intake + Output), outputs compared where both give one;\n"
		"   points: gray of the old output 1..254 (Gain %g, DR %g, row offsets of test_vectors_compound_rules); requirement (Mean, SDK pyramid, Pyramid dB):\n"
		"   |dL| <= 0.05 dB on >= 99.9 %% of the points, max <= 0.3 dB; Tracking - see the motion metrics\n", kGain, kDr);
	CreateDirectoryW((out + L"\\dumps").c_str(), nullptr);
	FILE* det = nullptr; _wfopen_s(&det, (out + L"\\cmp_detail.txt").c_str(), L"w");
	for (const Rec& r : g_recs)
		for (int pi = 0; pi < kNP; pi++)
		{
			const Preset& p = kPresets[pi];
			g_z0Header = p.mc;     // 23.12: the presets without compensation compared bit for bit on the same input (z0 = 0 as the old code)
			std::unique_ptr<Comp> a(MakeComp(false, p, r, 4)), b(MakeComp(true, p, r, 4));
			std::vector<float> La, Lb;
			long long n = 0, over = 0, outs = 0, same = 0, mismatch = 0; double mx = 0, sum = 0; size_t at = 0; int atK = -1;
			double eCorr = 0, eDx = 0, eDz = 0; int mcA = 0, mcB = 0, mcDiff = 0;
			const int B = r.fr[0].B;
			// 23.12: Tracking - the record twice (loop splice: tracking lost, the fallback rule and its blend, recovery)
			const size_t nk = p.mc ? 2 * r.fr.size() : r.fr.size();
			for (size_t k = 0; k < nk; k++)
			{
				const long long t = (long long)(r.periodUs * k);
				a->Intake(r.fr[k % r.fr.size()], t); b->Intake(r.fr[k % r.fr.size()], t);
				const int ra = a->Output(La), rb = b->Output(Lb);
				if (ra != rb) mismatch++;
				if (ra != 1 || rb != 1 || La.size() != Lb.size()) continue;
				outs++;
				if (memcmp(La.data(), Lb.data(), La.size() * 4) == 0) same++;
				double mo = 0; long long ov = 0, no = 0;
				for (size_t q = 0; q < La.size(); q++)
				{
					const double g = floor(68.5 + 256.0 / kDr * (La[q] + r.ox[q / B] + kGain - 46.0) + 0.5);
					if (g < 1 || g > 254) continue;
					const double d = fabs((double)La[q] - Lb[q]);
					no++; sum += d; if (d > 0.05) ov++;
					if (d > mo) mo = d;
					if (d > mx) { mx = d; at = q; atK = (int)k; }
				}
				n += no; over += ov;
				if (p.mc)
				{
					mcA += a->McActive(); mcB += b->McActive(); mcDiff += a->McActive() != b->McActive();
					eCorr = (std::max)(eCorr, fabs(a->McCorr() - b->McCorr())); eDx = (std::max)(eDx, fabs(a->McDx() - b->McDx())); eDz = (std::max)(eDz, fabs(a->McDz() - b->McDz()));
					if (r.name != "leeds")
					{
						wchar_t fn[260];
						swprintf_s(fn, L"%s\\dumps\\trk_%S_ref_%02zu.f32", out.c_str(), r.name.c_str(), k); WriteF32(fn, La);
						swprintf_s(fn, L"%s\\dumps\\trk_%S_new_%02zu.f32", out.c_str(), r.name.c_str(), k); WriteF32(fn, Lb);
					}
				}
				if (det) fprintf(det, "%s %s sub %2zu: max |dL| %.5f dB, > 0.05 dB %lld of %lld%s%s\n", r.name.c_str(), p.name, k, mo, ov, no,
					memcmp(La.data(), Lb.data(), La.size() * 4) == 0 ? " (bit for bit)" : "", p.mc ? (b->McActive() ? " mc" : " no-mc") : "");
				if (det && p.mc)
				{	// 23.12: estimate of the new code (compare with compound_trk.py)
					const double* m = b->Model();
					fprintf(det, "      new estimate: corr %.6f px %.5f %.5f %.5f %.5f pz %.5f %.5f %.5f %.5f\n", b->McCorr(), m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7]);
				}
			}
			const double share = n ? 1.0 - (double)over / n : 0;
			P("   %-5s %-12s outputs %3lld (bit for bit %3lld, result codes differ %lld): share |dL| <= 0.05 dB %.5f %%, mean %.5f dB, max %.4f dB (sub %d, row %zu, beam %zu)\n",
				r.name.c_str(), p.name, outs, same, mismatch, 100.0 * share, n ? sum / n : 0, mx, atK, at / B, at % B);
			if (p.mc)
				P("         motion compensation: compensated outputs old %d / new %d (differ %d); max difference of the estimate: corr %.4f, dx %.4f mm, dz %.4f mm\n",
					mcA, mcB, mcDiff, eCorr, eDx, eDz);
			if (!p.mc)
			{
				char w[200]; sprintf_s(w, "%s %s: >= 99.9 %% within 0.05 dB (%.4f %%), max <= 0.3 dB (%.4f)", r.name.c_str(), p.name, 100 * share, mx);
				Check(outs > 0 && mismatch == 0 && share >= 0.999 && mx <= 0.3, w);
			}
		}
	if (det) fclose(det);
}

// ------------------------------------------------------------------------------------------------ prof
struct Stat { std::vector<double> v; void Add(double x) { v.push_back(x); }
	double Mean() const { double s = 0; for (double x : v) s += x; return v.empty() ? 0 : s / v.size(); }
	double Pct(double p) const { if (v.empty()) return 0; std::vector<double> s(v); std::sort(s.begin(), s.end()); return s[(std::min)(s.size() - 1, (size_t)floor(p * (s.size() - 1) + 0.5))]; }
	double Max() const { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()); } };
static void PStat(const char* name, const Stat& s) { if (!s.v.empty()) P("      %-44s %7.2f %7.2f %7.2f   (n %zu)\n", name, s.Mean(), s.Pct(0.95), s.Max(), s.v.size()); }

static void RunProf(const std::wstring& out, int nSub, const char* only)
{
	(void)out;
	P("\n== prof: time per subframe (Intake + Output of every subframe, as in ArtUs Studio when the output keeps up), ms: mean / 95 %% / max\n"
		"   record: subframes 0..5 warm-up, then %d subframes cyclic over whole cycles of the record (time stamps continue)\n", nSub);
	for (const Rec& r : g_recs)
	{
		if (r.name == "leeds") continue;
		const int nf = (int)r.fr.size(), c0 = 3, cn = ((nf - c0) / 3) * 3;
		for (int pi = 0; pi < kNP; pi++)
		{
			const Preset& p = kPresets[pi];
			if (only && strcmp(only, p.name)) continue;
			for (int th : { 1, 4, 8 })
				for (int isNew = 0; isNew < 2; isNew++)
				{
					std::unique_ptr<Comp> c(MakeComp(isNew != 0, p, r, th));
					std::vector<float> L;
					for (int k = 0; k < 6; k++) { c->Intake(r.fr[k], (long long)(r.periodUs * k)); c->Output(L); }
					Stat tot, in, outp, sP, sG, sMcI, sRow, sLo, sSdk, sPyr, sFill, sBuild, sRec, sOut, sRef, sMcRow, sMcRest;
					Stat st[16];
					int nmc = 0;
					for (int k = 0; k < nSub; k++)
					{
						const Frame& f = r.fr[c0 + (k % cn)];
						const long long t = (long long)(r.periodUs * (k + 6));
						const double t0 = NowMs();
						c->Intake(f, t);
						const double t1 = NowMs();
						const double mcIn = c->Mc();
						const int res = c->Output(L);
						const double t2 = NowMs();
						tot.Add(t2 - t0); in.Add(t1 - t0); outp.Add(t2 - t1);
						sP.Add(c->P()); sG.Add(c->Gate()); if (p.mc) sMcI.Add(mcIn);
						if (res != 1) continue;
						const double* q = c->Parts();
						if (c->McActive())
						{
							nmc++;
							sRef.Add(q[0]); sMcRow.Add(q[1]); sMcRest.Add(c->RuleMs() - q[0] - q[1]);
						}
						else if (p.rule != ACI_RULE_MEAN || true)
						{
							sRow.Add(q[0]); sLo.Add(q[1]); sSdk.Add(q[3]); sPyr.Add(q[4]); sFill.Add(q[6]); sBuild.Add(q[7]); sRec.Add(q[8]); sOut.Add(q[5]);
						}
						if (isNew) for (int s = 0; s < 16; s++) { const double v = c->Stage(s); if (v >= 0) st[s].Add(v); }
					}
					P("   %-5s %-12s %d thread(s) %s: total %.2f / %.2f / %.2f ms%s\n", r.name.c_str(), p.name, th, isNew ? "NEW" : "old", tot.Mean(), tot.Pct(0.95), tot.Max(),
						p.mc ? (" (compensated outputs " + std::to_string(nmc) + " of " + std::to_string(nSub) + ")").c_str() : "");
					if (th != 4 && th != 8) continue;
					PStat("Intake (P, gate, motion grid + shift search)", in);
					PStat("  P = I^2 + Q^2", sP);
					PStat("  motion detector (L, blocks, map)", sG);
					if (p.mc) PStat("  motion grid images + shift search (Intake)", sMcI);
					PStat("Output (rule, compensation, output)", outp);
					if (p.mc) { PStat("  MC: refinement + misregistration maps", sRef); PStat("  MC: row pass (shift of the subframes, lo sums)", sMcRow); PStat("  MC: lo images + pyramid + output", sMcRest); }
					PStat("  row pass (warp, m, u / level, base, lo across)", sRow);
					PStat("  lo grid", sLo);
					if (p.rule == ACI_RULE_SDK_PYRAMID) PStat("  SDK motion detector", sSdk);
					if (p.rule != ACI_RULE_MEAN) { PStat("  pyramid", sPyr); PStat("    fill", sFill); PStat("    subframe pyramids", sBuild); PStat("    reconstruction", sRec); PStat("  output (correction, level)", sOut); }
					static const char* sn[16] = { "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15" };
					for (int s = 0; s < 16; s++) if (!st[s].v.empty()) { std::string nm = std::string("  [stage ") + AciCompound::StageName(s) + "]"; PStat(nm.c_str(), st[s]); (void)sn; }
				}
		}
	}
}

// ------------------------------------------------------------------------------------------------ chain: LCC, level, raster, FA, Hilbert
static void RunChain(const std::wstring& out)
{
	(void)out;
	P("\n== chain: level + LCC + raster (AciChain::Render from L, as the output thread), FA adaptive before_lcc (AciFa::ProcessL), Hilbert\n");
	const Rec& r = g_recs[1];
	// compound outputs (new code, Sharp) as the L frames of the chain
	std::vector<std::vector<float>> Ls;
	{
		std::unique_ptr<Comp> c(MakeComp(true, kPresets[1], r, 4));
		std::vector<float> L;
		for (size_t k = 0; k < r.fr.size(); k++) { c->Intake(r.fr[k], (long long)(r.periodUs * k)); if (c->Output(L) == 1) Ls.push_back(L); }
	}
	const int S = r.fr[0].S, B = r.fr[0].B;
	AciProfile cal, tgt; std::wstring err;
	cal.Load(L"C:\\rx\\calib\\active\\calib_L15-7H40-A5_10MHz_P0_F18.csv", &err); tgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err);
	ref::AciProfile rcal, rtgt; rcal.Load(L"C:\\rx\\calib\\active\\calib_L15-7H40-A5_10MHz_P0_F18.csv", &err); rtgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err);
	AciParams p; p.gain = 50; p.dr = 78; p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.windowMm = 2.5; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr);
	ref::AciParams rp; rp.gain = p.gain; rp.dr = p.dr; rp.lcc.on = true; rp.lcc.kneeMode = ref::LCC_KNEE_RETURN_BRIGHT; rp.lcc.kneeDb = 14; rp.lcc.detailDr = 86; rp.lcc.windowMm = 2.5; rp.lcc.k = p.lcc.k;
	const double tg[5] = { -4.5, -5.5, -0.5, 0, 0 }; for (int i = 0; i < 5; i++) { p.tgc[i] = tg[i]; rp.tgc[i] = tg[i]; }
	P("   %zu L frames %d x %d (compound outputs, Sharp, COMP1 20.01.41); LCC detail DR 86, knee 14 return_bright, window 2.5 mm, Gain 50, DR 78\n", Ls.size(), S, B);
	for (int th : { 1, 4, 8 })
	{
		AciChain a; a.SetProfiles(cal, tgt); a.SetThreads(th);
		ref::AciChain b; b.SetProfiles(rcal, rtgt); b.SetThreads(th);
		Stat ta, tb, la, lb; long long diffPx = 0, diff2 = 0, px = 0; int maxd = 0;
		for (int rep = 0; rep < 3; rep++)
			for (size_t k = 0; k < Ls.size(); k++)
			{
				AciInput in; in.L = S; in.R = B; in.dzMm = kDz; in.dxMm = fabs(r.fr[0].xs); in.Lsrc = Ls[k].data();
				ref::AciInput rin; rin.L = S; rin.R = B; rin.dzMm = kDz; rin.dxMm = in.dxMm; rin.Lsrc = Ls[k].data();
				std::vector<uint8_t> oa, ob; int nz = 0, nx = 0, nz2 = 0, nx2 = 0; std::wstring w;
				double t0 = NowMs(); a.Render(in, p, oa, nz, nx, nullptr, &w); ta.Add(NowMs() - t0); la.Add(a.LastLccMs());
				t0 = NowMs(); b.Render(rin, rp, ob, nz2, nx2, nullptr, &w); tb.Add(NowMs() - t0); lb.Add(b.LastLccMs());
				if (rep == 0 && oa.size() == ob.size())
					for (size_t q = 0; q < oa.size(); q++) { const int d = abs((int)oa[q] - (int)ob[q]); px++; if (d) diffPx++; if (d > 1) diff2++; maxd = (std::max)(maxd, d); }
			}
		P("   Render (level + LCC + raster), %d thread(s): old %.2f / %.2f / %.2f ms (LCC %.2f / %.2f / %.2f), NEW %.2f / %.2f / %.2f ms (LCC %.2f / %.2f / %.2f); gray differs %lld of %lld px, by > 1: %lld, max %d\n",
			th, tb.Mean(), tb.Pct(0.95), tb.Max(), lb.Mean(), lb.Pct(0.95), lb.Max(), ta.Mean(), ta.Pct(0.95), ta.Max(), la.Mean(), la.Pct(0.95), la.Max(), diffPx, px, diff2, maxd);
		if (th == 4) { char w[160]; sprintf_s(w, "Render gray new = old (+-1 level, %lld px differ)", diffPx); Check(diff2 == 0, w); }
	}
	// FA adaptive before_lcc
	for (int th : { 1, 4, 8 })
	{
		AciFa a; ref::AciFa b;
		AciFaParams fp; fp.mode = ACI_FA_ADAPTIVE; a.SetParams(fp); a.SetThreads(th);
		ref::AciFaParams rfp; rfp.mode = ref::ACI_FA_ADAPTIVE; b.SetParams(rfp);
		Stat ta, tb; long long differ = 0, n = 0; double mx = 0;
		for (int rep = 0; rep < 3; rep++)
			for (size_t k = 0; k < Ls.size(); k++)
			{
				std::vector<float> xa(Ls[k]), xb(Ls[k]);
				const long long t = (long long)((rep * Ls.size() + k) * 66600);
				double t0 = NowMs(); a.ProcessL(xa.data(), S, B, kDz, fabs(r.fr[0].xs), t); ta.Add(NowMs() - t0);
				t0 = NowMs(); b.ProcessL(xb.data(), S, B, kDz, fabs(r.fr[0].xs), t); tb.Add(NowMs() - t0);
				for (size_t q = 0; q < xa.size(); q++) { n++; const double d = fabs((double)xa[q] - xb[q]); if (d > 0) differ++; mx = (std::max)(mx, d); }
			}
		P("   FA adaptive (ProcessL), %d thread(s): old %.2f / %.2f / %.2f ms, NEW %.2f / %.2f / %.2f ms; averaged L differs %lld of %lld, max %.5f dB\n",
			th, tb.Mean(), tb.Pct(0.95), tb.Max(), ta.Mean(), ta.Pct(0.95), ta.Max(), differ, n, mx);
		if (th == 4) { char w[120]; sprintf_s(w, "FA adaptive new = old bit for bit (%lld differ)", differ); Check(differ == 0, w); }
	}
	// Hilbert (point 3, HILB1)
	const Rec& h = g_recs[2];
	for (int th : { 1, 4, 8 })
	{
		AciHilbert hil; hil.SetThreads(th);
		Stat t; std::vector<uint8_t> dst; int dp = 0;
		for (int rep = 0; rep < 5; rep++) for (const Frame& f : h.fr) { const double t0 = NowMs(); hil.Convert(f.raw3.data(), f.raw3.size(), f.B, f.S, f.pitch3, 3, dst, dp); t.Add(NowMs() - t0); }
		P("   Hilbert (point 3 -> I + Q, %d x %d), %d thread(s): %.2f / %.2f / %.2f ms\n", h.fr[0].S, h.fr[0].B, th, t.Mean(), t.Pct(0.95), t.Max());
	}
}

// ------------------------------------------------------------------------------------------------ black: outputs for the black points study
// vivo (COMP1 20.01.41), new code, 4 threads: Sharp, Tracking, Mean, Mean + motion compensation, Tracking without the refinement;
// L of every output -> dumps\blk_<cfg>_<k>.f32 (+ blk_<cfg>_mc.txt: k, compensated); aci_chain\speed_black.py counts the points
static void RunBlack(const std::wstring& out)
{
	CreateDirectoryW((out + L"\\dumps").c_str(), nullptr);
	const Rec& r = g_recs[1];
	struct Cfg { const char* name; Preset p; bool refine; };
	const Cfg cfgs[] = { { "sharp", kPresets[1], true }, { "tracking", kPresets[3], true }, { "mean", kPresets[0], true },
		{ "mean_mc", { "mean_mc", ACI_RULE_MEAN, ACI_GT_CENTER, 1.0, true, ACI_COMP_CORRECTED }, true },
		{ "tracking_norefine", kPresets[3], false } };
	for (const Cfg& c : cfgs)
	{
		AciCompound comp; comp.SetThreads(4);
		AciCompParams cp = ParamsOf<AciCompParams>(c.p); cp.mcRefine = c.refine;
		comp.Configure(cp, 10e6, 0.5f, 0.0f); comp.SetNoise(g_nz, g_nv); comp.SetRowOffsets(r.ox, r.og, kDr);
		std::string mcl;
		int outs = 0;
		for (size_t k = 0; k < r.fr.size(); k++)
		{
			std::wstring w; std::vector<float> L;
			comp.Intake(SubOf<AciCompSub>(r.fr[k]), (long long)(r.periodUs * k), &w);
			if (comp.Output(L, nullptr, &w) != 1) continue;
			wchar_t fn[260]; swprintf_s(fn, L"%s\\dumps\\blk_%S_%02zu.f32", out.c_str(), c.name, k); WriteF32(fn, L);
			char b[64]; sprintf_s(b, "%zu %d\n", k, c.p.mc ? (int)comp.McActive() : 0); mcl += b; outs++;
		}
		wchar_t fn[260]; swprintf_s(fn, L"%s\\dumps\\blk_%S_mc.txt", out.c_str(), c.name);
		FILE* f = nullptr; if (!_wfopen_s(&f, fn, L"w") && f) { fputs(mcl.c_str(), f); fclose(f); }
		P("   black: %-18s outputs %d dumped\n", c.name, outs);
	}
}

// ------------------------------------------------------------------------------------------------ decim: study, not in the program
// power decimated along depth by 2 / 3 after the Hilbert: every f-th sample of I + jQ (P = I^2 + Q^2 of the kept samples), dz * f,
// row offsets every f-th. Time per subframe (Intake + Output, 4 threads) of Sharp, SDK pyramid, Tracking; outputs of Sharp dumped
// (dumps\dec<f>_<rec>_<k>.f32) for aci_chain\speed_decim.py (speckle sd, wire widths).
static void RunDecim(const std::wstring& out)
{
	CreateDirectoryW((out + L"\\dumps").c_str(), nullptr);
	P("\n== decim (study): power decimated along depth x f after the Hilbert (every f-th sample of I + jQ), dz * f; 4 threads, ms per subframe mean / 95 %% / max\n");
	for (int ri = 0; ri < 2; ri++)
	{
		const Rec& r0 = g_recs[ri];
		for (int f : { 1, 2, 3 })
		{
			Rec r; r.name = r0.name; r.periodUs = r0.periodUs;
			const int S0 = r0.fr[0].S, S = S0 / f;
			for (const Frame& a : r0.fr)
			{
				Frame b = a; b.S = S; b.iq.assign((size_t)2 * S * a.B, 0);
				for (int c = 0; c < a.B; c++)
					for (int i = 0; i < S; i++)
					{
						b.iq[(size_t)c * S + i] = a.iq[(size_t)c * S0 + (size_t)i * f];
						b.iq[(size_t)S * a.B + (size_t)c * S + i] = a.iq[(size_t)S0 * a.B + (size_t)c * S0 + (size_t)i * f];
					}
				r.fr.push_back(std::move(b));
			}
			for (int i = 0; i < S; i++) { r.ox.push_back(r0.ox[(size_t)i * f]); r.og.push_back(r0.og[(size_t)i * f]); }
			g_dz = kDz * f;
			for (int pi : { 1, 4, 3 })
			{
				const Preset& p = kPresets[pi];
				std::unique_ptr<Comp> c(MakeComp(true, p, r, 4));
				Stat t; std::vector<float> L;
				const int nf = (int)r.fr.size();
				for (int k = 0; k < 6 + 36; k++)
				{
					const int kk = k < nf ? k : 3 + (k - 3) % ((nf - 3) / 3 * 3);
					const double t0 = NowMs();
					c->Intake(r.fr[kk], (long long)(r.periodUs * k));
					const int rr = c->Output(L);
					const double dt = NowMs() - t0;
					if (k >= 6) t.Add(dt);
					if (pi == 1 && k < nf && rr == 1 && k >= 5)
					{
						wchar_t fn[260]; swprintf_s(fn, L"%s\\dumps\\dec%d_%S_%02d.f32", out.c_str(), f, r.name.c_str(), k); WriteF32(fn, L);
					}
				}
				P("   %-5s x%d (%4d samples, dz %.4f mm) %-12s %6.2f / %6.2f / %6.2f ms\n", r.name.c_str(), f, S, g_dz, p.name, t.Mean(), t.Pct(0.95), t.Max());
			}
		}
	}
	g_dz = kDz;
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 3) { printf("usage: speed_test.exe cmp|prof|chain|synth|decim <out dir> [n]\n"); return 2; }
	const std::wstring mode = argv[1], out = argv[2];
	CreateDirectoryW(out.c_str(), nullptr);
	_wfopen_s(&g_rep, (out + L"\\speed_" + mode + L".txt").c_str(), L"w");
	SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
	P("speed_test %ls (TASK_artus_studio_speed.md): old = 727adb9 (tools\\speed\\ref), NEW = rfdc_src\\sample; CPU threads %u\n", mode.c_str(), std::thread::hardware_concurrency());
	if (!LoadRecs(mode == L"prof" ? 40 : 60)) return 2;
	if (mode == L"cmp") RunCmp(out);
	else if (mode == L"prof")
	{
		char only[64] = { 0 };
		if (argc > 4) { size_t cv = 0; wcstombs_s(&cv, only, argv[4], 63); }
		RunProf(out, argc > 3 ? _wtoi(argv[3]) : 90, only[0] ? only : nullptr);
	}
	else if (mode == L"chain") RunChain(out);
	else if (mode == L"black") RunBlack(out);
	else if (mode == L"decim") RunDecim(out);
	P("\nRESULT: %s (failures %d)\n", g_fail ? "FAILED" : "ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
