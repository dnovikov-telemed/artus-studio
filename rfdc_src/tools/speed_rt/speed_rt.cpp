// speed_rt.cpp - real-time test of the compound presets in the live path (TASK_artus_studio_speed.md, section 4), without the device:
// ScOwnDisplay::OnIqFrame (as the RF thread) -> FA thread (AciCompound Intake / Output) -> output thread (LCC, raster, ScInterp render,
// SetDIBitsToDevice), the same code as ArtUs Studio (template: tools\compound_load). Subframes: COMP1 20.01.41 (High, 50 mm, 384 x 2595,
// 0 / -10 / +10 deg, point 4), the first 18 (6 whole cycles) fed in a loop with the period given (real time, sleep_until).
// 24.12 (TASK_artus_studio_tracking_latency.md, 3.3 and 5): cases from cases.txt (one per line: <preset> <compound threads> <mc_axial_avg>
// <period ms> <seconds>; '#' - comment), output window 1250 x 875 as in the program (Usgfw2 image area), LCC on; reported per case:
// outputs per second, skipped, lost, resets, Intake / Output mean and 95 %, input to screen latency (mean / 95 % / max) and picture age
// before update, with its parts (queue, compound, wait for the output thread, output). Not simulated: the SDK (acquisition, Usgfw2
// scan converter and its window) - see the report.
// Usage: speed_rt.exe <out dir> <cases file>
#include "stdafx.h"
#include <initguid.h>
#include "ScDisplay.h"
#include "AciChain.h"
#include "AciCompound.h"
#include "AciSimd.h"
#include "ScD3D.h"      // 24.12c: test hooks (WARP, simulated device loss)
#include <cstdio>
#include <cstdarg>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <thread>
#include <io.h>
#include <fcntl.h>
#include <map>

static FILE* g_rep = nullptr;
static int g_fail = 0;
static void P(const wchar_t* f, ...) { va_list a; va_start(a, f); vwprintf(f, a); va_end(a); if (g_rep) { va_start(a, f); vfwprintf(g_rep, f, a); va_end(a); fflush(g_rep); } }

