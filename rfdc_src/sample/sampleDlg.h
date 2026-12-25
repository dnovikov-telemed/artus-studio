
#pragma once
#include "stdafx.h"

#define APP_NAME "ArtUs RF Data Control"
#define APP_VERSION "2.3.0"

#ifdef _WIN64
#define APP_BITS "(64-bit)"
#else
#define APP_BITS "(32-bit)"
#endif

#include <initguid.h>
#include <dshow.h>
#include "Qedit_custom.h"
#include <windows.h>
#include <ks.h>
#include <ksproxy.h>

#include "strmif.h"
#include "usgfw.h"
#include "usgfweeprom.h"
#include "Usgfw2_h.h"
#include "afxwin.h"
#include "usgdatarf.h"
#include "usgstrrf.h"

#include "usgstr.h"
#include "rgpropid.h"
#include "ProbeEeprom.h"
#include "usgdata.h"
#include "usgfwex.h"
#include <map>
#include "ScInterp.h"       // C:\rx: свой интерполятор скан-конвертера (INTEGRATION.md, шаг 2)
#include "ScCompareWnd.h"   // C:\rx: окно «Сравнение»
#include "ScPlan.h"         // C:\rx 25.11: режим плана
#include "ScDisplay.h"      // C:\rx 25.11: вывод ScInterp в главном окне
#include "ScRecorder.h"     // C:\rx 25.11: длинная запись входа (ArtUs Studio, шаг 1)
#include "ScFaPage.h"       // C:\rx 25.11: вкладка «Frame Averaging» (ArtUs Studio, шаг 2)
#include "ScAciPage.h"     // C:\rx 11.12: вкладка «ACI» (ACI-цепочка)
#include "ScCompPage.h"    // 22.12d: tab "Compound" (TASK_artus_studio_compound_panel.md)
#include "ScRfWin.h"         // C:\rx 16.12: full-frame RF window while the ACI chain is on
#include "ScAciCompat.h"     // C:\rx 17.12: old names ([edan] sections, edan_raster, old target file) after the ACI rename
#include "ScCalibRun.h"      // C:\rx 18.12: Calibration tab (passes, set folder, active.json)
#include "ScSysInfo.h"       // 24.12c: CPU / GPU of this computer (TASK_artus_studio_fa_single.md, item 8)
#include "AciHilbert.h"      // C:\rx 22.12e: Hilbert on the PC for RF point 3 (TASK_artus_studio_pc_hilbert.md)

#include <iostream>
#include <fstream>

#include "HidAPI.h"
#include "CControlSelector.h"

class CsampleDlg;

// tab pages
class CBControls;
class CChannelRFControls;
class CL1L2Controls;
class CRecordingControls;
class CRFControls;
class CCDRFControls;
class CPWRFControls;
class CSettingsControls;
class CAbout;
class CAGCControls;
extern CsampleDlg* glob;

//--------------------------------------------------------------------------

class SampleGrabberCallback : public ISampleGrabberCB
{
public:
	SampleGrabberCallback();
	~SampleGrabberCallback();
	void SetUsgWnd(CsampleDlg* wnd, int x, int y);
	void SetPlugin(ISampleGrabber* plugin);

private:
	ISampleGrabber* m_plugin;
	CsampleDlg* m_usg_wnd;
	int m_usg_x;
	int m_usg_y;

	AM_MEDIA_TYPE* m_pMediaType;
public:

	// begin: IUnknown
	virtual HRESULT __stdcall QueryInterface(REFIID riid, void** ppObj);
	virtual ULONG STDMETHODCALLTYPE AddRef(void);
	virtual ULONG STDMETHODCALLTYPE Release(void);
	long m_nRefCount;
	// end: IUnknown

	// begin: ISampleGrabberCB
	STDMETHODIMP BufferCB(double SampleTime, BYTE* pBuffer, long BufferLen);
	STDMETHODIMP SampleCB(double SampleTime, IMediaSample* pSample);

	// end: ISampleGrabberCB
}; // class SampleGrabberCallback

//--------------SampleGrabberCallback for Doppler modes ---------------------------------
class SampleGrabberCallbackCD : public ISampleGrabberCB
{
public:
	SampleGrabberCallbackCD();
	~SampleGrabberCallbackCD();
	void SetUsgWnd(CsampleDlg* wnd, int x, int y);
	void SetPlugin(ISampleGrabber* plugin);

private:
	ISampleGrabber* m_plugin;
	CsampleDlg* m_usg_wnd;
	int m_usg_x;
	int m_usg_y;

	AM_MEDIA_TYPE* m_pMediaType;
public:

	// begin: IUnknown
	virtual HRESULT __stdcall QueryInterface(REFIID riid, void** ppObj);
	virtual ULONG STDMETHODCALLTYPE AddRef(void);
	virtual ULONG STDMETHODCALLTYPE Release(void);
	long m_nRefCount;
	// end: IUnknown

	// begin: ISampleGrabberCB
	STDMETHODIMP BufferCB(double SampleTime, BYTE* pBuffer, long BufferLen);
	STDMETHODIMP SampleCB(double SampleTime, IMediaSample* pSample);

	// end: ISampleGrabberCB

}; // class SampleGrabberCallback

//--------------------------------------------------------------------------
class ScanConverterCallback : public IUsgfwScanConverterPluginCB
{
public:
	ScanConverterCallback();
	~ScanConverterCallback();
	void SetUsgWnd(HWND wnd, int x, int y);
	void SetPlugin(IUsgfwScanConverterPlugin* plugin);

private:
	IUsgfwScanConverterPlugin* m_plugin;
	HWND m_usg_wnd;
	int m_usg_x;
	int m_usg_y;

public:

	// begin: IUnknown
	virtual HRESULT __stdcall QueryInterface(REFIID riid, void** ppObj);
	virtual ULONG STDMETHODCALLTYPE AddRef(void);
	virtual ULONG STDMETHODCALLTYPE Release(void);
	long m_nRefCount;
	// end: IUnknown

	// begin: IUsgfwScanConverterPluginCB

		// receives pointers to input and output media samples
	STDMETHOD(SampleCB) (THIS_
		IMediaSample* pSampleIn,
		IMediaSample* pSampleOut,
		int nOutX1,
		int nOutY1,
		int nOutX2,
		int nOutY2
		)
	{
		return S_OK;
	}

	// receives pointers to input and output sample buffers
	STDMETHOD(BufferCB) (THIS_
		PBYTE pBufferIn,
		int nInBufferLen,
		PBYTE pBufferOut,
		int nOutBufferLen,
		int nOutX1,
		int nOutY1,
		int nOutX2,
		int nOutY2
		)
	{
		return S_OK;
	};
	// receives pointers to input and intermediate sample buffers
	STDMETHOD(InInterimBufferCB) (THIS_
		PBYTE pBufferIn,
		int nInBufferLen,
		PBYTE pBufferInterim,
		int nInterimBufferLen,
		int nOutX1,
		int nOutY1,
		int nOutX2,
		int nOutY2
		)
	{
		return S_OK;
	}

	// receves pointers to input media sample and intermediatesample buffer
	STDMETHOD(InInterimSampleCB) (THIS_
		IMediaSample* pSampleIn,
		PBYTE pBufferInterim,
		int nInterimBufferLen,
		int nOutX1,
		int nOutY1,
		int nOutX2,
		int nOutY2
		)
	{
		return S_OK;
	}

	// receives pointers to output and intermediate sample buffers
	STDMETHOD(InterimOutBufferCB) (THIS_
		PBYTE pBufferInterim,
		int nInterimBufferLen,
		PBYTE pBufferOut,
		int nOutBufferLen,
		int nOutX1,
		int nOutY1,
		int nOutX2,
		int nOutY2
		);
	//{
	//	return S_OK;
	//}

	// receives pointers to output media sample and intermediate sample buffer
	STDMETHOD(InterimOutSampleCB) (THIS_
		PBYTE pBufferInterim,
		int nInterimBufferLen,
		IMediaSample* pSampleIn,
		int nOutX1,
		int nOutY1,
		int nOutX2,
		int nOutY2
		)
	{
		return S_OK;
	}

	// receives conversion parameter change pin index
	// if parameter is negative parameter was changed by some filter interface
	STDMETHOD(ParameterCB) (THIS_
		int nPin
		)
	{
		return S_OK;
	}
	// end: IUsgfwScanConverterPluginCB

}; // class ScanConverterCallback

//--------------------------------------------------------------------------

#define WM_MESSAGE_UPDATE_BITMAP	(WM_APP + 1)
#define WM_MESSAGE_PROBE_ARRIVE		(WM_APP + 2)
#define WM_MESSAGE_PROBE_REMOVE		(WM_APP + 3)
#define WM_MESSAGE_HID_FREEZE		(WM_APP + 4)
#define WM_MESSAGE_FREEZE_AFTER_SCANNING	(WM_APP + 5)

