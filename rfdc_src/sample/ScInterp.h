// ScInterp.h — замена интерполяции скан-конвертера B-режима ArtUs (этап 1, Telemed LT, S10, 21.11.2026).
//
// Идея. Usgfw2 SDK (Programmer's Guide 6.6.0, разд. 4.10.2) отдаёт через IUsgfwScanConverterPlugin4 +
// IUsgfwScanConverterPluginCB2 «input» (8-битные строки после усреднения кадров и PureView) и «interim»
// (8-битное 2D-изображение после скан-конверсии, до улучшайзеров и палитры). В CB2 interim можно изменить,
// и изменение пройдёт дальше по тракту (улучшение, палитра, экран).
// Мы берём input, строим interim сами (своя билинейная — для сверки с родной, Ланцош-3 поперёк строк)
// и записываем поверх родного interim.
//
// Режимы (клавиши в окне программы):
//   F5 — родной скан-конвертер (ничего не трогаем)
//   F6 — билинейная ScInterp (должна совпасть с родной до ±1 уровня — это проверка геометрии)
//   F7 — Ланцош-3 поперёк строк, линейная вдоль строки
//   F8 — сохранить следующий кадр (input, родной interim, interim ScInterp, геометрию) в папку дампов
//
// Ограничения первой версии: только линейный датчик без наклона лучей (номер строки зависит только от x
// пикселя, глубина — только от y). Геометрия строится в UI-потоке через IUsgImageProperties::PixelsToUnits,
// IUsgScanLineProperties2::GetCoordinates4 и GetPointDepth; из колбэков SDK вызывать нельзя (Guide, с. 139).
// Шаг по глубине входных точек берётся из ini (по умолчанию из PointTime и c = 1540 м/с) и при необходимости
// уточняется по дампу скриптом sc_dump_analyze.py.
//
// НЕ СОБИРАЛОСЬ: написано без компилятора и без прибора. Ожидаются мелкие правки при первой сборке.

#pragma once

#include <windows.h>
#include <dshow.h>
#include <vector>
#include <memory>
#include <mutex>
#include <atomic>
#include <string>
#include "usgfw.h"     // SDK >= 4.4.1: IUsgfwScanConverterPlugin4, IUsgfwScanConverterPluginCB2, USPC2_*
#include "usgdata.h"   // BULTRASOUND_INFOHEADER
#include "Usgfw2_h.h"  // C:\rx: IUsgImageProperties, IUsgScanLineProperties2 (объявлены в MIDL-заголовке, не в usgfw.h)

#define WM_MESSAGE_SC_REBUILD (WM_APP + 20)
#define WM_MESSAGE_SC_KEY     (WM_APP + 21)   // C:\rx: клавиша F5–F9/F11 из окна «Сравнение» -> главное окно
#define WM_MESSAGE_SC_SERIES  (WM_APP + 22)   // C:\rx: серия F8: wParam 0 — начата, 1 — записана; lParam = MAKELPARAM(номер, кадров)
#define WM_MESSAGE_SC_PLAN    (WM_APP + 23)   // C:\rx 25.11: режим плана: wParam 1 — «Выполнить план» (выбор файла), 2 — «Продолжить», 3 — «Остановить план», 4 — сообщение закрыто (OK)

// SC_LANCZOS3 = режим F7 «своё ядро» (ядро F7); какое именно ядро — ScKernel (m_kernel), F7 переключает по кругу (25.11.2026)
enum ScMode { SC_NATIVE = 0, SC_OWN_BILINEAR = 1, SC_LANCZOS3 = 2 };

// C:\rx: ядро интерполяции поперёк лучей (TASK_scinterp_layout_kernels.md, п.1)
enum ScKernel { SC_K_BILINEAR = 0, SC_K_CATROM = 1, SC_K_LANCZOS2 = 2, SC_K_LANCZOS3 = 3, SC_K_COUNT = 4 };
const wchar_t* ScKernelName(ScKernel k);          // «билинейное», «Кэтмулл-Ром», «Ланцош 2», «Ланцош 3»
const wchar_t* ScKernelShort(ScKernel k);         // C:\rx 25.11: ScInterp-BL | ScInterp-CR | ScInterp-L2 | ScInterp-L3 (ArtUs Studio)
const char*    ScKernelId(ScKernel k);            // bilinear | catrom | lanczos2 | lanczos3 (имена файлов и ini)
ScKernel       ScKernelFromId(const wchar_t* s, ScKernel def);

