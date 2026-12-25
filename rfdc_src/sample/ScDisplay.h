// ScDisplay.h — вывод ScInterp B-изображения в главном окне RFDC-mod (C:\rx, TASK_rfdc_own_display.md, 25.11.2026).
// InterimBufferCB на этом приборе не вызывается, поэтому картинку Usgfw2 подменить нельзя — рисуем сами.
// Устройство:
//   - дочернее окно на месте картинки Usgfw2 (img_x, img_y, img_w x img_h), прозрачное для мыши (HTTRANSPARENT);
//   - InInterimBufferCB (поток SDK) -> OnInputFrame: только копия последнего input под мьютексом + сигнал;
//   - свой поток вывода: ждёт новый кадр, не чаще max_fps, RenderK(своя карта img_w x img_h, текущее ядро),
//     SetDIBitsToDevice 1:1 (8 бит, линейная серая палитра 0..255 — как в окне «Сравнение»);
//   - счётчики для замера: кадров нарисовано, время Render и вывода (сумма, число, максимум).
#pragma once

#include "stdafx.h"
#include <thread>
#include <condition_variable>
#include <deque>
#include <functional>
#include "ScInterp.h"
#include "FrameAvg.h"   // ArtUs Studio шаг 2: адаптивное усреднение кадров
#include "AciChain.h"  // ACI-цепочка (11.12): тракт «как reference» поверх Hilbert I+Q
#include "AciCompound.h"  // 18.12 (TASK_artus_studio_compound.md): rolling spatial compound before L
#include "usgdatarf.h"    // 21.12: ULTRASOUNDRF_INFO (AciIqGeomFromRf)
#include <memory>
class ScInputRecorder;

