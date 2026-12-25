// ScDisplay.cpp — см. ScDisplay.h
#include "stdafx.h"
#include "ScDisplay.h"
#include "ScRecorder.h"
#include "ScD3D.h"       // 24.12 (TASK_artus_studio_speed2.md, 2.3): Direct3D 11 output
#include <chrono>
#include <cmath>
#include <climits>
#include <algorithm>

BEGIN_MESSAGE_MAP(ScOwnDisplay, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_NCHITTEST()
END_MESSAGE_MAP()

// 21.12 (TASK_artus_studio_compound_live_fix.md): moved from CsampleDlg::ProcessSample (11.12 / 18.12 code) + subframe index
bool AciIqGeomFromRf(const ULTRASOUNDRF_INFO* fi, int sub, AciIqGeom& g)
{
	g = AciIqGeom();
	if (!fi) return false;
	const int subN = fi->SubFramesNumber > 0 ? (int)fi->SubFramesNumber : 1;
	if (sub < 0 || sub >= subN) return false;
	const RFUSGFRAMEINFOHEADER& fh = fi->UsgFrameInfoHeader;
	const size_t vb = (size_t)sub * fh.BeamsPerFrame;                 // first beam vector of this subframe
	g.beams = (fh.ChannelsPerBeam > 1 || fh.SubBeamsNumber > 1) ? 0 : (int)fh.BeamsPerFrame;   // только обычный B-кадр
	g.samples = (int)fh.SamplesPerChannel - 2;                 // 2 отсчёта (4 байта) в начале строки — метка времени
	g.pitchBytes = (int)fh.Pitch;
	g.dzMm = fi->SamplingTime * 1e-9 * 1540.0 / 2.0 * 1000.0;   // SamplingTime в нс (25 нс -> 0,01925 мм)
	g.z0Mm = 0;
	g.subIndex = sub; g.subFrames = subN;
	if (g.beams >= 2)
	{
		const double xa = fi->UsgBeamVector[vb].rpVector.StartPoint.x / 1000.0;           // мкм -> мм (запись 10.12: шаг 100 = 0,1 мм)
		const double xb = fi->UsgBeamVector[vb + g.beams - 1].rpVector.StartPoint.x / 1000.0;
		g.x0Mm = xa; g.xStepMm = (xb - xa) / (g.beams - 1); g.dxMm = fabs(g.xStepMm);
		if (g.dxMm < 0.01 || g.dxMm > 2.0) { g.xStepMm = 0; g.dxMm = 0.1; }   // координаты лучей неправдоподобны: шаг 0,1 мм, привязка по долям поля
		// 18.12 compound: steering angle of this subframe = Direction of its beam vectors (value * Num / Den, rad, as the RF recorder);
		// different angles in one frame (WideView, trapezoid) -> angleOk = false: treated as 0 deg, as before
		auto bx = std::make_shared<std::vector<double>>(g.beams);
		double amin = 1e9, amax = -1e9;
		for (int k = 0; k < g.beams; k++)
		{
			const auto& v = fi->UsgBeamVector[vb + k].rpVector;
			const double den = (double)v.Direction.ScaleFactor.Denominator;
			const double a = den != 0 ? (double)v.Direction.value * (double)v.Direction.ScaleFactor.Numerator / den : 0.0;
			amin = (std::min)(amin, a); amax = (std::max)(amax, a);
			(*bx)[k] = v.StartPoint.x / 1000.0;
		}
		g.angleOk = amax - amin <= 1e-6;
		g.angleRad = g.angleOk ? 0.5 * (amin + amax) : 0.0;
		g.beamX = bx;
	}
	return true;
}

static long long DispNowUs()
{
	LARGE_INTEGER c, fq; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&fq);
	return (c.QuadPart / fq.QuadPart) * 1000000LL + (c.QuadPart % fq.QuadPart) * 1000000LL / fq.QuadPart;
}

long long ScOwnDisplay::NowUs() { return DispNowUs(); }

ScOwnDisplay::ScOwnDisplay()
{
	ZeroMemory(&m_bmi, sizeof(m_bmi));
	m_bmi.h.biSize = sizeof(BITMAPINFOHEADER);
	m_bmi.h.biPlanes = 1;
	m_bmi.h.biBitCount = 8;
	m_bmi.h.biCompression = BI_RGB;
	m_bmi.h.biClrUsed = 256;
	for (int i = 0; i < 256; i++)               // линейная серая шкала 0..255 (как в окне «Сравнение»)
		m_bmi.pal[i].rgbRed = m_bmi.pal[i].rgbGreen = m_bmi.pal[i].rgbBlue = (BYTE)i;
	for (auto& a : m_subAngleMdeg) a = INT_MIN;     // 21.12
}

ScOwnDisplay::~ScOwnDisplay() { Shutdown(); }

