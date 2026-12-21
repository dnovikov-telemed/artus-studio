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
#include <map>
#include <cstddef>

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
	struct Fr { std::vector<BYTE> buf; AciIqGeom g; std::vector<int> pos; };   // 21.12: pos - x, y, angle (urad) of every beam as in the file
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
		f.pos.assign(pos, pos + 3 * (size_t)R);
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
	AciCompParams cp; cp.gate = false;     // 21.12: checks A..K - the compound without the motion gate (gate: check L and tools\compound_motion_test)
	disp.SetCompound(cp); disp.SetCompoundFreq(10e6);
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
	// =====================================================================================================================
	// 21.12 (TASK_artus_studio_compound_live_fix.md, item 5): the live path as the device gives it.
	// Device (log 21.12 18:48, B Compound 10 deg / 3): one RF sample = one subframe, nSubFrameIndex 0 / 1 / 2 (flags bits 7:4),
	// one format for all subframes (ULTRASOUNDRF_INFO, SubFramesNumber 3, beam vectors of subframe s at s * R);
	// subframes with index 0 had -10 deg ("steered subframes received" = I/Q received with only index 0 given).
	// Index of 0 and +10 deg is not in the log: here 1 = 0 deg, 2 = +10 deg (the code does not depend on it).
	// =====================================================================================================================
	P(L"\n--- 21.12: live path as the device gives it (nSubFrameIndex, one RF format for all subframes) ---\n");
	auto keyOf = [](double rad) { return (int)std::lround(rad * 1800.0 / 3.14159265358979323846); };   // 0.1 deg
	std::map<int, int> idxOfKey = { { -100, 0 }, { 0, 1 }, { 100, 2 } };
	std::map<int, int> firstOfKey;
	for (int k = 0; k < (int)frames.size(); k++) if (!firstOfKey.count(keyOf(frames[k].g.angleRad))) firstOfKey[keyOf(frames[k].g.angleRad)] = k;
	const size_t rfOff = offsetof(ULTRASOUNDRF_INFO, UsgBeamVector);
	std::vector<BYTE> rfFmt(rfOff + 3 * (size_t)R * sizeof(RFUSBEAM_POSITION), 0);
	ULTRASOUNDRF_INFO* rfi = (ULTRASOUNDRF_INFO*)rfFmt.data();
	rfi->SamplingTime = 25; rfi->SubFramesNumber = 3;
	rfi->UsgFrameInfoHeader.size = sizeof(RFUSGFRAMEINFOHEADER); rfi->UsgFrameInfoHeader.SamplesPerChannel = L + 2; rfi->UsgFrameInfoHeader.ChannelsPerBeam = 1;
	rfi->UsgFrameInfoHeader.SubBeamsNumber = 1; rfi->UsgFrameInfoHeader.BeamsPerFrame = R; rfi->UsgFrameInfoHeader.SampleBitCount = 32;
	rfi->UsgFrameInfoHeader.Pitch = pitchBytes; rfi->UsgFrameInfoHeader.FrameSize = pitchBytes * R;
	for (auto& kv : idxOfKey)
	{
		const Fr& f = frames[firstOfKey[kv.first]];
		for (int c = 0; c < R; c++)
		{
			RFUSBEAM_POSITION& v = rfi->UsgBeamVector[(size_t)kv.second * R + c];
			v.rpVector.StartPoint.x = f.pos[3 * c]; v.rpVector.StartPoint.y = f.pos[3 * c + 1];
			v.rpVector.Direction.value = f.pos[3 * c + 2]; v.rpVector.Direction.ScaleFactor.Numerator = 1; v.rpVector.Direction.ScaleFactor.Denominator = 1000000;
		}
	}
	// the geometry ProcessSample builds for frame k (index by its angle) - the same function as the program
	auto devGeom = [&](int k, AciIqGeom& g) { return AciIqGeomFromRf(rfi, idxOfKey[keyOf(frames[k % frames.size()].g.angleRad)], g); };
	std::vector<int> fedIdx;
	auto feedDev = [&](const std::vector<int>& ks, int waitMs)
	{
		const auto t0 = std::chrono::steady_clock::now();
		int fed = 0;
		for (int k : ks)
		{
			AciIqGeom g;
			if (!devGeom(k, g)) continue;
			disp.OnIqFrame(frames[k % frames.size()].buf.data(), frames[k % frames.size()].buf.size(), g);
			fedIdx.push_back(g.subIndex);
			fed++;
			std::this_thread::sleep_until(t0 + std::chrono::microseconds(36000LL * fed));
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(waitMs));
	};
	auto offlineDev = [&](const std::vector<int>& ks, const AciParams& pp, std::vector<uint8_t>& rm, std::vector<float>* Lout)
	{
		AciCompound c; c.SetThreads(4); c.Configure(cp, 10e6, (float)pp.c.levelFloor, (pp.lcc.on && pp.lcc.iqBias) ? 0.5f : 0.0f);
		std::vector<AciCompSub> subs; std::vector<AciIqGeom> gs(ks.size());
		for (size_t i = 0; i < ks.size(); i++)
		{
			devGeom(ks[i], gs[i]);
			const Fr& f = frames[ks[i] % frames.size()];
			AciCompSub cs; cs.I = (const int16_t*)f.buf.data() + 2; cs.Q = (const int16_t*)f.buf.data() + 3; cs.beamStride = pitchBytes / 2; cs.sampleStride = 2;
			cs.S = L; cs.B = R; cs.dzMm = gs[i].dzMm; cs.x0Mm = gs[i].x0Mm; cs.xStepMm = gs[i].xStepMm; cs.z0Mm = gs[i].z0Mm; cs.angleRad = gs[i].angleRad; cs.beamX = gs[i].beamX->data();
			subs.push_back(cs);
		}
		std::vector<float> Lc; std::wstring why;
		c.Compute(subs, Lc, nullptr, &why);
		AciChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(4);
		AciInput in; in.Lsrc = Lc.data(); in.L = L; in.R = R; in.dzMm = gs[0].dzMm; in.dxMm = gs[0].dxMm;
		std::vector<uint8_t> tr; int nz, nx;
		ch.Render(in, pp, rm, nz, nx, &tr, nullptr);
		if (Lout) *Lout = Lc;
	};
	auto renderDev = [&](int k, const AciParams& pp, std::vector<uint8_t>& rm)
	{
		AciIqGeom g; devGeom(k, g);
		const Fr& f = frames[k % frames.size()];
		AciChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(4);
		AciInput in; in.I = (const int16_t*)f.buf.data() + 2; in.Q = (const int16_t*)f.buf.data() + 3; in.beamStride = pitchBytes / 2; in.sampleStride = 2;
		in.L = L; in.R = R; in.dzMm = g.dzMm; in.dxMm = g.dxMm;
		std::vector<uint8_t> tr; int nz, nx;
		ch.Render(in, pp, rm, nz, nx, &tr, nullptr);
	};
	// G) scan converter input format of B Compound (ULTRASOUND2D_INFO) - before 21.12 read as BULTRASOUND_INFOHEADER
	{
		const int B = 384, NS = 3;
		const size_t off = offsetof(ULTRASOUND2D_INFO, UsgBeamVector);
		std::vector<BYTE> fb(off + (size_t)NS * B * sizeof(USGBEAM_VECTOR), 0);
		ULTRASOUND2D_INFO* fi = (ULTRASOUND2D_INFO*)fb.data();
		fi->PointTime = 75; fi->ScanningFlags = COMPOUND_FULLSCAN; fi->AvgTimePerFrame = 357142;
		fi->UsgFrameInfoHeader.size = sizeof(USGFRAMEINFOHEADER); fi->UsgFrameInfoHeader.PointsPerBeam = 897; fi->UsgFrameInfoHeader.BeamsPerFrame = B;
		fi->UsgFrameInfoHeader.BitCount = 8; fi->UsgFrameInfoHeader.Pitch = 1024; fi->UsgFrameInfoHeader.FrameSize = 1024 * B;
		const double ang[NS] = { -10, 0, 10 };
		for (int s = 0; s < NS; s++)
			for (int c = 0; c < B; c++)
			{
				USGBEAM_VECTOR& v = fi->UsgBeamVector[(size_t)s * B + c];
				v.StartPoint.x = -19150 + 100 * c; v.Direction.value = (LONG)std::lround(ang[s] / 57.29577951308232 * 1e6); v.Direction.ScaleFactor.Numerator = 1; v.Direction.ScaleFactor.Denominator = 1000000;
			}
		AM_MEDIA_TYPE mt{}; mt.majortype = GUID_NULL; mt.subtype = MEDIASUBTYPE_Compound2D; mt.formattype = FORMAT_UltrasoundInfo2D; mt.cbFormat = (ULONG)fb.size(); mt.pbFormat = fb.data();
		const BULTRASOUND_INFOHEADER* ob = (const BULTRASOUND_INFOHEADER*)fb.data();     // how the code before 21.12 read it
		ScFormat pf; const bool ok = ScParseInputFormat(&mt, pf);
		P(L"G) B Compound scan converter format ULTRASOUND2D_INFO, cbFormat %u (device log 21.12 18:48:25: 23128):\n"
			L"   read as BULTRASOUND_INFOHEADER (before 21.12): beams=%lu points=%lu pitch=%lu bits=%lu  (device log: beams=32 points=0 pitch=384 bits=897)\n"
			L"   ScParseInputFormat: %s beams=%d points=%d pitch=%d bits=%d, 2D %d, compound %d, flags 0x%lX, subframes %d, angles %+.2f %+.2f %+.2f deg\n",
			mt.cbFormat, ob->UsgFrameInfoHeader.BeamsPerFrame, ob->UsgFrameInfoHeader.PointsPerBeam, ob->UsgFrameInfoHeader.Pitch, ob->UsgFrameInfoHeader.BitCount,
			ok ? L"ok," : L"FAILED,", pf.beams, pf.points, pf.pitch, pf.bits, (int)pf.scan2D, (int)pf.compound, (unsigned long)pf.scanningFlags, pf.subFrames,
			pf.subAngleRad.size() > 0 ? pf.subAngleRad[0] * 57.29577951308232 : 0.0, pf.subAngleRad.size() > 1 ? pf.subAngleRad[1] * 57.29577951308232 : 0.0, pf.subAngleRad.size() > 2 ? pf.subAngleRad[2] * 57.29577951308232 : 0.0);
		Check(mt.cbFormat == 23128 && ob->UsgFrameInfoHeader.BeamsPerFrame == 32 && ob->UsgFrameInfoHeader.PointsPerBeam == 0 && ob->UsgFrameInfoHeader.Pitch == 384 && ob->UsgFrameInfoHeader.BitCount == 897,
			L"G: the old reading gives exactly the device log values (cause of 0 frames/s and 'map not built')");
		Check(ok && pf.beams == 384 && pf.points == 897 && pf.pitch == 1024 && pf.bits == 8 && pf.scan2D && pf.compound && pf.subFrames == 3 && pf.subAngleRad.size() == 3
			&& fabs(pf.subAngleRad[0] * 57.29577951308232 + 10) < 1e-3 && fabs(pf.subAngleRad[1]) < 1e-9, L"G: ULTRASOUND2D_INFO read right: 384 x 897, 8 bit, Compound, 3 subframes -10 / 0 / +10");
		// B Standard format still read as before
		std::vector<BYTE> bb(sizeof(BULTRASOUND_INFO) + 383 * sizeof(USGBEAM_VECTOR), 0);
		BULTRASOUND_INFO* bi = (BULTRASOUND_INFO*)bb.data();
		bi->PointTime = 75; bi->UsgFrameInfoHeader.PointsPerBeam = 884; bi->UsgFrameInfoHeader.BeamsPerFrame = 384; bi->UsgFrameInfoHeader.BitCount = 8; bi->UsgFrameInfoHeader.Pitch = 1024;
		AM_MEDIA_TYPE mb{}; mb.formattype = FORMAT_BUltrasoundInfo; mb.cbFormat = (ULONG)bb.size(); mb.pbFormat = bb.data();
		ScFormat pb; const bool okb = ScParseInputFormat(&mb, pb);
		P(L"   B Standard (BULTRASOUND_INFO): %s beams=%d points=%d pitch=%d bits=%d, 2D %d\n", okb ? L"ok," : L"FAILED,", pb.beams, pb.points, pb.pitch, pb.bits, (int)pb.scan2D);
		Check(okb && pb.beams == 384 && pb.points == 884 && pb.pitch == 1024 && pb.bits == 8 && !pb.scan2D && pb.subFrames == 1, L"G: B Standard format unchanged");
		// ScInterp path (ACI off): 2D input frames are not given to the own output; B frames are
		ScInterpCallback* cb = new ScInterpCallback(NULL);
		cb->SetFrameSink(&disp);
		disp.SetAci(false);
		std::vector<BYTE> in8((size_t)1024 * 384, 0), interim((size_t)1000 * 800, 0);
		const long long r0 = disp.GetCounters().received;
		cb->MediaTypeCB(&mt, FALSE);
		for (int i = 0; i < 5; i++) cb->InInterimBufferCB(in8.data(), (int)in8.size(), interim.data(), (int)interim.size(), 0, 0, 0, 0);
		const long long r1 = disp.GetCounters().received; const long n2d = cb->Frames2D();
		cb->MediaTypeCB(&mb, FALSE);
		for (int i = 0; i < 5; i++) cb->InInterimBufferCB(in8.data(), (int)in8.size(), interim.data(), (int)interim.size(), 0, 0, 0, 0);
		const long long r2 = disp.GetCounters().received;
		const ScFormat ff = cb->GetFormat();
		P(L"   ScInterp callback, ACI off: 5 compound input frames -> own output received +%lld (not given: %ld); then 5 B Standard frames -> received +%lld; format now %dx%d, 2D %d\n",
			r1 - r0, n2d, r2 - r1, ff.beams, ff.points, (int)ff.scan2D);
		Check(r1 - r0 == 0 && n2d == 5 && r2 - r1 == 5 && !ff.scan2D, L"G: compound input not drawn by the own ScInterp output (Usgfw2 picture shown instead), B Standard drawn as before");
		cb->SetFrameSink(nullptr);
		disp.SetAci(true);
	}
	// H) compound, all subframes with nSubFrameIndex as from the device: L of the first full set = test_vectors_compound (frames 0, 1, 2)
	{
		disp.SetCompound(cp);
		std::this_thread::sleep_for(std::chrono::milliseconds(1700));      // compound not active, buffer reset
		{ AciIqGeom gx; Check(!AciIqGeomFromRf(rfi, 3, gx) && AciIqGeomFromRf(rfi, 2, gx) && gx.subIndex == 2, L"H: subframe index outside SubFramesNumber not given to the ACI chain"); }
		const AciCompStatus c0 = disp.GetCompStatus(0); const AciStatus s0 = disp.GetAciStatus(0);
		fedIdx.clear();
		feedDev({ 0, 1, 2, 0, 1 }, 400);       // 0 deg shown alone (compound not active yet); -10, +10, 0 wait (set learned when -10 repeats) -> output = Compute(0, 1, 2)
		const AciCompStatus c1 = disp.GetCompStatus(0); const AciStatus s1 = disp.GetAciStatus(0);
		disp.SetFrozen(true);
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		AciParams q = p; q.gain += 3; disp.SetAciParams(q);
		std::this_thread::sleep_for(std::chrono::milliseconds(400));
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		std::vector<float> Lr; std::vector<uint8_t> nr;
		auto readAll = [](const wchar_t* fn, void* dummy, std::vector<BYTE>& v) { FILE* f = nullptr; if (_wfopen_s(&f, fn, L"rb") || !f) return false; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); v.resize(n); bool ok = fread(v.data(), 1, n, f) == (size_t)n; fclose(f); return ok; };
		std::vector<BYTE> lb, nb;
		const bool rd = readAll(L"C:\\rx\\aci_chain\\test_vectors_compound\\L_corrected.f32", nullptr, lb) && readAll(L"C:\\rx\\aci_chain\\test_vectors_compound\\n_corrected.u8", nullptr, nb);
		double mx = 0; long long cmpN = 0;
		const float* lr = (const float*)lb.data();
		const bool sizeOk = rd && sh.avgL.size() == lb.size() / 4 && nb.size() == sh.avgL.size();
		if (sizeOk) for (size_t i = 0; i < sh.avgL.size(); i++) if (nb[i] > 0) { mx = (std::max)(mx, (double)fabs(sh.avgL[i] - lr[i])); cmpN++; }
		std::wstring idxs; for (int i : fedIdx) idxs += std::to_wstring(i) + L" ";
		P(L"H) compound on, Corrected, subframes 0, 1, 2, 0, 1 of COMP1 with nSubFrameIndex %sfrom one RF format: outputs +%lld, waiting +%lld, FA thread frames +%lld, displayed +%lld; "
			L"set %d angles; frozen L of the compound (%s) vs test_vectors_compound\\L_corrected.f32: %lld points with n > 0, max |dL| %.6f dB\n",
			idxs.c_str(), c1.outputs - c0.outputs, c1.waiting - c0.waiting, s1.faThFrames - s0.faThFrames, s1.displayed - s0.displayed, (int)c1.angles.size(),
			sh.fromAvg ? L"recomputed from the stored L" : L"NOT from the stored L", cmpN, mx);
		Check(c1.outputs - c0.outputs == 1 && c1.angles.size() == 3 && sizeOk && sh.fromAvg && cmpN > 0 && mx <= 0.01, L"H: compound of the first full set from device-like subframes = test_vectors_compound (<= 0.01 dB)");
		disp.SetAciParams(p); disp.SetFrozen(false);
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	}
	// I) continuous: 30 subframes 36 ms apart -> one compound output and one displayed frame per subframe; raster = offline
	{
		const AciCompStatus c0 = disp.GetCompStatus(0); const AciStatus s0 = disp.GetAciStatus(0);
		std::vector<int> ks; for (int k = 2; k < 32; k++) ks.push_back(k);
		feedDev(ks, 400);
		const AciCompStatus c1 = disp.GetCompStatus(0); const AciStatus s1 = disp.GetAciStatus(0);
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		std::vector<uint8_t> rm; offlineDev({ 29, 30, 31 }, p, rm, nullptr);
		const long long d = diffN(sh.rm, rm);
		const long long outs = c1.outputs - c0.outputs, wt = c1.waiting - c0.waiting, disp_ = s1.displayed - s0.displayed;
		P(L"I) 30 subframes (k 2..31) 36 ms apart: compound outputs +%lld, waiting +%lld, resets +%lld, displayed +%lld, FA dropped +%lld; subframe angles by index %s; "
			L"last raster vs offline compound of k 29-31 + Render: %lld different pixels\n", outs, wt, c1.resets - c0.resets, disp_, s1.faDropped - s0.faDropped, disp.SubAnglesStr().c_str(), d);
		Check(outs + wt == 30 && outs >= 26 && disp_ >= outs - 1 && d == 0, L"I: output on (almost) every subframe, displayed as many, raster bitwise = offline");
	}
	// J) set without 0 deg (only -10 / +10 subframes): the last subframe is shown alone on every subframe, the output does not stop
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(1700));
		const AciCompStatus c0 = disp.GetCompStatus(0); const AciStatus s0 = disp.GetAciStatus(0);
		std::vector<int> ks; for (int k = 0; (int)ks.size() < 20; k++) if (keyOf(frames[k % frames.size()].g.angleRad) != 0) ks.push_back(k);
		feedDev(ks, 400);
		const AciCompStatus c1 = disp.GetCompStatus(0); const AciStatus s1 = disp.GetAciStatus(0);
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		std::vector<uint8_t> rm; renderDev(ks.back(), p, rm);
		const long long d = diffN(sh.rm, rm);
		const long long disp_ = s1.displayed - s0.displayed, nz = c1.noZero - c0.noZero;
		P(L"J) 20 subframes -10 / +10 only (no 0 deg): set %d angles, 'no 0 deg' +%lld, compound outputs +%lld, displayed +%lld; status \"%s\"; "
			L"last raster vs Render of the last subframe alone: %lld different pixels\n", (int)c1.angles.size(), nz, c1.outputs - c0.outputs, disp_, c1.active ? L"active" : L"not active", d);
		Check(c1.angles.size() == 2 && nz >= 17 && disp_ >= nz - 1 && d == 0, L"J: without 0 deg every subframe is shown alone (output does not stop), bitwise");
	}
	// K) compound off: all subframes arrive, steered ones ignored, the 0 deg subframes (index 1) shown
	{
		AciCompParams offp = cp; offp.enabled = false; disp.SetCompound(offp);
		const AciCompStatus c0 = disp.GetCompStatus(0); const AciStatus s0 = disp.GetAciStatus(0);
		std::vector<int> ks; for (int k = 0; k < 18; k++) ks.push_back(k);
		feedDev(ks, 400);
		const AciCompStatus c1 = disp.GetCompStatus(0); const AciStatus s1 = disp.GetAciStatus(0);
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		int last0 = 0; for (int k : ks) if (keyOf(frames[k % frames.size()].g.angleRad) == 0) last0 = k;
		std::vector<uint8_t> rm; renderDev(last0, p, rm);
		const long long d = diffN(sh.rm, rm);
		P(L"K) compound off, 18 device-like subframes: ignored +%lld, displayed +%lld; raster vs Render of the last 0 deg subframe (k %d): %lld different pixels\n",
			c1.ignored - c0.ignored, s1.displayed - s0.displayed, last0, d);
		Check(c1.ignored - c0.ignored == 12 && s1.displayed - s0.displayed >= 5 && d == 0, L"K: compound off - 0 deg subframes shown, steered ignored, bitwise");
		disp.SetCompound(cp);
	}
	// L) 21.12 motion gate in the live path (TASK_artus_studio_compound_motion_gate.md): motion_gate 1, show_motion 1, noise profile of the active set;
	// 30 device-like subframes -> outputs continue, gate active, status filled; last raster = offline rolling AciCompound (gate on, the same
	// subframes in the same order) + Render, bitwise (when the FA thread dropped nothing)
	{
		AciProfile np; std::wstring ne;
		const bool nok = np.Load(L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\noise_L15-7H40-A5_10MHz_High.csv", &ne);
		AciCompParams gp = cp; gp.gate = true; gp.showMotion = true;
		disp.SetCompoundNoise(nok ? np.z : std::vector<double>(), nok ? np.v : std::vector<double>());
		disp.SetCompound(gp);
		std::this_thread::sleep_for(std::chrono::milliseconds(1700));
		const AciCompStatus c0 = disp.GetCompStatus(0); const AciStatus s0 = disp.GetAciStatus(0);
		std::vector<int> ks; for (int k = 0; k < 30; k++) ks.push_back(k);
		feedDev(ks, 400);
		const AciCompStatus c1 = disp.GetCompStatus(0); const AciStatus s1 = disp.GetAciStatus(0);
		ScOwnDisplay::AciShot sh; disp.GetAciShot(sh);
		const long long outs = c1.outputs - c0.outputs, wt = c1.waiting - c0.waiting, drop = s1.faDropped - s0.faDropped, disp_ = s1.displayed - s0.displayed;
		// offline: the last (outputs + waiting) subframes of ks went to the compound (the first 0 deg one may be shown alone before activation)
		const int nIn = (int)(outs + wt);
		AciCompound cg; cg.SetThreads(4); cg.Configure(gp, 10e6, (float)p.c.levelFloor, (p.lcc.on && p.lcc.iqBias) ? 0.5f : 0.0f);
		if (nok) cg.SetNoise(np.z, np.v);
		std::vector<float> Lg; std::wstring why; int lastRes = -9;
		for (int i = (int)ks.size() - nIn; i < (int)ks.size(); i++)
		{
			if (i < 0) continue;
			AciIqGeom g; devGeom(ks[i], g);
			const Fr& f = frames[ks[i] % frames.size()];
			AciCompSub cs; cs.I = (const int16_t*)f.buf.data() + 2; cs.Q = (const int16_t*)f.buf.data() + 3; cs.beamStride = pitchBytes / 2; cs.sampleStride = 2;
			cs.S = L; cs.B = R; cs.dzMm = g.dzMm; cs.x0Mm = g.x0Mm; cs.xStepMm = g.xStepMm; cs.z0Mm = g.z0Mm; cs.angleRad = g.angleRad; cs.beamX = g.beamX->data();
			std::vector<float> Lx;
			lastRes = cg.Add(cs, 36000LL * i, Lx, nullptr, &why);
			if (lastRes == 1) Lg.swap(Lx);
		}
		std::vector<uint8_t> rm;
		if (!Lg.empty())
		{
			AciIqGeom g0; devGeom(ks.back(), g0);
			AciChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(4);
			AciInput in; in.Lsrc = Lg.data(); in.L = L; in.R = R; in.dzMm = g0.dzMm; in.dxMm = g0.dxMm;
			std::vector<uint8_t> tr; int nz, nx;
			ch.Render(in, p, rm, nz, nx, &tr, nullptr);
		}
		const long long d = diffN(sh.rm, rm);
		P(L"L) motion gate on, show_motion 1, noise profile %s: compound outputs +%lld, waiting +%lld, displayed +%lld, FA dropped +%lld; gate on %d, active %d, noise %d, "
			L"motion mean 5 s %.3f (last %.3f), noise blocks %d / %d, gate %.2f / max %.2f ms; problem \"%s\"; last raster vs offline gate (%d subframes) + Render: %lld different pixels\n",
			nok ? L"loaded" : ne.c_str(), outs, wt, disp_, drop, c1.gateOn, c1.gateActive, c1.gateNoise, c1.gateMean5s, c1.gateMeanLast, c1.gateNoiseBlocks, c1.gateBlocks,
			c1.gateMsAvg, c1.gateMsMax, c1.problem.c_str(), nIn, d);
		Check(nok && outs >= 26 && disp_ >= outs - 1 && c1.gateOn && c1.gateActive && c1.gateNoise && c1.gateMean5s >= 0 && c1.gateMean5s <= 1 && c1.problem.empty() && c1.gateBlocks > 0,
			L"L: motion gate in the live path - outputs continue, gate active with the noise profile, status filled");
		if (drop == 0) Check(d == 0, L"L: live raster with the gate = offline rolling AciCompound with the gate + Render, bitwise");
		else P(L"   (FA thread dropped %lld subframes: bitwise comparison skipped)\n", drop);
		disp.SetCompound(cp);
	}
	disp.SetAci(false); disp.SetEnabled(false); disp.Shutdown();
	P(L"\nRESULT: %s (failures %d)\n", g_fail ? L"FAILED" : L"ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