// ACI-цепочка: геометрия кадра Hilbert I+Q из буфера RF (луч j — по смещению pitchBytes·j; I — int16[2+2i], Q — int16[3+2i])
struct AciIqGeom
{
	int beams = 0, samples = 0, pitchBytes = 0;
	double dzMm = 0, dxMm = 0;          // шаг по глубине (c·Ts/2) и по лучам (|x_last − x_first|/(beams−1))
	double x0Mm = 0, xStepMm = 0;       // x первого луча и шаг со знаком (по UsgBeamVector)
	double z0Mm = 0;                    // глубина первой точки
	// 18.12 compound: steering angle of the frame (UsgBeamVector[k].rpVector.Direction, rad) - not part of ==, so FA, capture
	// and the raster map do not see a new geometry on every subframe; angleOk false: beams of different angles (WideView) -> as 0 deg
	double angleRad = 0; bool angleOk = true;
	std::shared_ptr<const std::vector<double>> beamX;   // x of every beam, mm (UsgBeamVector StartPoint.x)
	int subIndex = 0, subFrames = 1;    // 21.12: nSubFrameIndex of the sample and SubFramesNumber of the format (log only, not part of ==)
	// 22.12e (TASK_artus_studio_pc_hilbert.md): RF point of the I+Q (4 - device Hilbert; 3 - Hilbert on the PC, buffer already in the
	// point 4 layout) and its depth shift, samples (part of ==: a source change = new geometry for FA, calibration, capture)
	int iqSrc = 4, shift = 0;
	// 24.12 (TASK_artus_studio_tracking_latency.md, 3.1): arrival time of the sample in SampleCB (ScOwnDisplay::NowUs, us; 0 - unknown),
	// not part of ==
	long long tCbUs = 0;
	bool operator==(const AciIqGeom& o) const { return beams == o.beams && samples == o.samples && pitchBytes == o.pitchBytes && dzMm == o.dzMm && dxMm == o.dxMm && x0Mm == o.x0Mm && xStepMm == o.xStepMm && z0Mm == o.z0Mm && iqSrc == o.iqSrc && shift == o.shift; }
	bool operator!=(const AciIqGeom& o) const { return !(*this == o); }
};
// 21.12 (TASK_artus_studio_compound_live_fix.md): geometry of one Hilbert I+Q sample from the RF format (ProcessSample and tools\compound_live):
// sub = nSubFrameIndex of the sample (dwTypeSpecificFlags bits 7:4); beam vectors of subframe sub = UsgBeamVector[sub * BeamsPerFrame + k].
// false: sub outside 0..SubFramesNumber-1 (frame not for the ACI chain)
bool AciIqGeomFromRf(const ULTRASOUNDRF_INFO* fi, int sub, AciIqGeom& g);
// 18.12: compound state for the status line, header.json and the log
struct AciCompStatus
{
	bool enabled = false;               // ini [compound] enabled
	bool active = false;                // steered subframes arrive (last within 1.5 s) and compound is on: frames go through the compound
	int geom = ACI_COMP_CORRECTED;
	std::vector<double> angles;         // learned set of angles, deg
	bool levelOn = false, offsetsOn = false;   // applied in the last output
	std::wstring note;                  // "not calibrated for ... MHz / ... deg"
	std::wstring lastReset;
	double freqHz = 0;
	long long outputs = 0, waiting = 0, noZero = 0, resets = 0;   // FA thread: outputs, subframes before the set was full, set without 0 deg
	long long steeredIn = 0, ignored = 0;   // steered subframes received; thrown away because compound is off
	double msAvg = 0, msMax = 0, pMsAvg = 0;   // compound time per output (slot), P part
	long long msN = 0;
	std::wstring problem;               // last error of the compound
	double steerAgoS = -1;              // time since the last steered subframe, s (-1: none yet)
	// 21.12 motion gate (TASK_artus_studio_compound_motion_gate.md)
	bool gateOn = false;                // ini motion_gate
	bool gateActive = false;            // the last output was blended with the motion map
	bool gateNoise = false;             // noise profile given (blocks below noise + gate_snr_db are stationary)
	double gateMean5s = 0;              // mean m (share of the image in motion), outputs of the last 5 s
	double gateMeanLast = 0;            // mean m of the last output
	double gateMsAvg = 0, gateMsMax = 0;   // gate part of Add (slot)
	int gateNoiseBlocks = 0, gateBlocks = 0;
	// 22.12b compound rules (TASK_artus_studio_compound_rules.md)
	int rule = ACI_RULE_MEAN;           // ini rule
	int gateTarget = ACI_GT_NEWEST;     // ini gate_target
	double gateMax = 1.0;               // ini gate_max
	int ruleUsed = -1;                  // rule of the last output (-1: none yet)
	bool centerUsed = false;            // the last output blended the steered subframes to the 0 deg one (gate_target center)
	double ruleMsAvg = 0, ruleMsMax = 0;   // rule part of Add (slot)
	double sdkGateMean = 0;             // sdk_pyramid: mean (1 - g) of the SDK motion detector (0 - no motion)
	std::wstring ruleNote;              // e.g. "no P_cal / T profiles for the rule: row offsets 0"
	// 22.12d (TASK_artus_studio_compound_panel.md, Compound tab): motion compensation and rate
	bool mcOn = false;                  // ini motion_comp
	bool mcActive = false;              // the last output was motion compensated (AciCompound::McActive)
	double mcCorr = -1;                 // global correlation of the last estimate (-1: none yet)
	double mcSpeedMmS = 0;              // speed of the last estimate, mm/s
	double mcDxMm = 0, mcDzMm = 0;      // last shift per cycle, mm
	double mcMean = 0;                  // mean m of the last compensated output
	double cycleMs = 0;                 // time between the newest subframe and the previous one of its angle, ms
	double mcMsAvg = 0, mcMsMax = 0;    // motion compensation part of Add (slot)
	double outPerS = 0;                 // compound outputs per second since the previous call of the slot
	bool holdZero = false;              // Hold to compare: 0 deg subframe only
	// 23.12 (TASK_artus_studio_tracking_fast.md): tracking state, start depth of the RF window
	int mcStep = 3;                     // AciCompound::McStep: 0 compensated, 3 ordinary rule, 1-2 change after a loss
	int mcMode = 0;                     // estimate of the last subframe: 1 tracking, 2 full search, 0 none
	bool mcAccepted = false;
	double z0Mm = 0;                    // start depth of the RF window used by the geometry, mm
	// 22.12e (TASK_artus_studio_pc_hilbert.md, section 3): every subframe taken (Intake), output from the newest state
	long long subIn = 0;                // subframes taken by the compound (Intake), since start
	long long outSkipped = 0;           // subframes taken without an output (a newer one was already waiting), since start
	long long subLost = 0;              // subframes thrown away because the queue was full (whole cycles of angles), since start
	double subPerS = 0;                 // subframes taken per second since the previous call of the slot
	double intakeMsAvg = 0, intakeMsMax = 0;   // Intake per subframe (slot)
	double outMsAvg = 0, outMsMax = 0;  // Output per output (rule + compensation + output, slot)
	double spanMsLast = 0, spanMsMax = 0;      // age of the oldest angle at an output (newest - oldest subframe time), last / max (slot)
	int queueMax = 0;                   // longest queue of subframes waiting (slot)
	// 24.12 (TASK_artus_studio_tracking_latency.md, section 3): input to screen, per picture drawn from a compound output (slot):
	// latency = shown (after SetDIBitsToDevice) - arrival in SampleCB of the newest subframe in it; picture age before update =
	// next shown - that arrival; parts: wait in the queue (SampleCB -> start of Intake), compound (Intake + Output), wait for the output
	// thread, output (LCC, raster, ScInterp render, draw)
	long long latN = 0;
	double latMsAvg = 0, latMsMax = 0, latMsP95 = 0, ageMsAvg = 0, ageMsMax = 0, ageMsP95 = 0;
	double latQueueMs = 0, latCompMs = 0, latWaitMs = 0, latDrawMs = 0;   // means of the parts
	double outMsP95 = 0, intakeMsP95 = 0;   // 95 % of Output / Intake (slot)
	int axialAvg = 1;                   // rows averaged into one in the compound (mc_axial_avg with motion compensation)
	int outRows = 0;                    // rows of the compound output L
	// 24.12c (TASK_artus_studio_tracking_contact.md): contact of the newest subframe, lateral observability, entry of the tracking
	int contactLines = 16;              // lines in contact (of 16)
	double contactMedDb = -999;         // median SNR of the lines, dB (-999: not measurable)
	bool contactMeasured = false;       // false: depth too small - contact assumed
	bool contactProfile = false;        // the noise profile was used (else the lowest 10 % of the depth)
	bool contactOk = true;              // lines in contact >= contact_min_lines
	bool mcLatObs = true;               // the last estimate: lateral shift observable
	double mcKx = 0, mcKz = 0;          // curvatures of the correlation peak (lateral / axial)
	int mcRun = 0;                      // consecutive accepted consistent estimates
	bool mcEngaged = false;             // the compensation is on (or coming on)
	// 25.12 (TASK_artus_studio_noise.md, item 5): tracking thinned at a high subframe rate - "Subframe rate 90/s: tracking uses every second set"
	std::wstring mcSetNote;             // empty: every set of angles used
	int mcSetEvery = 1;                 // 1 - every set, 2 - every second ...
};
struct AciStatus
{
	bool on = false;
	long long frames = 0;               // кадров ACI рассчитано (с включения)
	long long iqIn = 0;                 // кадров I/Q получено
	double msAvg = 0, msMax = 0;        // расчёт кадра (с прошлого вызова для slot)
	double lccMsAvg = 0, lccMsMax = 0;  // LCC part of the frame (15.12)
	int lccWz = 0, lccWx = 0;           // LCC box widths in the last frame (0 — LCC off)
	double nrMs = 0;                    // 25.12 (TASK_artus_studio_noise.md): Noise reduction in the last frame, ms (0 - not applied)
	bool nrApplied = false;             // 25.12: Noise reduction applied in the last frame
	// 15.12b frame averaging in the ACI chain
	int faMode = 0;                     // ACI_FA_* of the last frame
	double faMsAvg = 0, faMsMax = 0;    // frame averaging part
	long long faFrames = 0;             // frames averaged since the last reset
	double faDtMs = 0, faAlpha = 0;     // last interval between acquisition frames and weight of the new frame (adaptive: kmin)
	int faOrder = 0;                    // 15.12c: ACI_FA_BEFORE_LCC / ACI_FA_AFTER_GRAY of the last frame
	double faKLo = 0, faKHi = 0;        // 15.12c adaptive: min / max weight of the new frame
	double faMotionPct = -1;            // 24.12c adaptive: moving samples (m > T) in the last frame, % (-1 - not adaptive)
	bool fromAvg = false;               // 15.12c: frozen frame recomputed from the stored averaged L (before_lcc)
	int avgMode = 0; long long avgFrames = 0;   // mode and frames of that averaged L
	long long cineFrames = 0;           // I/Q frames received while frozen (Cine), shown one by one without averaging
	bool single = false;                // last frame shown without frame averaging: frozen / Cine / recomputed frame
	long long recomputed = 0;           // frozen frame recomputed after a change (counter)
	// 15.12d A2: before_lcc - frame averaging in its own thread on every I+Q frame (acquisition rate)
	bool faThread = false;              // FA runs in the FA thread now (ACI on, FA mode on, order before_lcc)
	long long faQueued = 0;             // I+Q frames given to the FA thread (received while it was on)
	long long faThFrames = 0;           // I+Q frames averaged by the FA thread (since start)
	long long faDropped = 0;            // frames thrown away because the FA queue (3 frames) was full
	long long faCineSkipped = 0;        // frozen: I+Q frames later than 200 ms after Freeze (Cine) - not averaged
	double faLevelMsAvg = 0, faLevelMsMax = 0;   // FA thread: level L (20 lg|I+jQ|) per frame; faMsAvg/Max - FA itself
	long long displayed = 0;            // frames drawn by the output thread (since start)
	int nz = 0, nx = 0;
	double outDz = 0, outDx = 0;
	AciIqGeom g;
	std::wstring problem, mapNote;
};

