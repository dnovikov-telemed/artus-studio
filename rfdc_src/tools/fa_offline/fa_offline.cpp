// fa_offline.cpp — офлайн-прогон FA ArtUs Studio (шаг 2) по записи входа REC-… (шаг 1).
// Тот же FrameAvg.cpp, что в программе: при тех же кадрах, метках времени, параметрах и геометрии результат побитно одинаков.
//
// fa_offline.exe <папка REC-…> [--tau с] [--thr σ] [--win мм] [--pitch мм] [--dz мм] [--out папка] [--no-raw]
//   параметры по умолчанию — из header.json (fa_tau, fa_thr, fa_win, beam_pitch_mm, dz_mm); если их нет: τ 0.3, T 3, окно 1 мм,
//   шаг лучей 38.6 мм / лучей, dz = point_time(нс) * 1540 / 2.
// Пишет в <out> (по умолчанию <REC>\fa_offline): fa_out.bin (кадры FRM1, как input.bin) и metrics.json (параметры, метрики раз в
// секунду, итог, время). Если в записи есть fa.bin (выход FA живой программы) — сравнивает побитно и пишет итог сверки.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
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
static bool JsonNum(const std::string& j, const char* key, double& v)
{
	std::string k = std::string("\"") + key + "\"";
	size_t p = j.find(k);
	if (p == std::string::npos) return false;
	p = j.find(':', p + k.size());
	if (p == std::string::npos) return false;
	p++;
	while (p < j.size() && (j[p] == ' ' || j[p] == '\t')) p++;
	if (p >= j.size() || !(j[p] == '-' || (j[p] >= '0' && j[p] <= '9'))) return false;
	v = atof(j.c_str() + p);
	return true;
}
static std::string JsonStr(const std::string& j, const char* key)
{
	std::string k = std::string("\"") + key + "\"";
	size_t p = j.find(k); if (p == std::string::npos) return "";
	p = j.find('"', j.find(':', p + k.size()) + 1); if (p == std::string::npos) return "";
	size_t e = j.find('"', p + 1); return e == std::string::npos ? "" : j.substr(p + 1, e - p - 1);
}
static bool ReadFrame(FILE* f, FrmHdr& h, std::vector<uint8_t>& d)
{
	if (fread(&h, sizeof(h), 1, f) != 1) return false;
	if (h.magic != 0x314D5246) return false;
	d.resize(h.nbytes);
	return fread(d.data(), 1, h.nbytes, f) == h.nbytes;
}

