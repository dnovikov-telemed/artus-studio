// acitest.cpp — офлайн-проверка AciChain (C:\rx\rfdc_src\sample\AciChain.cpp) по тестовым векторам C:\rx\aci_chain.
//   1) 4 набора test_vectors.json: |C++ − эталон| ≤ 1 во всех пикселях, ≥ 99 % точно;
//   2) тот же кадр в раскладке буфера прибора (луч за лучом, 2 int16 метки времени, затем I,Q через один) — побитно = п.1;
//   3) доп. векторы (если есть, сделаны extra_vectors.py): tgc_mode=pou, reference_raster=0;
//   4) калибровка по 20 кадрам записи (rf5) против calib_L15-7H40-A5_10MHz_P0_F13.csv (сделан calprof.py из той же записи);
//   5) время кадра: 200 кадров (20 кадров записи × 10), 1/2/4 потока, раскладка прибора.
//   15.12b: 6) LCC knee_mode (test_vectors_lcc_return_bright.json; old LCC vectors - flat);
//           7) frame averaging: step response trad1-3 at 33 and 60 frames/s; adaptive = FrameAverager::ProcessF (dump for fa_offline --float);
//           8) frame time with every frame averaging mode.
//   15.12c (C:\rx\TASK_artus_studio_fa_order.md): 7) runs with order = after_gray (as 15.12b; adaptive threshold 2.34375 dB = 10 levels at DR 60);
//           8) frame time: every mode, order before_lcc, LCC off / on with window 1.5 and 2.5 mm. Checks 3-8 of the task: tools\fa_order.
#include "AciChain.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <windows.h>

static std::vector<char> ReadAll(const std::wstring& f)
{
	std::vector<char> d; FILE* fp = nullptr;
	if (_wfopen_s(&fp, f.c_str(), L"rb") || !fp) return d;
	fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
	d.resize(n); fread(d.data(), 1, n, fp); fclose(fp); return d;
}

struct Case { std::string file; double g, dr; double tgc[ACI_TGC_MAX] = {}; int mode = 0; int raster = 1; AciConsts c; LccParams lcc; int grp = 0; };

// top-level string value (before "outputs"): "key": "value"
static std::string TopStr(const std::string& js, const char* key)
{
	size_t p = js.find("\"outputs\"");
	size_t m = js.find(std::string("\"") + key + "\"");
	if (m == std::string::npos || (p != std::string::npos && m > p)) return "";
	size_t q = js.find('"', js.find(':', m) + 1); if (q == std::string::npos) return "";
	size_t e = js.find('"', q + 1); return js.substr(q + 1, e - q - 1);
}
static std::wstring JoinPath(const std::wstring& dir, const std::string& rel)
{
	std::wstring r(rel.begin(), rel.end());
	for (auto& ch : r) if (ch == L'/') ch = L'\\';
	return (r.size() > 1 && r[1] == L':') ? r : dir + L"\\" + r;
}