class CsampleDlg : public CDialog, public IUsgCtrlChangeCommon, public IUsgDeviceChangeSink, public CHidManager, public CControlSelector
{
public:
	CsampleDlg(CWnd* pParent = NULL);	// standard constructor
	~CsampleDlg();

	LONG number_of_RF_rows;

	// Dialog Data
	enum { IDD = IDD_SAMPLE_DIALOG };

protected:
	virtual void DoDataExchange(CDataExchange* pDX);	// DDX/DDV support

protected:
	HICON m_hIcon;

	// Generated message map functions
	virtual BOOL OnInitDialog();
	afx_msg HCURSOR OnQueryDragIcon();
	bool first_painted;
	void ShowWaitCursor();
	void ShowNormalCursor();

	DECLARE_MESSAGE_MAP()

private:
	int img_x, img_y, img_w, img_h;								// image position and size
	HWND usg_wnd;									// ultrasound output window
	IConnectionPoint* m_usg_device_change_cpnt;
	DWORD m_usg_device_change_cpnt_cookie;
	IUsgfw2* usgfw2;								// main library interface
	IProbe2* probe;									// current probe
	CComBSTR probe_display_name_bstr;				// device path
	IUsgMixerControl* mixer_control;				// B mixer control
	IUsgImageProperties* image_properties_b;		// B image properties
	IUsgScanLineProperties2* scan_line_properties_b;	// B scan line properties
	IUsgWindowRF* m_pUsgWindowRF;					// RF (radio frequency) data window
	IUsgQualProp* m_pUsgQualProp;					// interface for B mode FPS (frames per second)
	IUsgCineStream* m_pUsgCine;						// cine control interface
	IUsgCineStream* m_pUsgCineB;					// B mode cine control interface
	IUsgCineStream* m_pUsgCineRF;					// RF mode cine control interface
	IUsgCineSink2* m_pUsgCineSink;					// cine buffer control interface
	ISampleGrabberFilter* sample_grabber_filter;	// sample grabber control for desired stream (B mode RF) from that we get plugin interface
	ISampleGrabber* m_sample_grabber_plugin;		// plugin to that we set callback
	SampleGrabberCallback* m_sample_grabber_callback;	// sample grabber calback where we receive RF data
	IUsgScanType* scan_type_ctrl;			// Scanning type (standard/trapezoid/compound)
	IUsgDepth* depth_ctrl;				// Depth
	IUsgiContrast* b_icontrast_ctrl;			// B iContrast
	IUsgGain* b_gain_ctrl;			// B Gain
	IUsgTgc* tgc_ctrl;				// Time Gain Compensation (TGC)
	IUsgPower* b_power_ctrl;			// B Power
	IUsgViewArea* b_view_area_ctrl;		// B View Area
	IUsgDynamicRange* b_dynamic_range_ctrl;	// B Dynamic Range
	IUsgFocus* b_focus_ctrl;			// B Focus
	IUsgImageOrientation* b_image_orientation_ctrl;	// B Image Orientation
	IUsgSteeringAngle* b_steering_angle_ctrl;	// B Steering Angle angle (for linear probe)
	IUsgViewAngle* wideview_angle_ctrl;	// WideView angle
	IUsgCompoundAngle* compound_angle_ctrl;	// Compound angle
	IUsgCompoundFrames* compound_frames_ctrl;	// Compound frames number
	IUsgSamplingRate* sampling_rate_ctrl;		// Sampling Rate
	IConnectionPoint* usg_control_change_cpnt;	// connection point for notifications about changed control value
	DWORD usg_control_change_cpnt_cookie;		// cookie that is used to unadvise connection point
	IUsgScanConverterPlugin* scp;
	IUsgfwScanConverterPlugin* m_plugin;
	ScanConverterCallback* m_scan_converter_callback;

	// C:\rx: ScInterp (INTEGRATION.md, шаг 2)
	IUsgfwScanConverterPlugin4* m_plugin4 = NULL;
	ScInterpCallback* m_sc = NULL;
	std::wstring m_sc_ini;
	afx_msg LRESULT OnScRebuild(WPARAM, LPARAM);
	afx_msg LRESULT OnScKey(WPARAM, LPARAM);
	afx_msg LRESULT OnScSeries(WPARAM, LPARAM);		// C:\rx: реакция на F8 (заголовок + звук)
	ULONGLONG m_sc_title_hold = 0;					// до этого момента (GetTickCount64) ScUpdateTitle не трогает заголовок
	static void CALLBACK ScTitleTimerProc(HWND, UINT, UINT_PTR, DWORD);
	bool ScHandleKey(UINT vk);
	void ScUpdateTitle();
	void ScLoadKernelFromIni(const wchar_t* why);	// C:\rx 25.11: [kernel] lateral -> ядро F7
	IUsgfwScanConverterPlugin4* ScGetPlugin4FromFilter(IUnknown* filter, const wchar_t* tag);
	void ScQueryMediaTypes();		// GetCurrentMediaType для pin 0..3 -> лог и размер interim для колбэка
	std::wstring m_sc_mt_last;		// последний результат (лог только при изменении)
	bool m_sc_enabled = true;		// sc_interp.ini [sc] enable
	bool m_sc_layout = true;		// sc_interp.ini [view] layout
	// C:\rx: окно «Сравнение» и раскладка под размер изображения из sc_interp.ini [view]
	CScCompareWnd m_cmp_wnd;
	int rf_left_px = 550, rf_right_px = 750;	// область графика RF (было 550..750 в коде)
	void ScApplyLayout();
	// C:\rx: принудительное выключение пост-обработки Usgfw2 (TASK_rfdc_postproc_off.md)
	void ForcePostprocOff(const wchar_t* where);
	CStatic m_lblPostproc;			// постоянная строка «Постобработка: …» внизу главного окна
	bool m_pp_scale_logged = false;	// шкала FrameAvg get_Values уже записана в лог
	bool m_pp_bad = false;			// хоть одно прочитанное значение не «выключено» -> красным
	std::wstring m_pp_text;			// последний текст строки
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	// C:\rx: метки плотности линий и глубины (TASK_rfdc_meta_labels.md)
	void ScMetaUpdate(const wchar_t* why, bool forceLog);
	std::wstring m_meta_last;		// последняя строка «плотность=…, глубина=…» (лог только при изменении)
	CStatic m_lblInfo;				// вторая строка: «Плотность: …   Глубина: …   Лучей: …   Точек: …   Несовпадений размера: …»
	static void CALLBACK ScInfoTimerProc(HWND, UINT, UINT_PTR, DWORD);	// раз в секунду -> ScMetaUpdate

	// C:\rx 25.11 (TASK_rfdc_plan_mode.md ч.0.1): раскладка под рабочую область монитора
	bool m_rf_graph_shown = true;	// график RF рисуется (false — скрыт: не помещается или [view] show_rf_graph=0)
	std::wstring m_layout_note;		// «график RF скрыт: …» для строки статуса
	CRect m_status_rc;				// где три строки статуса (пусто — внизу окна, окно удлиняется)
	CStatic m_lblPlan;				// третья строка: «План …» / «План: нет …» + заметка о раскладке

