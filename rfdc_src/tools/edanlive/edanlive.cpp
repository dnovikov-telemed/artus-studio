// edanlive.cpp — проверка живого пути Edan-цепочки без прибора (тот же код, что в ArtUs Studio):
//   ScOwnDisplay::OnIqFrame (поток «RF») -> поток вывода (EdanChain + BuildEdanMap + RenderK + SetDIBitsToDevice в скрытое окно).
// 1) 200 кадров записи 10.12 (20 кадров × 10) в раскладке буфера прибора, ~33 к/с: сколько рассчитано, время, растр, карта.
// 2) Карта растра на окно 1000×800 (раскладка «по габариту», 128 строк Usgfw2 по 0,3 мм, как у L15-7H40-A5): кадр -> edanlive_screen.pgm.
// 3) Калибровка: StartCalib(20) + 20 кадров через OnIqFrame -> профиль = calib_L15-7H40-A5_10MHz_P0_F13.csv.
// 4) Смена геометрии во время калибровки -> отказ с причиной.
// 15.12c (C:\rx\TASK_artus_studio_fa_order.md): argv: <out> <threads> <lcc|nolcc> <FA mode> <before_lcc|after_gray> [lcc window mm];
// 7) Freeze: 30 frames -> Freeze -> Gain +6 -> DR 60 -> 80 -> F12 -> Detail DR 94 -> 80; every recomputed frame = offline render
//    (before_lcc: of the stored averaged L; otherwise of the last I+Q frame) with the new values, bitwise; sigma dB 30-38 mm before / after Gain +6.
#include "stdafx.h"
#include <initguid.h>
#include "ScDisplay.h"
#include "EdanChain.h"
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <thread>
#include <io.h>
#include <fcntl.h>

// sigma (dB) of two frames a, b on the same samples: gray in dB minus local mean (box 2 x 2 mm) in the zone z0..z1 mm,
// central 80 % of the width; only samples not clipped (0 / 255) in either frame, local mean also over such samples only
static void ZoneSigma2(const std::vector<uint8_t>& a, double dra, const std::vector<uint8_t>& b, double drb, int nz, int nx, double dzO, double dxO,
                       double z0, double z1, double& sa, double& sb, double& usedPct)
{
	const int k0 = (int)std::lround(z0 / dzO), k1 = (std::min)(nz, (int)std::lround(z1 / dzO));
	const int j0 = nx / 10, j1 = nx - nx / 10;
	const int hz = (std::max)(1, (int)std::lround(1.0 / dzO)), hx = (std::max)(1, (int)std::lround(1.0 / dxO));
	auto okp = [&](size_t i) { return a[i] != 0 && a[i] != 255 && b[i] != 0 && b[i] != 255; };
	double s1a = 0, s2a = 0, s1b = 0, s2b = 0; long long n = 0, all = 0;
	for (int k = k0; k < k1; k++)
		for (int j = j0; j < j1; j++)
		{
			all++;
			const size_t i0 = (size_t)k * nx + j;
			if (!okp(i0)) continue;
			double ma = 0, mb = 0; int c = 0;
			for (int y = (std::max)(0, k - hz); y <= (std::min)(nz - 1, k + hz); y++)
				for (int x = (std::max)(0, j - hx); x <= (std::min)(nx - 1, j + hx); x++) { const size_t i = (size_t)y * nx + x; if (okp(i)) { ma += a[i]; mb += b[i]; c++; } }
			const double da = (a[i0] - ma / c) * dra / 256.0, db = (b[i0] - mb / c) * drb / 256.0;
			s1a += da; s2a += da * da; s1b += db; s2b += db * db; n++;
		}
	sa = sb = 0; usedPct = all ? 100.0 * n / all : 0;
	if (n < 3) return;
	sa = std::sqrt((std::max)(s2a / n - (s1a / n) * (s1a / n), 0.0));
	sb = std::sqrt((std::max)(s2b / n - (s1b / n) * (s1b / n), 0.0));
}

