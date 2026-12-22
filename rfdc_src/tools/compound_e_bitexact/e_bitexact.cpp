// e_bitexact.cpp - 22.12e (TASK_artus_studio_pc_hilbert.md, section 5 "point 4: output bit for bit as in 7358925"):
// AciCompound::Add of the current sources (= Intake + Output) against 7358925 (tools\compound_load\old, test delay 0).
// Built twice by b.bat (old / new); both write the FNV-1a 64 hash of every output L (float32), n and the pixel map m for
// two COMP1 recordings x 20 subframes and the rules of the Compound tab: mean + newest, pyramid_db + center (ini default),
// sdk_pyramid, pyramid_db + motion compensation, mean + center + gate_max 0.6; b.bat compares the two text files with fc.
// e_bitexact.exe <out file>
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include "AciCompound.h"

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
		for (int j = 0; j < R; j++) fr.bx[j] = fr.pos[3 * j] / 10.0 / 100.0;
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
static unsigned long long Fnv(const void* p, size_t n)
{
	unsigned long long h = 1469598103934665603ULL; const unsigned char* b = (const unsigned char*)p;
	for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ULL; }
	return h;
}

int wmain(int argc, wchar_t** argv)
{
	if (argc < 2) { printf("usage: e_bitexact.exe <out file>\n"); return 2; }
	std::vector<double> nz, nv;
	if (!ReadNoise(L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\noise_L15-7H40-A5_10MHz_High.csv", nz, nv)) { printf("ERROR: noise\n"); return 2; }
	FILE* o = nullptr; if (_wfopen_s(&o, argv[1], L"w") || !o) { printf("ERROR: cannot write %ls\n", argv[1]); return 2; }
	const double dz = 0.01925;
	const wchar_t* recs[2] = { L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin",
		L"C:\\rx\\recordings\\COMP1\\20.01.41_21-12-2026_L15-7H40-A5.bin" };
	// row offsets for the pyramid rules: a smooth made-up profile (the same in both builds)
	long long outputs = 0;
	for (const wchar_t* rp : recs)
	{
		std::vector<Rf5Frame> fr;
		if (!ReadRf5(rp, fr, 20) || fr.size() < 20) { printf("ERROR: cannot read 20 frames of %ls\n", rp); fclose(o); return 2; }
		const int S = fr[0].L;
		std::vector<double> offX(S), offG(S);
		for (int i = 0; i < S; i++) { const double z = i * dz; offX[i] = -45.0 + 0.3 * z; offG[i] = offX[i] + 2.0 + 0.1 * z; }
		for (int v = 0; v < 5; v++)
		{
			AciCompParams cp;
			if (v == 1) { cp.rule = ACI_RULE_PYRAMID_DB; cp.gateTarget = ACI_GT_CENTER; }
			if (v == 2) { cp.rule = ACI_RULE_SDK_PYRAMID; }
			if (v == 3) { cp.rule = ACI_RULE_PYRAMID_DB; cp.gateTarget = ACI_GT_CENTER; cp.motionComp = true; }
			if (v == 4) { cp.rule = ACI_RULE_MEAN; cp.gateTarget = ACI_GT_CENTER; cp.gateMax = 0.6; }
			AciCompound c; c.SetThreads(4); c.Configure(cp, 10e6, 0.5f, 0.0f); c.SetNoise(nz, nv);
			c.SetRowOffsets(offX, offG, 66.0);
			std::vector<float> L, m; std::vector<uint8_t> n; std::wstring why;
			c.SetPixelMapOut(&m);
			for (int k = 0; k < 20; k++)
			{
				const int res = c.Add(SubOf(fr[k], dz), 36000LL * k, L, &n, &why);
				if (res != 1) { fprintf(o, "rec %d var %d sub %2d result %d\n", rp == recs[0] ? 0 : 1, v, k, res); continue; }
				const unsigned long long hL = Fnv(L.data(), L.size() * 4), hn = Fnv(n.data(), n.size()), hm = cp.gate ? Fnv(m.data(), m.size() * 4) : 0;
				fprintf(o, "rec %d var %d sub %2d result 1 px %zu L %016llx n %016llx m %016llx\n", rp == recs[0] ? 0 : 1, v, k, L.size(), hL, hn, hm);
				outputs++;
			}
		}
	}
	fclose(o);
	printf("outputs %lld -> %ls\n", outputs, argv[1]);
	return 0;
}