class ScOwnDisplay : public CWnd, public ScFrameSink
{
public:
	ScOwnDisplay();
	virtual ~ScOwnDisplay();
	static long long NowUs();                            // 24.12: steady clock of the display (QueryPerformanceCounter), us
	BOOL CreateDisplay(CWnd* parent, const CRect& rc);  // дочернее окно (скрыто) + поток вывода
	void Shutdown();                                     // остановить поток (до уничтожения окна)
	void SetEnabled(bool on);                            // показать/скрыть и рисовать/не рисовать
	bool Enabled() const { return m_on.load(); }
	void SetMap(std::shared_ptr<ScMap> m);               // карта img_w x img_h (по габариту)
	void SetKernel(ScKernel k) { m_kernel = k; }
	ScKernel Kernel() const { return m_kernel.load(); }
	void SetMaxFps(int f) { m_maxFps = (std::max)(1, (std::min)(f, 1000)); }
	int MaxFps() const { return m_maxFps.load(); }
	// 24.12 (TASK_artus_studio_speed2.md, 2.3): output of the window - 0 GDI (SetDIBitsToDevice, as before), 1 Direct3D 11 (ScD3D.h).
	// The output thread switches; a Direct3D error -> GDI and a message (TakeRendererMsg, the main window shows it with a beep).
#define SC_HAS_RENDERER 1
	void SetRenderer(int r) { m_renderer = r == 1 ? 1 : 0; m_redraw = true; m_cv.notify_all(); }
	int Renderer() const { return m_renderer.load(); }            // wanted
	int RendererActive() const { return m_rendActive.load(); }    // in use: 0 GDI, 1 Direct3D 11
	bool TakeRendererMsg(std::wstring& msg, bool& error);          // a new message of the output thread (switch done / error)
	struct RendCheck { long long frames = 0, pixels = 0, diff1 = 0, diffMax = 0, fails = 0; };   // d3d11 vs CPU RenderK + palette
	void SetRendererCheck(bool on) { m_rendCheckOn = on; }
	RendCheck GetRendererCheck();

