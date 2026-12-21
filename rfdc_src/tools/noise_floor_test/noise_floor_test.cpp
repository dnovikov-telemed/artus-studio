// noise_floor_test.cpp (21.12.2026, TASK_artus_studio_aci_noise_floor.md) - offline check of the P_cal noise floor, no device.
//   1) active-set path as ArtUs Studio: LoadIndex + Choose(10 MHz, High, F18, P0) + Blend + FindNoise + NoiseFloor(10 dB)
//      against the Python reference P_use_m10.csv (aci_chain.noise_floor); start depth;
//   2) floor after the focus / power interpolation (F15.5, P-5: 4 profiles) - start depth, P_use >= N + margin everywhere;
//   3) margin 0: profile unchanged bit for bit (old vectors are not affected);
//   4) frame through AciChain with P_use against test_vectors_noise_floor.json (aci_chain.render with noise / noise_margin_db): max |dgray| <= 1;
//   5) FindNoise: nearest frequency (11.4 MHz -> 10 MHz file), unknown density -> no floor.
#include "AciChain.h"
#include "ScCalibMath.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include <windows.h>

static std::vector<char> ReadAll(const std::wstring& f)
{
	std::vector<char> d; FILE* fp = nullptr;
	if (_wfopen_s(&fp, f.c_str(), L"rb") || !fp) return d;
	fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
	d.resize(n); fread(d.data(), 1, n, fp); fclose(fp); return d;
}
static std::string N8(const std::wstring& w) { std::string s; for (wchar_t c : w) s += c < 128 ? (char)c : '?'; return s; }