// 15.12b: variant for float gray of the Edan chain (mode adaptive of [edan_fa]).
// fa_offline.exe --float <frames.efa> [<reference.efo>]: frames from edantest (EdanChain::LastGrayT, beam rows [nx][nz]),
// FrameAverager::ProcessF (the same code as in ArtUs Studio); output -> <frames>.offline.efo; with a reference - bitwise comparison.
#pragma pack(push, 1)
struct EfaHdr { char magic[4]; int32_t frames, nx, nz; double tauS, thr, thrLevels, winMm; int32_t sigmaPct, mode; double dxMm, dzMm; };
#pragma pack(pop)
// 15.12c (C:\rx\TASK_artus_studio_fa_order.md): EFA2 - frames of level L (dB, float) on the native I+Q grid, rows = depth samples
// ([nx = L][nz = R], dxMm = depth step, dzMm = beam step), as EdanFa::ProcessL gives them to FrameAverager:
// x256 = FaDbToX256(L) -> ProcessX16 -> averaged L = FaX256ToDb(S). Output <file>.offline.efo2 (float, per frame), compared bitwise
// with <reference.efo2> (EdanFa::AvgL of the chain). Per frame also: share of samples with motion, mean / min / max weight k.
static int FloatModeDb(FILE* f, const EfaHdr& h, const std::wstring& fin, const std::wstring& fref)
{
	FaParams p; p.on = true; p.tauS = h.tauS; p.thr = h.thr; p.thrLevels = h.thrLevels; p.winMm = h.winMm; p.sigmaPct = h.sigmaPct; p.mode = h.mode;
	FaGeom g; g.beamPitchMm = h.dxMm; g.dzMm = h.dzMm;
	FrameAverager fa; fa.SetParams(p);
	const size_t n = (size_t)h.nx * h.nz;
	std::vector<float> in(n), outL(n), ref(n); std::vector<uint16_t> x16(n); std::vector<uint8_t> o8(n);
	FILE* fr = nullptr; if (!fref.empty()) _wfopen_s(&fr, fref.c_str(), L"rb");
	FILE* fo = nullptr; _wfopen_s(&fo, (fin + L".offline.efo2").c_str(), L"wb");
	FILE* fs = nullptr; _wfopen_s(&fs, (fin + L".offline_stats.csv").c_str(), L"wb");
	if (fs) fprintf(fs, "frame,motion_pct,k_mean,k_min,k_max,kmin_rest\n");
	long long diff = 0, cmp = 0;
	for (int i = 0; i < h.frames; i++)
	{
		long long t = 0;
		if (fread(&t, 8, 1, f) != 1 || fread(in.data(), sizeof(float), n, f) != n) { wprintf(L"ERROR: short file at frame %d\n", i); return 2; }
		for (size_t j = 0; j < n; j++) x16[j] = FaDbToX256(in[j]);
		fa.ProcessX16(x16.data(), h.nx, h.nz, h.nz, g, t, o8.data());
		const uint16_t* S = fa.State().data();
		for (size_t j = 0; j < n; j++) outL[j] = FaX256ToDb(S[j]);
		if (fo) fwrite(outL.data(), sizeof(float), n, fo);
		const FaStats st = fa.Stats();
		if (fs) fprintf(fs, "%d,%.4f,%.5f,%.5f,%.5f,%.5f\n", i, st.motionPct, st.kMean, st.kLo, st.kHi, st.kmin);
		if (fr && fread(ref.data(), sizeof(float), n, fr) == n)
		{
			for (size_t j = 0; j < n; j++) if (memcmp(&outL[j], &ref[j], sizeof(float)) != 0) diff++;
			cmp++;
		}
	}
	fclose(f); if (fo) fclose(fo); if (fr) fclose(fr); if (fs) fclose(fs);
	wprintf(L"fa_offline --float (EFA2, level L in dB): %d frames %dx%d (rows = depth x beams), simple, tau %.2f s, thr_levels %g (%.3f dB), win %.2f mm, row step %.5f, column step %.4f mm\n",
		h.frames, h.nx, h.nz, h.tauS, h.thrLevels, h.thrLevels / FA_DB_LEVELS, h.winMm, h.dxMm, h.dzMm);
	if (!fref.empty())
	{
		const bool ok = cmp == h.frames && diff == 0;
		wprintf(L"compared with %s: frames %lld, different samples (float, bitwise) %lld -> %s\n", fref.c_str(), cmp, diff, ok ? L"BITWISE EQUAL" : L"DIFFERENT");
		return ok ? 0 : 1;
	}
	return 0;
}

