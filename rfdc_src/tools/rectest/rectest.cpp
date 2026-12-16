// Офлайн-проверка записи входа ArtUs Studio (шаг 1, «Проверка без прибора»): тот же ScRecorder.cpp, что в программе.
// 1) TEST-SYNTH: 150 кадров 192x546 (pitch 1024) каждые ~16 мс, значение байта = (кадр + луч + точка) & 255,
//    после кадра 59 пропущено 2 номера вызова (проверка счётчика разрывов); сценарий 3 шага -> events.json.
// 2) TEST-SPEED: 900 кадров High 384x546 (pitch 1024) без пауз — скорость записи и пропуски при переполнении.
#include "stdafx.h"
#include <initguid.h>
#include "ScRecorder.h"
#include <cstdio>
#include <io.h>
#include <fcntl.h>

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	std::wstring root = argc > 1 ? argv[1] : L"C:\\rx\\recordings";
	CreateDirectoryW(root.c_str(), NULL);
	{
		std::wstring dir = root + L"\\TEST-SYNTH";
		CreateDirectoryW(dir.c_str(), NULL);
		ScInputRecorder r; std::wstring err;
		if (!r.Start(dir, 512u << 20, &err)) { wprintf(L"ошибка: %s\n", err.c_str()); return 1; }
		const int B = 192, P = 546, PITCH = 1024;
		std::vector<BYTE> fr((size_t)B * PITCH);
		std::vector<ScRecEvent> ev;
		const wchar_t* steps[3] = { L"Держите неподвижно", L"Ведите медленно вправо", L"Стоп, держите" };
		long call = 1000; int lastStep = -1;
		for (int k = 0; k < 150; k++)
		{
			int st = k < 50 ? 0 : k < 100 ? 1 : 2;
			if (st != lastStep) { lastStep = st; ScRecEvent e; e.tSec = r.ElapsedUs() / 1e6; e.frame = k; e.step = st + 1; e.text = steps[st]; ev.push_back(e); }
			for (int b = 0; b < B; b++) for (int p = 0; p < PITCH; p++) fr[(size_t)b * PITCH + p] = (BYTE)((k + b + p) & 255);
			r.OnInputFrame(fr.data(), (int)fr.size(), B, P, PITCH, 8, call);
			call += (k == 59) ? 3 : 1;          // после кадра 59 — разрыв в 2 номера
			Sleep(16);
		}
		r.Stop();
		ScRecEvent e; e.tSec = r.ElapsedUs() / 1e6; e.frame = 150; e.step = 0; e.text = L"конец записи: сценарий выполнен"; ev.push_back(e);
		ScRecMeta m; m.label = L"synthetic"; m.started = L"2026-11-26T00:00:00"; m.probe = L"SYNTH"; m.densityName = L"Standard S"; m.densityValue = 22; m.depthMm = 20;
		m.pointTime = 50; m.usgfwVersion = L"test"; m.studioBuild = L"rectest"; m.stopReason = L"сценарий выполнен";
		m.script = { { steps[0], 0.8 }, { steps[1], 0.8 }, { steps[2], 0.8 } };
		r.WriteJson(m, ev, &err);
		auto s = r.GetStats();
		wprintf(L"TEST-SYNTH: кадров %lld, пропусков %lld, разрывов %lld, байт %lld, длительность %.3f с\n", s.frames, s.dropped, s.gaps, s.bytes, (s.tLastUs - s.tFirstUs) / 1e6);
	}
	{
		std::wstring dir = root + L"\\TEST-SPEED";
		CreateDirectoryW(dir.c_str(), NULL);
		ScInputRecorder r; std::wstring err;
		r.Start(dir, 512u << 20, &err);
		const int B = 384, P = 546, PITCH = 1024;
		std::vector<BYTE> fr((size_t)B * PITCH, 77);
		long long t0 = ScInputRecorder::NowUs();
		for (int k = 0; k < 900; k++) r.OnInputFrame(fr.data(), (int)fr.size(), B, P, PITCH, 8, 1 + k);
		long long t1 = ScInputRecorder::NowUs();
		r.Stop();
		long long t2 = ScInputRecorder::NowUs();
		auto s = r.GetStats();
		ScRecMeta m; m.label = L"speed"; m.stopReason = L"test";
		r.WriteJson(m, {}, &err);
		wprintf(L"TEST-SPEED: %lld кадров по %d байт = %.1f МБ; приём в очередь %.2f с (%.0f к/с), запись до конца %.2f с = %.1f МБ/с; пропусков %lld; очередь макс %.1f МБ\n",
			s.frames, B * PITCH, s.bytes / 1048576.0, (t1 - t0) / 1e6, 900 / ((t1 - t0) / 1e6), (t2 - t0) / 1e6, s.bytes / 1048576.0 / ((t2 - t0) / 1e6), s.dropped, s.queueBytesMax / 1048576.0);
	}
	return 0;
}