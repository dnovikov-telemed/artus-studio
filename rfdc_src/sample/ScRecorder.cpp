// ScRecorder.cpp — см. ScRecorder.h
#include "stdafx.h"
#include "ScRecorder.h"
#include "ScPlan.h"     // ScUtf8, ScJsonStr
#include <cstdio>

long long ScInputRecorder::NowUs()
{
	LARGE_INTEGER c, fq; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&fq);
	return (c.QuadPart / fq.QuadPart) * 1000000LL + (c.QuadPart % fq.QuadPart) * 1000000LL / fq.QuadPart;
}

bool ScInputRecorder::Start(const std::wstring& dir, size_t maxQueueBytes, std::wstring* err, bool withFa)
{
	Stop();
	m_dir = dir;
	std::wstring path = dir + L"\\input.bin";
	FILE* f = NULL;
	if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) { if (err) *err = L"не удалось создать " + path; return false; }
	setvbuf(f, NULL, _IOFBF, 4 << 20);
	m_file = f;
	if (withFa)
	{
		FILE* g = NULL;
		if (_wfopen_s(&g, (dir + L"\\fa.bin").c_str(), L"wb") == 0 && g) { setvbuf(g, NULL, _IOFBF, 4 << 20); m_faFile = g; }
	}
	{
		std::lock_guard<std::mutex> lk(m_lock);
		m_queue.clear(); m_queueBytes = 0; m_maxQueueBytes = maxQueueBytes;
		m_st = Stats();
		m_stopWriter = false;
		m_lastCall = -1; m_nextIndex = 0; m_nextFaIndex = 0;
		m_waitSkipped = 0;
		m_t0Us = NowUs();
	}
	m_startCall = -1;
	m_waitStart = (m_faFile != nullptr);     // с FA — ждём кадр, на котором вывод ScInterp сбросит FA
	m_writerDone = false;
	m_thread = std::thread([this]() { WriterProc(); m_writerDone = true; });
	m_accept = true;
	return true;
}

