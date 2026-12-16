// fatest.cpp — проверка FA без прибора (ArtUs Studio шаг 2, «Проверка без прибора»).
// 1) Неподвижный спекл + гауссов шум σ=4, 62 к/с: подавление шума (метрика FA и прямой расчёт) против ожидаемого для τ.
// 2) Сдвиг картинки на 1 луч за кадр: доля движения > 90 %, выход не отстаёт больше чем на 1 кадр.
// 3) Время FA на кадре 384x546.
// 4) Живой путь: ScOwnDisplay::OnInputFrame (FA) + ScInputRecorder (input.bin + fa.bin) -> запись TEST-FA для fa_offline.exe.
#include "stdafx.h"
#include <initguid.h>
#include "ScDisplay.h"
#include "ScRecorder.h"
#include "FrameAvg.h"
#include <cstdio>
#include <cmath>
#include <random>
#include <io.h>
#include <fcntl.h>

static const int B = 384, P = 546, PITCH = 1024;

static void MakeSpeckle(std::vector<uint8_t>& base, std::mt19937& rng)
{
	std::uniform_int_distribution<int> u(40, 200);
	base.resize((size_t)B * PITCH);
	for (auto& v : base) v = (uint8_t)u(rng);
}
static void Noisy(const std::vector<uint8_t>& base, std::vector<uint8_t>& fr, std::mt19937& rng, double sigma, int shiftBeams)
{
	std::normal_distribution<double> nd(0.0, sigma);
	fr.resize(base.size());
	for (int b = 0; b < B; b++)
	{
		const uint8_t* s = base.data() + (size_t)(((b - shiftBeams) % B + B) % B) * PITCH;
		uint8_t* d = fr.data() + (size_t)b * PITCH;
		for (int p = 0; p < PITCH; p++) { int v = (int)std::lround(s[p] + nd(rng)); d[p] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
	}
}

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	std::wstring root = argc > 1 ? argv[1] : L"C:\\rx\\recordings";
	std::mt19937 rng(12345);
	FaGeom g; g.beamPitchMm = 0.1; g.dzMm = 0.0385;
	const long long dt = 16129;   // 62 к/с
	FaParams p; p.tauS = 0.30; p.thr = 3.0; p.winMm = 1.0; p.mode = 0; p.thrLevels = 10;   // BUGS п.4: простой режим, T = 10 уровней

	// --- 1. неподвижный спекл + шум σ=4 ---
	{
		std::vector<uint8_t> base, x, y((size_t)B * PITCH), xp, yp;
		MakeSpeckle(base, rng);
		FrameAverager fa; fa.SetParams(p);
		double sIn = 0, sOut = 0; long long cnt = 0; double motionSum = 0; int mc = 0;
		for (int k = 0; k < 600; k++)
		{
			Noisy(base, x, rng, 4.0, 0);
			fa.Process(x.data(), B, P, PITCH, g, k * dt, y.data());
			if (k >= 300)        // после установления: прямой расчёт временного шума входа и выхода
			{
				for (int b = 0; b < B; b += 3) for (int q = 0; q < P; q += 3)
				{
					double dx = (double)x[(size_t)b * PITCH + q] - xp[(size_t)b * PITCH + q], dy = (double)y[(size_t)b * PITCH + q] - yp[(size_t)b * PITCH + q];
					sIn += dx * dx; sOut += dy * dy; cnt++;
				}
				motionSum += fa.Stats().motionPct; mc++;
			}
			xp = x; yp = y;
		}
		FaStats s = fa.Stats();
		const double k = s.kmin;
		const double expectNoQ = std::sqrt((2.0 - k) / (k * k));   // по разности соседних кадров: Var(Δx)/Var(Δy) = (2-k)/k² (EMA, белый шум)
		const double expectAmp = std::sqrt((2.0 - k) / k);         // по амплитуде шума: σx/σy
		const double varOut = 16.0 * k / (2.0 - k) + 1.0 / 12.0;    // + шум округления до 8 бит
		const double expectQ = std::sqrt(16.0 / varOut);
		wprintf(L"1) спекл + шум σ=4, 62 к/с, простой режим T=10 уровней, τ=%.2f: kmin=%.4f (Δt %.2f мс), окно %dx%d, σt=%.2f; ложное «движение» в среднем %.2f %%\n",
			p.tauS, k, s.dtMs, s.wb, s.wp, s.sigma, motionSum / mc);
		wprintf(L"   подавление шума (разность соседних кадров, по S/256): метрика FA %.2f×, теория EMA %.2f×; амплитуда шума меньше в %.2f× (теория)\n   мерцание на экране (разность соседних кадров по 8-битному выходу): метрика %.2f×, прямой расчёт %.2f× — меньше, чем по S/256: округление до 8 бит добавляет мерцание\n",
			s.suppression, expectNoQ, expectAmp, s.flicker, std::sqrt(sIn / sOut));
	}
	// --- 2. сдвиг на 1 луч за кадр ---
	{
		std::vector<uint8_t> base, x, y((size_t)B * PITCH), xprev;
		MakeSpeckle(base, rng);
		FrameAverager fa; fa.SetParams(p);
		double motionMin = 100, motionSum = 0; int mc = 0, lagOk = 0, lagN = 0;
		for (int k = 0; k < 300; k++)
		{
			Noisy(base, x, rng, 4.0, k);
			fa.Process(x.data(), B, P, PITCH, g, k * dt, y.data());
			if (k >= 10)
			{
				double m = fa.Stats().motionPct; motionSum += m; mc++; if (m < motionMin) motionMin = m;
				double dCur = 0, dPrev = 0;
				for (int b = 0; b < B; b++) for (int q = 0; q < P; q += 2)
				{
					size_t i = (size_t)b * PITCH + q;
					dCur += std::abs((int)y[i] - (int)x[i]); dPrev += std::abs((int)y[i] - (int)xprev[i]);
				}
				lagN++; if (dCur <= dPrev) lagOk++;
			}
			xprev = x;
		}
		wprintf(L"2) сдвиг на 1 луч за кадр: доля движения средняя %.1f %%, минимальная %.1f %%; выход ближе к текущему кадру, чем к предыдущему, в %d из %d кадров\n",
			motionSum / mc, motionMin, lagOk, lagN);
	}
	// --- 3. время ---
	{
		std::vector<uint8_t> base, x, y((size_t)B * PITCH);
		MakeSpeckle(base, rng);
		FrameAverager fa; fa.SetParams(p);
		double tsum = 0, tmax = 0; int n = 0;
		for (int k = 0; k < 400; k++)
		{
			Noisy(base, x, rng, 4.0, (k / 100) % 2 ? k : 0);   // покой и движение
			fa.Process(x.data(), B, P, PITCH, g, k * dt, y.data());
			double a, m; fa.TakeTiming(a, m);
			if (k >= 20) { tsum += a; tmax = (std::max)(tmax, m); n++; }
		}
		wprintf(L"3) время FA, кадр %dx%d (окно 1 мм = %d лучей x %d точек): среднее %.3f мс, макс %.3f мс\n", B, P, fa.Stats().wb, fa.Stats().wp, tsum / n, tmax);
		FaParams p3 = p; p3.winMm = 3.0; fa.SetParams(p3); tsum = 0; tmax = 0; n = 0;
		for (int k = 400; k < 600; k++)
		{
			Noisy(base, x, rng, 4.0, 0);
			fa.Process(x.data(), B, P, PITCH, g, k * dt, y.data());
			double a, m; fa.TakeTiming(a, m); tsum += a; tmax = (std::max)(tmax, m); n++;
		}
		wprintf(L"   окно 3 мм (%d x %d): среднее %.3f мс, макс %.3f мс\n", fa.Stats().wb, fa.Stats().wp, tsum / n, tmax);
	}
	// --- 4. живой путь: вывод ScInterp (FA) + запись входа с fa.bin ---
	{
		std::wstring dir = root + L"\\TEST-FA";
		CreateDirectoryW(root.c_str(), NULL); CreateDirectoryW(dir.c_str(), NULL);
		ScOwnDisplay disp;                    // окно не создаётся: только приём кадров и FA
		disp.SetEnabled(true);
		auto map = std::make_shared<ScMap>(); map->beamPitchMm = g.beamPitchMm; map->dzMm = g.dzMm;
		disp.SetMap(map);
		disp.SetFaParams(p);
		ScInputRecorder rec;
		disp.SetRecTap(&rec);
		std::vector<uint8_t> base, x;
		MakeSpeckle(base, rng);
		long long t = 5000000; long call = 100;
		// 30 кадров до записи (FA уже работает), затем запись 200 кадров: покой, движение, покой
		std::wstring err;
		for (int k = 0; k < 230; k++)
		{
			if (k == 30) rec.Start(dir, 512u << 20, &err, true);
			int shift = (k >= 100 && k < 160) ? (k - 100) : (k >= 160 ? 60 : 0);
			Noisy(base, x, rng, 4.0, shift);
			disp.OnInputFrame(x.data(), (int)x.size(), B, P, PITCH, 8, call, t);   // тот же порядок, что в InInterimBufferCB
			rec.OnInputFrame(x.data(), (int)x.size(), B, P, PITCH, 8, call, t);
			t += dt + (k % 7) * 37;    // неровный интервал
			call++;
		}
		rec.Stop();
		ScRecMeta m; m.label = L"synthetic FA"; m.started = L"2026-11-26T00:00:00"; m.stopReason = L"test";
		m.faOn = true; m.faTau = p.tauS; m.faThr = p.thr; m.faWin = p.winMm; m.beamPitchMm = g.beamPitchMm; m.dzMm = g.dzMm; m.pointTime = 50;
		rec.WriteJson(m, {}, &err);
		auto s = rec.GetStats();
		wprintf(L"4) живой путь -> %s: кадров входа %lld, кадров fa.bin %lld, сбой синхронизации FA: %s\n", dir.c_str(), s.frames, s.faFrames, s.faSyncFailed ? L"да" : L"нет");
	}
	return 0;
}