	// C:\rx 25.11: режим плана (TASK_rfdc_plan_mode.md ч.1)
	enum ScPlanState { PS_IDLE = 0, PS_STEP, PS_SET_WAIT_MAP, PS_SET_SETTLE, PS_RECORD_WAIT, PS_OPERATOR, PS_WAIT, PS_MEASURE, PS_RECORD_INPUT };
	struct ScPlanSeriesRec { int series = -1; std::wstring folder; int step = 0; std::wstring label, density; long densityValue = 0;
		long depthMm = 0; std::wstring kernel; int beams = 0, points = 0; unsigned long pointTime = 0; double fps = 0;
		int frames = 0, framesWanted = 0, gaps = 0; std::wstring postproc, time; };
	ScPlan m_plan;
	ScPlanState m_plan_state = PS_IDLE;
	std::wstring m_plan_file;		// полный путь файла в running\ (пусто — плана нет)
	std::wstring m_plan_stem;		// имя файла без .json
	int m_plan_k = 0;				// индекс текущего шага (0..N-1)
	ULONGLONG m_plan_t0 = 0;		// начало ожидания текущего этапа (GetTickCount64)
	long m_plan_frames0 = 0;		// счётчик кадров input в начале этапа
	long m_plan_mis0 = 0;			// «несовпадений размера» в начале этапа
	long m_plan_rebuild0 = 0;		// m_sc_rebuild_count в начале шага set
	int m_plan_series_idx = -1;		// какую серию ждём (номер из WM_MESSAGE_SC_SERIES w=0)
	bool m_plan_series_started = false;
	std::vector<ScPlanSeriesRec> m_plan_series;
	std::vector<std::wstring> m_plan_warn;
	SYSTEMTIME m_plan_start{};
	std::wstring m_plan_cur_kernel;	// какое ядро выставил план (для meta/результата)
	long m_sc_rebuild_count = 0;	// сколько раз перестроена карта (OnScRebuild)
	long m_plan_last_frames = 0; ULONGLONG m_plan_last_frames_t = 0;	// контроль «кадры идут»
	ULONGLONG m_plan_poll_t = 0;	// последний опрос inbox
	bool m_plan_auto_paused = false;	// после аварийного стопа auto_run ждёт «OK» оператора
	std::wstring m_plan_root;		// C:\rx\plans (ini [plan] dir)
	CScPlanMsgWnd m_plan_msg;
	afx_msg LRESULT OnScPlan(WPARAM, LPARAM);
	static void CALLBACK ScPlanTimerProc(HWND, UINT, UINT_PTR, DWORD);
	void PlanTick();
	void PlanPollInbox();
	void PlanStartFile(const std::wstring& inboxPath);	// inbox -> running, разбор, старт
	bool PlanGetLimits(ScPlanLimits& lim, std::wstring& why);
	void PlanBeginStep();
	void PlanNextStep();
	void PlanFail(const std::wstring& reason);			// аномалия: стоп, failed\ + .error.txt, сообщение, сигнал
	void PlanFinish();									// done\ + .result.json
	void PlanWriteResult(const std::wstring& path, const wchar_t* status, const std::wstring& reason);
	bool PlanCheckAnomaly(std::wstring& why, bool checkFrames);
	void PlanUpdateStatus();
	std::string PlanSeriesMeta(const ScPlanStep& st);
	std::wstring PlanDir(const wchar_t* sub);
	bool PlanScanning(std::wstring* why);
	double PlanFps();
	std::wstring m_plan_status;		// строка «План …» (для лога — только при изменении)
	double m_plan_fps = 0; long m_plan_fps_f = 0; ULONGLONG m_plan_fps_t = 0;	// кадр/с input за последнюю секунду
	std::vector<std::wstring> m_plan_skip;	// файлы inbox, которые не удалось перенести (не брать снова)
	int m_plan_beams0 = 0, m_plan_points0 = 0;	// лучей/точек до смены плотности/глубины (п.2.3 TASK_rfdc_own_display.md)

	// C:\rx 25.11 (TASK_rfdc_own_display.md): вывод ScInterp в главном окне + замер производительности
	ScOwnDisplay m_own;
	bool m_own_on = false;			// [display] own / F4
	bool m_own_tiny = false;		// [display] native=tiny: микшер Usgfw2 выводит в маленький прямоугольник
	CRect m_tiny_rc;				// где маленькая картинка Usgfw2 (клиентские координаты)
	void ScOwnApply(const wchar_t* why);		// включить/выключить вывод ScInterp, прямоугольник микшера, карта
	void ScOwnBuildMap(const wchar_t* why);		// карта img_w x img_h «по габариту»
	void ScOwnSyncKernel();						// ядро вывода ScInterp = текущее (F6 — билинейное, иначе ядро F7)
	void ScApplyMixerRect(const wchar_t* why);	// SetOutputRect: full (img) или tiny
	bool ScMixerTinyWanted() const { return m_own_on && (m_own_tiny || m_aci_on) && !m_own_fallback; }   // 24.12: tiny also while the ACI chain is shown
	int m_mixer_tiny = -1;                      // 24.12: state set by the last ScApplyMixerRect (-1 not set)
	std::wstring ScOwnKernelId();
	std::wstring m_own_map_note;
	struct ScPerfSnap { ULONGLONG t = 0; long framesIn = 0; LONG bDrawn = 0; LONGLONG bScanned = 0; long long ownDrawn = 0, renderSumUs = 0, renderCnt = 0, renderMaxUs = 0;
		ULONGLONG proc100ns = 0, sysIdle = 0, sysKernel = 0, sysUser = 0; bool bOk = false; };
	struct ScPerfRates { double sec = 0, inFps = 0, bDrawnFps = 0, bScannedFps = 0, ownFps = 0, renderAvgMs = 0, renderMaxMs = 0, procPct = 0, procCores = 0, sysPct = 0; int cores = 0; bool bOk = false; };
	ScPerfSnap PerfSnap(int maxSlot);
	ScPerfRates PerfRates(const ScPerfSnap& a, const ScPerfSnap& b);
	std::wstring PerfText(const ScPerfRates& r);
	ScPerfSnap m_perf_prev;
	int m_cpu_cores = 1;
	CStatic m_lblPerf;				// четвёртая строка: замер
	// режим плана: measure
	ScPerfSnap m_meas_s0, m_meas_prev;
	std::vector<ScPerfRates> m_meas_samples;
	std::vector<std::string> m_plan_meas_json;	// готовые JSON-объекты замеров для result.json

	// C:\rx 25.11 (ArtUs Studio, шаг 1): версия Usgfw2 и длинная запись входа
	std::wstring m_usgfw_path, m_usgfw_ver;
	bool m_usgfw_found = false;
	void ScFindUsgfw2();					// найти загруженную Usgfw2.dll и её FileVersion (один раз, когда загружена)
	ScInputRecorder m_rec;
	CScScriptWnd m_rec_wnd;
	ScRecMeta m_rec_meta;
	std::vector<ScRecEvent> m_rec_events;
	int m_rec_step = -1;					// текущий шаг сценария
	double m_rec_total = 0;					// длительность, с
	bool m_rec_from_plan = false;
	bool m_rec_done = false;				// запись закончилась (для плана)
	ScInputRecorder::Stats m_rec_last;		// итог последней записи
	std::wstring m_rec_last_dir, m_rec_last_reason;
	bool RecStart(const std::wstring& label, const std::vector<std::pair<std::wstring, double>>& script, bool fromPlan, std::wstring* err);
	void RecTick();
	void RecStop(const std::wstring& reason);
	std::wstring RecStatusText();
	std::vector<std::string> m_plan_rec_json;	// записи входа (record_input) для result.json

	// C:\rx 25.11 (ArtUs Studio, шаг 2): адаптивное усреднение кадров (FA)
	CScFaPage m_fa_page;
	FaParams m_fa;
	bool m_fa_map = false;					// F3: карта движения поверх вывода ScInterp
	FaParams m_fa_preset[3];
	void ScFaLoadIni(const wchar_t* why);
	void ScFaSaveIni();
	void ScFaApply(const wchar_t* why, const wchar_t* msg, bool log = true);	// параметры -> вывод ScInterp, вкладка, ini; msg — видимое сообщение (или NULL)
	std::wstring ScFaMetricsText(bool forLog);
	// 24.12c (TASK_artus_studio_fa_single.md): one Frame Averaging tab for the picture on the screen, slider log once per stop, messages
	void ScFaLogParams(const wchar_t* why);
	void ScFaPageSync();                     // tab: ACI on -> [aci_fa] controls, off -> [fa]
	std::wstring ScAciFaLiveText();          // status line of the tab (ACI picture)
	std::wstring ScFaMapMsg(const wchar_t* why);
	void ScFaSliderMoved(bool aci, bool released);
	void ScFaSliderLog(const wchar_t* why);
	static void CALLBACK ScFaSlTimerProc(HWND, UINT, UINT_PTR, DWORD);
	bool m_fa_sl_aci = false, m_fa_sl_nat = false;
	enum { SC_MSG_INFO = 0, SC_MSG_WARN = 1, SC_MSG_ERROR = 2, SC_MSG_REC_START = 3, SC_MSG_REC_END = 4 };
	CStatic m_lblMsg;                        // 5th status line under the image: messages of the program (ini [display] messages)
	int m_msg_level = 0; ULONGLONG m_msg_until = 0;
	bool m_msg_overlay = false, m_msg_init = false;   // ini [display] messages=overlay: banners on the image as before
public:   // 24.12c: ScSysLine for the Settings tab
	std::wstring m_simd_ini = L"auto";                // ini [aci] simd (auto | avx2 | sse2) - item 8
	int m_thr_comp = 0, m_thr_aci = 4;                // threads in use (compound, ACI chain) - item 8
	std::wstring ScSysLine(bool shortForm);           // CPU, cores, SIMD path, GPU, driver, output (log / Settings tab)
	std::string ScSysJson();                          // header.json block "system"
	void ScMsgLine(const std::wstring& text, int level);              // the message line only (title set by the caller)
	void ScMsg(const std::wstring& text, int level, bool beep);       // title + message line (+ beep)
	void ScBanner(const std::wstring& text);                          // large text on the image - only with messages=overlay
	void ScMsgTick(ULONGLONG now);
	COLORREF ScMsgColor() const;
	void ScFaTick();						// раз в 200 мс: метрики на вкладке (0,5 с), [FA] в лог (2 с)
	ULONGLONG m_fa_metrics_t = 0, m_fa_log_t = 0, m_fa_zlog_t = 0;
	double m_fa_ms_avg = 0, m_fa_ms_max = 0, m_fa_log_sum = 0, m_fa_log_max = 0; long long m_fa_log_cnt = 0;
	afx_msg LRESULT OnScFa(WPARAM, LPARAM);

