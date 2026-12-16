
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
