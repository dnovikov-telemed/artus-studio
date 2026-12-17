// Офлайн-проверка вывода ScInterp (TASK_rfdc_own_display.md п.3): ScOwnDisplay::RenderFrame (буфер img_w x img_h, stride (w+3)&~3,
// ядро catrom) на input серий против interim_catrom.bin, записанного программой. Сравнение побитно в области изображения
// (u >= 0 и v >= 0); вне области — отдельно (у нас там 0).
#include "stdafx.h"
#include <initguid.h>
#include "ScInterp.h"
#include "ScDisplay.h"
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
	std::map<std::string, std::string> m; FILE* f = NULL; char line[1024];
	if (_wfopen_s(&f, p.c_str(), L"r") == 0 && f) { while (fgets(line, 1024, f)) { char* e = strchr(line, '='); if (!e) continue; *e = 0; std::string v = e + 1; while (!v.empty() && (v.back() == '\n' || v.back() == '\r')) v.pop_back(); m[line] = v; } fclose(f); }
	return m;
}
static long long NowUs() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return c.QuadPart * 1000000LL / f.QuadPart; }

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	int framesTotal = 0, framesBad = 0;
	for (int a = 1; a < argc; a++)
	{
		std::wstring dir = argv[a];
		long long diffIn = 0, pixIn = 0, outsideNonZeroFile = 0; double msSum = 0, msMax = 0; int nfr = 0;
		std::string w, h, beams, points, dens, depth, layout, aa;
		for (int k = 0; k < 200; k++)
		{
			wchar_t pre[64]; swprintf_s(pre, L"\\dump_%03d_", k);
			std::wstring b = dir + pre;
			auto meta = ReadMeta(b + L"meta.txt");
			if (meta.empty()) break;
			auto in = ReadAll(b + L"input.bin"), cat = ReadAll(b + L"interim_catrom.bin");
			auto mu = ReadAll(b + L"map_u.f32"), mv = ReadAll(b + L"map_v.f32");
			if (in.empty() || cat.empty() || mu.empty() || mv.empty()) { wprintf(L"%s: нет файлов\n", b.c_str()); continue; }
			ScMap m;
			m.width = atoi(meta["map_w"].c_str()); m.height = atoi(meta["map_h"].c_str());
			m.beams = atoi(meta["beams"].c_str()); m.points = atoi(meta["points"].c_str()); m.pitch = atoi(meta["pitch"].c_str());
			m.flipY = atoi(meta["flip_y"].c_str()) != 0;
			m.u.assign((float*)mu.data(), (float*)mu.data() + m.width);
			m.v.assign((float*)mv.data(), (float*)mv.data() + m.height);
			m.axialAA = atoi(meta["axial_aa"].c_str()) != 0;
			m.fillOutside = meta["layout_mode"] == "fit";
			m.layoutMode = m.fillOutside ? 1 : 0;
			m.BuildKernels();
			std::vector<BYTE> out;
			std::wstring why;
			long long t0 = NowUs();
			bool ok = ScOwnDisplay::RenderFrame(in, m, out, SC_K_CATROM, &why);
			double ms = (NowUs() - t0) / 1000.0;
			if (!ok) { wprintf(L"%s: RenderFrame: %s\n", b.c_str(), why.c_str()); framesBad++; continue; }
			const int so = (m.width + 3) & ~3, sf = (int)(cat.size() / m.height);
			long long d = 0, p = 0;
			for (int y = 0; y < m.height; y++)
				for (int x = 0; x < m.width; x++)
				{
					BYTE ours = out[(size_t)y * so + x], ref = cat[(size_t)y * sf + x];
					int yy = m.flipY ? m.height - 1 - y : y;
					bool inside = m.u[x] >= 0 && m.v[yy] >= 0;
					if (inside) { p++; d += ours != ref; }
					else if (ref != 0) outsideNonZeroFile++;
				}
			diffIn += d; pixIn += p; msSum += ms; msMax = (std::max)(msMax, ms); nfr++;
			framesTotal++; if (d) framesBad++;
			w = meta["map_w"]; h = meta["map_h"]; beams = meta["beams"]; points = meta["points"]; dens = meta["line_density_text"]; depth = meta["depth_mm"]; layout = meta["layout_mode"]; aa = meta["axial_aa"];
		}
		wprintf(L"%s: кадров %d, %Sx%S, %S, глубина %S мм, лучей %S, точек %S, раскладка %S, axial_aa=%S | пикселей в изображении %lld, отличий %lld; вне изображения ненулевых в файле %lld | RenderFrame catrom: среднее %.2f мс, макс %.2f мс\n",
			dir.c_str(), nfr, w.c_str(), h.c_str(), dens.c_str(), depth.c_str(), beams.c_str(), points.c_str(), layout.c_str(), aa.c_str(), pixIn, diffIn, outsideNonZeroFile, nfr ? msSum / nfr : 0, msMax);
	}
	wprintf(L"ИТОГ: кадров %d, кадров с отличиями %d\n", framesTotal, framesBad);
	return framesBad;
}