	// ACI-цепочка (11.12, ACI chain task of 11.12): тракт «как reference» по Hilbert I+Q -> вывод ScInterp
	CScAciPage m_aci_page;
	AciParams m_aci;
	bool m_aci_on = false;					// включена (F2 / галка / ini [aci] enabled)
	std::wstring m_aci_dir;				// папка профилей ([aci] dir, по умолчанию C:\rx\aci_chain)
	std::wstring m_aci_target_file;		// [aci] target
	std::wstring m_aci_apod_in_use;		// 17.12: [aci] apodization_in_use (set by hand; empty -> "unknown")
	std::wstring m_aci_calib_file;			// выбранный калибровочный профиль (полный путь); пусто — нет
	std::wstring m_aci_calib_note;			// «точный» / «ближайший …» / причина
	std::wstring m_aci_calib_key;			// датчик|частота|мощность|фокус, для которого выбран профиль
	bool m_aci_profiles_ok = false;
	ULONGLONG m_aci_tick_t = 0, m_aci_log_t = 0, m_aci_calib_t0 = 0;
	double m_aci_log_sum = 0, m_aci_log_max = 0; long long m_aci_log_cnt = 0;
	std::mutex m_aci_meta_lock;			// m_aci_meta_json: читается в потоке RF (StopRfWrite)
	std::string m_aci_meta_json;
	struct AciAcq { std::wstring probe; double freqMHz = 0; long power = 0; long focus = 0; long depth = 0; };
	AciAcq ScAciAcq();					// текущие датчик, частота, мощность, фокус, глубина (только чтение)
	AciAcq m_aci_calib_acq;				// на начало калибровки (имя файла и заголовок)
	static std::wstring ScAciProbeFile(const std::wstring& probe);	// имя датчика для имени файла
	static std::wstring ScAciFreqStr(double mhz);
	std::wstring ScAciLoadIni(const wchar_t* why);	// п.7: константы тоже; возвращает изменения констант (для сообщения F9)
	std::wstring ScAciTgcStr(const AciParams& p, const wchar_t* sep);
	std::wstring ScAciConstsStr();
	bool m_aci_consts_loaded = false;
	void ScAciSaveIni();
	bool ScAciSelectCalib(const wchar_t* why, bool force);	// выбрать P_cal по датчику/частоте/мощности/фокусу; true — профиль сменился
	void ScAciApplyStatsLog(const wchar_t* why);	// 15.12d: time of ScAciApply + ini writing statistics -> log
	void ScAciApply(const wchar_t* why, const wchar_t* msg, bool error = false, bool beep = true);	// -> вывод ScInterp, вкладка, ini, meta; msg — видимое сообщение + сигнал
	void ScAciSetOn(bool on, const wchar_t* why);
	// 22.12e (TASK_artus_studio_pc_hilbert.md): I/Q source of the ACI path - point 3 (Angle apodization output, 16 bit) + Hilbert on the PC
	// (AciHilbert, ini [aci] iq_source=pc, default) or point 4 (device Hilbert I+Q, iq_source=device); hilbert_shift_samples (default 3)
	bool m_iq_pc = true;                    // ini [aci] iq_source
	int m_hilb_shift = 3;                   // ini [aci] hilbert_shift_samples (-16..16)
	bool m_iq_init = false;                 // the point set by iq_source after start (slow tick, when the RF source control exists)
	std::wstring m_iq_why = L"start";       // reason shown when the slow tick sets the point (start / F9)
	AciHilbert m_hilb;                      // RF thread (ProcessSample)
	std::vector<uint8_t> m_hilb_buf;        // RF thread: the point 4 layout of the last point 3 frame
	std::atomic<long long> m_hilb_bad{ 0 }; // point 3 frames not converted (sizes)
	int ScIqPoint() const { return m_iq_pc ? 3 : 4; }
	bool ScIqPointOk() const { return rf_data_source_point_id == 3 || rf_data_source_point_id == 4; }
	static std::wstring ScIqPointName(int point);
	void ScIqSourceSet(bool pc, const wchar_t* why, bool switchPoint);   // list / RF Controls / start / ACI on
public:
	void ScIqSourceFromRfControls(int point);   // CRFControls: point 3 / 4 chosen there -> the ACI tab list follows
	void ScRendererSet(int r, const wchar_t* why);   // 24.12 (TASK_artus_studio_speed2.md, 2.3): Settings tab - 0 GDI, 1 Direct3D 11; ini [display] renderer
	int ScRendererActive() { return m_own.RendererActive(); }
private:
	// 16.12 (rfwin_ui3, item 1): RF window = full frame while the ACI chain (F2) is on
	bool ScRfWinRead(ScRfWin& cur, ScRfWin& full, long& depth);	// false: no IUsgWindowRF
	void ScRfWinEnsure(const wchar_t* why);					// set the full window if it differs (message + beep + log)
	std::wstring ScRfWinStatus(const AciStatus& s);		// ACI tab status: window, I+Q frame size, warning
	ScRfWin m_rfwin_refused;								// target the SDK did not accept (not retried until the target changes)
	std::atomic<long> m_rf_start_depth_mm{ 0 };			// 23.12: start depth of the RF window, mm (ScRfWinRead; z0 of the ACI geometry)
	bool m_rfwin_first = true;
	bool m_clip_checked = false; ULONGLONG m_clip_check_t = GetTickCount64() + 3000;	// 16.12 item 4: clipped texts -> log once, 3 s after start
	std::wstring m_ini_migrate_note; bool m_ini_migrate_shown = false;	// 17.12: old ini names renamed at start / F9 (ScAciCompat.h) - title + beep once
	bool m_test_no_device = false, m_test_no_device_shown = false;	// 16.12: ini [test] no_device=1 (interface snapshots, Usgfw2 not opened)								// first check after start: the window restored from the program ini
	void ScAciCalibStart();
	void ScAciTick();						// раз в 200 мс: смена датчика/частоты/фокуса -> профиль; состояние на вкладке (0,5 с); [ACI] в лог (2 с)
	std::string ScAciJson();				// блок aci для header.json (UTF-8)
	std::wstring ScAciStatusText(bool forLog);
	afx_msg LRESULT OnScAci(WPARAM, LPARAM);
	afx_msg LRESULT OnScAciCalib(WPARAM, LPARAM);
	// 18.12 (TASK_artus_studio_calibration_tab.md): Calibration tab - ScCalibRun.cpp
	CScCalibPage m_cal_page; int m_cal_tab_idx = -1;
	ScCalRun m_cal;
	std::vector<FREQUENCY3> m_cal_freqs; std::vector<double> m_cal_focus_mm; std::vector<long> m_cal_powers; std::vector<std::pair<std::wstring, long>> m_cal_dens;
	bool m_cal_grid_sdk = false; int m_cal_npoints = 0;
	std::wstring m_cal_root;                // ini [calib] dir (C:\rx\calib)
	double m_cal_depth_mm = 50, m_cal_qc_corr = 0.99, m_cal_qc_excl = 0.10, m_cal_qc_env = 0.5, m_cal_excl_db = 3;
	// 18.12d (TASK_artus_studio_calib_strip.md): narrow central strip (ini [calib] strip_mm, strip_x_mm); live uniformity while Continue is awaited
	double m_cal_strip_mm = 8, m_cal_strip_x_mm = 0;
	ULONGLONG m_cal_strip_t = 0; bool m_cal_strip_wait = false; int m_cal_strip_id = 0, m_cal_strip_last = -1;
	ScCal::StripStats m_cal_strip; int m_cal_strip_c0 = 0, m_cal_strip_c1 = 0;
	void ScCalStripOverlay(bool on);
	std::vector<std::wstring> m_cal_ini_freq_off, m_cal_ini_focus, m_cal_ini_focus_on, m_cal_ini_power_on, m_cal_ini_dens;
	std::wstring m_cal_active_dir, m_cal_active_note; ScCal::SetInfo m_cal_active; bool m_cal_active_ok = false;
	std::wstring m_cal_probe_seen; ULONGLONG m_cal_idle_t = 0;
	ScCal::Pick m_aci_pick; std::wstring m_aci_pick_str, m_aci_calib_mode;	// profile choice from the active set (or fallback)
	// 21.12 (TASK_artus_studio_aci_noise_floor.md): P_use = max(P_cal, N + noise_margin_db) after Blend; ini [aci] noise_margin_db (0 = off, 0..30)
	double m_aci_noise_margin = 10;
	// 25.12 (TASK_artus_studio_noise.md, item 2): ini [aci] noise_band_fix (0 default: the formula darkens tissue 15..28 dB above noise, see report)
	bool m_aci_band_fix = false;
	std::wstring m_trk_thin_note;			// 25.12 item 5: last "Subframe rate 90/s: tracking uses every second set" (empty - off)
	bool m_aci_noise_on = false;			// floor applied to the current P_cal (noise profile found, margin > 0)
	double m_aci_noise_from = -1;			// first z where P_use > P_cal, mm (-1 - nowhere)
	int m_aci_noise_raised = 0;			// raised samples of P_cal
	std::wstring m_aci_noise_file, m_aci_noise_note;
	std::wstring ScAciNoiseStr();			// "noise floor on, margin 10 dB, from 37.50 mm (...)" / "no noise profile: no floor" / "noise floor off"
	// 25.12 (TASK_artus_studio_noise.md, item 1): Noise reduction - N(z) only for the exact frequency and density of the active set
	AciProfile m_aci_nr_noise;				// N(z) given to the chain (empty - not applied)
	std::wstring m_aci_nr_file, m_aci_nr_why;	// file / reason why there is none
	std::wstring m_aci_nr_freq, m_aci_nr_dens;	// frequency and density of the choice (for the status line)
	bool m_nr_sl_pending = false;			// slider moved, log line not written yet
	std::wstring ScNrStr();					// "Noise reduction 50 % (N: noise_..._10MHz_High.csv)" / "Noise reduction: no noise profile for ... - not applied"
	void ScNrSliderMoved(bool released);	// a slider step: applied at once; log + ini once, 250 ms after the last step or at release
	void ScNrSliderLog(const wchar_t* why);
	static void CALLBACK ScNrSlTimerProc(HWND h, UINT, UINT_PTR id, DWORD);
	void ScCalInit();
	void ScCalLoadIni();
	void ScCalSaveIni();
	void ScCalBuildGrid(const wchar_t* why);
	void ScCalSyncIniVals();                // 18.12c: m_cal_ini_* = grid on the screen
	void ScKeyHookInstall();                // 18.12c: F keys from every element of the main window
	void ScKeyHookRemove();
	bool m_cal_status_expected = false;     // 18.12c: status still says "expected values"
	void ScCalMakePoints(std::vector<ScCalPoint>& pts, std::vector<ScCalAir>& air);
	void ScCalUpdateCounts();
	std::wstring ScCalHeaderText();
	void ScCalUpdateActive(const wchar_t* why);
	void ScCalMsg(const std::wstring& s, bool error, bool beep = true);
	void ScCalStart(ScCalKind kind);
	void ScCalAbort(const wchar_t* why);
	void ScCalTick();
	bool ScCalApplyPoint(const FREQUENCY3& f, long dens, double focusMm, int powerTag, long& powerAct, double& focusAct, std::wstring& err);
	bool ScCalSave(std::wstring& err);
	std::wstring ScCalRestore();
	bool ScCalForce(std::wstring& err);
	bool ScCalRfFull(std::wstring& note);
	void ScCalPrompt();
	void ScCalNext();
	void ScCalFinish(bool aborted, const wchar_t* why);
	std::wstring ScCalFinishPhantom(bool aborted);
	std::wstring ScCalWriteAir(bool aborted);
	void ScCalWriteSummary(const wchar_t* stage, bool aborted);
	bool ScCalReportPng(std::wstring& note);
	std::wstring ScCalPointName(const ScCalPoint& p, bool file);
	std::wstring ScCalProgress();
	afx_msg LRESULT OnScCalTab(WPARAM, LPARAM);
	afx_msg LRESULT OnScCalGrab(WPARAM, LPARAM);
	afx_msg LRESULT OnScCalStrip(WPARAM, LPARAM);   // 18.12d
	afx_msg LRESULT OnScCalCalc(WPARAM, LPARAM);
	// LCC (15.12, C:\rx\TASK_artus_studio_lcc.md): ini [lcc], F12 A/B, header.json blocks lcc and device
	std::wstring ScLccLoadIni(const wchar_t* why);	// returns changes ("ERROR ..." if invalid) for the F9 message
	void ScLccSaveIni();
	// 15.12d A3: Detail DR per line density (ini [lcc] detail_dr_<density>)
	long m_lcc_density = -1;						// LINE_DENSITY_* of B mode (-1: not known yet -> High)
	double m_lcc_det_base = 78;						// ini [lcc] detail_dr (High, base of the defaults)
	std::map<long, double> m_lcc_det;				// Detail DR set for a density (ini or slider)
	static std::wstring ScLccDensKey(long dens);	// "detail_dr_high", "detail_dr_medium", "detail_dr_low", ...
	double ScLccDetailFor(long dens, const LccConsts& c);
	void ScLccDensityChanged(long dens, const wchar_t* why);
	afx_msg LRESULT OnScTestDensity(WPARAM, LPARAM);
	bool m_lcc_consts_loaded = false;
	std::wstring ScLccStr(const LccParams& p);		// "LCC ON (k 0.68, knee 12 dB, window 1.5 mm, box 67x13)"
	std::string ScLccJson();						// block lcc for header.json (UTF-8)
	std::string ScDeviceJson();						// block device for header.json (main thread only: SDK calls)
	std::string m_device_meta_json;					// under m_aci_meta_lock (read in StopRfWrite)
	std::string m_sys_meta_json;					// 24.12c: block system, under m_aci_meta_lock
	std::string m_lcc_meta_json;					// under m_aci_meta_lock
	ULONGLONG m_lcc_banner_until = 0;				// repaint the image when the F12 banner expires
	ULONGLONG m_device_json_t = 0;
	double m_lcc_geom_dz = 0, m_lcc_geom_dx = 0;	// last I/Q geometry (for box widths in header.json)
	void ScLccToggle(const wchar_t* why);			// F12: LCC on/off + banner on the image + beep
	// 15.12b (C:\rx\TASK_artus_studio_fa_lcc2_ui.md): frame averaging in the ACI chain, Freeze recompute, tint, dark interface
	AciFaParams m_aci_fa;
	std::wstring ScAciFaLoadIni(const wchar_t* why);	// ini [aci_fa]; returns changes / "ERROR ..."
	void ScAciFaSaveIni();
	std::wstring ScAciFaStr();
	std::wstring ScAciFaParamStr();					// 15.12c: all [aci_fa] values in one line (log, F9)
	void ScAciFaApply(const wchar_t* why, bool banner);	// banner: large mode name on the image + message + beep
	std::string ScAciFaJson();						// block aci_fa for header.json (with "view": tint, dark_ui)
	// 18.12 (C:\rx\TASK_artus_studio_compound.md): rolling spatial compound in the ACI chain, ini [compound], Shift+F3 Corrected / Naive
	AciCompParams m_comp;
	std::wstring ScCompLoadIni(const wchar_t* why);	// returns changes / errors (for the F9 message)
	void ScCompSaveIni();
	void ScCompApply(const wchar_t* why, const wchar_t* msg, bool beep = true);	// to the display, tab, ini, header.json; message + beep
	std::wstring ScCompParamStr();
	std::wstring ScCompStatusLine(const AciCompStatus& s);
	std::wstring ScCompGateStr(const AciCompStatus& s);	// 21.12 motion gate: status part
	std::wstring ScCompRuleStr(const AciCompStatus& s);	// 22.12b compound rule: status part
	void ScCompCycleRule(const wchar_t* why);		// 22.12b Ctrl+F3: Mean -> SDK pyramid -> Pyramid dB -> Mean
	// 22.12d (TASK_artus_studio_compound_panel.md, section 3): tab "Compound" (presets, motion compensation, sliders, Hold to compare)
	CScCompPage m_comp_page;
	std::wstring m_comp_preset = L"tracking";		// ini [compound] preset: last chosen preset (CScCompPage::PresetName)
	std::wstring m_comp_user[2];					// ini [compound] preset_user1 / preset_user2 (CScCompPage::PresetText)
	bool m_comp_hold = false;						// Hold to compare is down
	void ScCompPageSync();							// values + preset name on the Compound tab
	bool ScCompPresetModified();					// settings named by the last preset differ from m_comp
	std::wstring ScCompPageStatus(const AciCompStatus& s);	// status line of the Compound tab
	void ScCompMsg(const wchar_t* why, const std::wstring& msg, UINT beep = MB_OK);	// title message + beep + log, nothing applied
	void ScCompPageMsg(WPARAM w, LPARAM l);			// WM_MESSAGE_SC_ACI 14..19 from the Compound tab
	std::wstring m_gate_noise_file = L"?";				// 21.12 motion gate: noise_*.csv given to m_own ("" - none, "?" - not chosen yet)
	std::string ScCompJson();						// block compound for header.json
	std::string m_comp_meta_json;					// under m_aci_meta_lock
	std::atomic<long long> m_aci_sub_other{ 0 };	// Hilbert I+Q frames with nSubFrameIndex != 0 (21.12: given to the ACI chain with their own beam vectors)
	std::atomic<int> m_aci_sub_last{ 0 };
	std::atomic<long long> m_aci_sub_bad{ 0 };		// 21.12: nSubFrameIndex >= SubFramesNumber of the format (not given)
	std::atomic<int> m_aci_sub_n{ 1 };				// 21.12: SubFramesNumber of the last I+Q frame
	// 21.12 (TASK_artus_studio_compound_live_fix.md): own output watchdog - no output > 0.5 s while frames arrive -> Usgfw2 picture shown
	void ScOwnWatchdog(ULONGLONG now);
	bool m_own_fallback = false;					// own window hidden, Usgfw2 picture (full) shown until the own output draws again
	ULONGLONG m_own_fallback_t = 0;					// when the Usgfw2 picture was switched on
	std::wstring m_own_fallback_why;				// reason shown in the status line / title
	long long m_wd_drawn = -1; ULONGLONG m_wd_drawn_t = 0;	// last own output counter and when it changed
	long long m_wd_in = -1; ULONGLONG m_wd_in_t = 0;		// last input counter (I+Q or ScInterp input) and when it changed
	bool m_wd_aci = false;							// mode of the counters above (ACI / ScInterp)
	ULONGLONG m_comp_log_t = 0;
	std::string m_aci_fa_meta_json;				// under m_aci_meta_lock
	std::wstring ScViewLoadIni();	// 15.12d: returns palette changes / errors for the F9 message							// ini [display] dark_ui, tint_enabled, tint_rgb
	bool m_dark_ui = true, m_dark_applied = false, m_tint = false;
	double m_tint_rgb[3] = { 0.87, 0.91, 1.00 };
	std::wstring m_aci_fa_key;						// probe|frequency|power|focus|depth|density: change -> averaging anew

public:
	IUsgDataView* data_view;						// data view from probe
	IUsgDataSourceRF* m_pUsgDataSourceRF;		       // interface to set desired RF (radio frequency) data type
	IUsgTransmitPulses* ch_tx_pulses_ctrl;             // transmit pulses interface to program channel data transmits
	IUsgFramesProportion* ch_b_frames_to_channel_ctrl; // interface to programm proportion between B frames and Channel data frames
	IUsgAfe* ch_afe_ctrl;                              // AFE programming interface
	IUsgAgc* ch_agc_ctrl;					           // AGC programming interface	
	IUsgArbitraryBeams* ch_arbitrary_beams_ctrl;       // interface to programm arbitrary scanning beams for channel mode
	IUsgTransmitDelays* ch_transmit_delays_ctrl;       // interface to programm custom transmit delays for channel mode
	IUsgChannelMapping* ch_active_channels_ctrl;       // interface to programm active channnels for channel mode
	IUsgProbeFrequency3* b_frequency_ctrl;	// B Frequency
	IUsgLineDensity* b_lines_density_ctrl;	// B Lines Density

