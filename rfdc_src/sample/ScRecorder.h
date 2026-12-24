// ScRecorder.h — длинная запись входа (кадры лучей) ArtUs Studio (C:\rx, TASK_artus_studio_step1_rename_recording.md, 25.11.2026).
// Колбэк SDK (InInterimBufferCB) -> OnInputFrame: копия кадра в очередь (без записи на диск).
// Поток записи берёт кадры из очереди и пишет подряд в input.bin. Очередь ограничена по байтам (по умолчанию 512 МБ);
// кадр, не поместившийся в очередь, не пишется и считается пропуском (dropped) — это видно в header.json и строке статуса.
//
// Формат input.bin: подряд записи «заголовок кадра 32 байта + данные», little-endian:
//   u32 magic = 0x314D5246 ("FRM1"), u32 index (0,1,2… в записи), i64 t_us (мкс от начала записи, QueryPerformanceCounter),
//   u32 call_no (номер вызова InInterimBufferCB), u16 beams, u16 points, u16 pitch, u16 bits, u32 nbytes; затем nbytes байт
//   (как dump_*_input.bin: beams строк по pitch байт, в строке points точек по 8 бит).
#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include "ScInterp.h"

#pragma pack(push, 1)
struct ScRecFrameHeader
{
	UINT32 magic;       // 0x314D5246
	UINT32 index;
	INT64  tUs;
	UINT32 callNo;
	UINT16 beams, points, pitch, bits;
	UINT32 nbytes;
};
#pragma pack(pop)
static_assert(sizeof(ScRecFrameHeader) == 32, "frame header must be 32 bytes");   // заголовок кадра — 32 байта

struct ScRecEvent { double tSec = 0; long long frame = 0; int step = 0; std::wstring text; };

struct ScRecMeta                      // описание записи для header.json (заполняет главное окно)
{
	std::wstring label, probe, densityName, usgfwPath, usgfwVersion, studioBuild, started, planId, stopReason;
	long densityValue = 0, depthMm = 0;
	unsigned long pointTime = 0;
	int planStep = 0;
	std::vector<std::pair<std::wstring, double>> script;
	// ArtUs Studio шаг 2: FA (для fa_offline.exe)
	bool faOn = false; double faTau = 0, faThr = 0, faWin = 0, beamPitchMm = 0, dzMm = 0; int faPct = 20; int faMode = 0; double faThrLevels = 10;
	std::string lccJson, deviceJson;    // 15.12: blocks lcc and device (UTF-8 JSON objects); empty - not written
	std::string aciFaJson;             // 15.12b: block aci_fa (frame averaging of the ACI chain + view)
	std::string compoundJson;          // 18.12: block compound (TASK_artus_studio_compound.md)
	std::string systemJson;            // 24.12c: block system - CPU, cores, SIMD path, GPU, driver, output (TASK_artus_studio_fa_single.md)
	std::string aciJson;               // ACI-цепочка (11.12): объект {enabled, gain, dr, tgc[8], tgc_mode, reference_raster, calib_file, target_file} (UTF-8); пусто — не писать
};

class ScInputRecorder : public ScFrameSink
{
public:
	struct Stats
	{
		long long frames = 0;           // записано в файл
		long long queued = 0;           // принято в очередь
		long long dropped = 0;          // не поместилось в очередь (пропуск)
		long long gaps = 0;             // пропущенных номеров вызова InInterimBufferCB между соседними кадрами
		long long formatChanges = 0;    // кадров с другим beams/points/pitch, чем первый
		long long bytes = 0;            // байт данных кадров записано
		long long tFirstUs = -1, tLastUs = -1;
		size_t queueBytesMax = 0;       // максимум заполнения очереди
		int beams = 0, points = 0, pitch = 0, bits = 0;   // первого кадра
		std::wstring writeError;
		long long faFrames = 0;         // кадров в fa.bin
		bool faSyncFailed = false;      // не дождались сброса FA на первом кадре — fa.bin не пишется
	};
	ScInputRecorder() {}
	~ScInputRecorder() { Stop(); }
	// withFa: писать также fa.bin (выход FA). Запись начинается с кадра, на котором FA сброшен (SetStartCall) — для побитной сверки офлайн.
	bool Start(const std::wstring& dir, size_t maxQueueBytes, std::wstring* err, bool withFa = false);
	bool WantsFaSync() const { return m_accept.load() && m_waitStart.load(); }   // вывод ScInterp: сбросить FA на этом кадре и сообщить SetStartCall
	void SetStartCall(long callNo) { m_startCall = callNo; }
	void OnFaFrame(const BYTE* out, int n, int beams, int points, int pitch, int bits, long callNo, long long tUs);   // выход FA (поток SDK)
	void Stop();                                   // перестать принимать, дописать очередь, закрыть файл
	bool Active() const { return m_accept.load(); }
	Stats GetStats();
	long long ElapsedUs() const;                   // от начала записи
	const std::wstring& Dir() const { return m_dir; }
	// header.json и events.json в папке записи
	bool WriteJson(const ScRecMeta& meta, const std::vector<ScRecEvent>& events, std::wstring* err);

	// --- ScFrameSink (поток SDK) ---
	void OnInputFrame(const BYTE* in, int n, int beams, int points, int pitch, int bits, long callNo, long long tUs) override;
	bool SinkActive() const override { return false; }   // запись не отключает замер Render в колбэке

	static long long NowUs();
	std::wstring ProbeLocks();   // сторож (BUGS п.3): занят ли замок записи сейчас

private:
	struct Frame { ScRecFrameHeader h; std::vector<BYTE> data; bool fa = false; };
	FILE* m_faFile = nullptr;
	std::atomic<bool> m_waitStart{ false };
	std::atomic<long> m_startCall{ -1 };
	int m_waitSkipped = 0;
	UINT32 m_nextFaIndex = 0;
	bool PushLocked(Frame&& fr);
	void WriterProc();
	std::wstring m_dir;
	FILE* m_file = nullptr;
	std::thread m_thread;
	std::atomic<bool> m_writerDone{ true };    // BUGS п.3: поток записи завершился (ожидание с тайм-аутом)
	std::atomic<bool> m_accept{ false };
	bool m_stopWriter = false;
	std::mutex m_lock;                 // m_queue, m_queueBytes, m_st, m_stopWriter
	std::condition_variable m_cv;
	std::deque<Frame> m_queue;
	size_t m_queueBytes = 0, m_maxQueueBytes = 0;
	Stats m_st;
	long long m_t0Us = 0;
	long m_lastCall = -1;
	UINT32 m_nextIndex = 0;
};
