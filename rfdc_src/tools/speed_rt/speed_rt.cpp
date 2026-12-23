// speed_rt.cpp - real-time test of the compound presets in the live path (TASK_artus_studio_speed.md, section 4), without the device:
// ScOwnDisplay::OnIqFrame (as the RF thread) -> FA thread (AciCompound Intake / Output) -> output thread (LCC, raster), the same code
// as ArtUs Studio (template: tools\compound_load). Subframes: COMP1 20.01.41 (High, 50 mm, 384 x 2595, 0 / -10 / +10 deg, point 4),
// the first 18 (6 whole cycles) fed in a loop with the period 22.2 ms and 19.6 ms (real time, sleep_until), <secs> s per case.
// Presets as the Compound tab (rule, gate target, gate_max, motion compensation, geometry); [aci] threads 4, [compound] threads 0 (= 4).
// Reported per case: subframes fed / taken, outputs, outputs skipped (share), subframes lost, set resets, intake / output time.
// Usage: speed_rt.exe <out dir> [seconds per case]
#include "stdafx.h"
#include <initguid.h>
#include "ScDisplay.h"
#include "AciChain.h"
#include "AciCompound.h"
#include <cstdio>
#include <cstdarg>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <thread>
#include <io.h>
#include <fcntl.h>

static FILE* g_rep = nullptr;
static int g_fail = 0;
static void P(const wchar_t* f, ...) { va_list a; va_start(a, f); vwprintf(f, a); va_end(a); if (g_rep) { va_start(a, f); vfwprintf(g_rep, f, a); va_end(a); fflush(g_rep); } }
static void Check(bool ok, const wchar_t* what) { P(L"   -> %s: %s\n", what, ok ? L"OK" : L"FAILED"); if (!ok) g_fail++; }