	// CD Doppler controls
	IUsgDopplerWindow* cd_doppler_window_ctrl;         // CD Doppler Window control
	IUsgLineDensity* cd_lines_density_ctrl;	           // CD Doppler Lines Density control
	IUsgStreamEnable* pUsgStreamEnableCD;			   // CD Doppler mode RF stream enabler
	IUsgStreamEnable* pUsgStreamEnableB;               // B mode RF stream enabler 
	IUsgScanLineProperties2* scan_line_properties_cd;  // CD scan line properties
	IUsgImageProperties* image_properties_cd;          // CD image properties
	IUsgDopplerPRF* cd_doppler_prf_ctrl;               // CD Doppler PRF Control
	IUsgDopplerPacketSize* cd_doppler_packet_size_ctrl;// CD Doppler PacketSize Control
	IUsgProbeFrequency3* cd_frequency_ctrl;            // CD Doppler Frequency Control
	IUsgGain* cd_gain_ctrl;							   // CD Doppler Gain Control
	IUsgCineStream* m_pUsgCineCDRF;					// CDRF mode cine control interface
	ISampleGrabberFilter* sample_grabber_filterCD;	// sample grabber control for desired stream (CD mode RF) from that we get plugin interface
	ISampleGrabber* m_sample_grabber_pluginCD;		// plugin to that we set callback
	SampleGrabberCallbackCD* m_sample_grabber_callbackCD;	// sample grabber calback where we receive CDRF data
	IUsgCineStream* m_pUsgCineRFBCDPW;					// CD RF mode cine control interface
	IUsgDopplerSteerAngle* cd_steering_angle_ctrl;      // CD Doppler Steering Angle Control
	IUsgDataSourceRF* m_pUsgDataSourceCDRF;		       // interface to set desired CD RF (radio frequency) data type

