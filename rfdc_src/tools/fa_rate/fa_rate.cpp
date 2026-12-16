// fa_rate.cpp - check of frame averaging at the acquisition rate (15.12d, C:\rx\TASK_artus_studio_ini_fa_rate_ui.md, A2).
// The same code as ArtUs Studio: ScOwnDisplay::OnIqFrame (here: the "RF" thread of this program, real time stamps)
// -> FA thread (EdanChain::LevelL + EdanFa::ProcessL) -> output thread (LCC -> x -> gray -> map -> hidden window).
// 1) Rate: grids 2075 x 64 (Low: every 6th beam of the 10.12 recording, 0.6 mm) and 2075 x 384 (recording), 150 and 33 frames/s,
//    modes trad1..3 / adaptive (before_lcc, LCC on): FA frames / I/Q given, FA dropped, FA time per frame (level, FA), displayed.
// 2) Traditional 1-3, 150 frames/s, step 40 -> 60 dB (synthetic I = const): tau by fit of the averaged L against the real time stamps
//    and by the 63.2 % crossing; within 5 %.
// 3) Adaptive, 150 frames/s (2075 x 64, 300 frames: still, then 1 beam per 3 frames) and 33 frames/s (2075 x 384, 60 frames):
//    every FA frame (input L and averaged L, via SetFaTap) -> EFA2 dump -> fa_offline --float compares bitwise (run by the .bat).
// fa_rate.exe <out dir> <dump dir>
#include "stdafx.h"
#include <initguid.h>
#include "ScDisplay.h"
#include "EdanChain.h"
#include "..\fa_order\recio.h"
#include <cstdio>
#include <cmath>
#include <chrono>
#include <thread>
#include <mutex>
#include <io.h>
#include <fcntl.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

#pragma pack(push, 1)
struct EfaHdr { char magic[4]; int32_t frames, nx, nz; double tauS, thr, thrLevels, winMm; int32_t sigmaPct, mode; double dxMm, dzMm; };
#pragma pack(pop)

static int g_fails = 0;
static FILE* g_out = nullptr;
static void Out(const char* fmt, ...)
{
	char b[2048]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof(b), fmt, a); va_end(a);
	fputs(b, stdout); if (g_out) fputs(b, g_out);
}

struct Grid { const char* name; int L, R, pitch; double dz, dx; std::vector<std::vector<int16_t>> fr; };

static EdanIqGeom Geom(const Grid& gr)
{
	EdanIqGeom g; g.beams = gr.R; g.samples = gr.L; g.pitchBytes = gr.pitch * 2; g.dzMm = gr.dz; g.dxMm = gr.dx;
	g.x0Mm = -19.2; g.xStepMm = gr.dx; g.z0Mm = 0;
	return g;
}

// shifted copy: content moves by sx beams (edge beam repeated)
static void ShiftX(const std::vector<int16_t>& src, int pitch, int L, int R, int sx, std::vector<int16_t>& dst)
{
	dst.assign(src.size(), 0);
	for (int c = 0; c < R; c++)
	{
		const int cs = (std::min)((std::max)(c - sx, 0), R - 1);
		memcpy(&dst[(size_t)c * pitch], &src[(size_t)cs * pitch], sizeof(int16_t) * pitch);
	}
}

struct RunRes { long long given = 0, queued = 0, faFrames = 0, dropped = 0, displayed = 0; double faAvg = 0, faMax = 0, levAvg = 0, levMax = 0, fpsReal = 0, dtMean = 0; };