// sigma (dB) of gray minus local mean (box 2 x 2 mm) in the zone z0..z1 mm, central 80 % of the width; 0 / 255 left out
static double ZoneSigma(const std::vector<uint8_t>& rm, int nz, int nx, double dzO, double dxO, double dr, double z0, double z1)
{
	const int k0 = (int)std::lround(z0 / dzO), k1 = (std::min)(nz, (int)std::lround(z1 / dzO));
	const int j0 = nx / 10, j1 = nx - nx / 10;
	const int hz = (std::max)(1, (int)std::lround(1.0 / dzO)), hx = (std::max)(1, (int)std::lround(1.0 / dxO));
	double s1 = 0, s2 = 0; long long n = 0;
	for (int k = k0; k < k1; k++)
		for (int j = j0; j < j1; j++)
		{
			const int g = rm[(size_t)k * nx + j];
			if (g == 0 || g == 255) continue;
			double m = 0; int c = 0;
			for (int a = (std::max)(0, k - hz); a <= (std::min)(nz - 1, k + hz); a++)
				for (int b = (std::max)(0, j - hx); b <= (std::min)(nx - 1, j + hx); b++) { m += rm[(size_t)a * nx + b]; c++; }
			const double d = (g - m / c) * dr / 256.0;
			s1 += d; s2 += d * d; n++;
		}
	if (n < 3) return 0;
	const double mu = s1 / n;
	return std::sqrt((std::max)(s2 / n - mu * mu, 0.0));
}