int wmain(int argc, wchar_t** argv)
{
	SetConsoleOutputCP(CP_UTF8);
	const std::wstring setDir = argc > 1 ? argv[1] : L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_183300";
	const std::wstring vdir = argc > 2 ? argv[2] : L"C:\\rx\\aci_chain";
	int fails = 0;
	std::wstring err;
	auto check = [&](bool ok, const char* what) { printf("%s: %s\n", what, ok ? "OK" : "FAILED"); if (!ok) fails++; };

	ScCal::SetInfo s;
	if (!ScCal::LoadIndex(setDir, s, &err)) { printf("ERROR: %s\n", N8(err).c_str()); return 2; }
	// 1) exact point
	ScCal::Pick pk;
	ScCal::Choose(s, 10000000, L"High", 18, 0, pk);
	AciProfile cal;
	if (!ScCal::Blend(pk, cal, &err)) { printf("ERROR Blend: %s\n", N8(err).c_str()); return 2; }
	printf("pick: %s\n", N8(ScCal::PickStr(pk)).c_str());
	std::wstring np, nn;
	const bool fn = ScCal::FindNoise(setDir, 10000000, L"High", np, nn);
	printf("noise: %s (%s)\n", N8(np).c_str(), N8(nn).c_str());
	check(fn && nn.empty(), "1a FindNoise 10 MHz High exact");
	AciProfile noise; noise.Load(np, &err);
	const AciProfile cal0 = cal;
	AciProfile use = cal; double from = -1;
	const int raised = ScCal::NoiseFloor(use, noise, 10.0, from);
	printf("margin 10 dB: raised %d samples, floor from %.2f mm\n", raised, from);
	AciProfile ref; ref.Load(vdir + L"\\test_vectors_noise_floor\\P_use_m10.csv", &err);
	double mx = 0; bool sameZ = ref.z.size() == use.z.size();
	for (size_t k = 0; sameZ && k < use.z.size(); k++) { if (std::fabs(ref.z[k] - use.z[k]) > 1e-9) sameZ = false; mx = (std::max)(mx, std::fabs(ref.v[k] - use.v[k])); }
	printf("C++ P_use vs Python P_use_m10.csv: %zu samples, max |diff| %.2e dB\n", use.z.size(), mx);
	check(sameZ && mx < 1e-5, "1b P_use = Python");
	check(from >= 37.0 && from <= 38.0, "1c floor start 37..38 mm");
	printf("\n| z, mm | P_cal | N | P_use | P_use - P_cal |\n|---|---|---|---|---|\n");
	for (int z = 30; z <= 50; z++) printf("| %d | %.2f | %.2f | %.2f | %.2f |\n", z, cal0.At(z), noise.At(z), use.At(z), use.At(z) - cal0.At(z));
	printf("\n");

	// 2) interpolated point (floor after Blend)
	{
		ScCal::Pick p2; ScCal::Choose(s, 10000000, L"High", 15.5, -5, p2);
		AciProfile b2; ScCal::Blend(p2, b2, &err);
		AciProfile u2 = b2; double f2 = -1;
		const int r2 = ScCal::NoiseFloor(u2, noise, 10.0, f2);
		bool ge = true, keep = true;
		for (size_t k = 0; k < u2.z.size(); k++)
		{
			const double fl = noise.At(u2.z[k]) + 10.0;
			if (u2.v[k] < fl - 1e-12) ge = false;
			if (b2.v[k] >= fl && u2.v[k] != b2.v[k]) keep = false;
		}
		printf("interpolated (F15.5, P-5): %s; raised %d, floor from %.2f mm\n", N8(ScCal::PickStr(p2)).c_str(), r2, f2);
		check(p2.w.size() == 4 && ge && keep && r2 > 0, "2 floor after Blend (P_use >= N + 10, P_cal kept above it)");
	}
	// 3) margin 0
	{
		AciProfile u0 = cal; double f0 = 0;
		const int r0 = ScCal::NoiseFloor(u0, noise, 0.0, f0);
		check(r0 == 0 && f0 == -1 && u0.v == cal0.v && u0.z == cal0.z, "3 margin 0: profile unchanged bit for bit");
	}
	// 5) FindNoise
	{
		std::wstring p5, n5;
		const bool a = ScCal::FindNoise(setDir, 11430000, L"High", p5, n5);
		printf("11.43 MHz High -> %s (%s)\n", N8(p5).c_str(), N8(n5).c_str());
		std::wstring p6, n6;
		const bool b = ScCal::FindNoise(setDir, 10000000, L"Low", p6, n6);
		printf("10 MHz Low -> %s (%s)\n", b ? N8(p6).c_str() : "-", N8(n6).c_str());
		check(a && p5 == np && !n5.empty() && !b, "5 FindNoise: nearest frequency, missing density -> no floor");
	}

	// 4) frames against Python
	auto js = ReadAll(vdir + L"\\test_vectors_noise_floor.json");
	const std::string j(js.begin(), js.end());
	if (j.empty()) { printf("ERROR: no test_vectors_noise_floor.json\n"); return 2; }
	AciProfile tgt;
	if (!tgt.Load(vdir + L"\\target_reference_F8-11.csv", &err)) { printf("ERROR target\n"); return 2; }
	const int L = 2075, R = 384;
	auto bi = ReadAll(vdir + L"\\test_vectors_noise_floor\\frame0_I.i16"), bq = ReadAll(vdir + L"\\test_vectors_noise_floor\\frame0_Q.i16");
	if (bi.size() != (size_t)L * R * 2 || bq.size() != bi.size()) { printf("ERROR: frame size\n"); return 2; }
	AciInput in; in.I = (const int16_t*)bi.data(); in.Q = (const int16_t*)bq.data(); in.beamStride = 1; in.sampleStride = R; in.L = L; in.R = R; in.dzMm = 0.01925; in.dxMm = 0.1;
	printf("\n| vector | G | DR | margin, dB | floor from, mm | pixels | exact | |d|=1 | |d|>1 | max |d| | result |\n|---|---|---|---|---|---|---|---|---|---|---|\n");
	size_t p = j.find("\"outputs\"");
	while (p != std::string::npos)
	{
		const size_t f = j.find("\"file\"", p); if (f == std::string::npos) break;
		const size_t e = j.find('}', f);
		const std::string o = j.substr(f, e - f);
		size_t a = o.find('"', o.find(':') + 1) + 1;
		std::string file = o.substr(a, o.find('"', a) - a);
		auto num = [&](const char* k, double def) { size_t q = o.find(k); if (q == std::string::npos) return def; q = o.find(':', q); return atof(o.c_str() + q + 1); };
		const double g = num("\"gain\"", 46), dr = num("\"dr\"", 60), m = num("\"noise_margin_db\"", 0);
		AciProfile u = cal; double fr = -1;
		ScCal::NoiseFloor(u, noise, m, fr);
		AciChain ch; ch.SetProfiles(u, tgt); ch.SetThreads(2);
		AciParams pa; pa.gain = g; pa.dr = dr; pa.c.samplePitchMm = 0.0641025641;
		std::vector<uint8_t> out; int nz = 0, nx = 0; std::wstring why;
		for (auto& c : file) if (c == '/') c = '\\';
		auto rf = ReadAll(vdir + L"\\" + std::wstring(file.begin(), file.end()));
		if (!ch.Render(in, pa, out, nz, nx, nullptr, &why) || rf.size() != out.size()) { printf("| %s | render / size mismatch |\n", file.c_str()); fails++; p = e; continue; }
		long long eq = 0, d1 = 0, db = 0; int md = 0;
		for (size_t i = 0; i < out.size(); i++) { const int d = abs((int)out[i] - (int)(uint8_t)rf[i]); if (!d) eq++; else if (d == 1) d1++; else db++; md = (std::max)(md, d); }
		const bool ok = md <= 1;
		if (!ok) fails++;
		char fs[32]; if (fr >= 0) sprintf_s(fs, "%.2f", fr); else strcpy_s(fs, "-");
		printf("| %s | %g | %g | %g | %s | %zu | %lld (%.3f %%) | %lld | %lld | %d | %s |\n", file.c_str(), g, dr, m, fs, out.size(), eq, 100.0 * eq / out.size(), d1, db, md, ok ? "OK" : "FAILED");
		p = e;
	}
	printf("\nRESULT: %s (failures %d)\n", fails ? "FAILED" : "ALL CHECKS PASSED", fails);
	return fails ? 1 : 0;
}