// простой разбор test_vectors.json: объекты в "outputs" с ключами file, gain, dr, tgc[8] (+ tgc_mode, reference_raster)
static std::vector<Case> ParseCases(const std::string& js)
{
	std::vector<Case> cs;
	size_t p = js.find("\"outputs\"");
	// режим TGC по умолчанию — ключ tgc_mode верхнего уровня (до "outputs"); нет ключа — pou (как aci_chain.gray)
	int defMode = 1;
	{
		size_t m = js.find("\"tgc_mode\"");
		if (m != std::string::npos && m < p) { size_t q = js.find('"', js.find(':', m) + 1); defMode = js.compare(q + 1, 4, "bump") == 0 ? 0 : 1; }
	}
	while (p != std::string::npos)
	{
		size_t f = js.find("\"file\"", p); if (f == std::string::npos) break;
		size_t e = js.find('}', f);
		std::string o = js.substr(f, e - f);
		Case c{};
		size_t a = o.find(':'); a = o.find('"', a) + 1; c.file = o.substr(a, o.find('"', a) - a);
		auto num = [&](const char* k, double def) { size_t q = o.find(k); if (q == std::string::npos) return def; q = o.find(':', q); return atof(o.c_str() + q + 1); };
		c.g = num("\"gain\"", 46); c.dr = num("\"dr\"", 60);
		c.mode = o.find("\"tgc_mode\"") == std::string::npos ? defMode : (o.find("\"bump\"") != std::string::npos ? 0 : 1);
		c.raster = (int)num(o.find("\"reference_raster\"") != std::string::npos ? "\"reference_raster\"" : "\"edan_raster\"", 1);   // 17.12: old key name (vectors before the ACI rename) still read
		// п.7: константы ini [aci] (нет ключа — значение по умолчанию AciConsts; sample_pitch_mm по умолчанию — как пишет программа в ini: %.10g)
		AciConsts& k = c.c;
		k.samplePitchMm = 0.0641025641;
		k.pivotGray = num("\"pivot_gray\"", k.pivotGray); k.gainRef = num("\"gain_ref\"", k.gainRef);
		k.tgcCount = (int)num("\"tgc_count\"", k.tgcCount); k.tgcRangeDb = num("\"tgc_range_db\"", k.tgcRangeDb);
		k.tgcSigmaFrac = num("\"tgc_sigma_frac\"", k.tgcSigmaFrac); k.tgcBumpSigmaFrac = num("\"tgc_bump_sigma_frac\"", k.tgcBumpSigmaFrac);
		k.linePitchMm = num("\"line_pitch_mm\"", k.linePitchMm); k.samplePitchMm = num("\"sample_pitch_mm\"", k.samplePitchMm);
		k.aaFwhmFrac = num("\"aa_fwhm_frac\"", k.aaFwhmFrac); k.levelFloor = num("\"level_floor\"", k.levelFloor);
		k.gainMin = -1000; k.gainMax = 1000; k.drMin = 1; k.drMax = 1000;    // диапазоны органов к расчёту не относятся
		size_t t = o.find("\"tgc\""); t = o.find('[', t);
		const size_t te = o.find(']', t);
		int n = 0;
		while (n < ACI_TGC_MAX && t != std::string::npos && t < te) { c.tgc[n++] = strtod(o.c_str() + t + 1, nullptr); t = o.find(',', t + 1); }
		// LCC (test_vectors_lcc.json): k, knee_db, window_mm, bias
		if (o.find("\"window_mm\"") != std::string::npos)
		{
			c.lcc.on = true; c.lcc.k = num("\"k\"", 0.68); c.lcc.kneeDb = num("\"knee_db\"", 12); c.lcc.windowMm = num("\"window_mm\"", 1.5);
			c.lcc.iqBias = num("\"bias\"", 0) != 0;
			c.lcc.kneeMode = LCC_KNEE_FLAT;                 // 15.12b: vectors without knee_mode were made with flat
			const size_t km = o.find("\"knee_mode\"");
			if (km != std::string::npos)
			{
				const size_t a = o.find('"', o.find(':', km) + 1), b = o.find('"', a + 1);
				const std::string s = o.substr(a + 1, b - a - 1);
				const int m = LccKneeModeFromName(std::wstring(s.begin(), s.end()).c_str());
				if (m >= 0) c.lcc.kneeMode = m; else printf("ВНИМАНИЕ: %s — неизвестный knee_mode %s\n", c.file.c_str(), s.c_str());
			}
		}
		if (n != k.tgcCount) printf("ВНИМАНИЕ: %s — ползунков в tgc %d, tgc_count %d\n", c.file.c_str(), n, k.tgcCount);
		cs.push_back(c);
		p = e;
	}
	return cs;
}