// C:\rx: снимок одного кадра для окна «Сравнение» (штатный interim и interim ScInterp из ОДНОГО и того же кадра)
struct ScCompareFrame
{
	int w = 0, h = 0, stride = 0;   // stride = размер буфера interim / h
	std::vector<BYTE> native;       // штатный interim, скопирован в InterimBufferCB ДО перезаписи
	std::vector<BYTE> ours;         // interim ScInterp (тот же кадр); пуст, если не построен
	ScMode oursMode = SC_OWN_BILINEAR;  // каким интерполятором построен ours
	ScKernel oursKernel = SC_K_BILINEAR;  // C:\rx: каким ядром
	ScMode liveMode = SC_NATIVE;        // режим, который в этот момент шёл на экран
	long seq = 0;                       // номер снимка
	long frameNo = 0;                   // номер кадра input (m_framesIn)
	int source = 0;                     // откуда штатный кадр: ScCmpSource
};

// C:\rx: откуда взят штатный кадр для «Сравнения» (меньше — лучше; берётся лучший из реально приходящих)
enum ScCmpSource { SC_SRC_INTERIM = 1, SC_SRC_IN_INTERIM = 2, SC_SRC_INTERIM_OUT = 3, SC_SRC_OUTPUT8 = 4, SC_SRC_NONE = 99 };

struct ScFormat                     // форматы, пойманные в MediaTypeCB
{
	int beams = 0, points = 0, pitch = 0, bits = 0;   // input: BeamsPerFrame, PointsPerBeam, Pitch, BitCount
	ULONG pointTime = 0;                               // BULTRASOUND_INFOHEADER::PointTime (единицы не документированы)
	RECT rcSource{}, rcTarget{};
	int outW = 0, outH = 0;                            // VIDEOINFOHEADER output (interim того же размера)
	int outBits = 0;                                   // C:\rx: биты на пиксель выхода (0 — неизвестно)
	int outSrc = 0;                                    // C:\rx: откуда outW/outH: 0 нет, 1 MediaTypeCB, 2 GetCurrentMediaType, 3 SetOutputRect
	// 21.12 (TASK_artus_studio_compound_live_fix.md): B Compound / Steering / Virtual Convex come as FORMAT_UltrasoundInfo2D
	// (ULTRASOUND2D_INFO: + ViewAngle, ScanningFlags, the header 8 bytes further) - before 21.12 it was read as BULTRASOUND_INFOHEADER
	// (beams=32 points=0 bits=897) and no output map was built. One input frame = one subframe; its index - sample flags bits 7:4.
	bool scan2D = false;                               // FORMAT_UltrasoundInfo2D
	bool compound = false;                             // subtype MEDIASUBTYPE_Compound2D
	ULONG scanningFlags = 0;                           // ULTRASOUND2D_INFO::ScanningFlags (COMPOUND_SLOPLEFT 1 / SLOPRIGHT 2 / SLOPNONE 4)
	int subFrames = 1;                                 // beam vectors in the format / BeamsPerFrame
	std::vector<double> subAngleRad;                   // angle of each subframe (Direction of its first beam vector, value * Num / Den)
};