struct Preset { const wchar_t* name; int rule, target; double gmax; bool mc; int geom; };
static const Preset kPresets[] = {
	{ L"Mean", ACI_RULE_MEAN, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },
	{ L"Steady", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 0.0, false, ACI_COMP_CORRECTED },
	{ L"PyramidDB", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },     // the old Sharp
	{ L"Smooth", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 0.3, false, ACI_COMP_CORRECTED },
	{ L"Tracking", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 1.0, true, ACI_COMP_CORRECTED },
	{ L"SDKpyramid", ACI_RULE_SDK_PYRAMID, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },
	{ L"SDKoriginal", ACI_RULE_SDK_PYRAMID, ACI_GT_CENTER, 1.0, false, ACI_COMP_NAIVE } };

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) return 2;
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\tracking_latency";
	const std::wstring casesFn = argc > 2 ? argv[2] : L"C:\\rx\\rfdc_src\\tools\\speed_rt\\cases.txt";
	_wfopen_s(&g_rep, (out + L"\\speed_rt.txt").c_str(), L"w, ccs=UTF-8");
	ScLogInit(out + L"\\speed_rt_sc_interp.log");
	// 24.12 (TASK_artus_studio_speed2.md): optional columns after <seconds>: <simd auto|sse2> <cpus 0 = all | N first logical CPUs>
	// <axial_avg 1..3> <renderer gdi|d3d11>
	// 24.12c (TASK_artus_studio_fa_single.md): + <fa off|trad1..3|adaptive> <map 0|1 (F3 motion map)> <test - | warp | loseN (Present N -> device removed)>
	struct Case { std::wstring preset; int thr = 8, ax = 1; double period = 22.2; int secs = 120; std::wstring simd = L"auto"; int cpus = 0, axAll = 1; std::wstring rend = L"gdi"; int fps = 60, athr = 4;
		std::wstring fa = L"off"; int map = 0; std::wstring test = L"-"; int beams = 0; };     // + <max_fps> <[aci] threads>
	// 25.12 (TASK_artus_studio_noise.md, item 5): + <beams 0 = 384 of the record | N - every 384/N-th beam (Medium 96 / Low 64)>
	std::vector<Case> cases;
	{
		FILE* cf = nullptr; _wfopen_s(&cf, casesFn.c_str(), L"r");
		if (!cf) { P(L"cannot open %s\n", casesFn.c_str()); return 2; }
		wchar_t ln[256];
		while (fgetws(ln, 256, cf))
		{
			if (ln[0] == L'#' || ln[0] == L'\n' || ln[0] == L'\r') continue;
			wchar_t pn[64] = L"", sm[16] = L"auto", rn[16] = L"gdi", fn[16] = L"off", tn[16] = L"-"; Case c;
			const int nf = swscanf_s(ln, L"%63s %d %d %lf %d %15s %d %d %15s %d %d %15s %d %15s %d", pn, 64, &c.thr, &c.ax, &c.period, &c.secs, sm, 16, &c.cpus, &c.axAll, rn, 16, &c.fps, &c.athr,
				fn, 16, &c.map, tn, 16, &c.beams);
			if (nf >= 5) { c.preset = pn; c.simd = sm; c.rend = rn; c.fa = fn; c.test = tn; cases.push_back(c); }
		}
		fclose(cf);
	}
	const wchar_t* rec = L"C:\\rx\\recordings\\COMP1\\20.01.41_21-12-2026_L15-7H40-A5.bin";
	FILE* fp = nullptr; _wfopen_s(&fp, rec, L"rb"); if (!fp) { P(L"cannot open %s\n", rec); return 2; }
	fseek(fp, 0, SEEK_END); const long fsz = ftell(fp); fseek(fp, 0, SEEK_SET);
	std::vector<char> rd(fsz); fread(rd.data(), 1, fsz, fp); fclose(fp);
	struct Fr { std::vector<BYTE> buf; AciIqGeom g; };
	std::vector<Fr> frames;
	int L = 0, R = 0, pitchBytes = 0;
	size_t off = 6;
	while (off + 52 <= rd.size() && frames.size() < 18)
	{
		const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
		const int fL = A[7], fR = A[8], bits = A[10], Pp = (std::max)(1, A[12]);
		if (bits != 32 || Pp != 1 || A[4] != 4) break;
		L = fL; R = fR; pitchBytes = 4 * (L + 2);
		const int32_t* pos = (const int32_t*)(rd.data() + off); off += 12 * (size_t)R + 4 * (size_t)R;
		const int16_t* x = (const int16_t*)(rd.data() + off); off += 2 * 2 * (size_t)L * R;
		if (off > rd.size()) break;
		Fr f; f.buf.assign((size_t)pitchBytes * R, 0);
		for (int c = 0; c < R; c++)
		{
			int16_t* d = (int16_t*)(f.buf.data() + (size_t)c * pitchBytes);
			for (int l = 0; l < L; l++) { d[2 + 2 * l] = x[(size_t)c * L + l]; d[3 + 2 * l] = x[(size_t)L * R + (size_t)c * L + l]; }
		}
		auto bx = std::make_shared<std::vector<double>>(R);
		for (int c = 0; c < R; c++) (*bx)[c] = pos[3 * c] / 10.0 / 100.0;
		f.g.beams = R; f.g.samples = L; f.g.pitchBytes = pitchBytes; f.g.dzMm = 25e-9 * 1540.0 / 2.0 * 1000.0; f.g.z0Mm = A[11];
		f.g.x0Mm = (*bx)[0]; f.g.xStepMm = ((*bx)[R - 1] - (*bx)[0]) / (R - 1); f.g.dxMm = fabs(f.g.xStepMm);
		f.g.angleRad = pos[2] / 1e6; f.g.angleOk = true; f.g.beamX = bx; f.g.subFrames = 3;
		f.g.subIndex = (int)frames.size() % 3;
		frames.push_back(std::move(f));
	}
	P(L"speed_rt (TASK_artus_studio_tracking_latency.md): live path ScOwnDisplay without the device, [aci] threads 4, CPU threads %u\n"
		L"COMP1 20.01.41: %zu subframes %d x %d (6 cycles 0 / -10 / +10 deg), fed in a loop; LCC on, FA off; output window 1250 x 875, max_fps 60\n"
		L"latency = shown (after SetDIBitsToDevice) - arrival of the newest subframe in OnIqFrame; age = next shown - that arrival\n",
		std::thread::hardware_concurrency(), frames.size(), L, R);
	if (frames.size() < 18) return 2;
	// 25.12 (item 5): lower line density - every st-th beam of the record (384 / 96 = 4, 384 / 64 = 6), x step and beam x accordingly
	std::map<int, std::vector<Fr>> dec;
	auto Decim = [&](int nb) -> const std::vector<Fr>&
	{
		auto itd = dec.find(nb);
		if (itd != dec.end()) return itd->second;
		std::vector<Fr>& o = dec[nb];
		const int st = (std::max)(1, R / nb);
		for (const Fr& f : frames)
		{
			Fr d; d.g = f.g;
			const int B = R / st;
			d.buf.assign((size_t)pitchBytes * B, 0);
			auto bx = std::make_shared<std::vector<double>>(B);
			for (int c = 0; c < B; c++)
			{
				memcpy(d.buf.data() + (size_t)c * pitchBytes, f.buf.data() + (size_t)(c * st) * pitchBytes, pitchBytes);
				(*bx)[c] = (*f.g.beamX)[(size_t)c * st];
			}
			d.g.beams = B; d.g.beamX = bx; d.g.x0Mm = (*bx)[0]; d.g.xStepMm = ((*bx)[B - 1] - (*bx)[0]) / (B - 1); d.g.dxMm = fabs(d.g.xStepMm);
			o.push_back(std::move(d));
		}
		return o;
	};

	// native map as in the program: 1250 x 875 window, Usgfw2 lines 128 x 1040 (geometry for BuildAciMap only)
	ScMap nat; nat.width = 1250; nat.height = 875; nat.beams = 128; nat.points = 1040; nat.pitch = 1040;
	const double pitchN = 0.3, dzN = 0.0481, Wmm = 128 * pitchN, Hmm = 1039 * dzN;
	const double s = (std::min)(nat.width / Wmm, nat.height / Hmm), x0 = (nat.width - Wmm * s) / 2;
	nat.u.assign(nat.width, -1); nat.v.assign(nat.height, -1);
	for (int x = 0; x < nat.width; x++) { double uu = (x + 0.5 - x0) / s / pitchN - 0.5; if (uu >= -0.5 && uu <= 127.5) nat.u[x] = (float)(std::min)((std::max)(uu, 0.0), 127.0); }
	for (int y = 0; y < nat.height; y++) { double v = (y / s) / dzN; if (v <= 1039) nat.v[y] = (float)v; }
	for (int i = 0; i < 128; i++) nat.lineXmm.push_back((float)(-19.05 + i * pitchN));
	nat.beamPitchMm = pitchN; nat.dzMm = dzN; nat.layoutMode = 1; nat.scalePxPerMm = s; nat.fillOutside = true;
	nat.BuildKernels();
	AciProfile cal, tgt, np; std::wstring err;
	cal.Load(L"C:\\rx\\calib\\active\\calib_L15-7H40-A5_10MHz_P0_F18.csv", &err); tgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err);
	const bool nok = np.Load(L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\noise_L15-7H40-A5_10MHz_High.csv", &err);

	CWnd host;
	host.CreateEx(0, AfxRegisterWndClass(0), L"speed_rt", WS_POPUP, CRect(0, 0, 1250, 875), NULL, 0);
	ScOwnDisplay disp;
	disp.CreateDisplay(&host, CRect(0, 0, 1250, 875));
	disp.SetMap(std::make_shared<ScMap>(nat));
	disp.SetAciProfiles(cal, tgt);
	AciParams p; p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.windowMm = 2.5; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr);
	disp.SetAciParams(p);
	AciFaParams fap; disp.SetAciFa(fap);
	if (nok) disp.SetCompoundNoise(np.z, np.v);
	disp.SetCompoundFreq(10e6);
	disp.SetAciThreads(4); disp.SetMaxFps(60); disp.SetEnabled(true); disp.SetAci(true);

	P(L"\n%-11s %3s %2s %6s %5s | %6s %6s %5s %4s %4s | %13s | %13s | %20s | %13s | %25s\n", L"preset", L"thr", L"ax", L"period", L"secs", L"fed", L"out/s", L"skip%",
		L"lost", L"rst", L"intake avg/95", L"output avg/95", L"latency avg/95/max", L"age avg/95", L"parts queue/comp/wait/draw");
	for (const Case& cs : cases)
	{
		const Preset* pr = nullptr;
		for (const Preset& q : kPresets) if (cs.preset == q.name) pr = &q;
		if (!pr) { P(L"unknown preset %s\n", cs.preset.c_str()); g_fail++; continue; }
		AciCompParams cp; cp.gate = true; cp.rule = pr->rule; cp.gateTarget = pr->target; cp.gateMax = pr->gmax; cp.motionComp = pr->mc; cp.geom = pr->geom;
		cp.mcAxialAvg = cs.ax;
#ifdef ACI_HAS_AXIAL_AVG
		cp.axialAvg = cs.axAll;
		{ AciParams pc = p; pc.axialAvg = cs.axAll; disp.SetAciParams(pc); }     // the FA thread takes axial_avg from the chain parameters
#endif
		AciSimdForce(_wcsicmp(cs.simd.c_str(), L"sse2") == 0 ? 0 : -1);
		{	// 24.12: N first logical CPUs (the weak laptop: 4)
			DWORD_PTR pm = 0, sm = 0; GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm);
			DWORD_PTR m = sm;
			if (cs.cpus > 0 && cs.cpus < 64) m = sm & (((DWORD_PTR)1 << cs.cpus) - 1);
			SetProcessAffinityMask(GetCurrentProcess(), m ? m : sm);
		}
		{	// 24.12c: FA mode of the ACI chain (before LCC, defaults) and the motion map
			AciFaParams fq; const int fm = AciFaModeFromName(cs.fa.c_str()); fq.mode = fm < 0 ? ACI_FA_OFF : fm;
			disp.SetAciFa(fq); disp.SetMotionMap(cs.map != 0);
		}
		const bool tWarp = _wcsicmp(cs.test.c_str(), L"warp") == 0;
		const int tLose = _wcsnicmp(cs.test.c_str(), L"lose", 4) == 0 ? _wtoi(cs.test.c_str() + 4) : 0;
		// 25.12 (item 5): test thin0 | thin1 | thin2 - Tracking thinning off / whole sets thrown away / estimate on every n-th set; else the default
		static const int thinDef = disp.TrackingThin();
		disp.SetTrackingThin(_wcsnicmp(cs.test.c_str(), L"thin", 4) == 0 ? _wtoi(cs.test.c_str() + 4) : thinDef);
