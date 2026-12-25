// 25.12 (TASK_artus_studio_noise.md, item 2): ScCal::NoiseBandFix / NoiseFloor (C++) = aci_chain/noise_band.py (Python)
// on every calib_*.csv of the set 20261221_192213: C:\rx\results\noise\noise_band_vectors.csv (z, P_cal, N, T, P_use_old, P_use_new, %.6f)
// noise_band_test.exe -> max |C++ - Python| for old (noise_band_fix=0) and new (noise_band_fix=1); limit 2e-5 dB (6 digits in the csv)
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include "AciChain.h"
#include "ScCalibMath.h"

static const wchar_t* kSet = L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213";
static const wchar_t* kTgt = L"C:\\rx\\aci_chain\\target_reference_F8-11.csv";
static const char* kVec = "C:\\rx\\results\\noise\\noise_band_vectors.csv";

struct Row { double z, pc, n, t, old, nw; };

int main()
{
	FILE* f = nullptr;
	if (fopen_s(&f, kVec, "r") || !f) { printf("ERROR: no %s (run py aci_chain\\noise_band.py)\n", kVec); return 2; }
	std::map<std::string, std::vector<Row>> vec;
	std::vector<std::string> order;
	char ln[512];
	while (fgets(ln, sizeof ln, f))
	{
		if (ln[0] == '#') continue;
		char name[200]; Row r;
		if (sscanf_s(ln, "%199[^,],%lf,%lf,%lf,%lf,%lf,%lf", name, (unsigned)sizeof name, &r.z, &r.pc, &r.n, &r.t, &r.old, &r.nw) != 7) continue;
		if (!vec.count(name)) order.push_back(name);
		vec[name].push_back(r);
	}
	fclose(f);
	AciProfile tgt; std::wstring err;
	if (!tgt.Load(kTgt, &err)) { printf("ERROR: target %ls\n", err.c_str()); return 2; }
	double mo = 0, mn = 0; int bad = 0, files = 0, changed = 0;
	for (auto& name : order)
	{
		std::wstring wn(name.begin(), name.end());
		AciProfile cal;
		if (!cal.Load(std::wstring(kSet) + L"\\" + wn, &err)) { printf("ERROR: %s: %ls\n", name.c_str(), err.c_str()); bad++; continue; }
		// noise_<probe>_<MHz>MHz_<density>.csv from calib_<probe>_<MHz>MHz_P.._F.._<density>.csv
		const size_t m = wn.find(L"MHz_"), d = wn.find_last_of(L'_');
		const std::wstring nf = std::wstring(kSet) + L"\\noise_" + wn.substr(6, m + 4 - 6) + wn.substr(d + 1);
		AciProfile noise;
		if (!noise.Load(nf, &err)) { printf("ERROR: %ls: %ls\n", nf.c_str(), err.c_str()); bad++; continue; }
		AciProfile a = cal, b = cal; double s0, s1;
		ScCal::NoiseFloor(a, noise, 10.0, s0);
		changed += ScCal::NoiseBandFix(b, noise, tgt, 10.0, s1);
		const auto& rs = vec[name];
		if (rs.size() != cal.z.size()) { printf("ERROR: %s: %zu rows in the csv, %zu nodes in the profile\n", name.c_str(), rs.size(), cal.z.size()); bad++; continue; }
		double fo = 0, fn = 0;
		for (size_t k = 0; k < rs.size(); k++)
		{
			fo = (std::max)(fo, std::fabs(a.v[k] - rs[k].old));
			fn = (std::max)(fn, std::fabs(b.v[k] - rs[k].nw));
		}
		mo = (std::max)(mo, fo); mn = (std::max)(mn, fn); files++;
		if (fo > 2e-5 || fn > 2e-5) { printf("DIFF %s: old %.3g new %.3g dB\n", name.c_str(), fo, fn); bad++; }
	}
	printf("noise_band_test: %d profiles, max |C++ - Python| old (noise_band_fix=0) %.3g dB, new (noise_band_fix=1) %.3g dB, changed samples %d; %s\n",
		files, mo, mn, changed, bad ? "FAILED" : "ALL OK");
	return bad ? 1 : 0;
}