struct ScMap                        // соответствие пиксель interim -> данные input; строится в UI-потоке
{
	int width = 0, height = 0;      // interim
	int beams = 0, points = 0, pitch = 0;
	bool flipY = false;             // если interim хранится снизу вверх (DIB) — выясняется по дампу
	std::vector<float> u;           // width: дробный номер строки (луча) для столбца x; <0 — вне изображения
	std::vector<float> v;           // height: дробный номер точки вдоль строки для ряда y; <0 — вне
	// ядра поперёк строк, предвычисленные по u: для ядра k — KN[k] соседних лучей на столбец
	static const int KN[SC_K_COUNT];        // 2 (билинейное), 4 (Кэтмулл-Ром), 4 (Ланцош 2), 6 (Ланцош 3)
	std::vector<int>   kidx[SC_K_COUNT];    // width*KN[k]
	std::vector<float> kw[SC_K_COUNT];      // width*KN[k], нормированы на сумму
	double maxWeightSumErr = 0;             // max |сумма весов − 1| по всем таблицам (проверка)
	// C:\rx: вдоль луча (п.1.4). Если в ряду y точек на строку > 1 (сжатие) и axialAA — треугольное усреднение,
	// иначе линейно, как раньше. aCnt[y]=0 — линейно; иначе веса aIdx/aW[aOff[y] .. aOff[y]+aCnt[y]).
	bool axialAA = false;
	std::vector<int> aOff, aCnt, aIdx;
	std::vector<float> aW;
	int axialAArows = 0;                    // сколько рядов считаются усреднением
	// C:\rx: раскладка (п.2): 0 — SDK, 1 — по габариту, 2 — аффинная из ini
	int layoutMode = 0;
	double scalePxPerMm = 0;                // пикселей на мм (для SDK — по центру кадра)
	double beamPitchMm = 0, dzMm = 0;       // ArtUs Studio шаг 2: шаг лучей и шаг точек по глубине, мм (для окна FA); 0 — неизвестно
	std::vector<float> lineXmm;             // ACI-цепочка (11.12): x начала каждой строки input, мм (геометрия SDK); пусто — неизвестно
	double d0Mm = 0;                        // ACI-цепочка: глубина точки 0, мм ([map] d0_m)
	bool fillOutside = false;               // fit=1: пиксели вне изображения заливать 0
	std::wstring layoutNote;                // для строки статуса
	void BuildKernels();
	bool Valid() const { return width > 0 && height > 0 && beams > 1 && points > 1; }
};

// C:\rx: один кадр серии F8 (копии, снятые в InInterimBufferCB)
struct ScDumpFrame
{
	std::vector<BYTE> in, native;       // input и штатный interim одного вызова = одного кадра
	std::shared_ptr<ScMap> map;
	ScFormat f;
	ScMode live = SC_NATIVE;
	ScKernel kernel = SC_K_LANCZOS3;    // C:\rx: ядро F7 на момент кадра
	long inputNo = 0;                 // номер кадра input (счётчик InputBufferCB)
	long interimNo = 0;                 // номер вызова InInterimBufferCB
	long long tUs = 0;                  // время, мкс (QueryPerformanceCounter)
	SYSTEMTIME st{};                    // местное время
	std::vector<BYTE> fa;               // ArtUs Studio шаг 2: выход FA этого кадра (пусто — FA выключен)
	std::string faMeta;                 // параметры FA (key=value\n)
};

static const int SC_SERIES_LEN = 20;    // кадров в серии F8 (план может задать другое число: RequestSeries)

// C:\rx 25.11 (TASK_rfdc_own_display.md п.1.3): получатель кадров input для вывода ScInterp в главном окне.
// Вызывается из InInterimBufferCB (поток SDK): только копия под блокировкой, без расчёта.
struct ScFrameSink
{
	// callNo — номер вызова InInterimBufferCB; tUs — метка времени кадра (QPC, мкс), одна на все получатели (шаг 2: FA и запись согласованы)
	virtual void OnInputFrame(const BYTE* in, int n, int beams, int points, int pitch, int bits, long callNo, long long tUs) = 0;
	// ArtUs Studio шаг 2: выход FA для кадра callNo (для серии F8: _fa.bin) и параметры FA строками key=value; false — нет
	virtual bool GetFaFrame(long callNo, std::vector<BYTE>& out, std::string& meta) { (void)callNo; (void)out; (void)meta; return false; }
	virtual bool SinkActive() const = 0;    // true — вывод ScInterp включён (тогда замер Render в колбэке не нужен)
};

// C:\rx 25.11: итог последней записанной серии (для режима плана, TASK_rfdc_plan_mode.md п.4, 6)
struct ScSeriesInfo
{
	int idx = -1;                       // номер series_NNN; -1 — ещё не было
	int frames = 0, withOurs = 0, gaps = 0;
	double fps = 0;
	std::wstring dir;
};

