// fa_single.cpp - TASK_artus_studio_fa_single.md (24.12.2026), section 3: checks of the frame averaging without the device.
// Built twice from this file: fa_ref.exe (/DFA_REF, sources of 296bbdf in tools\fa_single\ref) and fa_new.exe (rfdc_src\sample).
// Each run: records HILB1 neck (point 3 -> AciHilbert, shift 3, 22.2 ms) and COMP1 Leeds a10 (point 4, static phantom, 36 ms);
// compound presets Steady and Tracking (mc_axial_avg 3) as the live path (FaThreadProc): Intake + Output for every subframe,
// then AciFa::ProcessL (before_lcc, 4 threads) on the compound L, then AciChain::Render (LCC on) from the averaged L.
// FA modes Off / Traditional 1 / 2 / 3 / Adaptive with the default [aci_fa] parameters.
//   mode hash  - FNV-1a of every averaged L and every gray picture -> <out>\<build>_hash.txt (the two files must be equal);
//                [fa] (native frame averaging, FrameAverager::Process on 8 bit pictures, modes simple / sigma) the same way
//   mode table - (fa_new.exe only) change between adjacent outputs, dB, zones 5-15 and 35-45 mm; moving fraction; new-frame weight;
//                Adaptive threshold sweep on the static record
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <cstdarg>
#include <vector>
#include <string>
#include <algorithm>
#include <thread>
#include "AciCompound.h"
#include "AciHilbert.h"
#include "AciChain.h"
#include "AciSimd.h"
#include "FrameAvg.h"

#ifdef FA_REF
static const char* kBuild = "ref";
#else
static const char* kBuild = "new";
#endif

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
static void OffsetsFor(const std::vector<double>& ox0, const std::vector<double>& og0, int Snat, int f, std::vector<double>& ox, std::vector<double>& og)
{
	const int S = Snat / f;
	ox.resize(S); og.resize(S);
	for (int k = 0; k < S; k++) { const int i = (std::min)((int)ox0.size() - 1, f * k + (f - 1) / 2); ox[k] = ox0[i]; og[k] = og0[i]; }
}

struct Preset { const char* name; double gmax; bool mc; int ax; };
static const Preset kPresets[] = { { "Steady", 0.0, false, 1 }, { "Tracking", 1.0, true, 3 } };
static const double kDr = 68;

struct Comp
{
	AciCompound c;
	Comp(const Preset& p, const Rec& r)
	{
		AciCompParams q; q.rule = ACI_RULE_PYRAMID_DB; q.gateTarget = ACI_GT_CENTER; q.gateMax = p.gmax; q.motionComp = p.mc; q.geom = ACI_COMP_CORRECTED; q.gate = true; q.mcAxialAvg = p.ax;
		c.SetThreads(4); c.Configure(q, 10e6, 0.5f, 0.0f); c.SetNoise(g_nz, g_nv);
		std::vector<double> ox, og; OffsetsFor(r.ox, r.og, r.fr[0].S, AciCompound::AxialFactor(q), ox, og); c.SetRowOffsets(ox, og, kDr);
	}
};

static AciProfile g_cal, g_tgt;
static AciParams ChainParams()
{
	AciParams p; p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.windowMm = 2.5; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr);
	return p;
}

static unsigned long long Fnv(const void* d, size_t n, unsigned long long h = 1469598103934665603ULL)
{
	const uint8_t* p = (const uint8_t*)d;
	for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
	return h;
}

static const char* ModeName(int m) { static const char* n[] = { "Off", "Traditional 1", "Traditional 2", "Traditional 3", "Adaptive" }; return n[m]; }

// one run: compound preset + FA mode; per output: averaged L and gray; callback per output
struct OutInfo { int k; const std::vector<float>* L; int rows, cols; double dz, z0; const std::vector<uint8_t>* gray, * grayT; int nz, nx; const AciFa* fa; };
template <class F> static int RunOne(const Rec& r, const Preset& p, const AciFaParams& fp, F&& cb)
{
	Comp c(p, r);
	AciFa fa; fa.SetThreads(4); fa.SetParams(fp);
	AciChain ch; ch.SetProfiles(g_cal, g_tgt); ch.SetThreads(4);
	const AciParams pp = ChainParams();
	std::vector<float> L;
	int outs = 0;
	for (size_t k = 0; k < r.fr.size(); k++)
	{
		const long long t = (long long)(r.periodUs * k);
		std::wstring w;
		c.c.Intake(SubOf(r.fr[k]), t, &w);
		if (c.c.Output(L, nullptr, &w) != 1) continue;
		const int rows = c.c.OutS(), cols = r.fr[0].B;
		if (fp.mode != ACI_FA_OFF) fa.ProcessL(L.data(), rows, cols, c.c.OutDzMm(), fabs(r.fr[0].xs), t);
		AciInput in; in.L = rows; in.R = cols; in.dzMm = c.c.OutDzMm(); in.dxMm = fabs(r.fr[0].xs); in.z0Mm = c.c.OutZ0Mm(); in.Lsrc = L.data();
		std::vector<uint8_t> o, oT; int nz = 0, nx = 0; std::wstring why;
		ch.Render(in, pp, o, nz, nx, &oT, &why);
		OutInfo oi{ (int)k, &L, rows, cols, c.c.OutDzMm(), c.c.OutZ0Mm(), &o, &oT, nz, nx, &fa };
		cb(oi);
		outs++;
	}
	return outs;
}