static int FloatMode(const std::wstring& fin, const std::wstring& fref)
{
	FILE* f = nullptr;
	if (_wfopen_s(&f, fin.c_str(), L"rb") || !f) { wprintf(L"ERROR: cannot open %s\n", fin.c_str()); return 2; }
	EfaHdr h{};
	if (fread(&h, sizeof(h), 1, f) != 1) { wprintf(L"ERROR: short header\n"); fclose(f); return 2; }
	if (memcmp(h.magic, "EFA2", 4) == 0) return FloatModeDb(f, h, fin, fref);
	if (memcmp(h.magic, "EFA1", 4) != 0) { wprintf(L"ERROR: not an EFA1 / EFA2 file\n"); fclose(f); return 2; }
	FaParams p; p.on = true; p.tauS = h.tauS; p.thr = h.thr; p.thrLevels = h.thrLevels; p.winMm = h.winMm; p.sigmaPct = h.sigmaPct; p.mode = h.mode;
	FaGeom g; g.beamPitchMm = h.dxMm; g.dzMm = h.dzMm;
	FrameAverager fa; fa.SetParams(p);
	const size_t n = (size_t)h.nx * h.nz;
	std::vector<float> in(n); std::vector<uint8_t> out(n), ref(n);
	FILE* fr = nullptr; if (!fref.empty()) _wfopen_s(&fr, fref.c_str(), L"rb");
	FILE* fo = nullptr; _wfopen_s(&fo, (fin + L".offline.efo").c_str(), L"wb");
	long long diff = 0, cmp = 0; int maxd = 0;
	for (int i = 0; i < h.frames; i++)
	{
		long long t = 0;
		if (fread(&t, 8, 1, f) != 1 || fread(in.data(), sizeof(float), n, f) != n) { wprintf(L"ERROR: short file at frame %d\n", i); return 2; }
		fa.ProcessF(in.data(), h.nx, h.nz, h.nz, g, t, out.data());
		if (fo) fwrite(out.data(), 1, n, fo);
		if (fr && fread(ref.data(), 1, n, fr) == n)
		{
			for (size_t j = 0; j < n; j++) { const int d = abs((int)out[j] - (int)ref[j]); if (d) { diff++; maxd = (std::max)(maxd, d); } }
			cmp++;
		}
	}
	fclose(f); if (fo) fclose(fo); if (fr) fclose(fr);
	wprintf(L"fa_offline --float: %d frames %dx%d (beams x points), mode %d, tau %.2f s, thr_levels %g, win %.2f mm, dx %.4f, dz %.4f mm\n",
		h.frames, h.nx, h.nz, h.mode, h.tauS, h.thrLevels, h.winMm, h.dxMm, h.dzMm);
	if (!fref.empty())
	{
		const bool ok = cmp == h.frames && diff == 0;
		wprintf(L"compared with %s: frames %lld, different pixels %lld, max |diff| %d -> %s\n", fref.c_str(), cmp, diff, maxd, ok ? L"BITWISE EQUAL" : L"DIFFERENT");
		return ok ? 0 : 1;
	}
	return 0;
}

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	if (argc >= 3 && std::wstring(argv[1]) == L"--float") return FloatMode(argv[2], argc >= 4 ? argv[3] : L"");
	if (argc < 2) { wprintf(L"fa_offline.exe <папка REC-…> [--tau с] [--thr σ] [--win мм] [--pitch мм] [--dz мм] [--out папка] [--no-raw]\n"); return 2; }
	std::wstring rec = argv[1];
	std::string hj = ReadText(rec + L"\\header.json");
	if (hj.empty()) { wprintf(L"нет %s\\header.json\n", rec.c_str()); return 2; }
	FaParams p; FaGeom g;
	double v, beams = 0, pt = 0;
	JsonNum(hj, "beams", beams); JsonNum(hj, "point_time", pt);
	if (JsonNum(hj, "fa_tau", v) && v > 0) p.tauS = v;
	if (JsonNum(hj, "fa_thr", v) && v > 0) p.thr = v;
	if (JsonNum(hj, "fa_win", v) && v > 0) p.winMm = v;    if (JsonNum(hj, "fa_sigma_pct", v) && v > 0) p.sigmaPct = (int)v;
	if (JsonNum(hj, "fa_thr_levels", v) && v > 0) p.thrLevels = v;
	{ std::string ms = JsonStr(hj, "fa_mode"); p.mode = ms == "zones" ? 2 : ms == "sigma" ? 1 : 0; }   // нет в header (старые записи) — simple; задать --mode
	bool gp = JsonNum(hj, "beam_pitch_mm", v) && v > 0; if (gp) g.beamPitchMm = v; else if (beams > 0) g.beamPitchMm = 38.6 / beams;
	bool gz = JsonNum(hj, "dz_mm", v) && v > 0; if (gz) g.dzMm = v; else if (pt > 0) g.dzMm = pt * 1e-9 * 1540.0 / 2.0 * 1000.0;
	std::wstring out = rec + L"\\fa_offline";
	bool raw = true;
	for (int i = 2; i < argc; i++)
	{
		std::wstring a = argv[i];
		auto num = [&](double& dst) { if (i + 1 < argc) dst = _wtof(argv[++i]); };
		if (a == L"--tau") num(p.tauS); else if (a == L"--thr") num(p.thr); else if (a == L"--win") num(p.winMm);
		else if (a == L"--pitch") { num(g.beamPitchMm); gp = true; } else if (a == L"--dz") { num(g.dzMm); gz = true; }
		else if (a == L"--out" && i + 1 < argc) out = argv[++i];
		else if (a == L"--no-raw") raw = false;    else if (a == L"--pct") { double t2 = 20; num(t2); p.sigmaPct = (int)t2; }    else if (a == L"--mode" && i + 1 < argc) { std::wstring m2 = argv[++i]; p.mode = m2 == L"zones" ? 2 : m2 == L"sigma" ? 1 : 0; }    else if (a == L"--thr-levels") num(p.thrLevels);
	}
	p.on = true;
	FrameAverager fa;
	fa.SetParams(p);
	p = fa.Params();
	CreateDirectoryW(out.c_str(), NULL);

	FILE* fin = NULL; _wfopen_s(&fin, (rec + L"\\input.bin").c_str(), L"rb");
	if (!fin) { wprintf(L"нет input.bin\n"); return 2; }
	FILE* fref = NULL; _wfopen_s(&fref, (rec + L"\\fa.bin").c_str(), L"rb");
	FILE* fout = NULL; if (raw) _wfopen_s(&fout, (out + L"\\fa_out.bin").c_str(), L"wb");
	if (fout) setvbuf(fout, NULL, _IOFBF, 4 << 20);

	FrmHdr h{}, hr{};
	std::vector<uint8_t> in, o, ref;
	long long n = 0, cmpFrames = 0, badFrames = 0, badBytes = 0, firstBad = -1;
	double tSum = 0, tMax = 0;
	std::string sec = "  \"per_second\": [";
	long long nextSecUs = 1000000; bool firstSec = true;
	FaStats st{};
	double motZ[FA_ZONES] = {}; long long motZn = 0;
	while (ReadFrame(fin, h, in))
	{
		o.resize(in.size());
		fa.Process(in.data(), h.beams, h.points, h.pitch, g, h.tUs, o.data());
		double a, mx; fa.TakeTiming(a, mx); tSum += a; if (mx > tMax) tMax = mx;
		if (fout) { FrmHdr ho = h; fwrite(&ho, sizeof(ho), 1, fout); fwrite(o.data(), 1, o.size(), fout); }
		if (fref)
		{
			if (ReadFrame(fref, hr, ref))
			{
				cmpFrames++;
				long long bb = 0;
				if (hr.callNo != h.callNo || ref.size() != o.size()) bb = (long long)o.size();
				else for (size_t i = 0; i < o.size(); i++) bb += o[i] != ref[i];
				if (bb) { badFrames++; badBytes += bb; if (firstBad < 0) firstBad = n; }
			}
			else { fclose(fref); fref = NULL; }
		}
		st = fa.Stats();
		if (h.tUs >= 1000000)       // BUGS п.2а: средняя доля движения по зонам (после первой секунды)
		{
			for (int z = 0; z < FA_ZONES; z++) motZ[z] += st.motionZ[z];
			motZn++;
		}
		if (h.tUs >= nextSecUs)
		{
			char b[300];
			sprintf_s(b, "%s\n    {\"t_s\": %.3f, \"frame\": %lld, \"motion_pct\": %.2f, \"suppression\": %.3f, \"settle_s\": %.3f, \"sigma\": %.3f, \"kmin\": %.5f}",
				firstSec ? "" : ",", h.tUs / 1e6, n, st.motionPct, st.suppression, st.settleS, st.sigma, st.kmin);
			sec += b; firstSec = false;
			while (nextSecUs <= h.tUs) nextSecUs += 1000000;
		}
		n++;
	}
	fclose(fin);
	if (fout) fclose(fout);
	if (fref) fclose(fref);
	sec += firstSec ? "],\n" : "\n  ],\n";
	const bool haveRef = GetFileAttributesW((rec + L"\\fa.bin").c_str()) != INVALID_FILE_ATTRIBUTES;
	char b[2048];
	std::string j = "{\n";
	sprintf_s(b, "  \"mode\": \"%s\",\n  \"thr_levels\": %.1f,\n  \"sigma_pct\": %d,\n", p.mode == 1 ? "sigma" : p.mode == 2 ? "zones" : "simple", p.thrLevels, p.sigmaPct); j += b;
	sprintf_s(b, "  \"tau\": %.4f,\n  \"thr\": %.4f,\n  \"win_mm\": %.4f,\n  \"beam_pitch_mm\": %.6f,\n  \"dz_mm\": %.6f,\n  \"geometry_from_header\": %s,\n"
		"  \"frames\": %lld,\n  \"wb\": %d,\n  \"wp\": %d,\n  \"ms_avg\": %.4f,\n  \"ms_max\": %.4f,\n",
		p.tauS, p.thr, p.winMm, g.beamPitchMm, g.dzMm, (gp && gz) ? "true" : "false", n, st.wb, st.wp, n ? tSum / n : 0, tMax);
	j += b;
	j += sec;
	sprintf_s(b, "  \"final\": {\"motion_pct\": %.2f, \"suppression\": %.3f, \"flicker\": %.3f, \"settle_s\": %.3f, \"sigma\": %.3f, \"kmin\": %.5f, \"dt_ms\": %.3f},\n",
		st.motionPct, st.suppression, st.flicker, st.settleS, st.sigma, st.kmin, st.dtMs);
	j += b;
	// BUGS п.2а: зоны глубины
	j += "  \"zones\": [";
	for (int z = 0; z < FA_ZONES; z++)
	{
		const double d0 = (double)(z * st.points / FA_ZONES) * g.dzMm, d1 = (double)((z + 1) * st.points / FA_ZONES) * g.dzMm;
		sprintf_s(b, "%s\n    {\"zone\": %d, \"depth_mm_from\": %.2f, \"depth_mm_to\": %.2f, \"sigma\": %.3f, \"motion_avg_pct\": %.2f, \"suppression\": %.3f}",
			z ? "," : "", z, d0, d1, st.sigmaZ[z], motZn ? motZ[z] / motZn : 0.0, st.suppressionZ[z]);
		j += b;
	}
	j += "\n  ],\n";
	sprintf_s(b, "  \"compare_with_live_fa_bin\": {\"present\": %s, \"frames_compared\": %lld, \"frames_different\": %lld, \"bytes_different\": %lld, \"first_different_frame\": %lld}\n}\n",
		haveRef ? "true" : "false", cmpFrames, badFrames, badBytes, firstBad);
	j += b;
	FILE* fm = NULL;
	if (_wfopen_s(&fm, (out + L"\\metrics.json").c_str(), L"wb") == 0 && fm) { fwrite(j.data(), 1, j.size(), fm); fclose(fm); }
	wprintf(L"%s: кадров %lld, FA %.3f / макс %.3f мс на кадр (окно %d лучей x %d точек; τ %.2f, T %.1f, окно %.2f мм; шаг лучей %.4f мм, dz %.4f мм%s)\n",
		rec.c_str(), n, n ? tSum / n : 0, tMax, st.wb, st.wp, p.tauS, p.thr, p.winMm, g.beamPitchMm, g.dzMm, (gp && gz) ? L"" : L" — геометрия НЕ из header.json");
	wprintf(L"  итог: движение %.1f %%, подавление шума (S/256) %.2f×, мерцание на экране (8 бит) меньше в %.2f×, успокоение %.2f с, σt %.2f\n", st.motionPct, st.suppression, st.flicker, st.settleS, st.sigma);
	wprintf(L"  зоны глубины: мм | σt | движение ср. %% | подавление\n");
	for (int z = 0; z < FA_ZONES; z++)
	{
		const double d0 = (double)(z * st.points / FA_ZONES) * g.dzMm, d1 = (double)((z + 1) * st.points / FA_ZONES) * g.dzMm;
		wchar_t sup[16];
		if (st.suppressionZ[z] >= 999) wcscpy_s(sup, L">99"); else swprintf_s(sup, L"%.1f", st.suppressionZ[z]);
		wprintf(L"    %5.1f–%5.1f | %5.2f | %5.1f | %s\n", d0, d1, st.sigmaZ[z], motZn ? motZ[z] / motZn : 0.0, sup);
	}
	if (haveRef) wprintf(L"  сверка с fa.bin живой программы: кадров %lld, различающихся кадров %lld, байт %lld%s\n", cmpFrames, badFrames, badBytes,
		badFrames == 0 && cmpFrames > 0 ? L" — СОВПАДАЕТ ПОБИТНО" : L"");
	else wprintf(L"  fa.bin в записи нет — сверять не с чем\n");
	wprintf(L"  выход: %s\\metrics.json%s\n", out.c_str(), raw ? L", fa_out.bin" : L"");
	return (haveRef && badFrames) ? 1 : 0;
}
