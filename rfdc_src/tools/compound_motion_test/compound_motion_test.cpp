// compound_motion_test.cpp - offline checks of the AciCompound motion gate (C:\rx\tasks\...\TASK_artus_studio_compound_motion_gate.md, section 3).
// 22.12 (TASK_artus_studio_compound_gate_fill.md): 1) with the new defaults (gate_fill 1, 4 mm, gate_edge_mm 2) vs test_vectors_compound_gate_fill;
//   2) gate_fill 0, gate_edge_mm 0 vs the b652378 vectors (test_vectors_compound_motion); 3) time <= 2.5 ms.
// compound_motion_test.exe <out dir>
//  1) C++ vs Python reference (C:\rx\aci_chain\compound_motion.py, vectors C:\rx\aci_chain\test_vectors_compound_motion):
//     rolling buffer from subframe 0, outputs after subframes 5, 8, 11 of the rest (COMP1 a10, Leeds) and in vivo (COMP1 20.01.41) recordings:
//     max |dL| <= 0.05 dB, max |dm| <= 0.01.
//  2) motion_gate = 0: output = compound without the gate (Python L_compound) max |dL| <= 0.01 dB; and = old AciCompound path (gate on, m = 0 where
//     it is 0: equal bitwise there).
//  3) time of the gate per subframe on 2595 x 384 (4 threads): (Add with gate) - (Add without gate) <= 2 ms mean.
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include "AciCompound.h"

static FILE* g_rep = nullptr;
static int g_fail = 0;
static void P(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); if (g_rep) { va_start(a, f); vfprintf(g_rep, f, a); va_end(a); fflush(g_rep); } }
static void Check(bool ok, const char* what) { P("   -> %s: %s\n", what, ok ? "OK" : "FAILED"); if (!ok) g_fail++; }

struct Rf5Frame { int L = 0, R = 0; std::vector<int> pos; std::vector<int16_t> iq; std::vector<double> bx; };
static bool ReadRf5(const wchar_t* fn, std::vector<Rf5Frame>& out, int maxFrames)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn, L"rb") || !f) return false;
	char tag[6]; if (fread(tag, 1, 6, f) != 6 || memcmp(tag, "RF0005", 6)) { fclose(f); return false; }
	while ((int)out.size() < maxFrames)
	{
		int A[13]; if (fread(A, 4, 13, f) != 13) break;
		const int L = A[7], R = A[8], bits = A[10], src = A[4], Pp = (std::max)(1, A[12]);
		if (bits != 16 && bits != 32) break;
		Rf5Frame fr; fr.L = L; fr.R = R; fr.pos.resize(3 * R);
		if (fread(fr.pos.data(), 4, 3 * R, f) != (size_t)(3 * R)) break;
		std::vector<uint32_t> ts((size_t)R * Pp); if (fread(ts.data(), 4, ts.size(), f) != ts.size()) break;
		const size_t npl = (size_t)L * Pp * R, n = npl * (src == 4 ? 2 : 1);
		std::vector<int16_t> x(n); if (fread(x.data(), 2, n, f) != n) break;
		if (src != 4 || Pp != 1) { fclose(f); return false; }
		fr.iq.swap(x);
		fr.bx.resize(R);
		for (int j = 0; j < R; j++) fr.bx[j] = fr.pos[3 * j] / 10.0 / 100.0;     // as rf5.py + compound.py: beam_x_um / 100
		out.push_back(std::move(fr));
	}
	fclose(f);
	return !out.empty();
}
static AciCompSub SubOf(const Rf5Frame& fr, double dz)
{
	AciCompSub s;
	const size_t npl = (size_t)fr.L * fr.R;
	s.I = fr.iq.data(); s.Q = fr.iq.data() + npl; s.beamStride = fr.L; s.sampleStride = 1; s.S = fr.L; s.B = fr.R; s.dzMm = dz;
	s.x0Mm = fr.pos[0] / 1000.0; s.xStepMm = (fr.pos[3 * (fr.R - 1)] - fr.pos[0]) / 1000.0 / (fr.R - 1); s.z0Mm = 0;
	s.angleRad = fr.pos[2] / 1e6;
	s.beamX = fr.bx.data();
	return s;
}
template <class T> static bool ReadAll(const std::wstring& fn, std::vector<T>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"rb") || !f) return false;
	fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
	v.resize(n / sizeof(T)); const bool ok = fread(v.data(), sizeof(T), v.size(), f) == v.size(); fclose(f); return ok;
}
static bool ReadNoise(const wchar_t* fn, std::vector<double>& z, std::vector<double>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn, L"r") || !f) return false;
	char ln[512];
	while (fgets(ln, sizeof ln, f))
	{
		if (ln[0] == '#' || ln[0] == 'z') continue;
		double a, b; if (sscanf_s(ln, "%lf,%lf", &a, &b) == 2) { z.push_back(a); v.push_back(b); }
	}
	fclose(f);
	return z.size() >= 2;
}
static double NowMs() { LARGE_INTEGER t, q; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&q); return t.QuadPart * 1000.0 / q.QuadPart; }