	// PW mode control
	IUsgScanLineSelector* pw_line_ctrl;                // PW line selector  
	IUsgDopplerSampleVolume* pw_sample_volume_ctrl;    // PW sample volume control
	IUsgDopplerPRF* pw_doppler_prf_ctrl;               // PW prf control 
	IUsgGain* pw_gain_ctrl;                            // PW gain control 
	IUsgProbeFrequency3* pw_frequency_ctrl;			   // PW Doppler Frequency Control
	IUsgDopplerSteerAngle* pw_steering_angle_ctrl;	   // PW Doppler Steering Angle Control
	IUsgCineStream* m_pUsgCinePWRF;					   // PWRF mode cine control interface
	IUsgStreamEnable* pUsgStreamEnablePW;              // PW stream enabler 


	bool flagCDRF = false;                             // active CF RF stream flag
	bool flagPWRF = false;							   // active PW RF stream flag

	LONG m_nline1CD;                                   // CD Window start line   
	LONG m_nline2CD;								   // CD Window end line   
	LONG m_ndepth1CD;								   // CD Window start depth 
	LONG m_ndepth2CD;								   // CD Window end depth 
	LONG m_nLineIndex;								   // the index of RF line inside B mode RF window
	LONG m_nLineIndexCD;							   // the index of CD line inside CD window
	LONG m_nPacketIndexCD;							   // the index of Packet of selected beam for CD RF stream

	int m_probe_idx;
	void CreateUsgControl(IUsgDataView* data_view, const IID& type_id, ULONG scan_mode, ULONG stream_id, void** ctrl);
	void CreateUsgControls();
	void ReleaseUsgControls(bool final_release);
	void LoadUsgValues(CString fn, bool show_error_messages);
	void SaveUsgValues(CString fn);
	void WriteSettingsInt(CString section, CString key_name, int val, CString fn);
	void WriteSettingsFloat(CString section, CString key_name, float val, CString fn);
	CString GetSettingsFn();
	void InitializeUserInterfaceControls();
	void EnableDisableUserInterfaceControls();
	void EnableCtrl(CWnd* wnd, int id, BOOL enable);
	BOOL IsEnabledCtrl(CWnd* wnd, int id);
	BOOL HaveProbe();
	BOOL IsRun();
	BOOL HaveRf();
	BOOL HaveCh();
	BOOL HaveCdRf();
	BOOL HavePwRf();

	template<class T> void CtrlSetPrevNext(T* ctrl, int dir);

	int DepthGet();
	int DepthGetMax();
	void DepthUpdateGUI();
	void DepthSetPrevNext(int dir);

	void B_iContrastUpdateGUI();
	void B_iContrastSetByIdx(int idx);
	void B_iContrastGet3(LONG& cur, LONG& count, LONG& idx);
	bool B_iContrastIsSupported();

	void B_GainUpdateGUI();
	void B_GainSetByIdx(int idx);
	void B_GainGet3(LONG& cur, LONG& count, LONG& idx);

	int tgc_controls_count;
	int TGC_ControlPointsGetCount();
	void TgcUpdateGUI();
	int TGC_ControlPointGetDepth(int idx);
	int TGC_ControlPointGetValue(int idx);
	int TGC_ControlPointGetValuesCount();
	void TGC_SetByIdx(int ctrl_idx, int val_idx);

	void B_PowerUpdateGUI();
	void B_PowerSetByIdx(int idx);
	void B_PowerGet3(LONG& cur, LONG& count, LONG& idx);