	// --- ScFrameSink (поток SDK) ---
	void OnInputFrame(const BYTE* in, int n, int beams, int points, int pitch, int bits, long callNo, long long tUs) override;
	bool GetFaFrame(long callNo, std::vector<BYTE>& out, std::string& meta) override;

	// --- ArtUs Studio шаг 2: FA (выполняется на КАЖДОМ кадре сбора в потоке SDK, до скан-конвертера; только при включённом выводе) ---
	void SetFaParams(const FaParams& p);
	FaParams GetFaParams();
	void SetMotionMap(bool on) { m_motionMap = on; }
	bool MotionMap() const { return m_motionMap.load(); }
	FaStats GetFaStats();
	void TakeFaTiming(int slot, double& avgMs, double& maxMs, long long& frames);   // slot 0 — вкладка/лог, 1 — measure
	FaGeom CurrentFaGeom();
	void SetRecTap(ScInputRecorder* r) { m_recTap = r; }   // запись входа: сброс FA на первом кадре + fa.bin
	std::wstring ProbeLocks();   // сторож (BUGS п.3): заняты ли замки вывода сейчас
	bool SinkActive() const override { return m_on.load(); }

	// --- ACI-цепочка (11.12). Кадр I/Q — из ProcessSample (поток RF), расчёт — в потоке вывода ---
	void SetAci(bool on);                                   // вкл: вывод показывает растр reference вместо 8-битных строк Usgfw2 (FA не работает)
	bool AciOn() const { return m_aciOn.load(); }
	void SetAciParams(const AciParams& p);
	// 25.12 (TASK_artus_studio_noise.md, item 1): + N(z) of Noise reduction (empty - Noise reduction not applied)
	void SetAciProfiles(const AciProfile& calib, const AciProfile& target, const AciProfile& noise = AciProfile());
	void SetAciThreads(int n);
	void SetCompThreads(int n);     // 22.12f [compound] threads (0 - as [aci] threads)
	bool WantsIq() const { return (m_on.load() && m_aciOn.load()) || m_calibLeft.load() > 0 || m_grabLeft.load() > 0; }
	void OnIqFrame(const BYTE* buf, size_t len, const AciIqGeom& g);   // поток RF: только копия под try_lock
	AciStatus GetAciStatus(int slot);                      // slot 0 — вкладка/лог, 1 — резерв
	AciStatus GetAciFaLive();                              // 24.12c: frame averaging fields of the last frame only (no timing reset; FA tab status)
	// 15.12d tests (tools\fa_rate): called in the FA thread for every averaged frame: L given to FA, averaged L, geometry, time, us
	void SetFaTap(std::function<void(const std::vector<float>& inL, const std::vector<float>& avgL, const AciIqGeom& g, long long tUs)> f) { m_faTap = f; }
	void SetBanner(const std::wstring& text, int ms);       // 15.12: large text on the image for ms (e.g. "LCC ON" after F12); 24.12c: only with ini [display] messages=overlay
	void SetCornerNote(const std::wstring& text, int ms);   // 24.12c: small gray text in the lower left corner for ms (message line not visible)
	// 18.12d (TASK_artus_studio_calib_strip.md): calibration strip on the image - two vertical lines at x1, x2 mm (lateral, from the
	// centre of the array, as ScMap::lineXmm) and a text line in the colour given; on = false removes it
	void SetStripOverlay(bool on, double x1Mm, double x2Mm, const std::wstring& text, COLORREF color);
	// 18.12 compound (TASK_artus_studio_compound.md): parameters ([compound]) and transmit frequency (Hz, frequency control of the SDK)
	void SetCompound(const AciCompParams& p);
	void SetCompoundFreq(double hz);
	// 21.12 motion gate: noise profile N(r) of the active set (noise_*.csv, dB); empty - none
	void SetCompoundNoise(const std::vector<double>& z, const std::vector<double>& v);
	AciCompStatus GetCompStatus(int slot);                // slot 0 - status line, 1 - log every 5 s, 2 - Compound tab (timing since the last call of that slot)
	// 22.12d (TASK_artus_studio_compound_panel.md): Hold to compare - while on, the compound output is the 0 deg subframe alone
	void SetCompoundHold(bool on) { m_compHold = on; m_cv.notify_all(); }
	// 25.12 (TASK_artus_studio_noise.md, item 5): Tracking at a high subframe rate (> 75/s) when Intake does not keep up:
	// 1 - every n-th set of angles given to the compound whole, the others thrown away; 2 - every subframe taken, shift estimated on every n-th set; 0 - off
	void SetTrackingThin(int mode) { m_trkThinMode = mode; }
	int TrackingThin() const { return m_trkThinMode.load(); }
	bool CompoundHold() const { return m_compHold.load(); }
	long long IqIn() const { return m_iqIn.load(); }
	// 21.12 (TASK_artus_studio_compound_live_fix.md): "index:angle" of the subframes seen (nSubFrameIndex -> deg), for the log
	std::wstring SubAnglesStr();
	// 21.12: why the own output draws nothing (problem of the output thread, else state of the compound / FA thread); no counters reset
	std::wstring StallHint();
	long long Drawn() { std::lock_guard<std::mutex> g(m_cntLock); return m_cnt.drawn; }
	long long CalibSteeredSkipped() const { return m_calibSteerSkip.load(); }
	long long FaQueued() const { return m_faQueued.load(); }
	// 15.12b
	void SetAciFa(const AciFaParams& p);                  // frame averaging in the ACI chain
	void ResetAciFa() { m_faReset = true; m_faResetTh = true; }                // frequency / depth / density / probe / focus / power changed
	void SetFrozen(bool frozen);                             // Freeze / Cine: one frame without averaging; changes recompute the last I/Q frame
	bool Frozen() const { return m_frozen.load(); }
	// 15.12c (tests, tools\acilive): last Reference raster [nz][nx] with its parameters; for a frame recomputed while frozen
	// from the stored averaged L also that L [L][R]. seq - counter of such frames (0 - none yet).
	struct AciShot { std::vector<uint8_t> rm; int nz = 0, nx = 0; AciParams p; bool fromAvg = false, redraw = false; std::vector<float> avgL; int L = 0, R = 0; long long seq = 0; };
	bool GetAciShot(AciShot& s);
	void SetTint(bool on, double r, double g, double b);    // output palette: gray * (r, g, b)
	// калибровка: n кадров подряд -> в отдельном потоке профиль; по готовности PostMessage(notify, msg, ok, 0)
	bool StartCalib(int n, HWND notify, UINT msg, std::wstring* why);
	bool CalibBusy() const { return m_calibLeft.load() > 0 || m_calibWorking.load(); }
	bool CancelCalib();                                      // только на этапе сбора кадров (true — отменено)
	int CalibCollected();                                    // сколько кадров уже собрано
	bool TakeCalibResult(std::vector<double>& zq, std::vector<double>& pq, AciIqGeom& g, int& frames, std::wstring& err);
	// 18.12 (TASK_artus_studio_calibration_tab.md): raw I+Q capture for the Calibration tab - skip frames, then n frames in a row
	// (copies of the device buffers). When done (or on a geometry change) PostMessage(notify, msg, ok 1/0, id).
	bool StartGrab(int skip, int n, HWND notify, UINT msg, int id, std::wstring* why);
	void CancelGrab();
	int GrabCollected();                                     // frames taken so far (skipped ones not counted)
	bool TakeGrab(std::vector<std::vector<BYTE>>& frames, AciIqGeom& g, std::wstring& err);
	static std::shared_ptr<ScMap> BuildAciMap(const ScMap& nat, int nz, int nx, double outDz, double outDx, const AciIqGeom& g, std::wstring* note);