#ifdef SC_HAS_RENDERER
		const bool rd3d = _wcsnicmp(cs.rend.c_str(), L"d3d11", 5) == 0, rchk = _wcsicmp(cs.rend.c_str(), L"d3d11check") == 0;
		disp.SetRenderer(0);     // 24.12c: a new Direct3D device for every case (test hooks are taken at Init)
		std::this_thread::sleep_for(std::chrono::milliseconds(400));
		ScD3DOut::TestSet(tWarp, tLose);
		disp.SetRendererCheck(rchk);
		disp.SetRenderer(rd3d ? 1 : 0);
		const ScOwnDisplay::RendCheck rc0 = disp.GetRendererCheck();
#endif
		disp.SetMaxFps(cs.fps); disp.SetAciThreads(cs.athr);
		disp.SetCompThreads(cs.thr);
		disp.SetCompound(cp);
		std::this_thread::sleep_for(std::chrono::milliseconds(1700));     // compound not active: buffer reset, new case
		AciCompStatus c0;
		const auto t0 = std::chrono::steady_clock::now();
		const long long warm = 30, n = warm + (long long)(cs.secs * 1000.0 / cs.period + 0.5);
		auto cpuNow = []() { FILETIME a, b, k, u; GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
			return ((double)(((ULONGLONG)k.dwHighDateTime << 32) | k.dwLowDateTime) + (double)(((ULONGLONG)u.dwHighDateTime << 32) | u.dwLowDateTime)) * 1e-7; };
		double cpu0 = 0; auto tc0 = t0;
		// 25.12 (item 5): latency and the queue maximum every 10 s (slot 1) - growth with time
		const long long win = (std::max)(1LL, (long long)(10000.0 / cs.period + 0.5));
		std::wstring byWin;
		const std::vector<Fr>& fs = cs.beams > 0 ? Decim(cs.beams) : frames;
		for (long long k = 0; k < n; k++)
		{
			if (k == warm) { c0 = disp.GetCompStatus(2); disp.GetCompStatus(1); cpu0 = cpuNow(); tc0 = std::chrono::steady_clock::now(); }
			if (k > warm && (k - warm) % win == 0)
			{
				const AciCompStatus w = disp.GetCompStatus(1);
				wchar_t wb[64]; swprintf_s(wb, L" %.0f/%d/%.0f", w.latMsAvg, w.queueMax, w.outPerS); byWin += wb;
			}
			const Fr& f = fs[(size_t)(k % (long long)fs.size())];
			disp.OnIqFrame(f.buf.data(), f.buf.size(), f.g);
			std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)((k + 1) * cs.period * 1000.0)));
		}
		const double runS = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() - warm * cs.period / 1000.0;
		const AciCompStatus c1 = disp.GetCompStatus(2);
		const double cpuS = cpuNow() - cpu0, wallS = std::chrono::duration<double>(std::chrono::steady_clock::now() - tc0).count();
		const unsigned ncpu = (std::max)(1u, std::thread::hardware_concurrency());
		std::this_thread::sleep_for(std::chrono::milliseconds(800));
		const long long fed = n - warm, outs = c1.outputs - c0.outputs, skipped = c1.outSkipped - c0.outSkipped;
		const long long lost = c1.subLost - c0.subLost, resets = c1.resets - c0.resets;
		const double skipPct = (outs + skipped) > 0 ? 100.0 * skipped / (double)(outs + skipped) : 0.0;
		P(L"%-11s %3d %2d %6.1f %5d | %6lld %6.1f %5.1f %4lld %4lld | %6.2f %6.2f | %6.2f %6.2f | %6.1f %6.1f %6.1f | %6.1f %6.1f | %5.1f %5.1f %5.1f %5.1f (n %lld, rows %d)%s%s\n",
			pr->name, cs.thr, cs.ax, cs.period, cs.secs, fed, outs / (std::max)(1e-9, runS), skipPct, lost, resets,
			c1.intakeMsAvg, c1.intakeMsP95, c1.outMsAvg, c1.outMsP95, c1.latMsAvg, c1.latMsP95, c1.latMsMax, c1.ageMsAvg, c1.ageMsP95,
			c1.latQueueMs, c1.latCompMs, c1.latWaitMs, c1.latDrawMs, c1.latN, c1.outRows,
			resets ? L"  last reset: " : L"", resets ? c1.lastReset.c_str() : L"");
		P(L"            max_fps %d, [aci] threads %d, beams %d\n", cs.fps, cs.athr, cs.beams > 0 ? cs.beams : R);
		P(L"            every 10 s latency avg ms / queue max / outputs per s:%s\n", byWin.c_str());
		P(L"            tracking thinning mode %d: %s; estimate accepted (last) %s, speed %.0f mm/s, correlation %.2f\n", disp.TrackingThin(),
			c1.mcSetNote.empty() ? L"every set used" : c1.mcSetNote.c_str(), c1.mcAccepted ? L"yes" : L"no", c1.mcSpeedMmS, c1.mcCorr);
		{	// 24.12c: FA of the ACI chain - what the Frame Averaging tab shows
			const AciStatus fs = disp.GetAciFaLive();
			P(L"            FA %s (map %d, test %s): mode %d, frames %lld, interval %.1f ms, new-frame weight %.3f..%.3f, moving %.1f %%\n",
				cs.fa.c_str(), cs.map, cs.test.c_str(), fs.faMode, fs.faFrames, fs.faDtMs, fs.faKLo, fs.faKHi, fs.faMotionPct);
		}
		P(L"            simd %s, cpus %s, axial_avg %d, renderer %s | CPU of the process %.1f %% of %u logical CPUs (%.2f cores)\n",
			AciSimdName(), cs.cpus > 0 ? std::to_wstring(cs.cpus).c_str() : L"all", cs.axAll, cs.rend.c_str(), 100.0 * cpuS / (std::max)(1e-9, wallS) / ncpu, ncpu, cpuS / (std::max)(1e-9, wallS));