void ScInputRecorder::Stop()
{
	m_accept = false;
	m_waitStart = false;
	{
		std::lock_guard<std::mutex> g(m_lock);
		m_stopWriter = true;
	}
	m_cv.notify_all();
	if (m_thread.joinable())
	{
		// поток дописывает всю очередь и выходит; BUGS п.3: не ждать бесконечно — до 30 с (очередь до 512 МБ), иначе лог и отсоединить
		for (int i = 0; i < 3000 && !m_writerDone.load(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		if (m_writerDone.load()) m_thread.join();
		else
		{
			ScLog(L"Запись входа: поток записи не завершился за 30 с — отсоединён, файлы не закрываются (BUGS п.3)");
			m_thread.detach();
			m_file = nullptr; m_faFile = nullptr;   // остаются у отсоединённого потока
			return;
		}
	}
	if (m_file) { fclose(m_file); m_file = nullptr; }
	if (m_faFile) { fclose(m_faFile); m_faFile = nullptr; }
}

long long ScInputRecorder::ElapsedUs() const { return NowUs() - m_t0Us; }

ScInputRecorder::Stats ScInputRecorder::GetStats()
{
	std::lock_guard<std::mutex> g(m_lock);
	return m_st;
}

bool ScInputRecorder::PushLocked(Frame&& fr)
{
	const size_t n = fr.data.size();
	if (m_queueBytes + n > m_maxQueueBytes) { m_st.dropped++; return false; }   // очередь полна — пропуск
	m_queueBytes += n;
	if (m_queueBytes > m_st.queueBytesMax) m_st.queueBytesMax = m_queueBytes;
	m_queue.push_back(std::move(fr));
	m_cv.notify_one();
	return true;
}

void ScInputRecorder::OnInputFrame(const BYTE* in, int n, int beams, int points, int pitch, int bits, long callNo, long long tUs)
{
	if (!m_accept.load() || !in || n <= 0) return;
	if (m_waitStart.load())
	{
		if (callNo == m_startCall.load()) m_waitStart = false;      // FA сброшен на этом кадре — начинаем
		else
		{
			std::lock_guard<std::mutex> g(m_lock);
			if (++m_waitSkipped <= 120) return;                       // ~1–2 с ждём сброса FA
			m_waitStart = false; m_st.faSyncFailed = true;            // не дождались: пишем вход без fa.bin
		}
	}
	Frame fr;
	fr.data.assign(in, in + n);                       // копия в потоке SDK — без записи на диск
	std::lock_guard<std::mutex> g(m_lock);
	if (!m_accept.load()) return;
	if (m_lastCall >= 0 && callNo > m_lastCall + 1) m_st.gaps += callNo - m_lastCall - 1;
	m_lastCall = callNo;
	if (m_st.queued == 0) { m_st.beams = beams; m_st.points = points; m_st.pitch = pitch; m_st.bits = bits; }
	else if (beams != m_st.beams || points != m_st.points || pitch != m_st.pitch) m_st.formatChanges++;
	fr.h.magic = 0x314D5246; fr.h.index = m_nextIndex; fr.h.tUs = tUs - m_t0Us; fr.h.callNo = (UINT32)callNo;
	fr.h.beams = (UINT16)beams; fr.h.points = (UINT16)points; fr.h.pitch = (UINT16)pitch; fr.h.bits = (UINT16)bits;
	fr.h.nbytes = (UINT32)n;
	if (PushLocked(std::move(fr))) { m_nextIndex++; m_st.queued++; }
}

// выход FA для того же кадра (вызывается выводом ScInterp ДО OnInputFrame этого кадра)
void ScInputRecorder::OnFaFrame(const BYTE* out, int n, int beams, int points, int pitch, int bits, long callNo, long long tUs)
{
	if (!m_accept.load() || !m_faFile || !out || n <= 0) return;
	std::lock_guard<std::mutex> g(m_lock);
	if (m_st.faSyncFailed) return;
	if (m_waitStart.load() && callNo != m_startCall.load()) return;   // ещё не начали
	Frame fr;
	fr.fa = true;
	fr.data.assign(out, out + n);
	fr.h.magic = 0x314D5246; fr.h.index = m_nextFaIndex; fr.h.tUs = tUs - m_t0Us; fr.h.callNo = (UINT32)callNo;
	fr.h.beams = (UINT16)beams; fr.h.points = (UINT16)points; fr.h.pitch = (UINT16)pitch; fr.h.bits = (UINT16)bits;
	fr.h.nbytes = (UINT32)n;
	if (PushLocked(std::move(fr))) m_nextFaIndex++;
}

void ScInputRecorder::WriterProc()
{
	while (true)
	{
		Frame fr;
		{
			std::unique_lock<std::mutex> lk(m_lock);
			m_cv.wait(lk, [&] { return m_stopWriter || !m_queue.empty(); });
			if (m_queue.empty()) break;              // стоп и очередь пуста
			fr = std::move(m_queue.front());
			m_queue.pop_front();
			m_queueBytes -= fr.data.size();
		}
		FILE* f = fr.fa ? m_faFile : m_file;
		bool ok = f && fwrite(&fr.h, sizeof(fr.h), 1, f) == 1 && fwrite(fr.data.data(), 1, fr.data.size(), f) == fr.data.size();
		std::lock_guard<std::mutex> g(m_lock);
		if (!ok) { if (m_st.writeError.empty()) m_st.writeError = L"ошибка записи на диск (нет места?)"; continue; }
		if (fr.fa) { m_st.faFrames++; continue; }
		m_st.frames++;
		m_st.bytes += (long long)fr.data.size();
		if (m_st.tFirstUs < 0) m_st.tFirstUs = fr.h.tUs;
		m_st.tLastUs = fr.h.tUs;
	}
	if (m_file) fflush(m_file);
	if (m_faFile) fflush(m_faFile);
}

bool ScInputRecorder::WriteJson(const ScRecMeta& meta, const std::vector<ScRecEvent>& events, std::wstring* err)
{
	Stats s = GetStats();
	const double dur = (s.frames > 1 && s.tLastUs > s.tFirstUs) ? (s.tLastUs - s.tFirstUs) / 1e6 : 0;
	const double fps = dur > 0 ? (s.frames - 1) / dur : 0;
	char b[1024];
	std::string j = "{\n";
	j += "  \"format\": \"ArtUs Studio input recording v1\",\n";
	j += "  \"file\": \"input.bin\",\n";
	j += "  \"frame_layout\": \"per frame: 32-byte header (u32 magic 0x314D5246 'FRM1', u32 index, i64 t_us from start, u32 call_no InInterimBufferCB, u16 beams, u16 points, u16 pitch, u16 bits, u32 nbytes) + nbytes bytes (beams rows x pitch bytes, points 8-bit samples per row); little-endian\",\n";
	j += "  \"label\": " + ScJsonStr(meta.label) + ",\n";
	j += "  \"started\": " + ScJsonStr(meta.started) + ",\n";
	sprintf_s(b, "  \"beams\": %d,\n  \"points\": %d,\n  \"pitch\": %d,\n  \"bits\": %d,\n  \"point_time\": %lu,\n", s.beams, s.points, s.pitch, s.bits, meta.pointTime);
	j += b;
	j += "  \"density\": " + ScJsonStr(meta.densityName) + ",\n";
	sprintf_s(b, "  \"density_value\": %ld,\n  \"depth_mm\": %ld,\n", meta.densityValue, meta.depthMm);
	j += b;
	j += "  \"probe\": " + ScJsonStr(meta.probe) + ",\n";
	j += "  \"usgfw2_path\": " + ScJsonStr(meta.usgfwPath) + ",\n";
	j += "  \"usgfw2_version\": " + ScJsonStr(meta.usgfwVersion) + ",\n";
	j += "  \"studio_build\": " + ScJsonStr(meta.studioBuild) + ",\n";
	if (!meta.planId.empty()) { j += "  \"plan_id\": " + ScJsonStr(meta.planId) + ",\n"; sprintf_s(b, "  \"plan_step\": %d,\n", meta.planStep); j += b; }
	sprintf_s(b, "  \"frames\": %lld,\n  \"duration_s\": %.3f,\n  \"fps_avg\": %.2f,\n  \"dropped_queue_full\": %lld,\n  \"gaps_call_no\": %lld,\n"
		"  \"format_changes\": %lld,\n  \"bytes\": %lld,\n  \"queue_max_mb\": %.1f,\n",
		s.frames, dur, fps, s.dropped, s.gaps, s.formatChanges, s.bytes, s.queueBytesMax / 1048576.0);
	j += b;
	// ArtUs Studio шаг 2: FA — параметры на начало записи и геометрия (для fa_offline.exe)
	sprintf_s(b, "  \"beam_pitch_mm\": %.6f,\n  \"dz_mm\": %.6f,\n  \"fa_on\": %d,\n  \"fa_tau\": %.4f,\n  \"fa_thr\": %.4f,\n  \"fa_win\": %.4f,\n"
		"  \"fa_file\": %s,\n  \"fa_frames\": %lld,\n  \"fa_sync_failed\": %s,\n",
		meta.beamPitchMm, meta.dzMm, meta.faOn ? 1 : 0, meta.faTau, meta.faThr, meta.faWin,
		s.faFrames > 0 ? "\"fa.bin\"" : "null", s.faFrames, s.faSyncFailed ? "true" : "false");
	j += b;
	sprintf_s(b, "  \"fa_sigma_pct\": %d,\n", meta.faPct); j += b;
	sprintf_s(b, "  \"fa_mode\": \"%s\",\n  \"fa_thr_levels\": %.1f,\n", meta.faMode == 1 ? "sigma" : meta.faMode == 2 ? "zones" : "simple", meta.faThrLevels); j += b;
	if (!meta.aciJson.empty()) j += "  \"aci\": " + meta.aciJson + ",\n";
	if (!meta.lccJson.empty()) j += "  \"lcc\": " + meta.lccJson + ",\n";            // 15.12
	if (!meta.aciFaJson.empty()) j += "  \"aci_fa\": " + meta.aciFaJson + ",\n";   // 15.12b
	if (!meta.compoundJson.empty()) j += "  \"compound\": " + meta.compoundJson + ",\n";   // 18.12
	if (!meta.deviceJson.empty()) j += "  \"device\": " + meta.deviceJson + ",\n";   // ACI-цепочка (11.12)
	if (!meta.systemJson.empty()) j += "  \"system\": " + meta.systemJson + ",\n";   // 24.12c
	j += "  \"write_error\": " + ScJsonStr(s.writeError) + ",\n";
	j += "  \"stop_reason\": " + ScJsonStr(meta.stopReason) + ",\n";
	j += "  \"script\": [";
	for (size_t i = 0; i < meta.script.size(); i++)
	{
		sprintf_s(b, ", %.3g]", meta.script[i].second);
		j += (i ? ", [" : "[") + ScJsonStr(meta.script[i].first) + b;
	}
	j += "]\n}\n";
	FILE* f = NULL;
	if (_wfopen_s(&f, (m_dir + L"\\header.json").c_str(), L"wb") != 0 || !f) { if (err) *err = L"не удалось записать header.json"; return false; }
	fwrite(j.data(), 1, j.size(), f); fclose(f);

	std::string e = "{\n  \"events\": [";
	for (size_t i = 0; i < events.size(); i++)
	{
		sprintf_s(b, "{\"t_s\": %.3f, \"frame\": %lld, \"step\": %d, \"text\": ", events[i].tSec, events[i].frame, events[i].step);
		e += (i ? ",\n    " : "\n    ") + std::string(b) + ScJsonStr(events[i].text) + "}";
	}
	e += events.empty() ? "]\n}\n" : "\n  ]\n}\n";
	if (_wfopen_s(&f, (m_dir + L"\\events.json").c_str(), L"wb") != 0 || !f) { if (err) *err = L"не удалось записать events.json"; return false; }
	fwrite(e.data(), 1, e.size(), f); fclose(f);
	return true;
}

std::wstring ScInputRecorder::ProbeLocks()
{
	std::wstring s = L"  запись входа: m_lock ";
	if (!m_lock.try_lock()) s += L"ЗАНЯТ"; else { m_lock.unlock(); s += L"свободен"; }
	s += m_accept.load() ? L"; запись идёт" : L"; запись не идёт";
	s += m_writerDone.load() ? L"; поток записи не работает\r\n" : L"; поток записи работает\r\n";
	return s;
}