static void RunHash(const std::wstring& out)
{
	FILE* h = nullptr; _wfopen_s(&h, (out + L"\\" + std::wstring(kBuild, kBuild + 3) + L"_hash.txt").c_str(), L"w");
	P("\n== hash (%s): every output of every record / preset / FA mode; file %ls\\%s_hash.txt\n", kBuild, out.c_str(), kBuild);
	for (const Rec& r : g_recs)
		for (const Preset& p : kPresets)
			for (int m = 0; m < ACI_FA_MODES; m++)
			{
				AciFaParams fp; fp.mode = m; fp.order = ACI_FA_BEFORE_LCC;
				unsigned long long all = 1469598103934665603ULL;
				const int n = RunOne(r, p, fp, [&](const OutInfo& o)
				{
					const unsigned long long hl = Fnv(o.L->data(), o.L->size() * 4), hg = Fnv(o.gray->data(), o.gray->size());
					all = Fnv(&hl, 8, all); all = Fnv(&hg, 8, all);
					if (h) fprintf(h, "%s %s %s %d %016llx %016llx\n", r.name.c_str(), p.name, ModeName(m), o.k, hl, hg);
				});
				P("   %-5s %-8s %-13s outputs %3d, hash %016llx\n", r.name.c_str(), p.name, ModeName(m), n, all);
			}
	// [fa] native: FrameAverager::Process on 8 bit pictures (the gray of Steady without FA, beam rows), simple and sigma
	for (const Rec& r : g_recs)
		for (int fm = 0; fm < 2; fm++)
		{
			FrameAverager fa; FaParams q; q.mode = fm; fa.SetParams(q);
			unsigned long long all = 1469598103934665603ULL; int n = 0;
			AciFaParams off; off.mode = ACI_FA_OFF;
			RunOne(r, kPresets[0], off, [&](const OutInfo& o)
			{
				FaGeom g; g.beamPitchMm = fabs(r.fr[0].xs); g.dzMm = o.dz;
				std::vector<uint8_t> res(o.grayT->size());
				fa.Process(o.grayT->data(), o.nx, o.nz, o.nz, g, (long long)(r.periodUs * o.k), res.data());
				const unsigned long long hg = Fnv(res.data(), res.size());
				all = Fnv(&hg, 8, all); n++;
				if (h) fprintf(h, "%s native_fa_%s %d %016llx\n", r.name.c_str(), fm ? "sigma" : "simple", o.k, hg);
			});
			P("   %-5s [fa] %-6s outputs %3d, hash %016llx\n", r.name.c_str(), fm ? "sigma" : "simple", n, all);
		}
	if (h) fclose(h);
}

struct Zone { double z0, z1; };
static const Zone kZones[2] = { { 5, 15 }, { 35, 45 } };