	// --- счётчики (накопительные) ---
	struct Counters
	{
		long long drawn = 0;        // кадров выведено
		long long received = 0;     // кадров input получено
		long long skipped = 0;      // кадров, не нарисованных: формат не совпал с картой / нет карты
		long long renderSumUs = 0, renderCnt = 0;   // RenderK
		long long blitSumUs = 0;                    // SetDIBitsToDevice
	};
	Counters GetCounters();
	long long TakeRenderMaxUs(int slot);    // максимум RenderK с прошлого вызова для slot (0 — строка статуса, 1 — measure)
	std::wstring LastProblem();             // почему кадр не нарисован (пусто — всё в порядке)

	// офлайн-проверка и поток: расчёт кадра путём ScInterp (буфер stride = (w+3)&~3)
	static bool RenderFrame(const std::vector<BYTE>& in, const ScMap& m, std::vector<BYTE>& out, ScKernel k, std::wstring* why);

protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg LRESULT OnNcHitTest(CPoint) { return HTTRANSPARENT; }   // щелчки — главному окну (выбор строки RF и т.п.)
	DECLARE_MESSAGE_MAP()

private:
	void ThreadProc();
	void FaThreadProc();                    // 15.12d A2
	void UpdateFaThOn();                    // 15.12d A2: m_faThOn = ACI on && FA mode on && before_lcc
	void Blit(HDC dc);                      // m_out -> окно (главный поток, под m_outLock)
	struct PalBmi { BITMAPINFOHEADER h; RGBQUAD pal[256]; };
	static void BlitBuf(HDC dc, const BYTE* d8, const DWORD* d32, int w, int h, PalBmi& bmi);   // без замков