struct Preset { const wchar_t* name; int rule, target; double gmax; bool mc; int geom; };
static const Preset kPresets[] = {
	{ L"Mean", ACI_RULE_MEAN, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },
	{ L"Sharp", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },
	{ L"Smooth", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 0.6, false, ACI_COMP_CORRECTED },
	{ L"Tracking", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 1.0, true, ACI_COMP_CORRECTED },
	{ L"SDK pyramid", ACI_RULE_SDK_PYRAMID, ACI_GT_CENTER, 1.0, false, ACI_COMP_CORRECTED },
	{ L"SDK original", ACI_RULE_SDK_PYRAMID, ACI_GT_CENTER, 1.0, false, ACI_COMP_NAIVE } };

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) return 2;
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\speed";
	const int secs = argc > 2 ? _wtoi(argv[2]) : 120;
	_wfopen_s(&g_rep, (out + L"\\speed_rt.txt").c_str(), L"w, ccs=UTF-8");
	ScLogInit(out + L"\\speed_rt_sc_interp.log");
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
		f.g.beams = R; f.g.samples = L; f.g.pitchBytes = pitchBytes; f.g.dzMm = 25e-9 * 1540.0 / 2.0 * 1000.0; f.g.z0Mm = 0;
		f.g.x0Mm = (*bx)[0]; f.g.xStepMm = ((*bx)[R - 1] - (*bx)[0]) / (R - 1); f.g.dxMm = fabs(f.g.xStepMm);
		f.g.angleRad = pos[2] / 1e6; f.g.angleOk = true; f.g.beamX = bx; f.g.subFrames = 3;
		f.g.subIndex = (int)frames.size() % 3;
		frames.push_back(std::move(f));
	}
	P(L"speed_rt (TASK_artus_studio_speed.md): live path ScOwnDisplay without the device, [aci] threads 4, [compound] threads 0 (= 4), CPU threads %u\n"
		L"COMP1 20.01.41: %zu subframes %d x %d (6 cycles 0 / -10 / +10 deg), fed in a loop, %d s per case; LCC on, FA off\n",
		std::thread::hardware_concurrency(), frames.size(), L, R, secs);
	if (frames.size() < 18) return 2;

	ScMap nat; nat.width = 1000; nat.height = 800; nat.beams = 128; nat.points = 1040; nat.pitch = 1040;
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
	host.CreateEx(0, AfxRegisterWndClass(0), L"speed_rt", WS_POPUP, CRect(0, 0, 1000, 800), NULL, 0);
	ScOwnDisplay disp;
	disp.CreateDisplay(&host, CRect(0, 0, 1000, 800));
	disp.SetMap(std::make_shared<ScMap>(nat));
	disp.SetAciProfiles(cal, tgt);
	AciParams p; p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.windowMm = 2.5; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr);
	disp.SetAciParams(p);
	AciFaParams fap; disp.SetAciFa(fap);
	if (nok) disp.SetCompoundNoise(np.z, np.v);
	disp.SetCompoundFreq(10e6);
	// 23.12 (TASK_artus_studio_tracking_fast.md): [compound] threads=0 in the program = min(8, logical cores - 4) (sampleDlg); argv[3] - only this preset
	const int compThr = (std::max)(1, (std::min)(8, (int)std::thread::hardware_concurrency() - 4));
	const std::wstring only = argc > 3 ? argv[3] : L"";
	disp.SetAciThreads(4); disp.SetCompThreads(compThr); disp.SetMaxFps(60); disp.SetEnabled(true); disp.SetAci(true);
	P(L"[compound] threads %d (automatic)%s%s\n", compThr, only.empty() ? L"" : L", only preset ", only.c_str());

	P(L"\n%-13s %7s %6s %6s %7s %8s %7s %6s %6s %8s %8s %9s %9s\n", L"preset", L"period", L"fed", L"taken", L"outputs", L"skipped", L"skip %", L"lost", L"resets", L"intake", L"output", L"oldest", L"queue max");
	for (double periodMs : { 22.2, 19.6 })
		for (const Preset& pr : kPresets)
		{
			if (!only.empty() && only != pr.name) continue;
			AciCompParams cp; cp.gate = true; cp.rule = pr.rule; cp.gateTarget = pr.target; cp.gateMax = pr.gmax; cp.motionComp = pr.mc; cp.geom = pr.geom;
			disp.SetCompound(cp);
			std::this_thread::sleep_for(std::chrono::milliseconds(1700));     // compound not active: buffer reset, new case
			AciCompStatus c0;
			const auto t0 = std::chrono::steady_clock::now();
			const long long warm = 6, n = warm + (long long)(secs * 1000.0 / periodMs + 0.5);
			for (long long k = 0; k < n; k++)
			{
				if (k == warm) c0 = disp.GetCompStatus(2);
				const Fr& f = frames[(size_t)(k % (long long)frames.size())];
				disp.OnIqFrame(f.buf.data(), f.buf.size(), f.g);
				std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)((k + 1) * periodMs * 1000.0)));
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(800));
			const AciCompStatus c1 = disp.GetCompStatus(2);
			const long long fed = n - warm, taken = c1.subIn - c0.subIn, outs = c1.outputs - c0.outputs, skipped = c1.outSkipped - c0.outSkipped;
			const long long lost = c1.subLost - c0.subLost, resets = c1.resets - c0.resets;
			const double skipPct = (outs + skipped) > 0 ? 100.0 * skipped / (double)(outs + skipped) : 0.0;
			P(L"%-13s %5.1f ms %6lld %6lld %7lld %8lld %6.1f%% %6lld %6lld %5.2f ms %5.2f ms %6.0f ms %9d%s%s\n", pr.name, periodMs, fed, taken, outs, skipped, skipPct, lost, resets,
				c1.intakeMsAvg, c1.outMsAvg, c1.spanMsMax, c1.queueMax, resets ? L"  last reset: " : L"", resets ? c1.lastReset.c_str() : L"");
			wchar_t w[160];
			swprintf_s(w, L"%s %.1f ms: subframes lost 0", pr.name, periodMs); Check(lost == 0, w);
			swprintf_s(w, L"%s %.1f ms: set resets 0", pr.name, periodMs); Check(resets == 0, w);
			if (pr.mc && periodMs > 22.0) { swprintf_s(w, L"%s %.1f ms: skipped outputs <= 5 %% (%.1f %%)", pr.name, periodMs, skipPct); Check(skipPct <= 5.0, w); }
		}
	disp.SetAci(false); disp.SetEnabled(false); disp.Shutdown();
	P(L"\nRESULT: %s (failures %d)\n", g_fail ? L"FAILED" : L"ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