static void RunTable(const std::wstring& out)
{
	P("\n== table: FA before LCC on the compound L (defaults [aci_fa]: Traditional 3 tau 50 ms; Adaptive tau 0.20 s, threshold 2.34 dB, window 1.00 mm)\n");
	P("   change = mean |L_k - L_(k-1)| over the zone between adjacent outputs, dB (outputs 2.. of the record);\n");
	P("   moving = Adaptive: share of samples with m > T (FaStats motionPct), mean; weight = new-frame weight: Adaptive kMean, Traditional alpha\n");
	P("   %-5s %-8s %-13s %7s %10s %10s %8s %7s %7s\n", "rec", "preset", "mode", "outputs", "dL 5-15", "dL 35-45", "moving%", "weight", "dt ms");
	auto run = [&](const Rec& r, const Preset& p, const AciFaParams& fp, const char* label)
	{
		std::vector<float> prev; double sum[2] = { 0, 0 }; long long cnt[2] = { 0, 0 }; double mov = 0, wsum = 0, dts = 0; int nst = 0, nout = 0;
		bool zoneOk[2] = { false, false };
		RunOne(r, p, fp, [&](const OutInfo& o)
		{
			nout++;
			if (!prev.empty() && prev.size() == o.L->size())
			{
				for (int zi = 0; zi < 2; zi++)
				{
					double s = 0; long long c = 0;
					for (int i = 0; i < o.rows; i++)
					{
						const double z = o.z0 + i * o.dz;
						if (z < kZones[zi].z0 || z >= kZones[zi].z1) continue;
						const float* a = o.L->data() + (size_t)i * o.cols; const float* b = prev.data() + (size_t)i * o.cols;
						for (int j = 0; j < o.cols; j++) { s += fabs((double)a[j] - b[j]); c++; }
					}
					if (c) { sum[zi] += s / c; cnt[zi]++; zoneOk[zi] = true; }
				}
			}
			prev = *o.L;
			if (fp.mode != ACI_FA_OFF && o.fa->Frames() > 1)
			{
				if (fp.mode == ACI_FA_ADAPTIVE) { const FaStats s = o.fa->AdStats(); mov += s.motionPct; wsum += s.kMean; }
				else wsum += o.fa->LastAlpha();
				dts += o.fa->LastDtMs(); nst++;
			}
		});
		char z1[32], z2[32], mv[32], wt[32], dt[32];
		if (zoneOk[0]) sprintf_s(z1, "%.3f", sum[0] / cnt[0]); else strcpy_s(z1, "n/a");
		if (zoneOk[1]) sprintf_s(z2, "%.3f", sum[1] / cnt[1]); else strcpy_s(z2, "n/a");
		if (fp.mode == ACI_FA_ADAPTIVE && nst) sprintf_s(mv, "%.1f", mov / nst); else strcpy_s(mv, "-");
		if (fp.mode != ACI_FA_OFF && nst) sprintf_s(wt, "%.3f", wsum / nst); else strcpy_s(wt, fp.mode == ACI_FA_OFF ? "1" : "-");
		if (nst) sprintf_s(dt, "%.1f", dts / nst); else strcpy_s(dt, "-");
		P("   %-5s %-8s %-13s %7d %10s %10s %8s %7s %7s\n", r.name.c_str(), p.name, label, nout, z1, z2, mv, wt, dt);
	};
	for (const Rec& r : g_recs)
	{
		double zMax = r.fr[0].z0 + r.fr[0].dz * r.fr[0].S;
		P("   -- %s: %zu subframes, depth %.1f..%.1f mm, %.1f ms apart\n", r.name.c_str(), r.fr.size(), r.fr[0].z0, zMax, r.periodUs / 1000);
		for (const Preset& p : kPresets)
			for (int m : { ACI_FA_OFF, ACI_FA_TRAD3, ACI_FA_ADAPTIVE })
			{
				AciFaParams fp; fp.mode = m;
				run(r, p, fp, ModeName(m));
			}
	}
	P("\n== Adaptive threshold sweep (thr_adaptive_db; tau 0.20 s, window 1.00 mm), both records, both presets\n");
	P("   %-5s %-8s %-13s %7s %10s %10s %8s %7s %7s\n", "rec", "preset", "threshold", "outputs", "dL 5-15", "dL 35-45", "moving%", "weight", "dt ms");
	for (const Rec& r : g_recs)
		for (const Preset& p : kPresets)
			for (double thr : { 1.0, 2.34, 3.0, 4.0, 5.0, 6.0, 8.0 })
			{
				AciFaParams fp; fp.mode = ACI_FA_ADAPTIVE; fp.thrAdDb = thr;
				char lb[32]; sprintf_s(lb, "%.2f dB", thr);
				run(r, p, fp, lb);
			}
	(void)out;
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 3) { printf("usage: fa_xxx.exe hash|table <out dir>\n"); return 2; }
	const std::wstring mode = argv[1], out = argv[2];
	CreateDirectoryW(out.c_str(), nullptr);
	_wfopen_s(&g_rep, (out + L"\\fa_" + std::wstring(kBuild, kBuild + 3) + L"_" + mode + L".txt").c_str(), L"w");
	P("fa_single %s %ls (TASK_artus_studio_fa_single.md): %s; CPU threads %u, SIMD %ls\n", kBuild, mode.c_str(),
		kBuild[0] == 'r' ? "sources of 296bbdf (tools\\fa_single\\ref)" : "rfdc_src\\sample (current)", std::thread::hardware_concurrency(), AciSimdName());
	if (!ReadNoise(g_nz, g_nv)) { P("ERROR: noise profile\n"); return 2; }
	std::wstring err;
	if (!g_cal.Load(L"C:\\rx\\calib\\active\\calib_L15-7H40-A5_10MHz_P0_F18.csv", &err) || !g_tgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err)) { P("ERROR: profiles\n"); return 2; }
	g_recs.resize(2);
	g_recs[0].name = "neck"; g_recs[0].path = L"C:\\rx\\recordings\\HILB1\\19.52.13_22-12-2026_L15-7H40-A5-apod out 4545 20 frames comp.bin"; g_recs[0].periodUs = 22200;
	g_recs[1].name = "leeds"; g_recs[1].path = L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin"; g_recs[1].periodUs = 36000;
	for (Rec& r : g_recs)
	{
		if (!ReadRec(r, 400)) { P("ERROR: cannot read %s\n", r.name.c_str()); return 2; }
		if (!LoadOffsets(r.name == "leeds" ? "leeds" : "vivo", r.fr[0].S, r.ox, r.og)) { P("ERROR: row offsets for %s\n", r.name.c_str()); return 2; }
		P("record %-5s: %zu subframes %d x %d, point %d, z0 %.1f mm, %.1f ms apart\n", r.name.c_str(), r.fr.size(), r.fr[0].S, r.fr[0].B, r.fr[0].src, r.fr[0].z0, r.periodUs / 1000);
	}
	if (mode == L"hash") RunHash(out);
	else if (mode == L"table") RunTable(out);
	if (g_rep) fclose(g_rep);
	return 0;
}