static std::vector<char> ReadAll(const std::wstring& f)
{
	std::vector<char> d; FILE* fp = nullptr;
	if (_wfopen_s(&fp, f.c_str(), L"rb") || !fp) return d;
	fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
	d.resize(n); fread(d.data(), 1, n, fp); fclose(fp); return d;
}

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) { wprintf(L"AfxWinInit не прошёл\n"); return 2; }
	std::wstring dir = L"C:\\rx\\edan_chain";
	std::wstring rec = L"C:\\rx\\recordings\\ELEV1\\ArtUs_20261210\\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin";
	std::wstring out = argc > 1 ? argv[1] : L".";
	ScLogInit(out + L"\\edanlive_sc_interp.log");
	int fails = 0;

	// кадры записи -> буфер прибора: на луч Pitch байт = [ts 2×int16][I0 Q0 I1 Q1 ...] (+ запас)
	auto rd = ReadAll(rec);
	const int L = 2075, R = 384, pitchBytes = 4 * (L + 1) + 16;
	std::vector<std::vector<BYTE>> frames;
	size_t off = 6;
	while (rd.size() > 6 && off + 52 <= rd.size())
	{
		const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
		const int fL = A[7], fR = A[8], bits = A[10], P = (std::max)(1, A[12]);
		if (bits != 32 || fL != L || fR != R || P != 1) break;
		off += 12 * (size_t)fR + 4 * (size_t)fR;
		const int16_t* x = (const int16_t*)(rd.data() + off); off += 2 * 2 * (size_t)L * R;
		std::vector<BYTE> b((size_t)pitchBytes * R, 0);
		for (int c = 0; c < R; c++)
		{
			int16_t* d = (int16_t*)(b.data() + (size_t)c * pitchBytes);
			for (int l = 0; l < L; l++) { d[2 + 2 * l] = x[(size_t)c * L + l]; d[3 + 2 * l] = x[(size_t)L * R + (size_t)c * L + l]; }
		}
		frames.push_back(std::move(b));
	}
	wprintf(L"кадров I/Q в записи: %zu (%d точек × %d лучей)\n", frames.size(), L, R);
	if (frames.size() < 20) return 2;
	EdanIqGeom g; g.beams = R; g.samples = L; g.pitchBytes = pitchBytes; g.dzMm = 25e-9 * 1540.0 / 2.0 * 1000.0;
	g.x0Mm = -19.2; g.xStepMm = 0.1; g.dxMm = 0.1; g.z0Mm = 0;   // UsgBeamVector записи: −19200..19200 мкм, шаг 100

	// карта Usgfw2 «по габариту»: 128 строк по 0,3 мм (x −19,05..19,05), dz 0,0385 мм, 1040 точек; окно 1000×800
	ScMap nat; nat.width = 1000; nat.height = 800; nat.beams = 128; nat.points = 1040; nat.pitch = 1040;
	const double pitchN = 0.3, dzN = 0.0385, Wmm = 128 * pitchN, Hmm = 1039 * dzN;
	const double s = (std::min)(nat.width / Wmm, nat.height / Hmm), x0 = (nat.width - Wmm * s) / 2;
	nat.u.assign(nat.width, -1); nat.v.assign(nat.height, -1);
	for (int x = 0; x < nat.width; x++) { double uu = (x + 0.5 - x0) / s / pitchN - 0.5; if (uu >= -0.5 && uu <= 127.5) nat.u[x] = (float)(std::min)((std::max)(uu, 0.0), 127.0); }
	for (int y = 0; y < nat.height; y++) { double v = (y / s) / dzN; if (v <= 1039) nat.v[y] = (float)v; }
	for (int i = 0; i < 128; i++) nat.lineXmm.push_back((float)(-19.05 + i * pitchN));
	nat.beamPitchMm = pitchN; nat.dzMm = dzN; nat.layoutMode = 1; nat.scalePxPerMm = s; nat.fillOutside = true;
	nat.BuildKernels();
	auto natP = std::make_shared<ScMap>(nat);

	EdanProfile cal, tgt; std::wstring err;
	cal.Load(dir + L"\\calib_stdapod_20261211\\calib_L15-7H40-A5_10MHz_P0_F13.csv", &err); tgt.Load(dir + L"\\target_edan_L12-5HQ_F8-11.csv", &err);   // 15.12: old profiles moved (calib_dir = C:\rx\calib\active)

	// --- 2) карта растра и кадр «как на экране» (статические функции — те же, что вызывает поток вывода) ---
	{
		EdanChain ch; ch.SetProfiles(cal, tgt);
		EdanInput in; in.I = (const int16_t*)frames[0].data() + 2; in.Q = (const int16_t*)frames[0].data() + 3; in.beamStride = pitchBytes / 2; in.sampleStride = 2;
		in.L = L; in.R = R; in.dzMm = g.dzMm; in.dxMm = g.dxMm;
		EdanParams p; std::vector<uint8_t> rm, tr; int nz, nx;
		ch.Render(in, p, rm, nz, nx, &tr, nullptr);
		std::wstring note;
		auto em = ScOwnDisplay::BuildEdanMap(nat, nz, nx, ch.OutDzMm(), ch.OutDxMm(), g, &note);
		wprintf(L"2) карта растра %d×%d на окно %d×%d: %s\n", nz, nx, nat.width, nat.height, note.c_str());
		std::vector<BYTE> scr; std::wstring why;
		const bool ok = em && ScOwnDisplay::RenderFrame(tr, *em, scr, SC_K_CATROM, &why);
		if (!ok || note.find(L"mapped in mm") == std::wstring::npos   /* 15.12: text is English since 11.12 */) { wprintf(L"   НЕ ПРОШЁЛ (%s)\n", why.c_str()); fails++; }
		else
		{
			// проверка привязки: центр окна по x -> луч растра ≈ (nx−1)/2; глубина 20 мм -> точка ≈ 20/0,0641
			const int xc = nat.width / 2; const int y20 = (int)std::lround(20.0 * s);
			wprintf(L"   x = центр окна -> луч растра %.2f (середина %.1f); y = 20 мм -> точка растра %.2f (ожидается %.2f)\n", em->u[xc], (nx - 1) / 2.0, em->v[y20], 20.0 / ch.OutDzMm() * (y20 / s * 1.0 / 20.0));
			const int stride = (nat.width + 3) & ~3;
			FILE* f = nullptr; _wfopen_s(&f, (out + L"\\edanlive_screen.pgm").c_str(), L"wb");
			if (f) { fprintf(f, "P5\n%d %d\n255\n", nat.width, nat.height); for (int y = 0; y < nat.height; y++) fwrite(scr.data() + (size_t)y * stride, 1, nat.width, f); fclose(f); }
			// яркость ткани 12–20 мм (медиана по центральной полосе вне кист — оценка: вся ширина)
			std::vector<int> v; for (int k = (int)(12 / ch.OutDzMm()); k < (int)(20 / ch.OutDzMm()); k++) for (int j = 0; j < nx; j++) v.push_back(rm[(size_t)k * nx + j]);
			std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
			wprintf(L"   медиана серого на растре Edan, 12–20 мм, вся ширина (G 46, DR 60): %d\n", v[v.size() / 2]);
		}
	}

	// --- 1) живой путь с потоком вывода ---
	{
		CWnd host;
		CString cls = AfxRegisterWndClass(0);
		host.CreateEx(0, cls, L"edanlive", WS_POPUP, CRect(0, 0, 1000, 800), NULL, 0);
		ScOwnDisplay disp;
		disp.CreateDisplay(&host, CRect(0, 0, 1000, 800));
		disp.SetMap(natP);
		disp.SetEdanProfiles(cal, tgt);
		EdanParams p;
		const bool lccOn = argc > 3 && _wcsicmp(argv[3], L"lcc") == 0;     // 15.12: LCC in the output thread
		p.lcc.on = lccOn;
		p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 13; p.lcc.detailDr = 94; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr);
		p.lcc.windowMm = argc > 6 ? _wtof(argv[6]) : 2.5;
		disp.SetEdanParams(p);
		// 15.12b: frame averaging mode (argv[4]: off | trad1 | trad2 | trad3 | adaptive); 15.12c: argv[5] order
		EdanFaParams fap; fap.mode = argc > 4 ? (std::max)(0, EdanFaModeFromName(argv[4])) : 0;
		fap.order = argc > 5 ? (std::max)(0, EdanFaOrderFromName(argv[5])) : EDAN_FA_BEFORE_LCC;
		disp.SetEdanFa(fap);
		wprintf(L"   run: FA %s, order %s, LCC %s (return_bright, knee 13 dB, Detail DR 94 -> k %.2f, window %.1f mm), threads %d\n", EdanFaModeName(fap.mode), EdanFaOrderName(fap.order),
			lccOn ? L"ON" : L"off", p.lcc.k, p.lcc.windowMm, argc > 2 ? _wtoi(argv[2]) : 2);
		disp.SetEdanThreads(argc > 2 ? _wtoi(argv[2]) : 2);
		disp.SetMaxFps(60);
		disp.SetEnabled(true);
		disp.SetEdan(true);
		if (!disp.WantsIq()) { wprintf(L"1) WantsIq() = false при включённых выводе и Edan — НЕ ПРОШЁЛ\n"); fails++; }
		auto t0 = std::chrono::steady_clock::now();
		for (int k = 0; k < 200; k++)
		{
			if (lccOn && k == 50) disp.SetBanner(L"LCC ON", 1000);      // banner drawn by the output thread
			const auto& fr = frames[k % frames.size()];
			disp.OnIqFrame(fr.data(), fr.size(), g);
			std::this_thread::sleep_until(t0 + std::chrono::microseconds(30200LL * (k + 1)));   // 33,1 к/с, как запись
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		EdanStatus st = disp.GetEdanStatus(0);
		auto cn = disp.GetCounters();
		wprintf(L"   LCC %s: LCC part avg %.2f ms, max %.2f ms, box %dx%d\n", lccOn ? L"ON" : L"off", st.lccMsAvg, st.lccMsMax, st.lccWz, st.lccWx);
		wprintf(L"   frame averaging %s: part avg %.2f ms, max %.2f ms; frames averaged %lld; dt %.1f ms; weight %.3f\n", EdanFaModeName(fap.mode), st.faMsAvg, st.faMsMax, st.faFrames, st.faDtMs, st.faAlpha);
		if (fap.mode != EDAN_FA_OFF && (st.faFrames < 150 || st.faDtMs < 20 || st.faDtMs > 45)) { wprintf(L"   frame averaging: НЕ ПРОШЁЛ\n"); fails++; }
		wprintf(L"1) живой путь: I/Q подано 200, получено %lld; кадров Edan рассчитано %lld; выведено %lld, пропущено %lld; расчёт: среднее %.2f мс, макс %.2f мс; растр %d×%d (%.4f × %.4f мм); проблема: «%s»\n",
			st.iqIn, st.frames, cn.drawn, cn.skipped, st.msAvg, st.msMax, st.nz, st.nx, st.outDz, st.outDx, st.problem.c_str());
		if (st.frames < 150 || st.nz != 623 || st.nx != 254 || !st.problem.empty() || cn.drawn < 150) { wprintf(L"   НЕ ПРОШЁЛ\n"); fails++; }
		// 15.12c, check 7: 30 frames -> Freeze -> Gain +6 -> DR 60 -> 80 -> F12 -> Detail DR 94 -> 80
		{
			disp.ResetEdanFa();
			auto t1 = std::chrono::steady_clock::now();
			for (int k = 0; k < 30; k++)
			{
				const auto& fr = frames[k % frames.size()];
				disp.OnIqFrame(fr.data(), fr.size(), g);
				std::this_thread::sleep_until(t1 + std::chrono::microseconds(30200LL * (k + 1)));
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			ScOwnDisplay::EdanShot live; disp.GetEdanShot(live);
			const long long frzSeq0 = live.seq;
			auto cn0 = disp.GetCounters();
			disp.SetFrozen(true);
			std::this_thread::sleep_for(std::chrono::milliseconds(300));
			const bool avgExpected = fap.mode != EDAN_FA_OFF && fap.order == EDAN_FA_BEFORE_LCC;
			const auto& lastFr = frames[29 % frames.size()];
			EdanChain off; off.SetProfiles(cal, tgt); off.SetThreads(2);
			struct Step { const wchar_t* name; EdanParams p; };
			std::vector<Step> steps;
			EdanParams q = p; steps.push_back({ L"Freeze (same values)", q });
			q.gain += 6; steps.push_back({ L"Gain +6", q });
			q.dr = 80; q.lcc.k = q.lcc.c.KFor(q.dr, q.lcc.detailDr); steps.push_back({ L"DR 60 -> 80", q });
			q.lcc.on = !q.lcc.on; steps.push_back({ L"F12 (LCC switch)", q });
			q.lcc.on = !q.lcc.on; q.lcc.detailDr = 80; q.lcc.k = q.lcc.c.KFor(q.dr, q.lcc.detailDr); steps.push_back({ L"F12 back + Detail DR 94 -> 80", q });
			unsigned long long hL = 0; bool hSame = true; int okN = 0;
			double sigLive = ZoneSigma(live.rm, live.nz, live.nx, 40.0 / 624.0, 0.151, p.dr, 30, 38), sigG = 0, sigF = 0;
			std::vector<uint8_t> rmGain;
			wprintf(L"7) Freeze, FA %s, order %s: last live frame sigma 30-38 mm %.3f dB\n", EdanFaModeName(fap.mode), EdanFaOrderName(fap.order), sigLive);
			for (size_t si = 0; si < steps.size(); si++)
			{
				if (si > 0) { disp.SetEdanParams(steps[si].p); std::this_thread::sleep_for(std::chrono::milliseconds(300)); }
				ScOwnDisplay::EdanShot sh; disp.GetEdanShot(sh);
				std::vector<uint8_t> rm2, tr2; int nz2, nx2;
				EdanInput in;
				if (sh.fromAvg) { in.Lsrc = sh.avgL.data(); in.L = sh.L; in.R = sh.R; }
				else { in.I = (const int16_t*)lastFr.data() + 2; in.Q = (const int16_t*)lastFr.data() + 3; in.beamStride = pitchBytes / 2; in.sampleStride = 2; in.L = L; in.R = R; }
				in.dzMm = g.dzMm; in.dxMm = g.dxMm;
				off.Render(in, steps[si].p, rm2, nz2, nx2, &tr2, nullptr);
				const bool eq = sh.rm == rm2 && sh.p == steps[si].p && sh.redraw && sh.seq > frzSeq0;
				const bool modeOk = sh.fromAvg == avgExpected;
				if (sh.fromAvg)
				{
					unsigned long long h = 1469598103934665603ULL; const unsigned char* b = (const unsigned char*)sh.avgL.data();
					for (size_t i = 0; i < sh.avgL.size() * sizeof(float); i++) { h ^= b[i]; h *= 1099511628211ULL; }
					if (si == 0) hL = h; else hSame = hSame && h == hL;
				}
				const double sg = ZoneSigma(sh.rm, sh.nz, sh.nx, 40.0 / 624.0, 0.151, steps[si].p.dr, 30, 38);
				if (si == 0) sigF = sg;
				if (si == 1) { sigG = sg; rmGain = sh.rm; }
				const bool sameAsLive = si == 0 ? sh.rm == live.rm : true;
				wprintf(L"   %-30s recomputed from %s: = offline render %s; sigma 30-38 mm %.3f dB%s -> %s\n", steps[si].name,
					sh.fromAvg ? L"stored averaged L" : L"last I+Q frame alone", eq ? L"bitwise" : L"DIFFERENT", sg,
					si == 0 ? (sameAsLive ? L"; = last live frame (bitwise)" : L"; differs from the last live frame") : L"",
					eq && modeOk ? L"OK" : L"НЕ ПРОШЁЛ");
				if (eq && modeOk) okN++; else fails++;
			}
			EdanStatus sf = disp.GetEdanStatus(0);
			auto cn1 = disp.GetCounters();
			double sa = 0, sb = 0, used = 0;
			if (rmGain.size() == live.rm.size()) ZoneSigma2(live.rm, p.dr, rmGain, p.dr, live.nz, live.nx, 40.0 / 624.0, 0.151, 30, 38, sa, sb, used);
			const double dS = std::fabs(sb - sa);
			const bool sOk = dS < 0.1;
			wprintf(L"   sigma 30-38 mm, each frame on its own unclipped samples: live %.3f dB, after Gain +6 %.3f dB (%.3f dB apart; 0 / 255 samples differ between the frames)\n", sigLive, sigG, std::fabs(sigG - sigLive));
			wprintf(L"   averaged L unchanged over all recomputes: %s; status: %s (frames %lld), recomputed %lld, drawn %lld\n", avgExpected ? (hSame ? L"yes (bitwise)" : L"NO") : L"- (no stored L)",
				sf.fromAvg ? L"FROZEN: averaged frame recomputed" : L"FROZEN: one frame from its I+Q", sf.avgFrames, sf.recomputed, cn1.drawn - cn0.drawn);
			wprintf(L"   sigma 30-38 mm on the same samples (unclipped in both, %.1f %% of the zone): live %.3f dB, after Gain +6 %.3f dB, difference %.3f dB (< 0.1) -> %s\n", used, sa, sb, dS, sOk ? L"OK" : L"НЕ ПРОШЁЛ");
			if (!sOk && avgExpected) fails++;
			if (avgExpected && !hSame) fails++;
			disp.SetFrozen(false);
			disp.SetEdanParams(p);
		}
		// выключение Edan: строки Usgfw2 снова идут в вывод
		disp.SetEdan(false);
		if (disp.WantsIq()) { wprintf(L"   WantsIq() после выключения = true — НЕ ПРОШЁЛ\n"); fails++; }

		// --- 3) калибровка (вывод Edan выключен — калибровка работает и без него) ---
		if (!disp.StartCalib(20, NULL, 0, &err)) { wprintf(L"3) StartCalib: %s — НЕ ПРОШЁЛ\n", err.c_str()); fails++; }
		else
		{
			for (int k = 0; k < 25; k++) disp.OnIqFrame(frames[k % 20].data(), frames[k % 20].size(), g);   // лишние 5 кадров не берутся
			for (int i = 0; i < 300 && disp.CalibBusy(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
			std::vector<double> zq, pq; EdanIqGeom cg; int n; std::wstring e;
			const bool ok = disp.TakeCalibResult(zq, pq, cg, n, e);
			double mx = 0; size_t bad = 0;
			for (size_t i = 0; i < zq.size() && i < cal.z.size(); i++) { double d = std::fabs(std::round(pq[i] * 100) / 100 - cal.v[i]); mx = (std::max)(mx, d); if (d > 0.0101 || std::fabs(zq[i] - cal.z[i]) > 1e-9) bad++; }
			const bool pass = ok && n == 20 && zq.size() == cal.z.size() && bad == 0;
			wprintf(L"3) калибровка через OnIqFrame: %s, кадров %d, точек %zu (в файле %zu), макс |разн.| %.3f дБ -> %s\n", ok ? L"готово" : e.c_str(), n, zq.size(), cal.z.size(), mx, pass ? L"OK" : L"НЕ ПРОШЁЛ");
			if (!pass) fails++;
		}
		// --- 4) смена геометрии во время калибровки ---
		disp.StartCalib(20, NULL, 0, &err);
		disp.OnIqFrame(frames[0].data(), frames[0].size(), g);
		EdanIqGeom g2 = g; g2.samples = L - 100;
		disp.OnIqFrame(frames[1].data(), frames[1].size(), g2);
		std::vector<double> zq, pq; EdanIqGeom cg; int n; std::wstring e;
		const bool ok4 = disp.TakeCalibResult(zq, pq, cg, n, e);
		wprintf(L"4) смена геометрии во время калибровки: %s; занята: %s -> %s\n", e.c_str(), disp.CalibBusy() ? L"да" : L"нет", (!ok4 && !disp.CalibBusy() && !e.empty()) ? L"OK" : L"НЕ ПРОШЁЛ");
		if (ok4 || disp.CalibBusy()) fails++;
		disp.SetEnabled(false);
		disp.Shutdown();
		host.DestroyWindow();
	}
	wprintf(L"\nИТОГ: %s (ошибок %d)\n", fails ? L"ЕСТЬ ОШИБКИ" : L"ВСЕ ПРОВЕРКИ ПРОШЛИ", fails);
	return fails ? 1 : 0;
}
