// fa_eval.cpp — офлайн-оценка FA «успокаивателя» (BUGS_artus_studio.md п.4а): дрожь в покое и отставание (смаз) при движении.
// Тот же FrameAvg.cpp (простой режим). Для каждой пары τ x T и каждого шага сценария (events.json):
//   дрожь: среднее |y(t) − y(t−n)| (n = round(частота сбора / 60), т.е. как на выводе 60 к/с) на выходе и то же для входа; вход/выход;
//   отставание: для кадров шагов с движением — задержка d (0..500 мс), при которой корр(y(t), x(t−d)) максимальна; медиана в мс;
//               плюс корреляция выхода с текущим входом (d = 0).
// fa_eval.exe <REC-…> <шаг лучей мм> <dz мм> <out.csv>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>
#include <deque>
#include <algorithm>
#include <io.h>
#include <fcntl.h>
#include "FrameAvg.h"

#pragma pack(push, 1)
struct FrmHdr { UINT32 magic, index; INT64 tUs; UINT32 callNo; UINT16 beams, points, pitch, bits; UINT32 nbytes; };
#pragma pack(pop)

static std::string ReadText(const std::wstring& p)
{
	std::string s; FILE* f = NULL;
	if (_wfopen_s(&f, p.c_str(), L"rb") == 0 && f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); s.resize(n); fread(&s[0], 1, n, f); fclose(f); }
	return s;
}
static std::wstring FromUtf8(const std::string& s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
	std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w;
}
struct Ev { double t; std::wstring text; };
static std::vector<Ev> ReadEvents(const std::wstring& rec)
{
	std::vector<Ev> ev; std::string j = ReadText(rec + L"\\events.json");
	size_t p = 0;
	while ((p = j.find("\"t_s\":", p)) != std::string::npos)
	{
		Ev e; e.t = atof(j.c_str() + p + 6);
		size_t q = j.find("\"text\":", p); if (q == std::string::npos) break;
		size_t a = j.find('"', q + 7), b = j.find('"', a + 1);
		e.text = FromUtf8(j.substr(a + 1, b - a - 1));
		ev.push_back(e); p = b;
	}
	return ev;
}
enum Kind { K_REST = 0, K_SLOW = 1, K_FAST = 2, K_OTHER = 3 };
static Kind KindOf(const std::wstring& t)
{
	if (t.find(L"Быстро") != std::wstring::npos) return K_FAST;
	if (t.find(L"Медленно") != std::wstring::npos) return K_SLOW;
	if (t.find(L"неподвиж") != std::wstring::npos || t.find(L"держите") != std::wstring::npos) return K_REST;
	return K_OTHER;
}

