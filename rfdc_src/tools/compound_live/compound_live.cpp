// compound_live.cpp - the compound in the live path of ArtUs Studio without the device (TASK_artus_studio_compound.md, extra check):
// ScOwnDisplay::OnIqFrame (RF thread) -> FA thread (AciCompound before L) -> output thread (LCC -> x -> gray, raster) - the same code as the program.
// Frames: COMP1 a10 (Leeds, 10 MHz, 0 / -10 / +10 deg, 20 subframes) in the layout of the device buffer, angle and beam x in AciIqGeom,
// one subframe every 36 ms (as the recording, 50 mm).
//  A) compound on, Corrected, FA off: the first 0 deg subframe is shown alone (no steered one seen yet), the next 3 wait for the set,
//     then one output per subframe; raster of the last output =
//     offline AciCompound + AciChain::Render of the last triplet, bitwise; status: 3 angles, offsets and level on.
//  B) Naive: the same, bitwise.
//  C) compound on + FA adaptive before_lcc: every compound output averaged (FA thread frames = outputs), no problem.
//  D) Freeze after A: Gain +6 -> the frozen frame recomputed from the stored compound L = offline, bitwise.
//  E) compound off: steered subframes ignored (count), raster = Render of the last 0 deg subframe, bitwise.
//  F) frames without a steered angle (B Standard): FA thread not used, raster = Render of the last frame (as before the task).
#include "stdafx.h"
#include <initguid.h>
#include "ScDisplay.h"
#include "AciChain.h"
#include "AciCompound.h"
#include <cstdio>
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
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\compound";
	_wfopen_s(&g_rep, (out + L"\\compound_live.txt").c_str(), L"w, ccs=UTF-8");
	ScLogInit(out + L"\\compound_live_sc_interp.log");
	const wchar_t* rec = L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin";
	FILE* fp = nullptr; _wfopen_s(&fp, rec, L"rb"); if (!fp) { P(L"cannot open %s\n", rec); return 2; }
	fseek(fp, 0, SEEK_END); const long fsz = ftell(fp); fseek(fp, 0, SEEK_SET);
	std::vector<char> rd(fsz); fread(rd.data(), 1, fsz, fp); fclose(fp);
	struct Fr { std::vector<BYTE> buf; AciIqGeom g; };
	std::vector<Fr> frames;
	int L = 0, R = 0, pitchBytes = 0;
	size_t off = 6;
	while (off + 52 <= rd.size())
	{
		const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
		const int fL = A[7], fR = A[8], bits = A[10], Pp = (std::max)(1, A[12]);
		if (bits != 32 || Pp != 1 || A[4] != 4) break;
		L = fL; R = fR; pitchBytes = 4 * (L + 1) + 16;
		const int32_t* pos = (const int32_t*)(rd.data() + off); off += 12 * (size_t)R + 4 * (size_t)R;
		const int16_t* x = (const int16_t*)(rd.data() + off); off += 2 * 2 * (size_t)L * R;
		Fr f; f.buf.assign((size_t)pitchBytes * R, 0);
		for (int c = 0; c < R; c++)
		{
			int16_t* d = (int16_t*)(f.buf.data() + (size_t)c * pitchBytes);
			for (int l = 0; l < L; l++) { d[2 + 2 * l] = x[(size_t)c * L + l]; d[3 + 2 * l] = x[(size_t)L * R + (size_t)c * L + l]; }
		}
		// geometry as ProcessSample builds it: x from StartPoint.x / 1000 (the file keeps it x10 -> / 10 / 100 as rf5.py), angle = Direction (rad)
		auto bx = std::make_shared<std::vector<double>>(R);
		for (int c = 0; c < R; c++) (*bx)[c] = pos[3 * c] / 10.0 / 100.0;
		f.g.beams = R; f.g.samples = L; f.g.pitchBytes = pitchBytes; f.g.dzMm = 25e-9 * 1540.0 / 2.0 * 1000.0; f.g.z0Mm = 0;
		f.g.x0Mm = (*bx)[0]; f.g.xStepMm = ((*bx)[R - 1] - (*bx)[0]) / (R - 1); f.g.dxMm = fabs(f.g.xStepMm);
		f.g.angleRad = pos[2] / 1e6; f.g.angleOk = true; f.g.beamX = bx;
		frames.push_back(std::move(f));
	}
	P(L"COMP1 a10: %zu subframes %d x %d; angles of the first 6: %+.1f %+.1f %+.1f %+.1f %+.1f %+.1f deg\n\n", frames.size(), L, R,
		frames[0].g.angleRad * 57.2958, frames[1].g.angleRad * 57.2958, frames[2].g.angleRad * 57.2958, frames[3].g.angleRad * 57.2958, frames[4].g.angleRad * 57.2958, frames[5].g.angleRad * 57.2958);
	if (frames.size() < 18) return 2;

	// output map as acilive (128 Usgfw2 lines of 0.3 mm, window 1000 x 800)
	ScMap nat; nat.width = 1000; nat.height = 800; nat.beams = 128; nat.points = 1040; nat.pitch = 1040;
	const double pitchN = 0.3, dzN = 0.0481, Wmm = 128 * pitchN, Hmm = 1039 * dzN;
	const double s = (std::min)(nat.width / Wmm, nat.height / Hmm), x0 = (nat.width - Wmm * s) / 2;
	nat.u.assign(nat.width, -1); nat.v.assign(nat.height, -1);
	for (int x = 0; x < nat.width; x++) { double uu = (x + 0.5 - x0) / s / pitchN - 0.5; if (uu >= -0.5 && uu <= 127.5) nat.u[x] = (float)(std::min)((std::max)(uu, 0.0), 127.0); }
	for (int y = 0; y < nat.height; y++) { double v = (y / s) / dzN; if (v <= 1039) nat.v[y] = (float)v; }
	for (int i = 0; i < 128; i++) nat.lineXmm.push_back((float)(-19.05 + i * pitchN));
	nat.beamPitchMm = pitchN; nat.dzMm = dzN; nat.layoutMode = 1; nat.scalePxPerMm = s; nat.fillOutside = true;
	nat.BuildKernels();
	auto natP = std::make_shared<ScMap>(nat);
	AciProfile cal, tgt; std::wstring err;
	cal.Load(L"C:\\rx\\calib\\active\\calib_L15-7H40-A5_10MHz_P0_F18.csv", &err); tgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err);
	P(L"profiles: P_cal %s, T %s\n", cal.Valid() ? L"loaded" : L"NOT loaded", tgt.Valid() ? L"loaded" : L"NOT loaded");

	CWnd host;
	host.CreateEx(0, AfxRegisterWndClass(0), L"compound_live", WS_POPUP, CRect(0, 0, 1000, 800), NULL, 0);
	ScOwnDisplay disp;
	disp.CreateDisplay(&host, CRect(0, 0, 1000, 800));
	disp.SetMap(natP);
	disp.SetAciProfiles(cal, tgt);
	AciParams p; p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.windowMm = 2.5; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr);
	disp.SetAciParams(p);
	AciFaParams fap; disp.SetAciFa(fap);
	AciCompParams cp; disp.SetCompound(cp); disp.SetCompoundFreq(10e6);
	disp.SetAciThreads(4); disp.SetMaxFps(60); disp.SetEnabled(true); disp.SetAci(true);

	auto feed = [&](int k0, int n, bool onlyZero = false)
	{
		const auto t0 = std::chrono::steady_clock::now();
		int fed = 0;
		for (int k = k0; fed < n; k++)
		{
			const Fr& f = frames[k % frames.size()];
			if (onlyZero && f.g.angleRad != 0) continue;
			AciIqGeom g = f.g;
			if (onlyZero) { g.angleRad = 0; }
			disp.OnIqFrame(f.buf.data(), f.buf.size(), g);
			fed++;
			std::this_thread::sleep_until(t0 + std::chrono::microseconds(36000LL * fed));
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(400));
	};
	// offline: compound of the last triplet (the buffer keeps the last subframe of each angle) -> Render with the same parameters
	auto offline = [&](int lastK, const AciParams& pp, int geom, std::vector<uint8_t>& rm, int& nz, int& nx, std::vector<float>* Lout = nullptr)
	{
		AciCompParams c2 = cp; c2.geom = geom;
		AciCompound c; c.SetThreads(4); c.Configure(c2, 10e6, (float)pp.c.levelFloor, (pp.lcc.on && pp.lcc.iqBias) ? 0.5f : 0.0f);
		std::vector<AciCompSub> subs;
		for (int k = lastK - 2; k <= lastK; k++)
		{
			const Fr& f = frames[k % frames.size()];
			AciCompSub cs; cs.I = (const int16_t*)f.buf.data() + 2; cs.Q = (const int16_t*)f.buf.data() + 3; cs.beamStride = pitchBytes / 2; cs.sampleStride = 2;
			cs.S = L; cs.B = R; cs.dzMm = f.g.dzMm; cs.x0Mm = f.g.x0Mm; cs.xStepMm = f.g.xStepMm; cs.angleRad = f.g.angleRad; cs.beamX = f.g.beamX->data();
			subs.push_back(cs);
		}
		std::vector<float> Lc; std::wstring why;
		c.Compute(subs, Lc, nullptr, &why);
		AciChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(4);
		AciInput in; in.Lsrc = Lc.data(); in.L = L; in.R = R; in.dzMm = frames[0].g.dzMm; in.dxMm = frames[0].g.dxMm;
		std::vector<uint8_t> tr;
		ch.Render(in, pp, rm, nz, nx, &tr, nullptr);
		if (Lout) *Lout = Lc;
	};
	auto renderIq = [&](int k, const AciParams& pp, std::vector<uint8_t>& rm, int& nz, int& nx)
	{
		const Fr& f = frames[k % frames.size()];
		AciChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(4);
		AciInput in; in.I = (const int16_t*)f.buf.data() + 2; in.Q = (const int16_t*)f.buf.data() + 3; in.beamStride = pitchBytes / 2; in.sampleStride = 2;
		in.L = L; in.R = R; in.dzMm = f.g.dzMm; in.dxMm = f.g.dxMm;
		std::vector<uint8_t> tr;
		ch.Render(in, pp, rm, nz, nx, &tr, nullptr);
	};
	auto diffN = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) { if (a.size() != b.size()) return (long long)-1; long long n = 0; for (size_t i = 0; i < a.size(); i++) n += a[i] != b[i]; return n; };

	// A) Corrected, FA off: 18 subframes
	{
		feed(0, 18);
		const AciCompStatus c = disp.GetCompStatus(0);
		const AciStatus st = disp.GetAciStatus(0);
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		std::vector<uint8_t> rm; int nz, nx; offline(17, p, ACI_COMP_CORRECTED, rm, nz, nx);
		const long long d = diffN(sh.rm, rm);
		P(L"A) compound on, Corrected, FA off, 18 subframes 36 ms apart: active %d, angles %d (%+g %+g %+g), outputs %lld, waiting %lld, resets %lld, level %s, offsets %s, note \"%s\"; "
			L"compound %.2f / max %.2f ms (P %.2f ms); I/Q received %lld, to FA thread %lld, FA thread frames %lld, displayed %lld; problem \"%s\"\n",
			c.active, (int)c.angles.size(), c.angles.size() > 0 ? c.angles[0] : 0, c.angles.size() > 1 ? c.angles[1] : 0, c.angles.size() > 2 ? c.angles[2] : 0, c.outputs, c.waiting, c.resets,
			c.levelOn ? L"on" : L"off", c.offsetsOn ? L"on" : L"off", c.note.c_str(), c.msAvg, c.msMax, c.pMsAvg, st.iqIn, st.faQueued, st.faThFrames, st.displayed, c.problem.c_str());
		P(L"   last raster %dx%d vs offline compound of subframes 15-17 + Render: %lld different pixels\n", sh.nz, sh.nx, d);
		// subframe 0 (0 deg) arrives before the first steered one: compound not active yet -> shown alone by the usual path;
		// subframes 1..17 go to the FA thread: -10, +10, 0 wait (the set is learned when an angle repeats, at subframe 4) -> 14 outputs
		Check(c.active && c.angles.size() == 3 && c.outputs == 14 && c.waiting == 3 && c.levelOn && c.offsetsOn && c.problem.empty(), L"A: 14 outputs from 17 subframes in the compound (3 wait for the set), level and offsets on");
		Check(st.iqIn == 18 && st.faQueued == 17 && st.faQueued == c.outputs + c.waiting && st.faThFrames == c.outputs, L"A: I/Q 18 = 1 shown before activation + 17 to the compound; 17 = outputs 14 + waiting 3");
		Check(d == 0, L"A: raster = offline compound + Render, bitwise");
	}
	// D) Freeze: Gain +6 -> recomputed from the stored compound L
	{
		disp.SetFrozen(true);
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		AciParams q = p; q.gain += 6; disp.SetAciParams(q);
		std::this_thread::sleep_for(std::chrono::milliseconds(400));
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		std::vector<uint8_t> rm; int nz, nx; offline(17, q, ACI_COMP_CORRECTED, rm, nz, nx);
		const long long d = diffN(sh.rm, rm);
		P(L"D) Freeze, Gain +6: frame recomputed from the stored L: %s, %lld different pixels vs offline\n", sh.fromAvg ? L"yes" : L"no", d);
		Check(sh.fromAvg && d == 0, L"D: frozen compound frame recomputed with the new Gain, bitwise");
		disp.SetAciParams(p); disp.SetFrozen(false);
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	}
	// B) Naive
	{
		AciCompParams nv = cp; nv.geom = ACI_COMP_NAIVE; disp.SetCompound(nv);
		feed(18, 18);
		const AciCompStatus c = disp.GetCompStatus(0);
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		std::vector<uint8_t> rm; int nz, nx; offline(35, p, ACI_COMP_NAIVE, rm, nz, nx);
		const long long d = diffN(sh.rm, rm);
		P(L"B) Naive: geometry %s, level %s, offsets %s, buffer resets %lld (last: %s); last raster vs offline naive: %lld different pixels\n", AciCompGeomTitle(c.geom), c.levelOn ? L"on" : L"off", c.offsetsOn ? L"on" : L"off", c.resets, c.lastReset.c_str(), d);
		Check(c.geom == ACI_COMP_NAIVE && !c.levelOn && !c.offsetsOn && d == 0, L"B: naive raster bitwise, no level / offsets");
		disp.SetCompound(cp);
	}
	// C) FA adaptive before_lcc + compound
	{
		AciFaParams fa2; fa2.mode = ACI_FA_ADAPTIVE; fa2.order = ACI_FA_BEFORE_LCC; disp.SetAciFa(fa2);
		const AciStatus s0 = disp.GetAciStatus(0); const AciCompStatus c0 = disp.GetCompStatus(0);
		feed(36, 30);
		const AciStatus s1 = disp.GetAciStatus(0); const AciCompStatus c1 = disp.GetCompStatus(0);
		P(L"C) compound + FA adaptive before_lcc, 30 subframes: compound outputs +%lld, FA thread frames +%lld, FA frames since reset %lld, FA mode shown %s; problem \"%s\"\n",
			c1.outputs - c0.outputs, s1.faThFrames - s0.faThFrames, s1.faFrames, AciFaModeName(s1.faMode), s1.problem.c_str());
		Check(c1.outputs - c0.outputs >= 27 && s1.faThFrames - s0.faThFrames == c1.outputs - c0.outputs && s1.faMode == ACI_FA_ADAPTIVE && s1.problem.empty(), L"C: every compound output averaged (FA before L-> LCC)");
		disp.SetAciFa(fap);
	}
	// E) compound off: steered subframes ignored
	{
		AciCompParams offp = cp; offp.enabled = false; disp.SetCompound(offp);
		const AciCompStatus c0 = disp.GetCompStatus(0);
		const AciStatus s0 = disp.GetAciStatus(0);
		feed(0, 18);
		const AciCompStatus c1 = disp.GetCompStatus(0);
		const AciStatus s1 = disp.GetAciStatus(0);
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		std::vector<uint8_t> rm; int nz, nx; renderIq(15, p, rm, nz, nx);     // last 0 deg subframe of 0..17
		const long long d = diffN(sh.rm, rm);
		P(L"E) compound off, 18 subframes: ignored +%lld (steered ones), I/Q received +%lld, active %d, FA thread %d; raster vs Render of the last 0 deg subframe: %lld different pixels\n",
			c1.ignored - c0.ignored, s1.iqIn - s0.iqIn, c1.active, s1.faThread, d);
		Check(c1.ignored - c0.ignored == 12 && !c1.active && !s1.faThread && d == 0, L"E: steered subframes ignored, 0 deg shown alone, bitwise");
		disp.SetCompound(cp);
	}
	// F) B Standard (all 0 deg): compound not active after 1.5 s, raster = Render of the last frame
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(1600));
		feed(0, 12, true);
		const AciCompStatus c = disp.GetCompStatus(0);
		const AciStatus st = disp.GetAciStatus(0);
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		std::vector<uint8_t> rm; int nz, nx; renderIq(15, p, rm, nz, nx);     // 12 zero-angle frames from 0: indices 0,3,...,33 -> last = frame 33 % 20 = 13? (computed below)
		int lastK = 0, fed = 0; for (int k = 0; fed < 12; k++) if (frames[k % frames.size()].g.angleRad == 0) { lastK = k; fed++; }
		renderIq(lastK, p, rm, nz, nx);
		const long long d = diffN(sh.rm, rm);
		P(L"F) only 0 deg frames (B Standard), 12 frames: compound active %d, FA thread %d; raster vs Render of the last frame: %lld different pixels\n", c.active, st.faThread, d);
		Check(!c.active && !st.faThread && d == 0, L"F: no steered subframes -> path as before the task, bitwise");
	}
	disp.SetAci(false); disp.SetEnabled(false); disp.Shutdown();
	P(L"\nRESULT: %s (failures %d)\n", g_fail ? L"FAILED" : L"ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