class ScInterpCallback : public IUsgfwScanConverterPluginCB2
{
public:
	explicit ScInterpCallback(HWND notifyWnd);
	virtual ~ScInterpCallback();

	// --- управление из UI-потока ---
	void SetMode(ScMode m) { m_mode = m; if (m != SC_NATIVE) m_cmpOwnMode = m; }
	ScMode GetMode() const { return m_mode; }
	void SetKernel(ScKernel k) { m_kernel = k; }    // ядро режима F7
	ScKernel GetKernel() const { return m_kernel; }
	ScKernel ModeKernel(ScMode m) const { return m == SC_OWN_BILINEAR ? SC_K_BILINEAR : m_kernel.load(); }
	double LastRenderMs() const { return m_lastAvgUs.load() / 1000.0; }   // среднее за последние 100 кадров, мс (0 — нет)
	std::wstring LayoutText();                    // «Раскладка: по габариту, s = NN.N пикс/мм» / «Раскладка: SDK»
	void RequestDump() { RequestSeries(SC_SERIES_LEN, std::string()); }
	// C:\rx 25.11 (режим плана): серия из frames кадров; extraMeta ("key=value\n", UTF-8) — в meta каждого кадра
	void RequestSeries(int frames, const std::string& extraMeta)
		{ { std::lock_guard<std::mutex> g(m_lock); m_reqMeta = extraMeta; } m_reqFrames = frames; m_dumpRequested = true; }
	bool SeriesBusy() const { return m_dumpRequested.load() || m_seriesBusy.load() || m_seriesWriting.load(); }
	long FramesIn() const { return m_framesIn.load(); }
	long Frames2D() const { return m_n2D.load(); }          // 21.12: compound subframes not given to the own output
	std::wstring DumpDir() const { return m_dumpDir; }
	ScSeriesInfo LastSeries() { std::lock_guard<std::mutex> g(m_lock); return m_lastSeries; }
	void SetFrameSink(ScFrameSink* s) { m_sink = s; }   // C:\rx 25.11: вывод ScInterp в главном окне (NULL — нет)
	void SetRecordSink(ScFrameSink* s) { m_recSink = s; }   // C:\rx 25.11: длинная запись входа ArtUs Studio (NULL — нет)
	// C:\rx: метки из UI (плотность линий, глубина) — строки "key=value\n" в UTF-8; копируются в начале серии
	void SetSeriesMeta(const std::string& lines) { std::lock_guard<std::mutex> g(m_lock); m_uiMeta = lines; }
	void SetDumpDir(const std::wstring& d) { m_dumpDir = d; }
	ScFormat GetFormat();                         // последний пойманный формат
	void SetMap(std::shared_ptr<ScMap> map);      // атомарная подмена карты
	std::wstring StatusText();                    // для заголовка окна
	long SizeMismatch() const { return m_sizeMismatch.load(); }   // C:\rx: счётчик «несовпадений размера»

	// C:\rx: окно «Сравнение». Колбэк копирует кадр не чаще 1 раза в 33 мс и только когда сравнение включено.
	// В режиме F5 правая панель строится интерполятором ScInterp (последний выбранный F6/F7) во временный буфер,
	// на экран прибора это не идёт.
	void EnableCompare(bool on) { m_cmpOn = on; }
	bool GetCompareFrame(ScCompareFrame& out, long lastSeq);   // копия под мьютексом; false — нового снимка нет

	// C:\rx: размер выхода, найденный в UI-потоке (GetCurrentMediaType или SetOutputRect), если MediaTypeCB
	// для выхода не пришёл. src: 2 — GetCurrentMediaType, 3 — SetOutputRect. MediaTypeCB(output) имеет приоритет.
	void SetOutputHint(int w, int h, int bits, int src);
	std::wstring CallbackStats();                 // сколько раз пришёл каждый колбэк (для лога)

	// --- IUnknown ---
	STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
	STDMETHODIMP_(ULONG) AddRef() override;
	STDMETHODIMP_(ULONG) Release() override;