// feed frames at fps through OnIqFrame (sleep_until on a 1 ms timer)
static RunRes Run(ScOwnDisplay& d, const std::vector<const std::vector<int16_t>*>& frames, const EdanIqGeom& g, double fps)
{
	RunRes r;
	d.ResetEdanFa();
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	EdanStatus s0 = d.GetEdanStatus(0);
	auto t0 = std::chrono::steady_clock::now();
	const long long stepUs = (long long)std::llround(1e6 / fps);
	for (size_t k = 0; k < frames.size(); k++)
	{
		std::this_thread::sleep_until(t0 + std::chrono::microseconds(stepUs * (long long)k));
		d.OnIqFrame((const BYTE*)frames[k]->data(), frames[k]->size() * 2, g);
	}
	const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	std::this_thread::sleep_for(std::chrono::milliseconds(400));
	EdanStatus s1 = d.GetEdanStatus(0);
	r.given = (long long)frames.size();
	r.queued = s1.faQueued - s0.faQueued; r.faFrames = s1.faThFrames - s0.faThFrames; r.dropped = s1.faDropped - s0.faDropped;
	r.displayed = s1.displayed - s0.displayed;
	r.faAvg = s1.faMsAvg; r.faMax = s1.faMsMax; r.levAvg = s1.faLevelMsAvg; r.levMax = s1.faLevelMsMax;
	r.fpsReal = (frames.size() - 1) / (std::max)(secs, 1e-6);
	return r;
}

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_BINARY);
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) { printf("AfxWinInit failed\n"); return 2; }
	timeBeginPeriod(1);
	const std::wstring out = argc > 1 ? argv[1] : L".", dumps = argc > 2 ? argv[2] : L".";
	_wfopen_s(&g_out, (out + L"\\fa_rate.txt").c_str(), L"wb");
	ScLogInit(out + L"\\fa_rate_sc_interp.log");

	// frames: 2075 x 384 (recording 10.12) and 2075 x 64 (every 6th beam)
	Grid g384{ "2075 x 384 (High, recording 10.12, 0.1 mm)", 2075, 384, 0, 0.01925, 0.1, {} };
	if (!RioLoad(kRioRec, 2075, 384, g384.fr, g384.pitch)) { Out("ERROR: recording\n"); return 2; }
	Grid g64{ "2075 x 64 (Low: every 6th beam, 0.6 mm)", 2075, 64, g384.pitch, 0.01925, 0.6, {} };
	for (auto& f : g384.fr)
	{
		std::vector<int16_t> d((size_t)g384.pitch * 64);
		for (int j = 0; j < 64; j++) memcpy(&d[(size_t)j * g384.pitch], &f[(size_t)(6 * j) * g384.pitch], sizeof(int16_t) * g384.pitch);
		g64.fr.push_back(std::move(d));
	}
	Out("frames: %zu of %s; %zu of %s\n", g384.fr.size(), g384.name, g64.fr.size(), g64.name);

	EdanProfile cal, tgt; std::wstring err;
	cal.Load(kRioCal, &err); tgt.Load(kRioTgt, &err);
	CWnd host;
	host.CreateEx(0, AfxRegisterWndClass(0), L"fa_rate", WS_POPUP, CRect(0, 0, 1000, 800), NULL, 0);
	ScOwnDisplay disp;
	disp.CreateDisplay(&host, CRect(0, 0, 1000, 800));
	// map as in edanlive (128 lines of 0.3 mm, window 1000 x 800)
	ScMap nat; nat.width = 1000; nat.height = 800; nat.beams = 128; nat.points = 1040; nat.pitch = 1040;
	{
		const double pitchN = 0.3, dzN = 0.0385, Wmm = 128 * pitchN, Hmm = 1039 * dzN;
		const double s = (std::min)(nat.width / Wmm, nat.height / Hmm), x0 = (nat.width - Wmm * s) / 2;
		nat.u.assign(nat.width, -1); nat.v.assign(nat.height, -1);
		for (int x = 0; x < nat.width; x++) { double uu = (x + 0.5 - x0) / s / pitchN - 0.5; if (uu >= -0.5 && uu <= 127.5) nat.u[x] = (float)(std::min)((std::max)(uu, 0.0), 127.0); }
		for (int y = 0; y < nat.height; y++) { double v = (y / s) / dzN; if (v <= 1039) nat.v[y] = (float)v; }
		for (int i = 0; i < 128; i++) nat.lineXmm.push_back((float)(-19.05 + i * pitchN));
		nat.beamPitchMm = pitchN; nat.dzMm = dzN; nat.layoutMode = 1; nat.scalePxPerMm = s; nat.fillOutside = true;
		nat.BuildKernels();
	}
	disp.SetMap(std::make_shared<ScMap>(nat));
	disp.SetEdanProfiles(cal, tgt);
	EdanParams p;
	p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 13; p.lcc.detailDr = 94; p.lcc.k = p.lcc.c.KFor(p.dr, 94); p.lcc.windowMm = 2.5;
	disp.SetEdanParams(p);
	disp.SetEdanThreads(4);
	disp.SetMaxFps(60);
	disp.SetEnabled(true);
	disp.SetEdan(true);

	// ---- 1) rate ----
	Out("\n1) FA at the acquisition rate (order before_lcc, LCC on, 4 threads, output max 60 frames/s)\n");
	Out("| grid | rate set, fr/s | rate real, fr/s | mode | I/Q given | to FA thread | FA frames | FA / given, %% | FA dropped | displayed | level L ms avg / max | FA ms avg / max | result |\n");
	Out("|---|---|---|---|---|---|---|---|---|---|---|---|---|\n");
	const int modes[4] = { EDAN_FA_TRAD1, EDAN_FA_TRAD2, EDAN_FA_TRAD3, EDAN_FA_ADAPTIVE };
	for (Grid* gr : { &g64, &g384 })
		for (double fps : { 150.0, 33.0 })
			for (int m : modes)
			{
				EdanFaParams fap; fap.mode = m; fap.order = EDAN_FA_BEFORE_LCC;
				disp.SetEdanFa(fap);
				const int n = fps > 100 ? 450 : 100;      // 3 s
				std::vector<const std::vector<int16_t>*> seq;
				for (int k = 0; k < n; k++) seq.push_back(&gr->fr[k % gr->fr.size()]);
				const RunRes r = Run(disp, seq, Geom(*gr), fps);
				const double pct = 100.0 * r.faFrames / (std::max)(1LL, r.given);
				const bool ok = pct >= 99.0 && r.dropped == 0;
				const bool must = !(gr == &g384 && fps > 100);      // 384 lines at 150 fr/s does not exist on the device (High: about 33 fr/s): stress only
				if (!ok && must) g_fails++;
				Out("| %s | %.0f | %.1f | %S | %lld | %lld | %lld | %.1f | %lld | %lld | %.2f / %.2f | %.2f / %.2f | %s |\n", gr == &g64 ? "2075x64" : "2075x384", fps, r.fpsReal, EdanFaModeName(m),
					r.given, r.queued, r.faFrames, pct, r.dropped, r.displayed, r.levAvg, r.levMax, r.faAvg, r.faMax, ok ? "OK" : (must ? "FAILED" : "stress only (not a device mode)"));
			}
	// after_gray at 150 fr/s for comparison: FA works on displayed frames only
	{
		EdanFaParams fap; fap.mode = EDAN_FA_TRAD2; fap.order = EDAN_FA_AFTER_GRAY;
		disp.SetEdanFa(fap);
		std::vector<const std::vector<int16_t>*> seq;
		for (int k = 0; k < 450; k++) seq.push_back(&g64.fr[k % g64.fr.size()]);
		EdanStatus a0 = disp.GetEdanStatus(0);
		const RunRes r = Run(disp, seq, Geom(g64), 150);
		EdanStatus a1 = disp.GetEdanStatus(0);
		Out("for comparison, after_gray trad2, 2075x64, %.1f fr/s: I/Q given %lld, FA thread frames %lld (off for after_gray), Edan frames computed (= averaged, display rate) %lld, displayed %lld\n",
			r.fpsReal, r.given, r.faFrames, a1.frames - a0.frames, r.displayed);
	}

	// ---- 2) tau of Traditional 1-3 at 150 fr/s ----
	Out("\n2) Traditional 1-3, 150 frames/s, step of L 40.04 -> 60.00 dB (I = 100 -> 1000, Q = 0), 2075 x 64; averaged L of sample (1000, 32) via SetFaTap\n");
	Out("| mode | tau set, ms | frames after step | mean dt, ms | tau fit, ms | dev, %% | 63.2 %% crossing, ms | dev, %% | result |\n|---|---|---|---|---|---|---|---|---|\n");
	{
		auto mk = [&](int16_t a) { std::vector<int16_t> f((size_t)g64.pitch * 64, 0); for (int c = 0; c < 64; c++) for (int l = 0; l < 2075; l++) f[(size_t)c * g64.pitch + 2 + 2 * l] = a; return f; };
		const std::vector<int16_t> fa = mk(100), fb = mk(1000);
		const double A = 20 * std::log10(100.0 + 0.5), B = 20 * std::log10(1000.0 + 0.5);
		for (int m = EDAN_FA_TRAD1; m <= EDAN_FA_TRAD3; m++)
		{
			EdanFaParams fap; fap.mode = m; fap.order = EDAN_FA_BEFORE_LCC;
			disp.SetEdanFa(fap);
			std::mutex tl; std::vector<std::pair<long long, double>> tv;
			disp.SetFaTap([&](const std::vector<float>&, const std::vector<float>& avg, const EdanIqGeom& g, long long t)
			{
				std::lock_guard<std::mutex> l(tl); tv.push_back({ t, avg[(size_t)1000 * g.beams + 32] });
			});
			std::vector<const std::vector<int16_t>*> seq;
			for (int k = 0; k < 60; k++) seq.push_back(&fa);
			for (int k = 0; k < 90; k++) seq.push_back(&fb);
			const RunRes r = Run(disp, seq, Geom(g64), 150);
			disp.SetFaTap(nullptr);
			// step: first frame whose output moved from A
			size_t s = 0; while (s < tv.size() && std::fabs(tv[s].second - A) < 1e-3) s++;
			double sumDt = 0, sumLn = 0; int cnt = 0; double cross = -1, dtSum = 0; int dtN = 0;
			for (size_t i = s; i < tv.size(); i++)
			{
				const double e0 = B - tv[i - 1].second, e1 = B - tv[i].second, dt = (tv[i].first - tv[i - 1].first) / 1000.0;
				dtSum += dt; dtN++;
				if (e0 > 0.01 * (B - A) && e1 > 0) { sumDt += dt; sumLn += std::log(e0 / e1); cnt++; }
				const double f0 = (tv[i - 1].second - A) / (B - A), f1 = (tv[i].second - A) / (B - A);
				if (cross < 0 && f1 >= 1 - std::exp(-1.0))
				{
					// log-linear between the two frames; time from the last frame before the step
					const double l0 = std::log(1 - f0), l1 = std::log(1 - f1), lt = -1.0;
					cross = (tv[i - 1].first - tv[s - 1].first) / 1000.0 + dt * (lt - l0) / (l1 - l0);
				}
			}
			const double tauSet = fap.tauMs[m - EDAN_FA_TRAD1], tauFit = sumLn > 0 ? sumDt / sumLn : 0;
			const double d1 = 100 * (tauFit - tauSet) / tauSet, d2 = 100 * (cross - tauSet) / tauSet;
			const bool ok = cnt > 2 && std::fabs(d1) <= 5 && std::fabs(d2) <= 5 && r.dropped == 0;
			if (!ok) g_fails++;
			Out("| %S | %g | %d | %.2f | %.2f | %+.2f | %.2f | %+.2f | %s |\n", EdanFaModeName(m), tauSet, cnt, dtN ? dtSum / dtN : 0, tauFit, d1, cross, d2, ok ? "OK" : "FAILED");
		}
	}

	// ---- 3) Adaptive: every FA frame -> EFA2 dump for fa_offline --float ----
	Out("\n3) Adaptive (before_lcc): every frame of the FA thread -> EFA2 dump -> fa_offline --float (see fa_rate_offline.txt)\n");
	{
		EdanFaParams fap; fap.mode = EDAN_FA_ADAPTIVE; fap.order = EDAN_FA_BEFORE_LCC;
		const FaParams ap = fap.AdParams(0);
		struct Case { const char* name; const wchar_t* file; Grid* gr; double fps; int n; };
		const Case cs[2] = { { "2075x64, 150 fr/s, 300 frames (150 still, then 1 beam = 0.6 mm per 3 frames)", L"adaptive_64_150", &g64, 150, 300 },
		                     { "2075x384, 33 fr/s, 60 frames (30 still, then 1 beam = 0.1 mm per frame)", L"adaptive_384_33", &g384, 33, 60 } };
		for (const Case& c : cs)
		{
			std::vector<std::vector<int16_t>> own;
			own.reserve(c.n);
			for (int k = 0; k < c.n; k++)
			{
				const auto& src = c.gr->fr[k % c.gr->fr.size()];
				const int sx = k < c.n / 2 ? 0 : (c.gr == &g64 ? (k - c.n / 2) / 3 + 1 : k - c.n / 2 + 1);
				std::vector<int16_t> d; ShiftX(src, c.gr->pitch, c.gr->L, c.gr->R, sx, d); own.push_back(std::move(d));
			}
			std::vector<const std::vector<int16_t>*> seq;
			for (auto& f : own) seq.push_back(&f);
			disp.SetEdanFa(EdanFaParams());          // off: FA anew
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			disp.SetEdanFa(fap);
			std::mutex tl; std::vector<long long> ts; std::vector<std::vector<float>> ins, outs;
			ins.reserve(c.n); outs.reserve(c.n);
			disp.SetFaTap([&](const std::vector<float>& inL, const std::vector<float>& avg, const EdanIqGeom&, long long t)
			{
				std::lock_guard<std::mutex> l(tl); ts.push_back(t); ins.push_back(inL); outs.push_back(avg);
			});
			const RunRes r = Run(disp, seq, Geom(*c.gr), c.fps);
			disp.SetFaTap(nullptr);
			// EFA2: header, per frame int64 t + L floats; reference .efo2: averaged L per frame
			EfaHdr h{}; memcpy(h.magic, "EFA2", 4); h.frames = (int32_t)ts.size(); h.nx = c.gr->L; h.nz = c.gr->R;
			h.tauS = ap.tauS; h.thr = ap.thr; h.thrLevels = ap.thrLevels; h.winMm = ap.winMm; h.sigmaPct = ap.sigmaPct; h.mode = ap.mode; h.dxMm = c.gr->dz; h.dzMm = c.gr->dx;
			FILE* fi = nullptr; FILE* fo = nullptr;
			_wfopen_s(&fi, (dumps + L"\\" + c.file + L".efa").c_str(), L"wb");
			_wfopen_s(&fo, (dumps + L"\\" + c.file + L".efo2").c_str(), L"wb");
			if (fi) { fwrite(&h, sizeof(h), 1, fi); for (size_t i = 0; i < ts.size(); i++) { fwrite(&ts[i], 8, 1, fi); fwrite(ins[i].data(), sizeof(float), ins[i].size(), fi); } fclose(fi); }
			if (fo) { for (auto& o : outs) fwrite(o.data(), sizeof(float), o.size(), fo); fclose(fo); }
			const bool ok = (long long)ts.size() == r.given && r.dropped == 0;
			if (!ok) g_fails++;
			Out("   %s: I/Q given %lld, FA frames (tap) %zu, dropped %lld, real rate %.1f fr/s; dump %S.efa / .efo2 -> %s\n", c.name, r.given, ts.size(), r.dropped, r.fpsReal, c.file, ok ? "all frames in the dump" : "FAILED");
		}
	}

	disp.SetEnabled(false);
	disp.Shutdown();
	host.DestroyWindow();
	timeEndPeriod(1);
	Out("\nRESULT: %s (failures %d)\n", g_fails ? "FAILED" : "ALL CHECKS PASSED", g_fails);
	if (g_out) fclose(g_out);
	return g_fails ? 1 : 0;
}