	void B_FrequencyUpdateGUI();
	void B_FrequencyGet(int& freq, int& thi);
	void B_FrequencySetPrevNext(int dir);

	void B_ViewAreaSetPrevNext(int dir);
	void B_ViewAreaUpdateGUI();
	LONG B_ViewAreaGet();

	void B_DynamicRangeSetPrevNext(int dir);
	void B_DynamicRangeUpdateGUI();
	LONG B_DynamicRangeGet();

	void B_LinesDensityUpdateGUI();
	void B_LinesDensitySetPrevNext(int dir);
	void B_LinesDensitySet(LONG val);
	LONG B_LinesDensityGet();

	void B_FocusUpdateGUI();
	void B_FocusSetPrevNext(int dir);
	void SetSingleStaticFocus();
	int B_FocusGet();

	bool B_ChangeScanDirectionGet();
	void B_ChangeScanDirectionUpdateGUI();
	int B_RotationAngleGet();

	void B_SteeringAngleUpdateGUI();
	void B_SteeringAngleSetPrevNext(int dir);
	LONG B_SteeringAngleGet();
	bool B_SteeringAngleAvailable();

	void WideViewAngleUpdateGUI();
	void WideViewAngleSetPrevNext(int dir);
	LONG WideViewAngleGet();
	bool WideViewAngleAvailable();

	void CompoundAngleUpdateGUI();
	void CompoundAngleSetPrevNext(int dir);
	LONG CompoundAngleGet();
	bool CompoundAngleAvailable();

	bool compound_frames_enabled;
	void CompoundFramesUpdateGUI();
	void CompoundFramesSetPrevNext(int dir);
	LONG CompoundFramesGet();
	bool CompoundFramesAvailable();

	int m_nSubFrameIndex;
	void CompoundSubframeCheckRange();
	void CompoundSubframeUpdateGUI();
	void CompoundSubframeSetPrevNext(int dir);
	int CompoundSubframeGet();

	void ScanTypeUpdateGUI();
	void ScanTypeSet(int id);
	LONG ScanTypeGet();

	// CD Doppler mode control
	void CD_PRF_Set(int dir);
	void CD_PRF_Get(LONG& prf);
	void CD_PRFUpdateGUI();

	void CD_PacketSize_Set(int dir);
	void CD_PacketSize_Get(LONG& ps);
	void CD_PacketSizeUpdateGUI();

	void CD_LinesDensity_Get(LONG& ld);
	void CD_LinesDensityUpdateGUI();
	void CD_LinesDensity_Set(int dir);

	void CD_Frequency_Get(LONG& freq);
	void CD_Frequency_Set(int dir);
	void CD_FrequencyUpdateGUI();

	void CD_GainSetByIdx(int idx);
	void CD_GainGet3(LONG& cur, LONG& count, LONG& idx);
	void CD_GainUpdateGUI();

	void CD_SteeringAngleSetPrevNext(int dir);
	void CD_SteeringAngleUpdateGUI();
	void CD_SteeringAngleGet(int& sta);

	void CD_WindowSize(int dx, int dy);
	void CD_WindowMove(int dx, int dy);

	// PW Doppler mode control
	void PW_GainSetByIdx(int idx);
	void PW_GainGet3(LONG& cur, LONG& count, LONG& idx);
	void PW_GainUpdateGUI();

	void PW_Frequency_Set(int dir);
	void PW_Frequency_Get(LONG& freq);
	void PW_FrequencyUpdateGUI();

	void PW_SteeringAngleGet(int& sta);
	void PW_SteeringAngleUpdateGUI();
	void PW_SteeringAngleSetPrevNext(int dir);

	void PW_PRF_Set(int dir);
	void PW_PRFUpdateGUI();
	void PW_PRF_Get(LONG& prf);

	void PW_SampleVolumeSize(int dy);
	void PW_SVUpdateGUI();
	void PW_SampleVolumeGet(int& sv);
	void PW_SampleVolumeMove(int dy);
	void PW_LineSetPrevNext(int dir);

	HDC paint_hdc;					// device context for painting on-ultrasound graphics
	HBITMAP paint_hbmp;				// painting bitmap
	CRITICAL_SECTION paint_cs;		// on-ultrasound painting critical section
	void UpdateAlphaBitmap();		// function to update on-ultrasound graphics
	void DrawBImage(HDC& hdc, int x1, int y1, int x2, int y2);		// paint graphics for B mode image
	void DrawCDImage(HDC& hdc, int x1, int y1, int x2, int y2);		// paint graphics for B+CD mode image
	void DrawBPWImage(HDC& hdc, int x1, int y1, int x2, int y2);    // paint graphics for B+PW mode image

	void UpdateDopplerRfSourceRadioButtons(CWnd* dlg, int id);
	void CdPwRfDataSourceUpdateGui();

	CRITICAL_SECTION paint_rf_data_cs;		// RF data painting critical section
	int rf_data_source_point_id;			// identifier of RF data source
	int cdpwrf_data_source_point_id;		// identifier of CD RF data source

	INT16* rf_data_i_arr;				// array of I RF data
	void SetRfDataSourceByPointId(int point_id);
	void SetCdPwRfDataSourceByPointId(int point_id);
	int GetCdRfDataSourceByPointId();

	int GetRfDataSourceByPointId();
	void RfDataSourcePointUpdateGui();

	INT16* rf_data_i_arr_full;		    // array of I RF data + all rows
	CString rf_data_file_name;			// RF data file name
	CString ch_data_file_name;			// RF data file name
	FILE* rf_data_file_handle;          // RF data file handle
	FILE* ch_data_file_handle;
	bool write_ch_header;              // write header info only once to file flag 
	bool channel_data;				   // flag if channel mode is active		
	bool flag_ch_beam_vectors_exist;   // flag if scanning mode is default/custom
	bool m_fChannelModeSupported;      // flag if channel mode is supported
	INT16* rf_data_q_arr;				// array of Q RF data
	int rf_data_i_len;					// the length of I RF data array
	int rf_data_q_len;					// the length of I RF data array
	bool rf_iq_autofit;
	double rf_data_i_scale;				// calculated scale
	double rf_data_q_scale;
	double rf_data_i_scale2;			// additional scale selected from the user interface
	double rf_data_q_scale2;
	void PaintArr(CDC& dc, COLORREF clr, int x1, int y1, int x2, int y2, INT16* arr, int len, double scale, int start_depth);
	void UpdateScale(int x1, int y1, int x2, int y2, INT16* arr, int len, double& scale);
	void UpdateIScaleGUI();
	void UpdateQScaleGUI();
	void ShowHideQScaleControls();
	void ChannelRFControlsUpdateGUI();

public:
	// IUnknown
	STDMETHODIMP_(ULONG) AddRef();
	STDMETHODIMP_(ULONG) Release();
	STDMETHODIMP QueryInterface(REFIID riid, void** ppv);
	ULONG m_refCount;

public:

	// IDispatch
	virtual HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* pctinfo);
	virtual HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT itinfo, LCID lcid, ITypeInfo** pptinfo);
	virtual HRESULT STDMETHODCALLTYPE GetIDsOfNames(const IID& riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid, DISPID* rgdispid);
	virtual HRESULT STDMETHODCALLTYPE Invoke(DISPID dispIdMember, const IID& riid, LCID lcid, WORD wFlags, DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo, UINT* puArgErr);