	// --- IUsgfwScanConverterPluginCB2 ---
	STDMETHODIMP InputSampleCB(IMediaSample*, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override { return S_OK; }
	STDMETHODIMP InputBufferCB(PBYTE pBuffer, LONG nBufferSize, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override;
	STDMETHODIMP InterimBufferCB(PBYTE pBuffer, LONG nBufferSize, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override;
	STDMETHODIMP OutputSampleCB(IMediaSample*, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override { return S_OK; }
	// C:\rx: следующие три — только наблюдение (лог первого вызова) и снимок штатного кадра для «Сравнения»;
	// кадр в них НЕ меняется. Замена кадра (F6/F7) — только в InterimBufferCB.
	STDMETHODIMP OutputBufferCB(PBYTE pBuffer, LONG nBufferSize, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override;
	STDMETHODIMP SampleCB(IMediaSample*, IMediaSample*, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override { return S_OK; }
	STDMETHODIMP BufferCB(PBYTE, int, PBYTE, int, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override { return S_OK; }
	STDMETHODIMP InInterimBufferCB(PBYTE pIn, int nIn, PBYTE pInterim, int nInterim, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override;
	STDMETHODIMP InInterimSampleCB(IMediaSample*, PBYTE, int, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override { return S_OK; }
	STDMETHODIMP InterimOutBufferCB(PBYTE pInterim, int nInterim, PBYTE pOut, int nOut, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override;
	STDMETHODIMP InterimOutSampleCB(PBYTE, int, IMediaSample*, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR) override { return S_OK; }
	STDMETHODIMP MediaTypeCB(AM_MEDIA_TYPE* pMediaType, BOOL bOutputPin) override;
	STDMETHODIMP ParameterCB(void) override;

	// C:\rx: расчёт кадра ядром k (public — для офлайн-проверки); Render(mode) — то же по режиму F6/F7
	static void RenderK(const std::vector<BYTE>& in, const ScMap& m, PBYTE interim, LONG size, ScKernel k);
private:
	void Render(const std::vector<BYTE>& in, const ScMap& m, PBYTE interim, LONG size, ScMode mode)
		{ RenderK(in, m, interim, size, ModeKernel(mode)); }
	std::atomic<ScKernel> m_kernel{ SC_K_LANCZOS3 };
	// C:\rx: время Render на кадр (п.4): поток колбэка; среднее последних 100 — в m_lastAvgUs
	std::vector<BYTE> m_timingBuf, m_timingIn;    // InInterimBufferCB: расчёт в свой буфер только ради замера
	long long m_tSumUs = 0, m_tMaxUs = 0; int m_tCount = 0;
	std::atomic<long> m_lastAvgUs{ 0 };
	void NoteRenderTime(long long us, const ScMap& m, ScMode mode);   // накопить; раз в 100 кадров — в лог
	// C:\rx: F8 — серия из SC_SERIES_LEN подряд идущих кадров; запись в отдельном потоке
	void WriteSeries(int seriesIdx, std::vector<ScDumpFrame> frames, std::string uiMeta, ScSeriesInfo* info);
	std::atomic<int> m_reqFrames{ SC_SERIES_LEN };  // кадров в запрошенной серии
	std::atomic<bool> m_seriesBusy{ false };        // серия снимается (m_seriesLeft > 0) — для UI-потока
	std::string m_reqMeta;              // под m_lock: метки плана для запрошенной серии
	ScSeriesInfo m_lastSeries;          // под m_lock
	std::atomic<ScFrameSink*> m_sink{ nullptr };
	std::atomic<ScFrameSink*> m_recSink{ nullptr };
	bool WriteDumpFrame(const std::wstring& base, const ScDumpFrame& fr, int k, long long t0, std::wstring* note,
		const std::string& uiMeta, double fps);
	std::string m_uiMeta;               // под m_lock: метки UI для следующей серии
	std::string m_seriesMeta;           // поток колбэка: метки, взятые в начале текущей серии

	std::atomic<long> m_ref{ 1 };
	HWND m_notifyWnd;
	std::atomic<ScMode> m_mode{ SC_NATIVE };
	std::atomic<bool> m_dumpRequested{ false };
	std::wstring m_dumpDir;
	std::atomic<int> m_seriesCounter{ 0 };      // следующий номер series_NNN
	int m_seriesIdx = 0;                        // номер текущей серии (поток колбэка)
	int m_seriesLeft = 0;                       // сколько кадров ещё снять (поток колбэка)
	std::vector<ScDumpFrame> m_series;          // снятые кадры (поток колбэка)
	std::atomic<bool> m_seriesWriting{ false }; // идёт запись предыдущей серии

	std::mutex m_lock;                  // защищает m_fmt, m_map, m_input
	ScFormat m_fmt;
	std::shared_ptr<ScMap> m_map;
	std::vector<BYTE> m_input;          // копия последнего input
	LONG m_lastInterimSize = 0;
	std::atomic<long> m_framesIn{ 0 }, m_framesRendered{ 0 }, m_sizeMismatch{ 0 };
	std::atomic<bool> m_loggedInput{ false }, m_loggedInterim{ false };   // C:\rx: первое событие — в sc_interp.log

	// C:\rx: окно «Сравнение»
	bool CompareDue();                              // прошло ли >= 33 мс с прошлого снимка (поток колбэка)
	bool CompareSourceOk(int src);                  // src — лучший из приходящих источников?
	void CompareCapture(PBYTE buf, LONG n, int src, ScMode liveMode, const BYTE* oursRendered);
	void CheckInterimSize(const wchar_t* who, LONG n);   // сверка размера буфера с outW x outH (лог один раз)
	std::atomic<int> m_bestSrc{ SC_SRC_NONE };
	std::atomic<long> m_nInterim{ 0 }, m_nInInterim{ 0 }, m_nInterimOut{ 0 }, m_nOutput{ 0 };
	std::atomic<long> m_n2D{ 0 };            // 21.12: input frames of the 2D format (compound) not given to the own output
	std::atomic<bool> m_loggedOutput{ false }, m_loggedInInterim{ false }, m_loggedInterimOut{ false };
	std::atomic<bool> m_cmpOn{ false };
	std::atomic<ScMode> m_cmpOwnMode{ SC_OWN_BILINEAR };
	long long m_cmpLastUs = 0;
	std::mutex m_cmpLock;                           // защищает m_cmp
	ScCompareFrame m_cmp;
};

// C:\rx: DPI-функции Windows 10 через GetProcAddress (проект собирается со старым _WIN32_WINNT)
HRESULT ScSetProcessSystemDpiAware();   // shcore!SetProcessDpiAwareness(PROCESS_SYSTEM_DPI_AWARE)
int  ScDpiAwareness();                  // текущего потока: 0 unaware, 1 system, 2 per-monitor, -1 неизвестно
UINT ScDpiForWindow(HWND h);            // 0 — неизвестно
UINT ScDpiForSystem();                  // как видит текущий процесс
UINT ScRealSystemDpi();                 // настоящий системный DPI даже в не DPI-aware процессе

// C:\rx: файл-лог sc_interp.log рядом с sc_interp.ini (потокобезопасный, строка с временем; файл обнуляется при старте)
void ScLogInit(const std::wstring& path);
std::wstring ScLogRotateNote();     // 16.12: where the previous log went (logs\<name>_<YYYYMMDD_HHMMSS>.log)
void ScLog(const wchar_t* fmt, ...);
std::wstring ScLogPath();
bool ScLogLockBusy();          // сторож (BUGS п.3): занят ли замок лога сейчас

// Построение карты в UI-потоке (вызывать по WM_MESSAGE_SC_REBUILD и после смены глубины/датчика).
// ini: путь к sc_interp.ini (секция [map]: flip_y, dz_points_per_m, d0_m, override_affine, ux_a, ux_b, vy_a, vy_b).
std::shared_ptr<ScMap> BuildScMap(IUsgImageProperties* ip, IUsgScanLineProperties2* slp,
                                  const ScFormat& fmt, const std::wstring& iniPath, std::wstring* log, int forceFit = -1);
// forceFit: -1 — [map] fit из ini; 1 — всегда «по габариту» (вывод ScInterp в главном окне, TASK_rfdc_own_display.md п.1.2)
// 21.12: input format of the scan converter from a media type: FORMAT_BUltrasoundInfo or FORMAT_UltrasoundInfo2D (compound); false - too short
bool ScParseInputFormat(const AM_MEDIA_TYPE* pmt, ScFormat& f);
