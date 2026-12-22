// compound_load.cpp - load test of the compound in the live path (TASK_artus_studio_pc_hilbert.md, section 5), without the device:
// ScOwnDisplay::OnIqFrame (as the RF thread) -> FA thread (AciCompound) -> output thread, the same code as ArtUs Studio.
// Subframes: COMP1 20.01.41 (High, 50 mm, 384 x 2595, 0 / -10 / +10 deg), the first 18 (6 whole cycles) fed in a loop
// every 22 ms (real time, sleep_until), >= 60 s per case. The compound output is slowed down artificially by g_aciCompTestDelayMs
// (0, 60, 130 ms) on top of its own time. Rule as the ini defaults: pyramid_db, motion gate on (target center), motion compensation off.
// Built twice: tools\compound_load (current sources) and tools\compound_load\old (sources of 7358925 + the same delay hook, /DOLD_CODE).
// Reported: subframes fed, taken by the compound, outputs, outputs skipped, subframes lost, set resets (last reason), oldest angle at output.
// Usage: compound_load.exe <out dir> [seconds per case]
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

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) return 2;
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\pc_hilbert\\load";
	const int secs = argc > 2 ? _wtoi(argv[2]) : 60;
#ifdef OLD_CODE
	const wchar_t* codeName = L"OLD code (7358925: queue of 3, oldest subframe thrown away, Add = intake + rule)";
	_wfopen_s(&g_rep, (out + L"\\compound_load_old.txt").c_str(), L"w, ccs=UTF-8");
	ScLogInit(out + L"\\compound_load_old_sc_interp.log");
#else
	const wchar_t* codeName = L"NEW code (22.12e: every subframe taken, output from the newest state, whole cycles thrown away)";
	_wfopen_s(&g_rep, (out + L"\\compound_load.txt").c_str(), L"w, ccs=UTF-8");
	ScLogInit(out + L"\\compound_load_sc_interp.log");
#endif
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
	P(L"%s\nCOMP1 20.01.41: %zu subframes %d x %d (6 cycles 0 / -10 / +10 deg), fed in a loop every 22 ms, %d s per case\n", codeName, frames.size(), L, R, secs);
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
	host.CreateEx(0, AfxRegisterWndClass(0), L"compound_load", WS_POPUP, CRect(0, 0, 1000, 800), NULL, 0);
	ScOwnDisplay disp;
	disp.CreateDisplay(&host, CRect(0, 0, 1000, 800));
	disp.SetMap(std::make_shared<ScMap>(nat));
	disp.SetAciProfiles(cal, tgt);
	AciParams p; p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.windowMm = 2.5; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr);
	disp.SetAciParams(p);
	AciFaParams fap; disp.SetAciFa(fap);
	AciCompParams cp; cp.gate = true; cp.rule = ACI_RULE_PYRAMID_DB; cp.gateTarget = ACI_GT_CENTER; cp.gateMax = 1.0; cp.motionComp = false;   // ini defaults
	if (nok) disp.SetCompoundNoise(np.z, np.v);
	disp.SetCompound(cp); disp.SetCompoundFreq(10e6);
	disp.SetAciThreads(4); disp.SetMaxFps(60); disp.SetEnabled(true); disp.SetAci(true);

	const double periodMs = 22.0;
	struct Res { double delay; long long fed, taken, outputs, skipped, lost, resets, dropped; double spanMax, outPerS, subPerS, outMs, intakeMs; int qMax; std::wstring lastReset; };
	std::vector<Res> res;
	for (double delay : { 0.0, 60.0, 130.0 })
	{
		g_aciCompTestDelayMs = 0;
		std::this_thread::sleep_for(std::chrono::milliseconds(1700));     // compound not active: buffer reset, new case
		g_aciCompTestDelayMs = delay;
		// warm-up: 6 subframes (the first 0 deg one is shown before the compound is active, the buffer of the previous case is reset
		// by the gap), then the counters start
		AciCompStatus c0; AciStatus s0;
		const auto t0 = std::chrono::steady_clock::now();
		const long long warm = 6, n = warm + (long long)(secs * 1000.0 / periodMs + 0.5);
		for (long long k = 0; k < n; k++)
		{
			if (k == warm) { c0 = disp.GetCompStatus(2); s0 = disp.GetAciStatus(0); }
			const Fr& f = frames[(size_t)(k % (long long)frames.size())];
			disp.OnIqFrame(f.buf.data(), f.buf.size(), f.g);
			std::this_thread::sleep_until(t0 + std::chrono::microseconds((long long)((k + 1) * periodMs * 1000.0)));
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(600));
		const AciCompStatus c1 = disp.GetCompStatus(2); const AciStatus s1 = disp.GetAciStatus(0);
		Res r{};
		r.delay = delay; r.fed = n - warm; r.outputs = c1.outputs - c0.outputs; r.resets = c1.resets - c0.resets; r.lastReset = c1.lastReset;
		r.dropped = s1.faDropped - s0.faDropped;
#ifdef OLD_CODE
		r.taken = r.fed - r.dropped; r.skipped = 0; r.lost = r.dropped; r.spanMax = -1; r.outPerS = c1.outPerS; r.subPerS = 0; r.outMs = c1.msAvg; r.intakeMs = c1.pMsAvg; r.qMax = 0;
#else
		r.taken = c1.subIn - c0.subIn; r.skipped = c1.outSkipped - c0.outSkipped; r.lost = c1.subLost - c0.subLost; r.spanMax = c1.spanMsMax; r.outPerS = c1.outPerS; r.subPerS = c1.subPerS;
		r.outMs = c1.outMsAvg; r.intakeMs = c1.intakeMsAvg; r.qMax = c1.queueMax;
#endif
		P(L"\ndelay %.0f ms: subframes fed %lld (%.1f s), taken by the compound %lld (%.1f/s), compound outputs %lld (%.1f/s), outputs skipped %lld, subframes lost %lld (FA dropped %lld), "
			L"set resets %lld (last: %s); oldest angle at output max %.0f ms (%.1f periods); intake %.2f ms, output %.2f ms per output; queue max %d\n",
			delay, r.fed, r.fed * periodMs / 1000.0, r.taken, r.subPerS, r.outputs, r.outPerS, r.skipped, r.lost, r.dropped, r.resets, r.lastReset.empty() ? L"-" : r.lastReset.c_str(),
			r.spanMax, r.spanMax / periodMs, r.intakeMs, r.outMs, r.qMax);
#ifndef OLD_CODE
		Check(r.lost == 0, L"subframes lost 0");
		Check(r.resets == 0, L"set resets 0");
		Check(r.spanMax <= 4 * periodMs + 2.0, L"oldest angle at output <= 4 periods (+2 ms scheduling)");
		Check(r.taken >= r.fed - 1, L"every subframe taken by the compound (+-1 at the edges of the window)");
#endif
		res.push_back(r);
	}
	g_aciCompTestDelayMs = 0;
	disp.SetAci(false); disp.SetEnabled(false); disp.Shutdown();
	P(L"\nRESULT: %s (failures %d)\n", g_fail ? L"FAILED" : L"ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