static double NowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// кадр в раскладке прибора: на луч pitchI16 значений int16: [ts0, ts1, I0, Q0, I1, Q1, ...]
static void ToDevice(const int16_t* I, const int16_t* Q, int L, int R, bool rowMajorLR, std::vector<int16_t>& dev, int& pitch)
{
	pitch = 2 + 2 * L + 6;                 // с запасом, как Pitch у прибора
	dev.assign((size_t)pitch * R, 0);
	for (int c = 0; c < R; c++)
		for (int l = 0; l < L; l++)
		{
			const size_t s = rowMajorLR ? (size_t)l * R + c : (size_t)c * L + l;
			dev[(size_t)c * pitch + 2 + 2 * l] = I[s];
			dev[(size_t)c * pitch + 3 + 2 * l] = Q[s];
		}
}

static AciInput DevInput(const std::vector<int16_t>& dev, int pitch, int L, int R)
{
	AciInput in; in.I = dev.data() + 2; in.Q = dev.data() + 3; in.beamStride = pitch; in.sampleStride = 2; in.L = L; in.R = R;
	in.dzMm = 0.01925; in.dxMm = 0.1; return in;
}

int wmain(int argc, wchar_t** argv)
{
	SetConsoleOutputCP(CP_UTF8);
	std::wstring dir = argc > 1 ? argv[1] : L"C:\\rx\\aci_chain";
	std::wstring rec = argc > 2 ? argv[2] : L"C:\\rx\\recordings\\ELEV1\\ArtUs_20261210\\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin";
	std::wstring extraDir = argc > 3 ? argv[3] : L"";
	int fails = 0;
	std::wstring err;
	AciProfile cal, tgt;
	// 15.12: P_cal path from the "calib" field of test_vectors.json (relative to the json folder), not a fixed file name
	auto js = ReadAll(dir + L"\\test_vectors.json");
	const std::string jss(js.begin(), js.end());
	const std::string calRel = TopStr(jss, "calib"), tgtRel = TopStr(jss, "target");
	if (calRel.empty()) { printf("ОШИБКА: в test_vectors.json нет поля calib\n"); return 2; }
	const std::wstring calPath = JoinPath(dir, calRel), tgtPath = JoinPath(dir, tgtRel.empty() ? std::string("target_reference_F8-11.csv") : tgtRel);
	if (!cal.Load(calPath, &err) || !tgt.Load(tgtPath, &err))
	{ wprintf(L"ОШИБКА профилей: %s\n", err.c_str()); return 2; }
	wprintf(L"P_cal: %s (field calib of test_vectors.json); T: %s\n", calPath.c_str(), tgtPath.c_str());
	printf("профили: calib %zu строк (%.2f..%.2f мм), target %zu строк\n", cal.z.size(), cal.z.front(), cal.z.back(), tgt.z.size());
	{
		WIN32_FILE_ATTRIBUTE_DATA fa{}; SYSTEMTIME st{};
		if (GetFileAttributesExW((dir + L"\\test_vectors.json").c_str(), GetFileExInfoStandard, &fa)) { FILETIME lt; FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lt); FileTimeToSystemTime(&lt, &st); }
		printf("test_vectors.json от %04d-%02d-%02d %02d:%02d:%02d\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	}
	const int L = 2075, R = 384;
	auto bi = ReadAll(dir + L"\\test_frame0_I.i16"), bq = ReadAll(dir + L"\\test_frame0_Q.i16");
	if (bi.size() != (size_t)L * R * 2 || bq.size() != bi.size()) { printf("ОШИБКА: размер test_frame0_*.i16\n"); return 2; }
	const int16_t* I = (const int16_t*)bi.data(); const int16_t* Q = (const int16_t*)bq.data();
	std::vector<Case> cases = ParseCases(jss);
	// LCC vectors (test_vectors_lcc.json - knee flat; 15.12b test_vectors_lcc_return_bright.json), each with its own "calib" field
	const wchar_t* lccJson[2] = { L"test_vectors_lcc.json", L"test_vectors_lcc_return_bright.json" };
	AciProfile calX[2] = { cal, cal }, tgtX[2] = { tgt, tgt };
	for (int q = 0; q < 2; q++)
	{
		auto jl = ReadAll(dir + L"\\" + lccJson[q]);
		if (!jl.empty())
		{
			const std::string jls(jl.begin(), jl.end());
			const std::wstring cp = JoinPath(dir, TopStr(jls, "calib")), tp = JoinPath(dir, TopStr(jls, "target"));
			if (!calX[q].Load(cp, &err) || !tgtX[q].Load(tp, &err)) { wprintf(L"ОШИБКА профилей LCC: %s\n", err.c_str()); fails++; }
			else wprintf(L"LCC: %s, P_cal %s\n", lccJson[q], cp.c_str());
			auto cl = ParseCases(jls);
			for (auto& c : cl) { c.grp = q + 1; cases.push_back(c); }
		}
		else { wprintf(L"ОШИБКА: нет %s\n", lccJson[q]); fails++; }
	}
	if (!extraDir.empty())
	{
		auto je = ReadAll(extraDir + L"\\extra_vectors.json");
		auto ce = ParseCases(std::string(je.begin(), je.end()));
		for (auto& c : ce) { c.file = "EXTRA:" + c.file; cases.push_back(c); }
	}
	AciChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(2);
	AciChain chX[2]; for (int q = 0; q < 2; q++) { chX[q].SetProfiles(calX[q], tgtX[q]); chX[q].SetThreads(2); }
	AciInput inRM; inRM.I = I; inRM.Q = Q; inRM.beamStride = 1; inRM.sampleStride = R; inRM.L = L; inRM.R = R; inRM.dzMm = 0.01925; inRM.dxMm = 0.1;
	std::vector<int16_t> dev; int pitch;
	ToDevice(I, Q, L, R, true, dev, pitch);
	AciInput inDev = DevInput(dev, pitch, L, R);

	printf("\n| набор | G | DR | TGC | режим | растр | LCC | размер | пикселей | совпали точно | |разн.|=1 | |разн.|>1 | макс. |разн.| | раскладка прибора = | итог |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n");
	for (auto& c : cases)
	{
		std::wstring fn = c.file.rfind("EXTRA:", 0) == 0 ? extraDir + L"\\" + std::wstring(c.file.begin() + 6, c.file.end()) : dir + L"\\" + std::wstring(c.file.begin(), c.file.end());
		auto ref = ReadAll(fn);
		AciParams p; p.gain = c.g; p.dr = c.dr; for (int i = 0; i < ACI_TGC_MAX; i++) p.tgc[i] = c.tgc[i]; p.tgcMode = c.mode; p.raster = c.raster != 0; p.c = c.c; p.lcc = c.lcc;
		AciChain& cc = c.grp ? chX[c.grp - 1] : ch;
		std::vector<uint8_t> o, o2, oT; int nz, nx;
		std::wstring why;
		if (!cc.Render(inRM, p, o, nz, nx, &oT, &why)) { wprintf(L"ОШИБКА Render: %s\n", why.c_str()); fails++; continue; }
		const int bwz = cc.LccWz(), bwx = cc.LccWx();
		int nz2, nx2; cc.Render(inDev, p, o2, nz2, nx2, nullptr, nullptr);
		const bool same = o == o2;
		bool tOk = true;
		for (int k = 0; k < nz && tOk; k++) for (int j = 0; j < nx; j++) if (oT[(size_t)j * nz + k] != o[(size_t)k * nx + j]) { tOk = false; break; }
		if (ref.size() != o.size()) { printf("| %s | размер эталона %zu, C++ %d×%d — НЕ СОВПАЛ |\n", c.file.c_str(), ref.size(), nz, nx); fails++; continue; }
		long long eq = 0, d1 = 0, dbig = 0; int mx = 0;
		for (size_t i = 0; i < o.size(); i++) { int d = abs((int)o[i] - (int)(uint8_t)ref[i]); if (!d) eq++; else if (d == 1) d1++; else dbig++; mx = (std::max)(mx, d); }
		const double pct = 100.0 * eq / o.size();
		const bool ok = mx <= 1 && pct >= 99.0 && same && tOk;
		if (!ok) fails++;
		char tg[200]; int q = 0; for (int i = 0; i < c.c.tgcCount; i++) q += sprintf_s(tg + q, 200 - q, i ? ",%g" : "%g", c.tgc[i]);
		char lc[160] = "выкл";
		if (c.lcc.on) { std::wstring kmw = LccKneeModeName(c.lcc.kneeMode); std::string km(kmw.begin(), kmw.end());
			sprintf_s(lc, "k %.2f, knee %g (%s), w %.1f мм, bias %d, box %d×%d", c.lcc.k, c.lcc.kneeDb, km.c_str(), c.lcc.windowMm, (int)c.lcc.iqBias, bwz, bwx); }
		printf("| %s | %g | %g | %s | %s | %s | %s | %d×%d | %zu | %lld (%.3f %%) | %lld | %lld | %d | %s | %s |\n", c.file.c_str(), c.g, c.dr, tg, c.mode ? "pou" : "bump", c.raster ? "reference" : "полный", lc,
			nz, nx, o.size(), eq, pct, d1, dbig, mx, (same && tOk) ? "да (побитно)" : "НЕТ", ok ? "OK" : "НЕ ПРОШЁЛ");
	}

	// калибровка по записи
	auto rd = ReadAll(rec);
	std::vector<std::vector<int16_t>> devFrames;
	if (rd.size() > 6 && memcmp(rd.data(), "RF0005", 6) == 0)
	{
		size_t off = 6;
		while (off + 52 <= rd.size())
		{
			const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
			int fL = A[7], fR = A[8], bits = A[10], P = (std::max)(1, A[12]), src = A[4];
			if (bits != 16 && bits != 32) break;
			off += 12 * (size_t)fR + 4 * (size_t)fR * P;
			size_t npl = (size_t)fL * P * fR; size_t n = npl * (src == 4 ? 2 : 1);
			if (off + 2 * n > rd.size() || src != 4 || P != 1 || fL != L || fR != R) break;
			const int16_t* x = (const int16_t*)(rd.data() + off); off += 2 * n;
			std::vector<int16_t> d; int pt;
			ToDevice(x, x + npl, L, R, false, d, pt);     // в файле [R][L]
			devFrames.push_back(std::move(d));
		}
	}
	printf("\nзапись: %zu кадров I/Q %d×%d\n", devFrames.size(), L, R);
	if (devFrames.size() >= 20)
	{
		std::vector<std::vector<float>> fp;
		for (int i = 0; i < 20; i++) { std::vector<float> pr; AciChain::CalibFrameProfile(DevInput(devFrames[i], pitch, L, R), pr); fp.push_back(pr); }
		std::vector<double> zq, pq;
		AciChain::CalibFinish(fp, 0.01925, 0, zq, pq);
		double mx = 0; size_t nbad = 0;
		const size_t n = (std::min)(zq.size(), cal.z.size());
		for (size_t i = 0; i < n; i++) { double d = fabs(round(pq[i] * 100) / 100 - cal.v[i]); mx = (std::max)(mx, d); if (fabs(zq[i] - cal.z[i]) > 1e-6) nbad++; if (d > 0.0101) nbad++; }
		printf("калибровка (20 кадров записи) против calib_..._F13.csv: точек C++ %zu, в файле %zu; макс. |разн.| после округления до 0,01 дБ = %.3f дБ; несовпадений > 0,01 дБ или по z: %zu -> %s\n",
			zq.size(), cal.z.size(), mx, nbad, (zq.size() == cal.z.size() && nbad == 0) ? "OK" : "НЕ ПРОШЁЛ");
		if (!(zq.size() == cal.z.size() && nbad == 0)) fails++;
	}

	// 7) 15.12b frame averaging
	{
		printf("\nусреднение кадров, трад.: ступенька 50 -> 250 уровней, интервалы кадров с разбросом ±10 %%; τ по отклику 8-битного выхода: τ = −t / ln(1 − r), r = 0,1..0,95\n");
		printf("| режим | τ задано, мс | к/с | точек | τ измерено, мс | отклонение, %% | итог |\n|---|---|---|---|---|---|---|\n");
		const int fnx = 8, fnz = 8; const size_t fn = (size_t)fnx * fnz;
		for (int fps : { 33, 60 })
		for (int m = ACI_FA_TRAD1; m <= ACI_FA_TRAD3; m++)
		{
			AciFaParams fp; fp.mode = m; fp.order = ACI_FA_AFTER_GRAY; AciFa fa; fa.SetParams(fp);
			std::vector<float> g(fn); std::vector<uint8_t> o(fn);
			const double dt = 1e6 / fps; long long t = 1000000, tStep0 = 0;
			double sum = 0; int cnt = 0;
			for (int i = 0; i < 40; i++)
			{
				if (i > 0) t += (long long)(dt * (1.0 + 0.1 * (((i * 7) % 5) - 2) / 2.0));
				const float v = i < 10 ? 50.f : 250.f;
				if (i == 9) tStep0 = t;              // response starts after the last frame before the step
				std::fill(g.begin(), g.end(), v);
				fa.Process(g.data(), fnx, fnz, 0.151, 0.0641, t, o.data());
				if (i >= 10) { const double r = (o[0] - 50.0) / 200.0; if (r >= 0.1 && r <= 0.95) { sum += -(t - tStep0) / 1000.0 / std::log(1.0 - r); cnt++; } }
			}
			const double tauSet = fp.tauMs[m - ACI_FA_TRAD1], tauM = cnt ? sum / cnt : 0, dev = tauSet > 0 ? 100.0 * (tauM - tauSet) / tauSet : 0;
			const bool ok = cnt > 0 && fabs(dev) <= 5.0;
			if (!ok) fails++;
			std::wstring nmw = AciFaModeName(m); std::string nm(nmw.begin(), nmw.end());
			printf("| %s | %g | %d | %d | %.2f | %+.2f | %s |\n", nm.c_str(), tauSet, fps, cnt, tauM, dev, ok ? "OK" : "НЕ ПРОШЁЛ");
		}
	}
	if (devFrames.size() >= 20)
	{
		// adaptive: chain + FA adaptive (FrameAverager::ProcessF) on 60 frames of the recording, 33 frames/s;
		// (a) independent FrameAverager::ProcessF on the same float gray = output of the chain (bitwise);
		// (b) integer gray: ProcessF(float) = Process(uint8) (bitwise) - the same algorithm as the FA of the native path;
		// (c) dump for fa_offline.exe --float (EFA1 frames, EFO1 output of the chain)
		AciFaParams fp; fp.mode = ACI_FA_ADAPTIVE; fp.order = ACI_FA_AFTER_GRAY; fp.tauAdS = 0.2; fp.thrAdDb = 2.34375; fp.winAdMm = 1.0;
		AciFa fa; fa.SetParams(fp);
		struct { FaParams ad; } fpx{ fp.AdParams(60) };     // FrameAverager parameters at DR 60 (thr 10 levels)
		AciChain c3; c3.SetProfiles(cal, tgt); c3.SetThreads(4);
		AciParams p;
		std::vector<std::vector<float>> gin; std::vector<std::vector<uint8_t>> gout; std::vector<long long> ts;
		int nz = 0, nx = 0;
		for (int i = 0; i < 60; i++)
		{
			std::vector<uint8_t> o, oT; const long long t = 1000000 + 30200LL * i;
			c3.Render(DevInput(devFrames[i % 20], pitch, L, R), p, o, nz, nx, &oT, nullptr, &fa, t);
			gin.push_back(c3.LastGrayT()); gout.push_back(oT); ts.push_back(t);
		}
		FrameAverager f2; { FaParams a = fpx.ad; a.on = true; f2.SetParams(a); }
		FaGeom fg; fg.beamPitchMm = c3.OutDxMm(); fg.dzMm = c3.OutDzMm();
		long long dA = 0; std::vector<uint8_t> o2((size_t)nx * nz);
		for (int i = 0; i < 60; i++) { f2.ProcessF(gin[i].data(), nx, nz, nz, fg, ts[i], o2.data()); for (size_t j = 0; j < o2.size(); j++) dA += o2[j] != gout[i][j]; }
		FrameAverager fu, ff; { FaParams a = fpx.ad; a.on = true; fu.SetParams(a); ff.SetParams(a); }
		long long dB = 0; std::vector<uint8_t> u8(o2.size()), ou(o2.size()), of(o2.size()); std::vector<float> fl(o2.size());
		for (int i = 0; i < 60; i++)
		{
			for (size_t j = 0; j < u8.size(); j++) { u8[j] = (uint8_t)std::lrint(gin[i][j]); fl[j] = (float)u8[j]; }
			fu.Process(u8.data(), nx, nz, nz, fg, ts[i], ou.data()); ff.ProcessF(fl.data(), nx, nz, nz, fg, ts[i], of.data());
			for (size_t j = 0; j < ou.size(); j++) dB += ou[j] != of[j];
		}
		std::wstring od = argc > 4 ? argv[4] : L"C:\\rx\\results\\fa_lcc2";
		CreateDirectoryW(od.c_str(), NULL);
		#pragma pack(push, 1)
		struct EfaHdr { char magic[4]; int32_t frames, nx, nz; double tauS, thr, thrLevels, winMm; int32_t sigmaPct, mode; double dxMm, dzMm; };
		#pragma pack(pop)
		EfaHdr h{}; memcpy(h.magic, "EFA1", 4); h.frames = 60; h.nx = nx; h.nz = nz; h.tauS = fpx.ad.tauS; h.thr = fpx.ad.thr; h.thrLevels = fpx.ad.thrLevels; h.winMm = fpx.ad.winMm;
		h.sigmaPct = fpx.ad.sigmaPct; h.mode = fpx.ad.mode; h.dxMm = fg.beamPitchMm; h.dzMm = fg.dzMm;
		FILE* fi = nullptr; FILE* fo = nullptr;
		_wfopen_s(&fi, (od + L"\\aci_fa_adaptive.efa").c_str(), L"wb"); _wfopen_s(&fo, (od + L"\\aci_fa_adaptive.efo").c_str(), L"wb");
		if (fi && fo)
		{
			fwrite(&h, sizeof(h), 1, fi);
			for (int i = 0; i < 60; i++) { fwrite(&ts[i], 8, 1, fi); fwrite(gin[i].data(), sizeof(float), gin[i].size(), fi); fwrite(gout[i].data(), 1, gout[i].size(), fo); }
		}
		if (fi) fclose(fi); if (fo) fclose(fo);
		const FaStats st = fa.AdStats();
		printf("\nусреднение кадров, adaptive after_gray (simple, T %g ур., τ %.2f с, окно %.1f мм), 60 кадров записи, 33 к/с, растр %d×%d: кадров %lld, kmin %.3f, движение %.1f %%\n",
			fpx.ad.thrLevels, fpx.ad.tauS, fpx.ad.winMm, nz, nx, st.frames, st.kmin, st.motionPct);
		printf("  (а) отдельный FrameAverager::ProcessF на том же float-сером = выход цепочки: различных пикселей %lld -> %s\n", dA, dA == 0 ? "побитно OK" : "НЕ ПРОШЁЛ");
		printf("  (б) целый серый: ProcessF(float) = Process(uint8) (алгоритм FA штатного пути): различных пикселей %lld -> %s\n", dB, dB == 0 ? "побитно OK" : "НЕ ПРОШЁЛ");
		{ std::string ods(od.begin(), od.end()); printf("  (в) дамп для fa_offline.exe --float: %s\\aci_fa_adaptive.efa / .efo\n", ods.c_str()); }
		if (dA || dB) fails++;
	}

	// время: 200 кадров, раскладка прибора
	if (!devFrames.empty())
	{
		printf("\n| LCC | потоков | кадров | среднее, мс | макс., мс | мин., мс | из них LCC: среднее / макс., мс |\n|---|---|---|---|---|---|---|\n");
		for (int withLcc : { 0, 1 })
		for (int th : { 1, 2, 4 })
		{
			AciParams p; p.lcc.on = withLcc != 0;     // LCC defaults: k 0.68, knee 12, window 1.5 mm
			AciChain c2; c2.SetProfiles(cal, tgt); c2.SetThreads(th);
			double ls = 0, lm = 0, lz = 0;
			std::vector<uint8_t> o, oT; int nz, nx;
			c2.Render(DevInput(devFrames[0], pitch, L, R), p, o, nz, nx, &oT, nullptr);   // прогрев (веса)
			double s = 0, mx = 0, mn = 1e9;
			for (int i = 0; i < 200; i++)
			{
				const double t0 = NowMs();
				c2.Render(DevInput(devFrames[i % devFrames.size()], pitch, L, R), p, o, nz, nx, &oT, nullptr);
				const double t = NowMs() - t0; s += t; mx = (std::max)(mx, t); mn = (std::min)(mn, t);
				ls += c2.LastLccMs(); lm = (std::max)(lm, c2.LastLccMs()); lz += c2.LastLccZMs();
			}
			if (withLcc) printf("| вкл (box %d×%d) | %d | 200 | %.2f | %.2f | %.2f | %.2f / %.2f (глубина %.2f) |\n", c2.LccWz(), c2.LccWx(), th, s / 200, mx, mn, ls / 200, lm, lz / 200);
			else printf("| выкл | %d | 200 | %.2f | %.2f | %.2f | — |\n", th, s / 200, mx, mn);
		}
	}
	// 8) 15.12b: frame time with every frame averaging mode (4 threads, 33 frames/s time stamps)
	if (!devFrames.empty())
	{
		printf("\n15.12c: усреднение до LCC (order before_lcc, родная сетка I+Q)\n| усреднение | LCC | потоков | кадров | среднее, мс | макс., мс | из них усреднение: среднее / макс., мс |\n|---|---|---|---|---|---|---|\n");
		for (int withLcc : { 0, 1, 2 })
		for (int m = 0; m < ACI_FA_MODES; m++)
		{
			AciParams p; p.lcc.on = withLcc != 0; p.lcc.windowMm = withLcc == 2 ? 2.5 : 1.5;
			AciFaParams fp; fp.mode = m; AciFa fa; fa.SetParams(fp);
			AciChain c2; c2.SetProfiles(cal, tgt); c2.SetThreads(4);
			std::vector<uint8_t> o, oT; int nz, nx;
			c2.Render(DevInput(devFrames[0], pitch, L, R), p, o, nz, nx, &oT, nullptr, &fa, 0);
			double s = 0, mx = 0, fs = 0, fm = 0;
			for (int i = 0; i < 200; i++)
			{
				const double t0 = NowMs();
				c2.Render(DevInput(devFrames[i % devFrames.size()], pitch, L, R), p, o, nz, nx, &oT, nullptr, &fa, 1000000 + 30200LL * (i + 1));
				const double t = NowMs() - t0; s += t; mx = (std::max)(mx, t);
				fs += c2.LastFaMs(); fm = (std::max)(fm, c2.LastFaMs());
			}
			std::wstring nmw = AciFaModeName(m); std::string nm(nmw.begin(), nmw.end());
			printf("| %s | %s | 4 | 200 | %.2f | %.2f | %.2f / %.2f |\n", nm.c_str(), withLcc == 0 ? "выкл" : withLcc == 1 ? "вкл, окно 1,5 мм" : "вкл, окно 2,5 мм", s / 200, mx, fs / 200, fm);
		}
	}
	printf("\nИТОГ: %s (ошибок %d)\n", fails ? "ЕСТЬ ОШИБКИ" : "ВСЕ ПРОВЕРКИ ПРОШЛИ", fails);
	return fails ? 1 : 0;
}