int wmain(int argc, wchar_t** argv)
{
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\compound_motion";
	CreateDirectoryW(out.c_str(), NULL);
	_wfopen_s(&g_rep, (out + L"\\compound_motion_test.txt").c_str(), L"w");
	P("compound_motion_test - offline checks of the AciCompound motion gate (TASK_artus_studio_compound_motion_gate.md, section 3; 22.12 TASK_artus_studio_compound_gate_fill.md)\n\n");
	const wchar_t* noiseFile = L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\noise_L15-7H40-A5_10MHz_High.csv";
	std::vector<double> nz, nv;
	if (!ReadNoise(noiseFile, nz, nv)) { P("ERROR: cannot read the noise profile %ls\n", noiseFile); return 2; }
	const double dz = 0.01925;
	struct Rec { const char* name; const wchar_t* path; } recs[2] = {
		{ "rest", L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin" },
		{ "vivo", L"C:\\rx\\recordings\\COMP1\\20.01.41_21-12-2026_L15-7H40-A5.bin" } };
	const int idx[3] = { 5, 8, 11 };
	AciCompParams cpNew;  // defaults: gate on, block 2 mm, c 0.90 / 0.60, release 3 cycles, snr 16 dB, 22.12 fill 1, fill 4 mm, edge 2 mm = compound_motion.py DEFAULTS
	AciCompParams cpOld = cpNew; cpOld.gateFill = false; cpOld.gateEdgeMm = 0;   // = b652378 (DEFAULTS_B652378)
	std::vector<Rf5Frame> vivoFr;
	for (int pass = 0; pass < 2; pass++)
	{
	const AciCompParams& cp = pass == 0 ? cpNew : cpOld;
	const std::wstring vec = pass == 0 ? L"C:\\rx\\aci_chain\\test_vectors_compound_gate_fill\\" : L"C:\\rx\\aci_chain\\test_vectors_compound_motion\\";
	P("%s parameters: motion_gate %d, block %g mm, c_hi %g, c_lo %g, release %g cycles, snr %g dB, gate_fill %d, gate_fill_mm %g, gate_edge_mm %g; noise %ls (%d points); vectors %ls\n",
		pass == 0 ? "1)" : "\n2)", cp.gate ? 1 : 0, cp.gateBlockMm, cp.gateCHi, cp.gateCLo, cp.gateReleaseCycles, cp.gateSnrDb, cp.gateFill ? 1 : 0, cp.gateFillMm, cp.gateEdgeMm,
		noiseFile, (int)nz.size(), vec.c_str());
	P("   C++ vs Python (compound_motion.py%s), outputs after subframes 5, 8, 11 (rolling buffer from subframe 0, 36 ms apart)\n",
		pass == 0 ? ", new defaults" : " with fill=0, edge_mm=0: the b652378 vectors");
	for (const Rec& r : recs)
	{
		std::vector<Rf5Frame> fr;
		if (!ReadRf5(r.path, fr, 12) || fr.size() < 12) { P("ERROR: cannot read 12 frames of %ls\n", r.path); g_fail++; continue; }
		const int S = fr[0].L, B = fr[0].R;
		AciCompound c; c.SetThreads(4); c.Configure(cp, 10e6, 0.5f, 0.0f); c.SetNoise(nz, nv);
		AciCompParams cp0 = cp; cp0.gate = false;
		AciCompound c0; c0.SetThreads(4); c0.Configure(cp0, 10e6, 0.5f, 0.0f); c0.SetNoise(nz, nv);
		std::vector<float> L, L0, mpix; std::wstring why;
		c.SetPixelMapOut(&mpix);
		int q = 0;
		for (int k = 0; k < 12; k++)
		{
			const int res = c.Add(SubOf(fr[k], dz), 36000LL * k, L, nullptr, &why);
			const int res0 = c0.Add(SubOf(fr[k], dz), 36000LL * k, L0, nullptr, &why);
			if (q < 3 && k == idx[q])
			{
				q++;
				char base[32]; sprintf_s(base, "%s_%02d", r.name, k);
				const std::wstring wb(base, base + strlen(base));
				std::vector<float> Lr, mr, Lc;
				const bool rd = ReadAll(vec + L"Lout_" + wb + L".f32", Lr) && ReadAll(vec + L"m_" + wb + L".f32", mr) && ReadAll(vec + L"Lcomp_" + wb + L".f32", Lc);
				if (res != 1 || res0 != 1 || !rd || Lr.size() != L.size() || mr.size() != mpix.size() || Lc.size() != L0.size())
				{ P("   %s subframe %d: ERROR (result %d / %d, vectors %s, %ls)\n", r.name, k, res, res0, rd ? "read" : "NOT read", why.c_str()); g_fail++; continue; }
				double dl = 0, dm = 0, dl0 = 0, mmean = 0, mpy = 0; size_t at = 0; long long same = 0, zero = 0;
				for (size_t t = 0; t < L.size(); t++)
				{
					const double d = fabs((double)L[t] - Lr[t]); if (d > dl) { dl = d; at = t; }
					dm = (std::max)(dm, fabs((double)mpix[t] - mr[t]));
					dl0 = (std::max)(dl0, fabs((double)L0[t] - Lc[t]));
					mmean += mpix[t]; mpy += mr[t];
					if (mpix[t] == 0.0f) { zero++; if (L[t] == L0[t]) same++; }
				}
				mmean /= L.size(); mpy /= L.size();
				P("   %s subframe %2d (%+.0f deg): max |dL| C++ - Python %.5f dB (row %zu, beam %zu); max |dm| %.5f; mean m C++ %.4f / Python %.4f; gate %.2f ms, noise blocks %d / %d (median fill %d);\n"
					"      gate off: max |dL| vs Python L_compound %.5f dB; where m = 0 (%lld px) gate on == gate off bitwise: %lld px\n",
					r.name, k, fr[k].pos[2] / 1e6 * 57.29577951, dl, at / B, at % B, dm, mmean, mpy, c.GateMs(), c.GateNoiseBlocks(), c.GateBlocks(), c.GateFillMedianBlocks(), dl0, zero, same);
				Check(dl <= 0.05 && dm <= 0.01, "C++ = Python: max |dL| <= 0.05 dB, max |dm| <= 0.01");
				Check(dl0 <= 0.01 && same == zero, "gate off = compound without the gate (<= 0.01 dB); m = 0 -> the same output bitwise");
			}
		}
		(void)S;
		if (!strcmp(r.name, "vivo") && vivoFr.empty()) vivoFr.swap(fr);
	}
	}
	// 3) timing on the in vivo frames (the gate works there): one output with gate - without gate
	P("\n3) time of the gate (new defaults: fill + edge), 2595 x 384, 4 threads, in vivo subframes (cyclic 3..11), 300 outputs each\n");
	const AciCompParams& cp = cpNew;
	if (vivoFr.size() >= 12)
	{
		double meanOn = 0, meanOff = 0, gms = 0, gmx = 0, mxOn = 0;
		for (int mode = 0; mode < 2; mode++)
		{
			AciCompParams pp = cp; pp.gate = mode == 0;
			AciCompound c; c.SetThreads(4); c.Configure(pp, 10e6, 0.5f, 0.0f); c.SetNoise(nz, nv);
			std::vector<float> L; std::wstring why;
			for (int k = 0; k < 6; k++) c.Add(SubOf(vivoFr[k], dz), 36000LL * k, L, nullptr, &why);
			double sum = 0, mx = 0;
			const int N = 300;
			for (int k = 0; k < N; k++)
			{
				const int f = 3 + (k % 9);
				const double t0 = NowMs();
				c.Add(SubOf(vivoFr[f], dz), 36000LL * (k + 6), L, nullptr, &why);
				const double t = NowMs() - t0; sum += t; mx = (std::max)(mx, t);
				if (mode == 0) { gms += c.GateMs(); gmx = (std::max)(gmx, c.GateMs()); }
			}
			if (mode == 0) { meanOn = sum / N; mxOn = mx; gms /= N; }
			else meanOff = sum / N;
			P("   gate %s: one output mean %.2f ms, max %.2f ms%s\n", mode == 0 ? "on " : "off", sum / N, mx, mode == 0 ? "" : "");
			if (mode == 0) P("   gate part in Add (L + block correlation + map): mean %.2f ms, max %.2f ms; gate active %s\n", gms, gmx, c.GateActive() ? "yes" : "NO");
		}
		P("   gate cost per subframe = (with) - (without) = %.2f ms\n", meanOn - meanOff);
		Check(meanOn - meanOff <= 2.5, "motion gate (with fill and edge) <= 2.5 ms per subframe");
	}
	else { P("   ERROR: no in vivo frames\n"); g_fail++; }
	P("\nRESULT: %s (failures %d)\n", g_fail ? "FAILED" : "ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
