// Офлайн-проверка ScInterp (TASK_scinterp_layout_kernels.md п.5): новый RenderK на input старой серии
// против interim_bilinear / interim_lanczos3, записанных прежней сборкой.
#include "stdafx.h"
#include <initguid.h>
#include "ScInterp.h"
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <io.h>
#include <fcntl.h>

static std::vector<BYTE> ReadAll(const std::wstring& p)
{
	std::vector<BYTE> v; FILE* f = NULL;
	if (_wfopen_s(&f, p.c_str(), L"rb") == 0 && f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); v.resize(n); fread(v.data(), 1, n, f); fclose(f); }
	return v;
}
static std::map<std::string, std::string> ReadMeta(const std::wstring& p)
{
	std::map<std::string, std::string> m; FILE* f = NULL; char line[512];
	if (_wfopen_s(&f, p.c_str(), L"r") == 0 && f) { while (fgets(line, 512, f)) { char* e = strchr(line, '='); if (!e) continue; *e = 0; std::string v = e + 1; while (!v.empty() && (v.back() == '\n' || v.back() == '\r')) v.pop_back(); m[line] = v; } fclose(f); }
	return m;
}
static long long NowUs() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return c.QuadPart * 1000000LL / f.QuadPart; }

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	int totalFail = 0;
	for (int a = 1; a < argc; a++)
	{
		std::wstring dir = argv[a];
		for (int k = 0; k < 20; k += 19)    // кадры 0 и 19
		{
			wchar_t pre[64]; swprintf_s(pre, L"\\dump_%03d_", k);
			std::wstring b = dir + pre;
			auto meta = ReadMeta(b + L"meta.txt");
			auto in = ReadAll(b + L"input.bin"), nat = ReadAll(b + L"interim_native.bin");
			auto bil = ReadAll(b + L"interim_bilinear.bin"), lan = ReadAll(b + L"interim_lanczos3.bin");
			auto mu = ReadAll(b + L"map_u.f32"), mv = ReadAll(b + L"map_v.f32");
			if (in.empty() || nat.empty() || bil.empty() || lan.empty() || mu.empty() || mv.empty()) { wprintf(L"%s: нет файлов\n", b.c_str()); continue; }
			ScMap m;
			m.width = atoi(meta["map_w"].c_str()); m.height = atoi(meta["map_h"].c_str());
			m.beams = atoi(meta["beams"].c_str()); m.points = atoi(meta["points"].c_str()); m.pitch = atoi(meta["pitch"].c_str());
			m.flipY = atoi(meta["flip_y"].c_str()) != 0;
			m.u.assign((float*)mu.data(), (float*)mu.data() + m.width);
			m.v.assign((float*)mv.data(), (float*)mv.data() + m.height);
			m.axialAA = false;
			m.BuildKernels();
			std::vector<BYTE> o1 = nat, o3 = nat;
			ScInterpCallback::RenderK(in, m, o1.data(), (LONG)nat.size(), SC_K_BILINEAR);
			ScInterpCallback::RenderK(in, m, o3.data(), (LONG)nat.size(), SC_K_LANCZOS3);
			size_t d1 = 0, d3 = 0;
			for (size_t i = 0; i < nat.size(); i++) { d1 += o1[i] != bil[i]; d3 += o3[i] != lan[i]; }
			// все ядра + axial_aa=1: время и сумма весов
			double ms[4]; std::vector<BYTE> t = nat;
			for (int kk = 0; kk < 4; kk++) { t = nat; long long t0 = NowUs(); ScInterpCallback::RenderK(in, m, t.data(), (LONG)nat.size(), (ScKernel)kk); ms[kk] = (NowUs() - t0) / 1000.0; }
			ScMap ma = m; ma.axialAA = true; ma.BuildKernels();
			std::vector<BYTE> oa = nat; long long ta = NowUs();
			ScInterpCallback::RenderK(in, ma, oa.data(), (LONG)nat.size(), SC_K_LANCZOS3); double msa = (NowUs() - ta) / 1000.0;
			size_t da = 0; for (size_t i = 0; i < nat.size(); i++) da += oa[i] != lan[i];
			wprintf(L"%s: %dx%d, лучей %d, точек %d | axial_aa=0: F6 отличий %zu, F7 Ланцош3 отличий %zu из %zu | max|Σw−1|=%.2g | "
				L"мс: bil %.2f catrom %.2f l2 %.2f l3 %.2f | axial_aa=1: рядов с усреднением %d, Σw err %.2g, l3 %.2f мс, отличий от старого l3 %zu\n",
				b.c_str(), m.width, m.height, m.beams, m.points, d1, d3, nat.size(), m.maxWeightSumErr,
				ms[0], ms[1], ms[2], ms[3], ma.axialAArows, ma.maxWeightSumErr, msa, da);
			if (d1 || d3) totalFail++;
		}
	}
	wprintf(L"ИТОГ: кадров с отличиями (axial_aa=0) = %d\n", totalFail);
	return totalFail;
}