#ifdef SC_HAS_RENDERER
		{
			std::wstring rm; bool re = false;
			while (disp.TakeRendererMsg(rm, re)) P(L"            renderer message%s: %s\n", re ? L" (ERROR)" : L"", rm.c_str());
			P(L"            renderer in use: %s\n", disp.RendererActive() == 1 ? L"Direct3D 11" : L"GDI");
			if (tLose > 0)
			{	// 24.12c: simulated device loss - GDI in use, scanning (outputs) not stopped
				const bool ok = disp.RendererActive() == 0 && outs > 0;
				P(L"            -> simulated device loss: GDI in use and outputs continue (%lld): %s\n", outs, ok ? L"OK" : L"FAILED");
				if (!ok) g_fail++;
			}
			else if (rd3d && disp.RendererActive() != 1) { P(L"            -> Direct3D 11 asked, GDI in use: FAILED\n"); g_fail++; }
			if (rchk)
			{
				const ScOwnDisplay::RendCheck rc1 = disp.GetRendererCheck();
				const long long fr = rc1.frames - rc0.frames, px = rc1.pixels - rc0.pixels, d1 = rc1.diff1 - rc0.diff1;
				const double share = px > 0 ? 100.0 * (double)(px - d1) / (double)px : 0.0;
				P(L"            d3d11 vs gdi (RenderK + palette): frames %lld, pixels %lld, differing by more than 1 level %lld, within 1 level %.4f %%, max difference %lld\n",
					fr, px, d1, share, rc1.diffMax);
				if (fr < 10 || share < 99.9) { P(L"            -> d3d11 vs gdi within 1 level on 99.9 %% of pixels: FAILED\n"); g_fail++; }
				else P(L"            -> d3d11 vs gdi within 1 level on 99.9 %% of pixels: OK\n");
			}
		}
#endif
		if (lost || resets) g_fail++;
	}
	disp.SetAci(false); disp.SetEnabled(false); disp.Shutdown();
	P(L"\nRESULT: %s (cases with lost subframes or resets: %d)\n", g_fail ? L"FAILED" : L"no losses, no resets", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