	std::thread m_thread;
	std::atomic<bool> m_threadDone{ false };   // BUGS п.3: поток вывода завершился (ожидание с тайм-аутом)
	std::atomic<bool> m_stop{ false }, m_on{ false };
	std::atomic<ScKernel> m_kernel{ SC_K_CATROM };
	std::atomic<int> m_maxFps{ 60 };
	// 24.12 speed2 (2.3): renderer
	std::atomic<int> m_renderer{ 0 }, m_rendActive{ 0 };
	std::atomic<bool> m_d3dRepaint{ false }, m_rendCheckOn{ false };
	std::mutex m_rendLock;                  // m_rendMsg*, m_rendCheck
	std::wstring m_rendMsg; bool m_rendMsgNew = false, m_rendMsgErr = false;
	RendCheck m_rendCheck;

	std::mutex m_inLock;                   // m_in*, m_map, m_seq
	std::condition_variable m_cv;
	std::vector<BYTE> m_in;
	int m_inBeams = 0, m_inPoints = 0, m_inPitch = 0, m_inBits = 0;
	long long m_seq = 0;
	std::shared_ptr<ScMap> m_map;
	std::vector<BYTE> m_inFlags;            // флаги движения FA для кадра в m_in (пусто — без карты движения)
	int m_inFlagsP = 0;

	std::mutex m_outLock;                   // m_out, m_outW, m_outH
	std::vector<BYTE> m_out;
	int m_outW = 0, m_outH = 0;
	PalBmi m_bmi;

	std::mutex m_cntLock;
	Counters m_cnt;
	long long m_renderMax[2] = { 0, 0 };
	std::wstring m_problem;

	// FA
	std::mutex m_faLock;                    // m_fa, m_faParams, m_faOut, m_faGeom, тайминги
	FrameAverager m_fa;
	FaParams m_faParams;
	FaGeom m_faGeom;
	std::vector<BYTE> m_faOut;
	long m_faOutCall = -1;
	double m_faSum[2] = { 0, 0 }, m_faMax[2] = { 0, 0 }; long long m_faCnt[2] = { 0, 0 };
	std::atomic<bool> m_motionMap{ false };
	ScInputRecorder* m_recTap = nullptr;
	// карта движения поверх: 32-битный вывод
	std::vector<DWORD> m_out32;
	bool m_out32On = false;
	BITMAPINFOHEADER m_bmi32{};