struct Sub { std::vector<uint8_t> v; double s = 0, ss = 0; long long t = 0; };
static void MakeSub(const uint8_t* fr, int B, int P, int pitch, int step, Sub& o, long long t)
{
	o.v.clear(); o.s = o.ss = 0; o.t = t;
	for (int b = 0; b < B; b++) for (int p = 0; p < P; p += step) { uint8_t x = fr[(size_t)b * pitch + p]; o.v.push_back(x); o.s += x; o.ss += (double)x * x; }
}
static double Corr(const Sub& a, const Sub& b)
{
	const size_t n = a.v.size(); if (!n || n != b.v.size()) return 0;
	unsigned long long sxy = 0;
	const uint8_t* x = a.v.data(); const uint8_t* y = b.v.data();
	for (size_t i = 0; i < n; i++) sxy += (unsigned)x[i] * y[i];
	const double N = (double)n, num = N * (double)sxy - a.s * b.s;
	const double den = std::sqrt((std::max)(0.0, N * a.ss - a.s * a.s) * (std::max)(0.0, N * b.ss - b.s * b.s));
	return den > 0 ? num / den : 0;
}

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	if (argc < 5) { wprintf(L"fa_eval.exe <REC> <pitch мм> <dz мм> <out.csv>\n"); return 2; }
	std::wstring rec = argv[1];
	FaGeom g; g.beamPitchMm = _wtof(argv[2]); g.dzMm = _wtof(argv[3]);
	std::vector<Ev> ev = ReadEvents(rec);
	std::string hj = ReadText(rec + L"\\header.json");
	double fps = 76; { size_t p = hj.find("\"fps_avg\":"); if (p != std::string::npos) fps = atof(hj.c_str() + p + 10); }
	const int n = (std::max)(1, (int)std::lround(fps / 60.0));          // кадров сбора на кадр вывода 60 к/с
	const double taus[4] = { 0.1, 0.2, 0.3, 0.5 }, thrs[3] = { 5, 10, 20 };
	FILE* csv = NULL; _wfopen_s(&csv, argv[4], L"ab");
	wprintf(L"%s: %.1f к/с, n = %d (вывод 60 к/с), шагов сценария %zu\n", rec.c_str(), fps, n, ev.size());

	for (int pi = -1; pi < 12; pi++)                       // pi = -1 — без FA (вход)
	{
		FaParams prm; prm.on = true; prm.mode = 0; prm.winMm = 1.0;
		if (pi >= 0) { prm.tauS = taus[pi / 3]; prm.thrLevels = thrs[pi % 3]; }
		FrameAverager fa; fa.SetParams(prm);
		FILE* f = NULL; _wfopen_s(&f, (rec + L"\\input.bin").c_str(), L"rb");
		if (!f) { wprintf(L"нет input.bin\n"); return 2; }
		setvbuf(f, NULL, _IOFBF, 8 << 20);
		// по шагам: дрожь вход/выход (сумма |Δ|, число), отставание (задержки), корр d=0
		const size_t S = ev.size();
		std::vector<double> jIn(S, 0), jOut(S, 0); std::vector<long long> jN(S, 0);
		std::vector<std::vector<double>> lags(S); std::vector<double> c0(S, 0), cBest(S, 0); std::vector<long long> cN(S, 0);
		std::vector<uint8_t> x, y, xPrevN, yPrevN; long long frame = 0;
		std::deque<Sub> ring;                                // входы (подвыборка) последних 500 мс
		FrmHdr h;
		int dmax = (int)std::ceil(0.5 * fps);
		while (fread(&h, sizeof(h), 1, f) == 1 && h.magic == 0x314D5246)
		{
			x.resize(h.nbytes); if (fread(x.data(), 1, h.nbytes, f) != h.nbytes) break;
			y.resize(h.nbytes);
			if (pi >= 0) fa.Process(x.data(), h.beams, h.points, h.pitch, g, h.tUs, y.data()); else y = x;
			const double ts = h.tUs / 1e6;
			int st = -1; for (size_t i = 0; i < S; i++) if (ts >= ev[i].t) st = (int)i;
			const int B = h.beams, P = h.points, PT = h.pitch;
			// дрожь — как на выводе 60 к/с: каждый n-й кадр
			if (frame % n == 0)
			{
				if (!xPrevN.empty() && st >= 0 && xPrevN.size() == x.size())
				{
					long long si = 0, so = 0;
					for (int b = 0; b < B; b++)
					{
						const uint8_t *a = x.data() + (size_t)b * PT, *ap = xPrevN.data() + (size_t)b * PT, *c = y.data() + (size_t)b * PT, *cp = yPrevN.data() + (size_t)b * PT;
						for (int p = 0; p < P; p++) { si += std::abs((int)a[p] - ap[p]); so += std::abs((int)c[p] - cp[p]); }
					}
					jIn[st] += (double)si / ((double)B * P); jOut[st] += (double)so / ((double)B * P); jN[st]++;
				}
				xPrevN = x; yPrevN = y;
			}
			// отставание — кадры шагов с движением
			Sub xs; MakeSub(x.data(), B, P, PT, 4, xs, h.tUs);
			ring.push_front(xs);
			while ((int)ring.size() > dmax + 1) ring.pop_back();
			if (st >= 0 && (KindOf(ev[st].text) == K_SLOW || KindOf(ev[st].text) == K_FAST) && (frame % (fps > 150 ? 2 : 1)) == 0)
			{
				Sub ys; MakeSub(y.data(), B, P, PT, 4, ys, h.tUs);
				double best = -2; int bd = 0;
				for (int d = 0; d < (int)ring.size(); d++) { double c = Corr(ys, ring[d]); if (c > best) { best = c; bd = d; } }
				lags[st].push_back((h.tUs - ring[bd].t) / 1000.0);
				c0[st] += Corr(ys, ring[0]); cBest[st] += best; cN[st]++;
			}
			frame++;
		}
		fclose(f);
		for (size_t i = 0; i < S; i++)
		{
			Kind k = KindOf(ev[i].text);
			if (k == K_OTHER || (jN[i] == 0 && cN[i] == 0)) continue;
			double med = -1;
			if (!lags[i].empty()) { auto v = lags[i]; std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()); med = v[v.size() / 2]; }
			char line[1024];
			std::string txt; { int m = WideCharToMultiByte(CP_UTF8, 0, ev[i].text.c_str(), -1, NULL, 0, NULL, NULL); txt.resize(m - 1); WideCharToMultiByte(CP_UTF8, 0, ev[i].text.c_str(), -1, &txt[0], m, NULL, NULL); }
			std::string recU; { int m = WideCharToMultiByte(CP_UTF8, 0, rec.c_str(), -1, NULL, 0, NULL, NULL); recU.resize(m - 1); WideCharToMultiByte(CP_UTF8, 0, rec.c_str(), -1, &recU[0], m, NULL, NULL); }
			sprintf_s(line, "%s;%.1f;%d;%s;%.2f;%.0f;%zu;%d;%s;%.4f;%.4f;%.2f;%.1f;%.4f;%.4f;%lld\r\n",
				recU.c_str(), fps, n, pi < 0 ? "noFA" : "FA", pi < 0 ? 0.0 : prm.tauS, pi < 0 ? 0.0 : prm.thrLevels, i,
				(int)k, txt.c_str(), jN[i] ? jIn[i] / jN[i] : 0.0, jN[i] ? jOut[i] / jN[i] : 0.0,
				(jN[i] && jOut[i] > 0) ? jIn[i] / jOut[i] : 0.0, med, cN[i] ? c0[i] / cN[i] : 0.0, cN[i] ? cBest[i] / cN[i] : 0.0, (long long)lags[i].size());
			if (csv) fputs(line, csv);
		}
		wprintf(L"  %s τ %.1f T %.0f — готово\n", pi < 0 ? L"без FA" : L"FA", pi < 0 ? 0.0 : prm.tauS, pi < 0 ? 0.0 : prm.thrLevels);
	}
	if (csv) fclose(csv);
	return 0;
}