public:

	// IUsgCtrlChangeCommon
	virtual HRESULT STDMETHODCALLTYPE OnControlChanged(REFIID riidCtrl, ULONG scanMode, LONG streamId, IUsgControl* pControlObj, LONG dispId, LONG flags)
	{
		return S_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE OnControlChangedBSTR(BSTR ctrlGUID, LONG scanMode, LONG streamId, IUsgControl* pControlObject, LONG dispId, LONG flags);

public:

	// IUsgDeviceChangeSink
	virtual HRESULT STDMETHODCALLTYPE OnProbeArrive(IUnknown* pUsgProbe, ULONG* reserved);
	virtual HRESULT STDMETHODCALLTYPE OnBeamformerArrive(IUnknown* pUsgBeamformer, ULONG* reserved);
	virtual HRESULT STDMETHODCALLTYPE OnProbeRemove(IUnknown* pUsgProbe, ULONG* reserved);
	virtual HRESULT STDMETHODCALLTYPE OnBeamformerRemove(IUnknown* pUsgBeamformer, ULONG* reserved);
	virtual HRESULT STDMETHODCALLTYPE OnProbeStateChanged(IUnknown* pUsgProbe, ULONG* reserved);
	virtual HRESULT STDMETHODCALLTYPE OnBeamformerStateChanged(IUnknown* pUsgBeamformer, ULONG* reserved);

public:
	void WriteToLog(CString str);
	void DisplayChangedParam(BSTR ctrlGUID, LONG scanMode, LONG streamId, IUsgControl* pControlObject, LONG dispId, LONG flags);
	void SetRFDataI32(INT16* arr, int len);
	void SetRFDataI16(INT16* arr, int len);
	void SetRFDataQ32(INT16* arr, int len);
	void SetRFDataI32_full_frame(PULTRASOUNDRF_INFO pFrameInfo, PBYTE pBuffer, int flag, int nSubFrameIndex);
	void PaintRFData();

	void ProcessSample(PBYTE pBuffer, int nBufferLen, PULTRASOUNDRF_INFO pFrameInfo, int nSubFrameIndex, bool updateGUI);
	void ProcessSample(PBYTE pBuffer, int nBufferLen, PULTRASOUNDRF_CH_INFO pFrameInfo, int nSubFrameIndex, bool updateGUI);

public:
	void FreezeRun();
	bool IsFreeze();
	afx_msg void OnBnClickedFreezeButton();
	afx_msg void OnClose();
	afx_msg BOOL OnQueryEndSession();
	afx_msg void OnEndSession(BOOL bEnding);

	afx_msg void OnPaint();
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual bool ProcessControlCommand(int id, int dx);

	void RF_LineMove(int dx);
	void RF_LineUpdateGUI();
	void RF_LineGet2(int& cur, int& count);
	void RF_LineSetByPoint(int x, int y);
	void CD_LineGet2(int& cur, int& count);
	void CD_LineUpdateGUI();
	void CD_LineSetByPoint(int x, int y);
	void CD_LineMove(int dx);
	void CD_PacketSelect(int dx);
	void CD_PacketGet2(int& pckt, int& count);
	void CD_PacketIndexUpdateGUI();

	void IScaleSetPrevNext(int dx);
	afx_msg void OnBnClickedIScalePrevButton();
	afx_msg void OnBnClickedIScaleNextButton();
	void QScaleSetPrevNext(int dx);
	afx_msg void OnBnClickedQScalePrevButton();
	afx_msg void OnBnClickedQScaleNextButton();
	afx_msg LRESULT OnUpdateBitmapMessage(WPARAM w, LPARAM l);
	afx_msg LRESULT OnProbeArriveMessage(WPARAM w, LPARAM l);
	afx_msg LRESULT OnProbeRemoveMessage(WPARAM w, LPARAM l);
	void UpdateBitmap();

public:
	void RF_WindowMove(int dx, int dy);
	void RF_WindowSize(int dx, int dy);
	void RF_WindowUpdatePosition();
	void UpdateChannelControls();
public:
	afx_msg void OnTimer(UINT_PTR nIDEvent);		// timer to update FPS indicators
	void StartTimer(void);
	void StopTimer(void);
	int m_nTimer;
	LARGE_INTEGER fps_time;

	int m_nFramesNumberRF;		// the nummber of received RF samples in one second
	int number_of_KBs;          // size of RF file
	int m_nFramesDrawnB;		// the number of drawn B frames in one second
	LONGLONG m_nFramesScannedB;		// the number of scanned B frames in one second
	LONGLONG m_nFramesScannedRF;	// the number of scanned RF frames in one second
	bool check_for_stop;        // to check if RF writing is turned of
	bool do_stop;
	bool record_single_frame;   // set to true if need to record single RF frame

	CStatic m_lblFpsB;			// label for B mode FPS
	CStatic m_lblFpsRF;			// label for RF FPS

	afx_msg void OnBnClickedCinePrev();
	afx_msg void OnBnClickedCinePlay();
	afx_msg void OnBnClickedCineStop();
	afx_msg void OnBnClickedCineNext();
	void UpdateCineFrameIndicator();

	bool wideview_is_supported;
	bool compound_is_supported;

	void StartRfWrite();
	void StopRfWrite();
	void StartChWrite();
	void StopChWrite();

	SCAN_STATE GetScanState();
	CINE_STATE GetCineState();
	void SetCineState(CINE_STATE state);
	void PushCurrentFrame();
	void GetCinePositions(INT64& cur, INT64& beg, INT64& end);
	void SetCinePosition(INT64 pos);
	LONG GetCurrentCineSizeMB();
	void SetCineSizeMB(LONG size);
	int cine_size_mb;

	// begin: HID
private:
	int m_vid;
	int m_pid;
	int m_usage_page;
	int m_usage;
	CHidDevice* m_hid_device; // HID device that we use
	bool m_bUseOverlapped;

private:
	int GetIntFromHexStr(CString str);
	void SetHidDevice();
	static void HIDCallbackFunction(CsampleDlg* context, CHidDevice* pHidDevice, UINT uHidCode);
	bool ReadReport(HWND output_wnd);
	bool m_read_in_progress;
	CWinThread* m_read_thread;
	static UINT ReadThreadProc(LPVOID pParam);
	OVERLAPPED m_overlapped;
	volatile LONG m_thread_stop;
	void HandleReceivedData(HWND output_wnd);
	afx_msg LRESULT OnHidFreeze(WPARAM wParam, LPARAM lParam);
public:
	void InitializeHid();
	void StartReading();
	void StopReading();

	// end: HID

	// low level control
	CComQIPtr<IKsControl> m_iKsControl;
	void InitializeKsControl();
	void ReleaseKsControl();

public:
	// begin: line registers
	CComQIPtr<IKsControl> m_iKsControlRegs;
	bool using_regs_line_mode;
	int regs_line1_idx;
	int regs_line2_idx;
	int regs_lines_num;

	bool RegsAvailable();
	void RegsReset();
	void RegsAttach();
	void RegsWrite();
	void RegsClose();
	int RegsGetLine1();
	int RegsGetLine2();
	void RegsSetWindowWidth();
	void RegsUpdateLinesNum();
	// end: line registers

public:
	bool record_n_frames;
	int number_of_frames_to_record;
	int recorded_n_frames;
	void RecordNFramesUpdateGUI();

	void UpdateAutofitGUI();
	afx_msg void OnBnClickedAutofitCheck();

	int display_range;
	void DisplayRangeSetPrevNext(int dx);
	afx_msg void OnBnClickedDisplayRangePrevButton();
	afx_msg void OnBnClickedDisplayRangeNextButton();
	void DisplayRangeUpdateGUI();

	void OptionsSave();
	void OptionsLoad();
	CString OptionsGetFn();

	CEdit go_to_frame_edit_ctrl;
	afx_msg void OnBnClickedGoToFrameButton();

	void UpdateFrameSliderRange();
	void UpdateFrameSliderCurrent();
	void FrameSliderGoToFrame(int idx);

	CButton freeze_after_scanning_check;
	CEdit freeze_after_scanning_edit;
	afx_msg LRESULT OnFreezeAfterScanning(WPARAM wParam, LPARAM lParam);

	bool change_scan_direction_updating_gui;
	void B_ChangeScanDirectionSet(bool val);

	CComBSTR GetProbeDisplayNameBstr(int idx);
	void GetProbeNamesArr(CStringArray& arr);

	// the value that must be passed to control to turn on automatic sampling rate adjustment
#define SAMPLING_RATE_AUTO_VAL 0
// define some non-auto value to avoid situation when at GUI is set "manual", but actual value corresponds to auto
#define SAMPLING_RATE_NON_AUTO_VAL 25	
	void SamplingRateUpdateGUI();
	bool SamplingRateAvailable();
	bool SamplingRateAutoGet();
	void SamplingRateAutoSet(bool val);
	LONG SamplingRateGet();
	void SamplingRateGetValues(CArray<LONG>& arr);
	void SamplingRateSet(LONG val);
	bool m_sampling_rate_auto;
	LONG m_sampling_rate_val;
	volatile bool draw_rf_window = true; // turns of rf window for custom focusing mode
	CTabCtrl m_main_tab_ctrl; // tab control with B, RF, Recording and other tab pages
	// tab pages
	CBControls* m_b_controls;
	CChannelRFControls* m_channel_rf_controls;
	CL1L2Controls* m_l1l2_controls;
	CRecordingControls* m_recording_controls;
	CRFControls* m_rf_controls;
	CCDRFControls* m_cdrf_controls;
	CPWRFControls* m_pwrf_controls;
	CSettingsControls* m_settings_controls;
	CAbout* m_about_tab;

	void OnSelchangeTabcontrol(NMHDR* pNMHDR, LRESULT* pResult);

	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	CButton iq_autofit_check;
	afx_msg void OnBnClickedScanModeB();
	afx_msg void OnBnClickedScanModeCfm();
	afx_msg void OnBnClickedScanModePw();
}; // class CsampleDlg

#define SAFE_RELEASE(x) { if (x) x->Release(); x = NULL; }
#define SAFE_DELETE(x) { if (x) delete x; x = NULL; }