BOOL ScOwnDisplay::CreateDisplay(CWnd* parent, const CRect& rc)
{
	CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
	if (!CreateEx(0, cls, L"ScOwnDisplay", WS_CHILD | WS_CLIPSIBLINGS, rc, parent, 0x5C0D))
		return FALSE;
	SetWindowPos(&wndTop, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	m_stop = false;
	m_threadDone = false;
	m_thread = std::thread([this]() { ThreadProc(); m_threadDone = true; });
	m_faThDone = false;
	m_faThread = std::thread([this]() { FaThreadProc(); m_faThDone = true; });     // 15.12d A2
	return TRUE;
}

void ScOwnDisplay::Shutdown()
{
	m_stop = true;
	m_cv.notify_all();
	m_fqCv.notify_all();
	if (m_faThread.joinable())                  // 15.12d A2: FA thread (one frame <= 20 ms)
	{
		for (int i = 0; i < 600 && !m_faThDone.load(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
		if (m_faThDone.load()) m_faThread.join();
		else { ScLog(L"ScInterp output: FA thread did not end in 3 s - detached"); m_faThread.detach(); }
	}
	m_calibLeft = 0;                            // ACI-калибровка: сбор кадров прекратить; расчёт (≤ 1 с) дождаться
	if (m_calibThread.joinable()) m_calibThread.join();
	if (!m_thread.joinable()) return;
	// BUGS п.3: не ждать бесконечно — до 3 с, иначе запись в лог и отсоединить поток
	for (int i = 0; i < 600 && !m_threadDone.load(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
	if (m_threadDone.load()) m_thread.join();
	else { ScLog(L"Вывод ScInterp: поток вывода не завершился за 3 с — отсоединён (BUGS п.3)"); m_thread.detach(); }
}

void ScOwnDisplay::SetEnabled(bool on)
{
	m_on = on;
	if (m_hWnd)
	{
		ShowWindow(on ? SW_SHOWNOACTIVATE : SW_HIDE);
		if (on) { SetWindowPos(&wndTop, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); Invalidate(FALSE); }
	}
	m_cv.notify_all();
}

void ScOwnDisplay::SetMap(std::shared_ptr<ScMap> m)
{
	{
		std::lock_guard<std::mutex> g(m_inLock);
		m_map = m;
	}
	// шаг лучей и шаг по глубине — для окна FA
	if (m && m->beamPitchMm > 0 && m->dzMm > 0)
	{
		std::lock_guard<std::mutex> g(m_faLock);
		m_faGeom.beamPitchMm = m->beamPitchMm;
		m_faGeom.dzMm = m->dzMm;
	}
}

void ScOwnDisplay::OnInputFrame(const BYTE* in, int n, int beams, int points, int pitch, int bits, long callNo, long long tUs)
{
	{
		std::lock_guard<std::mutex> g(m_cntLock);
		m_cnt.received++;
	}
	if (!m_on.load()) return;
	// ArtUs Studio шаг 2: FA на каждом кадре сбора (до скан-конвертера), выход — в вывод ScInterp
	const BYTE* src = in;
	bool flags = false;
	{
		std::lock_guard<std::mutex> g(m_faLock);
		// ACI-цепочка: при ней FA не работает (строки Usgfw2 не показываются)
		const bool canFa = !m_aciOn.load() && m_faParams.on && bits == 8 && beams > 0 && points > 1 && pitch >= points && (long long)n >= (long long)beams * pitch;
		if (canFa)
		{
			if (m_recTap && m_recTap->WantsFaSync()) { m_fa.Reset(); m_recTap->SetStartCall(callNo); }   // запись входа: FA с этого кадра заново
			m_faOut.resize(n);
			m_fa.Process(in, beams, points, pitch, m_faGeom, tUs, m_faOut.data());
			if ((long long)pitch * beams < n) memcpy(m_faOut.data() + (size_t)pitch * beams, in + (size_t)pitch * beams, n - (size_t)pitch * beams);
			m_faOutCall = callNo;
			double a, mx; m_fa.TakeTiming(a, mx);
			for (int s = 0; s < 2; s++) { m_faSum[s] += a; m_faCnt[s]++; if (mx > m_faMax[s]) m_faMax[s] = mx; }
			if (m_recTap) m_recTap->OnFaFrame(m_faOut.data(), n, beams, points, pitch, bits, callNo, tUs);
			src = m_faOut.data();
			flags = m_motionMap.load();
		}
		else
		{
			m_fa.Reset();                   // при следующем включении — заново с текущего кадра
			m_faOutCall = -1;
		}
		if (m_aciOn.load()) return;        // ACI-цепочка: показывается растр reference из I/Q, строки Usgfw2 не копируются
		std::unique_lock<std::mutex> g2(m_inLock, std::try_to_lock);   // BUGS п.3: колбэк не ждёт — поток вывода занят, кадр пропускается для показа (FA уже обновлён)
		if (!g2.owns_lock()) return;
		m_in.assign(src, src + n);          // копия (вход или выход FA); ёмкость буфера переиспользуется
		m_inBeams = beams; m_inPoints = points; m_inPitch = pitch; m_inBits = bits;
		if (flags) { m_inFlags = m_fa.Motion(); m_inFlagsP = points; } else m_inFlags.clear();
		m_seq++;
	}
	m_cv.notify_one();
}

bool ScOwnDisplay::GetFaFrame(long callNo, std::vector<BYTE>& out, std::string& meta)
{
	std::lock_guard<std::mutex> g(m_faLock);
	if (!m_faParams.on || m_faOutCall != callNo || m_faOut.empty()) return false;
	out = m_faOut;
	FaStats s = m_fa.Stats();
	char b[512];
	sprintf_s(b, "fa_on=1\nfa_tau=%.4f\nfa_thr=%.4f\nfa_win=%.4f\nfa_wb=%d\nfa_wp=%d\nfa_beam_pitch_mm=%.6f\nfa_dz_mm=%.6f\nfa_sigma=%.4f\nfa_kmin=%.5f\n"
		"fa_dt_ms=%.3f\nfa_motion_pct=%.2f\nfa_suppression=%.3f\nfa_frames_since_reset=%lld\nfa_sigma_pct=%d\nfa_mode=%s\nfa_thr_levels=%.1f\nfa_flicker=%.3f\n",
		m_faParams.tauS, m_faParams.thr, m_faParams.winMm, s.wb, s.wp, m_faGeom.beamPitchMm, m_faGeom.dzMm, s.sigma, s.kmin,
		s.dtMs, s.motionPct, s.suppression, s.frames, m_faParams.sigmaPct, m_faParams.mode == 1 ? "sigma" : m_faParams.mode == 2 ? "zones" : "simple", m_faParams.thrLevels, s.flicker);
	meta = b;
	std::string zs = "fa_sigma_z=";             // BUGS п.2а: σt по 16 зонам глубины
	for (int z = 0; z < FA_ZONES; z++) { char t[24]; sprintf_s(t, z ? ",%.3f" : "%.3f", s.sigmaZ[z]); zs += t; }
	meta += zs + "\n";
	return true;
}

void ScOwnDisplay::SetFaParams(const FaParams& p)
{
	std::lock_guard<std::mutex> g(m_faLock);
	m_fa.SetParams(p);
	m_faParams = m_fa.Params();     // с ограничениями диапазонов
}

FaParams ScOwnDisplay::GetFaParams()
{
	std::lock_guard<std::mutex> g(m_faLock);
	return m_faParams;
}

FaStats ScOwnDisplay::GetFaStats()
{
	std::lock_guard<std::mutex> g(m_faLock);
	return m_fa.Stats();
}

void ScOwnDisplay::TakeFaTiming(int slot, double& avgMs, double& maxMs, long long& frames)
{
	std::lock_guard<std::mutex> g(m_faLock);
	slot &= 1;
	frames = m_faCnt[slot];
	avgMs = m_faCnt[slot] ? m_faSum[slot] / m_faCnt[slot] : 0;
	maxMs = m_faMax[slot];
	m_faSum[slot] = 0; m_faMax[slot] = 0; m_faCnt[slot] = 0;
}

FaGeom ScOwnDisplay::CurrentFaGeom()
{
	std::lock_guard<std::mutex> g(m_faLock);
	return m_faGeom;
}

ScOwnDisplay::Counters ScOwnDisplay::GetCounters()
{
	std::lock_guard<std::mutex> g(m_cntLock);
	return m_cnt;
}

long long ScOwnDisplay::TakeRenderMaxUs(int slot)
{
	std::lock_guard<std::mutex> g(m_cntLock);
	long long v = m_renderMax[slot & 1];
	m_renderMax[slot & 1] = 0;
	return v;
}

std::wstring ScOwnDisplay::LastProblem()
{
	std::lock_guard<std::mutex> g(m_cntLock);
	return m_problem;
}

bool ScOwnDisplay::RenderFrame(const std::vector<BYTE>& in, const ScMap& m, std::vector<BYTE>& out, ScKernel k, std::wstring* why)
{
	if (!m.Valid()) { if (why) *why = L"карта вывода ScInterp не построена"; return false; }
	if ((long long)in.size() < (long long)m.pitch * (m.beams - 1) + m.points) { if (why) *why = L"input короче beams*pitch"; return false; }
	const int stride = (m.width + 3) & ~3;
	const size_t size = (size_t)stride * m.height;
	if (out.size() != size) out.assign(size, 0);
	ScInterpCallback::RenderK(in, m, out.data(), (LONG)size, k);
	return true;
}

void ScOwnDisplay::ThreadProc()
{
	using namespace std::chrono;
	long long lastSeq = 0;
	auto lastDraw = steady_clock::now() - seconds(1);
	std::vector<BYTE> work, rb;
	std::vector<DWORD> o32;                    // карта движения (F3) — буфер этого потока
	PalBmi bmiT = m_bmi;                       // своя копия BITMAPINFO (палитра) — не делится с главным потоком
	// ACI-цепочка: расчёт в этом потоке (не в колбэке сбора)
	long long lastIqSeq = 0;
	std::vector<BYTE> iqWork;
	AciIqGeom iqGeom;
	AciChain chain;
	int chainVer = -1;
	std::vector<uint8_t> aciRM;               // [nz][nx]
	AciFa aciFa;                             // 15.12b frame averaging after_gray (state lives in this thread)
	AciIqGeom faGeom;                         // geometry of the averaged frames: depth / line density change -> reset at once
	long long cineN = 0;                       // 15.12c: I/Q frames shown while frozen (Cine)
	bool wasFrozen = false;
	long long iqT = 0;
	int palVer = m_palVer.load();
	bool haveIq = false;
	// 15.12d A2: averaged L from the FA thread (before_lcc); the last one taken = stored L for Freeze
	long long lastAvgSeq = 0;
	std::vector<float> avgHeld;
	AciIqGeom avgGeom; long long avgT = 0; FaPub avgPub;
	bool haveAvg = false, lastLiveFromAvg = false;
	AciGateMap gateHeld; bool gateHeldOn = false;   // 21.12 motion gate block map of the held averaged frame (show_motion)
	std::vector<uint8_t> faMotHeld; bool faMotHeldOn = false;   // 24.12c: adaptive FA motion flags [L][R] of the held averaged frame (F3)
	std::shared_ptr<ScMap> aciMap, aciMapNat;
	int emNz = 0, emNx = 0; double emDz = 0, emDx = 0; AciIqGeom emG;
	std::wstring emNote;
	long long frCb = 0, frC0 = 0, frC1 = 0, frR0 = 0, prevCb = 0;     // 24.12 latency of the picture being made / of the one on the screen
	// 24.12 (TASK_artus_studio_speed2.md, 2.3): Direct3D 11 output, lives in this thread only
	std::unique_ptr<ScD3DOut> d3d;
	bool d3dFailed = false;
	std::vector<uint32_t> d3dRb;
	auto rendMsg = [&](const std::wstring& m, bool e)
	{
		{ std::lock_guard<std::mutex> g(m_rendLock); m_rendMsg = m; m_rendMsgNew = true; m_rendMsgErr = e; }
		ScLog(L"[DISPLAY] %s", m.c_str());
	};
	auto d3dGdi = [this](HDC dc, int w, int h) { DrawBanner(dc, w, h); };
	while (!m_stop.load())
	{
		{	// 24.12 speed2: switch of the renderer (wanted -> in use), repaint of the last Direct3D picture (WM_PAINT, banner)
			const int want = m_renderer.load();
			if (want == 1 && !d3d && !d3dFailed && m_hWnd)
			{
				d3d.reset(new ScD3DOut);
				std::wstring e;
				if (d3d->Init(m_hWnd, &e))
				{
					m_rendActive = 1;
					rendMsg(L"Image output: Direct3D 11 (" + d3d->Adapter() + L"), stretch on the GPU, no wait for the vertical blank", false);
				}
				else
				{
					d3d.reset(); d3dFailed = true; m_renderer = 0; m_rendActive = 0;
					rendMsg(L"ERROR: Direct3D 11 output not available (" + e + L") - GDI output used", true);
				}
				m_redraw = true;
			}
			else if (want == 0)
			{
				if (d3d) { d3d.reset(); m_rendActive = 0; if (!d3dFailed) rendMsg(L"Image output: GDI (SetDIBitsToDevice)", false); m_redraw = true; if (m_hWnd) ::InvalidateRect(m_hWnd, NULL, FALSE); }
				d3dFailed = false;
			}
			if (m_d3dRepaint.exchange(false) && d3d)
			{
				std::wstring e;
				if (!d3d->Redraw(d3dGdi, &e))
				{
					d3d.reset(); d3dFailed = true; m_renderer = 0; m_rendActive = 0;
					rendMsg(L"ERROR: Direct3D 11 output failed (" + e + L") - GDI output used", true);
					if (m_hWnd) ::InvalidateRect(m_hWnd, NULL, FALSE);
				}
			}
		}
		std::shared_ptr<ScMap> map;
		int beams, points, pitch, bits;
		std::vector<BYTE> flags; int flagsP = 0;
		int flagKind = 0;                      // 0 - FA motion map (red), 1 - 21.12 compound motion gate (show_motion, light amber)
		bool aci = false, redrawOnly = false, takeAvg = false, takeIq = false, faThMode = false;
		{
			std::unique_lock<std::mutex> lk(m_inLock);
			// 15.12d A2: FA thread on (ACI, FA mode on, before_lcc): live frames = averaged L from the FA thread;
			// I+Q frames are taken only while frozen (Cine). Otherwise as before: every new I+Q frame.
			auto newIq = [&] { return m_iqSeq != lastIqSeq && (!m_faThOn.load() || (m_frozen.load() && !m_compActive.load())); };   // 18.12: compound - frames only from the FA thread
			auto newAvg = [&] { return m_faThOn.load() && m_avgSeq.load() != lastAvgSeq; };
			// 15.12b: frozen (no new I/Q for 0.3 s or SetFrozen) + changed values -> recompute the last frame
			auto wantRedraw = [&] { return m_aciOn.load() && (haveIq || haveAvg) && m_redraw.load() && (m_frozen.load() || DispNowUs() - m_iqLastUs.load() > 300000); };
			m_cv.wait_for(lk, milliseconds(200), [&] { return m_stop.load() || m_d3dRepaint.load() || (m_renderer.load() != m_rendActive.load() && !(m_renderer.load() == 1 && d3dFailed))
				|| (m_on.load() && (m_aciOn.load() ? (newAvg() || newIq() || wantRedraw()) : m_seq != lastSeq)); });
			if (m_stop.load()) break;
			aci = m_aciOn.load();
			faThMode = m_faThOn.load();
			takeAvg = aci && newAvg();
			takeIq = aci && !takeAvg && newIq();
			redrawOnly = aci && !takeAvg && !takeIq && wantRedraw();
			if (!m_on.load() || (aci ? !(takeAvg || takeIq || redrawOnly) : m_seq == lastSeq)) continue;
			// не чаще max_fps: ждём остаток интервала, затем берём самый свежий кадр
			auto minDt = microseconds(1000000 / (std::max)(1, m_maxFps.load()));
			auto now = steady_clock::now();
			// 24.12 speed2 (2.3): Direct3D 11 - a frame of the compound / FA thread is shown at once (its rate is the acquisition rate,
			// the max_fps wait added 4 ms on average: speed_rt Steady 4.1 -> 0.2 ms); GDI and the other frames - as before
			const bool noWait = m_rendActive.load() == 1 && takeAvg;
			if (!noWait && now - lastDraw < minDt)
			{
				lk.unlock();
				std::this_thread::sleep_for(minDt - (now - lastDraw));
				continue;
			}
			map = m_map;
			if (aci)
			{
				m_redraw = false;
				if (takeAvg) lastAvgSeq = m_avgSeq.load();
				if (takeIq || (takeAvg && m_iqSeq != lastIqSeq))
				{
					iqWork.swap(m_iq);          // свежий кадр I/Q — себе; старый буфер — потоку RF
					lastIqSeq = m_iqSeq;
					iqGeom = m_iqGeom;
					iqT = m_iqT;
					haveIq = true;
				}
				beams = points = pitch = bits = 0;
			}
			else
			{
			work.swap(m_in);                // свежий кадр — себе; старый буфер — колбэку (ёмкость сохраняется)
			lastSeq = m_seq;
			beams = m_inBeams; points = m_inPoints; pitch = m_inPitch; bits = m_inBits;
			flags.swap(m_inFlags); flagsP = m_inFlagsP;   // шаг 2: флаги движения FA (F3)
			}
		}
		lastDraw = steady_clock::now();
		std::wstring why;
		frCb = 0;     // 24.12 latency: set for a picture from a compound / FA thread output (takeAvg) or a live I+Q frame
		if (aci && takeIq && !redrawOnly) { frCb = iqGeom.tCbUs; frC0 = frC1 = 0; frR0 = DispNowUs(); }
		if (aci)
		{
			// ACI-цепочка: I/Q -> 8 бит на растре reference ([nx][nz], луч-major) -> вывод ScInterp с картой растра reference
			if (takeAvg)
			{
				std::lock_guard<std::mutex> a(m_avgLock);
				if (!m_avgFresh) continue;          // already taken
				avgHeld.swap(m_avgL); m_avgFresh = false;
				avgGeom = m_avgGeom; avgT = m_avgT; avgPub = m_avgPub;
				frCb = m_avgGeom.tCbUs; frC0 = m_avgCalc0; frC1 = m_avgCalc1; frR0 = DispNowUs();     // 24.12 latency
				haveAvg = true;
				gateHeldOn = m_avgGateOn; if (gateHeldOn) gateHeld = m_avgGate;   // 21.12 show_motion
				faMotHeldOn = m_avgFaMotOn; if (faMotHeldOn) faMotHeld.swap(m_avgFaMot);   // 24.12c F3 of the adaptive FA
			}
			const bool frozen = m_frozen.load();
			if (frozen != wasFrozen) { cineN = 0; wasFrozen = frozen; }
			// 15.12c: frozen - a new I/Q frame later than 200 ms after Freeze = Cine -> shown alone, without averaging
			const bool lateFrame = takeIq && frozen && iqT > m_frozenAtUs.load() + 200000;
			if (faThMode && takeIq && !lateFrame) continue;     // 15.12d: live I+Q frame - its averaged L comes from the FA thread
			if (lateFrame) cineN++;
			// 15.12c/d: a change while frozen -> recompute: after averaged live frames (before_lcc) - from the stored averaged L
			// (nothing averaged anew); after Cine frames or without FA before_lcc - the last I/Q frame alone
			const bool fromAvg = redrawOnly && cineN == 0 && lastLiveFromAvg && haveAvg && avgHeld.size() == (size_t)avgGeom.samples * avgGeom.beams;
			const bool useL = takeAvg || fromAvg;
			const AciIqGeom curG = useL ? avgGeom : iqGeom;
			AciParams p; int thr; AciFaParams fap;
			{
				std::lock_guard<std::mutex> g(m_aciLock);
				p = m_aciP; thr = m_aciThreads; fap = m_aciFaP;
				// 24.12 speed2: with the compound the chain (LCC, raster) runs on the compound threads too if they are more (the result does
				// not depend on the split: every row / column is computed whole by one thread); speed_rt Steady draw 12.9 -> 8.5 ms (4 -> 8)
				if (m_compActive.load() && m_compThreads > thr) thr = m_compThreads;
				if (chainVer != m_aciProfVer) { chain.SetProfiles(m_aciCal, m_aciTgt); chain.SetNoise(m_aciNoise); chainVer = m_aciProfVer; }
			}
			chain.SetThreads(thr);
			AciInput in;
			in.L = curG.samples; in.R = curG.beams; in.dzMm = curG.dzMm; in.dxMm = curG.dxMm; in.z0Mm = curG.z0Mm;
			if (useL) in.Lsrc = avgHeld.data();
			else { in.I = (const int16_t*)iqWork.data() + 2; in.Q = (const int16_t*)iqWork.data() + 3; in.beamStride = iqGeom.pitchBytes / 2; in.sampleStride = 2; }
			int nz = 0, nx = 0;
			bool eok = false;
			const bool single = redrawOnly || lateFrame;
			if (!useL && (iqWork.size() < (size_t)iqGeom.pitchBytes * iqGeom.beams || iqGeom.beams < 2)) why = L"ACI: I/Q frame shorter than declared";
			else if (useL && (avgHeld.size() != (size_t)curG.samples * curG.beams || curG.beams < 2)) why = L"ACI: averaged frame has a wrong size";
			else
			{
				if (takeAvg)
				{
					// 15.12d A2: averaged L from the FA thread -> LCC -> x -> gray (no averaging here).
					// 18.12: the FA thread runs for the compound only (FA off or after_gray): FA after_gray is applied here
					AciFa* fag = nullptr;
					if (fap.mode != ACI_FA_OFF && fap.order == ACI_FA_AFTER_GRAY && !frozen)
					{
						if (fap != aciFa.Params()) aciFa.SetParams(fap);
						if (m_faReset.exchange(false) || curG != faGeom) { aciFa.Reset(); faGeom = curG; }
						fag = &aciFa;
					}
					eok = chain.Render(in, p, aciRM, nz, nx, &work, &why, fag, avgT);
					lastLiveFromAvg = true;
				}
				else if (!single)
				{
					// live I+Q frame without the FA thread: FA after_gray here (mode / order / reset applied only to live frames)
					if (fap != aciFa.Params()) aciFa.SetParams(fap);
					if ((!frozen && m_faReset.exchange(false)) || iqGeom != faGeom) { aciFa.Reset(); faGeom = iqGeom; }
					eok = chain.Render(in, p, aciRM, nz, nx, &work, &why, &aciFa, iqT);
					lastLiveFromAvg = false;
				}
				else eok = chain.Render(in, p, aciRM, nz, nx, &work, &why, nullptr, iqT);
				std::lock_guard<std::mutex> g(m_aciLock);
				m_aciSt.single = single && !fromAvg;
				m_aciSt.fromAvg = fromAvg;
				m_aciSt.cineFrames = cineN;
				if (fromAvg) { m_aciSt.avgMode = avgPub.mode; m_aciSt.avgFrames = avgPub.frames; }
				if (redrawOnly && eok) m_aciSt.recomputed++;
				if (eok)
				{
					m_shot.rm = aciRM; m_shot.nz = nz; m_shot.nx = nx; m_shot.p = p; m_shot.fromAvg = fromAvg; m_shot.redraw = redrawOnly; m_shot.seq++;
					if (fromAvg) { m_shot.avgL = avgHeld; m_shot.L = in.L; m_shot.R = in.R; }     // only on recompute while frozen (rare)
				}
			}
			if (eok)
			{
				const double dzO = chain.OutDzMm(), dxO = chain.OutDxMm();
				if (!map || !map->Valid()) { why = L"ACI: ScInterp output map not built yet"; eok = false; }
				else if (!aciMap || aciMapNat != map || emNz != nz || emNx != nx || emDz != dzO || emDx != dxO || emG != curG)
				{
					aciMap = BuildAciMap(*map, nz, nx, dzO, dxO, curG, &emNote);
					aciMapNat = map; emNz = nz; emNx = nx; emDz = dzO; emDx = dxO; emG = curG;
					ScLog(L"ACI: raster map %dx%d (step %.4f mm in depth, %.4f mm across beams) onto output %dx%d: %s", nz, nx, dzO, dxO, map->width, map->height, emNote.c_str());
				}
				if (eok && aciMap)
				{
					map = aciMap;
					beams = nx; points = nz; pitch = nz; bits = 8;
					// 21.12 show_motion: blocks with m > 0.5 of the compound motion gate -> flags [nx][nz] on the reference raster
					// (raster point iz, ix = I/Q sample iz * dzO / dz, beam ix * dxO / dx; nearest block)
					if (useL && gateHeldOn && gateHeld.Valid() && gateHeld.S == curG.samples && gateHeld.B == curG.beams && curG.dzMm > 0 && curG.dxMm > 0)
					{
						const double fz = dzO / curG.dzMm, fx = dxO / curG.dxMm;
						std::vector<int> kz(nz), qx(nx);
						for (int iz = 0; iz < nz; iz++)
						{
							const int i = (std::min)(curG.samples - 1, (std::max)(0, (int)std::lround(iz * fz)));
							int k = (int)(std::upper_bound(gateHeld.ez.begin(), gateHeld.ez.end(), i) - gateHeld.ez.begin()) - 1;
							kz[iz] = (std::min)(gateHeld.nbz - 1, (std::max)(0, k));
						}
						for (int ix = 0; ix < nx; ix++)
						{
							const int j = (std::min)(curG.beams - 1, (std::max)(0, (int)std::lround(ix * fx)));
							int q = (int)(std::upper_bound(gateHeld.ex.begin(), gateHeld.ex.end(), j) - gateHeld.ex.begin()) - 1;
							qx[ix] = (std::min)(gateHeld.nbx - 1, (std::max)(0, q));
						}
						flags.assign((size_t)nx * nz, 0);
						for (int ix = 0; ix < nx; ix++)
							for (int iz = 0; iz < nz; iz++)
								flags[(size_t)ix * nz + iz] = gateHeld.M[(size_t)kz[iz] * gateHeld.nbx + qx[ix]] > 0.5f ? 1 : 0;
						flagsP = nz; flagKind = 1;
					}
					// 24.12c (TASK_artus_studio_fa_single.md, item 4): F3 motion map of the adaptive FA in the ACI chain (red, as the
					// native FA): before LCC - flags [L][R] of the averaged L, nearest I+Q sample of every raster point; after gray -
					// flags of the FA of this thread, already [nx][nz]. The show_motion map of the compound gate has priority.
					else if (m_motionMap.load() && fap.mode == ACI_FA_ADAPTIVE && !single)
					{
						if (useL && faMotHeldOn && faMotHeld.size() == (size_t)curG.samples * curG.beams && curG.dzMm > 0 && curG.dxMm > 0 && fap.order == ACI_FA_BEFORE_LCC)
						{
							const double fz = dzO / curG.dzMm, fx = dxO / curG.dxMm;
							std::vector<int> kz(nz), qx(nx);
							for (int iz = 0; iz < nz; iz++) kz[iz] = (std::min)(curG.samples - 1, (std::max)(0, (int)std::lround(iz * fz)));
							for (int ix = 0; ix < nx; ix++) qx[ix] = (std::min)(curG.beams - 1, (std::max)(0, (int)std::lround(ix * fx)));
							flags.assign((size_t)nx * nz, 0);
							for (int ix = 0; ix < nx; ix++)
								for (int iz = 0; iz < nz; iz++)
									flags[(size_t)ix * nz + iz] = faMotHeld[(size_t)kz[iz] * curG.beams + qx[ix]];
							flagsP = nz; flagKind = 0;
						}
						else if (fap.order == ACI_FA_AFTER_GRAY && aciFa.Params().mode == ACI_FA_ADAPTIVE && aciFa.Frames() > 0 && aciFa.AdMotion().size() == (size_t)nx * nz)
						{
							flags = aciFa.AdMotion();
							flagsP = nz; flagKind = 0;
						}
					}
				}
				else if (eok) { why = L"ACI: raster map not built - " + emNote; eok = false; }
			}
			{
				std::lock_guard<std::mutex> g(m_aciLock);
				if (eok)
				{
					const double ms = chain.LastMs();
					m_aciSt.frames++;
					for (int s = 0; s < 2; s++) { m_aciSum[s] += ms; m_aciCnt[s]++; if (ms > m_aciMax[s]) m_aciMax[s] = ms; }
					const double lm = chain.LastLccMs();
					for (int s = 0; s < 2; s++) { m_lccSum[s] += lm; if (lm > m_lccMax[s]) m_lccMax[s] = lm; }
					m_aciSt.lccWz = chain.LccWz(); m_aciSt.lccWx = chain.LccWx();
					m_aciSt.nrMs = chain.LastNrMs(); m_aciSt.nrApplied = p.nrPct > 0 && chain.HasNoise();     // 25.12 Noise reduction
					const double fm = chain.LastFaMs();
					for (int s = 0; s < 2; s++) { m_efaSum[s] += fm; if (fm > m_efaMax[s]) m_efaMax[s] = fm; }
					if (takeAvg && avgPub.mode == ACI_FA_OFF && fap.mode != ACI_FA_OFF && fap.order == ACI_FA_AFTER_GRAY)
					{	// 18.12: compound + FA after_gray (in this thread)
						m_aciSt.faMode = aciFa.Params().mode; m_aciSt.faOrder = ACI_FA_AFTER_GRAY; m_aciSt.faFrames = aciFa.Frames();
						m_aciSt.faDtMs = aciFa.LastDtMs(); m_aciSt.faAlpha = aciFa.LastAlpha();
						if (aciFa.Params().mode == ACI_FA_ADAPTIVE) { const FaStats as = aciFa.AdStats(); m_aciSt.faKLo = as.kLo; m_aciSt.faKHi = as.kHi; m_aciSt.faMotionPct = as.motionPct; }
						else { m_aciSt.faKLo = m_aciSt.faKHi = aciFa.LastAlpha(); m_aciSt.faMotionPct = -1; }
					}
					else if (takeAvg)
					{
						// 15.12d: state of the FA thread for the frame shown
						m_aciSt.faMode = avgPub.mode; m_aciSt.faOrder = ACI_FA_BEFORE_LCC; m_aciSt.faFrames = avgPub.frames;
						m_aciSt.faDtMs = avgPub.dtMs; m_aciSt.faAlpha = avgPub.alpha; m_aciSt.faKLo = avgPub.kLo; m_aciSt.faKHi = avgPub.kHi; m_aciSt.faMotionPct = avgPub.motionPct;
					}
					else if (!fromAvg)
					{
						m_aciSt.faMode = m_aciSt.single ? 0 : aciFa.Params().mode;
						m_aciSt.faOrder = aciFa.Params().order;
						m_aciSt.faFrames = m_aciSt.single ? 0 : aciFa.Frames();
						m_aciSt.faDtMs = aciFa.LastDtMs(); m_aciSt.faAlpha = aciFa.LastAlpha();
						if (aciFa.Params().mode == ACI_FA_ADAPTIVE) { const FaStats as = aciFa.AdStats(); m_aciSt.faKLo = as.kLo; m_aciSt.faKHi = as.kHi; m_aciSt.faMotionPct = m_aciSt.single ? -1 : as.motionPct; }
						else { m_aciSt.faKLo = m_aciSt.faKHi = aciFa.LastAlpha(); m_aciSt.faMotionPct = -1; }
					}
					m_aciSt.nz = nz; m_aciSt.nx = nx; m_aciSt.outDz = chain.OutDzMm(); m_aciSt.outDx = chain.OutDxMm(); m_aciSt.g = curG;
					m_aciSt.mapNote = emNote;
					m_aciSt.problem.clear();
				}
				else m_aciSt.problem = why;
			}
			if (!eok)
			{
				std::lock_guard<std::mutex> g(m_cntLock);
				m_cnt.skipped++; m_problem = why;
				continue;
			}
		}
		if (!map || !map->Valid()) why = L"карта вывода ScInterp ещё не построена";
		else if (bits != 8) why = L"input не 8 бит";
		else if (map->beams != beams || map->points != points || map->pitch != pitch) why = L"формат input сменился, карта ещё старая";
		bool ok = false;
		long long tr = 0, tb = 0;
		// 24.12 speed2 (2.3): Direct3D 11 stretches on the GPU (no RenderK here); frames with the motion tint (F3 / show_motion) - GDI
		const bool flagsOn = why.empty() && !flags.empty() && flagsP == map->points && (int)flags.size() >= map->beams * map->points;
		bool useD3d = d3d && why.empty() && !flagsOn;
		const bool d3dCheck = useD3d && m_rendCheckOn.load();
		bool drewD3d = false;
		if (why.empty() && (!useD3d || d3dCheck))
		{
			long long t0 = DispNowUs();
			ok = RenderFrame(work, *map, rb, m_kernel.load(), &why);
			tr = DispNowUs() - t0;
		}
		else if (useD3d) ok = true;
		if (ok)
		{
			{
				// BUGS п.1/п.3 (26.11): рисование (GetDC/SetDIBitsToDevice) — БЕЗ замка m_outLock, из буферов этого потока;
				// под замком только обмен буферов. Раньше поток держал m_outLock во время GDI-вызова, а главный поток в WM_PAINT
				// этого же окна ждал m_outLock — возможное встречное ожидание.
				const int W = map->width, H = map->height;
				// ArtUs Studio шаг 2, F3: карта движения — места с m > T подсвечены красным ~30 % (ближайший луч/точка по карте)
				bool use32 = false;
				if (!flags.empty() && flagsP == map->points && (int)flags.size() >= map->beams * map->points)
				{
					const int so = (W + 3) & ~3;
					o32.resize((size_t)W * H);
					for (int y = 0; y < H; y++)
					{
						const int yy = map->flipY ? H - 1 - y : y;
						const float v = map->v[y];
						const int pv = v >= 0 ? (std::min)((int)(v + 0.5f), map->points - 1) : -1;
						const BYTE* srow = rb.data() + (size_t)yy * so;
						DWORD* drow = o32.data() + (size_t)yy * W;
						for (int x = 0; x < W; x++)
						{
							const DWORD gv = srow[x];
							DWORD px = gv | (gv << 8) | (gv << 16);
							const float u = map->u[x];
							if (pv >= 0 && u >= 0)
							{
								const int pb = (std::min)((int)(u + 0.5f), map->beams - 1);
								if (flags[(size_t)pb * map->points + pv])
								{
									if (flagKind == 1)
									{	// 21.12 show_motion: light amber ~20 % (compound motion gate, m > 0.5)
										const DWORD r = (gv * 205 + 255 * 51) >> 8, gg = (gv * 205 + 190 * 51) >> 8, bb = (gv * 205) >> 8;
										px = (r << 16) | (gg << 8) | bb;
									}
									else
									{
										const DWORD r = (gv * 179 + 255 * 77) >> 8, gg = (gv * 179) >> 8;
										px = (r << 16) | (gg << 8) | gg;
									}
								}
							}
							drow[x] = px;
						}
					}
					use32 = true;
				}
				long long t1 = DispNowUs();
				if (m_palVer.load() != palVer) { std::lock_guard<std::mutex> pl(m_palLock); bmiT = m_bmi; palVer = m_palVer.load(); }   // 15.12b tint
				if (useD3d)
				{	// 24.12 speed2 (2.3): texture -> shader stretch (the kernel of RenderK) -> palette -> banner by GDI -> Present(0)
					std::wstring e;
					if (d3d->Draw(work, map, (int)m_kernel.load(), bmiT.pal, d3dGdi, d3dCheck ? &d3dRb : nullptr, &e)) drewD3d = true;
					else
					{
						d3d.reset(); d3dFailed = true; m_renderer = 0; m_rendActive = 0;
						rendMsg(L"ERROR: Direct3D 11 output failed (" + e + L") - GDI output used", true);
						useD3d = false;
						std::wstring w2;
						if (!d3dCheck && !RenderFrame(work, *map, rb, m_kernel.load(), &w2)) { ok = false; why = w2; }
					}
					if (drewD3d && d3dCheck && rb.size() >= (size_t)((W + 3) & ~3) * H && d3dRb.size() >= (size_t)W * H)
					{	// test (speed_rt): the GPU picture against RenderK + the palette, per colour channel
						const int so = (W + 3) & ~3;
						long long px = 0, d1 = 0, dm = 0;
						for (int y = 0; y < H; y++)
							for (int x = 0; x < W; x++)
							{
								const RGBQUAD& c = bmiT.pal[rb[(size_t)y * so + x]];
								const uint32_t g = d3dRb[(size_t)y * W + x];
								const int db = abs((int)(g & 255) - c.rgbBlue), dg = abs((int)((g >> 8) & 255) - c.rgbGreen), dr = abs((int)((g >> 16) & 255) - c.rgbRed);
								const int dd = (std::max)(db, (std::max)(dg, dr));
								px++; if (dd > 1) d1++; if (dd > dm) dm = dd;
							}
						std::lock_guard<std::mutex> g(m_rendLock);
						m_rendCheck.frames++; m_rendCheck.pixels += px; m_rendCheck.diff1 += d1; if (dm > m_rendCheck.diffMax) m_rendCheck.diffMax = dm;
					}
				}
				if (ok && !drewD3d)
				{
					HDC dc = m_hWnd ? ::GetDC(m_hWnd) : NULL;
					if (dc) { BlitBuf(dc, rb.data(), use32 ? o32.data() : nullptr, W, H, bmiT); DrawBanner(dc, W, H); ::ReleaseDC(m_hWnd, dc); }
				}
				tb = DispNowUs() - t1;
				if (ok && aci && frCb > 0)
				{	// 24.12 (TASK_artus_studio_tracking_latency.md, 3.1): shown now; picture age of the previous one = now - its arrival
					const long long tShow = t1 + tb;
					std::lock_guard<std::mutex> lc(m_cntLock);
					for (LatAcc& a : m_lat)
					{
						if (a.lat.size() > 20000) continue;
						a.lat.push_back((tShow - frCb) / 1000.0);
						if (prevCb > 0 && prevCb < frCb) a.age.push_back((tShow - prevCb) / 1000.0);
						if (frC0 > 0) { a.q.push_back((frC0 - frCb) / 1000.0); a.comp.push_back((frC1 - frC0) / 1000.0); a.wait.push_back((frR0 - frC1) / 1000.0); }
						a.draw.push_back((tShow - frR0) / 1000.0);
					}
					prevCb = frCb;
				}
				if (!ok || (drewD3d && !d3dCheck)) goto drawn;     // 24.12 speed2: Direct3D picture - no CPU buffer for WM_PAINT (the output thread repaints)
				{
				std::lock_guard<std::mutex> g(m_outLock);   // только обмен буферов — для WM_PAINT главного потока
				m_out.swap(rb);
				if (use32) m_out32.swap(o32);
				m_out32On = use32;
				m_outW = W; m_outH = H;
				}
			}
		}
	drawn:
		std::lock_guard<std::mutex> g(m_cntLock);
		if (ok)
		{
			m_cnt.drawn++; m_cnt.renderSumUs += tr; m_cnt.renderCnt++; m_cnt.blitSumUs += tb;
			for (auto& mx : m_renderMax) if (tr > mx) mx = tr;
			m_problem.clear();
		}
		else { m_cnt.skipped++; m_problem = why; }
	}
}

// d8 — 8 бит (строка (w+3)&~3), d32 — 32 бит (если не NULL, рисуется он); bmi — палитра 8 бит (копия вызывающего потока)
void ScOwnDisplay::BlitBuf(HDC dc, const BYTE* d8, const DWORD* d32, int w, int h, PalBmi& bmi)
{
	if (w <= 0 || h <= 0) return;
	if (d32)
	{
		BITMAPINFOHEADER b32{};
		b32.biSize = sizeof(BITMAPINFOHEADER); b32.biWidth = w; b32.biHeight = -h; b32.biPlanes = 1; b32.biBitCount = 32; b32.biCompression = BI_RGB;
		::SetDIBitsToDevice(dc, 0, 0, w, h, 0, 0, 0, h, d32, (BITMAPINFO*)&b32, DIB_RGB_COLORS);
		return;
	}
	if (!d8) return;
	bmi.h.biWidth = w;
	bmi.h.biHeight = -h;                        // сверху вниз
	::SetDIBitsToDevice(dc, 0, 0, w, h, 0, 0, 0, h, d8, (BITMAPINFO*)&bmi, DIB_RGB_COLORS);
}

void ScOwnDisplay::Blit(HDC dc)                 // главный поток, под m_outLock (WM_PAINT)
{
	if (m_out.empty() || m_outW <= 0 || m_outH <= 0) return;
	const bool use32 = m_out32On && m_out32.size() >= (size_t)m_outW * m_outH;
	BlitBuf(dc, m_out.data(), use32 ? m_out32.data() : nullptr, m_outW, m_outH, m_bmi);
}

// 24.12 (TASK_artus_studio_speed2.md, 2.3)
bool ScOwnDisplay::TakeRendererMsg(std::wstring& msg, bool& error)
{
	std::lock_guard<std::mutex> g(m_rendLock);
	if (!m_rendMsgNew) return false;
	msg = m_rendMsg; error = m_rendMsgErr; m_rendMsgNew = false;
	return true;
}

ScOwnDisplay::RendCheck ScOwnDisplay::GetRendererCheck()
{
	std::lock_guard<std::mutex> g(m_rendLock);
	return m_rendCheck;
}

void ScOwnDisplay::OnPaint()
{
	CPaintDC pdc(this);
	if (m_rendActive.load() == 1)
	{	// 24.12 speed2: Direct3D 11 - the output thread presents the last picture again (no D3D call on the main thread)
		m_d3dRepaint = true;
		m_cv.notify_all();
		return;
	}
	std::lock_guard<std::mutex> g(m_outLock);
	if (m_out.empty())
	{
		CRect rc; GetClientRect(&rc);
		pdc.FillSolidRect(rc, RGB(0, 0, 0));
		pdc.SetTextColor(RGB(220, 220, 220)); pdc.SetBkMode(TRANSPARENT);
		pdc.TextOut(10, 10, L"Вывод ScInterp (F4): ждём кадр…");
		return;
	}
	Blit(pdc.GetSafeHdc());
	DrawBanner(pdc.GetSafeHdc(), m_outW, m_outH);
}

// 15.12: banner (e.g. "LCC ON" / "LCC OFF" after F12) - large text in the image for a given time
void ScOwnDisplay::SetBanner(const std::wstring& text, int ms)
{
	{
		std::lock_guard<std::mutex> g(m_bannerLock);
		m_banner = text;
		m_bannerUntil = GetTickCount64() + (unsigned long long)(std::max)(ms, 0);
	}
	if (m_hWnd) ::InvalidateRect(m_hWnd, NULL, FALSE);    // also visible when frozen
	m_cv.notify_all();
}

// 24.12c (TASK_artus_studio_fa_single.md, item 7): small gray note in the lower left corner of the image (the message line of the
// main window is not visible); no large text over the picture
void ScOwnDisplay::SetCornerNote(const std::wstring& text, int ms)
{
	{
		std::lock_guard<std::mutex> g(m_bannerLock);
		m_corner = text;
		m_cornerUntil = GetTickCount64() + (unsigned long long)(std::max)(ms, 0);
	}
	if (m_hWnd) ::InvalidateRect(m_hWnd, NULL, FALSE);
	m_cv.notify_all();
}

void ScOwnDisplay::SetStripOverlay(bool on, double x1Mm, double x2Mm, const std::wstring& text, COLORREF color)
{
	// window columns found here (caller's thread, no lock held) - DrawBanner runs under m_outLock and must not take m_inLock
	const int p1 = on ? StripPixel(x1Mm) : -1, p2 = on ? StripPixel(x2Mm) : -1;
	{
		std::lock_guard<std::mutex> g(m_bannerLock);
		m_stripOn = on; m_stripX1 = p1; m_stripX2 = p2; m_stripText = text; m_stripColor = color;
	}
	if (m_hWnd) ::InvalidateRect(m_hWnd, NULL, FALSE);
	m_cv.notify_all();
}

int ScOwnDisplay::StripPixel(double xMm)
{
	std::shared_ptr<ScMap> map;
	{ std::lock_guard<std::mutex> g(m_inLock); map = m_map; }
	if (!map || map->lineXmm.size() < 2 || map->u.empty()) return -1;
	const auto& lx = map->lineXmm;
	int best = -1; double bd = 1e9;
	for (int x = 0; x < (int)map->u.size(); x++)
	{
		const float u = map->u[x];
		if (u < 0) continue;
		const int i0 = (std::min)((int)u, (int)lx.size() - 2);
		const double xm = lx[i0] + (u - i0) * (lx[i0 + 1] - lx[i0]);
		const double d = std::fabs(xm - xMm);
		if (d < bd) { bd = d; best = x; }
	}
	return bd < 1.0 ? best : -1;
}

void ScOwnDisplay::DrawBanner(HDC dc, int w, int h)
{
	std::wstring t, ct;
	bool so = false; double sx1 = 0, sx2 = 0; std::wstring st; COLORREF sc = 0;
	{
		std::lock_guard<std::mutex> g(m_bannerLock);
		if (GetTickCount64() < m_bannerUntil) t = m_banner;
		if (GetTickCount64() < m_cornerUntil) ct = m_corner;
		so = m_stripOn; sx1 = m_stripX1; sx2 = m_stripX2; st = m_stripText; sc = m_stripColor;
	}
	if (so && dc && w > 0 && h > 0)
	{
		// 18.12d: strip lines (dashed, the verdict colour) and the verdict text at the bottom
		const int p1 = (int)sx1, p2 = (int)sx2;     // window columns (SetStripOverlay)
		HPEN pen = ::CreatePen(PS_DASH, 1, sc);
		HGDIOBJ op = ::SelectObject(dc, pen);
		::SetBkMode(dc, TRANSPARENT);
		for (int p : { p1, p2 }) if (p >= 0) { ::MoveToEx(dc, p, 0, NULL); ::LineTo(dc, p, h); }
		::SelectObject(dc, op); ::DeleteObject(pen);
		if (!st.empty())
		{
			const int fh = (std::max)(14, (std::min)(h / 30, 22));
			HFONT f = ::CreateFontW(-fh, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			                        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
			HGDIOBJ of = ::SelectObject(dc, f);
			SIZE sz{}; ::GetTextExtentPoint32W(dc, st.c_str(), (int)st.size(), &sz);
			const int x = (std::max)(4, (int)((w - sz.cx) / 2)), y = (int)(h - sz.cy - fh / 2);
			RECT bg{ x - 6, y - 3, x + sz.cx + 6, y + sz.cy + 3 };
			HBRUSH br = ::CreateSolidBrush(RGB(0, 0, 0)); ::FillRect(dc, &bg, br); ::DeleteObject(br);
			::SetTextColor(dc, sc);
			::TextOutW(dc, x, y, st.c_str(), (int)st.size());
			::SelectObject(dc, of); ::DeleteObject(f);
		}
	}
	if (!ct.empty() && dc && w > 0 && h > 0)
	{	// 24.12c: corner note - small gray text, no background box
		const int fh = (std::max)(12, (std::min)(h / 45, 16));
		HFONT f = ::CreateFontW(-fh, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
		                        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
		HGDIOBJ of = ::SelectObject(dc, f);
		::SetBkMode(dc, TRANSPARENT);
		::SetTextColor(dc, RGB(150, 150, 150));
		SIZE sz{}; ::GetTextExtentPoint32W(dc, ct.c_str(), (int)ct.size(), &sz);
		::TextOutW(dc, fh / 2, h - sz.cy - fh / 2, ct.c_str(), (int)ct.size());
		::SelectObject(dc, of); ::DeleteObject(f);
	}
	if (t.empty() || !dc || w <= 0 || h <= 0) return;
	const int fh = (std::max)(24, (std::min)(h / 8, w / 6));
	HFONT f = ::CreateFontW(-fh, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
	                        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
	HGDIOBJ of = ::SelectObject(dc, f);
	SIZE sz{}; ::GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz);
	const int x = (w - sz.cx) / 2, y = h / 6;
	RECT bg{ x - fh / 3, y - fh / 8, x + sz.cx + fh / 3, y + sz.cy + fh / 8 };
	HBRUSH br = ::CreateSolidBrush(RGB(0, 0, 0));
	::FillRect(dc, &bg, br); ::DeleteObject(br);
	::SetBkMode(dc, TRANSPARENT);
	::SetTextColor(dc, RGB(255, 210, 0));
	::TextOutW(dc, x, y, t.c_str(), (int)t.size());
	::SelectObject(dc, of); ::DeleteObject(f);
}

// сторож (BUGS п.3): попытка взять каждый замок без ожидания — «занят» значит кто-то держит его прямо сейчас
static const wchar_t* ScProbeOne(std::mutex& m) { if (!m.try_lock()) return L"ЗАНЯТ"; m.unlock(); return L"свободен"; }
std::wstring ScOwnDisplay::ProbeLocks()
{
	std::wstring s = L"  вывод ScInterp: m_faLock "; s += ScProbeOne(m_faLock);
	s += L", m_inLock "; s += ScProbeOne(m_inLock);
	s += L", m_outLock "; s += ScProbeOne(m_outLock);
	s += L", m_cntLock "; s += ScProbeOne(m_cntLock);
	s += m_threadDone.load() ? L"; поток вывода завершён\r\n" : L"; поток вывода работает\r\n";
	return s;
}

// =================================================================================================
// ACI-цепочка (11.12): приём I/Q, параметры, карта растра reference, калибровка
// =================================================================================================
static unsigned long long EdNowTick() { return GetTickCount64(); }

void ScOwnDisplay::SetAci(bool on)
{
	if (on != m_aciOn.load()) m_faReset = true;     // 15.12b: ACI chain on/off -> averaging anew
	if (on && !m_aciOn.load())
	{
		std::lock_guard<std::mutex> g(m_aciLock);
		m_aciSt = AciStatus();
		for (int s = 0; s < 2; s++) { m_aciSum[s] = 0; m_aciMax[s] = 0; m_aciCnt[s] = 0; }
	}
	m_aciOn = on;
	UpdateFaThOn();
	m_cv.notify_all();
}

// 15.12d A2: frame averaging before_lcc on every I+Q frame (acquisition rate), in its own thread.
// L = 20 lg(|I+jQ| + floor) (AciChain::LevelL, the same code as Render) -> AciFa::ProcessL -> m_avgL for the output thread.
// dt = actual interval between I+Q frames (arrival time in OnIqFrame). Frozen: frames later than 200 ms after Freeze (Cine)
// are not averaged; reset (Run after Freeze, acquisition change) is taken only when not frozen.
void ScOwnDisplay::FaThreadProc()
{
	using namespace std::chrono;
	AciChain lev;
	AciFa fa;
	AciIqGeom faGeom;
	std::vector<float> x, keep;
	AciCompound comp;                       // 18.12: rolling compound (state lives in this thread)
	bool compWas = false;
	AciGateMap gmap; bool gmapOn = false;   // 21.12 motion gate: block map of the frame given to the output thread (show_motion)
	std::vector<double> gnz, gnv;           // 21.12: noise profile for the gate
	// 22.12b compound rules (TASK_artus_studio_compound_rules.md): row offsets of the native subframe rows, z = z0 + i dz
	// (compound_rules.py row_offsets): offX = -P_use + T (P_use = P_cal with the noise floor, as the ACI chain), offG = offX + (G - G_REF) + TGC
	std::vector<double> rOffX, rOffG; int rS = -1; double rDz = 0, rZ0 = 0; int rVer = -1; AciParams rP; bool rPOk = false;
	AciProfile rCal, rTgt;
	int qLen = 0;                           // 22.12e: queue length when the subframe was taken
	// 25.12 (TASK_artus_studio_noise.md, item 5): subframe rate (mean interval), Intake time per subframe, thinning of Tracking
	long long trkSet = 0; double trkDtUs = 0, trkInMs = 0; bool trkThin = false; int trkEvery = 1, trkMode = 0;
	// 24.12 (TASK_artus_studio_tracking_latency.md, 4.6): Intake here (every subframe), Output in its own thread (coTh) from the
	// freshest state: the state after an Intake goes to the stage (ready queue of 1: a newer state replaces the one not taken yet -
	// output skipped); the output thread finishes the current output, then takes the stage. Publishing of L (FA, m_avgL) - under pubM.
	AciCompound compStage, compOut;
	std::mutex stM, pubM; std::condition_variable stCv;
	bool stFresh = false, coStop = false;
	struct CoMeta { AciIqGeom g; long long tUs = 0, t0 = 0; bool late = false; AciFaParams fap; int thr = 4, cthr = 4; AciCompParams cp; double fHz = 0; bool hold = false; };
	CoMeta stMeta;
	auto publish = [&](std::vector<float>& xl, const AciIqGeom& og, long long tUs, bool late, const AciFaParams& fp, long long t0, long long t1, bool compUsed, int axAvg,
		const AciGateMap* gm)
	{	// caller holds pubM
		const bool faOn = fp.mode != ACI_FA_OFF && fp.order == ACI_FA_BEFORE_LCC;
		const bool tap = (bool)m_faTap && faOn;
		if (tap) keep = xl;
		if (faOn && !late)
		{
			if (og != faGeom) { fa.Reset(); faGeom = og; }
			fa.ProcessL(xl.data(), og.samples, og.beams, og.dzMm, og.dxMm, tUs);
		}
		const double levMs = (t1 - t0) / 1000.0, faMs = faOn && !late ? fa.LastMs() : 0.0;
		if (tap) m_faTap(keep, xl, og, tUs);
		{
			std::lock_guard<std::mutex> a(m_avgLock);
			m_avgL.swap(xl);
			m_avgGeom = og; m_avgT = tUs; m_avgFresh = true;
			m_avgCalc0 = t0; m_avgCalc1 = DispNowUs();     // 24.12 latency: computation of this L (intake start of its newest subframe .. now)
			m_compPub.axialAvg = axAvg; m_compPub.outRows = og.samples;
			m_avgGateOn = gm != nullptr && compUsed;   // 21.12 show_motion: block map of this frame
			if (m_avgGateOn) m_avgGate = *gm;
			m_avgPub.mode = faOn ? fa.Params().mode : ACI_FA_OFF; m_avgPub.frames = faOn ? fa.Frames() : 0; m_avgPub.dtMs = fa.LastDtMs(); m_avgPub.alpha = fa.LastAlpha();
			if (fa.Params().mode == ACI_FA_ADAPTIVE) { const FaStats as = fa.AdStats(); m_avgPub.kLo = as.kLo; m_avgPub.kHi = as.kHi; m_avgPub.motionPct = faOn ? as.motionPct : -1; }
			else { m_avgPub.kLo = m_avgPub.kHi = fa.LastAlpha(); m_avgPub.motionPct = -1; }
			// 24.12c (TASK_artus_studio_fa_single.md, item 4): motion map (F3) of the adaptive FA before LCC - flags of this L
			m_avgFaMotOn = faOn && !late && fa.Params().mode == ACI_FA_ADAPTIVE && m_motionMap.load() && fa.AdMotion().size() == (size_t)og.samples * og.beams;
			if (m_avgFaMotOn) m_avgFaMot = fa.AdMotion();
			for (int s = 0; s < 2; s++)
			{
				m_fathSum[s] += faMs; if (faMs > m_fathMax[s]) m_fathMax[s] = faMs;
				m_levSum[s] += levMs; if (levMs > m_levMax[s]) m_levMax[s] = levMs;
				m_fathCnt[s]++;
			}
		}
		m_faThFrames++;
		{ std::lock_guard<std::mutex> g(m_inLock); m_avgSeq++; }
		m_cv.notify_all();
	};
	std::thread coTh([&]()
	{
		std::vector<float> xo; AciGateMap gm;
		while (true)
		{
			CoMeta m;
			{
				std::unique_lock<std::mutex> lk(stM);
				stCv.wait_for(lk, milliseconds(200), [&] { return coStop || stFresh; });
				if (coStop) break;
				if (!stFresh) continue;
				compOut.SetThreads(stMeta.cthr);
				compOut.CopyStateFrom(compStage);
				m = stMeta; stFresh = false;
			}
			std::wstring cwhy;
			const int r = compOut.Output(xo, nullptr, &cwhy);
			bool gOn = false;
			{
				std::lock_guard<std::mutex> a(m_avgLock);
				AciCompStatus& c = m_compPub;
				const double sp = compOut.SpanUs() / 1000.0;
				if (r == 1)
				{
					const double om = compOut.OutputMs();
					for (int s = 0; s < 3; s++)
					{
						m_coSum[s] += om; m_coCnt[s]++; if (om > m_coMax[s]) m_coMax[s] = om;
						if (m_coV[s].size() < 20000) m_coV[s].push_back(om);
						if (sp > m_spanMax[s]) m_spanMax[s] = sp;
						m_compSum[s] += compOut.LastMs(); m_compPSum[s] += compOut.LastPMs(); m_compCnt[s]++; m_compOutN[s]++; if (compOut.LastMs() > m_compMax[s]) m_compMax[s] = compOut.LastMs();
					}
					c.spanMsLast = sp;
					c.outputs = compOut.Outputs();
					c.levelOn = compOut.LevelOn(); c.offsetsOn = compOut.OffsetsOn(); c.note = compOut.CalibNote(); c.problem.clear();
					c.mcActive = compOut.McActive(); c.mcCorr = compOut.McCorr(); c.mcSpeedMmS = compOut.McSpeedMmS(); c.mcDxMm = compOut.McDxMm(); c.mcDzMm = compOut.McDzMm();
					c.mcMean = compOut.McMean(); c.cycleMs = compOut.CycleMs();
					c.z0Mm = m.g.z0Mm;
					c.mcStep = compOut.McStep(); c.mcMode = compOut.McEstimated() ? compOut.McMode() : 0; c.mcAccepted = compOut.McAccepted();     // 23.12
					c.contactLines = compOut.ContactLines(); c.contactMedDb = compOut.ContactMedianDb(); c.contactMeasured = compOut.ContactMeasured();     // 24.12c
					c.contactProfile = compOut.ContactNoiseProfile(); c.contactOk = compOut.ContactOk();
					c.mcLatObs = compOut.McLatObservable(); c.mcKx = compOut.McKx(); c.mcKz = compOut.McKz(); c.mcRun = compOut.McRun(); c.mcEngaged = compOut.McEngaged();
					if (m.cp.motionComp) { const double mm = compOut.McMs(); for (int s = 0; s < 3; s++) { m_mcSum[s] += mm; m_mcCnt[s]++; if (mm > m_mcMax[s]) m_mcMax[s] = mm; } }
					c.ruleUsed = compOut.RuleUsed(); c.centerUsed = compOut.CenterUsed(); c.ruleNote = compOut.RuleNote(); c.sdkGateMean = compOut.SdkGateMean();
					const double rm = compOut.RuleMs();
					for (int s = 0; s < 3; s++) { m_ruleSum[s] += rm; m_ruleCnt[s]++; if (rm > m_ruleMax[s]) m_ruleMax[s] = rm; }
					c.gateActive = compOut.GateActive();
					c.gateMeanLast = c.gateActive ? compOut.GateMean() : 0.0;
					m_gateHist.push_back({ m.tUs, c.gateMeanLast });
					while (!m_gateHist.empty() && (m_gateHist.size() > 2000 || m.tUs - m_gateHist.front().first > 5000000)) m_gateHist.pop_front();
					double gs = 0; for (const auto& h : m_gateHist) gs += h.second;
					c.gateMean5s = m_gateHist.empty() ? 0.0 : gs / m_gateHist.size();
				}
				else if (r < 0) c.problem = cwhy;
			}
			if (r != 1) continue;
			if (m.cp.gate && m.cp.showMotion && compOut.GateActive()) { compOut.GetGateMap(gm); gOn = gm.Valid(); }
			AciIqGeom og = m.g;
			og.samples = compOut.OutS(); og.dzMm = compOut.OutDzMm(); og.z0Mm = compOut.OutZ0Mm();
			std::lock_guard<std::mutex> pg(pubM);
			if (m_stop.load()) break;
			publish(xo, og, m.tUs, m.late, m.fap, m.t0, DispNowUs(), true, AciCompound::AxialFactor(compOut.Params()), gOn ? &gm : nullptr);
		}
	});
	while (!m_stop.load())
	{
		FaQItem it;
		{
			std::unique_lock<std::mutex> lk(m_fqLock);
			m_fqCv.wait_for(lk, milliseconds(200), [&] { return m_stop.load() || !m_fq.empty(); });
			if (m_stop.load()) break;
			if (m_fq.empty()) continue;
			qLen = (int)m_fq.size();
			it = std::move(m_fq.front());
			m_fq.pop_front();
		}
		// 22.12e: up to kCompQueue + 2 buffers kept (compound queue), 4 as before otherwise
		auto recycle = [&] { std::lock_guard<std::mutex> q(m_fqLock); if (m_fqFree.size() < (m_compActive.load() ? (size_t)kCompQueue + 2 : (size_t)4)) m_fqFree.push_back(std::move(it.buf)); };
		AciParams p; AciFaParams fap; int thr, cthr;
		{
			std::lock_guard<std::mutex> g(m_aciLock);
			p = m_aciP; fap = m_aciFaP; thr = m_aciThreads;
			cthr = m_compThreads > 0 ? m_compThreads : m_aciThreads;     // 22.12f [compound] threads (0 - as [aci] threads)
		}
		{ std::lock_guard<std::mutex> pg(pubM); fa.SetThreads(thr); }     // 22.12f: FA adaptive before_lcc split over rows (TASK_artus_studio_speed.md)
		// 18.12: the thread also runs for the compound (steered subframes arrive), with FA off or after_gray
		const bool compAct = m_compActive.load();
		const bool faOn = fap.mode != ACI_FA_OFF && fap.order == ACI_FA_BEFORE_LCC;
		if (compAct != compWas)
		{
			if (!compAct) { comp.Reset(L"compound not active (no steered subframes or compound off)"); std::lock_guard<std::mutex> sg(stM); stFresh = false; }
			compWas = compAct;
		}
		if (!m_faThOn.load() || (!faOn && !compAct)) { { std::lock_guard<std::mutex> pg(pubM); fa.Reset(); } recycle(); continue; }
		const bool frozen = m_frozen.load();
		const bool late = frozen && it.tUs > m_frozenAtUs.load() + 200000;     // Cine: shown (compound), not averaged
		if (late && !compAct) { m_faCineSkip++; recycle(); continue; }
		if (it.buf.size() < (size_t)it.g.pitchBytes * it.g.beams || it.g.beams < 2 || it.g.samples < 2) { recycle(); continue; }
		if (faOn)
		{
			std::lock_guard<std::mutex> pg(pubM);
			if (fap != fa.Params()) fa.SetParams(fap);
			if (!frozen && m_faResetTh.exchange(false)) fa.Reset();     // 24.12: the geometry check is at ProcessL (grid of the L given)
		}
		const long long t0 = DispNowUs();
		AciInput in;
		in.I = (const int16_t*)it.buf.data() + 2; in.Q = (const int16_t*)it.buf.data() + 3;
		in.beamStride = it.g.pitchBytes / 2; in.sampleStride = 2;
		in.L = it.g.samples; in.R = it.g.beams; in.dzMm = it.g.dzMm; in.dxMm = it.g.dxMm; in.z0Mm = it.g.z0Mm;
		lev.SetThreads(thr);
		bool compUsed = false;
		gmapOn = false;
		if (compAct && it.g.angleOk)
		{
			// 18.12 compound (AciCompound = C:\rx\aci_chain\compound.py): L of the compound replaces the L of this subframe
			AciCompParams cp; double fHz;
			{ std::lock_guard<std::mutex> g(m_aciLock); cp = m_compP; fHz = m_compFreq; if (gnz != m_compNoiseZ || gnv != m_compNoiseV) { gnz = m_compNoiseZ; gnv = m_compNoiseV; } }
			cp.axialAvg = p.axialAvg;     // 24.12 (TASK_artus_studio_speed2.md, 2.2): ini [aci] axial_avg - one value for the chain and the compound
			{	// 25.12 (TASK_artus_studio_noise.md, item 5): Tracking at a high subframe rate. Medium / Low give about 90 subframes/s, Intake of
				// Tracking (motion grid + shift search) takes 10-16 ms per subframe whatever the beams - the queue (16) filled up, latency 210 ms.
				// On: motion compensation, rate > 75/s and Intake x rate > 0.85; off: rate < 65/s (High 45/s and Standard about 60/s never on -
				// bit for bit as before). n = 2 while Intake x rate <= 1.6, else 3 (at most 4).
				trkDtUs = m_subDtUs.load();     // rate at arrival (OnIqFrame): the queue drops would lower a rate measured here
				if (it.g.subIndex == 0) trkSet++;
				const double rate = trkDtUs > 0 ? 1e6 / trkDtUs : 0.0, load = trkInMs * rate / 1000.0;
				const int mode = m_trkThinMode.load();
				if (!cp.motionComp || it.g.subFrames < 2 || mode == 0 || rate < 65.0) trkThin = false;
				else if (!trkThin && rate > 75.0 && load > 0.85) { trkThin = true; trkEvery = (std::min)(4, (std::max)(2, (int)std::ceil(load / 0.8))); trkMode = mode; }
				if (trkThin && trkMode == 1 && (trkSet % trkEvery) != 0)
				{	// mode 1: this set of angles is not given to the compound (whole sets: the set stays complete, dt of the estimate from the times)
					m_trkThinDropped++;
					{
						std::lock_guard<std::mutex> a(m_avgLock);
						wchar_t nb[120]; swprintf_s(nb, L"Subframe rate %.0f/s: tracking uses every %s set", rate, trkEvery == 2 ? L"second" : trkEvery == 3 ? L"third" : L"fourth");
						m_compPub.mcSetNote = nb; m_compPub.mcSetEvery = trkEvery;
					}
					recycle(); continue;
				}
				comp.SetMcEstEvery(trkThin && trkMode == 2 ? trkEvery : 1);
				{
					std::lock_guard<std::mutex> a(m_avgLock);
					if (trkThin) { wchar_t nb[120]; swprintf_s(nb, L"Subframe rate %.0f/s: tracking uses every %s set", rate, trkEvery == 2 ? L"second" : trkEvery == 3 ? L"third" : L"fourth"); m_compPub.mcSetNote = nb; m_compPub.mcSetEvery = trkEvery; }
					else { m_compPub.mcSetNote.clear(); m_compPub.mcSetEvery = 1; }
				}
			}
			comp.SetThreads(cthr);
			comp.Configure(cp, fHz, (float)p.c.levelFloor, (p.lcc.on && p.lcc.iqBias) ? 0.5f : 0.0f);
			comp.SetNoise(gnz, gnv);            // 21.12 motion gate (no change - nothing done)
			AciCompSub cs;
			cs.I = in.I; cs.Q = in.Q; cs.beamStride = in.beamStride; cs.sampleStride = in.sampleStride; cs.S = in.L; cs.B = in.R;
			cs.dzMm = it.g.dzMm; cs.x0Mm = it.g.x0Mm; cs.xStepMm = it.g.xStepMm != 0 ? it.g.xStepMm : it.g.dxMm; cs.z0Mm = it.g.z0Mm; cs.angleRad = it.g.angleRad;
			if (it.g.beamX && (int)it.g.beamX->size() == in.R) cs.beamX = it.g.beamX->data();
			if (cp.rule != ACI_RULE_MEAN)
			{	// 22.12b row offsets for the pyramid rules (recomputed on a new geometry, profiles, gain, DR or TGC)
				// 24.12: on the rows of the compound (mc_axial_avg: S / f rows, dz f, z0 + dz (f - 1) / 2)
				const int fAx = AciCompound::AxialFactor(cp);
				const int eS = in.L / fAx; const double eDz = it.g.dzMm * fAx, eZ0 = it.g.z0Mm + it.g.dzMm * (fAx - 1) / 2.0;
				int ver;
				{ std::lock_guard<std::mutex> g(m_aciLock); ver = m_aciProfVer; if (ver != rVer) { rCal = m_aciCal; rTgt = m_aciTgt; } }
				if (ver != rVer || eS != rS || eDz != rDz || eZ0 != rZ0 || !rPOk || !(p == rP))
				{
					rVer = ver; rS = eS; rDz = eDz; rZ0 = eZ0; rP = p; rPOk = true;
					rOffX.clear(); rOffG.clear();
					if (rCal.Valid() && rTgt.Valid())
					{
						std::vector<double> z(rS), t;
						for (int i = 0; i < rS; i++) z[i] = i * rDz;
						AciChain::TgcCurve(z, p.tgc, p.c.tgcCount, rS * rDz, p.tgcMode, t, p.c.tgcSigmaFrac, p.c.tgcBumpSigmaFrac);
						rOffX.resize(rS); rOffG.resize(rS);
						for (int i = 0; i < rS; i++)
						{
							const double zz = rZ0 + i * rDz;
							rOffX[i] = -rCal.At(zz) + rTgt.At(zz);
							rOffG[i] = rOffX[i] + (p.gain - p.c.gainRef) + (i < (int)t.size() ? t[i] : 0.0);
						}
					}
				}
				comp.SetRowOffsets(rOffX, rOffG, p.dr);     // empty: offsets 0 and a note in the status (RuleNote)
			}
			std::wstring cwhy;
			const bool hold = m_compHold.load();      // 22.12d Hold to compare (Compound tab)
			if (hold != comp.HoldZero()) comp.SetHoldZero(hold);
			// 22.12e (TASK_artus_studio_pc_hilbert.md, section 3): every subframe is taken (Intake: P, level, gate / compensation state of its
			// angle); 24.12 (4.6): the output (rule, compensation) in the output thread from the freshest state (stage of 1)
			const int ri = comp.Intake(cs, it.tUs, &cwhy);
			m_compIntakes++;
			if (ri >= 0) { const double im = comp.IntakeMs(); trkInMs = trkInMs > 0 ? 0.9 * trkInMs + 0.1 * im : im; }     // 25.12 item 5
			const int pre = ri < 0 ? -1 : comp.OutputReady(&cwhy);
			if (pre == 1)
			{
				bool was;
				{
					std::lock_guard<std::mutex> sg(stM);
					was = stFresh;
					compStage.CopyStateFrom(comp);
					stMeta.g = it.g; stMeta.tUs = it.tUs; stMeta.t0 = t0; stMeta.late = late; stMeta.fap = fap; stMeta.thr = thr; stMeta.cthr = cthr;
					stMeta.cp = cp; stMeta.fHz = fHz; stMeta.hold = hold;
					stFresh = true;
				}
				stCv.notify_one();
				if (was) m_compSkipped++;      // the state not taken by the output thread is replaced: output skipped
			}
			{
				std::lock_guard<std::mutex> a(m_avgLock);
				AciCompStatus& c = m_compPub;
				{	// 22.12e intake counters and times (slots 0..2); the output ones - in the output thread
					const double im = comp.IntakeMs();
					for (int s = 0; s < 3; s++)
					{
						m_compSubN[s]++; m_inSum[s] += im; m_inCnt[s]++; if (im > m_inMax[s]) m_inMax[s] = im;
						if (m_inV[s].size() < 20000) m_inV[s].push_back(im);
						if (qLen > m_qMax[s]) m_qMax[s] = qLen;
					}
				}
				c.geom = cp.geom; c.angles = comp.AnglesDeg(); c.freqHz = fHz; c.waiting = comp.Waiting(); c.resets = comp.Resets(); c.lastReset = comp.LastReset();
				// 22.12d motion compensation state (TASK_artus_studio_compound_panel.md)
				c.mcOn = cp.motionComp; c.holdZero = hold;
				if (pre == 2) c.noZero++;
				else if (pre < 0) c.problem = cwhy;
				// 21.12 motion gate: state, time
				c.gateOn = cp.gate; c.gateNoise = comp.NoiseOn(); c.gateNoiseBlocks = comp.GateNoiseBlocks(); c.gateBlocks = comp.GateBlocks();
				// 22.12b compound rules: parameters
				c.rule = cp.rule; c.gateTarget = cp.gateTarget; c.gateMax = cp.gateMax;
				if (cp.gate)
					for (int s = 0; s < 3; s++) { m_gateSum[s] += comp.GateMs(); m_gateCnt[s]++; if (comp.GateMs() > m_gateMax[s]) m_gateMax[s] = comp.GateMs(); }
			}
			if (pre != 2) { recycle(); continue; }     // output in the output thread / set of angles not complete yet / error
			// pre == 2: no 0 deg subframe in the set - the subframe alone (below)
		}
		if (!compUsed) lev.LevelL(in, p, x);
		const long long t1 = DispNowUs();
		recycle();
		// 24.12 (speed2, 2.2): axial_avg > 1 - L on S / f rows, dz f, z0 + dz (f - 1) / 2 (AciChain::LevelL)
		AciIqGeom lg = it.g;
		const int fA = (std::min)((std::max)(p.axialAvg, 1), 3);
		if (fA > 1 && it.g.samples / fA >= 2) { lg.samples = it.g.samples / fA; lg.dzMm = it.g.dzMm * fA; lg.z0Mm = it.g.z0Mm + it.g.dzMm * (fA - 1) / 2.0; }
		std::lock_guard<std::mutex> pg(pubM);
		publish(x, lg, it.tUs, late, fap, t0, t1, false, fA > 1 && it.g.samples / fA >= 2 ? fA : 1, nullptr);
	}
	{ std::lock_guard<std::mutex> sg(stM); coStop = true; }
	stCv.notify_all();
	coTh.join();
}

// 15.12d A2
void ScOwnDisplay::UpdateFaThOn()
{
	bool on;
	{
		std::lock_guard<std::mutex> g(m_aciLock);
		on = m_aciOn.load() && ((m_aciFaP.mode != ACI_FA_OFF && m_aciFaP.order == ACI_FA_BEFORE_LCC) || m_compActive.load());   // 18.12: or compound
	}
	if (on != m_faThOn.exchange(on))
	{
		m_faResetTh = true;
		if (!on)
		{
			std::lock_guard<std::mutex> q(m_fqLock);
			while (!m_fq.empty()) { m_fqFree.push_back(std::move(m_fq.front().buf)); m_fq.pop_front(); }
		}
	}
	m_cv.notify_all();
}

void ScOwnDisplay::SetAciParams(const AciParams& p)
{
	{
		std::lock_guard<std::mutex> g(m_aciLock);
		if (m_aciP == p) return;
		m_aciP = p;
	}
	m_redraw = true;            // 15.12b: frozen frame is recomputed with the new values
	m_cv.notify_all();
}

// 18.12 compound
void ScOwnDisplay::SetCompound(const AciCompParams& p)
{
	{
		std::lock_guard<std::mutex> g(m_aciLock);
		m_compP = p;
	}
	m_compEnabled = p.enabled;
	if (!p.enabled && m_compActive.exchange(false)) UpdateFaThOn();
	m_cv.notify_all();
}

void ScOwnDisplay::SetCompoundFreq(double hz)
{
	std::lock_guard<std::mutex> g(m_aciLock);
	m_compFreq = hz;
}

// 21.12 motion gate
void ScOwnDisplay::SetCompoundNoise(const std::vector<double>& z, const std::vector<double>& v)
{
	std::lock_guard<std::mutex> g(m_aciLock);
	m_compNoiseZ = z; m_compNoiseV = v;
}

AciCompStatus ScOwnDisplay::GetCompStatus(int slot)
{
	slot = slot < 0 ? 0 : (slot > 2 ? 2 : slot);      // 22.12d: slot 2 - Compound tab
	AciCompStatus s;
	{
		std::lock_guard<std::mutex> a(m_avgLock);
		s = m_compPub;
		{	// 22.12d: outputs per second since the previous call of this slot; motion compensation time
			const long long now = DispNowUs();
			if (m_compOutT[slot] > 0 && now > m_compOutT[slot]) { s.outPerS = m_compOutN[slot] * 1e6 / (double)(now - m_compOutT[slot]); s.subPerS = m_compSubN[slot] * 1e6 / (double)(now - m_compOutT[slot]); }
			m_compOutT[slot] = now; m_compOutN[slot] = 0; m_compSubN[slot] = 0;
			// 22.12e intake / output times, age of the oldest angle, queue
			s.intakeMsAvg = m_inCnt[slot] ? m_inSum[slot] / m_inCnt[slot] : 0; s.intakeMsMax = m_inMax[slot];
			s.outMsAvg = m_coCnt[slot] ? m_coSum[slot] / m_coCnt[slot] : 0; s.outMsMax = m_coMax[slot];
			s.spanMsMax = m_spanMax[slot]; s.queueMax = m_qMax[slot];
			{	// 24.12: 95 % of Output / Intake
				auto p95 = [](std::vector<double>& v) { if (v.empty()) return 0.0; std::sort(v.begin(), v.end()); const double r = v[(std::min)(v.size() - 1, (size_t)std::floor(0.95 * (v.size() - 1) + 0.5))]; v.clear(); return r; };
				s.outMsP95 = p95(m_coV[slot]); s.intakeMsP95 = p95(m_inV[slot]);
			}
			m_inSum[slot] = 0; m_inMax[slot] = 0; m_inCnt[slot] = 0; m_coSum[slot] = 0; m_coMax[slot] = 0; m_coCnt[slot] = 0; m_spanMax[slot] = 0; m_qMax[slot] = 0;
			s.mcMsAvg = m_mcCnt[slot] ? m_mcSum[slot] / m_mcCnt[slot] : 0; s.mcMsMax = m_mcMax[slot];
			m_mcSum[slot] = 0; m_mcMax[slot] = 0; m_mcCnt[slot] = 0;
		}
		s.msN = m_compCnt[slot];
		s.msAvg = m_compCnt[slot] ? m_compSum[slot] / m_compCnt[slot] : 0; s.msMax = m_compMax[slot];
		s.pMsAvg = m_compCnt[slot] ? m_compPSum[slot] / m_compCnt[slot] : 0;
		m_compSum[slot] = 0; m_compMax[slot] = 0; m_compPSum[slot] = 0; m_compCnt[slot] = 0;
		s.gateMsAvg = m_gateCnt[slot] ? m_gateSum[slot] / m_gateCnt[slot] : 0; s.gateMsMax = m_gateMax[slot];   // 21.12 motion gate
		m_gateSum[slot] = 0; m_gateMax[slot] = 0; m_gateCnt[slot] = 0;
		s.ruleMsAvg = m_ruleCnt[slot] ? m_ruleSum[slot] / m_ruleCnt[slot] : 0; s.ruleMsMax = m_ruleMax[slot];   // 22.12b rules
		m_ruleSum[slot] = 0; m_ruleMax[slot] = 0; m_ruleCnt[slot] = 0;
	}
	s.enabled = m_compEnabled.load();
	s.active = m_compActive.load();
	s.steeredIn = m_compSteerIn.load();
	s.ignored = m_compIgnored.load();
	s.subIn = m_compIntakes.load(); s.outSkipped = m_compSkipped.load(); s.subLost = m_compLost.load();   // 22.12e
	{	// 24.12 (TASK_artus_studio_tracking_latency.md, 3.2): input to screen since the previous call of this slot
		LatAcc a;
		{ std::lock_guard<std::mutex> lc(m_cntLock); std::swap(a, m_lat[slot]); }
		auto mean = [](const std::vector<double>& v) { double t = 0; for (double x : v) t += x; return v.empty() ? 0.0 : t / v.size(); };
		auto pct = [](std::vector<double> v, double p) { if (v.empty()) return 0.0; std::sort(v.begin(), v.end()); return v[(std::min)(v.size() - 1, (size_t)std::floor(p * (v.size() - 1) + 0.5))]; };
		s.latN = (long long)a.lat.size();
		s.latMsAvg = mean(a.lat); s.latMsMax = a.lat.empty() ? 0.0 : *std::max_element(a.lat.begin(), a.lat.end()); s.latMsP95 = pct(a.lat, 0.95);
		s.ageMsAvg = mean(a.age); s.ageMsMax = a.age.empty() ? 0.0 : *std::max_element(a.age.begin(), a.age.end()); s.ageMsP95 = pct(a.age, 0.95);
		s.latQueueMs = mean(a.q); s.latCompMs = mean(a.comp); s.latWaitMs = mean(a.wait); s.latDrawMs = mean(a.draw);
	}
	const long long su = m_compSteerUs.load();
	s.steerAgoS = su > 0 ? (DispNowUs() - su) / 1e6 : -1.0;
	return s;
}

// 21.12 (TASK_artus_studio_compound_live_fix.md)
std::wstring ScOwnDisplay::SubAnglesStr()
{
	std::wstring s;
	for (int i = 0; i < 8; i++)
	{
		const int a = m_subAngleMdeg[i].load();
		if (a == INT_MIN) continue;
		wchar_t b[48];
		if (a == INT_MAX) swprintf_s(b, L"%s%d:mixed", s.empty() ? L"" : L" ", i);
		else swprintf_s(b, L"%s%d:%+.1f", s.empty() ? L"" : L" ", i, a / 1000.0);
		s += b;
	}
	return s.empty() ? L"-" : s;
}

std::wstring ScOwnDisplay::StallHint()
{
	{ std::lock_guard<std::mutex> g(m_cntLock); if (!m_problem.empty()) return m_problem; }
	if (m_aciOn.load())
	{
		if (m_iqIn.load() == 0) return L"no I/Q frames (point 3 or 4)";
		if (m_compActive.load())
		{
			std::lock_guard<std::mutex> a(m_avgLock);
			if (!m_compPub.problem.empty()) return L"compound: " + m_compPub.problem;
			return L"compound gives no frame (waiting for the set of angles or buffer reset)";   // stable text: compared by the watchdog
		}
		if (m_faThOn.load()) return L"FA thread gives no frame";
		return L"no ACI frame computed";
	}
	return L"no input frames drawn";
}

void ScOwnDisplay::SetAciFa(const AciFaParams& p)
{
	{
		std::lock_guard<std::mutex> g(m_aciLock);
		m_aciFaP = p;
	}
	UpdateFaThOn();
}

bool ScOwnDisplay::GetAciShot(AciShot& s)
{
	std::lock_guard<std::mutex> g(m_aciLock);
	s = m_shot;
	return s.seq > 0;
}

void ScOwnDisplay::SetFrozen(bool frozen)
{
	if (m_frozen.exchange(frozen) != frozen)
	{
		m_faReset = true;       // first frame after Run starts the averaging anew
		m_faResetTh = true;
		if (frozen) { m_frozenAtUs = DispNowUs(); m_redraw = true; m_cv.notify_all(); }
	}
}

void ScOwnDisplay::SetTint(bool on, double r, double g, double b)
{
	{
		std::lock_guard<std::mutex> l(m_palLock);
		for (int i = 0; i < 256; i++)
		{
			auto c = [&](double f) { const double v = on ? i * f : i; return (BYTE)(v < 0 ? 0 : (v > 255 ? 255 : (int)std::lround(v))); };
			m_bmi.pal[i].rgbRed = c(r); m_bmi.pal[i].rgbGreen = c(g); m_bmi.pal[i].rgbBlue = c(b);
		}
	}
	m_palVer++;
	m_redraw = true;
	if (m_hWnd) ::InvalidateRect(m_hWnd, NULL, FALSE);
	m_cv.notify_all();
}

void ScOwnDisplay::SetAciProfiles(const AciProfile& calib, const AciProfile& target, const AciProfile& noise)
{
	std::lock_guard<std::mutex> g(m_aciLock);
	m_aciCal = calib; m_aciTgt = target; m_aciNoise = noise;
	m_aciProfVer++;
}

void ScOwnDisplay::SetAciThreads(int n)
{
	std::lock_guard<std::mutex> g(m_aciLock);
	m_aciThreads = (std::max)(1, (std::min)(n, 8));
}

void ScOwnDisplay::SetCompThreads(int n)
{	// 22.12f (TASK_artus_studio_speed.md): threads of the compound (rule, compensation); 0 - as [aci] threads; at most 8
	std::lock_guard<std::mutex> g(m_aciLock);
	m_compThreads = (std::max)(0, (std::min)(n, 8));
}

void ScOwnDisplay::OnIqFrame(const BYTE* buf, size_t len, const AciIqGeom& g)
{
	if (!buf || g.beams < 2 || g.samples < 2 || g.pitchBytes < 4 * (g.samples + 1) || (g.pitchBytes & 1)) return;
	const size_t need = (size_t)g.pitchBytes * g.beams;
	if (len < need) return;
	m_iqIn++;
	m_iqLastTick = EdNowTick();
	const bool steeredSub = g.angleOk && fabs(g.angleRad) > 1e-4;     // 21.12: steered compound subframe
	if (g.subIndex >= 0 && g.subIndex < 8) m_subAngleMdeg[g.subIndex] = g.angleOk ? (int)std::lround(g.angleRad * 57295.77951308232) : INT_MAX;
	// 21.12: calibration and raw capture take only unsteered frames (all subframes of B Compound reach this point now)
	if (steeredSub && (m_grabLeft.load() > 0 || m_calibLeft.load() > 0)) m_calibSteerSkip++;
	// 18.12: raw capture for the Calibration tab
	if (m_grabLeft.load() > 0 && !steeredSub)
	{
		std::lock_guard<std::mutex> gl(m_grabLock);
		if (m_grabLeft.load() > 0)
		{
			if (m_grabSkip > 0) { m_grabSkip--; m_grabGeom = g; }
			else if (!m_grabFrames.empty() && g != m_grabGeom)
			{
				m_grabLeft = 0; m_grabFrames.clear(); m_grabOk = false;
				m_grabErr = L"I/Q frame geometry changed during capture (depth, line density or frequency)";
				if (m_grabNotify) ::PostMessage(m_grabNotify, m_grabMsg, 0, m_grabId);
			}
			else
			{
				m_grabGeom = g;
				m_grabFrames.emplace_back(buf, buf + need);
				if (--m_grabLeft == 0) { m_grabOk = true; if (m_grabNotify) ::PostMessage(m_grabNotify, m_grabMsg, 1, m_grabId); }
			}
		}
	}
	// калибровка: n кадров подряд (копии), затем расчёт в отдельном потоке
	if (m_calibLeft.load() > 0 && !steeredSub)
	{
		std::lock_guard<std::mutex> gl(m_calibLock);
		if (m_calibLeft.load() > 0)
		{
			if (!m_calibFrames.empty() && g != m_calibGeom)
			{
				m_calibLeft = 0; m_calibFrames.clear();
				m_calibOk = false; m_calibErr = L"I/Q frame geometry changed during capture (depth, line density or frequency)";
				m_calibWorking = false;
				if (m_calibNotify) ::PostMessage(m_calibNotify, m_calibMsg, 0, 0);
			}
			else
			{
				m_calibGeom = g;
				m_calibFrames.emplace_back(buf, buf + need);
				if (--m_calibLeft == 0)
				{
					m_calibThread = std::thread([this]()
					{
						std::vector<std::vector<BYTE>> fr; AciIqGeom cg; HWND nh; UINT nm;
						double floorDb;
						{ std::lock_guard<std::mutex> q(m_calibLock); fr.swap(m_calibFrames); cg = m_calibGeom; nh = m_calibNotify; nm = m_calibMsg; floorDb = m_calibFloor; }
						std::vector<std::vector<float>> prof(fr.size());
						for (size_t i = 0; i < fr.size(); i++)
						{
							AciInput in;
							in.I = (const int16_t*)fr[i].data() + 2; in.Q = (const int16_t*)fr[i].data() + 3;
							in.beamStride = cg.pitchBytes / 2; in.sampleStride = 2; in.L = cg.samples; in.R = cg.beams;
							in.dzMm = cg.dzMm; in.dxMm = cg.dxMm; in.z0Mm = cg.z0Mm;
							AciChain::CalibFrameProfile(in, prof[i], floorDb);
							std::vector<BYTE>().swap(fr[i]);
						}
						std::vector<double> zq, pq;
						const bool ok = AciChain::CalibFinish(prof, cg.dzMm, cg.z0Mm, zq, pq);
						{
							std::lock_guard<std::mutex> q(m_calibLock);
							m_calibOk = ok; m_calibErr = ok ? L"" : L"profile not computed";
							m_calibZ.swap(zq); m_calibP.swap(pq); m_calibN = (int)prof.size();
						}
						m_calibWorking = false;
						if (nh) ::PostMessage(nh, nm, ok ? 1 : 0, 0);
					});
				}
			}
		}
	}
	// 18.12 compound: a steered subframe (angle known, not 0). Compound off -> only 0 deg frames are used, steered ones thrown away.
	// Compound on -> while steered subframes arrive (last within 1.5 s) every I+Q frame goes to the FA thread (compound before L).
	{
		const bool steered = steeredSub;
		if (steered) { m_compSteerIn++; m_compSteerUs = DispNowUs(); }
		if (steered && !m_compEnabled.load()) { m_compIgnored++; return; }
		const long long su = m_compSteerUs.load();
		const bool act = m_compEnabled.load() && su > 0 && DispNowUs() - su < 1500000;
		if (act != m_compActive.load()) { m_compActive = act; UpdateFaThOn(); }
	}
	if (!(m_on.load() && m_aciOn.load())) return;
	const long long tNow = DispNowUs();     // 15.12b: arrival time = acquisition interval for frame averaging
	if (m_faThOn.load())
	{
		// 15.12d A2: every I+Q frame to the FA thread. The RF thread waits only for moving buffers (no computing under m_fqLock);
		// queue of 3: full -> the oldest frame is thrown away (FA dropped)
		// 22.12e (TASK_artus_studio_pc_hilbert.md, section 3): compound active - queue of kCompQueue subframes (the FA thread takes every one
		// and skips only outputs); full -> a whole cycle of angles (SubFramesNumber oldest subframes) is thrown away ("subframes lost")
		const bool compQ = m_compActive.load();
		{	// 25.12 (TASK_artus_studio_noise.md, item 5): subframe rate at arrival (before any queue drop); a gap > 200 ms starts it again
			const long long d = m_subLastUs > 0 ? tNow - m_subLastUs : -1;
			m_subLastUs = tNow;
			if (d > 0 && d < 200000) { const double o = m_subDtUs.load(); m_subDtUs = o > 0 ? 0.9 * o + 0.1 * (double)d : (double)d; }
			else m_subDtUs = 0.0;
		}
		std::vector<BYTE> b;
		{ std::lock_guard<std::mutex> q(m_fqLock); if (!m_fqFree.empty()) { b.swap(m_fqFree.back()); m_fqFree.pop_back(); } }
		b.assign(buf, buf + need);
		{
			std::lock_guard<std::mutex> q(m_fqLock);
			if (compQ && m_fq.size() >= (size_t)kCompQueue)
			{
				const int cyc = (std::max)(1, (std::min)(g.subFrames, 8));
				for (int k = 0; k < cyc && !m_fq.empty(); k++) { m_fqFree.push_back(std::move(m_fq.front().buf)); m_fq.pop_front(); m_compLost++; }
			}
			else if (!compQ && m_fq.size() >= 3) { m_fqFree.push_back(std::move(m_fq.front().buf)); m_fq.pop_front(); m_faDropped++; }
			FaQItem it; it.buf.swap(b); it.g = g; it.tUs = tNow;
			if (it.g.tCbUs <= 0) it.g.tCbUs = tNow;     // 24.12: no SampleCB time (tests) - arrival here
			m_fq.push_back(std::move(it));
			m_faQueued++;
		}
		m_fqCv.notify_one();
	}
	{
		std::unique_lock<std::mutex> lk(m_inLock, std::try_to_lock);   // как OnInputFrame: поток RF не ждёт поток вывода
		if (!lk.owns_lock()) { m_iqLastUs = tNow; return; }
		m_iq.assign(buf, buf + need);
		m_iqGeom = g;
		if (m_iqGeom.tCbUs <= 0) m_iqGeom.tCbUs = tNow;     // 24.12
		m_iqSeq++;
		m_iqT = tNow;
		m_iqLastUs = m_iqT;
	}
	m_cv.notify_one();
}

// 24.12c (TASK_artus_studio_fa_single.md, item 3): status line of the Frame Averaging tab, ~2 times a second; no timing slot is reset
AciStatus ScOwnDisplay::GetAciFaLive()
{
	std::lock_guard<std::mutex> g(m_aciLock);
	AciStatus s = m_aciSt;
	s.on = m_aciOn.load();
	s.faThread = m_faThOn.load();
	s.iqIn = m_iqIn.load();
	return s;
}

AciStatus ScOwnDisplay::GetAciStatus(int slot)
{
	std::lock_guard<std::mutex> g(m_aciLock);
	slot &= 1;
	AciStatus s = m_aciSt;
	s.on = m_aciOn.load();
	s.iqIn = m_iqIn.load();
	s.msAvg = m_aciCnt[slot] ? m_aciSum[slot] / m_aciCnt[slot] : 0;
	s.msMax = m_aciMax[slot];
	s.lccMsAvg = m_aciCnt[slot] ? m_lccSum[slot] / m_aciCnt[slot] : 0;
	s.lccMsMax = m_lccMax[slot];
	s.faMsAvg = m_aciCnt[slot] ? m_efaSum[slot] / m_aciCnt[slot] : 0;
	s.faMsMax = m_efaMax[slot];
	m_efaSum[slot] = 0; m_efaMax[slot] = 0;
	// 15.12d A2: FA in its own thread
	s.faThread = m_faThOn.load();
	s.faQueued = m_faQueued.load(); s.faThFrames = m_faThFrames.load(); s.faDropped = m_faDropped.load(); s.faCineSkipped = m_faCineSkip.load();
	{
		std::lock_guard<std::mutex> a(m_avgLock);
		if (s.faThread)
		{
			s.faMsAvg = m_fathCnt[slot] ? m_fathSum[slot] / m_fathCnt[slot] : 0; s.faMsMax = m_fathMax[slot];
			s.faLevelMsAvg = m_fathCnt[slot] ? m_levSum[slot] / m_fathCnt[slot] : 0; s.faLevelMsMax = m_levMax[slot];
		}
		m_fathSum[slot] = 0; m_fathMax[slot] = 0; m_levSum[slot] = 0; m_levMax[slot] = 0; m_fathCnt[slot] = 0;
	}
	{ std::lock_guard<std::mutex> c(m_cntLock); s.displayed = m_cnt.drawn; }
	m_aciSum[slot] = 0; m_aciMax[slot] = 0; m_aciCnt[slot] = 0; m_lccSum[slot] = 0; m_lccMax[slot] = 0;
	const unsigned long long last = m_iqLastTick.load();
	if (s.on && (last == 0 || EdNowTick() - last > 1500))
		s.problem = L"no I/Q frames (check: RF source is point 3 Angle apodization output or point 4 Hilbert I+Q (ACI tab, I/Q source), full-frame RF window, B mode, scanning is running)";
	return s;
}

bool ScOwnDisplay::StartCalib(int n, HWND notify, UINT msg, std::wstring* why)
{
	if (CalibBusy()) { if (why) *why = L"calibration already running"; return false; }
	if (m_calibThread.joinable()) m_calibThread.join();          // прошлый расчёт завершён (CalibBusy == false)
	double floorDb;
	{ std::lock_guard<std::mutex> e(m_aciLock); floorDb = m_aciP.c.levelFloor; }
	m_calibFloor = floorDb;
	std::lock_guard<std::mutex> g(m_calibLock);
	m_calibFrames.clear(); m_calibFrames.reserve(n);
	m_calibNotify = notify; m_calibMsg = msg;
	m_calibOk = false; m_calibErr.clear(); m_calibZ.clear(); m_calibP.clear(); m_calibN = 0;
	m_calibWorking = true;
	m_calibLeft = (std::max)(1, n);
	return true;
}

bool ScOwnDisplay::CancelCalib()
{
	std::lock_guard<std::mutex> g(m_calibLock);
	if (m_calibLeft.load() <= 0) return false;
	m_calibLeft = 0; m_calibFrames.clear();
	m_calibWorking = false;
	m_calibOk = false; m_calibErr = L"cancelled";
	return true;
}

bool ScOwnDisplay::StartGrab(int skip, int n, HWND notify, UINT msg, int id, std::wstring* why)
{
	std::lock_guard<std::mutex> g(m_grabLock);
	if (m_grabLeft.load() > 0) { if (why) *why = L"capture already running"; return false; }
	m_grabFrames.clear(); m_grabFrames.reserve((size_t)(std::max)(1, n));
	m_grabSkip = (std::max)(0, skip); m_grabNotify = notify; m_grabMsg = msg; m_grabId = id;
	m_grabOk = false; m_grabErr.clear(); m_grabGeom = AciIqGeom();
	m_grabLeft = (std::max)(1, n);
	return true;
}

void ScOwnDisplay::CancelGrab()
{
	std::lock_guard<std::mutex> g(m_grabLock);
	m_grabLeft = 0; m_grabFrames.clear(); m_grabOk = false; m_grabErr = L"cancelled";
}

int ScOwnDisplay::GrabCollected()
{
	std::lock_guard<std::mutex> g(m_grabLock);
	return (int)m_grabFrames.size();
}

bool ScOwnDisplay::TakeGrab(std::vector<std::vector<BYTE>>& frames, AciIqGeom& g, std::wstring& err)
{
	std::lock_guard<std::mutex> l(m_grabLock);
	frames.swap(m_grabFrames); m_grabFrames.clear(); g = m_grabGeom; err = m_grabErr;
	const bool ok = m_grabOk && !frames.empty(); m_grabOk = false;
	return ok;
}

int ScOwnDisplay::CalibCollected()
{
	std::lock_guard<std::mutex> g(m_calibLock);
	return (int)m_calibFrames.size();
}

bool ScOwnDisplay::TakeCalibResult(std::vector<double>& zq, std::vector<double>& pq, AciIqGeom& g, int& frames, std::wstring& err)
{
	std::lock_guard<std::mutex> l(m_calibLock);
	zq = m_calibZ; pq = m_calibP; g = m_calibGeom; frames = m_calibN; err = m_calibErr;
	return m_calibOk;
}

// Карта растра reference на окно вывода: столбец x -> x мм (по карте Usgfw2) -> луч RF -> луч растра reference; ряд y -> глубина мм -> точка растра.
// Координаты лучей RF (UsgBeamVector) и строк Usgfw2 (GetCoordinates4) сравниваются; если их поля не совпадают
// (центр > 1 мм или ширина > 5 %) — растр растягивается на поле строк Usgfw2 по долям ширины (и это пишется в лог).
std::shared_ptr<ScMap> ScOwnDisplay::BuildAciMap(const ScMap& nat, int nz, int nx, double outDz, double outDx, const AciIqGeom& g, std::wstring* note)
{
	if (!nat.Valid() || nz < 2 || nx < 2 || g.beams < 2 || g.dzMm <= 0 || g.dxMm <= 0 || outDz <= 0 || outDx <= 0 || nat.dzMm <= 0)
	{ if (note) *note = L"no geometry"; return nullptr; }
	auto m = std::make_shared<ScMap>();
	m->width = nat.width; m->height = nat.height;
	m->beams = nx; m->points = nz; m->pitch = nz;
	m->flipY = nat.flipY; m->axialAA = nat.axialAA; m->layoutMode = nat.layoutMode; m->scalePxPerMm = nat.scalePxPerMm;
	m->fillOutside = nat.fillOutside; m->layoutNote = nat.layoutNote;
	m->beamPitchMm = outDx; m->dzMm = outDz;
	m->u.assign(m->width, -1.0f);
	m->v.assign(m->height, -1.0f);
	const double fx = outDx / g.dxMm, fz = outDz / g.dzMm;          // шаг растра в лучах / точках RF
	// поле строк Usgfw2 и поле лучей RF, мм
	const bool haveX = (int)nat.lineXmm.size() == nat.beams && nat.beams >= 2;
	const double rfA = g.x0Mm, rfB = g.x0Mm + g.xStepMm * (g.beams - 1);
	bool absolute = false;
	wchar_t nb[320];
	if (haveX && g.xStepMm != 0)
	{
		const double nA = nat.lineXmm.front(), nB = nat.lineXmm.back();
		const double cN = 0.5 * (nA + nB), cR = 0.5 * (rfA + rfB);
		const double wN = std::fabs(nB - nA) * nat.beams / (nat.beams - 1), wR = std::fabs(rfB - rfA) * g.beams / (g.beams - 1);
		absolute = std::fabs(cN - cR) <= 1.0 && wR > 0 && std::fabs(wN / wR - 1.0) <= 0.05;
		swprintf_s(nb, L"Usgfw2 lines %d: x %.2f..%.2f mm (field %.2f mm); RF beams %d: x %.2f..%.2f mm (field %.2f mm, step %.4f mm); %s",
			nat.beams, nA, nB, wN, g.beams, rfA, rfB, wR, g.dxMm, absolute ? L"mapped in mm" : L"FIELDS DO NOT MATCH - raster stretched to Usgfw2 line field");
	}
	else
		swprintf_s(nb, L"no Usgfw2 line or RF beam coordinates - raster stretched to line field by width fraction; RF beams %d, step %.4f mm", g.beams, g.dxMm);
	for (int x = 0; x < m->width; x++)
	{
		const float u = nat.u[x];
		if (u < 0) continue;
		double r;                                                       // дробный номер луча RF
		if (absolute)
		{
			const int a = (std::min)((int)u, nat.beams - 2);
			const double t = u - a;
			const double xmm = nat.lineXmm[a] + t * (nat.lineXmm[a + 1] - nat.lineXmm[a]);
			r = (xmm - g.x0Mm) / g.xStepMm;
		}
		else
		{
			const double frac = (u + 0.5) / nat.beams;                    // доля поля строк Usgfw2 (тот же порядок строк)
			r = frac * g.beams - 0.5;
		}
		const double e = r / fx;
		if (e < -0.5 || e > nx - 0.5) continue;
		m->u[x] = (float)(std::min)((std::max)(e, 0.0), nx - 1.0);
	}
	int rows = 0;
	for (int y = 0; y < m->height; y++)
	{
		const float v = nat.v[y];
		if (v < 0) continue;
		const double zmm = nat.d0Mm + v * nat.dzMm;
		const double k = (zmm - g.z0Mm) / g.dzMm / fz;
		if (k < 0 || k > nz - 1) continue;
		m->v[y] = (float)k; rows++;
	}
	m->BuildKernels();
	if (note)
	{
		wchar_t b2[200];
		swprintf_s(b2, L"; depth: Usgfw2 step %.4f mm, RF %.5f mm, RF z0 %.2f mm; image rows %d of %d", nat.dzMm, g.dzMm, g.z0Mm, rows, m->height);
		*note = std::wstring(nb) + b2;
	}
	return m;
}