	// ACI-цепочка
	std::atomic<bool> m_aciOn{ false };
	std::vector<BYTE> m_iq;                 // под m_inLock: последний кадр I/Q (строки RF подряд, как в буфере)
	AciIqGeom m_iqGeom;                    // под m_inLock
	long long m_iqSeq = 0;                  // под m_inLock
	std::atomic<long long> m_iqIn{ 0 };     // кадров I/Q получено
	std::atomic<unsigned long long> m_iqLastTick{ 0 };   // GetTickCount64 последнего кадра I/Q
	std::mutex m_aciLock;                  // m_aciP, m_aciCal/Tgt, m_aciProfVer, m_aciThreads, m_aciSt*
	AciParams m_aciP;
	AciProfile m_aciCal, m_aciTgt, m_aciNoise;   // 25.12: m_aciNoise - N(z) of Noise reduction
	int m_aciProfVer = 0, m_aciThreads = 4, m_compThreads = 0;
	AciStatus m_aciSt;
	double m_aciSum[2] = { 0, 0 }, m_aciMax[2] = { 0, 0 }; long long m_aciCnt[2] = { 0, 0 };
	double m_lccSum[2] = { 0, 0 }, m_lccMax[2] = { 0, 0 };
	double m_efaSum[2] = { 0, 0 }, m_efaMax[2] = { 0, 0 };     // 15.12b: ACI frame averaging time
	AciFaParams m_aciFaP;                 // under m_aciLock
	std::atomic<bool> m_faReset{ true }, m_frozen{ false }, m_redraw{ false };
	long long m_iqT = 0;                    // under m_inLock: arrival time of the last I/Q frame, us (steady clock)
	std::atomic<long long> m_iqLastUs{ 0 };
	std::atomic<long long> m_frozenAtUs{ 0 };
	// 15.12d A2: FA before_lcc at the acquisition rate. OnIqFrame (RF thread) puts every I+Q frame into a queue of 3
	// (full: the oldest is thrown away, faDropped); the FA thread computes L and averages it, the result goes to m_avgL
	// (the output thread swaps it out: LCC -> x -> gray at the display rate; the taken L is the stored L for Freeze).
	std::thread m_faThread;
	std::atomic<bool> m_faThDone{ false };
	std::atomic<bool> m_faThOn{ false };
	struct FaQItem { std::vector<BYTE> buf; AciIqGeom g; long long tUs = 0; };
	std::mutex m_fqLock;                    // m_fq, m_fqFree (held only to move buffers)
	std::condition_variable m_fqCv;
	std::deque<FaQItem> m_fq;
	std::vector<std::vector<BYTE>> m_fqFree;
	std::atomic<long long> m_faThFrames{ 0 }, m_faDropped{ 0 }, m_faCineSkip{ 0 }, m_faQueued{ 0 };
	std::atomic<bool> m_faResetTh{ true };
	std::mutex m_avgLock;                   // m_avgL, m_avgGeom, m_avgT, m_avgFresh, m_avgPub, m_fath*
	std::vector<float> m_avgL;              // last averaged L [L][R]
	AciIqGeom m_avgGeom; long long m_avgT = 0; bool m_avgFresh = false;
	long long m_avgCalc0 = 0, m_avgCalc1 = 0;   // 24.12: start / end of the computation of m_avgL in the FA thread (NowUs); arrival - m_avgGeom.tCbUs
	struct LatAcc { std::vector<double> lat, age, q, comp, wait, draw; };
	LatAcc m_lat[3];                        // 24.12 latency per slot (under m_cntLock)
	std::atomic<long long> m_avgSeq{ 0 };   // changed under m_inLock (output thread wait)
	struct FaPub { int mode = 0; long long frames = 0; double dtMs = 0, alpha = 0, kLo = 0, kHi = 0, motionPct = -1; };
	FaPub m_avgPub;
	std::vector<uint8_t> m_avgFaMot; bool m_avgFaMotOn = false;   // 24.12c: motion flags [L][R] of the adaptive FA for this L (F3), under m_avgLock
	double m_fathSum[2] = { 0, 0 }, m_fathMax[2] = { 0, 0 }, m_levSum[2] = { 0, 0 }, m_levMax[2] = { 0, 0 }; long long m_fathCnt[2] = { 0, 0 };
	std::function<void(const std::vector<float>&, const std::vector<float>&, const AciIqGeom&, long long)> m_faTap;
	AciShot m_shot;                        // under m_aciLock   // 15.12c: time of Freeze (I/Q frames within 200 ms after it - still live)
	// 18.12 compound: parameters / frequency under m_aciLock; state of the FA thread under m_avgLock
	AciCompParams m_compP; double m_compFreq = 0;
	std::atomic<bool> m_compEnabled{ true }, m_compActive{ false };
	std::atomic<long long> m_compSteerUs{ 0 }, m_compSteerIn{ 0 }, m_compIgnored{ 0 };
	AciCompStatus m_compPub;               // under m_avgLock (outputs, set, note ...)
	std::atomic<int> m_subAngleMdeg[8];    // 21.12: last angle (millidegrees) of subframe index 0..7; INT_MIN - not seen
	std::atomic<long long> m_calibSteerSkip{ 0 };   // 21.12: steered subframes not taken by the calibration / raw capture
	double m_compSum[3] = { 0, 0, 0 }, m_compMax[3] = { 0, 0, 0 }, m_compPSum[3] = { 0, 0, 0 }; long long m_compCnt[3] = { 0, 0, 0 };   // 22.12d: slot 2 - Compound tab
	// 22.12d (TASK_artus_studio_compound_panel.md): Hold to compare; motion compensation time and output rate per slot (under m_avgLock)
	std::atomic<bool> m_compHold{ false };
	double m_mcSum[3] = { 0, 0, 0 }, m_mcMax[3] = { 0, 0, 0 }; long long m_mcCnt[3] = { 0, 0, 0 };
	long long m_compOutN[3] = { 0, 0, 0 }, m_compOutT[3] = { 0, 0, 0 };   // outputs since the last call of the slot, time of that call (us)
	// 22.12e (TASK_artus_studio_pc_hilbert.md, section 3): intake of every subframe; counters under m_avgLock except the atomics
	long long m_compSubN[3] = { 0, 0, 0 };
	double m_inSum[3] = { 0, 0, 0 }, m_inMax[3] = { 0, 0, 0 }; long long m_inCnt[3] = { 0, 0, 0 };
	double m_coSum[3] = { 0, 0, 0 }, m_coMax[3] = { 0, 0, 0 }; long long m_coCnt[3] = { 0, 0, 0 };
	double m_spanMax[3] = { 0, 0, 0 }; int m_qMax[3] = { 0, 0, 0 };
	std::vector<double> m_coV[3], m_inV[3];     // 24.12: Output / Intake times per slot for the 95 % (at most 20000)
	std::atomic<long long> m_compLost{ 0 }, m_compSkipped{ 0 }, m_compIntakes{ 0 };
	std::atomic<int> m_trkThinMode{ 1 };    // 25.12 item 5 (see SetTrackingThin): 1 by measurement (results\artus_studio_noise.md, section 5)
	std::atomic<long long> m_trkThinDropped{ 0 };
	long long m_subLastUs = 0;              // RF thread only: arrival of the previous I+Q frame
	std::atomic<double> m_subDtUs{ 0.0 };   // mean interval of the arriving frames, us (0 - not known)
	static const int kCompQueue = 16;       // subframes waiting for the compound (a slow output: 130 ms = 6 subframes of 22 ms)
	// 21.12 motion gate: noise profile (under m_aciLock); mean m of the last 5 s, gate time (under m_avgLock);
	// block map of the frame in m_avgL for the show_motion tint (under m_avgLock, taken with the frame)
	std::vector<double> m_compNoiseZ, m_compNoiseV;
	std::deque<std::pair<long long, double>> m_gateHist;   // (t us, mean m)
	double m_gateSum[3] = { 0, 0, 0 }, m_gateMax[3] = { 0, 0, 0 }; long long m_gateCnt[3] = { 0, 0, 0 };
	double m_ruleSum[3] = { 0, 0, 0 }, m_ruleMax[3] = { 0, 0, 0 }; long long m_ruleCnt[3] = { 0, 0, 0 };   // 22.12b compound rule time (under m_avgLock)
	AciGateMap m_avgGate; bool m_avgGateOn = false;
	std::mutex m_palLock;                   // m_bmi palette: written by SetTint (main thread), copied by the output thread
	std::atomic<int> m_palVer{ 0 };
	// banner (15.12)
	std::mutex m_bannerLock;
	std::wstring m_banner;
	unsigned long long m_bannerUntil = 0;
	std::wstring m_corner; unsigned long long m_cornerUntil = 0;   // 24.12c corner note, under m_bannerLock
	bool m_stripOn = false; double m_stripX1 = -1, m_stripX2 = -1; std::wstring m_stripText; COLORREF m_stripColor = 0;   // 18.12d, under m_bannerLock: window columns (-1 none)
	int StripPixel(double xMm);             // 18.12d: window column of a lateral position (current map), -1 unknown
	bool m_bannerShown = false;            // output thread: banner was drawn on the last frame
	void DrawBanner(HDC dc, int w, int h); // output thread / WM_PAINT, no other locks held
	// калибровка
	std::atomic<int> m_grabLeft{ 0 };        // 18.12 raw capture (StartGrab)
	std::mutex m_grabLock;
	int m_grabSkip = 0, m_grabId = 0; HWND m_grabNotify = NULL; UINT m_grabMsg = 0;
	std::vector<std::vector<BYTE>> m_grabFrames; AciIqGeom m_grabGeom; bool m_grabOk = false; std::wstring m_grabErr;
	std::atomic<int> m_calibLeft{ 0 };
	std::atomic<bool> m_calibWorking{ false };
	std::mutex m_calibLock;                 // m_calib*
	std::vector<std::vector<BYTE>> m_calibFrames;
	AciIqGeom m_calibGeom;
	HWND m_calibNotify = NULL; UINT m_calibMsg = 0;
	std::thread m_calibThread;
	bool m_calibOk = false; std::wstring m_calibErr;
	std::vector<double> m_calibZ, m_calibP;
	int m_calibN = 0;
	double m_calibFloor = 0.5;              // level_floor на начало калибровки (ini [aci])
};
