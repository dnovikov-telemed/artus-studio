#include "stdafx.h"
#include <psapi.h>
#include "ScDarkUi.h"		// 15.12b: dark interface (ini [display] dark_ui)
#include "ScIniStore.h"	// 15.12d: sc_interp.ini written by a worker thread, only changed keys
#include <bcrypt.h>		// 15.12: SHA-256 of the apodization file (header.json, block device)
#pragma comment(lib, "bcrypt.lib")		// C:\rx 25.11: EnumProcessModules (версия Usgfw2)
#include "ScWatchdog.h"	// C:\rx 26.11: сторож главного потока (BUGS п.1/п.3)
#include "AciSimd.h"		// 24.12 (TASK_artus_studio_speed2.md): AVX2 kernels, ini [aci] simd
#include "ScD3D.h"		// 24.12c: test hooks of the Direct3D output (ini [test] d3d_warp, d3d_lose_after)
#include "sample.h"
#include "sampleDlg.h"

#include <mtype.h>
#include <math.h>
#include <time.h>
#include <type_traits>	// C:\rx: ForcePostprocOff
#include <afxdlgs.h>

#include "DIBSectn.h"
#include "CBControls.h"
#include "CChannelRFControls.h"
#include "CL1L2Controls.h"
#include "CRecordingControls.h"
#include "CRFControls.h"
#include "CCDRFControls.h"
#include "CPWRFControls.h"
#include "CSettingsControls.h"
#include "CAbout.h"


#ifdef _DEBUG
#define new DEBUG_NEW
#define MAX_DATE 20
#endif

#define new DEBUG_NEW
#define MAX_DATE 20

CsampleDlg* glob = NULL;

volatile LONG g_thread_finished;
volatile LONG g_app_closing;
volatile int freeze_after_scanning_frames_num;
volatile bool using_rf_stream = true;
volatile bool using_cdrf_stream = true;
volatile bool using_pwrf_stream = true;

// create single ultrasound control
void CsampleDlg::CreateUsgControl(IUsgDataView* data_view, const IID& type_id, ULONG scan_mode, ULONG stream_id, void** ctrl)
{
	IUsgControl* ctrl2;
	ctrl2 = NULL;

	if (data_view == NULL) return;

	data_view->GetControlObj(&type_id, scan_mode, stream_id, &ctrl2);

	if (ctrl2 != NULL)
	{
		HRESULT hr;
		hr = ctrl2->QueryInterface(type_id, (void**)ctrl);
		if (hr != S_OK)
			*ctrl = NULL;
		SAFE_RELEASE(ctrl2);
	}
}

// create all required ultrasound controls
void CsampleDlg::CreateUsgControls()
{
	HRESULT hr = S_OK;
	IUnknown* tmp_obj = NULL;

	ShowWaitCursor();

	do
	{
		using_regs_line_mode = false;

		// 16.12 (rfwin_ui3, checks): ini [test] no_device=1 - the Usgfw2 library is not opened at all (interface snapshots without
		// any chance of scanning, also when a probe is connected). Test key; not in the normal ini.
		// 17.12 (TASK_artus_studio_aci_rename.md, item 8): kept in the code - the snapshot / old-ini checks use it; it must not stay in sc_interp.ini.
		if (!m_sc_ini.empty() && GetPrivateProfileIntW(L"test", L"no_device", 0, m_sc_ini.c_str()) != 0)
		{
			if (!m_test_no_device) ScLog(L"[TEST] ini [test] no_device=1: Usgfw2 not opened (no device, no scanning)");
			m_test_no_device = true;
			hr = E_ABORT;
			break;
		}

		// create main Usgfw2 library object
		if (usgfw2 == NULL)
			hr = CoCreateInstance(CLSID_Usgfw2, NULL, CLSCTX_INPROC_SERVER, IID_IUsgfw2, (LPVOID*)&usgfw2);
		if (hr != S_OK)
		{
			usgfw2 = NULL;
			break;
		}

		// attach to device change connection point

		if (m_usg_device_change_cpnt == NULL)
		{
			IConnectionPointContainer* cpc = NULL;
			hr = usgfw2->QueryInterface(IID_IConnectionPointContainer, (void**)&cpc);
			if (hr != S_OK)
				cpc = NULL;

			if (cpc != NULL)
				hr = cpc->FindConnectionPoint(IID_IUsgDeviceChangeSink, &m_usg_device_change_cpnt);

			if (hr != S_OK)
			{
				m_usg_device_change_cpnt = NULL;
				m_usg_device_change_cpnt_cookie = 0;
			}
			SAFE_RELEASE(cpc);

			if (m_usg_device_change_cpnt != NULL)
				hr = m_usg_device_change_cpnt->Advise((IUnknown*)(IUsgDeviceChangeSink*)this, &m_usg_device_change_cpnt_cookie);
		}

		IUsgCollection* probes_collection = NULL;

		// get collection of connected probes
		tmp_obj = NULL;
		usgfw2->get_ProbesCollection(&tmp_obj);
		if (tmp_obj == NULL)
		{
			probes_collection = NULL;
			break;

		}
		hr = tmp_obj->QueryInterface(IID_IUsgCollection, (void**)&probes_collection);
		SAFE_RELEASE(tmp_obj);
		if ((hr != S_OK) || (probes_collection == NULL))
		{
			probes_collection = NULL;
			break;
		}

		// get the number of connected probes
		LONG probes_count = 0;
		probes_collection->get_Count(&probes_count);
		if (probes_count == 0)
		{
			SAFE_RELEASE(probes_collection);
			break;
		}

		if (m_probe_idx >= probes_count)
			m_probe_idx = 0;
		if (m_probe_idx < 0)
			m_probe_idx = 0;

		tmp_obj = NULL;
		probes_collection->Item(m_probe_idx, &tmp_obj);

		if (tmp_obj == NULL)
		{
			SAFE_RELEASE(probes_collection);
			probe = NULL;
			break;
		}
		hr = tmp_obj->QueryInterface(IID_IProbe2, (void**)&probe);
		SAFE_RELEASE(tmp_obj);

		if ((hr != S_OK) || (probe == NULL))
		{
			SAFE_RELEASE(probes_collection);
			break;
		}

		// get probe name
		CComBSTR bstr;
		probe->get_Name(&bstr);
		PROBE_TYPE num;
		probe->get_Type(&num);
		probe->get_DispalyName(&probe_display_name_bstr); // path to device
		//bstr += L"    v";

		if (num == PROBE_TYPE::PROBETYPE_ProbeDuo) // in this software we do not use Duo probes, so select some other probe
		{
			SAFE_RELEASE(probe);
			bool selected = false;
			for (int i1 = 0; i1 < probes_count; i1++)
			{
				if (!selected)
				{
					SAFE_RELEASE(tmp_obj);
					probes_collection->Item(i1, &tmp_obj);

					if (tmp_obj != NULL)
						hr = tmp_obj->QueryInterface(IID_IProbe2, (void**)&probe);
					SAFE_RELEASE(tmp_obj);
					if (probe != NULL)
					{
						// get probe name
						probe->get_Name(&bstr);
						PROBE_TYPE num;
						probe->get_Type(&num);
						probe->get_DispalyName(&probe_display_name_bstr); // path to device
						if (num != PROBE_TYPE::PROBETYPE_ProbeDuo)
						{
							m_probe_idx = i1;
							selected = true;
						}
					}
				}
			}
		}

		SAFE_RELEASE(probes_collection);
		if (m_settings_controls != NULL)
			m_settings_controls->SetProbeName(bstr);

		if (probe == NULL)
			break;

		// create main ultrasound scanning object for selected probe
		usgfw2->CreateDataView(probe, &data_view);

		if (data_view == NULL)
			break;

		data_view->put_ScanState(SCAN_STATE_STOP);
		StopTimer();

		IUsgScanMode* mode = NULL;
		DWORD dwScanModeToSelect = SCAN_MODE_RFB;
		data_view->GetScanModeObj(dwScanModeToSelect, &mode);
		if (mode == NULL)
		{
			dwScanModeToSelect = SCAN_MODE_B;
			data_view->GetScanModeObj(dwScanModeToSelect, &mode);
		}
		if (mode == NULL)
			break;

		// get B mixer control //
		mode->GetMixerControl(SCAN_MODE_B, 0, &mixer_control);
		SAFE_RELEASE(mode);
		if (mixer_control == NULL)
			break;

		// set B scanning mode
		data_view->put_ScanMode(SCAN_MODE_B);

		// enable B RF data
		CreateUsgControl(data_view, IID_IUsgStreamEnable, SCAN_MODE_RFB, 0, (void**)&pUsgStreamEnableB);
		if (pUsgStreamEnableB)
		{
			pUsgStreamEnableB->put_Enable(TRUE);
		}

		// enable CD RF data
		CreateUsgControl(data_view, IID_IUsgStreamEnable, SCAN_MODE_RFCD, 0, (void**)&pUsgStreamEnableCD);
		if (pUsgStreamEnableCD)
		{
			flagCDRF = true;
			using_cdrf_stream = true;
			pUsgStreamEnableCD->put_Enable(TRUE);
		}

		// enable CPW RF data
		CreateUsgControl(data_view, IID_IUsgStreamEnable, SCAN_MODE_RFPW, 0, (void**)&pUsgStreamEnablePW);
		if (pUsgStreamEnablePW)
		{
			flagPWRF = true;
			using_pwrf_stream = true;
			pUsgStreamEnablePW->put_Enable(TRUE);
		}


		usg_wnd = (HWND)(*this);
		// set ultrasound output window (panel)
		mixer_control->SetOutputWindow((LONG)usg_wnd);

		tagRECT rect1;
		rect1.left = img_x;
		rect1.top = img_y;
		rect1.right = rect1.left + img_w;
		rect1.bottom = rect1.top + img_h;
		if (m_own_on && m_own_tiny) rect1 = m_tiny_rc;	// C:\rx 25.11: [display] native=tiny — Usgfw2 рисует маленькую картинку (TASK_rfdc_own_display.md п.1.4)

		// set B ultrasound output rectangle
		HRESULT hr_rect = mixer_control->SetOutputRect(&rect1);
		{
			CRect cl; ::GetClientRect(usg_wnd, &cl);
			ScLog(L"Mixer: SetOutputWindow(%p), SetOutputRect(%d,%d,%d,%d) hr=0x%08X; клиент окна %dx%d; DPI окна %u",
				usg_wnd, rect1.left, rect1.top, rect1.right, rect1.bottom, (unsigned)hr_rect, cl.Width(), cl.Height(), ScDpiForWindow(usg_wnd));
		}

		// set background color that surrounds B ultrasound image
		tagPALETTEENTRY clr1;
		clr1.peRed = 150;
		clr1.peGreen = 150;
		clr1.peBlue = 150;
		clr1.peFlags = 0;
		mixer_control->put_BkColor(clr1);

		// create scanning type control
		wideview_is_supported = false;
		compound_is_supported = false;
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgScanType, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			scan_type_ctrl = (IUsgScanType*)tmp_obj;

			// check what B scanning types are supported
			IUsgValues* usg_values = NULL;
			scan_type_ctrl->get_Values(&usg_values);
			if (usg_values != NULL)
			{
				LONG val_count;
				usg_values->get_Count(&val_count);
				for (LONG i1 = 0; i1 < val_count; i1++)
				{
					VARIANT item;
					LONG val;
					VariantInit(&item);
					usg_values->Item(i1, &item);
					val = item.lVal;
					if (val == SCAN_TYPE_VIRTUALCONVEX)
						wideview_is_supported = true;
					else if (val == SCAN_TYPE_COMPOUND)
						compound_is_supported = true;
					VariantClear(&item);
				}
				SAFE_RELEASE(usg_values);
			}
		}
		else
		{
			scan_type_ctrl = NULL;
		}

		// create depth control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDepth, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			depth_ctrl = (IUsgDepth*)tmp_obj;
		else
			depth_ctrl = NULL;

		// create B mode iContrast control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgiContrast, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_icontrast_ctrl = (IUsgiContrast*)tmp_obj;
		else
			b_icontrast_ctrl = NULL;

		// create B mode gain control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgGain, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_gain_ctrl = (IUsgGain*)tmp_obj;
		else
			b_gain_ctrl = NULL;

		// create TGC control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgTgc, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			tgc_ctrl = (IUsgTgc*)tmp_obj;
		else
			tgc_ctrl = NULL;

		// set the number of TGC control points that corresponds to the number of user
		// interface trackbars that are used to change TGC curve
		// we manually create 5 TGC trackbars, so in our case tgc_controls_count = 5;
		if (tgc_ctrl)
			tgc_ctrl->put_CtlPointsCount(tgc_controls_count);

		// create B mode power control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgPower, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_power_ctrl = (IUsgPower*)tmp_obj;
		else
			b_power_ctrl = NULL;

		// create B mode frequency control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgProbeFrequency3, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_frequency_ctrl = (IUsgProbeFrequency3*)tmp_obj;
		else
			b_frequency_ctrl = NULL;

		// create B mode frequency control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgProbeFrequency3, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			cd_frequency_ctrl = (IUsgProbeFrequency3*)tmp_obj;
		else
			cd_frequency_ctrl = NULL;

		// create B mode view area control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgViewArea, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			b_view_area_ctrl = (IUsgViewArea*)tmp_obj;
			b_view_area_ctrl->put_Current(100);
		}
		else
			b_view_area_ctrl = NULL;

		// create B mode dynamic range control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDynamicRange, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_dynamic_range_ctrl = (IUsgDynamicRange*)tmp_obj;
		else
			b_dynamic_range_ctrl = NULL;

		// create B mode lines density control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgLineDensity, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_lines_density_ctrl = (IUsgLineDensity*)tmp_obj;
		else
			b_lines_density_ctrl = NULL;

		// create B mode focus control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgFocus, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_focus_ctrl = (IUsgFocus*)tmp_obj;
		else
			b_focus_ctrl = NULL;

		// create B image orientation control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgImageOrientation, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_image_orientation_ctrl = (IUsgImageOrientation*)tmp_obj;
		else
			b_image_orientation_ctrl = NULL;

		// create B steering angle control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgSteeringAngle, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			b_steering_angle_ctrl = (IUsgSteeringAngle*)tmp_obj;
		else
			b_steering_angle_ctrl = NULL;

		// create B WideView angle control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgViewAngle, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			wideview_angle_ctrl = (IUsgViewAngle*)tmp_obj;
		else
			wideview_angle_ctrl = NULL;

		// create B Compound angle control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgCompoundAngle, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			compound_angle_ctrl = (IUsgCompoundAngle*)tmp_obj;
		else
			compound_angle_ctrl = NULL;

		// create Compound frames number control
		compound_frames_enabled = false;
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgCompoundFrames, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			compound_frames_ctrl = (IUsgCompoundFrames*)tmp_obj;

			compound_frames_enabled = true;
			LONG val_count = 0;
			IUsgValues* usg_values = NULL;
			compound_frames_ctrl->get_Values(&usg_values);
			if (usg_values != NULL)
				usg_values->get_Count(&val_count);
			SAFE_RELEASE(usg_values);
			if (val_count <= 1)
				compound_frames_enabled = false;
		}
		else
			compound_frames_ctrl = NULL;

		// image properties for B stream
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgImageProperties, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			image_properties_b = (IUsgImageProperties*)tmp_obj;
		else
			image_properties_b = NULL;

		ForcePostprocOff(L"создание контролов B");	// C:\rx: TASK_rfdc_postproc_off.md (а)

		// scan line properties for B stream
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgScanLineProperties2, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			scan_line_properties_b = (IUsgScanLineProperties2*)tmp_obj;
		else
			scan_line_properties_b = NULL;

		// image properties for Color Doppler stream
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgImageProperties, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			image_properties_cd = (IUsgImageProperties*)tmp_obj;
		else
			image_properties_cd = NULL;

		// scan line properties Color Doppler stream
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgScanLineProperties2, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			scan_line_properties_cd = (IUsgScanLineProperties2*)tmp_obj;
		else
			scan_line_properties_cd = NULL;

		// RF works only with single focus
		SetSingleStaticFocus();

		// control to set RF window
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgWindowRF, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			m_pUsgWindowRF = (IUsgWindowRF*)tmp_obj;
		else
			m_pUsgWindowRF = NULL;

		// control to set RF data type
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDataSourceRF, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		m_fChannelModeSupported = false;
		if (tmp_obj != NULL)
		{
			m_pUsgDataSourceRF = (IUsgDataSourceRF*)tmp_obj;
			m_pUsgDataSourceRF->put_Current(0);
			rf_data_source_point_id = 4;
		}
		else
			m_pUsgDataSourceRF = NULL;

		// control to set CD/PW RF data type (common for both CD and PW)
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDataSourceRF, SCAN_MODE_RFPW, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			m_pUsgDataSourceCDRF = (IUsgDataSourceRF*)tmp_obj;
			m_pUsgDataSourceCDRF->put_Current(0);
			cdpwrf_data_source_point_id = 4;
		}
		else
			m_pUsgDataSourceCDRF = NULL;

		// create RF Sampling Rate control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgSamplingRate, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			sampling_rate_ctrl = (IUsgSamplingRate*)tmp_obj;
		else
			sampling_rate_ctrl = NULL;

		// create RF Active Channels control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgChannelMapping, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			ch_active_channels_ctrl = (IUsgChannelMapping*)tmp_obj;
		else
			ch_active_channels_ctrl = NULL;

		// create Transmit Delays control for channel data
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgTransmitDelays, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			ch_transmit_delays_ctrl = (IUsgTransmitDelays*)tmp_obj;
			m_fChannelModeSupported = true;
		}
		else
		{
			ch_transmit_delays_ctrl = NULL;
			m_fChannelModeSupported = false;
		}

		// create Arbitrary Beams control for channel mode
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgArbitraryBeams, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			ch_arbitrary_beams_ctrl = (IUsgArbitraryBeams*)tmp_obj;
		else
			ch_arbitrary_beams_ctrl = NULL;

		// create AGC ChRf control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgAgc, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			ch_agc_ctrl = (IUsgAgc*)tmp_obj;
		else
			ch_agc_ctrl = NULL;

		//IUsgAfe* afe_rf_ctrl;
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgAfe, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			ch_afe_ctrl = (IUsgAfe*)tmp_obj;
			ch_afe_ctrl->SetUsageMode(0);
		}
		else
			ch_afe_ctrl = NULL;

		//Control for chosing proportion between B and chRF frames IUsgFramesProportion* 
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgFramesProportion, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			ch_b_frames_to_channel_ctrl = (IUsgFramesProportion*)tmp_obj;
		else
			ch_b_frames_to_channel_ctrl = NULL;

		//	IUsgTransmitPulses* tx_pulses_ctrl = NULL;
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgTransmitPulses, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			ch_tx_pulses_ctrl = (IUsgTransmitPulses*)tmp_obj;
		else
			ch_tx_pulses_ctrl = NULL;

		/// --------------------- CD mode controls ---------------------------------------------------
		// Colour Doppler Winodw Control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDopplerWindow, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			cd_doppler_window_ctrl = (IUsgDopplerWindow*)tmp_obj;
		else
			cd_doppler_window_ctrl = NULL;

		// Colour Doppler Line Density Control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgLineDensity, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			cd_lines_density_ctrl = (IUsgLineDensity*)tmp_obj;
		else
			cd_lines_density_ctrl = NULL;

		// Colour Doppler Packet Size control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDopplerPacketSize, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			cd_doppler_packet_size_ctrl = (IUsgDopplerPacketSize*)tmp_obj;
		else
			cd_doppler_packet_size_ctrl = NULL;

		// Colour Doppler prf control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDopplerPRF, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			cd_doppler_prf_ctrl = (IUsgDopplerPRF*)tmp_obj;
		else
			cd_doppler_prf_ctrl = NULL;

		// Colour Doppler mode gain control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgGain, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			cd_gain_ctrl = (IUsgGain*)tmp_obj;
		else
			cd_gain_ctrl = NULL;

		// Colour Doppler mode sttering angle control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDopplerSteerAngle, SCAN_MODE_CFM, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			cd_steering_angle_ctrl = (IUsgDopplerSteerAngle*)tmp_obj;
		else
			cd_steering_angle_ctrl = NULL;

		/// --------------------- PW mode controls ---------------------------------------------------
		// PW mode scan line selector control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgScanLineSelector, SCAN_MODE_PW, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			pw_line_ctrl = (IUsgScanLineSelector*)tmp_obj;
		else
			pw_line_ctrl = NULL;

		// PW mode sample volume control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDopplerSampleVolume, SCAN_MODE_PW, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			pw_sample_volume_ctrl = (IUsgDopplerSampleVolume*)tmp_obj;
		else
			pw_sample_volume_ctrl = NULL;

		// PW mode gain control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgGain, SCAN_MODE_PW, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			pw_gain_ctrl = (IUsgGain*)tmp_obj;
		else
			pw_gain_ctrl = NULL;

		// PW mode prf control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDopplerPRF, SCAN_MODE_PW, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			pw_doppler_prf_ctrl = (IUsgDopplerPRF*)tmp_obj;
		else
			pw_doppler_prf_ctrl = NULL;

		// PW mode frequency control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgProbeFrequency3, SCAN_MODE_PW, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			pw_frequency_ctrl = (IUsgProbeFrequency3*)tmp_obj;
		else
			pw_frequency_ctrl = NULL;

		// PW mode steering angle control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgDopplerSteerAngle, SCAN_MODE_PW, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			pw_steering_angle_ctrl = (IUsgDopplerSteerAngle*)tmp_obj;
		else
			pw_steering_angle_ctrl = NULL;

		///------------------------------------------------------------------------------------------
		// control to get B FPS
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgQualProp, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			m_pUsgQualProp = (IUsgQualProp*)tmp_obj;
		else
			m_pUsgQualProp = NULL;

		// cine control
		tmp_obj = NULL;
		m_pUsgCine = NULL;
		m_pUsgCineB = NULL;
		m_pUsgCineRF = NULL;
		if (m_pUsgWindowRF != NULL)
			using_rf_stream = true;
		else
			using_rf_stream = false;

		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgCineStream, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			m_pUsgCineRF = (IUsgCineStream*)tmp_obj;
			m_pUsgCineRF->put_TimeFormat(CINE_FORMAT_FRAME);
		}
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgCineStream, SCAN_MODE_RFCD, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			m_pUsgCineCDRF = (IUsgCineStream*)tmp_obj;
			m_pUsgCineCDRF->put_TimeFormat(CINE_FORMAT_FRAME);
		}
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgCineStream, SCAN_MODE_RFPW, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			m_pUsgCinePWRF = (IUsgCineStream*)tmp_obj;
			m_pUsgCinePWRF->put_TimeFormat(CINE_FORMAT_FRAME);
		}
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgCineStream, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
		{
			m_pUsgCineB = (IUsgCineStream*)tmp_obj;
			// for cine control we will use frames-based format
			m_pUsgCineB->put_TimeFormat(CINE_FORMAT_FRAME);
		}

		if (!using_rf_stream)
			m_pUsgCine = m_pUsgCineB;
		else
			m_pUsgCine = m_pUsgCineRFBCDPW = m_pUsgCineRF;

		// cine sink control
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgCineSink2, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			m_pUsgCineSink = (IUsgCineSink2*)tmp_obj;
		else
			m_pUsgCineSink = NULL;

		// create sample grabber callback COM object that can be implemented as class like in
		// this sample or can be implemented as a usual COM object that is created using CoCreateInstance
		m_sample_grabber_callback = new SampleGrabberCallback();
		m_sample_grabber_callback->AddRef();

		// set output window where callback will display received ultrasound data
		m_sample_grabber_callback->SetUsgWnd(this, 20, 20);

		// get ISampleGrabberFilter for desired ultrasound data *stream*
		IUnknown* tmp_obj = NULL;
		CreateUsgControl(data_view, IID_ISampleGrabberFilter, SCAN_MODE_RFB, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			sample_grabber_filter = (ISampleGrabberFilter*)tmp_obj;

		// get sample grabber interface
		IUnknown* tmp_unk = NULL;
		m_sample_grabber_plugin = NULL;
		if (sample_grabber_filter != NULL)
			sample_grabber_filter->get_FilterObj(0, &tmp_unk);

		// get plugin
		if (tmp_unk != NULL)
		{
			hr = tmp_unk->QueryInterface(IID_ISampleGrabber, (void**)&m_sample_grabber_plugin);
			if (hr != S_OK)
				m_sample_grabber_plugin = NULL;
			SAFE_RELEASE(tmp_unk);
		}

		// register COM callback object and specify method(s) to callback
		if ((m_sample_grabber_plugin != NULL) && (m_sample_grabber_callback != NULL))
		{
			hr = m_sample_grabber_plugin->SetCallback(m_sample_grabber_callback, 0);
			m_sample_grabber_callback->SetPlugin(m_sample_grabber_plugin);
		}

		// create sample grabber callback COM object that can be implemented as class like in
		// this sample or can be implemented as a usual COM object that is created using CoCreateInstance
		m_sample_grabber_callbackCD = new SampleGrabberCallbackCD();
		m_sample_grabber_callbackCD->AddRef();

		// set output window where callback will display received ultrasound data
		m_sample_grabber_callbackCD->SetUsgWnd(this, 20, 20);

		// get ISampleGrabberFilter for doppler ultrasound data *stream*
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_ISampleGrabberFilter, SCAN_MODE_RFCD, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			sample_grabber_filterCD = (ISampleGrabberFilter*)tmp_obj;

		// get sample grabber interface
		tmp_unk = NULL;
		m_sample_grabber_pluginCD = NULL;
		if (sample_grabber_filterCD != NULL)
			sample_grabber_filterCD->get_FilterObj(0, &tmp_unk);

		// get plugin
		if (tmp_unk != NULL)
		{
			hr = tmp_unk->QueryInterface(IID_ISampleGrabber, (void**)&m_sample_grabber_pluginCD);
			if (hr != S_OK)
				m_sample_grabber_pluginCD = NULL;
			SAFE_RELEASE(tmp_unk);
		}

		// register COM callback object and specify method(s) to callback
		if ((m_sample_grabber_pluginCD != NULL) && (m_sample_grabber_callbackCD != NULL))
		{
			hr = m_sample_grabber_pluginCD->SetCallback(m_sample_grabber_callbackCD, 0);
			m_sample_grabber_callbackCD->SetPlugin(m_sample_grabber_pluginCD);
		}

		// create scan-converter callback COM object that can be implemented as class like in
		// this sample or can be implemented as a usual COM object that is created using CoCreateInstance
		m_scan_converter_callback = new ScanConverterCallback();
		m_scan_converter_callback->AddRef();
		// set output window where callback will display received ultrasound frames
		m_scan_converter_callback->SetUsgWnd((HWND)(*this), 20, 20);

		// get IUsgScanConverterPlugin for desired ultrasound data *stream*:
		// SCAN_MODE_B, SCAN_MODE_M, SCAN_MODE_PW, SCAN_MODE_CFM, SCAN_MODE_PDI, SCAN_MODE_DPDI
		tmp_obj = NULL;
		CreateUsgControl(data_view, IID_IUsgScanConverterPlugin, SCAN_MODE_B, 0, (void**)&tmp_obj);
		if (tmp_obj != NULL)
			scp = (IUsgScanConverterPlugin*)tmp_obj;

		// get IUsgfwScanConverterPlugin interface
		tmp_unk = NULL;
		m_plugin = NULL;
		if (scp != NULL)
			scp->get_ScanConverter(&tmp_unk);
		if (tmp_unk != NULL)
		{
			hr = tmp_unk->QueryInterface(IID_IUsgfwScanConverterPlugin, (void**)&m_plugin);
			if (hr != S_OK)
				m_plugin = NULL;
			// ScInterp: Plugin4 есть не у фильтра, а у объекта скан-конвертера:
			// фильтр -> IUsgfwScanConverterPlugin3::GetScanConverterObj -> QueryInterface(Plugin4)
			// (как в SDK samples_cpp_cli_vs2022\pw_auto_trace\usg_ext1\PWExt1.cpp, стр. 57–75)
			if (m_sc_enabled)
				m_plugin4 = ScGetPlugin4FromFilter(tmp_unk, L"A: get_ScanConverter");
			SAFE_RELEASE(tmp_unk);
		}
		else if (m_sc_enabled)
			ScLog(L"Plugin4 A: IUsgScanConverterPlugin=%p, get_ScanConverter вернул NULL", scp);

		// register COM callback object and specify method(s) to callback
		if ((m_plugin != NULL) && (m_scan_converter_callback != NULL))
		{
			hr = m_plugin->SetCallback(m_scan_converter_callback, USPC_BUFFER_INTERIM_OUTPUT);
			m_scan_converter_callback->SetPlugin(m_plugin);
		}

		// ScInterp: запасной путь — Plugin3 напрямую через CreateUsgControl
		// (как в SDK samples_cpp_vs2022\b_to_lines\sample\sampleDlg.cpp, стр. 150–167)
		if (m_sc_enabled && m_plugin4 == NULL)
		{
			IUnknown* p3obj = NULL;
			CreateUsgControl(data_view, IID_IUsgfwScanConverterPlugin3, SCAN_MODE_B, 0, (void**)&p3obj);
			ScLog(L"Plugin4 B: CreateUsgControl(IID_IUsgfwScanConverterPlugin3, SCAN_MODE_B) -> %p", p3obj);
			if (p3obj != NULL)
			{
				m_plugin4 = ScGetPlugin4FromFilter(p3obj, L"B: CreateUsgControl");
				SAFE_RELEASE(p3obj);
			}
		}

		if (!m_sc_enabled)
			ScLog(L"ScInterp выключен: [sc] enable=0 в %s", m_sc_ini.c_str());
		else if (m_plugin4 != NULL)
		{
			m_sc = new ScInterpCallback(CDialog::m_hWnd);           // счётчик ссылок = 1
			m_sc->SetFrameSink(&m_own);                              // C:\rx 25.11: вывод ScInterp в главном окне (TASK_rfdc_own_display.md)
			ScLoadKernelFromIni(L"старт");                           // C:\rx 25.11: [kernel] lateral — ядро F7
			ULONG caps = m_plugin4->GetCallbackCapabilities();
			// C:\rx: кроме INTERIM подписываемся на колбэки, которые только наблюдаем (лог + снимок для «Сравнения»):
			// InterimBufferCB в первом запуске не пришёл ни разу — смотрим, какие вообще вызываются
			ULONG want = USPC2_BUFFER_INPUT | USPC2_INTERIM | USPC2_MEDIA_TYPE | USPC2_PARAMETER
				| USPC2_BUFFER_OUTPUT | USPC2_BUFFER_INPUT_INTERIM | USPC2_INTERIM_BUFFER_OUTPUT;
			HRESULT hr4 = m_plugin4->AddCallback(m_sc, want & caps, 0, 0);
			ULONG got = m_plugin4->GetCallbackMethods(m_sc);
			ScLog(L"ScInterp: caps=0x%X, want=0x%X, AddCallback hr=0x%08X, выбрано скан-конвертером=0x%X%s",
				caps, want, (unsigned)hr4, got, (caps & USPC2_INTERIM) ? L"" : L"  (USPC2_INTERIM НЕ поддерживается: менять interim нельзя)");
			m_sc_mt_last.clear();
			ScQueryMediaTypes();
			if (m_cmp_wnd.IsShown())
				m_sc->EnableCompare(true);
		}
		else
			ScLog(L"ScInterp: Plugin4 не получен ни одним путём — колбэк не зарегистрирован");

		// attach to control value change connection point in order to be informed about changed values
		IConnectionPointContainer* cpc = NULL;
		hr = data_view->QueryInterface(IID_IConnectionPointContainer, (void**)&cpc);
		if (hr != S_OK)
			cpc = NULL;

		if (cpc != NULL)
			hr = cpc->FindConnectionPoint(IID_IUsgCtrlChangeCommon, &usg_control_change_cpnt);

		if (hr != S_OK)
		{
			usg_control_change_cpnt = NULL;
			usg_control_change_cpnt_cookie = 0;
		}
		SAFE_RELEASE(cpc);

		if (usg_control_change_cpnt)
			hr = usg_control_change_cpnt->Advise((IUnknown*)(IUsgCtrlChangeCommon*)this, &usg_control_change_cpnt_cookie);

		if (m_pUsgWindowRF)
		{
			// calculate and set some "default" RF window position and size
			int depth1, depth2;
			int line1, line2;
			VALUE_STEPPING LinesRange;
			VALUE_STEPPING DepthsRange;
			m_pUsgWindowRF->get_LinesRange(&LinesRange);
			m_pUsgWindowRF->get_DepthsRange(&DepthsRange);
			if (depth_ctrl)
			{
				depth_ctrl->get_Current(&DepthsRange.maximum);
			}
			line1 = LinesRange.minimum + (LinesRange.maximum - LinesRange.minimum) / 4;
			line2 = LinesRange.minimum + (LinesRange.maximum - LinesRange.minimum) * 3 / 4;
			depth1 = DepthsRange.minimum + (DepthsRange.maximum - DepthsRange.minimum) / 4;
			depth2 = DepthsRange.minimum + (DepthsRange.maximum - DepthsRange.minimum) * 3 / 4;

			// set RF window size
			m_pUsgWindowRF->SetWindow(line1, line2, depth1, depth2);
			m_nLineIndex = (line2 - line1) / 2;
			number_of_RF_rows = line2 - line1;

		}

		if (m_pUsgDataSourceRF)
			m_pUsgDataSourceRF->put_Current(0);
		if (m_pUsgDataSourceCDRF)
			m_pUsgDataSourceCDRF->put_Current(0);

		RegsAttach();
		RegsReset();
		InitializeKsControl();

		// start ultrasound scanning (Run)
		StartTimer();
		m_nFramesNumberRF = 0;
		m_nFramesDrawnB = 0;
		m_nFramesScannedB = 0;
		m_nFramesScannedRF = 0;

		data_view->put_ScanState(SCAN_STATE_RUN);
		ForcePostprocOff(L"Run после создания контролов");	// C:\rx: TASK_rfdc_postproc_off.md (б)
		ScMetaUpdate(L"старт сканирования", true);			// C:\rx: TASK_rfdc_meta_labels.md — начальные метки
		PostMessage(WM_MESSAGE_SC_REBUILD);             // ScInterp: построить карту (INTEGRATION.md, шаг 5)
		UpdateChannelControls();
		ShowNormalCursor();

		return;
	} while (false);
	ShowNormalCursor();

	ReleaseUsgControls(false);
	StopReading();

} // void CsampleDlg::CreateUsgControls

void CsampleDlg::UpdateChannelControls()
{
	if (m_channel_rf_controls)
		m_channel_rf_controls->UpdateGUI();
}
// convert hexadecimal string of form 0x0000 to integer
int CsampleDlg::GetIntFromHexStr(CString str)
{
	wchar_t* p;
	long n = wcstol(str, &p, 16);
	if (*p != 0)
		return 0;
	return (int)n;
}

void CsampleDlg::InitializeHid()
{
	if ((data_view == NULL) || (probe == NULL))
		return;

	m_vid = 0; //0xFFFF;
	m_pid = 0; //0x3417;
	m_usage_page = 0x0040;
	m_usage = 0x0001;
	CComBSTR bstr;
	probe->get_DispalyName(&bstr);
	// display name is something like this: @device:pnp:\\?\usb#vid_ffff&pid_3417&mi_00#6&1823548e&5&0000#{fe1d88a0-f32b-11d6-95e3-0020ed1a49ff}\{d7b8a242-ba77-409f-abdd-c2170849c30a}
	// need to extract VID and PID (or only PID if assume that VID for our scanners is always FFFF)
	CString str;
	CString str2;
	int idx;

	str = bstr;
	str = str.MakeLower();

	idx = str.Find(L"vid_");
	if (idx < 0)
		return;
	str2 = str.Mid(idx + 4, 4);
	str2 = L"0x" + str2;
	m_vid = GetIntFromHexStr(str2);

	idx = str.Find(L"pid_");
	if (idx < 0)
		return;
	str2 = str.Mid(idx + 4, 4);
	str2 = L"0x" + str2;
	m_pid = GetIntFromHexStr(str2);

	SetHidDevice();
}

// for debugging purposes output what parameter was changed
void CsampleDlg::DisplayChangedParam(BSTR ctrlGUID, LONG scanMode, LONG streamId, IUsgControl* pControlObject, LONG dispId, LONG flags)
{
	/*
		CString str = L"";
		CComBSTR tmp_guid;
		tmp_guid = CComBSTR(ctrlGUID);
		str = tmp_guid;

		if (tmp_guid==CComBSTR(IID_IUsgScanType)) str = "IUsgScanType";
		if (tmp_guid==CComBSTR(IID_IUsgPower)) str = "IUsgPower";
		if (tmp_guid==CComBSTR(IID_IUsgGain)) str = "IUsgGain";
		if (tmp_guid==CComBSTR(IID_IUsgDepth)) str = "IUsgDepth";
		if (tmp_guid==CComBSTR(IID_IUsgRejection2)) str = "IUsgRejection2";
		if (tmp_guid==CComBSTR(IID_IUsgFocus)) str = "IUsgFocus";
		if (tmp_guid==CComBSTR(IID_IUsgDynamicRange)) str = "IUsgDynamicRange";
		if (tmp_guid==CComBSTR(IID_IUsgProbeFrequency2)) str = "IUsgProbeFrequency2";
		if (tmp_guid==CComBSTR(IID_IUsgProbeFrequency3)) str = "IUsgProbeFrequency3";
		if (tmp_guid==CComBSTR(IID_IUsgViewArea)) str = "IUsgViewArea";
		if (tmp_guid==CComBSTR(IID_IUsgImageEnhancement)) str = "IUsgImageEnhancement";
		if (tmp_guid==CComBSTR(IID_IUsgClearView)) str = "IUsgClearView";
		if (tmp_guid==CComBSTR(IID_IUsgFrameAvg)) str = "IUsgFrameAvg";
		if (tmp_guid==CComBSTR(IID_IUsgImageOrientation)) str = "IUsgImageOrientation";
		if (tmp_guid==CComBSTR(IID_IUsgLineDensity)) str = "IUsgLineDensity";
		if (tmp_guid==CComBSTR(IID_IUsgSteeringAngle)) str = "IUsgSteeringAngle";
		if (tmp_guid==CComBSTR(IID_IUsgViewAngle)) str = "IUsgViewAngle";
		if (tmp_guid==CComBSTR(IID_IUsgCompoundAngle)) str = "IUsgCompoundAngle";
		if (tmp_guid==CComBSTR(IID_IUsgCompoundFrames)) str = "IUsgCompoundFrames";
		if (tmp_guid==CComBSTR(IID_IUsgPalette)) str = "IUsgPalette";
		if (tmp_guid==CComBSTR(IID_IUsgTgc)) str = "IUsgTgc";
		if (tmp_guid==CComBSTR(IID_IUsgImageProperties)) str = "IUsgImageProperties";
		if (tmp_guid==CComBSTR(IID_IUsgMixerControl)) str = "IUsgMixerControl";
		if (tmp_guid==CComBSTR(IID_IUsgScanLineSelector)) str = "IUsgScanLineSelector";
		if (tmp_guid==CComBSTR(IID_IUsgSweepSpeed)) str = "IUsgSweepSpeed";
		if (tmp_guid==CComBSTR(IID_IUsgSweepMode)) str = "IUsgSweepMode";
		if (tmp_guid==CComBSTR(IID_IUsgScanLineProperties)) str = "IUsgScanLineProperties";
		if (tmp_guid==CComBSTR(IID_IUsgScanLineProperties2)) str = "IUsgScanLineProperties2";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerPRF)) str = "IUsgDopplerPRF";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerColorPriority)) str = "IUsgDopplerColorPriority";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerSignalScale)) str = "IUsgDopplerSignalScale";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerSignalSmooth)) str = "IUsgDopplerSignalSmooth";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerWindow)) str = "IUsgDopplerWindow";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerSampleVolume)) str = "IUsgDopplerSampleVolume";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerWallFilter)) str = "IUsgDopplerWallFilter";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerSteerAngle)) str = "IUsgDopplerSteerAngle";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerCorrectionAngle)) str = "IUsgDopplerCorrectionAngle";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerColorMap)) str = "IUsgDopplerColorMap";
		if (tmp_guid==CComBSTR(IID_IUsgLineDensity)) str = "IUsgLineDensity";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerColorThreshold)) str = "IUsgDopplerColorThreshold";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerBaseLine)) str = "IUsgDopplerBaseLine";
		if (tmp_guid==CComBSTR(IID_IUsgDopplerPacketSize)) str = "IUsgDopplerPacketSize";
		if (tmp_guid==CComBSTR(IID_IUsgPulsesNumber)) str = "IUsgPulsesNumber";
		if (tmp_guid==CComBSTR(IID_IUsgCineStream)) str = "IUsgCineStream";
		if (tmp_guid==CComBSTR(IID_IUsgCineSink)) str = "IUsgCineSink";
		if (tmp_guid==CComBSTR(IID_IUsgSpatialFilter)) str = "IUsgSpatialFilter";
		if (tmp_guid==CComBSTR(IID_IUsgAudioVolume)) str = "IUsgAudioVolume";
		if (tmp_guid==CComBSTR(IID_IUsgDataSourceRF)) str = "IUsgDataSourceRF";
		if (tmp_guid==CComBSTR(IID_IUsgWindowRF)) str = "IUsgWindowRF";
		if (tmp_guid==CComBSTR(IID_IUsgSamplingRate)) str = "IUsgSamplingRate";
		if (tmp_guid==CComBSTR(IID_IUsgBioeffectsIndices)) str = "IUsgBioeffectsIndices";

		CString mode_str = L"";
		mode_str.Format(L"%d", scanMode);

		if (scanMode == SCAN_MODE_B) mode_str = L"B";
		else if (scanMode == SCAN_MODE_M) mode_str = L"M";
		else if (scanMode == SCAN_MODE_CFM) mode_str = L"CFM";
		else if (scanMode == SCAN_MODE_PDI) mode_str = L"PDI";
		else if (scanMode == SCAN_MODE_DPDI) mode_str = L"DPDI";
		else if (scanMode == SCAN_MODE_PW) mode_str = L"PW";
		else if (scanMode == SCAN_MODE_RFB) mode_str = L"BRF";

		CString other_str = L"";
		other_str.Format(L"Stream id:%d; DispId:%d; Flags:%d;", streamId, dispId, flags);

		CString log_str = L"";

		log_str += str;
		log_str += L"; ";
		log_str += L"Mode:";
		log_str += mode_str;
		log_str += L"; ";
		log_str += other_str;

		WriteToLog(log_str);
	*/
}

// if scanning parameters are changed - update user interface controls or on-ultrasound graphics
HRESULT CsampleDlg::OnControlChangedBSTR(BSTR ctrlGUID, LONG scanMode, LONG streamId, IUsgControl* pControlObject, LONG dispId, LONG flags)
{
	bool update_alpha_bitmap = false;
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgScanType))
		ScanTypeUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDepth))
		DepthUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgiContrast))
		B_iContrastUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgGain) && (scanMode == SCAN_MODE_B))
		B_GainUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgTgc))
		TgcUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgPower))
		B_PowerUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgProbeFrequency3) && (scanMode == SCAN_MODE_B))
		B_FrequencyUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgViewArea))
	{
		B_ViewAreaUpdateGUI();
	}
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDynamicRange))
	{
		B_DynamicRangeUpdateGUI();
	}
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgLineDensity))
	{
		B_LinesDensityUpdateGUI();
		update_alpha_bitmap = true;
		RF_LineUpdateGUI();
	}

	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgFocus))
	{
		B_FocusUpdateGUI();
		update_alpha_bitmap = true;
	}
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgImageOrientation))
	{
		B_ChangeScanDirectionUpdateGUI();
		update_alpha_bitmap = true;
	}
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgSteeringAngle))
		B_SteeringAngleUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgViewAngle))
		WideViewAngleUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgCompoundAngle))
		CompoundAngleUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgCompoundFrames))
	{
		CompoundFramesUpdateGUI();
		CompoundSubframeUpdateGUI();
		update_alpha_bitmap = true;
	}
	//CD controls
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDopplerPRF))
		CD_PRFUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDopplerPacketSize))
	{
		CD_PacketSizeUpdateGUI();
		CD_PacketIndexUpdateGUI();
	}
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgLineDensity) && (scanMode == SCAN_MODE_CFM))
	{
		CD_LinesDensityUpdateGUI();
		CD_LineUpdateGUI();
	}
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDopplerWindow))
	{
		CD_LineUpdateGUI();
	}
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDopplerSteerAngle) && (scanMode == SCAN_MODE_CFM))
	{
		CD_SteeringAngleUpdateGUI();
		update_alpha_bitmap = true;
	}
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDopplerSteerAngle) && (scanMode == SCAN_MODE_PW))
	{
		PW_SteeringAngleUpdateGUI();
		update_alpha_bitmap = true;
	}

	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDopplerSampleVolume) && (scanMode == SCAN_MODE_PW))
	{
		PW_SVUpdateGUI();
		update_alpha_bitmap = true;
	}

	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgScanLineSelector) && (scanMode == SCAN_MODE_PW))
	{
		update_alpha_bitmap = true;
	}

	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgLineDensity) && (scanMode == SCAN_MODE_CFM))
		CD_FrequencyUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgGain) && (scanMode == SCAN_MODE_CFM))
		CD_GainUpdateGUI();

	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgImageProperties))
		update_alpha_bitmap = true;
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgWindowRF))
	{
		RF_WindowUpdatePosition();
		RF_LineUpdateGUI();
		RegsUpdateLinesNum();
		update_alpha_bitmap = true;
	}

	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgProbeFrequency3) && (scanMode == SCAN_MODE_PW))
		PW_FrequencyUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgGain) && (scanMode == SCAN_MODE_PW))
		PW_GainUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDopplerPRF) && (scanMode == SCAN_MODE_PW))
		PW_PRFUpdateGUI();

	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDataSourceRF))
		RfDataSourcePointUpdateGui();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgSamplingRate))
		SamplingRateUpdateGUI();
	if (CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgCineStream))
	{
		//UpdateFrameSliderRange();
		// changed cine state
		if ((scanMode == SCAN_MODE_B) && (dispId == 5) && (flags == 1))
		{
			UpdateCineFrameIndicator();
			UpdateFrameSliderCurrent();
		}
	}
	if (update_alpha_bitmap)
		UpdateBitmap();

	DisplayChangedParam(ctrlGUID, scanMode, streamId, pControlObject, dispId, flags);

	// C:\rx: смена плотности линий / глубины -> лог и заголовок окна «Сравнение» (TASK_rfdc_meta_labels.md)
	if ((CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgLineDensity) && scanMode == SCAN_MODE_B) || CComBSTR(ctrlGUID) == CComBSTR(IID_IUsgDepth))
		ScMetaUpdate(L"смена плотности/глубины", false);
	return S_OK;
}


// begin: IUnknown
STDMETHODIMP_(ULONG) CsampleDlg::AddRef()
{
	++m_refCount;
	return m_refCount;
}

STDMETHODIMP_(ULONG) CsampleDlg::Release()
{
	--m_refCount;
	return m_refCount;
}

STDMETHODIMP CsampleDlg::QueryInterface(REFIID riid, void** ppv)
{
	if (riid == IID_IUnknown)
	{
		*ppv = (IUsgCtrlChangeCommon*)this;
		return S_OK;
	}
	if (riid == IID_IUsgCtrlChangeCommon)
	{
		*ppv = (IUsgCtrlChangeCommon*)this;
		return S_OK;
	}
	if (riid == IID_IUsgDeviceChangeSink)
	{
		*ppv = (IUsgDeviceChangeSink*)this;
		return S_OK;
	}
	if (riid == IID_IDispatch)
	{
		*ppv = (IDispatch*)(IUsgCtrlChangeCommon*)this;
		return S_OK;
	}

	return E_NOINTERFACE;
}

// end: IUnknown
// begin: IDispatch

HRESULT CsampleDlg::GetTypeInfoCount(UINT* pctinfo)
{
	if (pctinfo == NULL) return E_INVALIDARG;
	*pctinfo = 0;
	return S_OK;
}

HRESULT CsampleDlg::GetTypeInfo(UINT itinfo, LCID lcid, ITypeInfo** pptinfo)
{
	if (pptinfo == NULL) return E_INVALIDARG;
	*pptinfo = NULL;
	if (itinfo != 0) return DISP_E_BADINDEX;
	return S_OK;
}

HRESULT CsampleDlg::GetIDsOfNames(const IID& riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid, DISPID* rgdispid)
{
	// this is not used - must use the same fixed dispid's from Usgfw2 idl file
	return S_OK;
}

HRESULT CsampleDlg::Invoke(DISPID dispIdMember, const IID& riid, LCID lcid, WORD wFlags, DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo, UINT* puArgErr)
{
	if ((dispIdMember >= 1) && (dispIdMember <= 6) && (pDispParams->cArgs == 2))
	{
		IUnknown* unkn = NULL;
		ULONG* res = NULL;

		VARIANTARG* p1;
		VARIANTARG* p;
		p1 = pDispParams->rgvarg;

		p = p1;
		if (p->vt == (VT_BYREF | VT_UI4))
			res = p->pulVal;
		p1++;

		p = p1;
		if (p->vt == VT_UNKNOWN)
			unkn = (IUnknown*)(p->punkVal);

		if (dispIdMember == 1)
			OnProbeArrive(unkn, res);
		else if (dispIdMember == 2)
			OnBeamformerArrive(unkn, res);
		else if (dispIdMember == 3)
			OnProbeRemove(unkn, res);
		else if (dispIdMember == 4)
			OnBeamformerRemove(unkn, res);
		else if (dispIdMember == 5)
			OnProbeStateChanged(unkn, res);
		else if (dispIdMember == 6)
			OnBeamformerStateChanged(unkn, res);
	}
	else if ((dispIdMember == 2) && (pDispParams->cArgs == 6)) // arrived OnControlChangedBSTR notification
	{
		BSTR ctrlGUID = NULL;
		LONG scanMode = 0;
		LONG streamId = 0;
		IUsgControl* pControlObject = NULL;
		LONG dispId = 0;
		LONG flags = 0;

		VARIANTARG* p1;
		VARIANTARG* p;
		p1 = pDispParams->rgvarg;

		p = p1;
		flags = p->lVal;
		p1++;

		p = p1;
		dispId = p->lVal;
		p1++;

		p = p1;
		pControlObject = (IUsgControl*)(p->pdispVal);
		p1++;

		p = p1;
		streamId = p->lVal;
		p1++;

		p = p1;
		scanMode = p->lVal;
		p1++;

		p = p1;
		ctrlGUID = p->bstrVal;
		p1++;

		OnControlChangedBSTR(ctrlGUID, scanMode, streamId, pControlObject, dispId, flags);
	}
	return S_OK;

}
// HRESULT CsampleDlg::Invoke
// end: IDispatch

LRESULT CsampleDlg::OnProbeArriveMessage(WPARAM w, LPARAM l)
{
	w; l;
	LRESULT lRetValue = 0;
	do
	{
		if (data_view != NULL) // if we already have connected probe, do not initialize new one
			return lRetValue;
		CreateUsgControls();
		InitializeHid();
		LoadUsgValues(GetSettingsFn(), false);
		InitializeUserInterfaceControls();
		EnableDisableUserInterfaceControls();
		Invalidate();
		UpdateBitmap();
	} while (false);
	return lRetValue;
}

void CsampleDlg::GetProbeNamesArr(CStringArray& arr)
{
	if (usgfw2 == NULL)
		return;

	HRESULT hr = S_OK;
	IUnknown* tmp_obj = NULL;

	IUsgCollection* probes_collection = NULL;

	// get collection of connected probes
	tmp_obj = NULL;
	usgfw2->get_ProbesCollection(&tmp_obj);
	if (tmp_obj == NULL)
	{
		probes_collection = NULL;
		return;
	}

	hr = tmp_obj->QueryInterface(IID_IUsgCollection, (void**)&probes_collection);
	tmp_obj->Release();
	if ((hr != S_OK) || (probes_collection == NULL))
	{
		probes_collection = NULL;
		return;
	}

	// get the number of connected probes
	LONG probes_count = 0;
	probes_collection->get_Count(&probes_count);
	if (probes_count == 0)
	{
		SAFE_RELEASE(probes_collection);
		return;
	}

	for (int i1 = 0; i1 < probes_count; i1++)
	{
		tmp_obj = NULL;
		probes_collection->Item(i1, &tmp_obj);

		IProbe2* tmp_probe = NULL;
		if (tmp_obj == NULL)
		{
			tmp_probe = NULL;
			return;
		}
		hr = tmp_obj->QueryInterface(IID_IProbe2, (void**)&tmp_probe);
		tmp_obj->Release();

		if ((hr != S_OK) || (tmp_probe == NULL))
		{
			tmp_probe = NULL;
			return;
		}

		// get probe name
		CComBSTR bstr;
		tmp_probe->get_Name(&bstr);
		PROBE_TYPE num;
		tmp_probe->get_Type(&num);
		if (num != PROBE_TYPE::PROBETYPE_ProbeDuo)	// do not add Duo probes
			arr.Add((CString)bstr);

		SAFE_RELEASE(tmp_probe);
	}
	SAFE_RELEASE(probes_collection);

}

// get device path if probe with passed idx in probes collection
CComBSTR CsampleDlg::GetProbeDisplayNameBstr(int idx)
{
	HRESULT hr = S_OK;
	CComBSTR str = L"";
	IUsgCollection* probes_collection = NULL;

	// get collection of connected probes
	IUnknown* tmp_obj = NULL;
	usgfw2->get_ProbesCollection(&tmp_obj);
	if (tmp_obj == NULL)
	{

		probes_collection = NULL;
		return str;

	}
	hr = tmp_obj->QueryInterface(IID_IUsgCollection, (void**)&probes_collection);
	tmp_obj->Release();
	if ((hr != S_OK) || (probes_collection == NULL))
	{
		probes_collection = NULL;
		return str;
	}

	// get the number of connected probes
	LONG probes_count = 0;
	probes_collection->get_Count(&probes_count);
	if (probes_count == 0)
	{
		probes_collection->Release();
		probes_collection = NULL;
		return str;
	}

	tmp_obj = NULL;
	if ((idx >= 0) && (idx < probes_count))
		probes_collection->Item(idx, &tmp_obj);

	probes_collection->Release();
	probes_collection = NULL;

	if (tmp_obj == NULL)
	{
		probe = NULL;
		return str;
	}
	hr = tmp_obj->QueryInterface(IID_IProbe2, (void**)&probe);
	tmp_obj->Release();

	if ((hr != S_OK) || (probe == NULL))
	{
		probe = NULL;
		return str;
	}

	probe->get_DispalyName(&str); // path to device
	probe->Release();
	return str;

}

LRESULT CsampleDlg::OnProbeRemoveMessage(WPARAM /*w*/, LPARAM l)
{
	LRESULT lRetValue = 0;
	do
	{
		if (GetProbeDisplayNameBstr((int)l) != probe_display_name_bstr) // return if was removed probe that is not in use
			return lRetValue;
		SaveUsgValues(GetSettingsFn());
		ReleaseUsgControls(false);
		StopReading();
		EnableDisableUserInterfaceControls();

	} while (false);
	return lRetValue;
}

// release ultrasound scanning controls
void CsampleDlg::ReleaseUsgControls(bool final_release)
{
	usg_wnd = NULL;
	if (data_view != NULL)
		data_view->put_ScanState(SCAN_STATE_STOP);
	StopTimer();

	if (m_sample_grabber_plugin != NULL)
		m_sample_grabber_plugin->SetCallback(NULL, 0); // unregister callback
	if (m_sample_grabber_callback != NULL)
	{
		//m_sample_grabber_callback->Release();
		delete m_sample_grabber_callback;
		m_sample_grabber_callback = NULL;
	}
	SAFE_RELEASE(sample_grabber_filter);
	SAFE_RELEASE(m_sample_grabber_plugin);

	if (m_plugin != NULL)
		m_plugin->SetCallback(NULL, USPC_BUFFER_INPUT_OUTPUT); // unregister callback
	SAFE_RELEASE(m_scan_converter_callback);
	// ScInterp (INTEGRATION.md, шаг 4)
	if (m_plugin4 != NULL && m_sc != NULL)
		m_plugin4->RemoveCallback(m_sc);
	if (m_sc != NULL) m_sc->SetFrameSink(NULL);
	SAFE_RELEASE(m_sc);
	SAFE_RELEASE(m_plugin4);
	SAFE_RELEASE(m_plugin);
	SAFE_RELEASE(scp);


	if (m_sample_grabber_pluginCD != NULL)
		m_sample_grabber_pluginCD->SetCallback(NULL, 0); // unregister callback
	if (m_sample_grabber_callbackCD != NULL)
	{
		//m_sample_grabber_callback->Release();
		delete m_sample_grabber_callbackCD;
		m_sample_grabber_callbackCD = NULL;
	}
	SAFE_RELEASE(sample_grabber_filterCD);
	SAFE_RELEASE(m_sample_grabber_pluginCD);

	if (usg_control_change_cpnt != NULL)
	{
		usg_control_change_cpnt->Unadvise(usg_control_change_cpnt_cookie);
		usg_control_change_cpnt_cookie = 0;
		SAFE_RELEASE(usg_control_change_cpnt);
	}
	if (final_release)
	{
		if (m_usg_device_change_cpnt != NULL)
		{
			m_usg_device_change_cpnt->Unadvise(m_usg_device_change_cpnt_cookie);
			m_usg_device_change_cpnt_cookie = 0;
			SAFE_RELEASE(m_usg_device_change_cpnt);
		}
	}

	RegsReset();

	SAFE_RELEASE(m_pUsgCineB);
	SAFE_RELEASE(m_pUsgCineRF);
	m_pUsgCine = NULL;
	SAFE_RELEASE(m_pUsgCineSink);
	SAFE_RELEASE(m_pUsgQualProp);
	SAFE_RELEASE(sampling_rate_ctrl);
	SAFE_RELEASE(m_pUsgDataSourceRF);
	SAFE_RELEASE(m_pUsgWindowRF);
	m_nLineIndex = 0;
	m_nLineIndexCD = 0;
	m_nPacketIndexCD = 0;
	SAFE_RELEASE(scan_type_ctrl);
	SAFE_RELEASE(depth_ctrl);
	SAFE_RELEASE(b_icontrast_ctrl);
	SAFE_RELEASE(b_gain_ctrl);
	SAFE_RELEASE(tgc_ctrl);
	SAFE_RELEASE(b_power_ctrl);
	SAFE_RELEASE(b_frequency_ctrl);
	SAFE_RELEASE(b_view_area_ctrl);
	SAFE_RELEASE(b_dynamic_range_ctrl);
	SAFE_RELEASE(b_lines_density_ctrl);
	SAFE_RELEASE(b_focus_ctrl);
	SAFE_RELEASE(b_image_orientation_ctrl);
	SAFE_RELEASE(b_steering_angle_ctrl);
	SAFE_RELEASE(wideview_angle_ctrl);
	SAFE_RELEASE(compound_angle_ctrl);
	SAFE_RELEASE(compound_frames_ctrl);
	m_nSubFrameIndex = 0;
	SAFE_RELEASE(mixer_control);
	SAFE_RELEASE(image_properties_b);
	SAFE_RELEASE(scan_line_properties_b);
	SAFE_RELEASE(image_properties_cd);
	SAFE_RELEASE(scan_line_properties_cd);
	SAFE_RELEASE(ch_tx_pulses_ctrl);
	SAFE_RELEASE(ch_b_frames_to_channel_ctrl);
	SAFE_RELEASE(ch_afe_ctrl);
	SAFE_RELEASE(ch_agc_ctrl);
	SAFE_RELEASE(ch_arbitrary_beams_ctrl);
	SAFE_RELEASE(ch_transmit_delays_ctrl);
	SAFE_RELEASE(ch_active_channels_ctrl);
	SAFE_RELEASE(cd_doppler_window_ctrl);
	SAFE_RELEASE(cd_lines_density_ctrl);
	SAFE_RELEASE(cd_doppler_prf_ctrl);
	SAFE_RELEASE(cd_doppler_packet_size_ctrl);
	SAFE_RELEASE(cd_frequency_ctrl);
	SAFE_RELEASE(cd_gain_ctrl);
	SAFE_RELEASE(m_pUsgCineCDRF);
	SAFE_RELEASE(cd_steering_angle_ctrl);
	SAFE_RELEASE(m_pUsgDataSourceCDRF);
	SAFE_RELEASE(pw_line_ctrl);
	SAFE_RELEASE(pw_sample_volume_ctrl);
	SAFE_RELEASE(pw_doppler_prf_ctrl);
	SAFE_RELEASE(pw_gain_ctrl);
	SAFE_RELEASE(pw_frequency_ctrl);
	SAFE_RELEASE(pw_steering_angle_ctrl);
	SAFE_RELEASE(m_pUsgCinePWRF);
	SAFE_RELEASE(pUsgStreamEnableB);
	SAFE_RELEASE(pUsgStreamEnableCD);
	SAFE_RELEASE(pUsgStreamEnablePW);
	m_pUsgCineRFBCDPW = NULL;

	//ReleaseKsControl();
	SAFE_RELEASE(data_view);
	SAFE_RELEASE(probe);


	probe_display_name_bstr = L"";
	if (final_release)
	{
		SAFE_RELEASE(usgfw2);
	}

	RegsClose();

} // void CsampleDlg::ReleaseUsgControls

void CsampleDlg::EnableCtrl(CWnd* wnd, int id, BOOL enable)
{
	if (wnd == NULL)
		return;
	HWND hwnd = (HWND)(*(wnd->GetDlgItem(id)));
	if (::IsWindow(hwnd))
		::EnableWindow(hwnd, enable);
}

BOOL CsampleDlg::IsEnabledCtrl(CWnd* wnd, int id)
{
	if (wnd == NULL)
		return FALSE;
	HWND hwnd = (HWND)(*(wnd->GetDlgItem(id)));
	if (::IsWindow(hwnd))
		return ::IsWindowEnabled(hwnd);
	return FALSE;
}

BOOL CsampleDlg::HaveProbe()
{
	return (data_view != NULL);
}

BOOL CsampleDlg::IsRun()
{
	BOOL is_run = FALSE;
	if (data_view != NULL)
	{
		SCAN_STATE tmp_state;
		data_view->get_ScanState(&tmp_state);
		if (tmp_state == SCAN_STATE_RUN)
			is_run = TRUE;
	}
	return is_run;
}
BOOL CsampleDlg::HaveRf()
{
	return (m_pUsgWindowRF != NULL);
}
BOOL CsampleDlg::HaveCdRf()
{
	return flagCDRF;
}
BOOL CsampleDlg::HavePwRf()
{
	return flagPWRF;
}
BOOL CsampleDlg::HaveCh()
{
	LONG nSource = 0;
	if (glob->m_pUsgDataSourceRF)
		glob->m_pUsgDataSourceRF->get_Current(&nSource);

	if (nSource != 4)
		return false;
	else
		return true;
	//return m_fChannelModeSupported;
}

// enable or disable user interface controls depending on scanning state (freeze, run)
void CsampleDlg::EnableDisableUserInterfaceControls()
{
	BOOL have_probe = HaveProbe();
	BOOL is_run = IsRun();
	BOOL have_rf = HaveRf();
	BOOL have_cdrf = HaveCdRf();
	BOOL have_pwrf = HavePwRf();


	ULONG scan_mode = SCAN_MODE_UNKNOWN;
	if (data_view)
		data_view->get_ScanMode(&scan_mode);
	LONG enabledCD = 0;
	if (pUsgStreamEnableCD)
		pUsgStreamEnableCD->get_Enable(&enabledCD);

	LONG enabledB = 0;
	if (pUsgStreamEnableB)
		pUsgStreamEnableB->get_Enable(&enabledB);

	LONG enabledPW = 0;
	if (pUsgStreamEnablePW)
		pUsgStreamEnablePW->get_Enable(&enabledPW);

	BOOL is_scan_mode_cdrf = false;
	if (scan_mode == SCAN_MODE_BCFM && enabledCD)
		is_scan_mode_cdrf = true;

	BOOL is_scan_mode_brf = false;
	if (scan_mode == SCAN_MODE_B && enabledB)
		is_scan_mode_brf = true;

	BOOL is_scan_mode_pwrf = false;
	if (scan_mode == SCAN_MODE_BPW && enabledPW)
		is_scan_mode_pwrf = true;

	EnableCtrl(this, IDC_I_SCALE_PREV_BUTTON, have_rf | have_cdrf | have_pwrf);
	EnableCtrl(this, IDC_I_SCALE_NEXT_BUTTON, have_rf | have_cdrf | have_pwrf);
	EnableCtrl(this, IDC_Q_SCALE_PREV_BUTTON, have_rf | have_cdrf | have_pwrf);
	EnableCtrl(this, IDC_Q_SCALE_NEXT_BUTTON, have_rf | have_cdrf | have_pwrf);

	EnableCtrl(this, IDC_SCAN_MODE_B, is_run);
	EnableCtrl(this, IDC_SCAN_MODE_BCD, is_run && have_cdrf);
	EnableCtrl(this, IDC_SCAN_MODE_BPW, is_run && have_pwrf);

	EnableCtrl(this, IDC_CINE_NEXT, have_probe && !is_run);
	EnableCtrl(this, IDC_CINE_PREV, have_probe && !is_run);
	EnableCtrl(this, IDC_CINE_STOP, have_probe && !is_run);
	EnableCtrl(this, IDC_CINE_PLAY, have_probe && !is_run);
	EnableCtrl(this, IDC_GO_TO_FRAME_BUTTON, have_probe && !is_run);
	EnableCtrl(this, IDC_GO_TO_FRAME_EDIT, have_probe && !is_run);
	EnableCtrl(this, IDC_FRAME_SLIDER, have_probe && !is_run);

	EnableCtrl(this, IDC_FREEZE_AFTER_SCANNING_CHECK, have_probe && !is_run);
	EnableCtrl(this, IDC_FREEZE_AFTER_SCANNING_STATIC, have_probe && !is_run);
	EnableCtrl(this, IDC_FREEZE_AFTER_SCANNING_EDIT, have_probe && !is_run);

	EnableCtrl(this, IDC_AUTOFIT_CHECK, have_rf);

	EnableCtrl(this, IDC_DISPLAY_RANGE_PREV_BUTTON, have_rf && !rf_iq_autofit);
	EnableCtrl(this, IDC_DISPLAY_RANGE_NEXT_BUTTON, have_rf && !rf_iq_autofit);

	if (m_b_controls != NULL)
		m_b_controls->EnableDisableUserInterfaceControls();
	if (m_channel_rf_controls != NULL)
	{
		LONG nSource = 0;
		if (m_pUsgDataSourceRF)
			m_pUsgDataSourceRF->get_Current(&nSource);
		if (nSource == 4)
			m_channel_rf_controls->EnableDisableUserInterfaceControls(true);
		else
			m_channel_rf_controls->EnableDisableUserInterfaceControls(false);
	}
	if (m_l1l2_controls != NULL)
		m_l1l2_controls->EnableDisableUserInterfaceControls();
	if (m_rf_controls != NULL)
		m_rf_controls->EnableDisableUserInterfaceControls(is_scan_mode_brf);
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->EnableDisableUserInterfaceControls(is_scan_mode_cdrf);
	if (m_pwrf_controls != NULL)
		m_pwrf_controls->EnableDisableUserInterfaceControls(is_scan_mode_pwrf);
	if (m_settings_controls != NULL)
		m_settings_controls->EnableDisableUserInterfaceControls();
	if (m_about_tab != NULL)
		m_about_tab->EnableDisableUserInterfaceControls();

	if (m_rf_controls != NULL)
		m_rf_controls->RfDataSourcePointUpdateGui();
	if (m_l1l2_controls != NULL)
		m_l1l2_controls->RfDataSourcePointUpdateGui();

	if (m_recording_controls != NULL)
		m_recording_controls->EnableDisableUserInterfaceControls();

} // void CsampleDlg::EnableDisableUserInterfaceControls

CsampleDlg::CsampleDlg(CWnd* pParent /*=NULL*/)
	: CDialog(CsampleDlg::IDD, pParent), CControlSelector()
	, m_pUsgWindowRF(NULL)
	, m_pUsgDataSourceRF(NULL)
	, m_pUsgDataSourceCDRF(NULL)
	, m_pUsgQualProp(NULL)
	, m_nTimer(0)
	, m_nFramesNumberRF(0)
	, m_nFramesDrawnB(0)
	, m_nFramesScannedB(0)
	, m_nFramesScannedRF(0)
	, m_pUsgCine(NULL)
	, m_pUsgCineB(NULL)
	, m_pUsgCineRF(NULL)
	, m_pUsgCineCDRF(NULL)
	, m_pUsgCineRFBCDPW(NULL)
	, m_pUsgCineSink(NULL)
	, number_of_KBs(0)
	, m_read_thread(NULL)
	, m_read_in_progress(false)
	, m_nSubFrameIndex(0)
	, m_probe_idx(0)
	, probe_display_name_bstr(L"")
	, rf_iq_autofit(true)
	, display_range(8)
	, using_regs_line_mode(false)
	, regs_line1_idx(-1)
	, regs_line2_idx(-1)
	, regs_lines_num(1)
	, m_b_controls(NULL)
	, m_channel_rf_controls(NULL)
	, m_l1l2_controls(NULL)
	, m_recording_controls(NULL)
	, m_rf_controls(NULL)
	, m_settings_controls(NULL)
	, m_about_tab(NULL)
	, write_ch_header(0)
	, channel_data(0)
	, m_fChannelModeSupported(false)
{
	glob = this;
	m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);
	freeze_after_scanning_frames_num = 0;
	first_painted = false;
	change_scan_direction_updating_gui = false;
	tgc_controls_count = 5;
	m_vid = 0;
	m_pid = 0;
	m_usage_page = 0;
	m_usage = 0;
	m_hid_device = NULL;
	ZeroMemory(&m_overlapped, sizeof(OVERLAPPED));
	g_thread_finished = 1;
	g_app_closing = 0;
	m_bUseOverlapped = true;
	SetSupportedHidDevice(0xffff, 0); // support all devices with VID=0xffff
	CHidManager::Create(AfxGetApp()->m_hInstance, ((CDialog*)this)->m_hWnd, (PHidCallback)(&CsampleDlg::HIDCallbackFunction), this);
}

// actions on dialog closing
// 18.12c (TASK_artus_studio_calib_grid_fix.md item 6): the F keys of ArtUs Studio work whatever element of the main window has the focus,
// also a window of another thread (PreTranslateMessage sees only the UI thread's windows). Low-level keyboard hook of this process:
// key down F2..F9, F11, F12 while the foreground window is the main window (its root) -> WM_MESSAGE_SC_KEY to the main window, the key
// itself is not passed on (no double action). With Shift: not taken (usual path). Other keys, other windows and other programs untouched.
// Removed on close.
static HHOOK g_scKbHook = NULL;
static HWND g_scKbMain = NULL;
static LRESULT CALLBACK ScKbHookProc(int code, WPARAM w, LPARAM l)
{
	if (code == HC_ACTION && w == WM_KEYDOWN && g_scKbMain)
	{
		const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)l;
		const DWORD vk = k->vkCode;
		if ((vk >= VK_F2 && vk <= VK_F9) || vk == VK_F11 || vk == VK_F12)
		{
			HWND fg = ::GetForegroundWindow();
			// with Shift (Shift+F2 / F3 / F12) the key goes the usual way: ScHandleKey reads the Shift state of the UI thread
			const bool shift = (::GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
			// 22.12b: Ctrl+F3 (compound rule) also the usual way - ScHandleKey reads the Ctrl state in the order of the input
			const bool ctrlF3 = vk == VK_F3 && (::GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
			if (fg && !shift && !ctrlF3 && ::GetAncestor(fg, GA_ROOT) == g_scKbMain)
			{
				::PostMessage(g_scKbMain, WM_MESSAGE_SC_KEY, vk, 1);
				return 1;
			}
		}
	}
	return CallNextHookEx(g_scKbHook, code, w, l);
}

void CsampleDlg::ScKeyHookInstall()
{
	if (g_scKbHook) return;
	g_scKbMain = CDialog::m_hWnd;
	g_scKbHook = SetWindowsHookExW(WH_KEYBOARD_LL, ScKbHookProc, GetModuleHandleW(NULL), 0);
	ScLog(L"[KEY] F keys (F2-F9, F11, F12) from every element of the main window: keyboard hook %s (error %lu)%s", g_scKbHook ? L"installed" : L"NOT installed",
		g_scKbHook ? 0UL : GetLastError(), g_scKbHook ? L"" : L" - keys work through PreTranslateMessage only (UI thread windows)");
}

void CsampleDlg::ScKeyHookRemove()
{
	if (g_scKbHook) { UnhookWindowsHookEx(g_scKbHook); g_scKbHook = NULL; g_scKbMain = NULL; ScLog(L"[KEY] keyboard hook removed"); }
}

void CsampleDlg::OnClose()
{
	ScKeyHookRemove();
	SelectorDetachFromControls();
	OptionsSave();
	SaveUsgValues(GetSettingsFn());
	ReleaseUsgControls(true);

	InterlockedIncrement(&g_app_closing);
	StopReading();

	if (m_b_controls != NULL)
		m_b_controls->DestroyWindow();
	if (m_channel_rf_controls != NULL)
		m_channel_rf_controls->DestroyWindow();
	if (m_l1l2_controls != NULL)
		m_l1l2_controls->DestroyWindow();
	if (m_recording_controls != NULL)
		m_recording_controls->DestroyWindow();
	if (m_rf_controls != NULL)
		m_rf_controls->DestroyWindow();
	if (m_settings_controls != NULL)
		m_settings_controls->DestroyWindow();
	if (m_about_tab != NULL)
		m_about_tab->DestroyWindow();
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->DestroyWindow();
	if (m_pwrf_controls != NULL)
		m_pwrf_controls->DestroyWindow();

	if (m_cal.Running()) ScCalAbort(L"program closed");	// 18.12: controls back before the exit
	if (m_cal.worker.joinable()) m_cal.worker.join();
	ScWdStop();	// BUGS п.3: сторож — не следить за закрытием
	ScAciApplyStatsLog(L"exit");
	if (ScDarkUi::Applied()) ScLog(L"[UI] dark interface at exit: %s", ScDarkUi::Stats().c_str());
	ScIni::Stop();	// 15.12d: last values -> sc_interp.ini (waits for the worker thread)
	{ const ScIni::Stats s = ScIni::GetStats(); ScLog(L"[INI] exit: ini written, total flushes %lld, keys written %lld, unchanged %lld, Put calls %lld", s.flushes, s.keysWritten, s.keysSame, s.puts); }
	if (m_rec.Active()) RecStop(L"программа закрыта");	// C:\rx 25.11: дописать запись входа
	m_own.Shutdown();	// C:\rx 25.11: остановить поток вывода ScInterp
	__super::OnClose();
}

// destructor
CsampleDlg::~CsampleDlg()
{
	if (rf_data_i_arr != NULL)
		delete[] rf_data_i_arr;
	if (rf_data_q_arr != NULL)
		delete[] rf_data_q_arr;

	if (paint_hdc != NULL)
		DeleteDC(paint_hdc);
	if (paint_hbmp != NULL)
		DeleteObject(paint_hbmp);

	DeleteCriticalSection(&paint_cs);
	CoUninitialize();
}

void CsampleDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_LBL_FPS_B, m_lblFpsB);
	DDX_Control(pDX, IDC_LBL_FPS_RF, m_lblFpsRF);
	DDX_Control(pDX, IDC_GO_TO_FRAME_EDIT, go_to_frame_edit_ctrl);
	DDX_Control(pDX, IDC_FREEZE_AFTER_SCANNING_CHECK, freeze_after_scanning_check);
	DDX_Control(pDX, IDC_FREEZE_AFTER_SCANNING_EDIT, freeze_after_scanning_edit);
	DDX_Control(pDX, IDC_MAIN_TAB, m_main_tab_ctrl);
	DDX_Control(pDX, IDC_AUTOFIT_CHECK, iq_autofit_check);
}

BEGIN_MESSAGE_MAP(CsampleDlg, CDialog)
	ON_WM_PAINT()
	ON_WM_QUERYDRAGICON()
	//}}AFX_MSG_MAP
	ON_BN_CLICKED(IDC_FREEZE_BUTTON, &CsampleDlg::OnBnClickedFreezeButton)
	ON_WM_HSCROLL()
	ON_WM_CLOSE()
	ON_WM_QUERYENDSESSION()
	ON_WM_ENDSESSION()

	ON_BN_CLICKED(IDC_I_SCALE_PREV_BUTTON, &CsampleDlg::OnBnClickedIScalePrevButton)
	ON_BN_CLICKED(IDC_I_SCALE_NEXT_BUTTON, &CsampleDlg::OnBnClickedIScaleNextButton)
	ON_BN_CLICKED(IDC_Q_SCALE_PREV_BUTTON, &CsampleDlg::OnBnClickedQScalePrevButton)
	ON_BN_CLICKED(IDC_Q_SCALE_NEXT_BUTTON, &CsampleDlg::OnBnClickedQScaleNextButton)
	ON_WM_TIMER()
	ON_BN_CLICKED(IDC_CINE_PREV, &CsampleDlg::OnBnClickedCinePrev)
	ON_BN_CLICKED(IDC_CINE_PLAY, &CsampleDlg::OnBnClickedCinePlay)
	ON_BN_CLICKED(IDC_CINE_STOP, &CsampleDlg::OnBnClickedCineStop)
	ON_BN_CLICKED(IDC_CINE_NEXT, &CsampleDlg::OnBnClickedCineNext)
	ON_MESSAGE(WM_MESSAGE_UPDATE_BITMAP, &CsampleDlg::OnUpdateBitmapMessage)
	ON_MESSAGE(WM_MESSAGE_PROBE_ARRIVE, &CsampleDlg::OnProbeArriveMessage)
	ON_MESSAGE(WM_MESSAGE_PROBE_REMOVE, &CsampleDlg::OnProbeRemoveMessage)
	ON_MESSAGE(WM_MESSAGE_HID_FREEZE, OnHidFreeze)
	ON_BN_CLICKED(IDC_AUTOFIT_CHECK, &CsampleDlg::OnBnClickedAutofitCheck)
	ON_BN_CLICKED(IDC_DISPLAY_RANGE_PREV_BUTTON, &CsampleDlg::OnBnClickedDisplayRangePrevButton)
	ON_BN_CLICKED(IDC_DISPLAY_RANGE_NEXT_BUTTON, &CsampleDlg::OnBnClickedDisplayRangeNextButton)
	ON_BN_CLICKED(IDC_GO_TO_FRAME_BUTTON, &CsampleDlg::OnBnClickedGoToFrameButton)
	ON_MESSAGE(WM_MESSAGE_FREEZE_AFTER_SCANNING, OnFreezeAfterScanning)

	ON_NOTIFY(TCN_SELCHANGE, IDC_MAIN_TAB, &CsampleDlg::OnSelchangeTabcontrol)

	ON_WM_LBUTTONDOWN()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSEWHEEL()

	ON_BN_CLICKED(IDC_SCAN_MODE_B, &CsampleDlg::OnBnClickedScanModeB)
	ON_BN_CLICKED(IDC_SCAN_MODE_BCD, &CsampleDlg::OnBnClickedScanModeCfm)
	ON_BN_CLICKED(IDC_SCAN_MODE_BPW, &CsampleDlg::OnBnClickedScanModePw)

	ON_MESSAGE(WM_MESSAGE_SC_REBUILD, &CsampleDlg::OnScRebuild)	// ScInterp (INTEGRATION.md, шаг 5)
	ON_MESSAGE(WM_MESSAGE_SC_KEY, &CsampleDlg::OnScKey)			// клавиши из окна «Сравнение»
	ON_WM_CTLCOLOR()	// C:\rx: цвет строки «Постобработка»
	ON_MESSAGE(WM_MESSAGE_SC_SERIES, &CsampleDlg::OnScSeries)	// серия F8: заголовок + звук
	ON_MESSAGE(WM_MESSAGE_SC_FA, &CsampleDlg::OnScFa)			// C:\rx 25.11: вкладка «Frame Averaging» (ArtUs Studio, шаг 2)
	ON_MESSAGE(WM_MESSAGE_SC_PLAN, &CsampleDlg::OnScPlan)		// C:\rx 25.11: режим плана (кнопки)
	ON_MESSAGE(WM_MESSAGE_SC_TEST_DENSITY, &CsampleDlg::OnScTestDensity)	// 15.12d A3: test without the device (tools\ini_ui_test)
	ON_MESSAGE(WM_MESSAGE_SC_ACI, &CsampleDlg::OnScAci)		// C:\rx 11.12: вкладка «ACI» (ACI-цепочка)
	ON_MESSAGE(WM_MESSAGE_SC_ACI_CALIB, &CsampleDlg::OnScAciCalib)	// C:\rx 11.12: калибровка ACI рассчитана
	ON_MESSAGE(WM_MESSAGE_SC_CALTAB, &CsampleDlg::OnScCalTab)		// C:\rx 18.12: Calibration tab buttons
	ON_MESSAGE(WM_MESSAGE_SC_CALGRAB, &CsampleDlg::OnScCalGrab)	// C:\rx 18.12: raw I+Q frames captured
	ON_MESSAGE(WM_MESSAGE_SC_CALSTRIP, &CsampleDlg::OnScCalStrip)	// 18.12d: frame for the live strip uniformity
	ON_MESSAGE(WM_MESSAGE_SC_CALCALC, &CsampleDlg::OnScCalCalc)	// C:\rx 18.12: calibration step calculated

END_MESSAGE_MAP()

// ScInterp: Plugin4 по цепочке SDK. filter — объект с IUsgfwScanConverterPlugin3 (фильтр скан-конвертера).
// Возвращает Plugin4 со своей ссылкой или NULL. Каждый шаг пишется в sc_interp.log.
IUsgfwScanConverterPlugin4* CsampleDlg::ScGetPlugin4FromFilter(IUnknown* filter, const wchar_t* tag)
{
	IUsgfwScanConverterPlugin4* p4 = NULL;
	IUsgfwScanConverterPlugin3* p3 = NULL;
	HRESULT h = filter->QueryInterface(IID_IUsgfwScanConverterPlugin3, (void**)&p3);
	ScLog(L"Plugin4 %s: QI(IUsgfwScanConverterPlugin3) hr=0x%08X", tag, (unsigned)h);
	if (h == S_OK && p3 != NULL)
	{
		IUnknown* obj = NULL;
		h = p3->GetScanConverterObj(&obj);
		ScLog(L"Plugin4 %s: GetScanConverterObj hr=0x%08X obj=%p", tag, (unsigned)h, obj);
		SAFE_RELEASE(p3);
		if (h == S_OK && obj != NULL)
		{
			h = obj->QueryInterface(IID_IUsgfwScanConverterPlugin4, (void**)&p4);
			ScLog(L"Plugin4 %s: QI(IUsgfwScanConverterPlugin4) у объекта скан-конвертера hr=0x%08X", tag, (unsigned)h);
			SAFE_RELEASE(obj);
			if (h == S_OK && p4 != NULL)
				return p4;
			p4 = NULL;
		}
	}
	// для справки: прежний путь (INTEGRATION.md) — Plugin4 прямо у фильтра
	h = filter->QueryInterface(IID_IUsgfwScanConverterPlugin4, (void**)&p4);
	ScLog(L"Plugin4 %s: QI(IUsgfwScanConverterPlugin4) прямо у фильтра hr=0x%08X", tag, (unsigned)h);
	return (h == S_OK) ? p4 : NULL;
}

// ScInterp: перестроение карты в UI-потоке (INTEGRATION.md, шаг 5)
// C:\rx: формат пинов скан-конвертера (UI-поток). Ищем выход (FORMAT_VideoInfo) -> размер interim;
// если не найдено — прямоугольник SetOutputRect (img_w x img_h).
void CsampleDlg::ScQueryMediaTypes()
{
	if (m_plugin4 == NULL || m_sc == NULL) return;
	std::wstring all;
	int outW = 0, outH = 0, outBits = 0;
	for (int pin = 0; pin < 4; pin++)
	{
		AM_MEDIA_TYPE mt;
		ZeroMemory(&mt, sizeof(mt));
		HRESULT h = m_plugin4->GetCurrentMediaType(pin, &mt);
		wchar_t line[400];
		if (h != S_OK)
			swprintf_s(line, L"  pin %d: hr=0x%08X", pin, (unsigned)h);
		else
		{
			wchar_t ft[64] = L"", st[64] = L"";
			StringFromGUID2(mt.formattype, ft, 64);
			StringFromGUID2(mt.subtype, st, 64);
			wchar_t extra[160] = L"";
			if (mt.formattype == FORMAT_VideoInfo && mt.pbFormat && mt.cbFormat >= sizeof(VIDEOINFOHEADER))
			{
				VIDEOINFOHEADER* vi = (VIDEOINFOHEADER*)mt.pbFormat;
				swprintf_s(extra, L" VIDEOINFO %ldx%ld %d бит, biSizeImage=%lu", vi->bmiHeader.biWidth, vi->bmiHeader.biHeight,
					vi->bmiHeader.biBitCount, vi->bmiHeader.biSizeImage);
				if (outW == 0) { outW = vi->bmiHeader.biWidth; outH = abs(vi->bmiHeader.biHeight); outBits = vi->bmiHeader.biBitCount; }
			}
			else if (mt.pbFormat && mt.cbFormat >= sizeof(BULTRASOUND_INFOHEADER) && mt.formattype != FORMAT_VideoInfo)
			{
				ScFormat pf;              // 21.12: B (BULTRASOUND_INFOHEADER) or 2D compound (ULTRASOUND2D_INFO) - as MediaTypeCB
				if (ScParseInputFormat(&mt, pf))
					swprintf_s(extra, L" (%s: beams=%d points=%d pitch=%d bits=%d%s)", pf.scan2D ? L"ULTRASOUND2D_INFO" : L"BULTRASOUND_INFOHEADER",
						pf.beams, pf.points, pf.pitch, pf.bits, pf.compound ? L", Compound" : L"");
			}
			swprintf_s(line, L"  pin %d: hr=0 formattype=%s subtype=%s cbFormat=%lu%s", pin, ft, st, mt.cbFormat, extra);
			FreeMediaType(mt);
		}
		all += line; all += L"\r\n";
	}
	if (all != m_sc_mt_last)
	{
		m_sc_mt_last = all;
		ScLog(L"Plugin4->GetCurrentMediaType(pin 0..3):\r\n%s", all.c_str());
	}
	if (outW > 0 && outH > 0)
		m_sc->SetOutputHint(outW, outH, outBits, 2);
	else
		m_sc->SetOutputHint(img_w, img_h, 0, 3);
}

LRESULT CsampleDlg::OnScRebuild(WPARAM, LPARAM)
{
	ScWdScope wd_(L"OnScRebuild (GetCurrentMediaType, BuildScMap — SDK)");
	if (m_sc == NULL) return 0;
	if (m_sc->GetFormat().outSrc != 1)      // MediaTypeCB для выхода не пришёл
		ScQueryMediaTypes();
	ScLog(L"%s", m_sc->CallbackStats().c_str());
	std::wstring log;
	auto map = BuildScMap(image_properties_b, scan_line_properties_b, m_sc->GetFormat(), m_sc_ini, &log);
	m_sc->SetMap(map);
	m_sc_rebuild_count++;		// C:\rx 25.11: режим плана ждёт перестройки карты после смены плотности/глубины
	ScOwnBuildMap(L"перестройка");	// C:\rx 25.11: карта вывода ScInterp img_w x img_h
	ScLog(L"%s", log.c_str());
	ScLog(L"%s", m_sc->StatusText().c_str());
	ScUpdateTitle();
	return 0;
}

// C:\rx 25.11: ядро F7 из ini [kernel] lateral = catrom | lanczos2 | lanczos3 (по умолчанию lanczos3)
void CsampleDlg::ScLoadKernelFromIni(const wchar_t* why)
{
	if (m_sc == NULL) return;
	wchar_t buf[32] = L"";
	GetPrivateProfileStringW(L"kernel", L"lateral", L"lanczos3", buf, 32, m_sc_ini.c_str());
	ScKernel k = ScKernelFromId(buf, SC_K_LANCZOS3);
	if (k == SC_K_BILINEAR) k = SC_K_LANCZOS3;          // билинейное — это F6, для F7 не используется
	m_sc->SetKernel(k);
	ScLog(L"[%s] ini [kernel] lateral=%s -> ядро F7: %s; axial_aa=%d; [map] fit=%d", why, buf, ScKernelName(k),
		(int)GetPrivateProfileIntW(L"kernel", L"axial_aa", 0, m_sc_ini.c_str()), (int)GetPrivateProfileIntW(L"map", L"fit", 0, m_sc_ini.c_str()));
}

// C:\rx 25.11 (TASK_artus_studio_step1 п.0.1): «ArtUs Studio — сборка ГГГГ-ММ-ДД ЧЧ:ММ — <статус>»
CString ScStudioTitle(const wchar_t* status)
{
	static CString pre;
	if (pre.IsEmpty())
	{
		static const char* mon[] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
		const char* d = __DATE__;   // "Nov 25 2026"
		const char* tm = __TIME__;  // "18:07:13"
		int m = 0; for (int i = 0; i < 12; i++) if (strncmp(d, mon[i], 3) == 0) m = i + 1;
		pre.Format(L"ArtUs Studio — сборка %.4S-%02d-%02d %.5S", d + 7, m, atoi(d + 4), tm);
	}
	CString s = pre;
	if (status && *status) { s += L" — "; s += status; }
	return s;
}

void CsampleDlg::ScUpdateTitle()
{
	if (GetTickCount64() < m_sc_title_hold) return;	// показывается сообщение F8
	if (m_sc)
	{
		std::wstring st = m_sc->StatusText();
		if (m_aci_on)          // ACI-цепочка (11.12): профиль P_cal и признак «точный / ближайший» — в строке статуса
		{
			size_t q = m_aci_calib_file.find_last_of(L"\\/");
			st += L" | ACI ON: P_cal " + (q == std::wstring::npos ? m_aci_calib_file : m_aci_calib_file.substr(q + 1)) + L" (" + m_aci_calib_note + L")";
			st += m_aci.lcc.on ? L" | LCC ON" : L" | LCC off";		// 15.12
			st += std::wstring(L" | FA ") + AciFaModeTitle(m_aci_fa.mode);	// 15.12b
		}
		CString t = ScStudioTitle(st.c_str()), old;
		GetWindowText(old);
		if (old != t) SetWindowText(t);				// C:\rx 25.11: обновляется и раз в секунду — без лишней перерисовки
	}
}

// C:\rx: видимая реакция на F8. Сообщение приходит из колбэка (начало) и из потока записи (конец).
static const UINT_PTR kScTitleTimer = 0x5C08;
LRESULT CsampleDlg::OnScSeries(WPARAM w, LPARAM l)
{
	int idx = LOWORD(l), count = HIWORD(l);
	CString s;
	if (w == 0)
	{
		s = L"F8: запись серии…";
		m_sc_title_hold = (ULONGLONG)-1;			// держать до конца записи
		::KillTimer(CDialog::m_hWnd, kScTitleTimer);
	}
	else
	{
		s.Format(L"F8: записано sc_dumps\\series_%03d (%d кадров)", idx, count);
		m_sc_title_hold = GetTickCount64() + 5000;	// 5 секунд
		::SetTimer(CDialog::m_hWnd, kScTitleTimer, 5000, &CsampleDlg::ScTitleTimerProc);
	}
	SetWindowText(ScStudioTitle(s));
	ScMsgLine((LPCWSTR)s, w == 0 ? SC_MSG_REC_START : SC_MSG_REC_END);     // 24.12c: recording start / end - amber line (start held until the end)
	// то же в заголовке окна «Сравнение»
	if (m_cmp_wnd.GetSafeHwnd())
	{
		CString c;
		if (w == 0) c = L"запись серии…";
		else c.Format(L"записано: sc_dumps\\series_%03d, %d кадров", idx, count);
		m_cmp_wnd.SetSeriesStatus(c);
	}
	MessageBeep(MB_OK);
	// C:\rx 25.11: режим плана ждёт свою серию
	if (m_plan_state == PS_RECORD_WAIT)
	{
		if (w == 0 && !m_plan_series_started && m_plan_series_idx == -1) { m_plan_series_started = true; m_plan_series_idx = idx; ScLog(L"[PLAN] шаг %d: серия %03d начата (%d кадров)", m_plan_k + 1, idx, count); }
		else if (w == 1 && m_plan_series_started && idx == m_plan_series_idx) PlanTick();
	}
	return 0;
}

void CALLBACK CsampleDlg::ScTitleTimerProc(HWND h, UINT, UINT_PTR id, DWORD)
{
	::KillTimer(h, id);
	CsampleDlg* dlg = (CsampleDlg*)CWnd::FromHandlePermanent(h);
	if (dlg == NULL) return;
	dlg->m_sc_title_hold = 0;
	dlg->ScUpdateTitle();
}

// C:\rx: принудительно выключить пост-обработку Usgfw2 (TASK_rfdc_postproc_off.md, решение Дмитрия 24.11.2026).
// Usgfw2 при создании DataView берёт значения из реестра (то, что оставил EchoWave), поэтому обнуляем при каждом запуске.
// Трогаем только обработку: FrameAvg, Rejection, ClearView, ImageEnhancement, SpatialFilter, AdaptiveGain (B-режим).
// После каждой записи читаем обратно; статус — в строку главного окна, в заголовок окна сравнения и в sc_interp.log.
// [postproc] force_off=0 в sc_interp.ini — только читать и показывать, ничего не записывать.
void CsampleDlg::ForcePostprocOff(const wchar_t* where)
{
	ScWdScope wd_(L"ForcePostprocOff (контролы Usgfw2)");
	if (data_view == NULL) return;
	const bool force = GetPrivateProfileIntW(L"postproc", L"force_off", 1, m_sc_ini.c_str()) != 0;
	bool bad = false;

	// контрол с get/put_Current: offVal — значение «выключено»
	auto doCurrent = [&](auto* typeTag, const IID& iid, const wchar_t* name, LONG offVal) -> CString
	{
		using T = std::remove_pointer_t<decltype(typeTag)>;
		T* c = NULL;
		CreateUsgControl(data_view, iid, SCAN_MODE_B, 0, (void**)&c);
		if (c == NULL) { ScLog(L"Постобработка [%s]: %s — контрол не создан", where, name); bad = true; return CString(L"нет"); }
		HRESULT hw = S_FALSE;
		if (force) hw = c->put_Current(offVal);
		LONG v = -12345; HRESULT hr = c->get_Current(&v);
		c->Release();
		ScLog(L"Постобработка [%s]: %s put_Current(%ld) hr=0x%08X%s; get_Current hr=0x%08X -> %ld",
			where, name, offVal, (unsigned)hw, force ? L"" : L" (не вызывали, force_off=0)", (unsigned)hr, v);
		if (FAILED(hr)) { bad = true; return CString(L"ошибка"); }
		if (v != offVal) bad = true;
		CString s; s.Format(L"%ld", v); return s;
	};
	// контрол с get/put_Enabled: optional — отсутствие контрола не ошибка
	auto doEnabled = [&](auto* typeTag, const IID& iid, const wchar_t* name, bool optional) -> CString
	{
		using T = std::remove_pointer_t<decltype(typeTag)>;
		T* c = NULL;
		CreateUsgControl(data_view, iid, SCAN_MODE_B, 0, (void**)&c);
		if (c == NULL) { ScLog(L"Постобработка [%s]: %s — контрол не создан", where, name); if (!optional) bad = true; return CString(L"нет"); }
		HRESULT hw = S_FALSE;
		if (force) hw = c->put_Enabled(FALSE);
		LONG v = -12345; HRESULT hr = c->get_Enabled(&v);
		c->Release();
		ScLog(L"Постобработка [%s]: %s put_Enabled(0) hr=0x%08X%s; get_Enabled hr=0x%08X -> %ld",
			where, name, (unsigned)hw, force ? L"" : L" (не вызывали, force_off=0)", (unsigned)hr, v);
		if (FAILED(hr)) { bad = true; return CString(L"ошибка"); }
		if (v != 0) { bad = true; return CString(L"on"); }
		return CString(L"off");
	};

	// FrameAvg: шкала пользователя 0,2,3,...,8; user 0 = raw 1 = без усреднения (Usgfw2 UsgFrameAvg.cpp:235-239, 327).
	// put_Current(1) давал 2 (sc_interp.log 16:38:26) — поэтому пишем 0. Шкалу get_Values — в лог один раз за запуск.
	if (!m_pp_scale_logged)
	{
		IUsgFrameAvg* c = NULL;
		CreateUsgControl(data_view, IID_IUsgFrameAvg, SCAN_MODE_B, 0, (void**)&c);
		if (c != NULL)
		{
			IUsgValues* vals = NULL; HRESULT hv = c->get_Values(&vals);
			LONG n = 0; HRESULT hn = vals ? vals->get_Count(&n) : E_POINTER;
			CString s;
			for (LONG i = 0; vals && i < n; i++)
			{
				VARIANT it; VariantInit(&it);
				HRESULT hi = vals->Item(i, &it);
				CString one;
				if (SUCCEEDED(hi) && SUCCEEDED(VariantChangeType(&it, &it, 0, VT_I4))) one.Format(L"%ld", it.lVal);
				else one.Format(L"?(hr=0x%08X)", (unsigned)hi);
				VariantClear(&it);
				if (i) s += L","; s += one;
			}
			SAFE_RELEASE(vals);
			c->Release();
			ScLog(L"Постобработка: FrameAvg get_Values hr=0x%08X, get_Count hr=0x%08X -> %ld; шкала user-значений: %s",
				(unsigned)hv, (unsigned)hn, n, (LPCWSTR)s);
			m_pp_scale_logged = true;
		}
	}
	CString fa  = doCurrent((IUsgFrameAvg*)NULL,          IID_IUsgFrameAvg,          L"FrameAvg",         0);
	if (fa == L"0") fa = L"0(off)";
	CString rj  = doCurrent((IUsgRejection2*)NULL,        IID_IUsgRejection2,        L"Rejection",        0);
	CString cv  = doEnabled((IUsgClearView*)NULL,         IID_IUsgClearView,         L"ClearView",        false);
	CString ie  = doEnabled((IUsgImageEnhancement*)NULL,  IID_IUsgImageEnhancement,  L"ImageEnhancement", false);
	CString sp  = doEnabled((IUsgSpatialFilter*)NULL,     IID_IUsgSpatialFilter,     L"SpatialFilter",    true);
	CString agc = doEnabled((IUsgAdaptiveGain*)NULL,      IID_IUsgAdaptiveGain,      L"AdaptiveGain",     true);

	// NeatView прямо в скан-конвертере: IUsgClearView::get_Enabled — только флаг контрола (UsgClearView.cpp:3163),
	// а обработку делает CScanConvBFilter::Transform по m_fPerformNeatViewProcessing (ScanConvBFilter.cpp:778-1000).
	// Объект скан-конвертера: IUsgScanConverterPlugin::get_ScanConverter -> Plugin3::GetScanConverterObj (как для Plugin4),
	// у него QueryInterface(IID_ISpeckleReductionCtrl) (usgfw.h:3391-3415).
	CString nv;
	{
		IUsgScanConverterPlugin* scpl = NULL;
		CreateUsgControl(data_view, IID_IUsgScanConverterPlugin, SCAN_MODE_B, 0, (void**)&scpl);
		IUnknown* filt = NULL;
		HRESULT h1 = scpl ? scpl->get_ScanConverter(&filt) : E_POINTER;
		IUsgfwScanConverterPlugin3* p3 = NULL;
		HRESULT h2 = filt ? filt->QueryInterface(IID_IUsgfwScanConverterPlugin3, (void**)&p3) : E_POINTER;
		IUnknown* conv = NULL;
		HRESULT h3 = p3 ? p3->GetScanConverterObj(&conv) : E_POINTER;
		ISpeckleReductionCtrl* sr = NULL;
		HRESULT h4 = conv ? conv->QueryInterface(IID_ISpeckleReductionCtrl, (void**)&sr) : E_POINTER;
		HRESULT h5 = S_FALSE;
		if (sr == NULL && filt != NULL)        // запасной путь: сам фильтр
			h5 = filt->QueryInterface(IID_ISpeckleReductionCtrl, (void**)&sr);
		ScLog(L"Постобработка [%s]: NeatView: IUsgScanConverterPlugin=%p; get_ScanConverter hr=0x%08X %p; QI(Plugin3) hr=0x%08X; "
			L"GetScanConverterObj hr=0x%08X %p; QI(ISpeckleReductionCtrl) у объекта hr=0x%08X; у фильтра hr=0x%08X%s",
			where, scpl, (unsigned)h1, filt, (unsigned)h2, (unsigned)h3, conv, (unsigned)h4, (unsigned)h5, h5 == S_FALSE ? L" (не нужно)" : L"");
		if (sr == NULL)
		{
			nv = L"нет интерфейса (из скан-конвертера)";
			bad = true;
		}
		else
		{
			BOOL en1 = sr->IsProcessingEnabled();
			HRESULT hw = S_FALSE;
			BOOL en2 = en1;
			if (en1 && force)
			{
				hw = sr->EnableProcessing(FALSE);
				en2 = sr->IsProcessingEnabled();
			}
			int cur = -12345; HRESULT hc = sr->GetCurrentSetting(&cur);
			BSTR pf = NULL; HRESULT hp = sr->GetParameterFile(&pf);
			ScLog(L"Постобработка [%s]: NeatView IsProcessingEnabled -> %d; EnableProcessing(FALSE) hr=0x%08X%s; IsProcessingEnabled -> %d; "
				L"GetCurrentSetting hr=0x%08X -> %d; GetParameterFile hr=0x%08X -> \"%s\"",
				where, (int)en1, (unsigned)hw,
				!en1 ? L" (не нужно, уже выключено)" : (force ? L"" : L" (не вызывали, force_off=0)"),
				(int)en2, (unsigned)hc, cur, (unsigned)hp, pf ? pf : L"");
			if (pf) SysFreeString(pf);
			sr->Release();
			if (en2) { nv = L"ON (из скан-конвертера)"; bad = true; }
			else nv = L"off (из скан-конвертера)";
		}
		SAFE_RELEASE(conv);
		SAFE_RELEASE(p3);
		SAFE_RELEASE(filt);
		SAFE_RELEASE(scpl);
	}

	CString t;
	t.Format(L"Постобработка: FrameAvg=%s, Rejection=%s, ClearView=%s, IE=%s, Spatial=%s, AGC=%s, NeatView=%s",
		(LPCWSTR)fa, (LPCWSTR)rj, (LPCWSTR)cv, (LPCWSTR)ie, (LPCWSTR)sp, (LPCWSTR)agc, (LPCWSTR)nv);
	if (!force) t += L" (force_off=0: не записывали)";
	if (bad) t += L" — НЕ ВСЁ ВЫКЛЮЧЕНО";

	m_pp_text = (LPCWSTR)t;
	m_pp_bad = bad;
	ScLog(L"[%s] %s", where, (LPCWSTR)t);
	if (m_lblPostproc.GetSafeHwnd())
	{
		m_lblPostproc.SetWindowText(t);
		m_lblPostproc.Invalidate();
	}
	m_cmp_wnd.SetPostprocStatus(t);     // сохраняется и до создания окна (F11)
	if (bad)
		MessageBeep(MB_ICONEXCLAMATION);
}

// C:\rx: строка «Постобработка» красным, если не всё выключено
HBRUSH CsampleDlg::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	HBRUSH hbr = CDialog::OnCtlColor(pDC, pWnd, nCtlColor);
	if (pWnd && m_lblPostproc.GetSafeHwnd() && pWnd->GetSafeHwnd() == m_lblPostproc.GetSafeHwnd())
		pDC->SetTextColor(m_pp_bad ? RGB(220, 0, 0) : RGB(0, 110, 0));
	if (pWnd && m_lblMsg.GetSafeHwnd() && pWnd->GetSafeHwnd() == m_lblMsg.GetSafeHwnd())
		pDC->SetTextColor(ScMsgColor());     // 24.12c: message line (dark palette: ui_text / ui_warn / ui_error)
	return hbr;
}

// C:\rx: раз в секунду обновить вторую строку и заголовок «Сравнения» (TASK_rfdc_titles.md п.2)
void CALLBACK CsampleDlg::ScInfoTimerProc(HWND h, UINT, UINT_PTR, DWORD)
{
	ScWdScope wd_(L"ScInfoTimerProc (ScMetaUpdate: get_Current плотности/глубины; PerfSnap: get_FramesDrawn/get_CurrentPosition)");
	CsampleDlg* dlg = (CsampleDlg*)CWnd::FromHandlePermanent(h);
	if (dlg == NULL) return;
	dlg->ScMetaUpdate(L"таймер", false);
	dlg->ScOwnSyncKernel();
	// ArtUs Studio шаг 2 п.0: окна подсказок и сообщений плана — справа от изображения (над вкладками), не поверх картинки
	{
		CRect cr; dlg->GetClientRect(&cr);
		CRect side(dlg->img_x + dlg->img_w + 8, cr.top, cr.right, cr.bottom);
		if (side.Width() < 400) side = CRect(cr.right - 400, cr.top, cr.right, cr.bottom);
		dlg->ClientToScreen(&side);
		dlg->m_rec_wnd.SetPlace(side);
		dlg->m_plan_msg.SetPlace(side);
	}
	// C:\rx 25.11: замер раз в 2 с (TASK_rfdc_own_display.md п.2.1)
	ULONGLONG now = GetTickCount64();
	if (now - dlg->m_perf_prev.t >= 1900)
	{
		ScPerfSnap s = dlg->PerfSnap(0);
		if (dlg->m_perf_prev.t != 0)
		{
			std::wstring txt = dlg->PerfText(dlg->PerfRates(dlg->m_perf_prev, s));
			ScLog(L"[PERF] %s", txt.c_str());
			if (dlg->m_lblPerf.GetSafeHwnd()) dlg->m_lblPerf.SetWindowText(txt.c_str());
		}
		dlg->m_perf_prev = s;
	}
	dlg->ScUpdateTitle();		// C:\rx 25.11: «Render N.N мс» в строке статуса (заголовок главного окна)
}

// C:\rx: метки плотности линий и глубины (TASK_rfdc_meta_labels.md). Только чтение контролов.
// line_density_value — b_lines_density_ctrl->get_Current; line_density_text — текст в главном окне рядом с «Lines Density:»
// (IDC_LINES_DENSITY_STATIC на вкладке B Controls); depth_mm — depth_ctrl->get_Current (SCAN_MODE_B).
// Строка «плотность=…, глубина=… мм» — в sc_interp.log (при изменении или forceLog) и в заголовок окна «Сравнение»;
// строки key=value — в ScInterpCallback для dump_NNN_meta.txt следующей серии.
void CsampleDlg::ScMetaUpdate(const wchar_t* why, bool forceLog)
{
	LONG ldv = 0; HRESULT hl = E_POINTER;
	if (b_lines_density_ctrl) hl = b_lines_density_ctrl->get_Current(&ldv);
	CString ldt;
	if (m_b_controls && m_b_controls->GetSafeHwnd()) m_b_controls->GetDlgItemText(IDC_LINES_DENSITY_STATIC, ldt);
	ldt.Trim();
	// TASK_rfdc_titles.md п.3: подпись пустая или «-» -> название из IUsgLineDensity::get_Current
	// (те же названия, что в CBControls::B_LinesDensityUpdateGUI)
	if ((ldt.IsEmpty() || ldt == L"-") && SUCCEEDED(hl))
	{
		if (ldv >= 1000) ldt.Format(L"%ld", ldv - 1000);
		else if (ldv == LINE_DENSITY_LOW) ldt = L"Low";
		else if (ldv == LINE_DENSITY_MEDIUM_FAST) ldt = L"Medium S";
		else if (ldv == LINE_DENSITY_MEDIUM) ldt = L"Medium";
		else if (ldv == LINE_DENSITY_STANDARD_FAST) ldt = L"Standard S";
		else if (ldv == LINE_DENSITY_STANDARD) ldt = L"Standard";
		else if (ldv == LINE_DENSITY_HIGH) ldt = L"High";
		else ldt.Format(L"%ld", ldv);
	}
	LONG dep = 0; HRESULT hd = E_POINTER;
	if (depth_ctrl) hd = depth_ctrl->get_Current(&dep);

	CString sv, sd;
	if (SUCCEEDED(hl)) sv.Format(L"%ld", ldv); else sv = L"нет";
	if (SUCCEEDED(hd)) sd.Format(L"%ld", dep); else sd = L"нет";
	CString line;
	line.Format(L"плотность=%s, глубина=%s мм", ldt.IsEmpty() ? L"?" : (LPCWSTR)ldt, (LPCWSTR)sd);

	if (forceLog || m_meta_last != (LPCWSTR)line)
		ScLog(L"[%s] %s (line_density_value=%s)", why, (LPCWSTR)line, (LPCWSTR)sv);
	m_meta_last = (LPCWSTR)line;

	// TASK_rfdc_titles.md: короткая строка в заголовок «Сравнения» и вторая строка в главном окне
	CString sBeams = L"?", sPts = L"?", sPt = L"?", sMis = L"?";
	if (m_sc)
	{
		ScFormat f = m_sc->GetFormat();
		if (f.beams > 0) sBeams.Format(L"%d", f.beams);
		if (f.points > 0) sPts.Format(L"%d", f.points);
		if (f.pointTime > 0) sPt.Format(L"%lu", (unsigned long)f.pointTime);
		sMis.Format(L"%ld", m_sc->SizeMismatch());
	}
	LPCWSTR ppShort = m_pp_text.empty() ? L"Постобр.: ?" : (m_pp_bad ? L"Постобр.: НЕ ВСЁ ВЫКЛ" : L"Постобр.: OK");
	// C:\rx 25.11: ядро F7, Render, раскладка (TASK_scinterp_layout_kernels.md п.1.3, 2.4, 4.2)
	CString sKern = L"—", sRender = L"—", sLayout = L"Раскладка: —";
	if (m_sc)
	{
		ScMode md = m_sc->GetMode();
		sKern = md == SC_NATIVE ? L"F5 штатный" : md == SC_OWN_BILINEAR ? L"F6 билинейное" : CString(L"F7 ") + ScKernelName(m_sc->GetKernel());
		if (md == SC_NATIVE) sKern += CString(L" (F7: ") + ScKernelName(m_sc->GetKernel()) + L")";
		if (m_sc->LastRenderMs() > 0) sRender.Format(L"%.1f мс", m_sc->LastRenderMs());
		sLayout = m_sc->LayoutText().c_str();
	}
	CString shortT;
	shortT.Format(L"%s | %s | %s мм | лучей %s | несовп. %s | %s",
		(LPCWSTR)sKern, ldt.IsEmpty() ? L"?" : (LPCWSTR)ldt, (LPCWSTR)sd, (LPCWSTR)sBeams, (LPCWSTR)sMis, ppShort);
	m_cmp_wnd.SetMetaStatus(shortT);
	if (m_lblInfo.GetSafeHwnd())
	{
		CString info;
		info.Format(L"Плотность: %s   Глубина: %s мм   Лучей: %s   Точек: %s x %s нс   Несовпадений размера: %s   Ядро: %s   Render %s   %s",
			ldt.IsEmpty() ? L"?" : (LPCWSTR)ldt, (LPCWSTR)sd, (LPCWSTR)sBeams, (LPCWSTR)sPts, (LPCWSTR)sPt, (LPCWSTR)sMis,
			(LPCWSTR)sKern, (LPCWSTR)sRender, (LPCWSTR)sLayout);
		CString old; m_lblInfo.GetWindowText(old);
		if (old != info) m_lblInfo.SetWindowText(info);
	}

	if (m_sc)
	{
		CString kv;
		kv.Format(L"line_density_value=%s\nline_density_text=%s\ndepth_mm=%s\n",
			SUCCEEDED(hl) ? (LPCWSTR)sv : L"", (LPCWSTR)ldt, SUCCEEDED(hd) ? (LPCWSTR)sd : L"");
		// C:\rx 25.11 (п.1.5): окно изображения и DPI
		extern int g_sc_dpi_requested;
		UINT dpi = ScDpiForWindow(CDialog::m_hWnd);
		CString kv2;
		kv2.Format(L"img_w=%d\nimg_h=%d\ndpi_aware=%d\ndpi_awareness_actual=%d\nwindows_scale_percent=%u\nreal_system_scale_percent=%u\n",
			img_w, img_h, g_sc_dpi_requested, ScDpiAwareness(), dpi ? dpi * 100 / 96 : 0, ScRealSystemDpi() * 100 / 96);
		kv += kv2;
		// C:\rx 25.11 (ArtUs Studio, шаг 1 п.0.4): версия Usgfw2 в meta каждой серии
		ScFindUsgfw2();
		kv += (L"usgfw2_path=" + m_usgfw_path + L"\nusgfw2_version=" + m_usgfw_ver + L"\n").c_str();
		int n = WideCharToMultiByte(CP_UTF8, 0, kv, -1, NULL, 0, NULL, NULL);
		std::string u8(n > 0 ? n - 1 : 0, '\0');
		if (n > 1) WideCharToMultiByte(CP_UTF8, 0, kv, -1, &u8[0], n, NULL, NULL);
		m_sc->SetSeriesMeta(u8);
	}
}

// ScInterp: клавиши (INTEGRATION.md, шаг 6) + F11 — окно «Сравнение»
bool CsampleDlg::ScHandleKey(UINT vk)
{
	ScWdScope wd_(L"ScHandleKey (F2–F11)");
	// 18.12: during a calibration pass Esc aborts it; the F keys that change the chain or reload the ini wait for its end
	if (m_cal.Running())
	{
		if (vk == VK_ESCAPE) { ScCalAbort(L"Esc"); return true; }
		if (vk == VK_F2 || vk == VK_F4 || vk == VK_F9 || vk == VK_F12) { ScCalMsg(L"Calibration pass running - this key waits for its end (Esc aborts the pass)", true); return true; }
	}
	if (vk == VK_F11)
	{
		if (m_cmp_wnd.GetSafeHwnd() == NULL)
		{
			if (m_sc_ini.empty())
			{
				wchar_t dir[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, dir);
				m_sc_ini = std::wstring(dir) + L"\\sc_interp.ini";
			}
			if (!m_cmp_wnd.CreateCompare(this, &m_sc, m_sc_ini))
				return true;
		}
		if (!m_sc_enabled)
			m_cmp_wnd.SetNoScText(L"ScInterp выключен в sc_interp.ini: [sc] enable=0");
		m_cmp_wnd.ShowCompare(!m_cmp_wnd.IsShown());
		return true;
	}
	if (vk == VK_F2 && (GetKeyState(VK_SHIFT) & 0x8000) == 0)
	{
		// ACI-цепочка (11.12): F2 — вкл/выкл (FA перенесён на Shift+F2)
		ScAciSetOn(!m_aci_on, L"F2");
		return true;
	}
	if (vk == VK_F3 && (GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000) == 0)
	{
		// 22.12b (TASK_artus_studio_compound_rules.md): Ctrl+F3 - compound rule Mean -> SDK pyramid -> Pyramid dB -> Mean; banner + message + beep
		ScCompCycleRule(L"Ctrl+F3");
		return true;
	}
	if (vk == VK_F3 && (GetKeyState(VK_SHIFT) & 0x8000))
	{
		// 18.12 (TASK_artus_studio_compound.md): Shift+F3 - compound geometry Corrected <-> Naive (A/B); banner + message + beep
		m_comp.geom = m_comp.geom == ACI_COMP_CORRECTED ? ACI_COMP_NAIVE : ACI_COMP_CORRECTED;
		ScBanner(m_comp.geom == ACI_COMP_CORRECTED ? L"COMPOUND CORRECTED" : L"COMPOUND NAIVE");     // 24.12c: overlay mode only
		std::wstring m = std::wstring(L"Shift+F3: compound geometry ") + AciCompGeomTitle(m_comp.geom)
			+ (m_comp.geom == ACI_COMP_NAIVE ? L" (z = r, no offsets, no level correction - A/B only)" : L" (z = r cos(theta), offsets, level correction)");
		if (!m_comp.enabled) m += L" - compound is off (Compound tab)";
		ScCompApply(L"Shift+F3", m.c_str());
		return true;
	}
	if (vk == VK_F2 || vk == VK_F3)
	{
		// ArtUs Studio шаг 2: Shift+F2 (было F2) — FA вкл/выкл, F3 — карта движения
		// 24.12c (TASK_artus_studio_fa_single.md, item 2): with the ACI chain on Shift+F2 changes nothing in [fa] - message + beep
		if (vk == VK_F2 && m_aci_on)
		{
			ScLog(L"[FA] [Shift+F2] ACI chain is on: [fa] not changed (native FA %s); frame averaging of the ACI picture: Shift+F12 (now %s)", m_fa.on ? L"on" : L"off", AciFaModeTitle(m_aci_fa.mode));
			ScMsg(L"ACI is on: use Shift+F12", SC_MSG_WARN, true);
		}
		else if (vk == VK_F2) { m_fa.on = !m_fa.on; ScFaApply(L"Shift+F2", m_fa.on ? (m_own_on ? L"Shift+F2: frame averaging (native picture) ON" : L"Shift+F2: frame averaging (native picture) on - works with the ScInterp output (F4), which is off now") : L"Shift+F2: frame averaging (native picture) off"); }
		else { m_fa_map = !m_fa_map; ScFaApply(L"F3", ScFaMapMsg(L"F3").c_str()); }
		return true;
	}
	if (vk == VK_F4)
	{
		// C:\rx 25.11: вывод ScInterp в главном окне вкл/выкл (TASK_rfdc_own_display.md п.1.1)
		m_own_on = !m_own_on;
		const ULONGLONG tF4 = GetTickCount64();
		ScOwnApply(L"F4");
		const ULONGLONG dF4 = GetTickCount64() - tF4;
		CString s;
		if (m_own_on) s.Format(L"F4: ВЫВОД ScInterp ВКЛЮЧЁН — ядро %s, картинка Usgfw2 %s, не чаще %d к/с", ScKernelShort(m_own.Kernel()), ScMixerTinyWanted() ? L"маленькая (tiny)" : L"под выводом ScInterp (full)", m_own.MaxFps());
		else s = L"F4: вывод ScInterp выключен — снова картинка Usgfw2";
		ScLog(L"[F4] own output %s, Usgfw2 picture %s: switched in %llu ms (24.12, TASK_artus_studio_tracking_latency.md 4.1: full picture back within 0.3 s)",
			m_own_on ? L"on" : L"off", m_mixer_tiny == 1 ? L"small" : L"full", dF4);
		SetWindowText(ScStudioTitle(s));
		m_sc_title_hold = GetTickCount64() + 4000;
		::SetTimer(CDialog::m_hWnd, kScTitleTimer, 4000, &CsampleDlg::ScTitleTimerProc);
		if (m_cmp_wnd.GetSafeHwnd()) m_cmp_wnd.SetSeriesStatus(s);
		ScMsgLine((LPCWSTR)s, SC_MSG_INFO);     // 24.12c
		MessageBeep(MB_OK);
		return true;
	}
	if (vk == VK_F12 && (GetKeyState(VK_SHIFT) & 0x8000))
	{
		// 15.12b: Shift+F12 - frame averaging of the ACI chain: Off -> Traditional 1 -> 2 -> 3 -> Adaptive -> Off; banner + beep
		m_aci_fa.mode = (m_aci_fa.mode + 1) % ACI_FA_MODES;
		ScAciFaApply(L"Shift+F12", true);
		return true;
	}
	if (vk == VK_F12)
	{
		// 15.12: F12 - LCC on/off (instant A/B), banner "LCC ON" / "LCC OFF" on the image for 1 s + beep
		ScLccToggle(L"F12");
		return true;
	}
	// 18.12c (TASK_artus_studio_calib_grid_fix.md item 6): F9 (reload the ini) works without ScInterp too; F5-F8 need it
	if (m_sc == NULL && vk != VK_F9)
		return false;
	switch (vk)
	{
	case VK_F5: m_sc->SetMode(SC_NATIVE); ScOwnSyncKernel(); ScUpdateTitle(); return true;
	case VK_F6: m_sc->SetMode(SC_OWN_BILINEAR); ScOwnSyncKernel(); ScUpdateTitle(); return true;
	case VK_F7:
		// C:\rx 25.11: F7 — «своё ядро» (ядро F7). Если F7 уже включён — следующее ядро по кругу:
		// Кэтмулл-Ром -> Ланцош 2 -> Ланцош 3 -> Кэтмулл-Ром; иначе включить F7 с текущим ядром (из ini или прошлого выбора)
		if (m_sc->GetMode() == SC_LANCZOS3)
		{
			ScKernel k = m_sc->GetKernel();
			k = (k == SC_K_CATROM) ? SC_K_LANCZOS2 : (k == SC_K_LANCZOS2) ? SC_K_LANCZOS3 : SC_K_CATROM;
			m_sc->SetKernel(k);
		}
		m_sc->SetMode(SC_LANCZOS3);
		ScLog(L"F7: ядро ScInterp — %s (%s)", ScKernelName(m_sc->GetKernel()), ScKernelShort(m_sc->GetKernel()));
		ScOwnSyncKernel();
		m_sc_title_hold = 0;
		ScUpdateTitle(); ScMetaUpdate(L"F7", false);
		return true;
	case VK_F8: ScMetaUpdate(L"запись серии", true); m_sc->RequestDump(); ScLog(L"F8: запрошена серия из 20 кадров (снимается в InInterimBufferCB); %s", m_sc->CallbackStats().c_str()); return true;
	case VK_F9:                                                   // перечитать sc_interp.ini
		{	// 18.12c: the key is logged with the window that has the focus (check that F9 works from every element)
			HWND fh = ::GetFocus(); wchar_t cls[64] = L"-", tx[64] = L"";
			if (fh) { ::GetClassNameW(fh, cls, 64); ::GetWindowTextW(fh, tx, 64); }
			ScLog(L"[KEY] F9: reload sc_interp.ini (focus: %s \"%s\" id %d; ScInterp %s)", cls, tx, fh ? ::GetDlgCtrlID(fh) : 0, m_sc ? L"connected" : L"not connected");
		}
		ScIni::FlushSync(3000);		// 15.12d: values not written yet go to the file first, then the file is read
		{	// 17.12: an old section pasted into the ini by hand is renamed here too (visible message + beep)
			std::wstring mn; ScAciCompat::MigrateIni(m_sc_ini, mn);
			if (!mn.empty()) { ScLog(L"[INI] F9: names before 17.12 (ACI rename): %s", mn.c_str()); m_ini_migrate_note = mn; m_ini_migrate_shown = false; }
		}
		ScLoadKernelFromIni(L"F9");
		ScFaLoadIni(L"F9"); ScFaApply(L"F9", NULL);	// ArtUs Studio шаг 2: [fa]
		{	// ACI-цепочка (11.12): [aci], включая константы (п.7) — изменения показываются в сообщении
			const std::wstring ch = ScAciLoadIni(L"F9");
			const std::wstring lc = ScLccLoadIni(L"F9");			// 15.12: [lcc]
			const std::wstring fc = ScAciFaLoadIni(L"F9");		// 15.12b: [aci_fa], [display]
			ScAciFaApply(L"F9", false);
			const std::wstring cc = ScCompLoadIni(L"F9");		// 18.12: [compound]
			ScCompApply(L"F9", NULL, false);
			const bool tintWas = m_tint;
			std::wstring vw = ScViewLoadIni();
			// 15.12d part B: dark_ui / palette changed -> apply, remove or repaint at once
			if (m_dark_ui && !ScDarkUi::Applied()) { ScDarkUi::Apply(CDialog::m_hWnd); m_dark_applied = true; vw += std::wstring(vw.empty() ? L"" : L"; ") + L"dark interface ON"; ScLog(L"[ACI] dark interface applied (F9): %s", ScDarkUi::Report().c_str()); }
			else if (!m_dark_ui && ScDarkUi::Applied()) { ScDarkUi::Remove(CDialog::m_hWnd); vw += std::wstring(vw.empty() ? L"" : L"; ") + L"dark interface off (system look)"; ScLog(L"[ACI] dark interface removed (F9, dark_ui=0)"); }
			else if (m_dark_ui && !vw.empty()) ScDarkUi::Redraw(CDialog::m_hWnd);
			if (!m_cal.Running()) { ScCalLoadIni(); ScCalBuildGrid(L"F9"); ScCalUpdateActive(L"F9"); m_cal_page.SetHeader(ScCalHeaderText()); }	// 18.12: [calib], active.json
			ScAciSelectCalib(L"F9", true);
			std::wstring m = std::wstring(L"F9: [aci] reloaded - ACI chain ") + (m_aci_on ? L"ON" : L"off") + L"; " + (ch.empty() ? L"constants unchanged" : L"constants: " + ch)
				+ L"; " + ScAciNoiseStr()     // 21.12: noise_margin_db
				+ L" | [lcc]: " + ScLccStr(m_aci.lcc) + (lc.empty() ? L", unchanged" : L"; changes: " + lc)
				+ L" | " + ScAciFaStr() + (fc.empty() ? L"" : L" (" + fc + L")")
				+ L" | [compound]: " + ScCompParamStr() + (cc.empty() ? L"" : L" (" + cc + L")")
				+ (!fc.empty() && fc.find(L"ERROR") == std::wstring::npos && m_aci_on && m_own.Frozen() ? L" - FA change applies after Run" : L"") + (tintWas != m_tint ? (m_tint ? L" | tint ON" : L" | tint off") : L"") + (vw.empty() ? L"" : L" | [display]: " + vw);
			ScAciApply(L"F9", m.c_str(), ch.find(L"ERROR") != std::wstring::npos || lc.find(L"ERROR") != std::wstring::npos || fc.find(L"ERROR") != std::wstring::npos || vw.find(L"ERROR") != std::wstring::npos || cc.find(L"ERROR") != std::wstring::npos);
		}                               // C:\rx 25.11: [kernel] lateral; [map] fit и [kernel] axial_aa — в BuildScMap
		PostMessage(WM_MESSAGE_SC_REBUILD);
		if (m_cmp_wnd.GetSafeHwnd()) m_cmp_wnd.ReloadIni();
		return true;
	}
	return false;
}

LRESULT CsampleDlg::OnScKey(WPARAM w, LPARAM l)
{
	if (l == 0x5348)
	{	// 24.12c (TASK_artus_studio_fa_single.md, checks without the window in the foreground): the key with Shift held - the Shift
		// state of this thread is set for the call and put back
		BYTE ks[256] = {}, k0[256] = {};
		GetKeyboardState(k0); memcpy(ks, k0, sizeof ks); ks[VK_SHIFT] |= 0x80; ks[VK_LSHIFT] |= 0x80;
		SetKeyboardState(ks);
		const bool r = ScHandleKey((UINT)w);
		SetKeyboardState(k0);
		ScLog(L"[TEST] key %u with Shift (WM_MESSAGE_SC_KEY, lParam 0x5348)", (unsigned)w);
		return r ? 1 : 0;
	}
	return ScHandleKey((UINT)w) ? 1 : 0;		// 0 — не выполнено (например, ScInterp не подключён)
}

// =================================================================================================
// C:\rx 25.11: РЕЖИМ ПЛАНА (TASK_rfdc_plan_mode.md ч.1). Всё в UI-потоке: таймер 200 мс (0x5C0A) + сообщения.
// План может менять ТОЛЬКО: Lines Density, Depth (SCAN_MODE_B), режим/ядро ScInterp, число кадров серии (ScPlan.h).
// Передача, мощность, частота, фокус, усиление, TGC, DR, реестр — нет кода, который мог бы их тронуть из плана.
// =================================================================================================

static bool ScWriteUtf8File(const std::wstring& path, const std::wstring& text)
{
	FILE* f = NULL;
	if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) return false;
	std::string u = "\xEF\xBB\xBF" + ScUtf8(text);
	fwrite(u.data(), 1, u.size(), f);
	fclose(f);
	return true;
}

static std::wstring ScTimeIso(const SYSTEMTIME& t)
{
	wchar_t b[40]; swprintf_s(b, L"%04d-%02d-%02dT%02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	return b;
}

std::wstring CsampleDlg::PlanDir(const wchar_t* sub) { return m_plan_root + L"\\" + sub; }

void CALLBACK CsampleDlg::ScPlanTimerProc(HWND h, UINT, UINT_PTR, DWORD)
{
	CsampleDlg* dlg = (CsampleDlg*)CWnd::FromHandlePermanent(h);
	if (dlg) dlg->PlanTick();
}

double CsampleDlg::PlanFps() { return m_plan_fps; }

// сканирование B идёт и кадры приходят (последние 3 с)
bool CsampleDlg::PlanScanning(std::wstring* why)
{
	std::wstring w;
	if (m_sc == NULL) w = L"ScInterp не подключён (датчик не подключён или [sc] enable=0)";
	else if (data_view == NULL) w = L"датчик отключён или сканирование не запущено";
	else if (b_lines_density_ctrl == NULL || depth_ctrl == NULL) w = L"контролы Lines Density / Depth не созданы";
	else
	{
		ULONG sm = SCAN_MODE_UNKNOWN; data_view->get_ScanMode(&sm);
		if (sm != SCAN_MODE_B) w = L"режим сканирования не B";
		else if (GetTickCount64() - m_plan_last_frames_t > 3000) w = L"кадры не идут 3 с (заморожено или датчик отключён)";
	}
	if (why) *why = w;
	return w.empty();
}

bool CsampleDlg::PlanCheckAnomaly(std::wstring& why, bool checkFrames)
{
	why.clear();
	if (m_sc == NULL) why = L"ScInterp отключён (датчик отключён?)";
	else if (data_view == NULL) why = L"датчик отключён или сканирование остановлено";
	else
	{
		ULONG sm = SCAN_MODE_UNKNOWN; data_view->get_ScanMode(&sm);
		if (sm != SCAN_MODE_B) why = L"режим сканирования сменился (не B)";
		else if (m_pp_bad) why = L"строка постобработки красная: " + m_pp_text;
		else if (checkFrames && GetTickCount64() - m_plan_last_frames_t > 3000) why = L"кадры не идут больше 3 с (заморожено или датчик отключён)";
	}
	return !why.empty();
}

// допустимые значения у контролов (get_Values) — для проверки плана
bool CsampleDlg::PlanGetLimits(ScPlanLimits& lim, std::wstring& why)
{
	auto read = [](auto* ctrl, std::vector<long>& out) -> HRESULT
	{
		if (!ctrl) return E_POINTER;
		IUsgValues* vals = NULL;
		HRESULT hr = ctrl->get_Values(&vals);
		if (FAILED(hr) || !vals) return FAILED(hr) ? hr : E_POINTER;
		LONG n = 0; vals->get_Count(&n);
		for (LONG i = 0; i < n; i++)
		{
			VARIANT it; VariantInit(&it);
			if (SUCCEEDED(vals->Item(i, &it)) && SUCCEEDED(VariantChangeType(&it, &it, 0, VT_I4))) out.push_back(it.lVal);
			VariantClear(&it);
		}
		vals->Release();
		return S_OK;
	};
	std::vector<long> dens, deps;
	HRESULT h1 = read(b_lines_density_ctrl, dens), h2 = read(depth_ctrl, deps);
	for (long v : dens) lim.densities.push_back({ ScPlanDensityName(v), v });
	lim.depths = deps;
	std::wstring sd, sp;
	for (auto& d : lim.densities) { wchar_t b[48]; swprintf_s(b, L"%s(%ld) ", d.name.c_str(), d.value); sd += b; }
	for (long d : deps) { wchar_t b[16]; swprintf_s(b, L"%ld ", d); sp += b; }
	ScLog(L"[PLAN] допустимые значения: Lines Density get_Values hr=0x%08X: %s; Depth get_Values hr=0x%08X: %s мм",
		(unsigned)h1, sd.c_str(), (unsigned)h2, sp.c_str());
	if (FAILED(h1) || FAILED(h2) || dens.empty() || deps.empty()) { why = L"не удалось прочитать списки допустимых значений Lines Density / Depth"; return false; }
	return true;
}

void CsampleDlg::PlanPollInbox()
{
	if (m_plan_auto_paused) return;
	if (m_rec.Active()) return;     // идёт ручная запись входа
	if (!PlanScanning(nullptr)) return;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((PlanDir(L"inbox") + L"\\*.json").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	std::wstring best; FILETIME bt{ 0xFFFFFFFF, 0x7FFFFFFF };
	do
	{
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
		std::wstring n = fd.cFileName;
		bool skip = false; for (auto& s : m_plan_skip) if (_wcsicmp(s.c_str(), n.c_str()) == 0) skip = true;
		if (skip) continue;
		if (CompareFileTime(&fd.ftLastWriteTime, &bt) < 0 || (CompareFileTime(&fd.ftLastWriteTime, &bt) == 0 && n < best))
		{ bt = fd.ftLastWriteTime; best = n; }
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	if (best.empty()) return;
	ScLog(L"[PLAN] auto_run: в inbox найден %s (самый старый)", best.c_str());
	PlanStartFile(PlanDir(L"inbox") + L"\\" + best);
}

void CsampleDlg::PlanStartFile(const std::wstring& inboxPath)
{
	if (m_plan_state != PS_IDLE) { ScLog(L"[PLAN] %s: уже выполняется план %s — не запускаю", inboxPath.c_str(), m_plan.planId.c_str()); return; }
	if (m_rec.Active())
	{
		ScLog(L"[PLAN] %s: не запускаю — идёт запись входа", inboxPath.c_str());
		m_plan_msg.ShowMsg(this, L"План не запущен", L"План не запущен: идёт запись входа. Дождитесь её окончания.", 1, RGB(200, 0, 0));
		MessageBeep(MB_ICONHAND);
		return;
	}
	std::wstring why;
	if (!PlanScanning(&why))
	{
		ScLog(L"[PLAN] %s: не запускаю — %s", inboxPath.c_str(), why.c_str());
		m_plan_msg.ShowMsg(this, L"План не запущен", L"План не запущен: " + why + L".\n\nВключите сканирование B и повторите.", 1, RGB(200, 0, 0));
		MessageBeep(MB_ICONHAND);
		return;
	}
	size_t sl = inboxPath.find_last_of(L"\\/");
	std::wstring name = sl == std::wstring::npos ? inboxPath : inboxPath.substr(sl + 1);
	std::wstring stem = name;
	if (stem.size() > 5 && _wcsicmp(stem.c_str() + stem.size() - 5, L".json") == 0) stem.resize(stem.size() - 5);
	std::wstring run = PlanDir(L"running") + L"\\" + name;
	if (!MoveFileExW(inboxPath.c_str(), run.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED))
	{
		DWORD e = GetLastError();
		ScLog(L"[PLAN] не удалось перенести %s -> %s (ошибка %lu) — файл пропускается", inboxPath.c_str(), run.c_str(), e);
		m_plan_skip.push_back(name);
		wchar_t b[64]; swprintf_s(b, L" (ошибка Windows %lu)", e);
		m_plan_msg.ShowMsg(this, L"План не запущен", L"Не удалось перенести план в running:\n" + inboxPath + b, 1, RGB(200, 0, 0));
		MessageBeep(MB_ICONHAND);
		return;
	}
	ScLog(L"[PLAN] файл %s перенесён в %s", inboxPath.c_str(), run.c_str());

	// чтение и разбор
	std::string text;
	{
		FILE* f = NULL;
		if (_wfopen_s(&f, run.c_str(), L"rb") == 0 && f)
		{
			fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
			if (n > 0 && n < 4 * 1024 * 1024) { text.resize(n); fread(&text[0], 1, n, f); }
			fclose(f);
		}
	}
	ScPlanLimits lim;
	std::wstring err;
	ScPlan plan;
	bool ok = false;
	if (text.empty()) err = L"файл пустой или не читается (или больше 4 МБ)";
	else if (!PlanGetLimits(lim, err)) {}
	else ok = ScParsePlan(text, lim, plan, err);
	if (!ok)
	{
		std::wstring rej = PlanDir(L"rejected") + L"\\" + name;
		MoveFileExW(run.c_str(), rej.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
		SYSTEMTIME now; GetLocalTime(&now);
		ScWriteUtf8File(PlanDir(L"rejected") + L"\\" + stem + L".error.txt",
			L"План отклонён при разборе — ничего не выполнялось.\r\nФайл: " + name + L"\r\nВремя: " + ScTimeIso(now)
			+ L"\r\nПричина: " + err + L"\r\n");
		ScLog(L"[PLAN] ОТКЛОНЁН %s: %s -> %s", name.c_str(), err.c_str(), rej.c_str());
		m_plan_msg.ShowMsg(this, L"План отклонён", L"План отклонён: " + name + L"\n\n" + err + L"\n\nНичего не выполнялось. Файл перенесён в "
			+ PlanDir(L"rejected") + L", причина — в " + stem + L".error.txt", 1, RGB(200, 0, 0));
		MessageBeep(MB_ICONHAND);
		PlanUpdateStatus();
		return;
	}

	m_plan = plan;
	m_plan_file = run;
	m_plan_stem = stem;
	m_plan_series.clear();
	m_plan_warn.clear();
	m_plan_meas_json.clear();
	m_plan_rec_json.clear();
	GetLocalTime(&m_plan_start);
	if (m_plan.planId != stem)
		m_plan_warn.push_back(L"plan_id \"" + m_plan.planId + L"\" не совпадает с именем файла \"" + stem + L"\"");
	ScLog(L"[PLAN] СТАРТ %s: plan_id=%s, experiment=%s, «%s»; кадров в серии %d, стабилизация %d кадров; шагов %d",
		name.c_str(), m_plan.planId.c_str(), m_plan.experiment.c_str(), m_plan.description.c_str(),
		m_plan.framesPerSeries, m_plan.settleFrames, (int)m_plan.steps.size());
	for (auto& st : m_plan.steps) ScLog(L"[PLAN]   шаг %d: %s", st.index, st.Describe().c_str());
	for (auto& w : m_plan_warn) ScLog(L"[PLAN] предупреждение: %s", w.c_str());
	m_plan_k = 0;
	m_plan_state = PS_STEP;
	MessageBeep(MB_OK);
	// постобработка — до старта плана (п. «Безопасность»)
	ForcePostprocOff(L"план: до старта");
	if (m_pp_bad) { PlanFail(L"постобработка не выключена до старта плана: " + m_pp_text); return; }
	PlanBeginStep();
}

void CsampleDlg::PlanNextStep()
{
	if (m_plan_state == PS_IDLE) return;
	m_plan_k++;
	PlanBeginStep();
}

void CsampleDlg::PlanBeginStep()
{
	if (m_plan_state == PS_IDLE) return;
	if (m_plan_k >= (int)m_plan.steps.size()) { PlanFinish(); return; }
	const ScPlanStep& st = m_plan.steps[m_plan_k];
	const int N = (int)m_plan.steps.size();
	ScLog(L"[PLAN] шаг %d из %d: %s", m_plan_k + 1, N, st.Describe().c_str());
	m_plan_state = PS_STEP;
	m_plan_t0 = GetTickCount64();
	std::wstring why;
	if (st.op != SCP_OPERATOR && PlanCheckAnomaly(why, true)) { PlanFail(why); return; }

	switch (st.op)
	{
	case SCP_SET:
	{
		m_plan_rebuild0 = m_sc_rebuild_count;
		{ ScFormat f0 = m_sc->GetFormat(); m_plan_beams0 = f0.beams; m_plan_points0 = f0.points; }
		bool geom = false;
		auto setCtrl = [&](auto* ctrl, const wchar_t* name, long want) -> bool
		{
			LONG cur = -1; HRESULT hg = ctrl->get_Current(&cur);
			HRESULT hp = S_FALSE;
			if (FAILED(hg) || cur != want)
			{
				hp = ctrl->put_Current(want);
				if (FAILED(hp)) { wchar_t b[160]; swprintf_s(b, L"ошибка контрола %s: put_Current(%ld) hr=0x%08X", name, want, (unsigned)hp); PlanFail(b); return false; }
				geom = true;
			}
			LONG back = -1; HRESULT hb = ctrl->get_Current(&back);
			ScLog(L"[PLAN] шаг %d: %s было %ld -> put_Current(%ld) hr=0x%08X%s; прочитано обратно %ld (hr=0x%08X)", m_plan_k + 1, name, cur, want,
				(unsigned)hp, hp == S_FALSE ? L" (не вызывали: уже это значение)" : L"", back, (unsigned)hb);
			if (FAILED(hb) || back != want) { wchar_t b[160]; swprintf_s(b, L"%s: после записи %ld прочитано %ld", name, want, back); PlanFail(b); return false; }
			return true;
		};
		if (st.hasDensity && !setCtrl(b_lines_density_ctrl, L"Lines Density", st.densityValue)) return;
		if (st.hasDepth && !setCtrl(depth_ctrl, L"Depth", st.depthMm)) return;
		if (st.kernel != SCPK_NONE)
		{
			if (st.kernel == SCPK_NATIVE) m_sc->SetMode(SC_NATIVE);
			else if (st.kernel == SCPK_BILINEAR) m_sc->SetMode(SC_OWN_BILINEAR);
			else
			{
				m_sc->SetKernel(st.kernel == SCPK_CATROM ? SC_K_CATROM : st.kernel == SCPK_LANCZOS2 ? SC_K_LANCZOS2 : SC_K_LANCZOS3);
				m_sc->SetMode(SC_LANCZOS3);
			}
			ScLog(L"[PLAN] шаг %d: ядро %s -> режим %s, ядро F7 %s", m_plan_k + 1, ScPlanKernelId(st.kernel),
				m_sc->GetMode() == SC_NATIVE ? L"F5" : m_sc->GetMode() == SC_OWN_BILINEAR ? L"F6" : L"F7", ScKernelName(m_sc->GetKernel()));
		}
		ScOwnSyncKernel();
		if (st.faPreset >= 0 || st.faOn >= 0 || st.faTau >= 0 || st.faThr >= 0 || st.faWin >= 0)
		{
			// ArtUs Studio шаг 2: только параметры обработки FA (сначала набор, затем отдельные значения)
			if (st.faPreset >= 0) { m_fa.tauS = m_fa_preset[st.faPreset].tauS; m_fa.thr = m_fa_preset[st.faPreset].thr; m_fa.winMm = m_fa_preset[st.faPreset].winMm; }
			if (st.faOn >= 0) m_fa.on = st.faOn != 0;
			if (st.faTau >= 0) m_fa.tauS = st.faTau;
			if (st.faThr >= 0) { if (m_fa.mode == 0) m_fa.thrLevels = st.faThr; else m_fa.thr = st.faThr; }   // BUGS п.4: simple — уровни, иначе σt
			if (st.faWin >= 0) m_fa.winMm = st.faWin;
			ScFaApply(L"план", NULL);
			ScLog(L"[PLAN] шаг %d: FA %s, режим %d, τ %.2f с, T %.1f %s, окно %.2f мм", m_plan_k + 1, m_fa.on ? L"вкл" : L"выкл", m_fa.mode, m_fa.tauS, m_fa.mode == 0 ? m_fa.thrLevels : m_fa.thr, m_fa.mode == 0 ? L"ур." : L"σt", m_fa.winMm);
		}
		if (st.displayOwn >= 0 || st.native >= 0)
		{
			// только вывод ScInterp (TASK_rfdc_own_display.md п.2.2); при смене native меняется размер interim -> перестройка, стабилизация заново
			if (st.displayOwn >= 0) m_own_on = st.displayOwn != 0;
			if (st.native >= 0) m_own_tiny = st.native != 0;
			ScOwnApply(L"план");
			ScLog(L"[PLAN] шаг %d: вывод ScInterp %s, картинка Usgfw2 %s", m_plan_k + 1, m_own_on ? L"вкл" : L"выкл", m_own_tiny ? L"tiny" : L"full");
		}
		// постобработка — после каждой смены параметра
		wchar_t where[64]; swprintf_s(where, L"план: шаг %d", m_plan_k + 1);
		ForcePostprocOff(where);
		if (m_pp_bad) { PlanFail(L"постобработка не выключена после смены параметра: " + m_pp_text); return; }
		ScMetaUpdate(where, true);
		m_sc_title_hold = 0; ScUpdateTitle();
		m_plan_frames0 = m_sc->FramesIn();
		m_plan_mis0 = m_sc->SizeMismatch();
		m_plan_state = geom ? PS_SET_WAIT_MAP : PS_SET_SETTLE;
		if (!geom) m_plan_rebuild0 = m_sc_rebuild_count;
		break;
	}
	case SCP_RECORD:
		m_plan_series_idx = -2;            // ещё не запрошена
		m_plan_series_started = false;
		m_plan_mis0 = m_sc->SizeMismatch();
		m_plan_state = PS_RECORD_WAIT;
		break;
	case SCP_OPERATOR:
	{
		m_plan_state = PS_OPERATOR;
		wchar_t t[128]; swprintf_s(t, L"План %s: шаг %d из %d — оператор", m_plan.planId.c_str(), m_plan_k + 1, N);
		m_plan_msg.ShowMsg(this, t, st.message, 0, RGB(0, 0, 0));
		MessageBeep(MB_ICONASTERISK);
		break;
	}
	case SCP_WAIT:
		m_plan_state = PS_WAIT;
		break;
	case SCP_MEASURE:
		m_meas_s0 = m_meas_prev = PerfSnap(1);
		{ double a, mx; long long nn; m_own.TakeFaTiming(1, a, mx, nn); }   // шаг 2: время FA — с начала замера
		m_meas_samples.clear();
		m_plan_state = PS_MEASURE;
		ScLog(L"[PLAN] шаг %d: замер %.0f с (вывод ScInterp %s, Usgfw2 %s, ядро вывода ScInterp %s)", m_plan_k + 1, st.seconds,
			m_own_on ? L"вкл" : L"выкл", m_own_tiny ? L"tiny" : L"full", ScKernelName(m_own.Kernel()));
		break;
	case SCP_RECORD_INPUT:
	{
		// ArtUs Studio, шаг 1 п.1.4: длинная запись входа по сценарию
		std::wstring err;
		if (m_rec.Active()) { PlanFail(L"уже идёт ручная запись входа"); return; }
		m_rec_done = false;
		m_plan_state = PS_RECORD_INPUT;
		if (!RecStart(st.label, st.script, true, &err)) { PlanFail(L"запись входа не началась: " + err); return; }
		break;
	}
	}
	PlanUpdateStatus();
}

std::string CsampleDlg::PlanSeriesMeta(const ScPlanStep& st)
{
	LONG ld = 0, dep = 0;
	if (b_lines_density_ctrl) b_lines_density_ctrl->get_Current(&ld);
	if (depth_ctrl) depth_ctrl->get_Current(&dep);
	ScFormat f = m_sc ? m_sc->GetFormat() : ScFormat();
	ScMode md = m_sc ? m_sc->GetMode() : SC_NATIVE;
	std::wstring kern = md == SC_NATIVE ? L"native" : md == SC_OWN_BILINEAR ? L"bilinear" : ScFromUtf8(ScKernelId(m_sc->GetKernel()));
	m_plan_cur_kernel = kern;
	wchar_t b[2048];
	swprintf_s(b, L"plan_id=%s\nexperiment=%s\nplan_file=%s\nplan_step=%d\nplan_steps_total=%d\nlabel=%s\n"
		L"plan_density=%s\nplan_density_value=%ld\nplan_depth_mm=%ld\nplan_kernel=%s\nplan_beams=%d\nplan_points=%d\nplan_point_time=%lu\n"
		L"plan_fps=%.1f\nplan_postproc=%s\nplan_postproc_text=%s\n",
		m_plan.planId.c_str(), m_plan.experiment.c_str(), m_plan_stem.c_str(), st.index, (int)m_plan.steps.size(), st.label.c_str(),
		ScPlanDensityName(ld).c_str(), ld, dep, kern.c_str(), f.beams, f.points, (unsigned long)f.pointTime,
		PlanFps(), m_pp_bad ? L"bad" : L"ok", m_pp_text.c_str());
	return ScUtf8(b);
}

void CsampleDlg::PlanTick()
{
	ScWdBeat();     // сторож (BUGS п.3): главный поток жив
	ULONGLONG now = GetTickCount64();
	RecTick();      // C:\rx 25.11: сценарий длинной записи входа (смена шагов, обратный отсчёт, конец)
	ScFaTick();     // ArtUs Studio шаг 2: метрики FA
	ScAciTick();   // ACI-цепочка (11.12): профиль P_cal по датчику/частоте/фокусу, состояние, калибровка
	ScCalTick();   // 18.12: Calibration tab passes
	// контроль «кадры идут» и кадр/с — всегда
	long fr = m_sc ? m_sc->FramesIn() : 0;
	if (fr != m_plan_last_frames) { m_plan_last_frames = fr; m_plan_last_frames_t = now; }
	if (now - m_plan_fps_t >= 1000)
	{
		if (m_plan_fps_t && fr >= m_plan_fps_f) m_plan_fps = (fr - m_plan_fps_f) * 1000.0 / (double)(now - m_plan_fps_t);
		m_plan_fps_f = fr; m_plan_fps_t = now;
	}

	if (m_plan_state == PS_IDLE)
	{
		if (now - m_plan_poll_t >= 2000)
		{
			m_plan_poll_t = now;
			if (GetPrivateProfileIntW(L"plan", L"auto_run", 0, m_sc_ini.c_str()) != 0) PlanPollInbox();
			PlanUpdateStatus();
		}
		return;
	}
	if (m_plan_k >= (int)m_plan.steps.size()) return;
	const ScPlanStep& st = m_plan.steps[m_plan_k];
	std::wstring why;
	if (m_plan_state != PS_OPERATOR && PlanCheckAnomaly(why, m_plan_state != PS_SET_WAIT_MAP)) { PlanFail(why); return; }
	if (m_plan_state == PS_SET_WAIT_MAP && now - m_plan_last_frames_t > 10000) { PlanFail(L"кадры не идут 10 с после смены параметра"); return; }

	switch (m_plan_state)
	{
	case PS_SET_WAIT_MAP:
		if (m_sc_rebuild_count != m_plan_rebuild0)
		{
			ScLog(L"[PLAN] шаг %d: карта перестроена за %.1f с; стабилизация %d кадров", m_plan_k + 1, (now - m_plan_t0) / 1000.0, m_plan.settleFrames);
			m_plan_rebuild0 = m_sc_rebuild_count;
			m_plan_frames0 = m_sc->FramesIn();
			m_plan_mis0 = m_sc->SizeMismatch();
			m_plan_t0 = now;
			m_plan_state = PS_SET_SETTLE;
		}
		else if (now - m_plan_t0 > 1500 && m_sc->GetFormat().beams == m_plan_beams0 && m_sc->GetFormat().points == m_plan_points0)
		{
			// TASK_rfdc_own_display.md п.2.3: лучей и точек не изменилось (например Standard S <-> Standard) — MediaTypeCB может не прийти
			ScLog(L"[PLAN] шаг %d: MediaTypeCB за 1.5 с не пришёл, лучей %d и точек %d не изменилось — только стабилизация %d кадров",
				m_plan_k + 1, m_plan_beams0, m_plan_points0, m_plan.settleFrames);
			m_plan_rebuild0 = m_sc_rebuild_count; m_plan_frames0 = m_sc->FramesIn(); m_plan_mis0 = m_sc->SizeMismatch(); m_plan_t0 = now;
			m_plan_state = PS_SET_SETTLE;
		}
		else if (now - m_plan_t0 > 10000) { PlanFail(L"карта не перестроилась за 10 с после смены плотности/глубины (MediaTypeCB не пришёл)"); return; }
		break;
	case PS_SET_SETTLE:
		if (m_sc_rebuild_count != m_plan_rebuild0)          // карта перестроилась ещё раз — считать заново
		{
			ScLog(L"[PLAN] шаг %d: карта перестроена ещё раз — стабилизация заново", m_plan_k + 1);
			m_plan_rebuild0 = m_sc_rebuild_count; m_plan_frames0 = m_sc->FramesIn(); m_plan_mis0 = m_sc->SizeMismatch(); m_plan_t0 = now;
		}
		else if (m_sc->FramesIn() - m_plan_frames0 >= m_plan.settleFrames)
		{
			// проверки после стабилизации
			if (st.hasDensity) { LONG v = -1; b_lines_density_ctrl->get_Current(&v); if (v != st.densityValue) { wchar_t b[128]; swprintf_s(b, L"Lines Density после стабилизации %ld, а нужно %ld", v, st.densityValue); PlanFail(b); return; } }
			if (st.hasDepth) { LONG v = -1; depth_ctrl->get_Current(&v); if (v != st.depthMm) { wchar_t b[128]; swprintf_s(b, L"Depth после стабилизации %ld мм, а нужно %ld", v, st.depthMm); PlanFail(b); return; } }
			if (m_sc->SizeMismatch() > m_plan_mis0) { wchar_t b[128]; swprintf_s(b, L"растут несовпадения размера: %ld -> %ld", m_plan_mis0, m_sc->SizeMismatch()); PlanFail(b); return; }
			if (m_pp_bad) { PlanFail(L"строка постобработки красная: " + m_pp_text); return; }
			ScFormat f = m_sc->GetFormat();
			ScLog(L"[PLAN] шаг %d: выставлено и проверено (%d кадров за %.1f с); %s; лучей %d, точек %d; несовпадений размера %ld; постобработка OK",
				m_plan_k + 1, (int)(m_sc->FramesIn() - m_plan_frames0), (now - m_plan_t0) / 1000.0, m_meta_last.c_str(), f.beams, f.points, m_sc->SizeMismatch());
			PlanNextStep();
			return;
		}
		else if (now - m_plan_t0 > 10000 + (ULONGLONG)m_plan.settleFrames * 500) { PlanFail(L"стабилизация не закончилась: кадры почти не идут"); return; }
		break;
	case PS_RECORD_WAIT:
		if (m_plan_series_idx == -2)
		{
			if (!m_sc->SeriesBusy())
			{
				std::string meta = PlanSeriesMeta(st);
				m_sc->RequestSeries(st.frames, meta);
				m_plan_series_idx = -1;
				m_plan_t0 = now;
				ScLog(L"[PLAN] шаг %d: запрошена серия «%s», %d кадров", m_plan_k + 1, st.label.c_str(), st.frames);
			}
			else if (now - m_plan_t0 > 60000) { PlanFail(L"запись серии занята больше 60 с (идёт другая серия F8)"); return; }
		}
		else if (!m_plan_series_started)
		{
			if (now - m_plan_t0 > 10000) { PlanFail(L"серия не началась за 10 с (нет кадров InInterimBufferCB)"); return; }
		}
		else
		{
			ScSeriesInfo si = m_sc->LastSeries();
			if (si.idx == m_plan_series_idx && !m_sc->SeriesBusy())
			{
				ScPlanSeriesRec r;
				r.series = si.idx; r.folder = si.dir; r.step = st.index; r.label = st.label;
				LONG ld = 0, dep = 0; b_lines_density_ctrl->get_Current(&ld); depth_ctrl->get_Current(&dep);
				r.density = ScPlanDensityName(ld); r.densityValue = ld; r.depthMm = dep; r.kernel = m_plan_cur_kernel;
				ScFormat f = m_sc->GetFormat(); r.beams = f.beams; r.points = f.points; r.pointTime = f.pointTime;
				r.fps = si.fps; r.frames = si.frames; r.framesWanted = st.frames; r.gaps = si.gaps;
				r.postproc = m_pp_bad ? L"bad" : L"ok";
				SYSTEMTIME t; GetLocalTime(&t); r.time = ScTimeIso(t);
				m_plan_series.push_back(r);
				ScLog(L"[PLAN] шаг %d: серия %03d «%s» записана: %s; кадров %d из %d, пропусков %d, %.1f кадр/с",
					m_plan_k + 1, si.idx, st.label.c_str(), si.dir.c_str(), si.frames, st.frames, si.gaps, si.fps);
				if (si.frames != st.frames) { wchar_t b[128]; swprintf_s(b, L"в серии %03d записано %d кадров из %d", si.idx, si.frames, st.frames); PlanFail(b); return; }
				if (si.gaps > 0) { wchar_t b[128]; swprintf_s(b, L"пропуски кадров в серии %03d: %d", si.idx, si.gaps); PlanFail(b); return; }
				if (m_sc->SizeMismatch() > m_plan_mis0) { wchar_t b[128]; swprintf_s(b, L"растут несовпадения размера во время записи: %ld -> %ld", m_plan_mis0, m_sc->SizeMismatch()); PlanFail(b); return; }
				PlanNextStep();
				return;
			}
			if (now - m_plan_t0 > 120000 + (ULONGLONG)st.frames * 1000) { PlanFail(L"серия не записалась вовремя"); return; }
		}
		break;
	case PS_RECORD_INPUT:
		if (m_rec_done)
		{
			m_rec_done = false;
			const ScInputRecorder::Stats& s = m_rec_last;
			const double dur = (s.frames > 1 && s.tLastUs > s.tFirstUs) ? (s.tLastUs - s.tFirstUs) / 1e6 : 0;
			const double fps = dur > 0 ? (s.frames - 1) / dur : 0;
			LONG ld = 0, dep = 0; b_lines_density_ctrl->get_Current(&ld); depth_ctrl->get_Current(&dep);
			char b[600];
			sprintf_s(b, "\"step\": %d, \"frames\": %lld, \"duration_s\": %.3f, \"fps_avg\": %.2f, \"dropped_queue_full\": %lld, \"gaps_call_no\": %lld, "
				"\"format_changes\": %lld, \"bytes\": %lld, \"beams\": %d, \"points\": %d, \"density_value\": %ld, \"depth_mm\": %ld",
				st.index, s.frames, dur, fps, s.dropped, s.gaps, s.formatChanges, s.bytes, s.beams, s.points, ld, dep);
			m_plan_rec_json.push_back(std::string("{") + b + ", \"label\": " + ScJsonStr(st.label) + ", \"path\": " + ScJsonStr(m_rec_last_dir)
				+ ", \"density\": " + ScJsonStr(ScPlanDensityName(ld)) + ", \"stop_reason\": " + ScJsonStr(m_rec_last_reason) + "}");
			ScLog(L"[PLAN] шаг %d: запись входа %s: кадров %lld, %.2f к/с, пропусков %lld, разрывов %lld", m_plan_k + 1, m_rec_last_dir.c_str(),
				s.frames, fps, s.dropped, s.gaps);
			if (m_rec_last_reason != L"сценарий выполнен") { PlanFail(L"запись входа прервана: " + m_rec_last_reason); return; }
			if (!s.writeError.empty()) { PlanFail(L"запись входа: " + s.writeError); return; }
			if (s.dropped > 0) { wchar_t w[128]; swprintf_s(w, L"пропуски кадров при записи входа (очередь переполнена): %lld", s.dropped); PlanFail(w); return; }
			if (s.gaps > 0) { wchar_t w[160]; swprintf_s(w, L"шаг %d: в записи входа %lld разрывов номера вызова InInterimBufferCB (SDK не отдал кадры)", st.index, s.gaps); m_plan_warn.push_back(w); }
			if (s.formatChanges > 0) { wchar_t w[128]; swprintf_s(w, L"шаг %d: в записи входа менялся формат кадра (%lld кадров)", st.index, s.formatChanges); m_plan_warn.push_back(w); }
			PlanNextStep();
			return;
		}
		if (now - m_plan_t0 > (ULONGLONG)((st.seconds + 30.0) * 1000.0)) { PlanFail(L"запись входа не закончилась вовремя"); return; }
		break;
	case PS_MEASURE:
		if (now - m_meas_prev.t >= 1000)
		{
			ScPerfSnap s = PerfSnap(1);
			m_meas_samples.push_back(PerfRates(m_meas_prev, s));
			m_meas_prev = s;
		}
		if (now - m_plan_t0 >= (ULONGLONG)(st.seconds * 1000.0) && !m_meas_samples.empty())
		{
			ScPerfRates all = PerfRates(m_meas_s0, m_meas_prev), avg, mx;
			int n = (int)m_meas_samples.size();
			for (auto& r : m_meas_samples)
			{
				avg.inFps += r.inFps / n; avg.bDrawnFps += r.bDrawnFps / n; avg.bScannedFps += r.bScannedFps / n; avg.ownFps += r.ownFps / n;
				avg.renderAvgMs += r.renderAvgMs / n; avg.renderMaxMs += r.renderMaxMs / n; avg.procPct += r.procPct / n; avg.procCores += r.procCores / n; avg.sysPct += r.sysPct / n;
				mx.inFps = (std::max)(mx.inFps, r.inFps); mx.bDrawnFps = (std::max)(mx.bDrawnFps, r.bDrawnFps); mx.bScannedFps = (std::max)(mx.bScannedFps, r.bScannedFps);
				mx.ownFps = (std::max)(mx.ownFps, r.ownFps); mx.renderAvgMs = (std::max)(mx.renderAvgMs, r.renderAvgMs); mx.renderMaxMs = (std::max)(mx.renderMaxMs, r.renderMaxMs);
				mx.procPct = (std::max)(mx.procPct, r.procPct); mx.procCores = (std::max)(mx.procCores, r.procCores); mx.sysPct = (std::max)(mx.sysPct, r.sysPct);
			}
			all.renderMaxMs = mx.renderMaxMs;
			auto obj = [&](const ScPerfRates& r) -> std::string
			{
				char b[600];
				sprintf_s(b, "{\"input_fps\": %.2f, \"usgfw2_drawn_fps\": %.2f, \"usgfw2_scanned_fps\": %.2f, \"own_fps\": %.2f, \"render_avg_ms\": %.3f, \"render_max_ms\": %.3f, "
					"\"cpu_process_pct\": %.2f, \"cpu_process_cores\": %.3f, \"cpu_system_pct\": %.2f}",
					r.inFps, r.bDrawnFps, r.bScannedFps, r.ownFps, r.renderAvgMs, r.renderMaxMs, r.procPct, r.procCores, r.sysPct);
				return b;
			};
			LONG ld = 0, dep = 0; b_lines_density_ctrl->get_Current(&ld); depth_ctrl->get_Current(&dep);
			ScFormat f = m_sc->GetFormat();
			ScMode md = m_sc->GetMode();
			char hb[700];
			sprintf_s(hb, "\"step\": %d, \"seconds\": %.1f, \"samples\": %d, \"density_value\": %ld, \"depth_mm\": %ld, \"beams\": %d, \"points\": %d, "
				"\"display_own\": %d, \"native\": \"%s\", \"max_fps\": %d, \"img_w\": %d, \"img_h\": %d, \"cores\": %d, \"usgfw2_fps_known\": %s",
				st.index, all.sec, n, ld, dep, f.beams, f.points, m_own_on ? 1 : 0, m_own_tiny ? "tiny" : "full", m_own.MaxFps(), img_w, img_h, m_cpu_cores, all.bOk ? "true" : "false");
			// ArtUs Studio шаг 2: метрики FA за интервал
			std::string faj;
			{
				double fa_avg = 0, fa_max = 0; long long fa_n = 0;
				m_own.TakeFaTiming(1, fa_avg, fa_max, fa_n);
				FaStats fs = m_own.GetFaStats();
				char fb[600];
				sprintf_s(fb, ", \"fa\": {\"on\": %d, \"active\": %d, \"tau\": %.3f, \"thr\": %.2f, \"win_mm\": %.3f, \"wb\": %d, \"wp\": %d, \"frames\": %lld, "
					"\"ms_avg\": %.4f, \"ms_max\": %.4f, \"motion_pct\": %.2f, \"suppression\": %.3f, \"settle_s\": %.3f, \"sigma\": %.3f, \"kmin\": %.5f, \"motion_map\": %d, \"mode\": %d, \"thr_levels\": %.1f, \"flicker\": %.3f}",
					m_fa.on ? 1 : 0, (m_fa.on && m_own_on) ? 1 : 0, m_fa.tauS, m_fa.thr, m_fa.winMm, fs.wb, fs.wp, fa_n, fa_avg, fa_max,
					fs.motionPct, fs.suppression, fs.settleS, fs.sigma, fs.kmin, m_fa_map ? 1 : 0, m_fa.mode, m_fa.thrLevels, fs.flicker);
				faj = fb;
			}
			std::string j = std::string("{") + hb + faj + ", \"density\": " + ScJsonStr(ScPlanDensityName(ld))
				+ ", \"kernel_own\": " + ScJsonStr(ScOwnKernelId())
				+ ", \"mode_sc\": " + ScJsonStr(md == SC_NATIVE ? L"F5" : md == SC_OWN_BILINEAR ? L"F6" : L"F7")
				+ ", \"own_problem\": " + ScJsonStr(m_own.LastProblem())
				+ ",\n      \"overall\": " + obj(all) + ",\n      \"avg\": " + obj(avg) + ",\n      \"max\": " + obj(mx) + "}";
			m_plan_meas_json.push_back(j);
			ScLog(L"[PLAN] шаг %d: замер готов (%d отсчётов по 1 с): %s", m_plan_k + 1, n, PerfText(all).c_str());
			PlanNextStep();
			return;
		}
		break;
	case PS_WAIT:
		if (now - m_plan_t0 >= (ULONGLONG)(st.seconds * 1000.0)) { ScLog(L"[PLAN] шаг %d: пауза %.0f с закончилась", m_plan_k + 1, st.seconds); PlanNextStep(); return; }
		break;
	default:
		break;
	}
	PlanUpdateStatus();
}

void CsampleDlg::PlanUpdateStatus()
{
	std::wstring s;
	const bool running = m_plan_state != PS_IDLE;
	if (running && m_plan_k < (int)m_plan.steps.size())
	{
		const ScPlanStep& st = m_plan.steps[m_plan_k];
		wchar_t b[160];
		swprintf_s(b, L"План %s: шаг %d из %d — ", m_plan.planId.c_str(), m_plan_k + 1, (int)m_plan.steps.size());
		s = b + st.Describe();
		ULONGLONG now = GetTickCount64();
		if (m_plan_state == PS_SET_WAIT_MAP) s += L" (ждём перестройку карты)";
		else if (m_plan_state == PS_SET_SETTLE && m_sc) { swprintf_s(b, L" (стабилизация %ld/%d кадров)", (std::max)(0L, m_sc->FramesIn() - m_plan_frames0), m_plan.settleFrames); s += b; }
		else if (m_plan_state == PS_RECORD_WAIT) s += m_plan_series_started ? L" (запись…)" : L" (ждём начала серии)";
		else if (m_plan_state == PS_OPERATOR) s += L" — нажмите «Продолжить»";
		else if (m_plan_state == PS_RECORD_INPUT && m_rec.Active()) { swprintf_s(b, L" (запись входа %.0f / %.0f с)", m_rec.ElapsedUs() / 1e6, m_rec_total); s += b; }
		else if (m_plan_state == PS_MEASURE) { swprintf_s(b, L" (замер, осталось %.0f с)", (std::max)(0.0, st.seconds - (now - m_plan_t0) / 1000.0)); s += b; }
		else if (m_plan_state == PS_WAIT) { swprintf_s(b, L" (осталось %.0f с)", (std::max)(0.0, st.seconds - (now - m_plan_t0) / 1000.0)); s += b; }
		swprintf_s(b, L" | серий записано: %d", (int)m_plan_series.size());
		s += b;
	}
	else
	{
		bool autoRun = GetPrivateProfileIntW(L"plan", L"auto_run", 0, m_sc_ini.c_str()) != 0;
		s = L"План: нет";
		if (m_plan_auto_paused) s += L" — auto_run на паузе после остановки плана: нажмите «OK» в сообщении";
		else if (autoRun) s += L" — auto_run=1: жду файл в " + PlanDir(L"inbox");
		else s += L" — кнопка «Выполнить план…» в окне «Сравнение» (F11)";
		std::wstring w;
		if (!PlanScanning(&w)) s += L" (сейчас не запустится: " + w + L")";
	}
	if (!m_layout_note.empty()) s += L" | " + m_layout_note;
	if (s == m_plan_status) return;
	m_plan_status = s;
	if (m_lblPlan.GetSafeHwnd()) m_lblPlan.SetWindowText(s.c_str());
	m_cmp_wnd.SetPlanStatus(s.c_str(), running);
}

void CsampleDlg::PlanWriteResult(const std::wstring& path, const wchar_t* status, const std::wstring& reason)
{
	SYSTEMTIME now; GetLocalTime(&now);
	std::string j = "{\n";
	j += "  \"plan_id\": " + ScJsonStr(m_plan.planId) + ",\n";
	j += "  \"experiment\": " + ScJsonStr(m_plan.experiment) + ",\n";
	j += "  \"description\": " + ScJsonStr(m_plan.description) + ",\n";
	j += "  \"plan_file\": " + ScJsonStr(m_plan_stem + L".json") + ",\n";
	j += "  \"status\": " + ScJsonStr(status) + ",\n";
	if (!reason.empty())
	{
		j += "  \"reason\": " + ScJsonStr(reason) + ",\n";
		j += "  \"failed_step\": " + std::to_string(m_plan_k + 1) + ",\n";
	}
	j += "  \"started\": " + ScJsonStr(ScTimeIso(m_plan_start)) + ",\n";
	j += "  \"finished\": " + ScJsonStr(ScTimeIso(now)) + ",\n";
	j += "  \"steps_total\": " + std::to_string(m_plan.steps.size()) + ",\n";
	j += "  \"frames_per_series\": " + std::to_string(m_plan.framesPerSeries) + ",\n";
	j += "  \"settle_frames\": " + std::to_string(m_plan.settleFrames) + ",\n";
	j += "  \"dump_dir\": " + ScJsonStr(m_sc ? m_sc->DumpDir() : L"") + ",\n";
	j += "  \"series\": [";
	for (size_t i = 0; i < m_plan_series.size(); i++)
	{
		const auto& r = m_plan_series[i];
		char b[512];
		sprintf_s(b, "\"series\": %d, \"step\": %d, \"density_value\": %ld, \"depth_mm\": %ld, \"beams\": %d, \"points\": %d, \"point_time\": %lu, "
			"\"fps\": %.1f, \"frames\": %d, \"frames_wanted\": %d, \"gaps\": %d",
			r.series, r.step, r.densityValue, r.depthMm, r.beams, r.points, r.pointTime, r.fps, r.frames, r.framesWanted, r.gaps);
		j += i ? ",\n    {" : "\n    {";
		j += b;
		j += ", \"folder\": " + ScJsonStr(r.folder) + ", \"label\": " + ScJsonStr(r.label) + ", \"density\": " + ScJsonStr(r.density)
			+ ", \"kernel\": " + ScJsonStr(r.kernel) + ", \"postproc\": " + ScJsonStr(r.postproc) + ", \"time\": " + ScJsonStr(r.time) + "}";
	}
	j += m_plan_series.empty() ? "],\n" : "\n  ],\n";
	j += "  \"measurements\": [";     // C:\rx 25.11: операции measure (TASK_rfdc_own_display.md п.2.2)
	for (size_t i = 0; i < m_plan_meas_json.size(); i++) j += (i ? ",\n    " : "\n    ") + m_plan_meas_json[i];
	j += m_plan_meas_json.empty() ? "],\n" : "\n  ],\n";
	j += "  \"recordings\": [";       // C:\rx 25.11: record_input (ArtUs Studio, шаг 1 п.1.4)
	for (size_t i = 0; i < m_plan_rec_json.size(); i++) j += (i ? ",\n    " : "\n    ") + m_plan_rec_json[i];
	j += m_plan_rec_json.empty() ? "],\n" : "\n  ],\n";
	j += "  \"warnings\": [";
	for (size_t i = 0; i < m_plan_warn.size(); i++) j += (i ? ", " : "") + ScJsonStr(m_plan_warn[i]);
	j += "]\n}\n";
	FILE* f = NULL;
	if (_wfopen_s(&f, path.c_str(), L"wb") == 0 && f) { fwrite(j.data(), 1, j.size(), f); fclose(f); }
	ScLog(L"[PLAN] результат: %s", path.c_str());
}

void CsampleDlg::PlanFinish()
{
	if (m_plan_state == PS_IDLE) return;
	m_plan_state = PS_IDLE;
	std::wstring dst = PlanDir(L"done") + L"\\" + m_plan_stem + L".json";
	MoveFileExW(m_plan_file.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
	std::wstring res = PlanDir(L"done") + L"\\" + m_plan_stem + L".result.json";
	PlanWriteResult(res, L"done", L"");
	std::wstring list;
	for (auto& r : m_plan_series) { wchar_t b[32]; swprintf_s(b, L"%s%03d", list.empty() ? L"series_" : L", ", r.series); list += b; }
	ScLog(L"[PLAN] ВЫПОЛНЕН %s: шагов %d, серий %d (%s); файл -> %s", m_plan.planId.c_str(), (int)m_plan.steps.size(),
		(int)m_plan_series.size(), list.c_str(), dst.c_str());
	wchar_t b[64]; swprintf_s(b, L"Серий записано: %d", (int)m_plan_series.size());
	m_plan_msg.ShowMsg(this, L"План выполнен", L"План выполнен: " + m_plan.planId + L"\n" + b + (list.empty() ? L"" : L" (" + list + L")")
		+ L"\nРезультат: " + res, 1, RGB(0, 110, 0));
	MessageBeep(MB_OK);
	m_plan_file.clear();
	PlanUpdateStatus();
}

void CsampleDlg::PlanFail(const std::wstring& reason)
{
	if (m_plan_state == PS_IDLE) return;
	m_plan_state = PS_IDLE;
	const int N = (int)m_plan.steps.size();
	std::wstring stepDesc = m_plan_k < N ? m_plan.steps[m_plan_k].Describe() : L"";
	ScLog(L"[PLAN] СТОП (аномалия) на шаге %d из %d (%s): %s", m_plan_k + 1, N, stepDesc.c_str(), reason.c_str());
	if (m_rec.Active() && m_rec_from_plan) RecStop(L"план остановлен: " + reason);   // запись входа плана — дописать и закрыть
	std::wstring dst = PlanDir(L"failed") + L"\\" + m_plan_stem + L".json";
	MoveFileExW(m_plan_file.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
	SYSTEMTIME now; GetLocalTime(&now);
	wchar_t b[256];
	swprintf_s(b, L"Шаг: %d из %d — ", m_plan_k + 1, N);
	std::wstring txt = L"План остановлен.\r\nplan_id: " + m_plan.planId + L"\r\nФайл: " + m_plan_stem + L".json\r\nНачало: " + ScTimeIso(m_plan_start)
		+ L"\r\nОстановка: " + ScTimeIso(now) + L"\r\n" + b + stepDesc + L"\r\nПричина: " + reason + L"\r\n";
	swprintf_s(b, L"Серий записано до остановки: %d\r\n", (int)m_plan_series.size());
	txt += b;
	for (auto& r : m_plan_series) { swprintf_s(b, L"  series_%03d (шаг %d, «", r.series, r.step); txt += b + r.label + L"») " + r.folder + L"\r\n"; }
	ScWriteUtf8File(PlanDir(L"failed") + L"\\" + m_plan_stem + L".error.txt", txt);
	PlanWriteResult(PlanDir(L"failed") + L"\\" + m_plan_stem + L".result.json", L"failed", reason);
	swprintf_s(b, L"\n\nШаг %d из %d: ", m_plan_k + 1, N);
	std::wstring msg = L"План " + m_plan.planId + L" остановлен:\n" + reason + b + stepDesc;
	swprintf_s(b, L"\nСерий записано: %d. Файл и причина — в ", (int)m_plan_series.size());
	msg += b + PlanDir(L"failed");
	m_plan_msg.ShowMsg(this, L"План остановлен", msg, 1, RGB(200, 0, 0));
	MessageBeep(MB_ICONHAND);
	m_plan_auto_paused = true;          // auto_run не берёт следующий план, пока оператор не нажмёт «OK»
	m_plan_file.clear();
	PlanUpdateStatus();
}

LRESULT CsampleDlg::OnScPlan(WPARAM w, LPARAM)
{
	ScWdScope wd_(L"OnScPlan (кнопки плана/записи)");
	switch (w)
	{
	case 1:     // «Выполнить план…» в окне «Сравнение»
	{
		if (m_plan_state != PS_IDLE) return 0;
		std::wstring why;
		if (!PlanScanning(&why))
		{
			m_plan_msg.ShowMsg(this, L"План не запущен", L"План не запущен: " + why + L".\n\nВключите сканирование B и повторите.", 1, RGB(200, 0, 0));
			MessageBeep(MB_ICONHAND);
			return 0;
		}
		std::wstring inbox = PlanDir(L"inbox");
		CFileDialog dlg(TRUE, L"json", NULL, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, L"План (*.json)|*.json||",
			m_cmp_wnd.GetSafeHwnd() ? (CWnd*)&m_cmp_wnd : (CWnd*)this);
		dlg.m_ofn.lpstrInitialDir = inbox.c_str();
		if (dlg.DoModal() != IDOK) { ScLog(L"[PLAN] выбор файла отменён"); return 0; }
		std::wstring path = (LPCWSTR)dlg.GetPathName();
		size_t sl = path.find_last_of(L"\\/");
		std::wstring dir = sl == std::wstring::npos ? L"" : path.substr(0, sl);
		if (_wcsicmp(dir.c_str(), inbox.c_str()) != 0)
		{
			// файл не из inbox — копия в inbox (исходник не трогаем)
			std::wstring cp = inbox + L"\\" + path.substr(sl + 1);
			if (!CopyFileW(path.c_str(), cp.c_str(), FALSE)) { ScLog(L"[PLAN] не удалось скопировать %s в inbox", path.c_str()); MessageBeep(MB_ICONHAND); return 0; }
			ScLog(L"[PLAN] %s скопирован в inbox", path.c_str());
			path = cp;
		}
		ScLog(L"[PLAN] кнопка «Выполнить план»: %s", path.c_str());
		PlanStartFile(path);
		return 0;
	}
	case 2:     // «Продолжить»
		if (m_plan_state == PS_OPERATOR) { ScLog(L"[PLAN] шаг %d: оператор нажал «Продолжить»", m_plan_k + 1); MessageBeep(MB_OK); PlanNextStep(); }
		return 0;
	case 3:     // «Остановить план»
		if (m_plan_state != PS_IDLE) PlanFail(L"остановлено оператором (кнопка «Остановить план»)");
		return 0;
	case 5:     // «Записать вход 15 с» в окне «Сравнение» (ArtUs Studio, шаг 1 п.1.5)
	{
		if (m_rec.Active()) return 0;
		std::wstring err;
		if (m_plan_state != PS_IDLE) err = L"идёт план — ручная запись входа недоступна";
		else if (RecStart(L"manual", { { L"Запись входа (без сценария)", 15.0 } }, false, &err)) return 0;
		ScLog(L"Запись входа: не начата — %s", err.c_str());
		m_plan_msg.ShowMsg(this, L"Запись входа не начата", L"Запись входа не начата: " + err, 1, RGB(200, 0, 0));
		MessageBeep(MB_ICONHAND);
		return 0;
	}
	case 6:     // «Остановить запись» в окне сценария
		if (m_rec.Active()) RecStop(L"остановлено оператором (кнопка «Остановить запись»)");
		return 0;
	case 4:     // «OK» в сообщении
		if (m_plan_auto_paused) ScLog(L"[PLAN] оператор нажал «OK» — auto_run снова берёт планы из inbox");
		m_plan_auto_paused = false;
		PlanUpdateStatus();
		return 0;
	}
	return 0;
}


// =================================================================================================
// C:\rx 25.11: НАШ ВЫВОД В ГЛАВНОМ ОКНЕ + ЗАМЕР (TASK_rfdc_own_display.md)
// =================================================================================================

std::wstring CsampleDlg::ScOwnKernelId() { return ScFromUtf8(ScKernelId(m_own.Kernel())); }

// ядро вывода ScInterp: F6 — билинейное, иначе ядро F7 (catrom/lanczos2/lanczos3)
void CsampleDlg::ScOwnSyncKernel()
{
	if (m_sc == NULL) return;
	ScKernel k = m_sc->GetMode() == SC_OWN_BILINEAR ? SC_K_BILINEAR : m_sc->GetKernel();
	if (k != m_own.Kernel())
	{
		m_own.SetKernel(k);
		ScLog(L"Вывод ScInterp: ядро %s", ScKernelShort(k));
	}
}

// карта вывода ScInterp: img_w x img_h, всегда «по габариту» (не зависит от размера interim Usgfw2)
void CsampleDlg::ScOwnBuildMap(const wchar_t* why)
{
	if (m_sc == NULL) { m_own.SetMap(nullptr); return; }
	ScFormat f = m_sc->GetFormat();
	f.outW = img_w; f.outH = img_h;
	std::wstring log;
	auto map = BuildScMap(image_properties_b, scan_line_properties_b, f, m_sc_ini, &log, 1);
	m_own.SetMap(map);
	if (log != m_own_map_note)
	{
		m_own_map_note = log;
		ScLog(L"Вывод ScInterp [%s]: %s", why, log.c_str());
	}
}

// прямоугольник вывода микшера Usgfw2: full — img_x,img_y,img_w x img_h (как было); tiny — m_tiny_rc (64x45)
void CsampleDlg::ScApplyMixerRect(const wchar_t* why)
{
	if (mixer_control == NULL) return;
	// 21.12: own output gives nothing -> full Usgfw2 picture
	// 24.12 (TASK_artus_studio_tracking_latency.md, 4.1): while the ACI chain is shown the Usgfw2 picture is small (as native=tiny),
	// the full Usgfw2 picture costs CPU (mixer, interim) that the compound needs; F4 (own output off) -> full at once
	const bool tiny = ScMixerTinyWanted();
	tagRECT r;
	if (tiny) r = m_tiny_rc;
	else { r.left = img_x; r.top = img_y; r.right = img_x + img_w; r.bottom = img_y + img_h; }
	const ULONGLONG t0 = GetTickCount64();
	HRESULT hr = mixer_control->SetOutputRect(&r);
	m_mixer_tiny = tiny ? 1 : 0;
	ScLog(L"Mixer [%s]: SetOutputRect(%d,%d,%d,%d) hr=0x%08X in %llu ms - Usgfw2 picture %s", why, r.left, r.top, r.right, r.bottom, (unsigned)hr, GetTickCount64() - t0,
		tiny ? (m_own_tiny ? L"small (native=tiny)" : L"small (ACI chain shown)") : L"full (native=full)");
	if (!tiny) InvalidateRect(&m_tiny_rc, TRUE);          // стереть миниатюру
	PostMessage(WM_MESSAGE_SC_REBUILD);                   // размер interim изменился -> перечитать формат и карты
}

void CsampleDlg::ScOwnApply(const wchar_t* why)
{
	// поверх картинки Usgfw2 при native=full: главное окно с WS_CLIPCHILDREN, чтобы вывод Usgfw2 в окно не затирал вывод ScInterp
	// ArtUs Studio шаг 2 п.0 (мигание): при native=tiny флаг раньше снимался, и микшер Usgfw2 заливал фоном (put_BkColor 150,150,150)
	// всё окно, включая область вывода ScInterp, между кадрами ScInterp -> серое мигание. Теперь флаг стоит всегда, пока включён вывод ScInterp.
	if (m_own_on) ModifyStyle(0, WS_CLIPCHILDREN);
	else ModifyStyle(WS_CLIPCHILDREN, 0);
	if (m_own.GetSafeHwnd()) m_own.MoveWindow(img_x, img_y, img_w, img_h, FALSE);
	ScOwnSyncKernel();
	ScOwnBuildMap(why);
	if (!m_own_on) { m_own_fallback = false; m_own_fallback_why.clear(); m_wd_drawn = -1; m_wd_in = -1; }   // 21.12
	m_own.SetEnabled(m_own_on);
	if (m_own_on && m_own_fallback && m_own.GetSafeHwnd()) m_own.ShowWindow(SW_HIDE);       // 21.12: Usgfw2 picture until the own output draws
	ScApplyMixerRect(why);
	if (!m_own_on) InvalidateRect(CRect(img_x, img_y, img_x + img_w, img_y + img_h), TRUE);
	ScLog(L"Вывод ScInterp [%s]: %s; ядро %s; картинка Usgfw2 %s; max_fps %d", why, m_own_on ? L"ВКЛЮЧЁН" : L"выключен",
		ScKernelName(m_own.Kernel()), m_own_tiny ? L"tiny" : L"full", m_own.MaxFps());
}

CsampleDlg::ScPerfSnap CsampleDlg::PerfSnap(int maxSlot)
{
	ScPerfSnap s;
	s.t = GetTickCount64();
	s.framesIn = m_sc ? m_sc->FramesIn() : 0;
	if (m_pUsgQualProp && m_pUsgCineB)
	{
		HRESULT h1 = m_pUsgQualProp->get_FramesDrawn(&s.bDrawn);
		HRESULT h2 = m_pUsgCineB->get_CurrentPosition(&s.bScanned);
		s.bOk = SUCCEEDED(h1) && SUCCEEDED(h2);
	}
	ScOwnDisplay::Counters c = m_own.GetCounters();
	s.ownDrawn = c.drawn; s.renderSumUs = c.renderSumUs; s.renderCnt = c.renderCnt;
	s.renderMaxUs = m_own.TakeRenderMaxUs(maxSlot);
	FILETIME cr, ex, k, u;
	if (GetProcessTimes(GetCurrentProcess(), &cr, &ex, &k, &u))
		s.proc100ns = (((ULONGLONG)k.dwHighDateTime << 32) | k.dwLowDateTime) + (((ULONGLONG)u.dwHighDateTime << 32) | u.dwLowDateTime);
	FILETIME si, sk, su;
	if (GetSystemTimes(&si, &sk, &su))
	{
		s.sysIdle = ((ULONGLONG)si.dwHighDateTime << 32) | si.dwLowDateTime;
		s.sysKernel = ((ULONGLONG)sk.dwHighDateTime << 32) | sk.dwLowDateTime;   // включает простой
		s.sysUser = ((ULONGLONG)su.dwHighDateTime << 32) | su.dwLowDateTime;
	}
	return s;
}

CsampleDlg::ScPerfRates CsampleDlg::PerfRates(const ScPerfSnap& a, const ScPerfSnap& b)
{
	ScPerfRates r;
	r.cores = m_cpu_cores;
	double dt = (b.t > a.t) ? (b.t - a.t) / 1000.0 : 0;
	r.sec = dt;
	if (dt <= 0) return r;
	r.inFps = b.framesIn >= a.framesIn ? (b.framesIn - a.framesIn) / dt : 0;     // счётчик сбрасывается при переподключении
	r.bOk = a.bOk && b.bOk;
	if (r.bOk) { r.bDrawnFps = (std::max)(0.0, (b.bDrawn - a.bDrawn) / dt); r.bScannedFps = (std::max)(0.0, (double)(b.bScanned - a.bScanned) / dt); }
	r.ownFps = (std::max)(0.0, (b.ownDrawn - a.ownDrawn) / dt);
	long long dc = b.renderCnt - a.renderCnt;
	r.renderAvgMs = dc > 0 ? (b.renderSumUs - a.renderSumUs) / 1000.0 / dc : 0;
	r.renderMaxMs = b.renderMaxUs / 1000.0;
	r.procCores = (b.proc100ns - a.proc100ns) * 1e-7 / dt;
	r.procPct = r.procCores / r.cores * 100.0;
	ULONGLONG dk = b.sysKernel - a.sysKernel, du = b.sysUser - a.sysUser, di = b.sysIdle - a.sysIdle;
	r.sysPct = (dk + du) > 0 ? (double)(dk + du - di) / (double)(dk + du) * 100.0 : 0;
	return r;
}

std::wstring CsampleDlg::PerfText(const ScPerfRates& r)
{
	wchar_t b[512], own[160];
	if (m_own_on) swprintf_s(own, L"%.1f к/с (%s, Usgfw2 %s)", r.ownFps, ScKernelShort(m_own.Kernel()), m_own_tiny ? L"tiny" : L"full");
	else swprintf_s(own, L"выкл (F4)");
	wchar_t bf[64];
	if (r.bOk) swprintf_s(bf, L"%.0f / %.0f к/с", r.bDrawnFps, r.bScannedFps); else swprintf_s(bf, L"?");
	swprintf_s(b, L"Замер %.0f с: сбор %.1f к/с | вывод Usgfw2 (B FPS) %s | вывод ScInterp %s | Render %.2f / макс %.2f мс | ЦП процесса %.1f %% (%.2f ядра из %d) | ЦП системы %.1f %%",
		r.sec, r.inFps, bf, own, r.renderAvgMs, r.renderMaxMs, r.procPct, r.procCores, r.cores, r.sysPct);
	std::wstring s = b;
	std::wstring rs = RecStatusText();          // ArtUs Studio, шаг 1: запись входа
	if (!rs.empty()) s += L" | " + rs;
	std::wstring pr = m_own.LastProblem();
	if (m_own_on && !pr.empty()) s += L" | вывод ScInterp: " + pr;
	return s;
}


// =================================================================================================
// C:\rx 25.11: ArtUs Studio, шаг 1 — версия Usgfw2 и длинная запись входа (TASK_artus_studio_step1_rename_recording.md)
// =================================================================================================
#pragma comment(lib, "version.lib")

void CsampleDlg::ScFindUsgfw2()
{
	if (m_usgfw_found) return;
	HMODULE mods[1024]; DWORD need = 0;
	if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need)) return;
	std::wstring best;
	for (DWORD i = 0; i < need / sizeof(HMODULE) && i < 1024; i++)
	{
		wchar_t path[MAX_PATH] = L"";
		if (!GetModuleFileNameW(mods[i], path, MAX_PATH)) continue;
		const wchar_t* nm = wcsrchr(path, L'\\'); nm = nm ? nm + 1 : path;
		if (_wcsicmp(nm, L"Usgfw2.dll") == 0) { best = path; break; }
	}
	if (best.empty()) return;                   // ещё не загружена (загружается при подключении датчика)
	std::wstring ver = L"?";
	DWORD h = 0, n = GetFileVersionInfoSizeW(best.c_str(), &h);
	if (n > 0)
	{
		std::vector<BYTE> buf(n);
		VS_FIXEDFILEINFO* fi = NULL; UINT len = 0;
		if (GetFileVersionInfoW(best.c_str(), 0, n, buf.data()))
		{
			std::wstring fixedFile, fixedProd, strFile, strProd;
			if (VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) && fi && len >= sizeof(VS_FIXEDFILEINFO))
			{
				wchar_t b[64];
				swprintf_s(b, L"%u.%u.%u.%u", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
				fixedFile = b;
				swprintf_s(b, L"%u.%u.%u.%u", HIWORD(fi->dwProductVersionMS), LOWORD(fi->dwProductVersionMS), HIWORD(fi->dwProductVersionLS), LOWORD(fi->dwProductVersionLS));
				fixedProd = b;
			}
			// ArtUs Studio шаг 2 п.0: строки ресурса FileVersion / ProductVersion (числовая FileVersion — только 4.4.1.0, без сборки)
			struct LangCp { WORD lang, cp; } *tr = NULL; UINT trLen = 0;
			if (VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &trLen) && tr && trLen >= sizeof(LangCp))
			{
				for (const wchar_t* key : { L"FileVersion", L"ProductVersion" })
				{
					wchar_t q[128]; swprintf_s(q, L"\\StringFileInfo\\%04x%04x\\%s", tr[0].lang, tr[0].cp, key);
					wchar_t* sv = NULL; UINT sl = 0;
					if (VerQueryValueW(buf.data(), q, (void**)&sv, &sl) && sv && sl > 0)
						(wcscmp(key, L"FileVersion") == 0 ? strFile : strProd) = sv;
				}
			}
			ver = fixedFile.empty() ? L"?" : fixedFile;
			std::wstring prod = !strProd.empty() ? strProd : fixedProd;
			if (!prod.empty() && prod != ver) ver += L" (ProductVersion " + prod + L")";
			ScLog(L"Usgfw2: версии из ресурса: FileVersion числ. %s, строка «%s»; ProductVersion числ. %s, строка «%s»",
				fixedFile.c_str(), strFile.c_str(), fixedProd.c_str(), strProd.c_str());
		}
	}
	m_usgfw_path = best; m_usgfw_ver = ver; m_usgfw_found = true;
	ScLog(L"Usgfw2: %s, версия %s", best.c_str(), ver.c_str());
	m_cmp_wnd.SetUsgfwInfo((L"Usgfw2 " + ver).c_str());
}

bool CsampleDlg::RecStart(const std::wstring& label, const std::vector<std::pair<std::wstring, double>>& script, bool fromPlan, std::wstring* err)
{
	if (m_rec.Active()) { if (err) *err = L"уже идёт запись входа"; return false; }
	std::wstring why;
	if (!PlanScanning(&why)) { if (err) *err = why; return false; }
	wchar_t root[MAX_PATH] = L"";
	GetPrivateProfileStringW(L"record", L"dir", L"C:\\rx\\recordings", root, MAX_PATH, m_sc_ini.c_str());
	CreateDirectoryW(root, NULL);
	SYSTEMTIME st; GetLocalTime(&st);
	wchar_t nm[64]; swprintf_s(nm, L"REC-%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	std::wstring dir = std::wstring(root) + L"\\" + nm;
	for (int i = 2; GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES && i < 100; i++)
	{ wchar_t b[16]; swprintf_s(b, L"_%d", i); dir = std::wstring(root) + L"\\" + nm + b; }
	if (!CreateDirectoryW(dir.c_str(), NULL)) { if (err) *err = L"не удалось создать папку " + dir; return false; }
	size_t qmb = (size_t)(std::max)(64, (int)GetPrivateProfileIntW(L"record", L"queue_mb", 512, m_sc_ini.c_str()));
	const bool withFa = m_own_on && m_fa.on;     // ArtUs Studio шаг 2: писать и выход FA (fa.bin), FA сбрасывается на первом кадре записи
	if (!m_rec.Start(dir, qmb << 20, err, withFa)) return false;

	// описание для header.json
	ScRecMeta m;
	m.label = label;
	wchar_t ts[40]; swprintf_s(ts, L"%04d-%02d-%02dT%02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	m.started = ts;
	if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_Name(&b)) && b) { m.probe = b; SysFreeString(b); } }
	LONG ld = 0, dep = 0;
	if (b_lines_density_ctrl) b_lines_density_ctrl->get_Current(&ld);
	if (depth_ctrl) depth_ctrl->get_Current(&dep);
	m.densityValue = ld; m.densityName = ScPlanDensityName(ld); m.depthMm = dep;
	m.pointTime = m_sc ? m_sc->GetFormat().pointTime : 0;
	ScFindUsgfw2();
	m.usgfwPath = m_usgfw_path; m.usgfwVersion = m_usgfw_ver;
	m.studioBuild = (LPCWSTR)ScStudioTitle(L"");
	if (fromPlan) { m.planId = m_plan.planId; m.planStep = m_plan_k + 1; }
	m.script = script;
	{ FaGeom fg = m_own.CurrentFaGeom(); m.faOn = withFa; m.faTau = m_fa.tauS; m.faThr = m_fa.thr; m.faWin = m_fa.winMm; m.faPct = m_fa.sigmaPct; m.faMode = m_fa.mode; m.faThrLevels = m_fa.thrLevels; m.beamPitchMm = fg.beamPitchMm; m.dzMm = fg.dzMm; }
	m.aciJson = ScAciJson();      // ACI-цепочка (11.12)
	m.lccJson = ScLccJson(); m.deviceJson = ScDeviceJson();     // 15.12: LCC + device state
	m.aciFaJson = ScAciFaJson();                              // 15.12b: frame averaging of the ACI chain + view (tint)
	m.compoundJson = ScCompJson();                            // 18.12: compound
	m.systemJson = ScSysJson();                               // 24.12c: CPU / GPU / SIMD / output (TASK_artus_studio_fa_single.md, item 8)
	m_rec_meta = m;
	m_rec_events.clear();
	m_rec_step = -1;
	m_rec_total = 0; for (auto& s : script) m_rec_total += s.second;
	m_rec_from_plan = fromPlan;
	m_rec_done = false;
	m_sc->SetRecordSink(&m_rec);

	ScLog(L"Запись входа: начата %s; «%s»; %s, %ld мм; сценарий %d шагов, %.1f с; очередь до %u МБ; %s",
		dir.c_str(), label.c_str(), m.densityName.c_str(), dep, (int)script.size(), m_rec_total, (unsigned)qmb, fromPlan ? L"из плана" : L"вручную");
	m_rec_wnd.ShowScript(this, L"Запись входа: " + dir);
	CString s; s.Format(L"запись входа… %s", dir.c_str());
	SetWindowText(ScStudioTitle(s));
	m_sc_title_hold = (ULONGLONG)-1;
	if (m_cmp_wnd.GetSafeHwnd()) m_cmp_wnd.SetSeriesStatus(s);
	ScMsgLine((LPCWSTR)s, SC_MSG_REC_START);     // 24.12c
	MessageBeep(MB_OK);
	RecTick();
	return true;
}

void CsampleDlg::RecTick()
{
	if (!m_rec.Active()) return;
	if (m_sc == NULL || data_view == NULL) { RecStop(L"прервано: датчик отключён или сканирование остановлено"); return; }
	const auto& sc = m_rec_meta.script;
	const double el = m_rec.ElapsedUs() / 1e6;
	int k = (int)sc.size() - 1; double acc = 0, stepStart = 0;
	for (int i = 0; i < (int)sc.size(); i++) { if (el < acc + sc[i].second) { k = i; stepStart = acc; break; } acc += sc[i].second; stepStart = acc - sc[i].second; }
	ScInputRecorder::Stats s = m_rec.GetStats();
	if (k != m_rec_step && k >= 0)
	{
		m_rec_step = k;
		ScRecEvent e; e.tSec = el; e.frame = s.queued; e.step = k + 1; e.text = sc[k].first;
		m_rec_events.push_back(e);
		MessageBeep(MB_ICONASTERISK);           // сигнал при смене шага
		ScLog(L"Запись входа: шаг %d из %d «%s» с %.2f с (кадр %lld)", k + 1, (int)sc.size(), sc[k].first.c_str(), el, s.queued);
	}
	if (el >= m_rec_total) { RecStop(L"сценарий выполнен"); return; }
	wchar_t b[256];
	double rem = stepStart + (k >= 0 ? sc[k].second : 0) - el;
	swprintf_s(b, L"осталось %d с (всего %d с)", (int)ceil((std::max)(0.0, rem)), (int)ceil((std::max)(0.0, m_rec_total - el)));
	std::wstring cnt = b;
	swprintf_s(b, L"Запись входа: %.1f / %.0f с | кадров %lld | пропусков (очередь) %lld | разрывов номера вызова %lld | очередь %.0f МБ",
		el, m_rec_total, s.queued, s.dropped, s.gaps, s.queueBytesMax / 1048576.0);
	std::wstring info = b;
	std::wstring next = (k + 1 < (int)sc.size()) ? L"Дальше: " + sc[k + 1].first : L"";
	swprintf_s(b, L"Шаг %d из %d: ", k + 1, (int)sc.size());
	m_rec_wnd.Update(sc.size() > 1 ? b + sc[k].first : sc[k].first, cnt, info, next);
}

void CsampleDlg::RecStop(const std::wstring& reason)
{
	if (!m_rec.Active()) return;
	if (m_sc) m_sc->SetRecordSink(NULL);
	const double el = m_rec.ElapsedUs() / 1e6;
	m_rec.Stop();                                   // дописать очередь и закрыть файл
	ScInputRecorder::Stats s = m_rec.GetStats();
	ScRecEvent e; e.tSec = el; e.frame = s.queued; e.step = 0; e.text = L"конец записи: " + reason;
	m_rec_events.push_back(e);
	m_rec_meta.stopReason = reason;
	std::wstring err;
	bool ok = m_rec.WriteJson(m_rec_meta, m_rec_events, &err);
	m_rec_last = s; m_rec_last_dir = m_rec.Dir(); m_rec_last_reason = reason; m_rec_done = true;
	m_rec_wnd.HideScript();
	const double dur = (s.frames > 1 && s.tLastUs > s.tFirstUs) ? (s.tLastUs - s.tFirstUs) / 1e6 : 0;
	const double fps = dur > 0 ? (s.frames - 1) / dur : 0;
	ScLog(L"Запись входа: конец (%s) %s; кадров %lld, %.2f к/с, %.1f с, пропусков (очередь) %lld, разрывов номера вызова %lld, смен формата %lld, %.1f МБ, очередь макс %.1f МБ%s%s",
		reason.c_str(), m_rec.Dir().c_str(), s.frames, fps, dur, s.dropped, s.gaps, s.formatChanges, s.bytes / 1048576.0, s.queueBytesMax / 1048576.0,
		s.writeError.empty() ? L"" : L"; ОШИБКА: ", s.writeError.c_str());
	if (!ok) ScLog(L"Запись входа: %s", err.c_str());
	CString t;
	if (s.dropped || !s.writeError.empty() || !ok) t.Format(L"ошибка записи входа: %s — кадров %lld, пропусков %lld %s", m_rec.Dir().c_str(), s.frames, s.dropped, s.writeError.c_str());
	else t.Format(L"записано: %s, %lld кадров, %.1f к/с, пропусков 0", m_rec.Dir().c_str(), s.frames, fps);
	SetWindowText(ScStudioTitle(t));
	m_sc_title_hold = GetTickCount64() + 6000;
	::SetTimer(CDialog::m_hWnd, kScTitleTimer, 6000, &CsampleDlg::ScTitleTimerProc);
	if (m_cmp_wnd.GetSafeHwnd()) m_cmp_wnd.SetSeriesStatus(t);
	ScMsgLine((LPCWSTR)t, (s.dropped || !s.writeError.empty() || !ok) ? SC_MSG_ERROR : SC_MSG_REC_END);     // 24.12c
	MessageBeep((s.dropped || !s.writeError.empty() || !ok) ? MB_ICONHAND : MB_OK);
}

std::wstring CsampleDlg::RecStatusText()
{
	wchar_t b[400];
	if (m_rec.Active())
	{
		ScInputRecorder::Stats s = m_rec.GetStats();
		swprintf_s(b, L"Запись входа: %.1f / %.0f с, кадров %lld, пропусков %lld", m_rec.ElapsedUs() / 1e6, m_rec_total, s.queued, s.dropped);
		return b;
	}
	if (!m_rec_last_dir.empty())
	{
		swprintf_s(b, L"Последняя запись входа: %s, кадров %lld, пропусков %lld", m_rec_last_dir.c_str(), m_rec_last.frames, m_rec_last.dropped);
		return b;
	}
	return L"";
}


// =================================================================================================
// C:\rx 25.11: ArtUs Studio, шаг 2 — адаптивное усреднение кадров (FA): параметры, ini, вкладка, метрики
// =================================================================================================

static FaParams ScFaParse(const wchar_t* s, const FaParams& def)
{
	FaParams p = def;
	double a = 0, b = 0, c = 0;
	if (s && swscanf_s(s, L"%lf,%lf,%lf", &a, &b, &c) == 3) { p.tauS = a; p.thr = b; p.winMm = c; }   // thr — в единицах режима
	return p;
}
static const wchar_t* ScFaModeName(int m) { return m == 1 ? L"sigma" : m == 2 ? L"zones" : L"simple"; }

// BUGS п.4: порог в единицах текущего режима (simple — уровни яркости, sigma/zones — σt)
static double ScFaThrOf(const FaParams& p) { return p.mode == 0 ? p.thrLevels : p.thr; }

void CsampleDlg::ScFaLoadIni(const wchar_t* why)
{
	const wchar_t* f = m_sc_ini.c_str();
	wchar_t b[64];
	FaParams d;
	m_fa.on = GetPrivateProfileIntW(L"fa", L"on", 1, f) != 0;
	GetPrivateProfileStringW(L"fa", L"mode", L"simple", b, 64, f);   // BUGS п.4: simple (по умолчанию) | sigma | zones
	m_fa.mode = _wcsicmp(b, L"zones") == 0 ? 2 : _wcsicmp(b, L"sigma") == 0 ? 1 : 0;
	GetPrivateProfileStringW(L"fa", L"tau", L"0.30", b, 64, f); m_fa.tauS = _wtof(b);
	GetPrivateProfileStringW(L"fa", L"thr", L"3.0", b, 64, f); m_fa.thr = _wtof(b);
	GetPrivateProfileStringW(L"fa", L"thr_levels", L"10", b, 64, f); m_fa.thrLevels = _wtof(b);
	GetPrivateProfileStringW(L"fa", L"win", L"1.0", b, 64, f); m_fa.winMm = _wtof(b);
	m_fa_map = GetPrivateProfileIntW(L"fa", L"motion_map", 0, f) != 0;
	m_fa.sigmaPct = (int)GetPrivateProfileIntW(L"fa", L"sigma_pct", 20, f);   // процентиль для σt (режимы sigma/zones)
	// наборы: «τ, T, окно»; в простом режиме T — уровни яркости
	const wchar_t* key[3] = { L"presetA", L"presetB", L"presetC" };
	const wchar_t* defs[3] = { L"0.30,10,1.00", L"0.50,10,1.50", L"0.15,20,1.00" };
	for (int i = 0; i < 3; i++)
	{
		GetPrivateProfileStringW(L"fa", key[i], defs[i], b, 64, f);
		m_fa_preset[i] = ScFaParse(b, d);
	}
	ScLog(L"[FA] [%s] ini [fa]: on=%d mode=%s tau=%.2f thr_levels=%.0f thr(σt)=%.1f win=%.2f motion_map=%d; наборы (τ,T,окно): A=%.2f,%.1f,%.2f B=%.2f,%.1f,%.2f C=%.2f,%.1f,%.2f", why,
		(int)m_fa.on, ScFaModeName(m_fa.mode), m_fa.tauS, m_fa.thrLevels, m_fa.thr, m_fa.winMm, (int)m_fa_map,
		m_fa_preset[0].tauS, m_fa_preset[0].thr, m_fa_preset[0].winMm, m_fa_preset[1].tauS, m_fa_preset[1].thr, m_fa_preset[1].winMm,
		m_fa_preset[2].tauS, m_fa_preset[2].thr, m_fa_preset[2].winMm);
}

void CsampleDlg::ScFaSaveIni()
{
	const wchar_t* f = m_sc_ini.c_str();
	wchar_t b[64];
	ScIni::Put(L"fa", L"on", m_fa.on ? L"1" : L"0");
	ScIni::Put(L"fa", L"mode", ScFaModeName(m_fa.mode));
	swprintf_s(b, L"%.2f", m_fa.tauS); ScIni::Put(L"fa", L"tau", b);
	swprintf_s(b, L"%.0f", m_fa.thrLevels); ScIni::Put(L"fa", L"thr_levels", b);
	swprintf_s(b, L"%.1f", m_fa.thr); ScIni::Put(L"fa", L"thr", b);
	swprintf_s(b, L"%.2f", m_fa.winMm); ScIni::Put(L"fa", L"win", b);
	ScIni::Put(L"fa", L"motion_map", m_fa_map ? L"1" : L"0");
	swprintf_s(b, L"%d", m_fa.sigmaPct); ScIni::Put(L"fa", L"sigma_pct", b);
	const wchar_t* key[3] = { L"presetA", L"presetB", L"presetC" };
	for (int i = 0; i < 3; i++)
	{
		swprintf_s(b, m_fa.mode == 0 ? L"%.2f,%.0f,%.2f" : L"%.2f,%.1f,%.2f", m_fa_preset[i].tauS, m_fa_preset[i].thr, m_fa_preset[i].winMm);
		ScIni::Put(L"fa", key[i], b);
	}
}

// 24.12c (TASK_artus_studio_fa_single.md): [fa] - frame averaging of the native picture; the Frame Averaging tab acts on the picture
// on the screen (ACI on: [aci_fa], ScFaPageSync); slider moves are logged once, 250 ms after the last step (ScFaSliderMoved)
void CsampleDlg::ScFaApply(const wchar_t* why, const wchar_t* msg, bool log)
{
	ScWdScope wd_(L"ScFaApply (FA parameters, ini, title)");
	m_own.SetFaParams(m_fa);
	m_fa = m_own.GetFaParams();             // with the range limits
	m_own.SetMotionMap(m_fa_map);
	m_fa_page.SetValues(m_fa, m_fa_map);
	for (int i = 0; i < 3; i++)
	{
		wchar_t b[64];
		if (m_fa.mode == 0) swprintf_s(b, L"tau %.2f, T %.0f lev., %.2f mm", m_fa_preset[i].tauS, m_fa_preset[i].thr, m_fa_preset[i].winMm);
		else swprintf_s(b, L"tau %.2f, T %.1f sigma_t, %.2f mm", m_fa_preset[i].tauS, m_fa_preset[i].thr, m_fa_preset[i].winMm);
		m_fa_page.SetPresetText(i, b);
	}
	ScFaPageSync();
	ScFaSaveIni();
	if (log) ScFaLogParams(why);
	if (msg) ScMsg(msg, SC_MSG_INFO, true);
}

void CsampleDlg::ScFaLogParams(const wchar_t* why)
{
	if (m_fa.mode == 0)
		ScLog(L"[FA] [%s] native FA %s: mode simple, tau %.2f s, T %.0f levels, window %.2f mm; motion map %s", why, m_fa.on ? L"ON" : L"off",
			m_fa.tauS, m_fa.thrLevels, m_fa.winMm, m_fa_map ? L"on" : L"off");
	else
		ScLog(L"[FA] [%s] native FA %s: mode %s, tau %.2f s, T %.1f sigma_t, window %.2f mm; motion map %s", why, m_fa.on ? L"ON" : L"off",
			ScFaModeName(m_fa.mode), m_fa.tauS, m_fa.thr, m_fa.winMm, m_fa_map ? L"on" : L"off");
}

// 24.12c: the tab shows the controls of the picture on the screen (ACI on: [aci_fa]; off: [fa]); called on every ACI / ACI FA change
void CsampleDlg::ScFaPageSync()
{
	if (m_fa_page.GetSafeHwnd()) m_fa_page.SetAci(m_aci_on, m_aci_fa);
}

// 24.12c item 6: a slider move applies at once; the log line (and the ini write) - once, 250 ms after the last step or at release
static const UINT_PTR kScFaSlTimer = 0x5C31;
void CALLBACK CsampleDlg::ScFaSlTimerProc(HWND h, UINT, UINT_PTR id, DWORD)
{
	::KillTimer(h, id);
	CsampleDlg* dlg = (CsampleDlg*)CWnd::FromHandlePermanent(h);
	if (dlg) dlg->ScFaSliderLog(L"slider stopped 250 ms");
}

void CsampleDlg::ScFaSliderMoved(bool aci, bool released)
{
	if (aci) m_fa_sl_aci = true; else m_fa_sl_nat = true;
	if (released) { ScFaSliderLog(L"slider released"); return; }
	::SetTimer(CDialog::m_hWnd, kScFaSlTimer, 250, &CsampleDlg::ScFaSlTimerProc);
}

void CsampleDlg::ScFaSliderLog(const wchar_t* why)
{
	::KillTimer(CDialog::m_hWnd, kScFaSlTimer);
	if (m_fa_sl_aci)
	{
		m_fa_sl_aci = false;
		ScLog(L"[ACI] [Frame Averaging tab, %s] ini [aci_fa]: %s", why, ScAciFaParamStr().c_str());
		ScIni::FlushSoon();
		ScMsgLine(L"Frame averaging (ACI picture): " + ScAciFaStr().substr(17), SC_MSG_INFO);
	}
	if (m_fa_sl_nat)
	{
		m_fa_sl_nat = false;
		ScFaLogParams(why);
		ScIni::FlushSoon();
		wchar_t b[200];
		if (m_fa.mode == 0) swprintf_s(b, L"Frame averaging (native picture): tau %.2f s, T %.0f levels, window %.2f mm", m_fa.tauS, m_fa.thrLevels, m_fa.winMm);
		else swprintf_s(b, L"Frame averaging (native picture): tau %.2f s, T %.1f sigma_t, window %.2f mm", m_fa.tauS, m_fa.thr, m_fa.winMm);
		ScMsgLine(b, SC_MSG_INFO);
	}
}

// F3 / motion map checkbox: text of the message (native picture, or the ACI picture - Adaptive only)
std::wstring CsampleDlg::ScFaMapMsg(const wchar_t* why)
{
	std::wstring m = std::wstring(why) + L": motion map ";
	if (!m_fa_map) return m + L"off";
	if (!m_aci_on) return m + L"ON - red where the frame difference D > T (native picture, frame averaging " + (m_fa.on ? L"on)" : L"off - turn it on: Shift+F2)");
	if (m_aci_fa.mode == ACI_FA_ADAPTIVE) return m + L"ON - red where the adaptive frame averaging of the ACI chain sees motion (m > T)";
	return m + L"on - shown with ACI frame averaging Adaptive only (now " + AciFaModeTitle(m_aci_fa.mode) + L"; Shift+F12)";
}

LRESULT CsampleDlg::OnScFa(WPARAM w, LPARAM l)
{
	ScWdScope wd_(L"OnScFa (Frame Averaging tab)");
	CString s;
	const wchar_t* unit = m_fa.mode == 0 ? L"levels" : L"sigma_t";
	switch (w)
	{
	case 1:     // [fa] sliders (lParam 1 - released)
	{
		if (l == 0)
		{
			FaParams p = m_fa_page.GetValues();
			m_fa.tauS = p.tauS; m_fa.thr = p.thr; m_fa.thrLevels = p.thrLevels; m_fa.winMm = p.winMm;
			ScFaApply(L"slider", NULL, false);
		}
		ScFaSliderMoved(false, l != 0);
		break;
	}
	case 2:     // load a set
		if (l >= 0 && l < 3)
		{
			m_fa.tauS = m_fa_preset[l].tauS; m_fa.winMm = m_fa_preset[l].winMm;
			if (m_fa.mode == 0) m_fa.thrLevels = m_fa_preset[l].thr; else m_fa.thr = m_fa_preset[l].thr;
			s.Format(L"Frame averaging (native picture): set %c loaded - tau %.2f s, T %.1f %s, window %.2f mm", (wchar_t)(L'A' + l), m_fa.tauS, ScFaThrOf(m_fa), unit, m_fa.winMm);
			ScFaApply(L"set", s);
		}
		break;
	case 3:     // save to a set
		if (l >= 0 && l < 3)
		{
			m_fa_preset[l] = m_fa; m_fa_preset[l].on = true; m_fa_preset[l].thr = ScFaThrOf(m_fa);
			s.Format(L"Frame averaging (native picture): set %c saved in sc_interp.ini - tau %.2f s, T %.1f %s, window %.2f mm", (wchar_t)(L'A' + l), m_fa.tauS, ScFaThrOf(m_fa), unit, m_fa.winMm);
			ScFaApply(L"save set", s);
		}
		break;
	case 4:     // [fa] checkbox
		m_fa.on = l != 0;
		ScFaApply(L"checkbox", m_fa.on ? (m_own_on ? L"Frame averaging (native picture) ON" : L"Frame averaging (native picture) on - works with the ScInterp output (F4), which is off now")
		                               : L"Frame averaging (native picture) off - ScInterp output without averaging");
		break;
	case 5:     // motion map
		m_fa_map = l != 0;
		ScFaApply(L"motion map", ScFaMapMsg(L"checkbox").c_str());
		break;
	case 10:    // 24.12c: [aci_fa] mode list of this tab (lParam ACI_FA_*) - the same as the list of the ACI tab
		if (l >= 0 && l < ACI_FA_MODES) { m_aci_fa.mode = (int)l; ScAciFaApply(L"Frame Averaging tab", true); }
		break;
	case 11:    // 24.12c: [aci_fa] sliders Strength / Motion threshold / Window (lParam 1 - released); no reset of the averaging
	{
		const AciFaParams a = m_fa_page.GetAciValues();
		m_aci_fa.tauAdS = a.tauAdS; m_aci_fa.thrAdDb = a.thrAdDb; m_aci_fa.winAdMm = a.winAdMm;
		m_own.SetAciFa(m_aci_fa);
		ScAciFaSaveIni();
		{ std::lock_guard<std::mutex> g(m_aci_meta_lock); m_aci_fa_meta_json = ScAciFaJson(); }
		ScFaSliderMoved(true, l != 0);
		break;
	}
	}
	return 0;
}

std::wstring CsampleDlg::ScFaMetricsText(bool forLog)
{
	wchar_t b[1200];
	if (!m_own_on) return L"ScInterp output is off (F4) - frame averaging does not run";
	if (!m_fa.on) return L"Frame averaging (native picture) off (Shift+F2 or the checkbox)";
	if (m_aci_on) return L"ACI chain is shown (F2) - the native frame averaging does not run now";
	FaStats s = m_own.GetFaStats();
	if (s.frames < 2) return L"Frame averaging: waiting for frames";
	wchar_t settle[48];
	if (s.settleS >= 0) swprintf_s(settle, L"%.2f s", s.settleS); else swprintf_s(settle, L"not yet");
	auto fmtX = [](double v, wchar_t* o, size_t n) { if (v <= 0) swprintf_s(o, n, L"?"); else if (v >= 999) swprintf_s(o, n, L"> 100x"); else swprintf_s(o, n, L"%.2fx", v); };
	wchar_t sup[32], fl[32]; fmtX(s.suppression, sup, 32); fmtX(s.flicker, fl, 32);
	wchar_t thr[64];
	if (m_fa.mode == 0) swprintf_s(thr, L"T %.0f levels (simple)", m_fa.thrLevels); else swprintf_s(thr, L"T %.1f sigma_t (%s), sigma_t %.2f", m_fa.thr, ScFaModeName(m_fa.mode), s.sigma);
	if (forLog)
		swprintf_s(b, L"motion %.1f %%, noise suppression (S/256) %s, flicker on the screen (8 bit) lower %s, settling %s, FA %.2f / max %.2f ms, input %.1f fr/s, window %d beams x %d points, kmin %.4f, dt %.2f ms; tau %.2f, %s, window %.2f mm",
			s.motionPct, sup, fl, settle, m_fa_log_cnt ? m_fa_log_sum / m_fa_log_cnt : 0.0, m_fa_log_max, m_plan_fps, s.wb, s.wp, s.kmin, s.dtMs,
			m_fa.tauS, thr, m_fa.winMm);
	else
		swprintf_s(b, L"Native: new-frame weight at rest %.2f, moving %.0f %%, %.0f ms\nNoise suppression (S/256): %s\nFlicker on the screen (8 bit): lower %s\nSettling time: %s\nCost: FA %.2f / max %.2f ms per frame; input %.1f fr/s\n%s; window %d beams x %d points",
			s.kmin, s.motionPct, s.dtMs, sup, fl, settle, m_fa_ms_avg, m_fa_ms_max, m_plan_fps, thr, s.wb, s.wp);
	return b;
}

// 24.12c item 3: status line of the tab when the ACI picture is shown: mode, actual weight of the new frame, moving samples, frame interval
std::wstring CsampleDlg::ScAciFaLiveText()
{
	const AciFaParams& p = m_aci_fa;
	const std::wstring mt = AciFaModeTitle(p.mode);
	if (!m_own_on) return mt + L": ScInterp output is off (F4) - no ACI picture";
	if (p.mode == ACI_FA_OFF) return L"Off: no frame averaging of the ACI picture";
	const AciStatus s = m_own.GetAciFaLive();
	if (s.single || s.fromAvg) return mt + L": frozen - the frame is shown without new averaging (changes apply after Run)";
	if (s.faMode != p.mode || s.faFrames < 2) return mt + L": waiting for frames";
	wchar_t b[300];
	if (p.mode == ACI_FA_ADAPTIVE)
		swprintf_s(b, L"Adaptive: new-frame weight %.2f, moving %.0f %%, %.0f ms\n(weight min %.2f / max %.2f; at rest 1 - exp(-dt / %.2f s); %lld frames averaged; %s)",
			s.faAlpha, s.faMotionPct < 0 ? 0.0 : s.faMotionPct, s.faDtMs, s.faKLo, s.faKHi, p.tauAdS, s.faFrames, s.faOrder == ACI_FA_AFTER_GRAY ? L"after gray" : L"before LCC");
	else
		swprintf_s(b, L"%s: new-frame weight %.2f, %.0f ms\n(tau %g ms, the same weight for every pixel; %lld frames averaged)",
			mt.c_str(), s.faAlpha, s.faDtMs, p.tauMs[p.mode - ACI_FA_TRAD1], s.faFrames);
	return b;
}

void CsampleDlg::ScFaTick()
{
	ScWdScope wd_(L"ScFaTick (FA metrics)");
	ULONGLONG now = GetTickCount64();
	if (now - m_fa_metrics_t >= 500)
	{
		m_fa_metrics_t = now;
		long long n = 0;
		m_own.TakeFaTiming(0, m_fa_ms_avg, m_fa_ms_max, n);
		m_fa_log_sum += m_fa_ms_avg * n; m_fa_log_cnt += n; if (m_fa_ms_max > m_fa_log_max) m_fa_log_max = m_fa_ms_max;
		m_fa_page.SetMetrics(m_aci_on ? ScAciFaLiveText() : ScFaMetricsText(false));     // 24.12c: no log line for this update
	}
	if (now - m_fa_log_t >= 2000)
	{
		m_fa_log_t = now;
		if (m_own_on && m_fa.on && !m_aci_on && m_fa_log_cnt > 0)
		{
			ScLog(L"[FA] %s", ScFaMetricsText(true).c_str());
			// BUGS 4: lines per 16 depth zones - diagnostics only, every 10 s
			if (now - m_fa_zlog_t >= 10000)
			{
				m_fa_zlog_t = now;
				FaStats zs = m_own.GetFaStats();
				std::wstring a = L"[FA] depth zones (16, top to bottom, diagnostics): sigma_t", m = L"[FA] zones: motion %", s = L"[FA] zones: noise suppression (S/256)";
				wchar_t b[32];
				for (int z = 0; z < FA_ZONES; z++)
				{
					swprintf_s(b, L" %.2f", zs.sigmaZ[z]); a += b;
					swprintf_s(b, L" %.1f", zs.motionZ[z]); m += b;
					swprintf_s(b, zs.suppressionZ[z] >= 999 ? L" >99" : L" %.1f", zs.suppressionZ[z]); s += b;
				}
				if (m_fa.mode == 2) ScLog(L"%s", a.c_str());
				ScLog(L"%s", m.c_str()); ScLog(L"%s", s.c_str());
			}
			ScLog(L"[PERF] FA: %.3f / max %.3f ms per frame (%lld frames in 2 s)", m_fa_log_sum / m_fa_log_cnt, m_fa_log_max, m_fa_log_cnt);
		}
		m_fa_log_sum = 0; m_fa_log_max = 0; m_fa_log_cnt = 0;
	}
}

// 24.12c (TASK_artus_studio_fa_single.md, item 7): messages of the program. The line under the image (5th status line, normal font of
// the interface, dark palette; warnings / errors / recording - amber / red) instead of the large text on the image; disappears after
// 3 s (info) or 6 s (warning, error); recording start - until the end message. Line not visible (window minimised, line outside the
// screen) - small gray note in the corner of the image for 1.5 s. ini [display] messages=status (default) | overlay (as before:
// large text on the image for the banners, the line is shown too).
void CsampleDlg::ScMsgLine(const std::wstring& text, int level)
{
	if (text.empty()) return;
	const ULONGLONG now = GetTickCount64();
	m_msg_level = level;
	m_msg_until = level == SC_MSG_REC_START ? (ULONGLONG)-1 : now + (level == SC_MSG_INFO ? 3000 : 6000);
	bool lineVisible = false;
	if (m_lblMsg.GetSafeHwnd())
	{
		std::wstring t = text;
		for (wchar_t& c : t) if (c == L'\n' || c == L'\r') c = L' ';
		{	// a long report (F9) with an error inside: the error part first, else the end of the line (ellipsis) hides it
			const size_t e = level == SC_MSG_ERROR ? t.find(L"ERROR") : std::wstring::npos;
			if (e != std::wstring::npos && e > 0)
			{
				const size_t end = t.find(L" | [", e);     // the next section of an F9 report
				t = t.substr(e, end == std::wstring::npos ? std::wstring::npos : end - e) + L"  ||  " + t;
			}
		}
		m_lblMsg.SetWindowText(t.c_str());
		m_lblMsg.Invalidate();
		CRect r; m_lblMsg.GetWindowRect(&r);
		MONITORINFO mi{ sizeof(mi) };
		GetMonitorInfo(::MonitorFromWindow(CDialog::m_hWnd, MONITOR_DEFAULTTONEAREST), &mi);
		CRect inter; inter.IntersectRect(&r, &mi.rcMonitor);
		lineVisible = m_lblMsg.IsWindowVisible() && !IsIconic() && inter.Height() >= r.Height() - 1;
	}
	if (!lineVisible && m_own.GetSafeHwnd() && m_own.IsWindowVisible())
		m_own.SetCornerNote(text, 1500);
}

void CsampleDlg::ScMsg(const std::wstring& text, int level, bool beep)
{
	SetWindowText(ScStudioTitle(text.c_str()));
	m_sc_title_hold = GetTickCount64() + (level == SC_MSG_INFO ? 4000 : 6000);
	::SetTimer(CDialog::m_hWnd, kScTitleTimer, level == SC_MSG_INFO ? 4000 : 6000, &CsampleDlg::ScTitleTimerProc);
	if (m_cmp_wnd.GetSafeHwnd()) m_cmp_wnd.SetSeriesStatus(text.c_str());
	ScMsgLine(text, level);
	if (beep || level == SC_MSG_ERROR) MessageBeep(level == SC_MSG_ERROR ? MB_ICONHAND : level == SC_MSG_WARN ? MB_ICONEXCLAMATION : MB_OK);
}

// large text on the image (LCC ON, FA: Adaptive, COMPOUND ...): only with ini [display] messages=overlay; the confirmation itself
// comes with the message of the action (line + title)
void CsampleDlg::ScBanner(const std::wstring& text)
{
	if (!m_msg_overlay) return;
	m_own.SetBanner(text, 1000);
	m_lcc_banner_until = GetTickCount64() + 1100;
}

void CsampleDlg::ScMsgTick(ULONGLONG now)
{
	if (m_msg_until && m_msg_until != (ULONGLONG)-1 && now > m_msg_until)
	{
		m_msg_until = 0;
		if (m_lblMsg.GetSafeHwnd()) { m_lblMsg.SetWindowText(L""); m_lblMsg.Invalidate(); }
	}
}

COLORREF CsampleDlg::ScMsgColor() const
{
	const bool dark = ScDarkUi::Applied();
	switch (m_msg_level)
	{
	case SC_MSG_ERROR: return dark ? ScDarkUi::Pal().error : RGB(200, 0, 0);
	case SC_MSG_WARN: case SC_MSG_REC_START: case SC_MSG_REC_END: return dark ? ScDarkUi::Pal().warn : RGB(170, 100, 0);
	default: return dark ? ScDarkUi::Pal().text : ::GetSysColor(COLOR_WINDOWTEXT);
	}
}

// C:\rx: раскладка под размер изображения из sc_interp.ini [view] (img_w, img_h).
// C:\rx 25.11 (TASK_rfdc_plan_mode.md ч.0.1): раскладка под РАБОЧУЮ ОБЛАСТЬ монитора (MonitorFromWindow + rcWork).
// Изображение (выход микшера Usgfw2, 1:1, не масштабируется) — слева сверху, под подписями FPS; справа — вкладки управления.
// Остальные блоки ставятся в свободные места под изображением и под вкладками:
//   Cine/Freeze — под вкладками (если не влезает — под изображением); группа Scan Mode и три строки статуса — под изображением.
// График RF — справа от изображения, только если всё помещается и [view] show_rf_graph=1; иначе скрыт (вместе с кнопками
// I/Q Scale, Display Range, Autofit — они только для графика), и об этом пишется в строке статуса.
// Если и так не помещается — раскладка всё равно применяется, в лог «ОКНО БОЛЬШЕ ЭКРАНА».
void CsampleDlg::ScApplyLayout()
{
	// img_w/img_h в ini — физические пиксели. Если процесс не DPI-aware, Windows растягивает окно картинкой,
	// поэтому переводим в логические пиксели (при 125%: 640 -> 512, как в оригинале).
	if (ScDpiAwareness() == 0)
	{
		UINT realDpi = ScRealSystemDpi();
		if (realDpi > 96)
		{
			int w0 = img_w, h0 = img_h;
			img_w = MulDiv(img_w, 96, realDpi);
			img_h = MulDiv(img_h, 96, realDpi);
			ScLog(L"Процесс не DPI-aware, системный DPI %u: изображение %dx%d физ. -> %dx%d логич. (Windows растянет обратно)", realDpi, w0, h0, img_w, img_h);
		}
	}

	CRect du(500, 340, 4, 20);          // DLU: правая колонка x>=500, низ y>=340; зазор 4 (по x), верх y<20
	MapDialogRect(&du);
	const int rightX = du.left, bottomY = du.top, g = du.right, topY = du.bottom;
	img_x = g;		// C:\rx 25.11: было 20 — окно выходило на 7 px шире экрана (лог 25.11 17:32 «ОКНО БОЛЬШЕ ЭКРАНА»)
	CRect du2(364, 0, 0, 12); MapDialogRect(&du2);   // I/Q-группа: x >= 364 DLU; высота строки статуса 12 DLU
	const int iqX = du2.left, lh = du2.bottom;
	const int statusH = 5 * lh + g / 2;		// 5 строк: постобработка, плотность, план, замер; 24.12c: сообщения программы (fa_single п.7)
	const int statusMinW = MulDiv(600, ScDpiForWindow(CDialog::m_hWnd) ? ScDpiForWindow(CDialog::m_hWnd) : 96, 96);

	// элементы диалога (только видимые; скрытые, например L1+L2, не учитываются и не двигаются)
	struct Item { HWND h; CRect r; int grp; };   // grp: 0 подписи сверху, 1 вкладки, 2 Scan Mode, 3 Cine, 4 I/Q, 5 прочее
	std::vector<Item> items;
	const HWND hTab = m_main_tab_ctrl.GetSafeHwnd();
	for (HWND h = ::GetWindow(CDialog::m_hWnd, GW_CHILD); h != NULL; h = ::GetWindow(h, GW_HWNDNEXT))
	{
		if (!(::GetWindowLong(h, GWL_STYLE) & WS_VISIBLE)) continue;
		CRect r; ::GetWindowRect(h, &r); ScreenToClient(&r);
		int grp = 5;
		if (h == hTab) grp = 1;
		else if (r.left >= rightX) grp = 2;
		else if (r.top < topY) grp = 0;
		else if (r.top >= bottomY && r.left >= iqX) grp = 4;
		else if (r.top >= bottomY) grp = 3;
		items.push_back({ h, r, grp });
	}
	CRect box[6]; bool has[6] = {};
	for (auto& it : items) { if (!has[it.grp]) box[it.grp] = it.r; else box[it.grp].UnionRect(box[it.grp], it.r); has[it.grp] = true; }
	const int labelsBottom = has[0] ? box[0].bottom : 0;

	// рабочая область монитора и рамка окна -> максимальная клиентская область
	MONITORINFO mi{ sizeof(mi) };
	GetMonitorInfo(::MonitorFromWindow(CDialog::m_hWnd, MONITOR_DEFAULTTONEAREST), &mi);
	CRect work(mi.rcWork);
	CRect nc(0, 0, 0, 0);
	::AdjustWindowRectEx(&nc, (DWORD)GetStyle(), FALSE, (DWORD)GetExStyle());
	const int maxCW = work.Width() - nc.Width(), maxCH = work.Height() - nc.Height();
	const bool wantRf = GetPrivateProfileIntW(L"view", L"show_rf_graph", 1, m_sc_ini.c_str()) != 0;

	// один вариант раскладки
	struct Res { bool rf = false, fits = false, placed = true; int imgY = 0, rfL = 0, rfR = 0, colX = 0, cw = 0, ch = 0;
		CPoint pos[6]; CRect status; };
	auto tryLayout = [&](bool rf, int limitH) -> Res
	{
		Res R; R.rf = rf;
		R.imgY = rf ? (std::max)(2 * (labelsBottom + 1), labelsBottom + 2) : labelsBottom + 2;   // RF рисуется с img_y/2+1
		int leftR = img_x + img_w;
		if (rf) { R.rfL = leftR + 18; R.rfR = R.rfL + 200; leftR = R.rfR; }
		const int leftBottom = R.imgY + img_h + (rf ? 1 : 0);
		R.colX = leftR + g;
		const int tabW = has[1] ? box[1].Width() : 0, tabH = has[1] ? box[1].Height() : 0;
		R.pos[1] = CPoint(R.colX, has[1] ? box[1].top : 0);
		const int colR = R.colX + tabW;
		R.cw = (std::max)(colR, leftR) + g;
		// области: L — под изображением, Rr — под вкладками; укладка «полками»
		struct Reg { int x0, x1, y, rowX, rowH; } reg[2] = {
			{ g, leftR, leftBottom + g, g, 0 },
			{ R.colX, (std::max)(colR, R.colX + 1), R.pos[1].y + tabH + g, R.colX, 0 } };
		int bottom = (std::max)(leftBottom, (int)R.pos[1].y + tabH);
		auto place = [&](int w, int h, int order0, CPoint& at, int* gotW) -> bool
		{
			for (int o = 0; o < 2; o++)
			{
				Reg& rg = reg[o == 0 ? order0 : 1 - order0];
				int ww = gotW ? (std::max)(w, statusMinW) : w;
				if (rg.rowX + ww <= rg.x1 && rg.y + h <= limitH)
				{ at = CPoint(rg.rowX, rg.y); if (gotW) *gotW = rg.x1 - rg.rowX; }
				else if (rg.x0 + ww <= rg.x1 && rg.y + rg.rowH + (rg.rowH ? g : 0) + h <= limitH && rg.rowH > 0)
				{ rg.y += rg.rowH + g; rg.rowX = rg.x0; rg.rowH = 0; at = CPoint(rg.rowX, rg.y); if (gotW) *gotW = rg.x1 - rg.rowX; }
				else continue;
				int usedW = gotW ? *gotW : w;
				rg.rowX += usedW + g; rg.rowH = (std::max)(rg.rowH, h);
				bottom = (std::max)(bottom, (int)at.y + h);
				return true;
			}
			return false;
		};
		if (has[3] && !place(box[3].Width(), box[3].Height(), 1, R.pos[3], nullptr)) R.placed = false;   // Cine: под вкладками
		if (has[2] && !place(box[2].Width(), box[2].Height(), 0, R.pos[2], nullptr)) R.placed = false;   // Scan Mode: под изображением
		if (rf && has[4] && !place(box[4].Width(), box[4].Height(), 0, R.pos[4], nullptr)) R.placed = false;
		CPoint sp; int sw = 0;
		if (place(0, statusH, 0, sp, &sw)) R.status = CRect(sp.x, sp.y, sp.x + sw, sp.y + statusH);
		else R.placed = false;
		R.ch = bottom + g;
		R.fits = R.placed && R.cw <= maxCW && R.ch <= maxCH;
		return R;
	};

	Res R;
	std::wstring why;
	if (wantRf) { R = tryLayout(true, maxCH); if (!R.fits) why = L"график RF скрыт: не помещается на экран"; }
	else why = L"график RF скрыт: [view] show_rf_graph=0";
	if (!wantRf || !R.fits) R = tryLayout(false, maxCH);
	if (!R.placed) R = tryLayout(R.rf, INT_MAX / 4);   // по высоте не влезает — без ограничения (окно больше экрана)
	m_rf_graph_shown = R.rf;
	m_layout_note = R.rf ? L"" : why;
	img_y = R.imgY;
	if (R.rf) { rf_left_px = R.rfL; rf_right_px = R.rfR; }
	m_status_rc = R.status;
	// C:\rx 25.11: место маленькой картинки Usgfw2 (native=tiny) — внизу левой колонки, ниже строк статуса
	{
		int ty = (std::max)((int)R.status.bottom + g / 2, R.ch - g - 45);
		if (ty + 45 + g > R.ch) R.ch = ty + 45 + g;
		m_tiny_rc = CRect(img_x + img_w - 64, ty, img_x + img_w, ty + 45);
	}

	// перенос блоков
	for (auto& it : items)
	{
		CRect r = it.r;
		if (it.grp >= 1 && it.grp <= 4 && has[it.grp])
		{
			if (it.grp == 4 && !R.rf) { ::ShowWindow(it.h, SW_HIDE); continue; }
			r.OffsetRect(R.pos[it.grp].x - box[it.grp].left, R.pos[it.grp].y - box[it.grp].top);
		}
		if (r != it.r)
			::SetWindowPos(it.h, NULL, r.left, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	// размер и положение окна
	CRect wr(0, 0, R.cw, R.ch);
	::AdjustWindowRectEx(&wr, (DWORD)GetStyle(), FALSE, (DWORD)GetExStyle());
	SetWindowPos(NULL, 0, 0, wr.Width(), wr.Height(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	CRect win; GetWindowRect(&win);
	int nx = win.left, ny = win.top;
	if (win.right > work.right) nx = (std::max)((int)work.left, (int)(work.right - win.Width()));
	if (win.bottom > work.bottom) ny = (std::max)((int)work.top, (int)(work.bottom - win.Height()));
	if (nx < work.left) nx = work.left;
	if (ny < work.top) ny = work.top;
	if (nx != win.left || ny != win.top)
		SetWindowPos(NULL, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	GetWindowRect(&win);

	ScLog(L"Раскладка: DLU-границы rightX=%d bottomY=%d topY=%d зазор=%d; низ подписей=%d; рабочая область %d,%d..%d,%d -> клиент не больше %dx%d",
		rightX, bottomY, topY, g, labelsBottom, work.left, work.top, work.right, work.bottom, maxCW, maxCH);
	ScLog(L"Раскладка: изображение %d,%d %dx%d (1:1, не масштабируется); график RF %s; вкладки x=%d; Cine %d,%d; Scan Mode %d,%d; строки статуса %d,%d %dx%d; клиент %dx%d",
		img_x, img_y, img_w, img_h, R.rf ? L"справа от изображения" : (L"СКРЫТ (" + why + L")").c_str(),
		R.colX, R.pos[3].x, R.pos[3].y, R.pos[2].x, R.pos[2].y, R.status.left, R.status.top, R.status.Width(), R.status.Height(), R.cw, R.ch);
	ScLog(L"Раскладка: окно %d,%d %dx%d%s", win.left, win.top, win.Width(), win.Height(),
		(win.Width() > work.Width() || win.Height() > work.Height()) ? L"  ОКНО БОЛЬШЕ ЭКРАНА" : L" — помещается в рабочую область");
	for (HWND h = ::GetWindow(CDialog::m_hWnd, GW_CHILD); h != NULL; h = ::GetWindow(h, GW_HWNDNEXT))
	{
		CRect r; ::GetWindowRect(h, &r); ScreenToClient(&r);
		wchar_t txt[64] = L""; ::GetWindowTextW(h, txt, 63);
		ScLog(L"  id=%5d %4d,%4d %4dx%-4d %s '%s'", ::GetDlgCtrlID(h), r.left, r.top, r.Width(), r.Height(),
			(::GetWindowLong(h, GWL_STYLE) & WS_VISIBLE) ? L"   " : L"скр", txt);
	}
}

// dialog initialization
BOOL CsampleDlg::OnInitDialog()
{
	CDialog::OnInitDialog();

	ShowWaitCursor();

	// Set the icon for this dialog.  The framework does this automatically
	// when the application's main window is not a dialog
	SetIcon(m_hIcon, TRUE);			// Set big icon
	SetIcon(m_hIcon, FALSE);		// Set small icon

	CString str;
	str = APP_NAME;
	str += " ";
	str += APP_VERSION;
	str += " ";
	str += APP_BITS;
	str += "    Loading... Please wait...";
	SetWindowText(ScStudioTitle(L"загрузка… (на базе " + str + L")"));


	InitializeCriticalSection(&paint_cs);
	InitializeCriticalSection(&paint_rf_data_cs);
	paint_hdc = NULL;
	paint_hbmp = NULL;
	img_x = 20;
	img_y = 40;
	// C:\rx: размер окна изображения из sc_interp.ini [view] (по умолчанию 640x640; было 512x512)
	{
		wchar_t dir[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, dir);
		m_sc_ini = std::wstring(dir) + L"\\sc_interp.ini";
		ScAciCompat::MigrateIni(m_sc_ini, m_ini_migrate_note);	// 17.12: old names [edan] / [edan_fa] / edan_raster (before any ini read; logged below)
		ScIni::Start(m_sc_ini);		// 15.12d: deferred ini writing (worker thread)
		img_w = (std::min)((std::max)((int)GetPrivateProfileIntW(L"view", L"img_w", 640, m_sc_ini.c_str()), 128), 2048);
		img_h = (std::min)((std::max)((int)GetPrivateProfileIntW(L"view", L"img_h", 640, m_sc_ini.c_str()), 128), 2048);
		m_sc_enabled = GetPrivateProfileIntW(L"sc", L"enable", 1, m_sc_ini.c_str()) != 0;
		m_sc_layout = GetPrivateProfileIntW(L"view", L"layout", 1, m_sc_ini.c_str()) != 0;

		ScLogInit(std::wstring(dir) + L"\\sc_interp.log");
		ScLog(L"[LOG] %s", ScLogRotateNote().c_str());     // 16.12: the previous log is kept in the logs folder
		if (!m_ini_migrate_note.empty()) ScLog(L"[INI] names before 17.12 (ACI rename): %s", m_ini_migrate_note.c_str());   // 17.12: once, shown in the title by ScAciTick
		extern int g_sc_dpi_requested; extern HRESULT g_sc_dpi_hr;
		int aw = ScDpiAwareness();
		CRect du(4, 8, 0, 0); MapDialogRect(&du);
		CRect wr; GetWindowRect(&wr);
		ScLog(L"Старт. Папка: %s; ini %s: %s", dir, m_sc_ini.c_str(), GetFileAttributesW(m_sc_ini.c_str()) != INVALID_FILE_ATTRIBUTES ? L"есть" : L"НЕТ (берутся умолчания)");
		ScLog(L"ini: [sc] enable=%d; [view] dpi_aware=%d layout=%d img_w=%d img_h=%d", (int)m_sc_enabled, g_sc_dpi_requested, (int)m_sc_layout, img_w, img_h);
		ScLog(L"DPI: SetProcessDpiAwareness hr=0x%08X (S_FALSE=не вызывали); фактически awareness=%d (0 unaware, 1 system, 2 per-monitor); GetDpiForWindow=%u; GetDpiForSystem=%u",
			(unsigned)g_sc_dpi_hr, aw, ScDpiForWindow(CDialog::m_hWnd), ScDpiForSystem());
		ScLog(L"Диалог: 4x8 DLU = %dx%d px; окно %d,%d %dx%d", du.left, du.top, wr.left, wr.top, wr.Width(), wr.Height());
	}
	m_refCount = 0;
	usg_wnd = NULL;
	usgfw2 = NULL;
	data_view = NULL;
	probe = NULL;
	mixer_control = NULL;
	image_properties_b = NULL;
	scan_line_properties_b = NULL;
	m_pUsgWindowRF = NULL;
	m_pUsgDataSourceRF = NULL;
	m_pUsgQualProp = NULL;
	m_pUsgCine = NULL;
	m_pUsgCineB = NULL;
	m_pUsgCineRF = NULL;
	m_pUsgCineSink = NULL;
	sample_grabber_filter = NULL;
	m_sample_grabber_plugin = NULL;
	m_sample_grabber_callback = NULL;
	m_usg_device_change_cpnt = NULL;
	m_usg_device_change_cpnt_cookie = 0;
	m_plugin = NULL;
	scp = NULL;
	m_scan_converter_callback = NULL;

	using_regs_line_mode = false;
	wideview_is_supported = false;
	compound_is_supported = false;
	scan_type_ctrl = NULL;
	depth_ctrl = NULL;
	b_icontrast_ctrl = NULL;
	b_gain_ctrl = NULL;
	tgc_ctrl = NULL;
	b_power_ctrl = NULL;
	b_frequency_ctrl = NULL;
	b_view_area_ctrl = NULL;
	b_dynamic_range_ctrl = NULL;
	b_lines_density_ctrl = NULL;
	b_focus_ctrl = NULL;
	b_image_orientation_ctrl = NULL;
	b_steering_angle_ctrl = NULL;
	wideview_angle_ctrl = NULL;
	compound_angle_ctrl = NULL;
	compound_frames_ctrl = NULL;
	compound_frames_enabled = false;
	sampling_rate_ctrl = NULL;
	ch_tx_pulses_ctrl = NULL;
	ch_b_frames_to_channel_ctrl = NULL;
	ch_afe_ctrl = NULL;
	ch_agc_ctrl = NULL;
	ch_arbitrary_beams_ctrl = NULL;
	ch_transmit_delays_ctrl = NULL;
	ch_active_channels_ctrl = NULL;
	cd_doppler_window_ctrl = NULL;
	cd_lines_density_ctrl = NULL;
	pUsgStreamEnableCD = NULL;
	pUsgStreamEnableB = NULL;
	scan_line_properties_cd = NULL;
	image_properties_cd = NULL;
	cd_doppler_prf_ctrl = NULL;
	cd_doppler_packet_size_ctrl = NULL;
	cd_frequency_ctrl = NULL;
	cd_gain_ctrl = NULL;
	m_pUsgCineCDRF = NULL;
	sample_grabber_filterCD = NULL;
	m_sample_grabber_pluginCD = NULL;
	m_sample_grabber_callbackCD = NULL;
	m_pUsgCineRFBCDPW = NULL;
	cd_steering_angle_ctrl = NULL;
	m_pUsgDataSourceCDRF = NULL;
	pw_line_ctrl = NULL;
	pw_sample_volume_ctrl = NULL;
	pw_doppler_prf_ctrl = NULL;
	pw_gain_ctrl = NULL;
	pw_frequency_ctrl = NULL;
	pw_steering_angle_ctrl = NULL;
	m_pUsgCinePWRF = NULL;
	pUsgStreamEnablePW = NULL;
	usg_control_change_cpnt = NULL;
	usg_control_change_cpnt_cookie = 0;
	ch_data_file_handle = NULL;
	rf_data_source_point_id = 4;
	m_nLineIndex = 0;
	m_nLineIndexCD = 0;
	m_nPacketIndexCD = 0;
	rf_data_i_arr = NULL;
	rf_data_q_arr = NULL;
	rf_data_i_len = 0;
	rf_data_file_handle = NULL;
	rf_data_file_name = L"";

	rf_data_q_len = 0;
	rf_data_i_scale = 1;
	rf_data_q_scale = 1;
	rf_data_i_scale2 = 1;
	rf_data_q_scale2 = 1;

	// add items to tab control
	TCITEM tcItem;
	tcItem.mask = TCIF_TEXT;
	tcItem.pszText = _T("B Controls");
	m_main_tab_ctrl.InsertItem(0, &tcItem);
	tcItem.pszText = _T("RF Controls");
	m_main_tab_ctrl.InsertItem(1, &tcItem);
	tcItem.pszText = _T("CD RF Controls");
	m_main_tab_ctrl.InsertItem(2, &tcItem);
	tcItem.pszText = _T("PW RF Controls");
	m_main_tab_ctrl.InsertItem(3, &tcItem);
	tcItem.pszText = _T("Channel RF Data");
	m_main_tab_ctrl.InsertItem(4, &tcItem);
	tcItem.pszText = _T("Data Recording");
	m_main_tab_ctrl.InsertItem(5, &tcItem);
	//tcItem.pszText = _T("L1 + L2");
	//m_main_tab_ctrl.InsertItem(4, &tcItem);
	tcItem.pszText = _T("Settings");
	m_main_tab_ctrl.InsertItem(6, &tcItem);
	tcItem.pszText = _T("About");
	m_main_tab_ctrl.InsertItem(7, &tcItem);

	// create tab pages
	m_b_controls = new CBControls();
	m_b_controls->Create(IDD_B_CONTROLS, &m_main_tab_ctrl);

	m_channel_rf_controls = new CChannelRFControls();
	m_channel_rf_controls->Create(IDD_CHANNEL_RF_CONTROLS, &m_main_tab_ctrl);

	m_l1l2_controls = new CL1L2Controls();
	m_l1l2_controls->Create(IDD_L1L2_CONTROLS, NULL); // &m_main_tab_ctrl

	m_recording_controls = new CRecordingControls();
	m_recording_controls->Create(IDD_RECORDING_CONTROLS, &m_main_tab_ctrl);

	m_rf_controls = new CRFControls();
	m_rf_controls->Create(IDD_RF_CONTROLS, &m_main_tab_ctrl);

	m_cdrf_controls = new CCDRFControls();
	m_cdrf_controls->Create(IDD_CDRF_CONTROLS, &m_main_tab_ctrl);

	m_pwrf_controls = new CPWRFControls();
	m_pwrf_controls->Create(IDD_PWRF_CONTROLS, &m_main_tab_ctrl);

	m_settings_controls = new CSettingsControls();
	m_settings_controls->Create(IDD_SETTINGS_CONTROLS, &m_main_tab_ctrl);

	m_about_tab = new CAbout();
	m_about_tab->Create(IDD_ABOUT, &m_main_tab_ctrl);

	// set position of tab pages
	CRect rcItem;
	CRect rcPage;
	m_main_tab_ctrl.GetItemRect(0, &rcItem);
	m_main_tab_ctrl.GetWindowRect(&rcPage);
	m_main_tab_ctrl.AdjustRect(FALSE, &rcPage);
	int x, y, w, h;
	x = rcItem.left;
	y = rcItem.bottom + 1;
	w = rcPage.Width() + 2;
	h = rcPage.Height() + 2;

	m_b_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_channel_rf_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_l1l2_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_recording_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_rf_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_cdrf_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_pwrf_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_settings_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_about_tab->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);

	// show first tab page and hide others
	m_b_controls->ShowWindow(SW_SHOW);
	m_channel_rf_controls->ShowWindow(SW_HIDE);
	m_recording_controls->ShowWindow(SW_HIDE);
	m_l1l2_controls->ShowWindow(SW_HIDE);
	m_rf_controls->ShowWindow(SW_HIDE);
	m_cdrf_controls->ShowWindow(SW_HIDE);
	m_pwrf_controls->ShowWindow(SW_HIDE);
	m_settings_controls->ShowWindow(SW_HIDE);
	m_about_tab->ShowWindow(SW_HIDE);

	if (m_sc_layout)
		ScApplyLayout();	// C:\rx: раскладка под img_w x img_h
	else
		ScLog(L"Раскладка выключена ([view] layout=0): img %d,%d %dx%d, RF %d..%d — как в оригинале", img_x, img_y, img_w, img_h, rf_left_px, rf_right_px);

	// C:\rx: постоянные строки статуса (TASK_rfdc_postproc_off.md шаг 2, TASK_rfdc_titles.md п.2, TASK_rfdc_plan_mode.md п.9):
	// «Постобработка: …», «Плотность: … Глубина: … Лучей: …», «План: …» (+ «график RF скрыт: …»).
	// layout=1: место выбрано в ScApplyLayout (m_status_rc, окно уже нужного размера); layout=0 — внизу, окно удлиняется.
	{
		CRect cr; GetClientRect(&cr);
		CRect du(0, 0, 4, 12); MapDialogRect(&du);       // высота строки ~12 DLU
		int lh = du.bottom, pad = du.right;
		CRect sr = m_status_rc;
		if (sr.IsRectEmpty())
		{
			CRect wr; GetWindowRect(&wr);
			SetWindowPos(NULL, 0, 0, wr.Width(), wr.Height() + 5 * lh + pad, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
			sr = CRect(pad * 2, cr.bottom + pad / 2, cr.right - pad * 2, cr.bottom + pad / 2 + 5 * lh);
		}
		m_lblPostproc.Create(L"Постобработка: ещё не прочитано (сканирование не запущено)",
			WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_NOPREFIX,
			CRect(sr.left, sr.top, sr.right, sr.top + lh), this);
		m_lblPostproc.SetFont(GetFont());
		m_lblInfo.Create(L"Плотность: ?   Глубина: ?   Лучей: ?   Точек: ?   Несовпадений размера: ?",
			WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_NOPREFIX,
			CRect(sr.left, sr.top + lh, sr.right, sr.top + 2 * lh), this);
		m_lblInfo.SetFont(GetFont());
		m_lblPlan.Create(L"План: нет",
			WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_NOPREFIX,
			CRect(sr.left, sr.top + 2 * lh, sr.right, sr.top + 3 * lh), this);
		m_lblPlan.SetFont(GetFont());
		m_lblPerf.Create(L"Замер: ждём кадры (обновление раз в 2 с)",
			WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_NOPREFIX,
			CRect(sr.left, sr.top + 3 * lh, sr.right, sr.top + 4 * lh), this);
		m_lblPerf.SetFont(GetFont());
		// 24.12c (TASK_artus_studio_fa_single.md, item 7): 5th line - messages of the program (instead of the large text on the image)
		m_lblMsg.Create(L"", WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_NOPREFIX | SS_ENDELLIPSIS,
			CRect(sr.left, sr.top + 4 * lh, sr.right, sr.top + 5 * lh), this);
		m_lblMsg.SetFont(GetFont());
		::SetTimer(CDialog::m_hWnd, 0x5C09, 1000, &CsampleDlg::ScInfoTimerProc);	// обновление раз в секунду
		int force = GetPrivateProfileIntW(L"postproc", L"force_off", 1, m_sc_ini.c_str());
		ScLog(L"ini: [postproc] force_off=%d; строки статуса: %d,%d %dx%d (строка %d px)", force, sr.left, sr.top, sr.Width(), 4 * lh, lh);
	}
	// C:\rx 25.11: режим плана — папки и таймер (TASK_rfdc_plan_mode.md, исполнение п.1)
	{
		wchar_t pd[MAX_PATH] = L"";
		GetPrivateProfileStringW(L"plan", L"dir", L"C:\\rx\\plans", pd, MAX_PATH, m_sc_ini.c_str());
		m_plan_root = pd;
		CreateDirectoryW(m_plan_root.c_str(), NULL);
		for (const wchar_t* sub : { L"inbox", L"running", L"done", L"failed", L"rejected" })
			CreateDirectoryW(PlanDir(sub).c_str(), NULL);
		ScLog(L"[PLAN] папка планов %s (inbox, running, done, failed, rejected); [plan] auto_run=%d",
			m_plan_root.c_str(), (int)GetPrivateProfileIntW(L"plan", L"auto_run", 0, m_sc_ini.c_str()));
		::SetTimer(CDialog::m_hWnd, 0x5C0A, 200, &CsampleDlg::ScPlanTimerProc);
		PlanUpdateStatus();
	}
	// C:\rx 25.11: вывод ScInterp в главном окне (TASK_rfdc_own_display.md п.1): дочернее окно на месте картинки Usgfw2
	{
		m_own_on = GetPrivateProfileIntW(L"display", L"own", 0, m_sc_ini.c_str()) != 0;
		wchar_t nv[16] = L"";
		GetPrivateProfileStringW(L"display", L"native", L"full", nv, 16, m_sc_ini.c_str());
		m_own_tiny = _wcsicmp(nv, L"tiny") == 0;
		m_own.SetMaxFps(GetPrivateProfileIntW(L"display", L"max_fps", 60, m_sc_ini.c_str()));
		{	// 24.12 (TASK_artus_studio_speed2.md, 2.3): output of the image window - gdi (default) | d3d11
			wchar_t rn[16] = L"";
			GetPrivateProfileStringW(L"display", L"renderer", L"gdi", rn, 16, m_sc_ini.c_str());
			const bool d3 = _wcsicmp(rn, L"d3d11") == 0;
			if (!d3 && _wcsicmp(rn, L"gdi") != 0) ScLog(L"ERROR in ini [display]: renderer=%s (gdi | d3d11) - gdi used", rn);
			// 24.12c (TASK_artus_studio_fa_single.md, item 8): checks only - ini [test] d3d_warp=1 (software adapter WARP),
			// d3d_lose_after=N (Present number N reports DXGI_ERROR_DEVICE_REMOVED: the program must go to GDI with a message)
			const int warp = (int)GetPrivateProfileIntW(L"test", L"d3d_warp", 0, m_sc_ini.c_str());
			const int lose = (int)GetPrivateProfileIntW(L"test", L"d3d_lose_after", 0, m_sc_ini.c_str());
			ScD3DOut::TestSet(warp != 0, lose);
			if (warp || lose) ScLog(L"[TEST] ini [test] d3d_warp=%d d3d_lose_after=%d (checks only)", warp, lose);
			m_own.SetRenderer(d3 ? 1 : 0);
			ScLog(L"ini: [display] renderer=%s", d3 ? L"d3d11" : L"gdi");
		}
		if (m_tiny_rc.IsRectEmpty()) m_tiny_rc = CRect(img_x, img_y, img_x + 64, img_y + 45);   // layout=0: под окном ScInterp
		SYSTEM_INFO si; GetSystemInfo(&si); m_cpu_cores = (std::max)(1, (int)si.dwNumberOfProcessors);
		BOOL ok = m_own.CreateDisplay(this, CRect(img_x, img_y, img_x + img_w, img_y + img_h));
		ScLog(L"ini: [display] own=%d native=%s max_fps=%d; окно вывода ScInterp %d,%d %dx%d (создано: %d); маленькая картинка Usgfw2 %d,%d %dx%d; логических процессоров %d",
			(int)m_own_on, m_own_tiny ? L"tiny" : L"full", m_own.MaxFps(), img_x, img_y, img_w, img_h, (int)ok,
			m_tiny_rc.left, m_tiny_rc.top, m_tiny_rc.Width(), m_tiny_rc.Height(), m_cpu_cores);
		ScOwnApply(L"старт");
		// BUGS п.1/п.3: сторож главного потока — при зависании > 3 с пишет hang_*.txt и hang_*.dmp рядом с sc_interp.log
		{
			wchar_t wdir[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, wdir);
			ScWdStart(wdir, [this]() { return m_own.ProbeLocks() + m_rec.ProbeLocks() + (ScLogLockBusy() ? L"  лог: g_logLock ЗАНЯТ\r\n" : L"  лог: g_logLock свободен\r\n"); });
			ScLog(L"Сторож главного потока запущен: при зависании > 3 с — hang_*.txt и hang_*.dmp в %s", wdir);
		}
		// ArtUs Studio шаг 2: FA — параметры из ini, вкладка «Frame Averaging» рядом с B Controls, связь с записью входа
		ScFaLoadIni(L"старт");
		m_own.SetRecTap(&m_rec);
		TCITEM ti; ti.mask = TCIF_TEXT; ti.pszText = (LPWSTR)L"Frame Averaging";
		m_main_tab_ctrl.InsertItem(1, &ti);
		CRect pr; m_b_controls->GetWindowRect(&pr); m_main_tab_ctrl.ScreenToClient(&pr);
		m_fa_page.CreatePage(&m_main_tab_ctrl, this, pr, GetFont());
		m_fa_page.ShowWindow(SW_HIDE);
		ScFaApply(L"старт", NULL);
		// ACI-цепочка (11.12): вкладка «ACI» третьей (индекс 2), параметры из ini [aci]
		ScAciLoadIni(L"startup");
		ScLccLoadIni(L"startup");		// 15.12: [lcc]
		ScAciFaLoadIni(L"startup");	// 15.12b: [aci_fa]
		ScCompLoadIni(L"startup");	// 18.12: [compound]
		TCITEM te; te.mask = TCIF_TEXT; te.pszText = (LPWSTR)L"ACI";
		m_main_tab_ctrl.InsertItem(2, &te);
		m_aci_page.CreatePage(&m_main_tab_ctrl, this, pr, GetFont());
		m_aci_page.ShowWindow(SW_HIDE);
		{	// 22.12d (TASK_artus_studio_compound_panel.md): tab "Compound" right after ACI (index 3); the compound controls moved there
			TCITEM tc; tc.mask = TCIF_TEXT; tc.pszText = (LPWSTR)L"Compound";
			m_main_tab_ctrl.InsertItem(3, &tc);
			m_comp_page.CreatePage(&m_main_tab_ctrl, this, pr, GetFont());
			m_comp_page.ShowWindow(SW_HIDE);
			ScCompPageSync();
		}
		ScCalInit();		// 18.12: Calibration tab (last tab; ini [calib], active.json) - before the profile choice
		ScKeyHookInstall();	// 18.12c: F keys from every element of the main window
		ScAciSelectCalib(L"startup", true);
		{
			const bool want = m_aci_on;
			m_aci_on = false;
			ScAciApply(L"startup", NULL);
			ScAciFaApply(L"startup", false);	// 15.12b
			ScCompApply(L"startup", NULL, false);	// 18.12
			ScViewLoadIni();
			if (want) ScAciSetOn(true, L"startup (ini [aci] enabled=1)");
		}
	}

	CheckDlgButton(IDC_RADIO_B_STANDARD, BST_CHECKED);
	CheckDlgButton(IDC_SCAN_MODE_B, BST_CHECKED);


	check_for_stop = false;
	do_stop = false;
	record_single_frame = false;
	record_n_frames = false;
	recorded_n_frames = 0;

	SelectorSetClientWnd(this);
	SelectorAddSlider(IDC_FRAME_SLIDER, 1, 0);
	SelectorAddCheckbox(IDC_FREEZE_AFTER_SCANNING_CHECK);
	SelectorAddTwoButtonCtrl(IDC_I_SCALE_PREV_BUTTON, IDC_I_SCALE_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_Q_SCALE_PREV_BUTTON, IDC_Q_SCALE_NEXT_BUTTON);
	SelectorAddCheckbox(IDC_AUTOFIT_CHECK);
	SelectorAddTwoButtonCtrl(IDC_DISPLAY_RANGE_PREV_BUTTON, IDC_DISPLAY_RANGE_NEXT_BUTTON);
	SelectorAttachToControls();

	QueryPerformanceCounter(&fps_time);
	return TRUE;  // return TRUE  unless you set the focus to a control
}

void CsampleDlg::OnSelchangeTabcontrol(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;

	int idx = m_main_tab_ctrl.GetCurSel();
	// ArtUs Studio шаг 2: вкладка «Frame Averaging» вставлена второй (индекс 1); 11.12: «ACI» — третьей (индекс 2); остальные сдвинуты на 2
	const bool faTab = (idx == 1);
	const bool aciTab = m_aci_page.GetSafeHwnd() && (idx == 2);
	const bool compTab = m_comp_page.GetSafeHwnd() && (idx == 3);		// 22.12d: Compound - right after ACI
	const bool calTab = m_cal_page.GetSafeHwnd() && idx == m_cal_tab_idx;		// 18.12: Calibration - the last tab
	if (m_cal_page.GetSafeHwnd())
	{
		HWND hf = ::GetFocus();
		if (!calTab && hf && (hf == m_cal_page.GetSafeHwnd() || ::IsChild(m_cal_page.GetSafeHwnd(), hf))) m_main_tab_ctrl.SetFocus();
		m_cal_page.ShowWindow(calTab ? SW_SHOW : SW_HIDE);
	}
	if (m_fa_page.GetSafeHwnd())
	{
		// BUGS п.3: фокус не должен оставаться в скрытой вкладке
		HWND hf = ::GetFocus();
		if (!faTab && hf && (hf == m_fa_page.GetSafeHwnd() || ::IsChild(m_fa_page.GetSafeHwnd(), hf))) m_main_tab_ctrl.SetFocus();
		m_fa_page.ShowWindow(faTab ? SW_SHOW : SW_HIDE);
	}
	if (m_aci_page.GetSafeHwnd())
	{
		HWND hf = ::GetFocus();
		if (!aciTab && hf && (hf == m_aci_page.GetSafeHwnd() || ::IsChild(m_aci_page.GetSafeHwnd(), hf))) m_main_tab_ctrl.SetFocus();
		m_aci_page.ShowWindow(aciTab ? SW_SHOW : SW_HIDE);
	}
	if (m_comp_page.GetSafeHwnd())
	{
		HWND hf = ::GetFocus();
		if (!compTab && hf && (hf == m_comp_page.GetSafeHwnd() || ::IsChild(m_comp_page.GetSafeHwnd(), hf))) m_main_tab_ctrl.SetFocus();
		m_comp_page.ShowWindow(compTab ? SW_SHOW : SW_HIDE);
	}
	if (faTab || aciTab || compTab || calTab) idx = -1;
	else if (idx > 1) idx -= (m_aci_page.GetSafeHwnd() ? 2 : 1) + (m_comp_page.GetSafeHwnd() ? 1 : 0);

	if (idx == 0)
		m_b_controls->ShowWindow(SW_SHOW);
	if (idx == 1)
		m_rf_controls->ShowWindow(SW_SHOW);
	if (idx == 2)
		m_cdrf_controls->ShowWindow(SW_SHOW);
	if (idx == 3)
		m_pwrf_controls->ShowWindow(SW_SHOW);
	if (idx == 4)
		m_channel_rf_controls->ShowWindow(SW_SHOW);
	if (idx == 5)
		m_recording_controls->ShowWindow(SW_SHOW);
	//if (idx == 4)
	//	m_l1l2_controls->ShowWindow(SW_SHOW);
	if (idx == 6)
	{
		m_settings_controls->ShowWindow(SW_SHOW);
		m_settings_controls->UpdateGui();
	}
	if (idx == 7)
		m_about_tab->ShowWindow(SW_SHOW);


	if (idx != 0)
		m_b_controls->ShowWindow(SW_HIDE);
	if (idx != 1)
		m_rf_controls->ShowWindow(SW_HIDE);
	if (idx != 2)
		m_cdrf_controls->ShowWindow(SW_HIDE);
	if (idx != 3)
		m_pwrf_controls->ShowWindow(SW_HIDE);
	if (idx != 4)
		m_channel_rf_controls->ShowWindow(SW_HIDE);
	if (idx != 5)
		m_recording_controls->ShowWindow(SW_HIDE);
	//if (idx != 4)
		//m_l1l2_controls->ShowWindow(SW_HIDE);
	if (idx != 6)
		m_settings_controls->ShowWindow(SW_HIDE);
	if (idx != 7)
		m_about_tab->ShowWindow(SW_HIDE);

}

void CsampleDlg::ShowWaitCursor()
{
	SetCursor(AfxGetApp()->LoadStandardCursor(IDC_WAIT));
}

void CsampleDlg::ShowNormalCursor()
{
	SetCursor(AfxGetApp()->LoadStandardCursor(IDC_ARROW));
}

BOOL Is64BitWindows()
{
#if defined(_WIN64)
	return TRUE;  // 64-bit programs run only on Win64
#elif defined(_WIN32)
	// 32-bit programs run on both 32-bit and 64-bit Windows
	// so must sniff
	BOOL f64 = FALSE;
	return IsWow64Process(GetCurrentProcess(), &f64) && f64;
#else
	return FALSE; // Win64 does not support Win16
#endif
}

// If you add a minimize button to your dialog, you will need the code below
// to draw the icon.  For MFC applications using the document/view model,
// this is automatically done for you by the framework.

void CsampleDlg::OnPaint()
{
	if (IsIconic())
	{
		CPaintDC dc(this); // device context for painting

		SendMessage(WM_ICONERASEBKGND, reinterpret_cast<WPARAM>(dc.GetSafeHdc()), 0);

		// Center icon in client rectangle
		int cxIcon = GetSystemMetrics(SM_CXICON);
		int cyIcon = GetSystemMetrics(SM_CYICON);
		CRect rect;
		GetClientRect(&rect);
		int x = (rect.Width() - cxIcon + 1) / 2;
		int y = (rect.Height() - cyIcon + 1) / 2;

		// Draw the icon
		dc.DrawIcon(x, y, m_hIcon);
	}
	else
	{
		CDialog::OnPaint();

		if (first_painted == false)
		{
			first_painted = true;

			ShowWaitCursor();

			CreateUsgControls();
			OptionsLoad();
			if (m_pUsgCineSink != NULL)
			{

				if (cine_size_mb > 0)
				{
					if (cine_size_mb > MAX_CINE_BUFFER_SIZE_MB)
						cine_size_mb = MAX_CINE_BUFFER_SIZE_MB;
					LONG64 cine_size_b = (LONG64)cine_size_mb * 1024 * 1024;
					m_pUsgCineSink->SetBufferSize(cine_size_b);
				}
				else
					cine_size_mb = GetCurrentCineSizeMB();
			}
			InitializeHid();
			LoadUsgValues(GetSettingsFn(), false);
			InitializeUserInterfaceControls();
			EnableDisableUserInterfaceControls();
			UpdateBitmap();

			ShowNormalCursor();

			CString str;
			str = APP_NAME;
			str += " ";
			str += APP_VERSION;
			str += " ";
			str += APP_BITS;
#ifndef _WIN64
			if (Is64BitWindows())
				str += " running on 64-bit Windows";
#endif
			SetWindowText(ScStudioTitle(L"на базе " + str));
		}

		if (mixer_control != NULL)
		{
			if (usg_wnd != NULL)
			{
				HDC hdc;
				hdc = ::GetDC(usg_wnd);
				// repaint ultrasound (important if we are in freeze)
				mixer_control->Repaint((LONG)usg_wnd, (LONG)hdc);
				::ReleaseDC(usg_wnd, hdc);
			}
		}

		// paint RF data (I, Q) near ultrasound
		PaintRFData();

		CClientDC dc(this);
		SelectorOnPaint(dc);
	}
}

// The system calls this function to obtain the cursor to display while the user drags
// the minimized window.
HCURSOR CsampleDlg::OnQueryDragIcon()
{
	return static_cast<HCURSOR>(m_hIcon);
}

// load scanning parameters from file and set to controls
void CsampleDlg::LoadUsgValues(CString fn, bool show_error_messages)
{
	if (data_view == NULL)
		return;

	const int BUF_SIZE = 64;
	TCHAR buf[BUF_SIZE];
	CString section = L"Default";

	CString str;
	LONG val;
	LONG tmp_probe_code = 0;
	LONG tmp_beamformer_code = 0;

	if (probe != NULL)
	{
		probe->get_Code(&tmp_probe_code);

		IUnknown* tmp_obj = NULL;
		probe->get_Beamformer(&tmp_obj);
		if (tmp_obj != NULL)
		{
			IBeamformer* tmp_beamformer = NULL;
			HRESULT hr = S_OK;
			hr = tmp_obj->QueryInterface(IID_IBeamformer, (void**)&tmp_beamformer);
			tmp_obj->Release();
			if ((hr != S_OK) || (tmp_beamformer == NULL))
				tmp_beamformer = NULL;
			if (tmp_beamformer != NULL)
				tmp_beamformer->get_Code(&tmp_beamformer_code);
			SAFE_RELEASE(tmp_beamformer);
		}
	}

	CString err_msg = L"";
	bool tmp_err = false;
	if (GetPrivateProfileString(section, L"beamformer_code", L"", buf, BUF_SIZE, fn) > 0)
	{
		val = _wtoi(buf);
		if (tmp_beamformer_code != val)
		{
			tmp_err = true;
			err_msg += L"Settings were saved for different beamformer.\r\n";
		}
	}

	if (GetPrivateProfileString(section, L"probe_code", L"", buf, BUF_SIZE, fn) > 0)
	{
		val = _wtoi(buf);
		if (tmp_probe_code != val)
		{
			tmp_err = true;
			err_msg += L"Settings were saved for different probe.\r\n";
		}
	}

	if (show_error_messages && tmp_err)
	{
		err_msg += L"Apply anyway?";
		int tmp_ret;
		tmp_ret = MessageBox(err_msg, L"Warning", MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
		if (tmp_ret != IDYES)
			return;
	}

	if (scan_type_ctrl != NULL)
	{
		val = SCAN_TYPE_NORMAL;
		if (GetPrivateProfileString(section, L"scan_type", L"", buf, BUF_SIZE, fn) > 0)
			val = _wtoi(buf);
		scan_type_ctrl->put_Current(val);
	}

	if (depth_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"depth", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			depth_ctrl->put_Current(val);
		}
	}

	if (b_steering_angle_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"steering_angle", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			b_steering_angle_ctrl->put_Current(val);
		}
	}

	if (wideview_angle_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"wideview_angle", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			wideview_angle_ctrl->put_Current(val);
		}
	}

	if (compound_angle_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"compound_angle", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			compound_angle_ctrl->put_Current(val);
		}
	}

	if (compound_frames_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"compound_frames", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			compound_frames_ctrl->put_Current(val);
		}
		m_nSubFrameIndex = 0;
		if (GetPrivateProfileString(section, L"compound_subframe", L"", buf, BUF_SIZE, fn) > 0)
		{
			compound_frames_ctrl->get_Current(&val);
			int tmp_val = _wtoi(buf);
			if (tmp_val >= val)
				tmp_val = val - 1;
			if (tmp_val < 0)
				tmp_val = 0;
			m_nSubFrameIndex = tmp_val;
		}
	}

	if (b_view_area_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"view_area", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			b_view_area_ctrl->put_Current(val);
		}
	}

	if (b_dynamic_range_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"dynamic_range", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			b_dynamic_range_ctrl->put_Current(val);
		}
	}

	if (b_lines_density_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"lines_density_id", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			b_lines_density_ctrl->put_Current(val);
		}
	}

	if (b_focus_ctrl != NULL)
	{
		LONG focus_mode = 0;
		b_focus_ctrl->get_CurrentMode(&focus_mode);
		if (GetPrivateProfileString(section, L"focus_mode", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			focus_mode = val;
			b_focus_ctrl->put_CurrentMode(focus_mode);
		}

		LONG focus_set = 0;
		b_focus_ctrl->get_FocusSet(focus_mode, &focus_set);
		if (GetPrivateProfileString(section, L"focus_set", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			focus_set = val;
			b_focus_ctrl->put_FocusSet(focus_mode, focus_set);
		}

		if (GetPrivateProfileString(section, L"focus_zone", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			LONG focal_zones_count = 0;
			b_focus_ctrl->GetFocalZonesCount(focus_mode, focus_set, &focal_zones_count);
			if ((val >= 0) && (val < focal_zones_count))
			{
				LONG* arr;
				arr = new LONG[focal_zones_count];
				for (int i1 = 0; i1 < focal_zones_count; i1++)
					arr[i1] = 0;
				arr[val] = 1;
				b_focus_ctrl->SetFocusState(focus_mode, focus_set, focal_zones_count, arr);
				delete[] arr;
			}
		}
	} // if (b_focus_ctrl != NULL)

	if (b_icontrast_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"icontrast", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			b_icontrast_ctrl->put_Current(val);
		}
	}

	if (b_gain_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"gain", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			b_gain_ctrl->put_Current(val);
		}
	}

	if (tgc_ctrl != NULL)
	{
		for (int i1 = 0; i1 < TGC_ControlPointsGetCount(); i1++)
		{
			CString str = L"";
			str.Format(L"tgc_%d", i1);
			if (GetPrivateProfileString(section, str, L"", buf, BUF_SIZE, fn) > 0)
			{
				val = _wtoi(buf);
				TGC_SetByIdx(i1, val);
			}
		}
	}

	if (b_power_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"power", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			b_power_ctrl->put_Current(val);
		}
	}

	if (b_image_orientation_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"change_scan_direction", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			b_image_orientation_ctrl->put_Mirror(val);
		}
	}

	if (b_frequency_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"frequency_val", L"", buf, BUF_SIZE, fn) > 0)
		{
			FREQUENCY3 fval;
			val = _wtoi(buf);
			fval.nFrequency = val;
			fval.nThiMode = (THI_MODE)1;
			if (GetPrivateProfileString(section, L"frequency_thi_mode", L"", buf, BUF_SIZE, fn) > 0)
			{
				val = _wtoi(buf);
				fval.nThiMode = (THI_MODE)val;
			}
			b_frequency_ctrl->put_Current(fval);
		}
	}

	if (sampling_rate_ctrl != NULL)
	{
		LONG val = 1;
		if (GetPrivateProfileString(section, L"rf_sampling_rate_auto", L"", buf, BUF_SIZE, fn) > 0)
			val = _wtoi(buf);
		if (val == 0)
			m_sampling_rate_auto = false;
		else
			m_sampling_rate_auto = true;

		val = SAMPLING_RATE_AUTO_VAL;
		if (GetPrivateProfileString(section, L"rf_sampling_rate_val", L"", buf, BUF_SIZE, fn) > 0)
			val = _wtoi(buf);
		if (val != SAMPLING_RATE_AUTO_VAL)
			val = SAMPLING_RATE_NON_AUTO_VAL;
		m_sampling_rate_val = val;

		SamplingRateAutoSet(m_sampling_rate_auto);
		SamplingRateSet(m_sampling_rate_val);
	}

	if (m_pUsgWindowRF != NULL)
	{
		LONG depth1, depth2;
		LONG line1, line2;
		depth1 = depth2 = line1 = line2 = 0;
		if (m_pUsgWindowRF != NULL)
		{
			m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);

			// initialize window size variables to some default values
			VALUE_STEPPING depths_range;
			VALUE_STEPPING lines_range;
			m_pUsgWindowRF->get_DepthsRange(&depths_range);
			m_pUsgWindowRF->get_LinesRange(&lines_range);
			line1 = lines_range.minimum + (lines_range.maximum - lines_range.minimum) / 4;
			line2 = lines_range.maximum - (lines_range.maximum - lines_range.minimum) / 4;
			depth1 = depths_range.minimum + (depths_range.maximum - depths_range.minimum) / 4;
			depth2 = depths_range.maximum - (depths_range.maximum - depths_range.minimum) / 4;
		}

		if (GetPrivateProfileString(section, L"rf_window_line1", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			line1 = val;
		}

		if (GetPrivateProfileString(section, L"rf_window_line2", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			line2 = val;
		}

		if (GetPrivateProfileString(section, L"rf_window_depth1", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			depth1 = val;
		}

		if (GetPrivateProfileString(section, L"rf_window_depth2", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			depth2 = val;
		}

		if (m_pUsgWindowRF != NULL)
			m_pUsgWindowRF->SetWindow(line1, line2, depth1, depth2);

		if (GetPrivateProfileString(section, L"rf_iq_line", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			m_nLineIndex = val;
		}
	}

	if (cd_frequency_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"cd_frequency_val", L"", buf, BUF_SIZE, fn) > 0)
		{
			FREQUENCY3 fval;
			val = _wtoi(buf);
			fval.nFrequency = val;
			fval.nThiMode = (THI_MODE)1;
			cd_frequency_ctrl->put_Current(fval);
		}
	}

	if (cd_gain_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"cd_gain", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			cd_gain_ctrl->put_Current(val);
		}
	}

	if (cd_steering_angle_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"cd_steering_angle", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			cd_steering_angle_ctrl->put_Current(val);
		}
	}

	if (cd_lines_density_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"cd_lines_density_id", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			cd_lines_density_ctrl->put_Current(val);
		}
	}

	if (cd_doppler_prf_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"cd_prf", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			cd_doppler_prf_ctrl->put_Current(val);
		}
	}

	if (cd_doppler_packet_size_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"cd_packet_size", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			cd_doppler_packet_size_ctrl->put_Current(val);
		}
	}
	/*
	if (cd_doppler_window_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"cd_window_line1", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			m_nline1CD = val;
		}

		if (GetPrivateProfileString(section, L"cd_window_line2", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			m_nline2CD = val;
		}

		if (GetPrivateProfileString(section, L"cd_window_depth1", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			m_ndepth1CD = val;
		}

		if (GetPrivateProfileString(section, L"cd_window_depth2", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			m_ndepth2CD = val;
		}
		cd_doppler_window_ctrl->SetWindow(m_nline1CD, m_nline2CD, m_ndepth1CD, m_ndepth2CD);
	}
	*/
	if (GetPrivateProfileString(section, L"cd_iq_line", L"", buf, BUF_SIZE, fn) > 0)
	{
		val = _wtoi(buf);
		m_nLineIndexCD = val;
	}

	if (GetPrivateProfileString(section, L"cd_packet_index", L"", buf, BUF_SIZE, fn) > 0)
	{
		val = _wtoi(buf);
		m_nPacketIndexCD = val;
	}

	// PW mode values
	if (pw_line_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"pw_line", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			pw_line_ctrl->put_Current(val);
		}
	}
	if (pw_sample_volume_ctrl != NULL)
	{
		LONG StartDepthPWgate = 0;
		LONG EndDepthPWgate = StartDepthPWgate + 1;
		if (GetPrivateProfileString(section, L"pw_sample_volume_start", L"", buf, BUF_SIZE, fn) > 0)
		{
			StartDepthPWgate = _wtoi(buf);
		}
		if (GetPrivateProfileString(section, L"pw_sample_volume_end", L"", buf, BUF_SIZE, fn) > 0)
		{
			EndDepthPWgate = _wtoi(buf);
		}
		pw_sample_volume_ctrl->SetVolume(StartDepthPWgate, EndDepthPWgate);
	}
	if (pw_doppler_prf_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"pw_prf", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			pw_doppler_prf_ctrl->put_Current(val);
		}
	}
	if (pw_gain_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"pw_gain", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			pw_gain_ctrl->put_Current(val);
		}
	}
	if (pw_frequency_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"pw_frequency_val", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			FREQUENCY3 freq;
			freq.nFrequency = val;
			pw_frequency_ctrl->put_Current(freq);
		}
	}
	if (pw_steering_angle_ctrl != NULL)
	{
		if (GetPrivateProfileString(section, L"pw_steering_angle", L"", buf, BUF_SIZE, fn) > 0)
		{
			val = _wtoi(buf);
			pw_steering_angle_ctrl->put_Current(val);
		}
	}
} // void CsampleDlg::LoadUsgValues

void CsampleDlg::WriteSettingsInt(CString section, CString key_name, int val, CString fn)
{
	CString str;
	str.Format(L"%d", val);
	WritePrivateProfileString(section, key_name, str, fn);
}

void CsampleDlg::WriteSettingsFloat(CString section, CString key_name, float val, CString fn)
{
	CString str;
	str.Format(L"%f", val);
	WritePrivateProfileString(section, key_name, str, fn);
}

// save scanning parameters to file
void CsampleDlg::SaveUsgValues(CString fn)
{
	if (data_view == NULL)
		return;

	CString section = L"Default";

	CString str;
	LONG val;

	if (probe != NULL)
	{
		probe->get_Code(&val);
		WriteSettingsInt(section, L"probe_code", val, fn);
		// get probe name
		CComBSTR bstr;
		probe->get_Name(&bstr);
		WritePrivateProfileString(section, L"probe_name", bstr, fn);

		IUnknown* tmp_obj = NULL;
		probe->get_Beamformer(&tmp_obj);
		if (tmp_obj != NULL)
		{
			IBeamformer* tmp_beamformer = NULL;
			HRESULT hr = S_OK;
			hr = tmp_obj->QueryInterface(IID_IBeamformer, (void**)&tmp_beamformer);
			tmp_obj->Release();
			if ((hr != S_OK) || (tmp_beamformer == NULL))
				tmp_beamformer = NULL;
			if (tmp_beamformer != NULL)
			{
				tmp_beamformer->get_Code(&val);
				WriteSettingsInt(section, L"beamformer_code", val, fn);
				// get beamformer name
				CComBSTR bstr;
				tmp_beamformer->get_Name(&bstr);
				WritePrivateProfileString(section, L"beamformer_name", bstr, fn);
			}
			SAFE_RELEASE(tmp_beamformer);
		}
	}

	if (scan_type_ctrl != NULL)
	{
		scan_type_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"scan_type", val, fn);
	}

	if (depth_ctrl != NULL)
	{
		depth_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"depth", val, fn);
	}

	if (b_icontrast_ctrl != NULL)
	{
		b_icontrast_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"icontrast", val, fn);
	}

	if (b_gain_ctrl != NULL)
	{
		b_gain_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"gain", val, fn);
	}

	if (tgc_ctrl != NULL)
	{
		for (int i1 = 0; i1 < TGC_ControlPointsGetCount(); i1++)
		{
			CString str = L"";
			str.Format(L"tgc_%d", i1);
			val = TGC_ControlPointGetValue(i1);
			WriteSettingsInt(section, str, val, fn);
		}
	}

	if (b_power_ctrl != NULL)
	{
		b_power_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"power", val, fn);
	}

	if (b_image_orientation_ctrl != NULL)
	{
		b_image_orientation_ctrl->get_Mirror(&val);
		WriteSettingsInt(section, L"change_scan_direction", val, fn);
	}

	if (b_frequency_ctrl != NULL)
	{
		FREQUENCY3 fval;
		b_frequency_ctrl->get_Current(&fval);
		WriteSettingsInt(section, L"frequency_val", fval.nFrequency, fn);
		WriteSettingsInt(section, L"frequency_thi_mode", fval.nThiMode, fn);
	}

	if (b_view_area_ctrl != NULL)
	{
		b_view_area_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"view_area", val, fn);
	}

	if (b_dynamic_range_ctrl != NULL)
	{
		b_dynamic_range_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"dynamic_range", val, fn);
	}

	if (b_lines_density_ctrl != NULL)
	{
		b_lines_density_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"lines_density_id", val, fn);
	}

	if (b_focus_ctrl != NULL)
	{
		LONG focus_mode = 0;
		LONG focus_set = 0;
		LONG focal_zones_count = 0;

		b_focus_ctrl->get_CurrentMode(&focus_mode);
		b_focus_ctrl->get_FocusSet(focus_mode, &focus_set);
		b_focus_ctrl->GetFocalZonesCount(focus_mode, focus_set, &focal_zones_count);

		// find the index of first active focus zone
		int focus_zone_idx = -1;
		LONG* arr;
		arr = new LONG[focal_zones_count];
		b_focus_ctrl->GetFocusState(focus_mode, focus_set, focal_zones_count, arr);
		for (int i1 = 0; i1 < focal_zones_count; i1++)
		{
			if (arr[i1] != 0)
			{
				focus_zone_idx = i1;
				break;
			}
		}
		delete[] arr;

		WriteSettingsInt(section, L"focus_zone", focus_zone_idx, fn);
		WriteSettingsInt(section, L"focus_mode", focus_mode, fn);
		WriteSettingsInt(section, L"focus_set", focus_set, fn);
	}

	if (b_steering_angle_ctrl != NULL)
	{
		b_steering_angle_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"steering_angle", val, fn);
	}

	if (wideview_angle_ctrl != NULL)
	{
		wideview_angle_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"wideview_angle", val, fn);
	}

	if (compound_angle_ctrl != NULL)
	{
		compound_angle_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"compound_angle", val, fn);
	}

	if (compound_frames_ctrl != NULL)
	{
		compound_frames_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"compound_frames", val, fn);

		WriteSettingsInt(section, L"compound_subframe", m_nSubFrameIndex, fn);
	}

	if (m_pUsgWindowRF != NULL)
	{
		LONG depth1, depth2;
		LONG line1, line2;
		depth1 = depth2 = line1 = line2 = 0;
		if (m_pUsgWindowRF != NULL)
			m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);

		WriteSettingsInt(section, L"rf_window_line1", line1, fn);
		WriteSettingsInt(section, L"rf_window_line2", line2, fn);
		WriteSettingsInt(section, L"rf_window_depth1", depth1, fn);
		WriteSettingsInt(section, L"rf_window_depth2", depth2, fn);
		WriteSettingsInt(section, L"rf_iq_line", m_nLineIndex, fn);
	}

	if (sampling_rate_ctrl != NULL)
	{
		LONG val = 1;
		if (SamplingRateAutoGet() == false)
			val = 0;
		WriteSettingsInt(section, L"rf_sampling_rate_auto", val, fn);

		val = SamplingRateGet();
		WriteSettingsInt(section, L"rf_sampling_rate_val", val, fn);
	}
	// Colour Dopller controls
	if (cd_frequency_ctrl != NULL)
	{
		FREQUENCY3 fval;
		cd_frequency_ctrl->get_Current(&fval);
		WriteSettingsInt(section, L"cd_frequency_val", fval.nFrequency, fn);
	}
	if (cd_gain_ctrl != NULL)
	{
		cd_gain_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"cd_gain", val, fn);
	}
	if (cd_steering_angle_ctrl != NULL)
	{
		cd_steering_angle_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"cd_steering_angle", val, fn);
	}
	if (cd_lines_density_ctrl != NULL)
	{
		cd_lines_density_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"cd_lines_density_id", val, fn);
	}
	if (cd_doppler_prf_ctrl != NULL)
	{
		cd_doppler_prf_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"cd_prf", val, fn);
	}
	if (cd_doppler_packet_size_ctrl != NULL)
	{
		cd_doppler_packet_size_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"cd_packet_size", val, fn);
	}
	if (cd_doppler_window_ctrl != NULL)
	{
		LONG depth1, depth2;
		LONG line1, line2;
		depth1 = depth2 = line1 = line2 = 0;
		if (cd_doppler_window_ctrl != NULL)
			cd_doppler_window_ctrl->GetWindow(&line1, &line2, &depth1, &depth2);

		WriteSettingsInt(section, L"cd_window_line1", line1, fn);
		WriteSettingsInt(section, L"cd_window_line2", line2, fn);
		WriteSettingsInt(section, L"cd_window_depth1", depth1, fn);
		WriteSettingsInt(section, L"cd_window_depth2", depth2, fn);
		WriteSettingsInt(section, L"cd_iq_line", m_nLineIndexCD, fn);
		WriteSettingsInt(section, L"cd_packet_index", m_nPacketIndexCD, fn);
	}

	// PW mode values
	if (pw_line_ctrl != NULL)
	{
		LONG val = 0;
		pw_line_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"pw_line", val, fn);
	}

	if (pw_sample_volume_ctrl != NULL)
	{
		LONG StartDepthPWgate = 0;
		LONG EndDepthPWgate = 0;
		pw_sample_volume_ctrl->GetVolume(&StartDepthPWgate, &EndDepthPWgate);
		WriteSettingsInt(section, L"pw_sample_volume_start", StartDepthPWgate, fn);
		WriteSettingsInt(section, L"pw_sample_volume_end", EndDepthPWgate, fn);
	}

	if (pw_doppler_prf_ctrl != NULL)
	{
		LONG val = 0;
		pw_doppler_prf_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"pw_prf", val, fn);
	}

	if (pw_gain_ctrl != NULL)
	{
		LONG val = 0;
		pw_gain_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"pw_gain", val, fn);
	}

	if (pw_frequency_ctrl != NULL)
	{
		FREQUENCY3 fval;
		pw_frequency_ctrl->get_Current(&fval);
		WriteSettingsInt(section, L"pw_frequency_val", fval.nFrequency, fn);
	}

	if (pw_steering_angle_ctrl != NULL)
	{
		LONG val = 0;
		pw_steering_angle_ctrl->get_Current(&val);
		WriteSettingsInt(section, L"pw_steering_angle", val, fn);
	}
} // void CsampleDlg::SaveUsgValues

// get the name of file where are stored scanning parameters
CString CsampleDlg::GetSettingsFn()
{

	LONG beamformer_code = 0;
	LONG probe_code = 0;
	if (probe != NULL)
	{
		// get probe code and beamformer code and add to file name _0000_0000.ini, where first number is beamformer code, and second number is probe code
		HRESULT hr = S_OK;
		probe->get_Code(&probe_code);

		IBeamformer* tmp_beamformer = NULL;
		IUnknown* tmp_obj = NULL;
		probe->get_Beamformer(&tmp_obj);
		if (tmp_obj != NULL)
		{
			hr = tmp_obj->QueryInterface(IID_IBeamformer, (void**)&tmp_beamformer);
			tmp_obj->Release();
		}
		if ((hr != S_OK) || (tmp_beamformer == NULL))
			tmp_beamformer = NULL;
		if (tmp_beamformer != NULL)
			tmp_beamformer->get_Code(&beamformer_code);
		SAFE_RELEASE(tmp_beamformer);
	}

	TCHAR path[_MAX_PATH];
	TCHAR fn[_MAX_PATH];
	TCHAR drive[_MAX_DRIVE];
	TCHAR dir[_MAX_DIR];
	TCHAR fname[_MAX_FNAME];
	TCHAR fname2[_MAX_FNAME];
	TCHAR ext[_MAX_EXT];

	GetModuleFileName(NULL, path, _MAX_PATH);
	_wsplitpath_s(path, drive, _MAX_DRIVE, dir, _MAX_DIR, fname, _MAX_FNAME, ext, _MAX_EXT);

	swprintf(fname2, _MAX_FNAME, L"%s_%04d_%04d", fname, beamformer_code, probe_code);

	_wmakepath_s(fn, _MAX_PATH, drive, dir, fname2, L"ini");

	return CString(fn);
}

// message handler to freeze after scanning desired number of frames
LRESULT CsampleDlg::OnFreezeAfterScanning(WPARAM wParam, LPARAM lParam)
{
	if (data_view == NULL)
		return 0;
	if (freeze_after_scanning_frames_num > 0)
		return 0;

	SCAN_STATE state;
	data_view->get_ScanState(&state);

	if (state == SCAN_STATE_RUN)
	{
		FreezeRun();
	}

	return 0;
}

bool CsampleDlg::IsFreeze()
{
	if (data_view != NULL)
	{
		SCAN_STATE state;
		data_view->get_ScanState(&state);
		if (state == SCAN_STATE_RUN)
			return false;
	}
	return true;
}

// freeze/run ultrasound scanning
void CsampleDlg::FreezeRun()
{
	freeze_after_scanning_frames_num = 0;
	record_n_frames = false;
	record_single_frame = false;

	if (data_view == NULL) return;

	SCAN_STATE state;
	data_view->get_ScanState(&state);

	if (state == SCAN_STATE_RUN)
	{
		// Freeze
		data_view->put_ScanState(SCAN_STATE_FREEZE);
		m_own.SetFrozen(true);		// 15.12b: ACI chain - last frame, recomputed on changes, no averaging
		ScIni::FlushSoon();			// 15.12d: Freeze - write the changed ini keys now (worker thread)
		EnableDisableUserInterfaceControls();
		UpdateBitmap();

		if (rf_data_file_handle != NULL)
		{
			check_for_stop = false;
			fclose(rf_data_file_handle);
			rf_data_file_handle = NULL;
			number_of_KBs = 0;
			record_single_frame = false;
			record_n_frames = false;
			do_stop = false;
			check_for_stop = false;

			wchar_t dir[MAX_PATH];
			GetCurrentDirectory(MAX_PATH, dir);
			CString src_fn = L"";
			src_fn = rf_data_file_name;
			CString fn2;
			fn2 = rf_data_file_name.Mid(0, rf_data_file_name.GetLength() - 4);
			fn2 += ".bin";
			MoveFile(src_fn, fn2);

			if (m_recording_controls != NULL)
				m_recording_controls->CheckRecordingStop();
		}
	}
	else
	{
		// Run
		m_nFramesNumberRF = 0;
		m_nFramesDrawnB = 0;

		LONGLONG nFrames = 0;
		if (m_pUsgCineB)
		{
			m_pUsgCineB->get_CurrentPosition(&nFrames);
			m_nFramesScannedB = nFrames;
		}
		else
			m_nFramesScannedB = 0;

		if (m_pUsgCineRFBCDPW)
		{
			m_pUsgCineRFBCDPW->get_CurrentPosition(&nFrames);
			m_nFramesScannedRF = nFrames;
		}
		else
			m_nFramesScannedRF = 0;

		if (freeze_after_scanning_check.GetCheck() == BST_CHECKED)
		{
			CString str;
			freeze_after_scanning_edit.GetWindowText(str);
			int val;
			val = _wtoi(str);
			if (val > 0)
				freeze_after_scanning_frames_num = val + 1;
		}

		QueryPerformanceCounter(&fps_time);

		data_view->put_ScanState(SCAN_STATE_RUN);
		m_own.SetFrozen(false);		// 15.12b: first frame after Run starts the averaging anew
		ForcePostprocOff(L"Run после Freeze");	// C:\rx: TASK_rfdc_postproc_off.md (б)
		EnableDisableUserInterfaceControls();
		UpdateBitmap();
	}

	UpdateCineFrameIndicator();
	UpdateFrameSliderRange();
	UpdateFrameSliderCurrent();

}

// Freeze/Run button click
void CsampleDlg::OnBnClickedFreezeButton()
{
	FreezeRun();
}

// load current values of controls on startup
void CsampleDlg::InitializeUserInterfaceControls()
{
	ScanTypeUpdateGUI();
	DepthUpdateGUI();
	B_iContrastUpdateGUI();
	B_GainUpdateGUI();
	TgcUpdateGUI();
	B_PowerUpdateGUI();
	B_FrequencyUpdateGUI();
	B_LinesDensityUpdateGUI();
	B_ViewAreaUpdateGUI();
	B_DynamicRangeUpdateGUI();
	B_FocusUpdateGUI();
	B_ChangeScanDirectionUpdateGUI();
	WideViewAngleUpdateGUI();
	CompoundAngleUpdateGUI();
	CompoundFramesUpdateGUI();
	CompoundSubframeUpdateGUI();
	RfDataSourcePointUpdateGui();
	SamplingRateUpdateGUI();
	RF_LineUpdateGUI();
	UpdateIScaleGUI();
	UpdateQScaleGUI();
	UpdateCineFrameIndicator();
	UpdateFrameSliderRange();
	UpdateFrameSliderCurrent();
	UpdateAutofitGUI();
	RecordNFramesUpdateGUI();
	DisplayRangeUpdateGUI();
	ChannelRFControlsUpdateGUI();

	// Colour Doppler controls
	CD_PRFUpdateGUI();
	CD_PacketSizeUpdateGUI();
	CD_LinesDensityUpdateGUI();
	CD_FrequencyUpdateGUI();
	CD_GainUpdateGUI();
	CD_LineUpdateGUI();
	CD_PacketIndexUpdateGUI();
	CD_SteeringAngleUpdateGUI();

	// PW Doppler controls
	PW_SVUpdateGUI();
	PW_PRFUpdateGUI();
	PW_SteeringAngleUpdateGUI();
	PW_FrequencyUpdateGUI();
	PW_GainUpdateGUI();
}

// --------------------------------------------------------

template<class T> void CsampleDlg::CtrlSetPrevNext(T* ctrl, int dir)
{
	if (ctrl == NULL) return;

	LONG val_cur;
	LONG val_idx;
	LONG val_count;

	ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = item.lVal;
		if (val_cur == val)
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val_cur = item.lVal;
			LONG val;
			ctrl->get_Current(&val);
			if (val != val_cur)
				ctrl->put_Current(val_cur);
			VariantClear(&item);
		}
	}
	SAFE_RELEASE(usg_values);
} // template<class T> void CsampleDlg::CtrlSetPrevNext

// --------------------------------------------------------

// update displayed depth label value
void CsampleDlg::DepthUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->DepthUpdateGUI();
}

int CsampleDlg::DepthGet()
{
	if (depth_ctrl == NULL) return 0;
	LONG val;
	depth_ctrl->get_Current(&val);
	return val;
}

// increase or decrease depth
void CsampleDlg::DepthSetPrevNext(int dir)
{
	CtrlSetPrevNext(depth_ctrl, dir);
}

int CsampleDlg::DepthGetMax()
{
	LONG max_val = 0;

	if (depth_ctrl == NULL)
		return max_val;

	IUsgValues* usg_values = NULL;
	depth_ctrl->get_Values(&usg_values);
	if (usg_values == NULL)
		return max_val;

	LONG val_count = 0;
	usg_values->get_Count(&val_count);
	if (val_count > 0)
	{
		VARIANT item;
		VariantInit(&item);
		usg_values->Item(val_count - 1, &item);
		max_val = item.lVal;
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);
	return max_val;
}

// --------------------------------------------------------
// process messages from sliders
void CsampleDlg::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	SelectorOnHScroll(nSBCode, nPos, pScrollBar);
}

void CsampleDlg::OnMouseMove(UINT nFlags, CPoint point)
{
	SelectorOnMouseMove(nFlags, point);

	CDialog::OnMouseMove(nFlags, point);
}

BOOL CsampleDlg::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if (SelectorOnMouseWheel(nFlags, zDelta, pt))
		return 0;
	return CDialog::OnMouseWheel(nFlags, zDelta, pt);
}

BOOL CsampleDlg::PreTranslateMessage(MSG* pMsg)
{
	// ScInterp: F5 родной, F6 билинейная ScInterp, F7 Ланцош-3, F8 дамп, F9 перечитать ini, F11 окно «Сравнение»
	if (pMsg->message == WM_KEYDOWN && ScHandleKey((UINT)pMsg->wParam))
		return TRUE;
	if (SelectorPreTranslateMessage(pMsg))
		return TRUE;
	return FALSE;
}

bool CsampleDlg::ProcessControlCommand(int id, int dx)
{
	if (id == IDC_FRAME_SLIDER)
	{
		FrameSliderGoToFrame(dx);
		UpdateCineFrameIndicator();
		UpdateFrameSliderRange();
		UpdateFrameSliderCurrent();
		return true;
	}

	if (id == IDC_FREEZE_AFTER_SCANNING_CHECK)
	{
		if (dx > 0)
			freeze_after_scanning_check.SetCheck(BST_CHECKED);
		else if (dx < 0)
			freeze_after_scanning_check.SetCheck(BST_UNCHECKED);
		return true;
	}

	if ((id == IDC_I_SCALE_PREV_BUTTON) || (id == IDC_I_SCALE_NEXT_BUTTON))
	{
		IScaleSetPrevNext(dx);
		UpdateIScaleGUI();
		PaintRFData();
		return true;
	}

	if ((id == IDC_Q_SCALE_PREV_BUTTON) || (id == IDC_Q_SCALE_NEXT_BUTTON))
	{
		QScaleSetPrevNext(dx);
		UpdateQScaleGUI();
		PaintRFData();
		return true;
	}

	if (id == IDC_AUTOFIT_CHECK)
	{
		if (dx > 0)
			rf_iq_autofit = true;
		else if (dx < 0)
			rf_iq_autofit = false;

		UpdateAutofitGUI();
		PaintRFData();
		OptionsSave();
		EnableDisableUserInterfaceControls();
		return true;
	}

	if ((id == IDC_DISPLAY_RANGE_PREV_BUTTON) || (id == IDC_DISPLAY_RANGE_NEXT_BUTTON))
	{
		DisplayRangeSetPrevNext(dx);
		DisplayRangeUpdateGUI();
		PaintRFData();
		OptionsSave();
		return true;
	}

	return false;
}
// set gain value by passed index
void CsampleDlg::CD_GainSetByIdx(int idx)
{
	if (cd_gain_ctrl == NULL) return;

	LONG val_cur;
	LONG val_count;

	cd_gain_ctrl->get_Current(&val_cur);

	IUsgValues* usg_values = NULL;
	cd_gain_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	if (idx >= val_count) idx = val_count - 1;
	if (idx < 0) idx = 0;

	if ((idx >= 0) && (idx < val_count))
	{
		VARIANT item;
		VariantInit(&item);
		usg_values->Item(idx, &item);
		val_cur = item.lVal;
		LONG val;
		cd_gain_ctrl->get_Current(&val);
		if (val != val_cur)
			cd_gain_ctrl->put_Current(val_cur);
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);
} // void CsampleDlg::CD_GainSetByIdx


// set gain value by passed index
void CsampleDlg::PW_GainSetByIdx(int idx)
{
	if (pw_gain_ctrl == NULL) return;

	LONG val_cur;
	LONG val_count;

	pw_gain_ctrl->get_Current(&val_cur);

	IUsgValues* usg_values = NULL;
	pw_gain_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	if (idx >= val_count) idx = val_count - 1;
	if (idx < 0) idx = 0;

	if ((idx >= 0) && (idx < val_count))
	{
		VARIANT item;
		VariantInit(&item);
		usg_values->Item(idx, &item);
		val_cur = item.lVal;
		LONG val;
		pw_gain_ctrl->get_Current(&val);
		if (val != val_cur)
			pw_gain_ctrl->put_Current(val_cur);
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);
} // void CsampleDlg::PW_GainSetByIdx

void CsampleDlg::PW_GainGet3(LONG& cur, LONG& count, LONG& idx)
{
	if (pw_gain_ctrl == NULL) return;

	LONG val_cur, val_count, val_idx;

	pw_gain_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	pw_gain_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = item.lVal;
		if (val_cur == val)
			val_idx = i1;
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);

	cur = val_cur;
	count = val_count;
	idx = val_idx;

} // void CsampleDlg::PW_GainGet3

void CsampleDlg::CD_GainGet3(LONG& cur, LONG& count, LONG& idx)
{
	if (cd_gain_ctrl == NULL) return;

	LONG val_cur, val_count, val_idx;

	cd_gain_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	cd_gain_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = item.lVal;
		if (val_cur == val)
			val_idx = i1;
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);

	cur = val_cur;
	count = val_count;
	idx = val_idx;

} // void CsampleDlg::CD_GainGet3

// update displayed CD gain label value
void CsampleDlg::CD_GainUpdateGUI()
{
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->CD_GainUpdateGUI();
}
// update displayed PW gain label value
void CsampleDlg::PW_GainUpdateGUI()
{
	if (m_pwrf_controls != NULL)
		m_pwrf_controls->PW_GainUpdateGUI();
}

// --------------------------------------------------------
// set gain value by passed index
void CsampleDlg::B_GainSetByIdx(int idx)
{
	if (b_gain_ctrl == NULL) return;

	LONG val_cur;
	LONG val_count;

	b_gain_ctrl->get_Current(&val_cur);

	IUsgValues* usg_values = NULL;
	b_gain_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	if (idx >= val_count) idx = val_count - 1;
	if (idx < 0) idx = 0;

	if ((idx >= 0) && (idx < val_count))
	{
		VARIANT item;
		VariantInit(&item);
		usg_values->Item(idx, &item);
		val_cur = item.lVal;
		LONG val;
		b_gain_ctrl->get_Current(&val);
		if (val != val_cur)
			b_gain_ctrl->put_Current(val_cur);
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);
} // void CsampleDlg::B_GainSetByIdx

void CsampleDlg::B_GainGet3(LONG& cur, LONG& count, LONG& idx)
{
	if (b_gain_ctrl == NULL) return;

	LONG val_cur, val_count, val_idx;

	b_gain_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	b_gain_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = item.lVal;
		if (val_cur == val)
			val_idx = i1;
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);

	cur = val_cur;
	count = val_count;
	idx = val_idx;

} // void CsampleDlg::B_GainGet3

// update displayed gain label value
void CsampleDlg::B_GainUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_GainUpdateGUI();
}

// --------------------------------------------------------
// get if iContrast is supported
bool CsampleDlg::B_iContrastIsSupported()
{
	return (b_icontrast_ctrl != NULL);
}

// set iContrast value by passed index
void CsampleDlg::B_iContrastSetByIdx(int idx)
{
	if (b_icontrast_ctrl == NULL) return;

	LONG val_cur;
	LONG val_count;

	b_icontrast_ctrl->get_Current(&val_cur);

	IUsgValues* usg_values = NULL;
	b_icontrast_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	if (idx >= val_count) idx = val_count - 1;
	if (idx < 0) idx = 0;

	if ((idx >= 0) && (idx < val_count))
	{
		VARIANT item;
		VariantInit(&item);
		usg_values->Item(idx, &item);
		val_cur = item.lVal;
		LONG val;
		b_icontrast_ctrl->get_Current(&val);
		if (val != val_cur)
			b_icontrast_ctrl->put_Current(val_cur);
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);
} // void CsampleDlg::B_iContrastSetByIdx


void CsampleDlg::B_iContrastGet3(LONG& cur, LONG& count, LONG& idx)
{
	if (b_icontrast_ctrl == NULL) return;

	LONG val_cur, val_count, val_idx;

	b_icontrast_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	b_icontrast_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = item.lVal;
		if (val_cur == val)
			val_idx = i1;
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);

	cur = val_cur;
	count = val_count;
	idx = val_idx;

} // void CsampleDlg::B_iContrastGet3

// update displayed icontrast label value
void CsampleDlg::B_iContrastUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_iContrastUpdateGUI();
}

// --------------------------------------------------------
void CsampleDlg::TgcUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->TgcUpdateGUI();
}

int CsampleDlg::TGC_ControlPointsGetCount()
{
	return tgc_controls_count;
}

// get depth in mm of control point with index idx
int CsampleDlg::TGC_ControlPointGetDepth(int idx)
{
	if (tgc_ctrl == NULL)
		return 0;
	LONG tgc_pos, tgc_depth;
	tgc_ctrl->get_CtlPointPos(idx, &tgc_pos);
	tgc_ctrl->PositionToDepth(tgc_pos, &tgc_depth);
	return tgc_depth;
}

// get value (Gain, 0-100%) of TGC control point with index idx
int CsampleDlg::TGC_ControlPointGetValue(int idx)
{
	if (tgc_ctrl == NULL)
		return 0;
	LONG val;
	tgc_ctrl->get_Current(idx, &val);
	return val;
}

// get the number of TGC gain values
int CsampleDlg::TGC_ControlPointGetValuesCount()
{
	if (tgc_ctrl == NULL)
		return 0;
	IUsgValues* values = NULL;
	tgc_ctrl->get_ValuesTgc(&values);
	if (values == NULL)
		return 0;
	LONG count;
	values->get_Count(&count);
	SAFE_RELEASE(values);
	return count;
}

// to control point with index ctrl_idx set gain value with index val_idx
void CsampleDlg::TGC_SetByIdx(int ctrl_idx, int val_idx)
{
	if (tgc_ctrl == NULL)
		return;
	IUsgValues* values = NULL;
	tgc_ctrl->get_ValuesTgc(&values);
	if (values == NULL)
		return;
	LONG count;
	values->get_Count(&count);
	LONG val;
	if ((val_idx >= 0) && (val_idx < count))
	{
		VARIANT item;
		VariantInit(&item);
		values->Item(val_idx, &item);
		val = item.lVal;
		LONG cur;
		tgc_ctrl->get_Current(ctrl_idx, &cur);
		if (cur != val)
			tgc_ctrl->put_Current(ctrl_idx, val);
	}
	SAFE_RELEASE(values);
}

// --------------------------------------------------------
// set power value by passed index
void CsampleDlg::B_PowerSetByIdx(int idx)
{
	if (b_power_ctrl == NULL) return;

	LONG val_cur;
	LONG val_count;

	b_power_ctrl->get_Current(&val_cur);

	IUsgValues* usg_values = NULL;
	b_power_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	if (idx >= val_count) idx = val_count - 1;
	if (idx < 0) idx = 0;

	if ((idx >= 0) && (idx < val_count))
	{
		VARIANT item;
		VariantInit(&item);
		usg_values->Item(idx, &item);
		val_cur = item.lVal;
		LONG val;
		b_power_ctrl->get_Current(&val);
		if (val != val_cur)
			b_power_ctrl->put_Current(val_cur);
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);
} // void CsampleDlg::B_PowerSetByIdx

// update displayed power label value
void CsampleDlg::B_PowerUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_PowerUpdateGUI();
}

void CsampleDlg::B_PowerGet3(LONG& cur, LONG& count, LONG& idx)
{
	if (b_power_ctrl == NULL) return;

	LONG val_cur = 0;
	LONG val_idx = 0;
	LONG val_count = 0;

	b_power_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	b_power_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = item.lVal;
		if (val_cur == val)
			val_idx = i1;
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);

	cur = val_cur;
	count = val_count;
	idx = val_idx;

} // void void CsampleDlg::B_PowerGet3

void CsampleDlg::B_FrequencyUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_FrequencyUpdateGUI();
}
// update displayed B frequency label value

void CsampleDlg::CD_SteeringAngleUpdateGUI()
{
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->CD_SteeringAngleUpdateGUI();
}

void CsampleDlg::PW_SteeringAngleUpdateGUI()
{
	if (m_pwrf_controls != NULL)
		m_pwrf_controls->PW_SteeringAngleUpdateGUI();
}

void CsampleDlg::CD_SteeringAngleGet(int& sta)
{
	if (cd_steering_angle_ctrl == NULL)
	{
		sta = 0;
		return;
	}
	LONG val;
	cd_steering_angle_ctrl->get_Current(&val);
	sta = val;
}

void CsampleDlg::PW_SteeringAngleGet(int& sta)
{
	if (pw_steering_angle_ctrl == NULL)
	{
		sta = 0;
		return;
	}
	LONG val;
	pw_steering_angle_ctrl->get_Current(&val);
	sta = val;
}
void CsampleDlg::PW_SampleVolumeGet(int& sv)
{
	if (pw_sample_volume_ctrl == NULL)
	{
		sv = 0;
		return;
	}
	LONG stD = 0;
	LONG endDepth = 0;
	pw_sample_volume_ctrl->GetVolume(&stD, &endDepth);
	sv = abs(endDepth - stD);
}

void CsampleDlg::B_FrequencyGet(int& freq, int& thi)
{
	if (b_frequency_ctrl == NULL)
	{
		freq = 0;
		thi = 0;
		return;
	}
	FREQUENCY3 val;
	b_frequency_ctrl->get_Current(&val);
	freq = val.nFrequency;
	thi = val.nThiMode;
}

void CsampleDlg::CD_PRFUpdateGUI()
{
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->CD_PRFUpdateGUI();
}

void CsampleDlg::PW_PRFUpdateGUI()
{
	if (m_pwrf_controls != NULL)
		m_pwrf_controls->PW_PRFUpdateGUI();
}

void CsampleDlg::CD_PRF_Get(LONG& prf)
{
	if (cd_doppler_prf_ctrl == NULL)
	{
		prf = 0;
		return;
	}
	cd_doppler_prf_ctrl->get_Current(&prf);
}

void CsampleDlg::PW_PRF_Get(LONG& prf)
{
	if (pw_doppler_prf_ctrl == NULL)
	{
		prf = 0;
		return;
	}
	pw_doppler_prf_ctrl->get_Current(&prf);
}

void CsampleDlg::CD_PacketSize_Get(LONG& ps)
{
	if (cd_doppler_packet_size_ctrl == NULL)
	{
		ps = 0;
		return;
	}
	cd_doppler_packet_size_ctrl->get_Current(&ps);
}
void CsampleDlg::CD_FrequencyUpdateGUI()
{
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->CD_FrequencyUpdateGUI();
}
void CsampleDlg::PW_FrequencyUpdateGUI()
{
	if (m_pwrf_controls != NULL)
		m_pwrf_controls->PW_FrequencyUpdateGUI();
}
void CsampleDlg::CD_Frequency_Get(LONG& freq)
{
	if (cd_frequency_ctrl == NULL)
	{
		freq = 0;
		return;
	}
	FREQUENCY3 fr;
	cd_frequency_ctrl->get_Current(&fr);
	freq = fr.nFrequency;
}

void CsampleDlg::PW_Frequency_Get(LONG& freq)
{
	if (pw_frequency_ctrl == NULL)
	{
		freq = 0;
		return;
	}
	FREQUENCY3 fr;
	pw_frequency_ctrl->get_Current(&fr);
	freq = fr.nFrequency;
}

void CsampleDlg::CD_LinesDensity_Get(LONG& ld)
{
	if (cd_lines_density_ctrl == NULL)
	{
		ld = 0;
		return;
	}
	cd_lines_density_ctrl->get_Current(&ld);
}
void CsampleDlg::CD_LinesDensityUpdateGUI()
{
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->CD_LinesDensityUpdateGUI();
}
void CsampleDlg::CD_LinesDensity_Set(int dir)
{
	if (cd_lines_density_ctrl == NULL) return;

	LONG val_cur;
	LONG val_idx;
	LONG val_count;

	cd_lines_density_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	cd_lines_density_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (LONG)(item.pvRecord);
		if ((val_cur == val))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			LONG val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (LONG)item.pvRecord;
			if (val_cur != val)
			{
				usg_values->Item(val_idx, &item);
				val = (LONG)(item.pvRecord);
				cd_lines_density_ctrl->put_Current(val);
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);
} // void CD_LinesDensity_Set

void CsampleDlg::CD_PacketSizeUpdateGUI()
{
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->CD_PacketSizeUpdateGUI();
}

void CsampleDlg::CD_PacketSize_Set(int dir)
{
	if (cd_doppler_packet_size_ctrl == NULL) return;

	LONG val_cur;
	LONG val_idx;
	LONG val_count;

	cd_doppler_packet_size_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	cd_doppler_packet_size_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (LONG)(item.pvRecord);
		if ((val_cur == val))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			LONG val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (LONG)item.pvRecord;
			if (val_cur != val)
			{
				usg_values->Item(val_idx, &item);
				val = (LONG)(item.pvRecord);
				cd_doppler_packet_size_ctrl->put_Current(val);
				if (m_nPacketIndexCD > (val - 1))
				{
					m_nPacketIndexCD = val - 1;
					CD_PacketIndexUpdateGUI();
				}
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);
} // void CD_PacketSize_Set

void CsampleDlg::CD_PRF_Set(int dir)
{
	if (cd_doppler_prf_ctrl == NULL) return;

	LONG val_cur;
	LONG val_idx;
	LONG val_count;

	cd_doppler_prf_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	cd_doppler_prf_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (LONG)(item.pvRecord);
		if ((val_cur == val))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			LONG val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (LONG)item.pvRecord;
			if (val_cur != val)
			{
				usg_values->Item(val_idx, &item);
				val = (LONG)(item.pvRecord);
				cd_doppler_prf_ctrl->put_Current(val);
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);

} // void CD_PRF_Set

void CsampleDlg::PW_PRF_Set(int dir)
{
	if (pw_doppler_prf_ctrl == NULL) return;

	LONG val_cur;
	LONG val_idx;
	LONG val_count;

	pw_doppler_prf_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	pw_doppler_prf_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (LONG)(item.pvRecord);
		if ((val_cur == val))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			LONG val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (LONG)item.pvRecord;
			if (val_cur != val)
			{
				usg_values->Item(val_idx, &item);
				val = (LONG)(item.pvRecord);
				pw_doppler_prf_ctrl->put_Current(val);
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);

} // void PW_PRF_Set

void CsampleDlg::CD_Frequency_Set(int dir)
{
	if (cd_frequency_ctrl == NULL) return;

	FREQUENCY3 val_cur;
	LONG val_idx;
	LONG val_count;

	cd_frequency_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	cd_frequency_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		FREQUENCY3* val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (FREQUENCY3*)(item.pvRecord);
		if ((val_cur.nFrequency == val->nFrequency) && (val_cur.nThiMode == val->nThiMode))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			FREQUENCY3* val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (FREQUENCY3*)(item.pvRecord);
			if ((val_cur.nFrequency != val->nFrequency) || (val_cur.nThiMode != val->nThiMode))
			{
				usg_values->Item(val_idx, &item);
				val = (FREQUENCY3*)(item.pvRecord);
				cd_frequency_ctrl->put_Current(*val);
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);

} // void CD_Frequency_Set


void CsampleDlg::PW_Frequency_Set(int dir)
{
	if (pw_frequency_ctrl == NULL) return;

	FREQUENCY3 val_cur;
	LONG val_idx;
	LONG val_count;

	pw_frequency_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	pw_frequency_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		FREQUENCY3* val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (FREQUENCY3*)(item.pvRecord);
		if ((val_cur.nFrequency == val->nFrequency) && (val_cur.nThiMode == val->nThiMode))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			FREQUENCY3* val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (FREQUENCY3*)(item.pvRecord);
			if ((val_cur.nFrequency != val->nFrequency) || (val_cur.nThiMode != val->nThiMode))
			{
				usg_values->Item(val_idx, &item);
				val = (FREQUENCY3*)(item.pvRecord);
				pw_frequency_ctrl->put_Current(*val);
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);

} // void PW_Frequency_Set

void CsampleDlg::CD_SteeringAngleSetPrevNext(int dir)
{
	if (cd_steering_angle_ctrl == NULL) return;

	LONG val_cur;
	LONG val_idx;
	LONG val_count;

	cd_steering_angle_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	cd_steering_angle_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (LONG)(item.pvRecord);
		if ((val_cur == val))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			LONG val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (LONG)(item.pvRecord);
			if ((val_cur != val))
			{

				usg_values->Item(val_idx, &item);
				val = (LONG)(item.pvRecord);
				cd_steering_angle_ctrl->put_Current(val);
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);

} // void CD_SteeringAngleSetPrevNext

void CsampleDlg::PW_SteeringAngleSetPrevNext(int dir)
{
	if (pw_steering_angle_ctrl == NULL) return;

	LONG val_cur;
	LONG val_idx;
	LONG val_count;

	pw_steering_angle_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	pw_steering_angle_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (LONG)(item.pvRecord);
		if ((val_cur == val))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			LONG val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (LONG)(item.pvRecord);
			if ((val_cur != val))
			{

				usg_values->Item(val_idx, &item);
				val = (LONG)(item.pvRecord);
				pw_steering_angle_ctrl->put_Current(val);
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);

} // void CD_SteeringAngleSetPrevNext

// increase or decrease B frequency
void CsampleDlg::B_FrequencySetPrevNext(int dir)
{
	if (b_frequency_ctrl == NULL) return;

	FREQUENCY3 val_cur;
	LONG val_idx;
	LONG val_count;

	b_frequency_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	b_frequency_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		FREQUENCY3* val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (FREQUENCY3*)(item.pvRecord);
		if ((val_cur.nFrequency == val->nFrequency) && (val_cur.nThiMode == val->nThiMode))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			FREQUENCY3* val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (FREQUENCY3*)(item.pvRecord);
			if ((val_cur.nFrequency != val->nFrequency) || (val_cur.nThiMode != val->nThiMode))
			{
				if (rf_data_source_point_id == 5)
				{
					if (val->nThiMode != 258)
						b_frequency_ctrl->put_Current(*val);
				}
				else
				{
					usg_values->Item(val_idx, &item);
					val = (FREQUENCY3*)(item.pvRecord);
					b_frequency_ctrl->put_Current(*val);
				}
			}
			VariantClear(&item);
		}
	}

	SAFE_RELEASE(usg_values);

} // void B_FrequencySetPrevNext

// --------------------------------------------------------
void CsampleDlg::B_ViewAreaSetPrevNext(int dir)
{
	CtrlSetPrevNext(b_view_area_ctrl, dir);
}

void CsampleDlg::B_ViewAreaUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_ViewAreaUpdateGUI();
}

LONG CsampleDlg::B_ViewAreaGet()
{
	LONG val = 0;
	if (b_view_area_ctrl != NULL)
		b_view_area_ctrl->get_Current(&val);
	return val;
}

// --------------------------------------------------------

void CsampleDlg::B_DynamicRangeSetPrevNext(int dir)
{
	CtrlSetPrevNext(b_dynamic_range_ctrl, dir);
}

void CsampleDlg::B_DynamicRangeUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_DynamicRangeUpdateGUI();
}

LONG CsampleDlg::B_DynamicRangeGet()
{
	LONG val = 0;
	if (b_dynamic_range_ctrl != NULL)
		b_dynamic_range_ctrl->get_Current(&val);
	return val;
}

// --------------------------------------------------------

// update displayed B lines density label value
void CsampleDlg::B_LinesDensityUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_LinesDensityUpdateGUI();
}

// get B lines density
LONG CsampleDlg::B_LinesDensityGet()
{
	LONG val = 0;
	if (b_lines_density_ctrl != NULL)
		b_lines_density_ctrl->get_Current(&val);
	return val;
}

// set B lines density
void CsampleDlg::B_LinesDensitySet(LONG val)
{
	if (b_lines_density_ctrl == NULL) return;
	b_lines_density_ctrl->put_Current(val);
}

// increase or decrease B lines density
void CsampleDlg::B_LinesDensitySetPrevNext(int dir)
{
	CtrlSetPrevNext(b_lines_density_ctrl, dir);
}

// --------------------------------------------------------

void CsampleDlg::SetSingleStaticFocus()
{
	if (data_view == NULL)
		return;

	IUnknown* tmp_obj = NULL;
	IUsgFocus* b_focus_ctrl = NULL;
	CreateUsgControl(data_view, IID_IUsgFocus, SCAN_MODE_B, 0, (void**)&tmp_obj);
	if (tmp_obj != NULL)
		b_focus_ctrl = (IUsgFocus*)tmp_obj;

	if (b_focus_ctrl == NULL)
		return;

	int focus_mode;
	int focus_set;
	LONG focal_zones_count;

	focus_mode = FOCUS_MODE_MULTI;
	focus_set = 0;

	b_focus_ctrl->put_CurrentMode(focus_mode);
	b_focus_ctrl->put_FocusSet(focus_mode, focus_set);

	b_focus_ctrl->GetFocalZonesCount(focus_mode, focus_set, &focal_zones_count);

	LONG* arr;
	arr = new LONG[focal_zones_count];

	for (int i1 = 0; i1 < focal_zones_count; i1++)
		arr[i1] = 0;

	arr[0] = 1;

	b_focus_ctrl->SetFocusState(focus_mode, focus_set, focal_zones_count, arr);

	delete[] arr;

	SAFE_RELEASE(b_focus_ctrl);
}

int CsampleDlg::B_FocusGet()
{
	if (b_focus_ctrl == NULL)
		return 0;

	LONG focus_mode = 0;
	LONG focus_set = 0;
	LONG focal_zones_count = 0;

	b_focus_ctrl->get_CurrentMode(&focus_mode);
	b_focus_ctrl->get_FocusSet(focus_mode, &focus_set);
	b_focus_ctrl->GetFocalZonesCount(focus_mode, focus_set, &focal_zones_count);

	// find the index of first active focus zone
	int focus_zone_idx = -1;
	LONG* arr;
	arr = new LONG[focal_zones_count];
	b_focus_ctrl->GetFocusState(focus_mode, focus_set, focal_zones_count, arr);
	for (int i1 = 0; i1 < focal_zones_count; i1++)
	{
		if (arr[i1] != 0)
		{
			focus_zone_idx = i1;
			break;
		}
	}
	delete[] arr;

	if (focus_zone_idx < 0)
		return 0;

	FOCAL_ZONE zone;
	b_focus_ctrl->GetFocalZone(focus_mode, focus_set, focus_zone_idx, &zone);
	return zone.nFocusPoint;
}

// update displayed B focus label value
void CsampleDlg::B_FocusUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_FocusUpdateGUI();
}

// shift B focus
void CsampleDlg::B_FocusSetPrevNext(int dir)
{
	if (b_focus_ctrl == NULL) return;

	LONG focus_mode = 0;
	LONG focus_set = 0;
	LONG focal_zones_count = 0;

	b_focus_ctrl->get_CurrentMode(&focus_mode);
	b_focus_ctrl->get_FocusSet(focus_mode, &focus_set);
	b_focus_ctrl->GetFocalZonesCount(focus_mode, focus_set, &focal_zones_count);

	// find the index of first active focus zone
	int focus_zone_idx = -1;
	LONG* arr;
	arr = new LONG[focal_zones_count];
	b_focus_ctrl->GetFocusState(focus_mode, focus_set, focal_zones_count, arr);
	for (int i1 = 0; i1 < focal_zones_count; i1++)
	{
		if (arr[i1] != 0)
		{
			focus_zone_idx = i1;
			break;
		}
	}

	if (focus_zone_idx >= 0)
	{
		focus_zone_idx += dir;
		if ((focus_zone_idx >= 0) && (focus_zone_idx < focal_zones_count))
		{
			for (int i1 = 0; i1 < focal_zones_count; i1++)
				arr[i1] = 0;
			arr[focus_zone_idx] = 1;
			b_focus_ctrl->SetFocusState(focus_mode, focus_set, focal_zones_count, arr);
		}
	}

	delete[] arr;

} // void B_FocusSetPrevNext

// --------------------------------------------------------
bool CsampleDlg::B_ChangeScanDirectionGet()
{
	if (b_image_orientation_ctrl == NULL)
		return false;
	LONG val;
	b_image_orientation_ctrl->get_Mirror(&val);
	if (val == 1)
		return true;
	return false;
}

void CsampleDlg::B_ChangeScanDirectionSet(bool val)
{
	if (change_scan_direction_updating_gui)
		return;
	if (data_view == NULL)
		return;
	bool val2 = B_ChangeScanDirectionGet();
	if (val && !val2)
		b_image_orientation_ctrl->put_Mirror(1);
	else if (!val && val2)
		b_image_orientation_ctrl->put_Mirror(0);
}

void CsampleDlg::B_ChangeScanDirectionUpdateGUI()
{
	change_scan_direction_updating_gui = true;
	if (m_b_controls != NULL)
		m_b_controls->B_ChangeScanDirectionUpdateGui();
	change_scan_direction_updating_gui = false;
}

// --------------------------------------------------------

int CsampleDlg::B_RotationAngleGet()
{
	if (b_image_orientation_ctrl == NULL)
		return 0;
	tagImageRotate val;
	b_image_orientation_ctrl->get_Rotate(&val);
	if (val == IMAGE_ROTATE_NONE)
		return 0;
	else if (val == IMAGE_ROTATE_90CCW)
		return 90;
	else if (val == IMAGE_ROTATE_180CCW)
		return 180;
	else if (val == IMAGE_ROTATE_270CCW)
		return 270;
	return 0;
}

// --------------------------------------------------------

bool CsampleDlg::B_SteeringAngleAvailable()
{
	return (b_steering_angle_ctrl != NULL);
}

void CsampleDlg::B_SteeringAngleUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->B_SteeringAngleUpdateGUI();
}

LONG CsampleDlg::B_SteeringAngleGet()
{
	LONG val = 0;
	if (b_steering_angle_ctrl != NULL)
		b_steering_angle_ctrl->get_Current(&val);
	return val;
}

void CsampleDlg::B_SteeringAngleSetPrevNext(int dir)
{
	CtrlSetPrevNext(b_steering_angle_ctrl, dir);
}

// --------------------------------------------------------
bool CsampleDlg::WideViewAngleAvailable()
{
	return (wideview_angle_ctrl != NULL);
}

void CsampleDlg::WideViewAngleUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->WideViewAngleUpdateGUI();
}

LONG CsampleDlg::WideViewAngleGet()
{
	LONG val = 0;
	if (wideview_angle_ctrl != NULL)
		wideview_angle_ctrl->get_Current(&val);
	return val;
}

void CsampleDlg::WideViewAngleSetPrevNext(int dir)
{
	CtrlSetPrevNext(wideview_angle_ctrl, dir);
}

// --------------------------------------------------------

bool CsampleDlg::CompoundAngleAvailable()
{
	return (compound_angle_ctrl != NULL);
}

void CsampleDlg::CompoundAngleUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->CompoundAngleUpdateGUI();
}

LONG CsampleDlg::CompoundAngleGet()
{
	LONG val = 0;
	if (compound_angle_ctrl != NULL)
		compound_angle_ctrl->get_Current(&val);
	return val;
}

void CsampleDlg::CompoundAngleSetPrevNext(int dir)
{
	CtrlSetPrevNext(compound_angle_ctrl, dir);
}

// --------------------------------------------------------

bool CsampleDlg::CompoundFramesAvailable()
{
	return (compound_frames_ctrl != NULL);
}

void CsampleDlg::CompoundFramesUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->CompoundFramesUpdateGUI();
}

LONG CsampleDlg::CompoundFramesGet()
{
	LONG val = 0;
	if (compound_frames_ctrl != NULL)
		compound_frames_ctrl->get_Current(&val);
	return val;
}

void CsampleDlg::CompoundFramesSetPrevNext(int dir)
{
	CtrlSetPrevNext(compound_frames_ctrl, dir);
}

// --------------------------------------------------------

void CsampleDlg::CompoundSubframeCheckRange()
{
	if (compound_frames_ctrl == NULL) return;
	LONG val_cur;
	compound_frames_ctrl->get_Current(&val_cur);
	int val;
	val = m_nSubFrameIndex;
	if (val >= val_cur)
		val = val_cur - 1;
	if (val < 0)
		val = 0;
	if (m_nSubFrameIndex != val)
	{
		m_nSubFrameIndex = val;
		UpdateBitmap();
	}
}

void CsampleDlg::CompoundSubframeUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->CompoundSubframeUpdateGUI();
}

int CsampleDlg::CompoundSubframeGet()
{
	CompoundSubframeCheckRange();
	return m_nSubFrameIndex;
}

void CsampleDlg::CompoundSubframeSetPrevNext(int dir)
{
	int val;
	val = m_nSubFrameIndex;
	if (dir > 0)
		val++;
	if (dir < 0)
		val--;

	LONG val_cur;
	compound_frames_ctrl->get_Current(&val_cur);
	if (val >= val_cur)
		val = val_cur - 1;
	if (val < 0)
		val = 0;
	m_nSubFrameIndex = val;
}

// --------------------------------------------------------

// update displayed sampling rate
void CsampleDlg::SamplingRateUpdateGUI()
{
	if (m_rf_controls != NULL)
		m_rf_controls->RF_SamplingRateUpdateGui();
}

bool CsampleDlg::SamplingRateAvailable()
{
	return (sampling_rate_ctrl != NULL);
}

bool CsampleDlg::SamplingRateAutoGet()
{
	return m_sampling_rate_auto;
}

// if is set 0, this means automatic sampling rate
void CsampleDlg::SamplingRateAutoSet(bool val)
{
	int tmp_val = SAMPLING_RATE_AUTO_VAL;
	m_sampling_rate_auto = val;
	if (val)
		tmp_val = SAMPLING_RATE_AUTO_VAL;
	else
	{
		int tmp_val = m_sampling_rate_val;
		if (tmp_val == SAMPLING_RATE_AUTO_VAL)
		{
			tmp_val = SAMPLING_RATE_NON_AUTO_VAL;
			m_sampling_rate_val = tmp_val;
		}
	}

	if (sampling_rate_ctrl != NULL)
		sampling_rate_ctrl->put_Current(tmp_val);
}

void CsampleDlg::SamplingRateSet(LONG val)
{
	if (m_sampling_rate_auto)
		return;
	if (val == SAMPLING_RATE_AUTO_VAL)
		return;
	m_sampling_rate_val = val;
	if (sampling_rate_ctrl != NULL)
		sampling_rate_ctrl->put_Current(val);
}

LONG CsampleDlg::SamplingRateGet()
{
	if (m_sampling_rate_auto == false)
	{
		LONG val = SAMPLING_RATE_NON_AUTO_VAL;
		if (sampling_rate_ctrl != NULL)
			sampling_rate_ctrl->get_Current(&val);
	}
	return m_sampling_rate_val;
}

void CsampleDlg::SamplingRateGetValues(CArray<LONG>& arr)
{
	if (sampling_rate_ctrl == NULL) return;

	LONG val_count;
	IUsgValues* usg_values = NULL;
	sampling_rate_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (int i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		arr.Add(item.lVal);
		VariantClear(&item);
	}

	SAFE_RELEASE(usg_values);
}

// --------------------------------------------------------

BOOL CsampleDlg::OnQueryEndSession()
{
	if (!__super::OnQueryEndSession())
		return FALSE;

	return TRUE;
}

// ations when Windows session is ending
void CsampleDlg::OnEndSession(BOOL bEnding)
{
	__super::OnEndSession(bEnding);

	ReleaseUsgControls(true);
	StopReading();
}

void CsampleDlg::UpdateBitmap()
{
	PostMessage(WM_MESSAGE_UPDATE_BITMAP, 0, 0);
}

LRESULT CsampleDlg::OnUpdateBitmapMessage(WPARAM w, LPARAM l)
{
	w; l;
	LRESULT lRetValue = 0;
	do
	{
		UpdateAlphaBitmap();
	} while (false);
	return lRetValue;
}

// draw scale lines and maybe other graphics (alpha bitmap) over ultrasound image
void CsampleDlg::UpdateAlphaBitmap()
{
	if (mixer_control == NULL) return;
	EnterCriticalSection(&paint_cs);

	if (paint_hdc == NULL)
	{
		paint_hdc = CreateCompatibleDC(::GetDC(usg_wnd));
		paint_hbmp = CreateCompatibleBitmap(::GetDC(usg_wnd), img_w, img_h);
		SelectObject(paint_hdc, paint_hbmp);
	}


	tagUsgMixingBitmap BmpParams;
	BmpParams.clrSrcKey = 0;
	BmpParams.fAlpha = 1;
	BmpParams.rcSrc.left = 0;
	BmpParams.rcSrc.top = 0;
	BmpParams.rcSrc.right = img_w;
	BmpParams.rcSrc.bottom = img_h;
	BmpParams.rcDest.left = img_x;
	BmpParams.rcDest.top = img_y;
	BmpParams.rcDest.right = img_x + img_w;
	BmpParams.rcDest.bottom = img_y + img_h;
	BmpParams.dwFlags = UsgMixingBitmap_SrcColorKey | UsgMixingBitmap_hDC;
	BmpParams.hdc = paint_hdc;


	// fill everything with black color in order to have transparent mixed image
	FillRect(paint_hdc, &(BmpParams.rcSrc), (HBRUSH)GetStockObject(BLACK_BRUSH));

	SelectObject(paint_hdc, GetStockObject(DC_PEN));
	// SelectObject(paint_hdc, GetStockObject(DC_BRUSH));
	SelectObject(paint_hdc, GetStockObject(NULL_BRUSH));

	tagRECT rect1;
	rect1.left = 0;
	rect1.top = 0;
	rect1.right = rect1.left + img_w - 1;
	rect1.bottom = rect1.top + img_h - 1;

	// draw B mode scale lines


	ULONG sc_mode = 0;
	data_view->get_ScanMode(&sc_mode);
	if (sc_mode == SCAN_MODE_BCFM) // BCFM mode
		DrawCDImage(paint_hdc, rect1.left, rect1.top, rect1.right, rect1.bottom);
	else if (sc_mode == SCAN_MODE_BPW) // BPW mode
		DrawBPWImage(paint_hdc, rect1.left, rect1.top, rect1.right, rect1.bottom);
	else // B mode
		DrawBImage(paint_hdc, rect1.left, rect1.top, rect1.right, rect1.bottom);

	LeaveCriticalSection(&paint_cs);

	// set image to mixer control that will paint passed image over ultrasound
	mixer_control->SetAlphaBitmap(&BmpParams);
}

int round2int(float r)
{
	return (int)((r >= 0.0) ? floor(r + 0.5) : ceil(r - 0.5));
}

// draw transparent image over B mode ultrasound
void CsampleDlg::DrawBImage(HDC& hdc, int x1, int y1, int x2, int y2)
{
	// SetDCBrushColor(hdc, RGB(255,0,0));

	SetDCPenColor(hdc, RGB(255, 0, 0));

	// draw lines to see image bounds
	// MoveToEx(hdc, x1, y1, NULL);
	// LineTo(hdc, x2, y1);
	// LineTo(hdc, x2, y2);
	// LineTo(hdc, x1, y2);
	// LineTo(hdc, x1, y1);

	if (image_properties_b == NULL)
		return;

	POINT probe_center_pnt;
	image_properties_b->GetOrigin(&probe_center_pnt, PIXELS_ORIGIN_OUTPUTRECT, 0);

	// draw ellipse at probe coordinate system center (0,0)
	//SetDCPenColor(hdc, RGB(255,0,0));
	//Ellipse(hdc, probe_center_pnt.x-2, probe_center_pnt.y-2, probe_center_pnt.x+4, probe_center_pnt.y+4);

	// resolution - pixels per meter
	tagImageResolution resolution;
	image_properties_b->GetResolution(&resolution, 0);


	// begin: paint scan direction marker
	int marker_x;
	int marker_y;
	int marker_r;
	int marker_dist;
	marker_dist = 20;
	marker_x = marker_dist;
	marker_y = marker_dist;
	marker_r = 5;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0)
		{
			marker_x = marker_dist;
			marker_y = marker_dist;
		}
		else if (r == 90)
		{
			marker_x = marker_dist;
			marker_y = y2 - marker_dist;
		}
		else if (r == 180)
		{
			marker_x = x2 - marker_dist;
			marker_y = y2 - marker_dist;
		}
		else if (r == 270)
		{
			marker_x = x2 - marker_dist;
			marker_y = marker_dist;
		}
	}
	else
	{
		if (r == 0)
		{
			marker_x = x2 - marker_dist;
			marker_y = marker_dist;
		}
		else if (r == 90)
		{
			marker_x = marker_dist;
			marker_y = marker_dist;
		}
		else if (r == 180)
		{
			marker_x = marker_dist;
			marker_y = y2 - marker_dist;
		}
		else if (r == 270)
		{
			marker_x = x2 - marker_dist;
			marker_y = y2 - marker_dist;
		}
	}

	SetDCPenColor(hdc, RGB(255, 255, 255));
	SelectObject(hdc, GetStockObject(WHITE_BRUSH));
	Ellipse(hdc, marker_x - marker_r, marker_y - marker_r, marker_x + marker_r, marker_y + marker_r);
	SelectObject(hdc, GetStockObject(NULL_BRUSH));

	// end: paint scan direction marker

	SetDCPenColor(hdc, RGB(0, 255, 255));

	// draw vertical scale line (ticks every 10 mm)
	float tmp_y1;
	tmp_y1 = (float)(probe_center_pnt.y);
	while (tmp_y1 < (float)y2)
	{
		MoveToEx(hdc, x1, round2int(tmp_y1), NULL);
		LineTo(hdc, x1 + 5, round2int(tmp_y1));
		tmp_y1 = tmp_y1 + (float)resolution.nYPelsPerUnit / 100;
	}

	// draw horizontal scale line (ticks every 10 mm)
	float tmp_x1;
	tmp_x1 = (float)x1;
	while (tmp_x1 < (float)x2)
	{
		MoveToEx(hdc, round2int(tmp_x1), y2, NULL);
		LineTo(hdc, round2int(tmp_x1), y2 - 5);
		tmp_x1 = tmp_x1 + (float)resolution.nXPelsPerUnit / 100;
	}

	int wnd_line1_num_x, wnd_line1_num_y;
	int wnd_line2_num_x, wnd_line2_num_y;
	int wnd_depth1_num_x, wnd_depth1_num_y;
	int wnd_depth2_num_x, wnd_depth2_num_y;

	if (m_pUsgWindowRF && scan_line_properties_b && draw_rf_window)
	{

		SetDCPenColor(hdc, RGB(0, 255, 255));

		LONG nStartLine, nEndLine, nStartDepth, nEndDepth;
		//		FLOAT m_line1_x1, m_line1_y1, m_line1_x2, m_line1_y2;
		//		FLOAT m_line2_x1, m_line2_y1, m_line2_x2, m_line2_y2;
		m_pUsgWindowRF->GetWindow(&nStartLine, &nEndLine, &nStartDepth, &nEndDepth);

		int nLinesNumber = nEndLine - nStartLine + 1;
		FLOAT* pCoordinates = new FLOAT[nLinesNumber * 4];
		int i;
		for (i = 0; i < nLinesNumber; i++)
		{
			// get line coordinates in meters
			scan_line_properties_b->GetCoordinates4(i + nStartLine, m_nSubFrameIndex, (pCoordinates + i * 4 + 0), (pCoordinates + i * 4 + 1), (pCoordinates + i * 4 + 2), (pCoordinates + i * 4 + 3), (FLOAT)nStartDepth / 1000, (FLOAT)nEndDepth / 1000);

			// and convert coordinates into pixels
			image_properties_b->UnitsToPixels(*(pCoordinates + i * 4 + 0), *(pCoordinates + i * 4 + 1), (pCoordinates + i * 4 + 0), (pCoordinates + i * 4 + 1), PIXELS_ORIGIN_OUTPUTRECT);
			image_properties_b->UnitsToPixels(*(pCoordinates + i * 4 + 2), *(pCoordinates + i * 4 + 3), (pCoordinates + i * 4 + 2), (pCoordinates + i * 4 + 3), PIXELS_ORIGIN_OUTPUTRECT);
		}

		// paint RF window line/depth values
		{
			SetBkColor(hdc, RGB(0, 0, 0));
			SetTextColor(hdc, RGB(0, 255, 255));
			CString str = L"";
			int line1_val, line2_val;
			line1_val = nStartLine + 1;  // +1 to show window line numbers starting from 1
			line2_val = nEndLine + 1;

			//---
			// window line1
			wnd_line1_num_x = round2int(*(pCoordinates + 0 * 4 + 0));
			wnd_line1_num_y = round2int(*(pCoordinates + 0 * 4 + 1));
			str.Format(L"%d", line1_val);

			wnd_line1_num_x -= 5;
			if (wnd_line1_num_x < 0) wnd_line1_num_x = 0;
			if ((wnd_line1_num_x + 60) > 512) wnd_line1_num_x = 512 - 60;

			wnd_line1_num_y -= 30;
			if (wnd_line1_num_y < 0) wnd_line1_num_y = 0;
			if ((wnd_line1_num_y + 20) > 512)
				wnd_line1_num_y = 512 - 20;
			if ((wnd_line1_num_x < 30) && (wnd_line1_num_y > (512 - 60))) wnd_line1_num_x = 30;

			TextOut(hdc, wnd_line1_num_x, wnd_line1_num_y, str, str.GetLength());
			//---

			//---
			// window line2
			wnd_line2_num_x = round2int(*(pCoordinates + (nLinesNumber - 1) * 4 + 0));
			wnd_line2_num_y = round2int(*(pCoordinates + (nLinesNumber - 1) * 4 + 1));
			str.Format(L"%d", line2_val);

			wnd_line2_num_x -= 5;
			if (wnd_line2_num_x < 0) wnd_line2_num_x = 0;
			if (!is_mirror)
			{
				if (wnd_line2_num_x < (wnd_line1_num_x + 30))
					wnd_line2_num_x = wnd_line1_num_x + 30;
			}
			else
			{
				if (wnd_line1_num_x < (wnd_line2_num_x + 30))
					wnd_line1_num_x = wnd_line2_num_x + 30;
			}
			if ((wnd_line2_num_x + 30) > 512) wnd_line2_num_x = 512 - 30;

			wnd_line2_num_y -= 30;
			if (wnd_line2_num_y < 0) wnd_line2_num_y = 0;
			if ((wnd_line2_num_y + 20) > 512) wnd_line2_num_y = 512 - 20;

			TextOut(hdc, wnd_line2_num_x, wnd_line2_num_y, str, str.GetLength());
			//---

			//---
			// window depth1
			wnd_depth1_num_x = round2int(*(pCoordinates + 0 * 4 + 0));
			wnd_depth1_num_y = round2int(*(pCoordinates + 0 * 4 + 1));
			str.Format(L"%d", nStartDepth);

			if (!is_mirror)
				wnd_depth1_num_x -= 30;
			else
				wnd_depth1_num_x += 15;
			if (wnd_depth1_num_x < 0) wnd_depth1_num_x = 0;
			if (wnd_depth1_num_x > (512 - 20)) wnd_depth1_num_x = (512 - 20);

			wnd_depth1_num_y -= 10;
			if (wnd_depth1_num_y < 0) wnd_depth1_num_y = 0;
			if ((wnd_depth1_num_x == 0) && (wnd_depth1_num_y == 0)) wnd_depth1_num_y = wnd_line1_num_y + 25; // move depth number below line1 number
			if ((wnd_depth1_num_y + 40) > 512) wnd_depth1_num_y = 512 - 40;
			TextOut(hdc, wnd_depth1_num_x, wnd_depth1_num_y, str, str.GetLength());
			//---

			//---
			// window depth2
			wnd_depth2_num_x = round2int(*(pCoordinates + 0 * 4 + 2));
			wnd_depth2_num_y = round2int(*(pCoordinates + 0 * 4 + 3));
			str.Format(L"%d", nEndDepth);

			if (!is_mirror)
				wnd_depth2_num_x -= 30;
			else
				wnd_depth2_num_x += 15;
			if (wnd_depth2_num_x < 0) wnd_depth2_num_x = 0;
			if (wnd_depth2_num_x > (512 - 20)) wnd_depth2_num_x = (512 - 20);

			wnd_depth2_num_y -= 10;
			if (wnd_depth2_num_y < 0) wnd_depth2_num_y = 0;
			if ((wnd_depth2_num_y + 20) > 512) wnd_depth2_num_y = 512 - 20;
			TextOut(hdc, wnd_depth2_num_x, wnd_depth2_num_y, str, str.GetLength());
			//---
		}

		// paint RF window
		int nX1, nY1, nY2, nX2;
		nX1 = round2int(*(pCoordinates + 0 * 4 + 2));
		nY1 = round2int(*(pCoordinates + 0 * 4 + 3));
		MoveToEx(hdc, nX1, nY1, NULL);
		i = 0;
		while (i < nLinesNumber)
		{
			nX2 = round2int(*(pCoordinates + i * 4 + 0));
			nY2 = round2int(*(pCoordinates + i * 4 + 1));
			if ((nX1 != nX2) || (nY1 != nY2))
			{
				LineTo(hdc, nX2, nY2);
				nX1 = nX2;
				nY1 = nY2;
			}
			i++;
		}
		i = nLinesNumber - 1;
		while (i >= 0)
		{
			nX2 = round2int(*(pCoordinates + i * 4 + 2));
			nY2 = round2int(*(pCoordinates + i * 4 + 3));
			if ((nX1 != nX2) || (nY1 != nY2))
			{
				LineTo(hdc, nX2, nY2);
				nX1 = nX2;
				nY1 = nY2;
			}

			// LineTo(hdc, round2int(*(pCoordinates + i * 4 + 2)), round2int(*(pCoordinates + i * 4 + 3)));
			i--;
		}

		if (!using_regs_line_mode)
		{
			// draw RF line position
			HGDIOBJ original = NULL;

			// save the original object
			HPEN hPen = CreatePen(PS_DOT, 1, RGB(255, 255, 0));
			original = SelectObject(hdc, hPen);

			SetBkColor(hdc, RGB(0, 0, 0));

			// SetDCPenColor(hdc, RGB(255,255,0));
			m_nLineIndex = min(nLinesNumber - 1, max(0, m_nLineIndex));

			{
				// paint RF line number
				int x, y;
				x = round2int(*(pCoordinates + m_nLineIndex * 4 + 2));
				y = round2int(*(pCoordinates + m_nLineIndex * 4 + 3));
				CString str = L"";
				str.Format(L"%d", m_nLineIndex + 1);
				SetBkColor(hdc, RGB(0, 0, 0));
				SetTextColor(hdc, RGB(255, 255, 0));
				x -= 5;
				if (x < 0) x = 0;
				if (x > (512 - 30))
					x = 512 - 30;

				y += 5;
				if (y < 0) y = 0;

				if ((y + 20) > 512)
				{
					y = 512 - 20;
					x += 10;
					if (x > (512 - 30))
						x = 512 - 30;
					if (x < 30) x = 30;
				}
				// if at right bottom we have window line number, move RF line number to the left
				if ((wnd_line2_num_x >= (512 - 30)) && (wnd_line2_num_y >= (512 - 40)) && (x >= (512 - 60)))
					x = 512 - 60;

				TextOut(hdc, x, y, str, str.GetLength());
			}

			// paint RF line inside RF window
			MoveToEx(hdc, round2int(*(pCoordinates + m_nLineIndex * 4 + 0)), round2int(*(pCoordinates + m_nLineIndex * 4 + 1)), NULL);
			LineTo(hdc, round2int(*(pCoordinates + m_nLineIndex * 4 + 2)), round2int(*(pCoordinates + m_nLineIndex * 4 + 3)));

			SelectObject(hdc, original);
			DeleteObject(hPen);
		}

		// begin: paint markers of lines that are written to device using "Write"
		if ((scan_line_properties_b != NULL) && (image_properties_b != NULL) && using_regs_line_mode)
		{
			LONG nStartLine, nEndLine, nStartDepth, nEndDepth;
			nStartLine = nEndLine = nStartDepth = nEndDepth = 0;
			if (m_pUsgWindowRF)
				m_pUsgWindowRF->GetWindow(&nStartLine, &nEndLine, &nStartDepth, &nEndDepth);

			int regs_line1_text_x = 0;
			if (regs_line1_idx >= 0)
			{
				HGDIOBJ original = NULL;
				HPEN hPen = CreatePen(PS_DOT, 1, RGB(34, 177, 76));
				original = SelectObject(hdc, hPen);
				SetBkColor(hdc, RGB(0, 0, 0));

				// paint line
				FLOAT rx1pt, ry1pt, rx2pt, ry2pt;
				rx1pt = *(pCoordinates + regs_line1_idx * 4 + 0);
				ry1pt = *(pCoordinates + regs_line1_idx * 4 + 1);
				rx2pt = *(pCoordinates + regs_line1_idx * 4 + 2);
				ry2pt = *(pCoordinates + regs_line1_idx * 4 + 3);
				MoveToEx(hdc, round2int(rx1pt), round2int(ry1pt), NULL);
				LineTo(hdc, round2int(rx2pt), round2int(ry2pt));

				// paint line number
				int x, y;
				x = round2int(rx2pt);
				y = round2int(ry2pt);
				CString str = L"";
				str.Format(L"%d", regs_line1_idx + 1);
				SetBkColor(hdc, RGB(0, 0, 0));
				SetTextColor(hdc, RGB(34, 177, 76));
				x -= 5;
				if (x < 0) x = 0;
				if (x > (512 - 30))
					x = 512 - 30;

				y += 5;
				if (y < 0) y = 0;

				if ((y + 20) > 512)
				{
					y = 512 - 20;
					x += 10;
					if (x > (512 - 30))
						x = 512 - 30;
					if (x < 30) x = 30;
				}
				// if at right bottom we have window line number, move line number to the left
				if ((wnd_line2_num_x >= (512 - 30)) && (wnd_line2_num_y >= (512 - 40)) && (x >= (512 - 60)))
					x = 512 - 60;

				regs_line1_text_x = x;

				TextOut(hdc, x, y, str, str.GetLength());

				SelectObject(hdc, original);
				DeleteObject(hPen);
			}

			if (regs_line2_idx >= 0)
			{
				HGDIOBJ original = NULL;
				HPEN hPen = CreatePen(PS_DOT, 1, RGB(237, 28, 36));
				original = SelectObject(hdc, hPen);
				SetBkColor(hdc, RGB(0, 0, 0));

				// paint line
				FLOAT rx1pt, ry1pt, rx2pt, ry2pt;
				rx1pt = *(pCoordinates + regs_line2_idx * 4 + 0);
				ry1pt = *(pCoordinates + regs_line2_idx * 4 + 1);
				rx2pt = *(pCoordinates + regs_line2_idx * 4 + 2);
				ry2pt = *(pCoordinates + regs_line2_idx * 4 + 3);
				MoveToEx(hdc, round2int(rx1pt), round2int(ry1pt), NULL);
				LineTo(hdc, round2int(rx2pt), round2int(ry2pt));

				// paint line number
				int x, y;
				x = round2int(rx2pt);
				y = round2int(ry2pt);
				CString str = L"";
				str.Format(L"%d", regs_line2_idx + 1);
				SetBkColor(hdc, RGB(0, 0, 0));
				SetTextColor(hdc, RGB(237, 28, 36));
				x -= 5;
				if (x < 0) x = 0;
				// if line 2 text is too close to line 1 text, move it to the right
				if ((x > regs_line1_text_x) && ((regs_line1_text_x + 30) > x))
					x = regs_line1_text_x + 30;
				if (x > (512 - 30))
					x = 512 - 30;

				y += 5;
				if (y < 0) y = 0;

				if ((y + 20) > 512)
				{
					y = 512 - 20;
					x += 10;
					if (x > (512 - 30))
						x = 512 - 30;
					if (x < 30) x = 30;
				}

				// if at right bottom we have window line number, move line number to the left
				if ((wnd_line2_num_x >= (512 - 30)) && (wnd_line2_num_y >= (512 - 40)) && (x >= (512 - 60)))
					x = 512 - 60;

				TextOut(hdc, x, y, str, str.GetLength());

				SelectObject(hdc, original);
				DeleteObject(hPen);
			}

		}
		// end: paint markers of lines that are written to device using "Write"

		delete[] pCoordinates;

	} // if (m_pUsgWindowRF && scan_line_properties_b)

	// draw focus marker
	if (b_focus_ctrl != NULL)
	{
		LONG focus_mode = 0;
		LONG focus_set = 0;
		LONG focal_zones_count = 0;

		b_focus_ctrl->get_CurrentMode(&focus_mode);
		b_focus_ctrl->get_FocusSet(focus_mode, &focus_set);
		b_focus_ctrl->GetFocalZonesCount(focus_mode, focus_set, &focal_zones_count);

		// find the index of first active focus zone
		int focus_zone_idx = -1;
		LONG* arr;
		arr = new LONG[focal_zones_count];
		b_focus_ctrl->GetFocusState(focus_mode, focus_set, focal_zones_count, arr);
		for (int i1 = 0; i1 < focal_zones_count; i1++)
		{
			if (arr[i1] != 0)
			{
				focus_zone_idx = i1;
				break;
			}
		}
		delete[] arr;

		if (focus_zone_idx >= 0)
		{
			FOCAL_ZONE zone;
			b_focus_ctrl->GetFocalZone(focus_mode, focus_set, focus_zone_idx, &zone);

			float ret_x, ret_y;
			image_properties_b->UnitsToPixels(0, (float)zone.nFocusPoint / 1000, &ret_x, &ret_y, PIXELS_ORIGIN_OUTPUTRECT);
			SetDCPenColor(hdc, RGB(255, 255, 100));
			MoveToEx(hdc, x1, round2int(ret_y), NULL);
			LineTo(hdc, x1, round2int(ret_y - 5));
			LineTo(hdc, x1 + 7, round2int(ret_y));
			LineTo(hdc, x1, round2int(ret_y + 5));
			LineTo(hdc, x1, round2int(ret_y));
		}

	} // if (b_focus_ctrl != NULL)

} // void CsampleDlg::DrawBImage

void CsampleDlg::DrawCDImage(HDC& hdc, int x1, int y1, int x2, int y2)
{
	SetDCPenColor(hdc, RGB(255, 0, 0));

	if (image_properties_b == NULL)
		return;

	POINT probe_center_pnt;
	image_properties_b->GetOrigin(&probe_center_pnt, PIXELS_ORIGIN_OUTPUTRECT, 0);

	// resolution - pixels per meter
	tagImageResolution resolution;
	image_properties_b->GetResolution(&resolution, 0);

	// begin: paint scan direction marker
	int marker_x;
	int marker_y;
	int marker_r;
	int marker_dist;
	marker_dist = 20;
	marker_x = marker_dist;
	marker_y = marker_dist;
	marker_r = 5;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0) { marker_x = marker_dist;      marker_y = marker_dist; }
		else if (r == 90) { marker_x = marker_dist;      marker_y = y2 - marker_dist; }
		else if (r == 180) { marker_x = x2 - marker_dist; marker_y = y2 - marker_dist; }
		else if (r == 270) { marker_x = x2 - marker_dist; marker_y = marker_dist; }
	}
	else
	{
		if (r == 0) { marker_x = x2 - marker_dist; marker_y = marker_dist; }
		else if (r == 90) { marker_x = marker_dist;      marker_y = marker_dist; }
		else if (r == 180) { marker_x = marker_dist;      marker_y = y2 - marker_dist; }
		else if (r == 270) { marker_x = x2 - marker_dist; marker_y = y2 - marker_dist; }
	}

	SetDCPenColor(hdc, RGB(255, 255, 255));
	SelectObject(hdc, GetStockObject(WHITE_BRUSH));
	Ellipse(hdc, marker_x - marker_r, marker_y - marker_r, marker_x + marker_r, marker_y + marker_r);
	SelectObject(hdc, GetStockObject(NULL_BRUSH));
	// end: paint scan direction marker

	SetDCPenColor(hdc, RGB(0, 255, 255));

	// draw vertical scale line (ticks every 10 mm)
	float tmp_y1;
	tmp_y1 = (float)(probe_center_pnt.y);
	while (tmp_y1 < (float)y2)
	{
		MoveToEx(hdc, x1, round2int(tmp_y1), NULL);
		LineTo(hdc, x1 + 5, round2int(tmp_y1));
		tmp_y1 = tmp_y1 + (float)resolution.nYPelsPerUnit / 100;
	}

	// draw horizontal scale line (ticks every 10 mm)
	float tmp_x1;
	tmp_x1 = (float)x1;
	while (tmp_x1 < (float)x2)
	{
		MoveToEx(hdc, round2int(tmp_x1), y2, NULL);
		LineTo(hdc, round2int(tmp_x1), y2 - 5);
		tmp_x1 = tmp_x1 + (float)resolution.nXPelsPerUnit / 100;
	}

	int wnd_line1_num_x = 0, wnd_line1_num_y = 0;
	int wnd_line2_num_x = 0, wnd_line2_num_y = 0;
	int wnd_depth1_num_x = 0, wnd_depth1_num_y = 0;
	int wnd_depth2_num_x = 0, wnd_depth2_num_y = 0;

	if (cd_doppler_window_ctrl && scan_line_properties_cd)
	{
		SetDCPenColor(hdc, RGB(0, 255, 255));

		LONG nStartLine, nEndLine, nStartDepth, nEndDepth;
		cd_doppler_window_ctrl->GetWindow(&nStartLine, &nEndLine, &nStartDepth, &nEndDepth);

		// ------------------------------------------------------------------
		// B image side edges - universal for linear and convex probes.
		// Edge 0 = first B scan line, edge 1 = last B scan line (infinite lines).
		// Linear: both vertical. Convex: slanted rays of the sector.
		// A point (x,y) is inside edge e when
		//   edx[e] * (y - ey0[e]) - edy[e] * (x - ex0[e]) >= 0
		// Fallback (no B line info): left/right side of the output rect.
		// ------------------------------------------------------------------
		FLOAT ex0[2], ey0[2], edx[2], edy[2];
		int nEdges = 2;
		{
			FLOAT pAx = (FLOAT)x1, pAy = (FLOAT)y1, pBx = (FLOAT)x1, pBy = (FLOAT)y2;   // edge 0: start -> end
			FLOAT pCx = (FLOAT)x2, pCy = (FLOAT)y1, pDx = (FLOAT)x2, pDy = (FLOAT)y2;   // edge 1: start -> end

			if (scan_line_properties_b != NULL)
			{
				LONG startLine = 0;
				LONG endLine = 0;
				scan_line_properties_b->GetScanLinesRange(&startLine, &endLine);
				if (endLine > startLine)
				{
					scan_line_properties_b->GetCoordinates4(startLine, 0, &pAx, &pAy, &pBx, &pBy, 0.0f, 0.5f);
					scan_line_properties_b->GetCoordinates4(endLine, 0, &pCx, &pCy, &pDx, &pDy, 0.0f, 0.5f);
					image_properties_b->UnitsToPixels(pAx, pAy, &pAx, &pAy, PIXELS_ORIGIN_OUTPUTRECT);
					image_properties_b->UnitsToPixels(pBx, pBy, &pBx, &pBy, PIXELS_ORIGIN_OUTPUTRECT);
					image_properties_b->UnitsToPixels(pCx, pCy, &pCx, &pCy, PIXELS_ORIGIN_OUTPUTRECT);
					image_properties_b->UnitsToPixels(pDx, pDy, &pDx, &pDy, PIXELS_ORIGIN_OUTPUTRECT);
				}
			}

			ex0[0] = pAx; ey0[0] = pAy; edx[0] = pBx - pAx; edy[0] = pBy - pAy;
			ex0[1] = pCx; ey0[1] = pCy; edx[1] = pDx - pCx; edy[1] = pDy - pCy;

			// orient both edges so that the middle of the B image is inside
			FLOAT refX = (pAx + pBx + pCx + pDx) / 4;
			FLOAT refY = (pAy + pBy + pCy + pDy) / 4;
			for (int e = 0; e < nEdges; e++)
			{
				if ((edx[e] * (refY - ey0[e]) - edy[e] * (refX - ex0[e])) < 0)
				{
					edx[e] = -edx[e];
					edy[e] = -edy[e];
				}
			}
		}

		int nLinesNumber = nEndLine - nStartLine + 1;
		FLOAT* pCoordinates = new FLOAT[nLinesNumber * 4];
		int i;
		for (i = 0; i < nLinesNumber; i++)
		{
			// get line coordinates in meters
			scan_line_properties_cd->GetCoordinates4(i + nStartLine, m_nSubFrameIndex, (pCoordinates + i * 4 + 0), (pCoordinates + i * 4 + 1), (pCoordinates + i * 4 + 2), (pCoordinates + i * 4 + 3), (FLOAT)nStartDepth / 1000, (FLOAT)nEndDepth / 1000);

			// and convert coordinates into pixels
			image_properties_cd->UnitsToPixels(*(pCoordinates + i * 4 + 0), *(pCoordinates + i * 4 + 1), (pCoordinates + i * 4 + 0), (pCoordinates + i * 4 + 1), PIXELS_ORIGIN_OUTPUTRECT);
			image_properties_cd->UnitsToPixels(*(pCoordinates + i * 4 + 2), *(pCoordinates + i * 4 + 3), (pCoordinates + i * 4 + 2), (pCoordinates + i * 4 + 3), PIXELS_ORIGIN_OUTPUTRECT);
		}

		// paint CD window line/depth values
		{
			SetBkColor(hdc, RGB(0, 0, 0));
			SetTextColor(hdc, RGB(0, 255, 255));
			CString str = L"";
			int line1_val, line2_val;
			line1_val = nStartLine + 1;  // +1 to show window line numbers starting from 1
			line2_val = nEndLine + 1;

			FLOAT px, py;
			int e;

			//---
			// window line1 (point moved onto the B edge if it is outside)
			px = *(pCoordinates + 0 * 4 + 0);
			py = *(pCoordinates + 0 * 4 + 1);
			for (e = 0; e < nEdges; e++)
			{
				FLOAT d = edx[e] * (py - ey0[e]) - edy[e] * (px - ex0[e]);
				FLOAT len2 = edx[e] * edx[e] + edy[e] * edy[e];
				if ((d < 0) && (len2 > 0)) { px += edy[e] * d / len2; py -= edx[e] * d / len2; }
			}
			wnd_line1_num_x = round2int(px);
			wnd_line1_num_y = round2int(py);
			str.Format(L"%d", line1_val);

			wnd_line1_num_x -= 5;
			if (wnd_line1_num_x < 0) wnd_line1_num_x = 0;
			if ((wnd_line1_num_x + 60) > 512) wnd_line1_num_x = 512 - 60;

			wnd_line1_num_y -= 30;
			if (wnd_line1_num_y < 0) wnd_line1_num_y = 0;
			if ((wnd_line1_num_y + 20) > 512)
				wnd_line1_num_y = 512 - 20;
			if ((wnd_line1_num_x < 30) && (wnd_line1_num_y > (512 - 60))) wnd_line1_num_x = 30;

			TextOut(hdc, wnd_line1_num_x, wnd_line1_num_y, str, str.GetLength());
			//---

			//---
			// window line2
			px = *(pCoordinates + (nLinesNumber - 1) * 4 + 0);
			py = *(pCoordinates + (nLinesNumber - 1) * 4 + 1);
			for (e = 0; e < nEdges; e++)
			{
				FLOAT d = edx[e] * (py - ey0[e]) - edy[e] * (px - ex0[e]);
				FLOAT len2 = edx[e] * edx[e] + edy[e] * edy[e];
				if ((d < 0) && (len2 > 0)) { px += edy[e] * d / len2; py -= edx[e] * d / len2; }
			}
			wnd_line2_num_x = round2int(px);
			wnd_line2_num_y = round2int(py);
			str.Format(L"%d", line2_val);

			wnd_line2_num_x -= 5;
			if (wnd_line2_num_x < 0) wnd_line2_num_x = 0;
			if (!is_mirror)
			{
				if (wnd_line2_num_x < (wnd_line1_num_x + 30))
					wnd_line2_num_x = wnd_line1_num_x + 30;
			}
			else
			{
				if (wnd_line1_num_x < (wnd_line2_num_x + 30))
					wnd_line1_num_x = wnd_line2_num_x + 30;
			}
			if ((wnd_line2_num_x + 30) > 512) wnd_line2_num_x = 512 - 30;

			wnd_line2_num_y -= 30;
			if (wnd_line2_num_y < 0) wnd_line2_num_y = 0;
			if ((wnd_line2_num_y + 20) > 512) wnd_line2_num_y = 512 - 20;

			TextOut(hdc, wnd_line2_num_x, wnd_line2_num_y, str, str.GetLength());
			//---

			//---
			// window depth1
			px = *(pCoordinates + 0 * 4 + 0);
			py = *(pCoordinates + 0 * 4 + 1);
			for (e = 0; e < nEdges; e++)
			{
				FLOAT d = edx[e] * (py - ey0[e]) - edy[e] * (px - ex0[e]);
				FLOAT len2 = edx[e] * edx[e] + edy[e] * edy[e];
				if ((d < 0) && (len2 > 0)) { px += edy[e] * d / len2; py -= edx[e] * d / len2; }
			}
			wnd_depth1_num_x = round2int(px);
			wnd_depth1_num_y = round2int(py);
			str.Format(L"%d", nStartDepth);

			if (!is_mirror)
				wnd_depth1_num_x -= 30;
			else
				wnd_depth1_num_x += 15;
			if (wnd_depth1_num_x < 0) wnd_depth1_num_x = 0;
			if (wnd_depth1_num_x > (512 - 20)) wnd_depth1_num_x = (512 - 20);

			wnd_depth1_num_y -= 10;
			if (wnd_depth1_num_y < 0) wnd_depth1_num_y = 0;
			if ((wnd_depth1_num_x == 0) && (wnd_depth1_num_y == 0)) wnd_depth1_num_y = wnd_line1_num_y + 25; // move depth number below line1 number
			if ((wnd_depth1_num_y + 40) > 512) wnd_depth1_num_y = 512 - 40;
			TextOut(hdc, wnd_depth1_num_x, wnd_depth1_num_y, str, str.GetLength());
			//---

			//---
			// window depth2
			px = *(pCoordinates + 0 * 4 + 2);
			py = *(pCoordinates + 0 * 4 + 3);
			for (e = 0; e < nEdges; e++)
			{
				FLOAT d = edx[e] * (py - ey0[e]) - edy[e] * (px - ex0[e]);
				FLOAT len2 = edx[e] * edx[e] + edy[e] * edy[e];
				if ((d < 0) && (len2 > 0)) { px += edy[e] * d / len2; py -= edx[e] * d / len2; }
			}
			wnd_depth2_num_x = round2int(px);
			wnd_depth2_num_y = round2int(py);
			str.Format(L"%d", nEndDepth);

			if (!is_mirror)
				wnd_depth2_num_x -= 30;
			else
				wnd_depth2_num_x += 15;
			if (wnd_depth2_num_x < 0) wnd_depth2_num_x = 0;
			if (wnd_depth2_num_x > (512 - 20)) wnd_depth2_num_x = (512 - 20);

			wnd_depth2_num_y -= 10;
			if (wnd_depth2_num_y < 0) wnd_depth2_num_y = 0;
			if ((wnd_depth2_num_y + 20) > 512) wnd_depth2_num_y = 512 - 20;
			TextOut(hdc, wnd_depth2_num_x, wnd_depth2_num_y, str, str.GetLength());
			//---
		}

		// paint CD window (clipped to B image)
		// Outline goes: line starts 0..n-1, then line ends n-1..0, then back to start of line 0.
		// Each outline edge is clipped by both B edges. Where a point is moved onto a B edge,
		// its position along that edge (u) is remembered, so the cut side can be closed
		// with a line along the B edge from uMin to uMax (slanted for convex, vertical for linear).
		{
			FLOAT uMin[2] = { 1e9f, 1e9f };
			FLOAT uMax[2] = { -1e9f, -1e9f };
			int nPts = nLinesNumber * 2;
			int k, e;
			for (k = 0; k < nPts; k++)
			{
				int k2 = (k + 1) % nPts;
				FLOAT sx, sy, ex, ey;

				if (k < nLinesNumber) { sx = pCoordinates[k * 4 + 0]; sy = pCoordinates[k * 4 + 1]; }
				else { sx = pCoordinates[(nPts - 1 - k) * 4 + 2]; sy = pCoordinates[(nPts - 1 - k) * 4 + 3]; }

				if (k2 < nLinesNumber) { ex = pCoordinates[k2 * 4 + 0]; ey = pCoordinates[k2 * 4 + 1]; }
				else { ex = pCoordinates[(nPts - 1 - k2) * 4 + 2]; ey = pCoordinates[(nPts - 1 - k2) * 4 + 3]; }

				bool visible = true;
				for (e = 0; (e < nEdges) && visible; e++)
				{
					FLOAT ds = edx[e] * (sy - ey0[e]) - edy[e] * (sx - ex0[e]);
					FLOAT de = edx[e] * (ey - ey0[e]) - edy[e] * (ex - ex0[e]);
					FLOAT len2 = edx[e] * edx[e] + edy[e] * edy[e];

					if ((ds < 0) && (de < 0))
					{
						visible = false;   // edge completely outside
					}
					else if (ds < 0)
					{
						FLOAT t = ds / (ds - de);
						sx += (ex - sx) * t;
						sy += (ey - sy) * t;
						FLOAT u = ((sx - ex0[e]) * edx[e] + (sy - ey0[e]) * edy[e]) / len2;
						if (u < uMin[e]) uMin[e] = u;
						if (u > uMax[e]) uMax[e] = u;
					}
					else if (de < 0)
					{
						FLOAT t = de / (de - ds);
						ex += (sx - ex) * t;
						ey += (sy - ey) * t;
						FLOAT u = ((ex - ex0[e]) * edx[e] + (ey - ey0[e]) * edy[e]) / len2;
						if (u < uMin[e]) uMin[e] = u;
						if (u > uMax[e]) uMax[e] = u;
					}
				}
				if (!visible)
					continue;

				MoveToEx(hdc, round2int(sx), round2int(sy), NULL);
				LineTo(hdc, round2int(ex), round2int(ey));
			}

			// close the cut sides along the B image edges
			for (e = 0; e < nEdges; e++)
			{
				if (uMin[e] < uMax[e])
				{
					MoveToEx(hdc, round2int(ex0[e] + edx[e] * uMin[e]), round2int(ey0[e] + edy[e] * uMin[e]), NULL);
					LineTo(hdc, round2int(ex0[e] + edx[e] * uMax[e]), round2int(ey0[e] + edy[e] * uMax[e]));
				}
			}
		}

		if (!using_regs_line_mode)
		{
			// draw CD line position
			HGDIOBJ original = NULL;

			// save the original object
			HPEN hPen = CreatePen(PS_DOT, 1, RGB(255, 255, 0));
			original = SelectObject(hdc, hPen);

			SetBkColor(hdc, RGB(0, 0, 0));

			m_nLineIndexCD = min(nLinesNumber - 1, max(0, m_nLineIndexCD));

			// clip CD line to B image
			FLOAT sx = pCoordinates[m_nLineIndexCD * 4 + 0];
			FLOAT sy = pCoordinates[m_nLineIndexCD * 4 + 1];
			FLOAT ex = pCoordinates[m_nLineIndexCD * 4 + 2];
			FLOAT ey = pCoordinates[m_nLineIndexCD * 4 + 3];
			bool visible = true;
			for (int e = 0; (e < nEdges) && visible; e++)
			{
				FLOAT ds = edx[e] * (sy - ey0[e]) - edy[e] * (sx - ex0[e]);
				FLOAT de = edx[e] * (ey - ey0[e]) - edy[e] * (ex - ex0[e]);
				if ((ds < 0) && (de < 0))  visible = false;
				else if (ds < 0) { FLOAT t = ds / (ds - de); sx += (ex - sx) * t; sy += (ey - sy) * t; }
				else if (de < 0) { FLOAT t = de / (de - ds); ex += (sx - ex) * t; ey += (sy - ey) * t; }
			}
			if (visible)
			{
				// paint CD line number
				int x, y;
				x = round2int(ex);
				y = round2int(ey);
				CString str = L"";
				str.Format(L"%d", m_nLineIndexCD + 1);
				SetBkColor(hdc, RGB(0, 0, 0));
				SetTextColor(hdc, RGB(255, 255, 0));
				x -= 5;
				if (x < 0) x = 0;
				if (x > (512 - 30))
					x = 512 - 30;

				y += 5;
				if (y < 0) y = 0;

				if ((y + 20) > 512)
				{
					y = 512 - 20;
					x += 10;
					if (x > (512 - 30))
						x = 512 - 30;
					if (x < 30) x = 30;
				}
				// if at right bottom we have window line number, move CD line number to the left
				if ((wnd_line2_num_x >= (512 - 30)) && (wnd_line2_num_y >= (512 - 40)) && (x >= (512 - 60)))
					x = 512 - 60;

				TextOut(hdc, x, y, str, str.GetLength());

				// paint CD line inside CD window
				MoveToEx(hdc, round2int(sx), round2int(sy), NULL);
				LineTo(hdc, round2int(ex), round2int(ey));
			}

			SelectObject(hdc, original);
			DeleteObject(hPen);
		}

		// begin: paint markers of lines that are written to device using "Write"
		if ((scan_line_properties_b != NULL) && (image_properties_b != NULL) && using_regs_line_mode)
		{
			int regs_line1_text_x = 0;
			if (regs_line1_idx >= 0 && regs_line1_idx < nLinesNumber)
			{
				HGDIOBJ original = NULL;
				HPEN hPen = CreatePen(PS_DOT, 1, RGB(34, 177, 76));
				original = SelectObject(hdc, hPen);
				SetBkColor(hdc, RGB(0, 0, 0));

				FLOAT rx1pt, ry1pt, rx2pt, ry2pt;
				rx1pt = *(pCoordinates + regs_line1_idx * 4 + 0);
				ry1pt = *(pCoordinates + regs_line1_idx * 4 + 1);
				rx2pt = *(pCoordinates + regs_line1_idx * 4 + 2);
				ry2pt = *(pCoordinates + regs_line1_idx * 4 + 3);

				// clip line to B image
				bool visible = true;
				for (int e = 0; (e < nEdges) && visible; e++)
				{
					FLOAT ds = edx[e] * (ry1pt - ey0[e]) - edy[e] * (rx1pt - ex0[e]);
					FLOAT de = edx[e] * (ry2pt - ey0[e]) - edy[e] * (rx2pt - ex0[e]);
					if ((ds < 0) && (de < 0))  visible = false;
					else if (ds < 0) { FLOAT t = ds / (ds - de); rx1pt += (rx2pt - rx1pt) * t; ry1pt += (ry2pt - ry1pt) * t; }
					else if (de < 0) { FLOAT t = de / (de - ds); rx2pt += (rx1pt - rx2pt) * t; ry2pt += (ry1pt - ry2pt) * t; }
				}
				if (visible)
				{
					// paint line
					MoveToEx(hdc, round2int(rx1pt), round2int(ry1pt), NULL);
					LineTo(hdc, round2int(rx2pt), round2int(ry2pt));

					// paint line number
					int x, y;
					x = round2int(rx2pt);
					y = round2int(ry2pt);
					CString str = L"";
					str.Format(L"%d", regs_line1_idx + 1);
					SetBkColor(hdc, RGB(0, 0, 0));
					SetTextColor(hdc, RGB(34, 177, 76));
					x -= 5;
					if (x < 0) x = 0;
					if (x > (512 - 30))
						x = 512 - 30;

					y += 5;
					if (y < 0) y = 0;

					if ((y + 20) > 512)
					{
						y = 512 - 20;
						x += 10;
						if (x > (512 - 30))
							x = 512 - 30;
						if (x < 30) x = 30;
					}
					// if at right bottom we have window line number, move line number to the left
					if ((wnd_line2_num_x >= (512 - 30)) && (wnd_line2_num_y >= (512 - 40)) && (x >= (512 - 60)))
						x = 512 - 60;

					regs_line1_text_x = x;

					TextOut(hdc, x, y, str, str.GetLength());
				}

				SelectObject(hdc, original);
				DeleteObject(hPen);
			}

			if (regs_line2_idx >= 0 && regs_line2_idx < nLinesNumber)
			{
				HGDIOBJ original = NULL;
				HPEN hPen = CreatePen(PS_DOT, 1, RGB(237, 28, 36));
				original = SelectObject(hdc, hPen);
				SetBkColor(hdc, RGB(0, 0, 0));

				FLOAT rx1pt, ry1pt, rx2pt, ry2pt;
				rx1pt = *(pCoordinates + regs_line2_idx * 4 + 0);
				ry1pt = *(pCoordinates + regs_line2_idx * 4 + 1);
				rx2pt = *(pCoordinates + regs_line2_idx * 4 + 2);
				ry2pt = *(pCoordinates + regs_line2_idx * 4 + 3);

				// clip line to B image
				bool visible = true;
				for (int e = 0; (e < nEdges) && visible; e++)
				{
					FLOAT ds = edx[e] * (ry1pt - ey0[e]) - edy[e] * (rx1pt - ex0[e]);
					FLOAT de = edx[e] * (ry2pt - ey0[e]) - edy[e] * (rx2pt - ex0[e]);
					if ((ds < 0) && (de < 0))  visible = false;
					else if (ds < 0) { FLOAT t = ds / (ds - de); rx1pt += (rx2pt - rx1pt) * t; ry1pt += (ry2pt - ry1pt) * t; }
					else if (de < 0) { FLOAT t = de / (de - ds); rx2pt += (rx1pt - rx2pt) * t; ry2pt += (ry1pt - ry2pt) * t; }
				}
				if (visible)
				{
					// paint line
					MoveToEx(hdc, round2int(rx1pt), round2int(ry1pt), NULL);
					LineTo(hdc, round2int(rx2pt), round2int(ry2pt));

					// paint line number
					int x, y;
					x = round2int(rx2pt);
					y = round2int(ry2pt);
					CString str = L"";
					str.Format(L"%d", regs_line2_idx + 1);
					SetBkColor(hdc, RGB(0, 0, 0));
					SetTextColor(hdc, RGB(237, 28, 36));
					x -= 5;
					if (x < 0) x = 0;
					// if line 2 text is too close to line 1 text, move it to the right
					if ((x > regs_line1_text_x) && ((regs_line1_text_x + 30) > x))
						x = regs_line1_text_x + 30;
					if (x > (512 - 30))
						x = 512 - 30;

					y += 5;
					if (y < 0) y = 0;

					if ((y + 20) > 512)
					{
						y = 512 - 20;
						x += 10;
						if (x > (512 - 30))
							x = 512 - 30;
						if (x < 30) x = 30;
					}

					// if at right bottom we have window line number, move line number to the left
					if ((wnd_line2_num_x >= (512 - 30)) && (wnd_line2_num_y >= (512 - 40)) && (x >= (512 - 60)))
						x = 512 - 60;

					TextOut(hdc, x, y, str, str.GetLength());
				}

				SelectObject(hdc, original);
				DeleteObject(hPen);
			}
		}
		// end: paint markers of lines that are written to device using "Write"

		delete[] pCoordinates;

	} // if (cd_doppler_window_ctrl && scan_line_properties_cd)

	// draw focus marker
	if (b_focus_ctrl != NULL)
	{
		LONG focus_mode = 0;
		LONG focus_set = 0;
		LONG focal_zones_count = 0;

		b_focus_ctrl->get_CurrentMode(&focus_mode);
		b_focus_ctrl->get_FocusSet(focus_mode, &focus_set);
		b_focus_ctrl->GetFocalZonesCount(focus_mode, focus_set, &focal_zones_count);

		// find the index of first active focus zone
		int focus_zone_idx = -1;
		LONG* arr;
		arr = new LONG[focal_zones_count];
		b_focus_ctrl->GetFocusState(focus_mode, focus_set, focal_zones_count, arr);
		for (int i1 = 0; i1 < focal_zones_count; i1++)
		{
			if (arr[i1] != 0)
			{
				focus_zone_idx = i1;
				break;
			}
		}
		delete[] arr;

		if (focus_zone_idx >= 0)
		{
			FOCAL_ZONE zone;
			b_focus_ctrl->GetFocalZone(focus_mode, focus_set, focus_zone_idx, &zone);

			float ret_x, ret_y;
			image_properties_b->UnitsToPixels(0, (float)zone.nFocusPoint / 1000, &ret_x, &ret_y, PIXELS_ORIGIN_OUTPUTRECT);
			SetDCPenColor(hdc, RGB(255, 255, 100));
			MoveToEx(hdc, x1, round2int(ret_y), NULL);
			LineTo(hdc, x1, round2int(ret_y - 5));
			LineTo(hdc, x1 + 7, round2int(ret_y));
			LineTo(hdc, x1, round2int(ret_y + 5));
			LineTo(hdc, x1, round2int(ret_y));
		}

	} // if (b_focus_ctrl != NULL)

} // void CsampleDlg::DrawCDImage

void CsampleDlg::DrawBPWImage(HDC& hdc, int x1, int y1, int x2, int y2)
{
	SetDCPenColor(hdc, RGB(255, 0, 0));

	// draw lines to see image bounds
	// MoveToEx(hdc, x1, y1, NULL);
	// LineTo(hdc, x2, y1);
	// LineTo(hdc, x2, y2);
	// LineTo(hdc, x1, y2);
	// LineTo(hdc, x1, y1);

	if (image_properties_b == NULL)
		return;

	POINT probe_center_pnt;
	image_properties_b->GetOrigin(&probe_center_pnt, PIXELS_ORIGIN_OUTPUTRECT, 0);

	// draw ellipse at probe coordinate system center (0,0)
	//SetDCPenColor(hdc, RGB(255,0,0));
	//Ellipse(hdc, probe_center_pnt.x-2, probe_center_pnt.y-2, probe_center_pnt.x+4, probe_center_pnt.y+4);

	// resolution - pixels per meter
	tagImageResolution resolution;
	image_properties_b->GetResolution(&resolution, 0);

	// begin: paint scan direction marker
	int marker_x;
	int marker_y;
	int marker_r;
	int marker_dist;
	marker_dist = 20;
	marker_x = marker_dist;
	marker_y = marker_dist;
	marker_r = 5;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0)
		{
			marker_x = marker_dist;
			marker_y = marker_dist;
		}
		else if (r == 90)
		{
			marker_x = marker_dist;
			marker_y = y2 - marker_dist;
		}
		else if (r == 180)
		{
			marker_x = x2 - marker_dist;
			marker_y = y2 - marker_dist;
		}
		else if (r == 270)
		{
			marker_x = x2 - marker_dist;
			marker_y = marker_dist;
		}
	}
	else
	{
		if (r == 0)
		{
			marker_x = x2 - marker_dist;
			marker_y = marker_dist;
		}
		else if (r == 90)
		{
			marker_x = marker_dist;
			marker_y = marker_dist;
		}
		else if (r == 180)
		{
			marker_x = marker_dist;
			marker_y = y2 - marker_dist;
		}
		else if (r == 270)
		{
			marker_x = x2 - marker_dist;
			marker_y = y2 - marker_dist;
		}
	}

	SetDCPenColor(hdc, RGB(255, 255, 255));
	SelectObject(hdc, GetStockObject(WHITE_BRUSH));
	Ellipse(hdc, marker_x - marker_r, marker_y - marker_r, marker_x + marker_r, marker_y + marker_r);
	SelectObject(hdc, GetStockObject(NULL_BRUSH));

	// end: paint scan direction marker

	SetDCPenColor(hdc, RGB(0, 255, 255));

	// draw vertical scale line (ticks every 10 mm)
	float tmp_y1;
	tmp_y1 = (float)(probe_center_pnt.y);
	while (tmp_y1 < (float)y2)
	{
		MoveToEx(hdc, x1, round2int(tmp_y1), NULL);
		LineTo(hdc, x1 + 5, round2int(tmp_y1));
		tmp_y1 = tmp_y1 + (float)resolution.nYPelsPerUnit / 100;
	}

	// draw horizontal scale line (ticks every 10 mm)
	float tmp_x1;
	tmp_x1 = (float)x1;
	while (tmp_x1 < (float)x2)
	{
		MoveToEx(hdc, round2int(tmp_x1), y2, NULL);
		LineTo(hdc, round2int(tmp_x1), y2 - 5);
		tmp_x1 = tmp_x1 + (float)resolution.nXPelsPerUnit / 100;
	}

	int wnd_line1_num_x, wnd_line1_num_y;
	int wnd_line2_num_x, wnd_line2_num_y;
	int wnd_depth1_num_x, wnd_depth1_num_y;
	int wnd_depth2_num_x, wnd_depth2_num_y;


	// draw focus marker
	if (b_focus_ctrl != NULL)
	{
		LONG focus_mode = 0;
		LONG focus_set = 0;
		LONG focal_zones_count = 0;

		b_focus_ctrl->get_CurrentMode(&focus_mode);
		b_focus_ctrl->get_FocusSet(focus_mode, &focus_set);
		b_focus_ctrl->GetFocalZonesCount(focus_mode, focus_set, &focal_zones_count);

		// find the index of first active focus zone
		int focus_zone_idx = -1;
		LONG* arr;
		arr = new LONG[focal_zones_count];
		b_focus_ctrl->GetFocusState(focus_mode, focus_set, focal_zones_count, arr);
		for (int i1 = 0; i1 < focal_zones_count; i1++)
		{
			if (arr[i1] != 0)
			{
				focus_zone_idx = i1;
				break;
			}
		}
		delete[] arr;

		if (focus_zone_idx >= 0)
		{
			FOCAL_ZONE zone;
			b_focus_ctrl->GetFocalZone(focus_mode, focus_set, focus_zone_idx, &zone);

			float ret_x, ret_y;
			image_properties_b->UnitsToPixels(0, (float)zone.nFocusPoint / 1000, &ret_x, &ret_y, PIXELS_ORIGIN_OUTPUTRECT);
			SetDCPenColor(hdc, RGB(255, 255, 100));
			MoveToEx(hdc, x1, round2int(ret_y), NULL);
			LineTo(hdc, x1, round2int(ret_y - 5));
			LineTo(hdc, x1 + 7, round2int(ret_y));
			LineTo(hdc, x1, round2int(ret_y + 5));
			LineTo(hdc, x1, round2int(ret_y));
		}

	} // if (b_focus_ctrl != NULL)

	// ---- PW line and PW sample volume (gate) ----
	if ((pw_line_ctrl == NULL) || (pw_sample_volume_ctrl == NULL) || (scan_line_properties_b == NULL))
		return;

	// current PW scan line
	LONG pw_line = 0;
	if (FAILED(pw_line_ctrl->get_Current(&pw_line)))
		return;

	// whole PW line endpoints in probe units (meters)
	FLOAT ln_x1u = 0, ln_y1u = 0, ln_x2u = 0, ln_y2u = 0;
	scan_line_properties_b->GetCoordinates2(pw_line, &ln_x1u, &ln_y1u, &ln_x2u, &ln_y2u, 0.0f, 0.0f);

	// sample volume depths (mm)
	LONG pw_depth1 = 0, pw_depth2 = 0;
	pw_sample_volume_ctrl->GetVolume(&pw_depth1, &pw_depth2);

	// sample volume endpoints on the PW line in probe units
// steering angle (degrees)
	LONG steer_deg = 0;
	if (pw_steering_angle_ctrl != NULL)
		pw_steering_angle_ctrl->get_Current(&steer_deg);

	// unsteered line direction in probe units
	float dxu = ln_x2u - ln_x1u;
	float dyu = ln_y2u - ln_y1u;
	float len_u = sqrtf(dxu * dxu + dyu * dyu);
	if (len_u < 1e-6f)
		return;
	float ux = dxu / len_u, uy = dyu / len_u;

	// rotate the direction by the steering angle around the line start (probe surface)
	const float a = (float)-steer_deg * 3.14159265f / 180.0f;
	const float ca = cosf(a), sa = sinf(a);
	float sux = ux * ca - uy * sa;
	float suy = ux * sa + uy * ca;

	// keep the same depth reach as the unsteered line (longer slanted path)
	float steered_len = (fabsf(ca) > 0.05f) ? len_u / ca : len_u;
	ln_x2u = ln_x1u + sux * steered_len;
	ln_y2u = ln_y1u + suy * steered_len;

	// gate positions along the steered beam (depths in mm -> m)
	FLOAT sv_x1u = ln_x1u + sux * (pw_depth1 / 1000.0f);
	FLOAT sv_y1u = ln_y1u + suy * (pw_depth1 / 1000.0f);
	FLOAT sv_x2u = ln_x1u + sux * (pw_depth2 / 1000.0f);
	FLOAT sv_y2u = ln_y1u + suy * (pw_depth2 / 1000.0f);

	// probe units -> pixels
	FLOAT ln_x1p, ln_y1p, ln_x2p, ln_y2p;
	FLOAT sv_x1p, sv_y1p, sv_x2p, sv_y2p;
	image_properties_b->UnitsToPixels(ln_x1u, ln_y1u, &ln_x1p, &ln_y1p, PIXELS_ORIGIN_OUTPUTRECT);
	image_properties_b->UnitsToPixels(ln_x2u, ln_y2u, &ln_x2p, &ln_y2p, PIXELS_ORIGIN_OUTPUTRECT);
	image_properties_b->UnitsToPixels(sv_x1u, sv_y1u, &sv_x1p, &sv_y1p, PIXELS_ORIGIN_OUTPUTRECT);
	image_properties_b->UnitsToPixels(sv_x2u, sv_y2u, &sv_x2p, &sv_y2p, PIXELS_ORIGIN_OUTPUTRECT);

	const COLORREF pw_color = RGB(0, 180, 0);

	// dashed pen: 2 px on, 8 px off (same as the GDI+ DashPattern {2, 8})
	LOGBRUSH lb = { BS_SOLID, pw_color, 0 };
	DWORD dash[2] = { 2, 8 };
	HPEN hDashPen = ExtCreatePen(PS_COSMETIC | PS_USERSTYLE, 1, &lb, 2, dash);
	HPEN hSolidPen = CreatePen(PS_SOLID, 1, pw_color);
	HGDIOBJ hOldPen = SelectObject(hdc, hDashPen);

	// dashed PW line: gate start -> line start, gate end -> line end
	MoveToEx(hdc, round2int(sv_x1p), round2int(sv_y1p), NULL);
	LineTo(hdc, round2int(ln_x1p), round2int(ln_y1p));
	MoveToEx(hdc, round2int(sv_x2p), round2int(sv_y2p), NULL);
	LineTo(hdc, round2int(ln_x2p), round2int(ln_y2p));

	// gate marks: 16 px solid tick perpendicular to the line at each gate point
	// (replaces the GDI+ CustomLineCap with path (-8,0)..(8,0))
	SelectObject(hdc, hSolidPen);
	auto DrawGateTick = [&](float gx, float gy, float ex, float ey)
	{
		float dx = ex - gx, dy = ey - gy;
		float len = sqrtf(dx * dx + dy * dy);
		if (len < 0.001f)
		{
			// gate point lies on the line end - use the whole line direction
			dx = ln_x2p - ln_x1p; dy = ln_y2p - ln_y1p;
			len = sqrtf(dx * dx + dy * dy);
			if (len < 0.001f)
				return;
		}
		float nx = -dy / len * 8.0f;   // unit normal x 8 px
		float ny = dx / len * 8.0f;
		MoveToEx(hdc, round2int(gx - nx), round2int(gy - ny), NULL);
		LineTo(hdc, round2int(gx + nx), round2int(gy + ny));
	};
	DrawGateTick(sv_x1p, sv_y1p, ln_x1p, ln_y1p);
	DrawGateTick(sv_x2p, sv_y2p, ln_x2p, ln_y2p);

	SelectObject(hdc, hOldPen);
	DeleteObject(hDashPen);
	DeleteObject(hSolidPen);

} // void CsampleDlg::DrawBPWImage(HDC& hdc, int x1, int y1, int x2, int y2)

// write string to log/debug output
void CsampleDlg::WriteToLog(CString str)
{
	CString str2 = L"";
	CString t_str = L"";
	SYSTEMTIME t;
	GetLocalTime(&t);
	t_str.Format(L"%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
	str2 += t_str;
	str2 += str;
	str2 += L"\r\n";
	OutputDebugString(str2);
}

// set RF data I array when I is at every second position of 16-bit array
void CsampleDlg::SetRFDataI32(INT16* arr, int len)
{
	if (rf_data_i_len != len)
	{
		delete[] rf_data_i_arr;
		rf_data_i_arr = NULL;
		rf_data_i_len = 0;
		if (len != 0)
		{
			rf_data_i_arr = new INT16[len];
			rf_data_i_len = len;
		}
	}
	if (len != 0)
	{
		INT16* pData = arr;
		for (int i = 0; i < len; i++)
		{
			*(rf_data_i_arr + i) = *pData;
			pData += 2;
		}
		rf_data_i_len = len;
	}
}

// set RF data I array
void CsampleDlg::SetRFDataI16(INT16* arr, int len)
{
	if (rf_data_i_len != len)
	{
		delete[] rf_data_i_arr;
		rf_data_i_arr = NULL;
		rf_data_i_len = 0;
		if (len != 0)
		{
			rf_data_i_arr = new INT16[len];
			rf_data_i_len = len;
		}
	}
	if (len != 0)
	{
		memcpy(rf_data_i_arr, arr, len * sizeof(INT16));
		rf_data_i_len = len;
	}
}

// set RF data Q array when Q is at every second position of 16-bit array
void CsampleDlg::SetRFDataQ32(INT16* arr, int len)
{
	if (rf_data_q_len != len)
	{
		delete[] rf_data_q_arr;
		rf_data_q_arr = NULL;
		rf_data_q_len = 0;
		if (len != 0)
		{
			rf_data_q_arr = new INT16[len];
			rf_data_q_len = len;
		}
	}
	if (len != 0)
	{
		INT16* pData = (arr + 1);
		for (int i = 0; i < len; i++)
		{
			*(rf_data_q_arr + i) = *pData;
			pData += 2;
		}
		rf_data_q_len = len;
	}
}

// calculate required scaling for arr values to fit them to (x2-x1) width
void CsampleDlg::UpdateScale(int x1, int y1, int x2, int y2, INT16* arr, int len, double& scale)
{
	int len2;
	//len2 = min(y2 - y1, len);		// calculate only for data that fits to rectangle height
	len2 = len;					// calculate for all data
	INT16 min_val, max_val;
	min_val = 0; max_val = 0;
	for (int i1 = 0; i1 < len2; i1++)
	{
		if (arr[i1] < min_val)
			min_val = arr[i1];
		if (arr[i1] > max_val)
			max_val = arr[i1];
	}

	double scale2;
	scale2 = (double)2 * max(abs(min_val), max_val) / (double)(x2 - x1);
	if (scale2 == 0)
		if (scale2 < 1)
			scale2 = 1;

	scale = max(scale, scale2);

	if (scale2 >= scale)
		scale = scale2;
	else if ((scale2 < scale) && (scale2 >= (scale * 80 / 100)))
	{
		// do nothing if current data can be fit using existing scale and it is in the interval of [80;100] percents of required scale
	}
	else
		scale = scale2;

	if (rf_iq_autofit == false)
	{
		//scale = 1;
		int range_val;
		range_val = (1 << display_range) - 1;
		scale = 2 * (double)range_val / (double)(x2 - x1); // we use +- bits display range, so here multiply by 2
	}
}

// to passed rectangle paint scaled RF data
void CsampleDlg::PaintArr(CDC& dc, COLORREF clr, int x1, int y1, int x2, int y2, INT16* arr, int len, double scale, int start_depth)
{
	CRgn rgn;
	rgn.CreateRectRgn(x1, y1, x2, y2);
	dc.SelectClipRgn(&rgn);
	dc.Rectangle(x1, y1, x2, y2);
	dc.SetDCPenColor(clr);
	int cx;
	cx = (x1 + x2) / 2;
	int nHeight = y2 - y1;
	int nLen1 = len;
	// nLen1 = min(len, nHeight);
	dc.MoveTo(cx + (int)floor((double)(arr[0]) / scale), y1 + start_depth);
	if (nLen1 < nHeight)
	{
		//		for (int i1 = 0; i1 < nLen1; i1++)
		//			dc.SetPixel(cx + (int)floor((double)(arr[i1])/scale), y1 + i1, clr);
		for (int i1 = 1; i1 < nLen1; i1++)
			dc.LineTo(cx + (int)floor((double)(arr[i1]) / scale), y1 + i1 + start_depth);
	}
	else
	{
		int nPixel = 0;
		int nSample = 0;
		int nDelta = 0;
		while (nPixel < nHeight)
		{
			//			 dc.SetPixel(cx + (int)floor((double)(arr[nSample])/scale), y1 + nPixel, clr);
			dc.LineTo(cx + (int)floor((double)(arr[nSample]) / scale), y1 + nPixel);
			nPixel++;
			nDelta += nLen1;
			while (nDelta > nHeight)
			{
				nDelta -= nHeight;
				nSample++;
			}

		}
	}

	dc.SelectClipRgn(NULL);
}

// paint RF data to window
void CsampleDlg::PaintRFData()
{
	if ((m_pUsgWindowRF == NULL && cd_doppler_window_ctrl == NULL) || data_view == NULL)
		return;
	if (!m_rf_graph_shown)	// C:\rx 25.11: график RF скрыт раскладкой (не помещается / show_rf_graph=0)
		return;

	ULONG scan_mode = SCAN_MODE_UNKNOWN;
	data_view->get_ScanMode(&scan_mode);

	if (scan_mode == SCAN_MODE_B)
	{
		static int nColor = 0;
		EnterCriticalSection(&paint_rf_data_cs);

		int rf_left, rf_right, rf_top, rf_bottom, dy;
		int bmp_w, bmp_h;

		rf_left = rf_left_px;		// C:\rx: было 550 (ScApplyLayout)
		rf_right = rf_right_px;	// C:\rx: было 750
		rf_top = img_y / 2 + 1;
		dy = img_y - img_y / 2;
		rf_bottom = rf_top + dy + img_h;
		bmp_w = rf_right - rf_left + 1;
		bmp_h = rf_bottom - rf_top + 1;

		// at first paint to memory DC (bitmap) and then copy bitmap to client DC in order to avoid flicker
		CClientDC client_dc(this);
		CDC dc;
		CBitmap bmp;
		dc.CreateCompatibleDC(&client_dc);
		bmp.CreateCompatibleBitmap(&client_dc, bmp_w, bmp_h);
		dc.SelectObject(&bmp);

		COLORREF clr;
		clr = GetSysColor(COLOR_3DFACE);
		CBrush bk_brush(clr);
		CRect r;
		r = CRect(0, 0, bmp_w, bmp_h);
		dc.SelectObject(bk_brush);
		dc.FillRect(r, &bk_brush);
		dc.SetBkColor(clr);

		// paint I data
		if (rf_data_i_len > 0)
		{
			COLORREF clr2 = RGB(0, 0, 150);
			if (using_regs_line_mode)
				clr2 = RGB(34, 177, 76);

			CString str;
			str = L"I";
			int str_x = 40;

			if (using_regs_line_mode)
			{
				str_x = 26;
				str = L"Line 1";
				if (rf_data_source_point_id == 1)
				{
					int current_rf_line = m_nLineIndex + 1;
					if (current_rf_line % 2 == 0)
					{
						clr2 = RGB(237, 28, 36);
						str = L"Line 2";
					}
				}
			}

			CPen pen(PS_SOLID, 1, clr2);
			dc.SelectObject(pen);
			dc.SetTextColor(clr2);
			dc.TextOut(str_x, 1, str);
			UpdateScale(0, dy, bmp_w / 2 - 10, bmp_h, rf_data_i_arr, rf_data_i_len, rf_data_i_scale);
			PaintArr(dc, clr2, 0, dy, bmp_w / 2 - 10, bmp_h, rf_data_i_arr, rf_data_i_len, rf_data_i_scale / rf_data_i_scale2, 0);
		}

		// paint Q data
		if ((rf_data_q_len > 0) && (rf_data_source_point_id == 4))
		{
			COLORREF clr2;
			clr2 = RGB(0, 150, 0);
			if (using_regs_line_mode)
				clr2 = RGB(237, 28, 36);

			CPen pen(PS_SOLID, 1, clr2);
			dc.SelectObject(pen);
			dc.SetTextColor(clr2);
			CString str;
			str = L"Q";
			int str_x = 150;

			if (using_regs_line_mode)
			{
				str_x = 135;
				str = L"Line 2";
			}

			dc.TextOut(str_x, 1, str);
			UpdateScale(bmp_w / 2 + 10, dy, bmp_w, bmp_h, rf_data_q_arr, rf_data_q_len, rf_data_q_scale);
			PaintArr(dc, clr2, bmp_w / 2 + 10, dy, bmp_w, bmp_h, rf_data_q_arr, rf_data_q_len, rf_data_q_scale / rf_data_q_scale2, 0);
		}

		client_dc.BitBlt(rf_left, rf_top, bmp_w, bmp_h, &dc, 0, 0, SRCCOPY);

		nColor++;
		if (nColor > 4)
			nColor = 0;
		LeaveCriticalSection(&paint_rf_data_cs);
	}
	else if (scan_mode == SCAN_MODE_BCFM || scan_mode == SCAN_MODE_BPW)
	{

		static int nColor = 0;
		EnterCriticalSection(&paint_rf_data_cs);

		int rf_left, rf_right, rf_top, rf_bottom, dy;
		int bmp_w, bmp_h;

		rf_left = rf_left_px;		// C:\rx: было 550 (ScApplyLayout)
		rf_right = rf_right_px;	// C:\rx: было 750
		rf_top = img_y / 2 + 1;
		dy = img_y - img_y / 2;
		rf_bottom = rf_top + dy + img_h;
		bmp_w = rf_right - rf_left + 1;
		bmp_h = rf_bottom - rf_top + 1;

		int start_sample = 0;
		if (scan_mode == SCAN_MODE_BPW)
		{
			LONG sd = 0;
			LONG ed = 0;
			pw_sample_volume_ctrl->GetVolume(&sd, &ed);
			LONG pw_depth = sd + (ed - sd) / 2;
			LONG bdepth = 0;
			depth_ctrl->get_Current(&bdepth);
			start_sample = min(max(((((float)pw_depth / (float)bdepth) * bmp_h) - rf_data_i_len / 2), 0), bmp_h - rf_data_i_len);
		}

		// at first paint to memory DC (bitmap) and then copy bitmap to client DC in order to avoid flicker
		CClientDC client_dc(this);
		CDC dc;
		CBitmap bmp;
		dc.CreateCompatibleDC(&client_dc);
		bmp.CreateCompatibleBitmap(&client_dc, bmp_w, bmp_h);
		dc.SelectObject(&bmp);

		COLORREF clr;
		clr = GetSysColor(COLOR_3DFACE);
		CBrush bk_brush(clr);
		CRect r;
		r = CRect(0, 0, bmp_w, bmp_h);
		dc.SelectObject(bk_brush);
		dc.FillRect(r, &bk_brush);
		dc.SetBkColor(clr);

		// paint I data
		if (rf_data_i_len > 0)
		{
			COLORREF clr2 = RGB(0, 0, 150);
			if (using_regs_line_mode)
				clr2 = RGB(34, 177, 76);

			CString str;
			str = L"I";
			int str_x = 40;

			if (using_regs_line_mode)
			{
				str_x = 26;
				str = L"Line 1";
				if (cdpwrf_data_source_point_id == 1)
				{
					int current_rf_line = m_nLineIndexCD + 1;
					if (current_rf_line % 2 == 0)
					{
						clr2 = RGB(237, 28, 36);
						str = L"Line 2";
					}
				}
			}

			CPen pen(PS_SOLID, 1, clr2);
			dc.SelectObject(pen);
			dc.SetTextColor(clr2);
			dc.TextOut(str_x, 1, str);
			UpdateScale(0, dy, bmp_w / 2 - 10, bmp_h, rf_data_i_arr, rf_data_i_len, rf_data_i_scale);
			PaintArr(dc, clr2, 0, dy, bmp_w / 2 - 10, bmp_h, rf_data_i_arr, rf_data_i_len, rf_data_i_scale / rf_data_i_scale2, start_sample);
		}

		// paint Q data
		if ((rf_data_q_len > 0) && (cdpwrf_data_source_point_id == 4))
		{
			COLORREF clr2;
			clr2 = RGB(0, 150, 0);
			if (using_regs_line_mode)
				clr2 = RGB(237, 28, 36);

			CPen pen(PS_SOLID, 1, clr2);
			dc.SelectObject(pen);
			dc.SetTextColor(clr2);
			CString str;
			str = L"Q";
			int str_x = 150;

			if (using_regs_line_mode)
			{
				str_x = 135;
				str = L"Line 2";
			}

			dc.TextOut(str_x, 1, str);
			UpdateScale(bmp_w / 2 + 10, dy, bmp_w, bmp_h, rf_data_q_arr, rf_data_q_len, rf_data_q_scale);
			PaintArr(dc, clr2, bmp_w / 2 + 10, dy, bmp_w, bmp_h, rf_data_q_arr, rf_data_q_len, rf_data_q_scale / rf_data_q_scale2, start_sample);
		}

		client_dc.BitBlt(rf_left, rf_top, bmp_w, bmp_h, &dc, 0, 0, SRCCOPY);

		nColor++;
		if (nColor > 4)
			nColor = 0;
		LeaveCriticalSection(&paint_rf_data_cs);
	}
}

void CsampleDlg::StartRfWrite()
{
	if (rf_data_file_handle != NULL)
		StopRfWrite();

	BSTR tmp_probe_name;
	probe->get_Name(&tmp_probe_name);

	_bstr_t bstr(tmp_probe_name);
	CString string;
	string = (LPCTSTR)bstr;
	string.Replace(L"/", L"_");
	bstr = string;
	tmp_probe_name = bstr;

	std::ofstream out;
	rf_data_file_name = L"";

	wchar_t dir[MAX_PATH];
	GetCurrentDirectory(MAX_PATH, dir);
	rf_data_file_name += dir;
	rf_data_file_name += L"\\";

	CString fn2 = L"";
	time_t now;
	TCHAR date_str[MAX_DATE];
	date_str[0] = '\0';
	now = time(NULL);
	if (now != -1)
		wcsftime(date_str, MAX_DATE, L"%H.%M.%S_%d-%m-%Y", localtime(&now));

	fn2 += date_str;
	fn2 += L"_";
	fn2 += tmp_probe_name;
	fn2 += L".tmp";
	rf_data_file_name += fn2;

	if (m_recording_controls != NULL)
		m_recording_controls->SetRfFileName(fn2);

	errno_t err = _wfopen_s(&rf_data_file_handle, rf_data_file_name, L"wb");
	if (err != 0)
		rf_data_file_handle = NULL;

	if (rf_data_file_handle != NULL)
		fwrite("RF0005", sizeof(char), 6, rf_data_file_handle);	// write RF file format version

	number_of_KBs = 0;
}

void CsampleDlg::StopRfWrite()
{
	if (rf_data_file_handle == NULL)
		return;

	number_of_KBs = ftell(rf_data_file_handle) / 1024;
	fclose(rf_data_file_handle);
	rf_data_file_handle = NULL;

	check_for_stop = false;
	do_stop = false;
	record_single_frame = false;
	record_n_frames = false;
	recorded_n_frames = 0;

	wchar_t dir[MAX_PATH];
	GetCurrentDirectory(MAX_PATH, dir);
	CString src_fn = L"";
	src_fn = rf_data_file_name;
	TCHAR szFilters[] = _T("RF data file (*.bin)|*.bin||");
	CString fn2;
	fn2 = rf_data_file_name.Mid(0, rf_data_file_name.GetLength() - 4);

	CFileDialog fileDlg(FALSE, _T("bin"), fn2, OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, szFilters, this);

	if (fileDlg.DoModal() == IDOK)
	{
		CString pathName = fileDlg.GetPathName();
		CString fn3 = fileDlg.GetFileName();
		DeleteFile(pathName);
		MoveFile(src_fn, pathName);
		if (m_recording_controls != NULL)
			m_recording_controls->SetRfFileName(fn3);
		// ACI-цепочка (11.12): параметры ACI на момент записи — рядом с RF-файлом: <имя>.header.json
		{
			std::string ej;
			{ std::lock_guard<std::mutex> g(m_aci_meta_lock); ej = m_aci_meta_json; }
			CString jn = pathName;
			if (jn.GetLength() > 4 && jn.Right(4).CompareNoCase(L".bin") == 0) jn = jn.Left(jn.GetLength() - 4);
			jn += L".header.json";
			FILE* jf = NULL;
			if (!ej.empty() && _wfopen_s(&jf, jn, L"wb") == 0 && jf)
			{
				std::string lj, dj;
				std::string fj, cj, sj;
				{ std::lock_guard<std::mutex> g(m_aci_meta_lock); lj = m_lcc_meta_json; dj = m_device_meta_json; fj = m_aci_fa_meta_json; cj = m_comp_meta_json; sj = m_sys_meta_json; }
				std::string j = "{\n  \"rf_file\": " + ScJsonStr((LPCWSTR)fn3) + ",\n  \"rf_source_point\": " + std::to_string(rf_data_source_point_id) + ",\n  \"aci\": " + ej
					+ (lj.empty() ? "" : ",\n  \"lcc\": " + lj) + (fj.empty() ? "" : ",\n  \"aci_fa\": " + fj) + (cj.empty() ? "" : ",\n  \"compound\": " + cj) + (dj.empty() ? "" : ",\n  \"device\": " + dj)
					+ (sj.empty() ? "" : ",\n  \"system\": " + sj) + "\n}\n";   // 24.12c: system   // 15.12: lcc, device; 15.12b: aci_fa
				fwrite(j.data(), 1, j.size(), jf); fclose(jf);
				ScLog(L"RF-запись: параметры ACI записаны в %s", (LPCWSTR)jn);
			}
		}
	}
	else
	{
		DeleteFile(src_fn);
		if (m_recording_controls != NULL)
			m_recording_controls->SetRfFileName(L"");
	}

	EnableDisableUserInterfaceControls();
}

void CsampleDlg::StartChWrite()
{
	if (ch_data_file_handle != NULL)
		StopChWrite();

	write_ch_header = 0;
	BSTR tmp_probe_name;
	probe->get_Name(&tmp_probe_name);

	_bstr_t bstr(tmp_probe_name);
	CString string;
	string = (LPCTSTR)bstr;
	string.Replace(L"/", L"_");
	bstr = string;
	tmp_probe_name = bstr;

	std::ofstream out;
	ch_data_file_name = L"";

	wchar_t dir[MAX_PATH];
	GetCurrentDirectory(MAX_PATH, dir);
	ch_data_file_name += dir;
	ch_data_file_name += L"\\";

	CString fn2 = L"";
	time_t now;
	TCHAR date_str[MAX_DATE];
	date_str[0] = '\0';
	now = time(NULL);
	if (now != -1)
		wcsftime(date_str, MAX_DATE, L"%H.%M.%S_%d-%m-%Y", localtime(&now));

	fn2 += date_str;
	fn2 += L"_";
	fn2 += tmp_probe_name;
	fn2 += L".tmp";
	ch_data_file_name += fn2;

	if (m_recording_controls != NULL)
		m_recording_controls->SetRfFileName(fn2);

	errno_t err = _wfopen_s(&ch_data_file_handle, ch_data_file_name, L"wb");
	if (err != 0)
		ch_data_file_handle = NULL;

	if (ch_data_file_handle != NULL)
		fwrite("CH0001", sizeof(char), 6, ch_data_file_handle);	// write RF file format version

	number_of_KBs = 0;
}

void CsampleDlg::StopChWrite()
{
	if (ch_data_file_handle == NULL)
		return;

	write_ch_header = 0;

	number_of_KBs = ftell(ch_data_file_handle) / 1024;
	fclose(ch_data_file_handle);
	ch_data_file_handle = NULL;

	check_for_stop = false;
	do_stop = false;
	record_single_frame = false;
	record_n_frames = false;
	recorded_n_frames = 0;

	wchar_t dir[MAX_PATH];
	GetCurrentDirectory(MAX_PATH, dir);
	CString src_fn = L"";
	src_fn = ch_data_file_name;
	TCHAR szFilters[] = _T("RFch data file (*.bin)|*.bin||");
	CString fn2;
	fn2 = ch_data_file_name.Mid(0, ch_data_file_name.GetLength() - 4);

	CFileDialog fileDlg(FALSE, _T("bin"), fn2, OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, szFilters, this);

	if (fileDlg.DoModal() == IDOK)
	{
		CString pathName = fileDlg.GetPathName();
		CString fn3 = fileDlg.GetFileName();
		DeleteFile(pathName);
		MoveFile(src_fn, pathName);
		if (m_recording_controls != NULL)
			m_recording_controls->SetRfFileName(fn3);
	}
	else
	{
		DeleteFile(src_fn);
		if (m_recording_controls != NULL)
			m_recording_controls->SetRfFileName(L"");
	}
	EnableDisableUserInterfaceControls();
}

SCAN_STATE CsampleDlg::GetScanState()
{
	SCAN_STATE tmp_scan_state = SCAN_STATE_STOP;
	if (data_view != NULL)
		data_view->get_ScanState(&tmp_scan_state);
	return tmp_scan_state;
}

CINE_STATE CsampleDlg::GetCineState()
{
	CINE_STATE tmp_cine_state = CINE_STATE_PLAY;
	if (m_pUsgCine != NULL)
		m_pUsgCine->get_State(&tmp_cine_state);
	return tmp_cine_state;
}

void CsampleDlg::SetCineState(CINE_STATE state)
{
	if (m_pUsgCine != NULL)
		m_pUsgCine->put_State(state);
}

void CsampleDlg::GetCinePositions(INT64& cur, INT64& beg, INT64& end)
{
	if (m_pUsgCine == NULL)
		return;

	INT64 cur2;
	INT64 beg2;
	INT64 end2;
	m_pUsgCine->get_CurrentPosition(&cur2);
	m_pUsgCine->GetContinuousInterval(cur2, &beg2, &end2);
	cur = cur2;
	beg = beg2;
	end = end2;
}

void CsampleDlg::SetCinePosition(INT64 pos)
{
	if (m_pUsgCine != NULL)
		m_pUsgCine->put_CurrentPosition(pos);
}

void CsampleDlg::PushCurrentFrame()
{
	if (m_pUsgCine == NULL)
		return;
	// set the same position to pass frame through callback
	INT64 position;
	m_pUsgCine->get_CurrentPosition(&position);
	m_pUsgCine->put_CurrentPosition(position);
}

LONG CsampleDlg::GetCurrentCineSizeMB()
{
	LONG64 ret = 0;
	if (m_pUsgCineSink != NULL)
	{
		LONG64 total, used, write_pos;
		m_pUsgCineSink->GetBufferSize(&total, &used, &write_pos);
		ret = total / (1024 * 1024);
	}
	return ret;
}

void CsampleDlg::SetCineSizeMB(LONG size)
{
	cine_size_mb = size;
	if ((m_pUsgCineSink != NULL) && (cine_size_mb > 0))
	{
		LONG64 size_b = (LONG64)cine_size_mb * 1024 * 1024;
		m_pUsgCineSink->SetBufferSize(size_b);
	}
}

int CsampleDlg::GetRfDataSourceByPointId()
{
	return rf_data_source_point_id;
}
int CsampleDlg::GetCdRfDataSourceByPointId()
{
	return cdpwrf_data_source_point_id;
}
void CsampleDlg::SetRfDataSourceByPointId(int point_id)
{
	rf_data_source_point_id = point_id;

	int source_id = 0;
	if (point_id == 1)
		source_id = 3;
	else if (point_id == 2)
		source_id = 2;
	else if (point_id == 3)
		source_id = 1;
	else if (point_id == 4)
		source_id = 0;
	else if (point_id == 5)
		source_id = 4;
	else
		return;

	PaintRFData();
	ShowHideQScaleControls();
	if (m_pUsgDataSourceRF)
		m_pUsgDataSourceRF->put_Current(source_id);
	UpdateChannelControls();
}

void CsampleDlg::SetCdPwRfDataSourceByPointId(int point_id)
{
	cdpwrf_data_source_point_id = point_id;

	int source_id = 0;
	if (point_id == 1)
		source_id = 3;
	else if (point_id == 2)
		source_id = 2;
	else if (point_id == 3)
		source_id = 1;
	else if (point_id == 4)
		source_id = 0;
	else if (point_id == 5)
		source_id = 4;
	else
		return;

	PaintRFData();
	ShowHideQScaleControls();

	if (m_pUsgDataSourceCDRF)
		m_pUsgDataSourceCDRF->put_Current(source_id);

	UpdateChannelControls();
	CdPwRfDataSourceUpdateGui();
}

void CsampleDlg::RfDataSourcePointUpdateGui()
{
	if (m_rf_controls != NULL)
		m_rf_controls->RfDataSourcePointUpdateGui();
	if (m_l1l2_controls != NULL)
		m_l1l2_controls->RfDataSourcePointUpdateGui();
}

void CsampleDlg::ChannelRFControlsUpdateGUI()
{
	if (m_channel_rf_controls != NULL)
		m_channel_rf_controls->UpdateUserInterfaceControls();
}

// update RF line indicator
void CsampleDlg::RF_LineUpdateGUI()
{
	if (m_rf_controls != NULL)
		m_rf_controls->RF_LineUpdateGui();
}
// update CD line indicator
void CsampleDlg::CD_LineUpdateGUI()
{
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->CD_LineUpdateGui();
}
// update PW SV 
void CsampleDlg::PW_SVUpdateGUI()
{
	if (m_pwrf_controls != NULL)
		m_pwrf_controls->PW_SVUpdateGui();
}
void CsampleDlg::CD_PacketIndexUpdateGUI()
{
	if (m_cdrf_controls != NULL)
		m_cdrf_controls->CD_PacketRevUpdateGui();
}

void CsampleDlg::RF_LineGet2(int& cur, int& count)
{
	if (m_pUsgWindowRF == NULL)
		return;
	int tmp_current = 0;
	int tmp_total = 0;
	tmp_current = m_nLineIndex + 1;

	LONG depth1, depth2;
	LONG line1, line2;
	depth1 = depth2 = line1 = line2 = 0;
	m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);

	tmp_total = line2 - line1 + 1;

	cur = tmp_current;
	count = tmp_total;
}

void CsampleDlg::CD_LineGet2(int& cur, int& count)
{
	if (cd_doppler_window_ctrl == NULL)
		return;
	int tmp_current = 0;
	int tmp_total = 0;
	tmp_current = m_nLineIndexCD + 1;

	LONG depth1, depth2;
	LONG line1, line2;
	depth1 = depth2 = line1 = line2 = 0;
	cd_doppler_window_ctrl->GetWindow(&line1, &line2, &depth1, &depth2);

	tmp_total = line2 - line1 + 1;

	if (tmp_current > tmp_total)
	{
		m_nLineIndexCD = tmp_total - 1;
		tmp_current = tmp_total;
	}
	cur = tmp_current;
	count = tmp_total;
}

void CsampleDlg::CD_LineSetByPoint(int x, int y)
{
	if ((cd_doppler_window_ctrl == NULL)
		|| (image_properties_cd == NULL)
		|| (scan_line_properties_cd == NULL)
		)
		return;

	// get click point coordinates in probe coordinate system (in meters)
	float xu, yu;
	image_properties_cd->PixelsToUnits((float)x, (float)y, &xu, &yu, tagPixelsOrigin::PIXELS_ORIGIN_OUTPUTRECT);

	// get scan line number by passed click point coordinates
	LONG line = 0;
	scan_line_properties_cd->GetScanLine2(m_nSubFrameIndex, xu, yu, &line);

	// get CD window line numbers
	LONG nStartLine, nEndLine, nStartDepth, nEndDepth;
	cd_doppler_window_ctrl->GetWindow(&nStartLine, &nEndLine, &nStartDepth, &nEndDepth);

	// return without setting line if the line or click point are outside RF window
	if ((line < nStartLine) || (line > nEndLine) || (yu * 1000 < (float)nStartDepth) || (yu * 1000 > (float)nEndDepth))
		return;

	// set CD line
	m_nLineIndexCD = line - nStartLine;

	// if line position is changed in freeze, push frame to get data through callback
	SCAN_STATE scan_state;
	data_view->get_ScanState(&scan_state);
	if (scan_state == SCAN_STATE_FREEZE)
	{
		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);
		if (state != CINE_STATE_PLAY)
			PushCurrentFrame();
	}

	CD_LineUpdateGUI();
	UpdateIScaleGUI();
	UpdateBitmap();
}

void CsampleDlg::RF_LineSetByPoint(int x, int y)
{
	if ((m_pUsgWindowRF == NULL)
		|| (image_properties_b == NULL)
		|| (scan_line_properties_b == NULL)
		|| using_regs_line_mode
		)
		return;

	// get click point coordinates in probe coordinate system (in meters)
	float xu, yu;
	image_properties_b->PixelsToUnits((float)x, (float)y, &xu, &yu, tagPixelsOrigin::PIXELS_ORIGIN_OUTPUTRECT);

	// get scan line number by passed click point coordinates
	LONG line = 0;
	scan_line_properties_b->GetScanLine2(m_nSubFrameIndex, xu, yu, &line);

	// get RF window line numbers
	LONG nStartLine, nEndLine, nStartDepth, nEndDepth;
	m_pUsgWindowRF->GetWindow(&nStartLine, &nEndLine, &nStartDepth, &nEndDepth);

	// return without setting line if the line or click point are outside RF window
	if ((line < nStartLine) || (line > nEndLine) || (yu * 1000 < (float)nStartDepth) || (yu * 1000 > (float)nEndDepth))
		return;

	// set RF line
	m_nLineIndex = line - nStartLine;

	// if line position is changed in freeze, push frame to get data through callback
	SCAN_STATE scan_state;
	data_view->get_ScanState(&scan_state);
	if (scan_state == SCAN_STATE_FREEZE)
	{
		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);
		if (state != CINE_STATE_PLAY)
			PushCurrentFrame();
	}

	RF_LineUpdateGUI();
	UpdateIScaleGUI();
	UpdateBitmap();
}

void CsampleDlg::CD_PacketGet2(int& pckt, int& count)
{
	if (!cd_doppler_packet_size_ctrl)
		return;
	pckt = m_nPacketIndexCD + 1;
	LONG val = 0;
	cd_doppler_packet_size_ctrl->get_Current(&val);
	count = (int)val;
}

void CsampleDlg::CD_PacketSelect(int dx)
{
	if (!cd_doppler_packet_size_ctrl)
		return;
	LONG val = 0;
	cd_doppler_packet_size_ctrl->get_Current(&val);
	if (m_nPacketIndexCD < val - 1 && dx > 0)
		m_nPacketIndexCD++;
	if (m_nPacketIndexCD > 0 && dx < 0)
		m_nPacketIndexCD--;

	// if line position is changed in freeze, push frame to get data through callback
	SCAN_STATE scan_state;
	data_view->get_ScanState(&scan_state);
	if (scan_state == SCAN_STATE_FREEZE)
	{
		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);
		if (state != CINE_STATE_PLAY)
			PushCurrentFrame();
	}
	UpdateBitmap();
}

void CsampleDlg::CD_LineMove(int dx)
{
	if (!cd_doppler_window_ctrl)
		return;

	LONG depth1, depth2;
	LONG line1, line2;
	depth1 = depth2 = line1 = line2 = 0;
	cd_doppler_window_ctrl->GetWindow(&line1, &line2, &depth1, &depth2);

	int dx2;
	dx2 = dx;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0)
			dx2 = dx;
		else if (r == 90)
			dx2 = -dx;
		else if (r == 180)
			dx2 = -dx;
		else if (r == 270)
			dx2 = dx;
	}
	else
	{
		if (r == 0)
			dx2 = -dx;
		else if (r == 90)
			dx2 = dx;
		else if (r == 180)
			dx2 = dx;
		else if (r == 270)
			dx2 = -dx;
	}

	if (dx2 > 0)
	{
		if (m_nLineIndexCD < (line2 - line1))
			m_nLineIndexCD++;
	}
	else if (dx2 < 0)
	{
		if (m_nLineIndexCD > 0)
			m_nLineIndexCD--;
	}

	// if line position is changed in freeze, push frame to get data through callback
	SCAN_STATE scan_state;
	data_view->get_ScanState(&scan_state);
	if (scan_state == SCAN_STATE_FREEZE)
	{
		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);
		if (state != CINE_STATE_PLAY)
			PushCurrentFrame();
	}

	CD_LineUpdateGUI();
	UpdateIScaleGUI();
	UpdateBitmap();
}

void CsampleDlg::RF_LineMove(int dx)
{
	if (!m_pUsgWindowRF)
		return;

	LONG depth1, depth2;
	LONG line1, line2;
	depth1 = depth2 = line1 = line2 = 0;
	m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);

	int dx2;
	dx2 = dx;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0)
			dx2 = dx;
		else if (r == 90)
			dx2 = -dx;
		else if (r == 180)
			dx2 = -dx;
		else if (r == 270)
			dx2 = dx;
	}
	else
	{
		if (r == 0)
			dx2 = -dx;
		else if (r == 90)
			dx2 = dx;
		else if (r == 180)
			dx2 = dx;
		else if (r == 270)
			dx2 = -dx;
	}

	if (dx2 > 0)
	{
		if (m_nLineIndex < (line2 - line1))
			m_nLineIndex++;
	}
	else if (dx2 < 0)
	{
		if (m_nLineIndex > 0)
			m_nLineIndex--;
	}

	// if line position is changed in freeze, push frame to get data through callback
	SCAN_STATE scan_state;
	data_view->get_ScanState(&scan_state);
	if (scan_state == SCAN_STATE_FREEZE)
	{
		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);
		if (state != CINE_STATE_PLAY)
			PushCurrentFrame();
	}

	RF_LineUpdateGUI();
	UpdateIScaleGUI();
	UpdateBitmap();
}

void CsampleDlg::RF_WindowUpdatePosition()
{
	if (!m_pUsgWindowRF)
		return;

	LONG depth1, depth2;
	LONG line1, line2;

	// get current RF window size
	m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);

	if (m_nLineIndex > (line2 - line1))
	{
		int nOldLineIndex = m_nLineIndex;
		m_nLineIndex = (line2 - line1) / 2;
	}
}

// change position of RF window
void CsampleDlg::RF_WindowMove(int dx, int dy)
{
	if (!m_pUsgWindowRF)
		return;

	LONG depth1, depth2;
	LONG line1, line2;

	// get current RF window size
	m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);

	int dx2, dy2;
	dx2 = dx;
	dy2 = dy;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 90)
		{
			dx2 = -dy;
			dy2 = dx;
		}
		else if (r == 180)
		{
			dx2 = -dx;
			dy2 = -dy;
		}
		else if (r == 270)
		{
			dx2 = dy;
			dy2 = -dx;
		}
	}
	else
	{
		if (r == 0)
		{
			dx2 = -dx;
			dy2 = dy;
		}
		else if (r == 90)
		{
			dx2 = dy;
			dy2 = dx;
		}
		else if (r == 180)
		{
			dx2 = dx;
			dy2 = -dy;
		}
		else if (r == 270)
		{
			dx2 = -dy;
			dy2 = -dx;
		}
	}

	// calculate new RF window size
	line1 += dx2;
	line2 += dx2;
	depth1 += dy2;
	depth2 += dy2;
	VALUE_STEPPING LinesRange;
	VALUE_STEPPING DepthsRange;
	m_pUsgWindowRF->get_LinesRange(&LinesRange);
	m_pUsgWindowRF->get_DepthsRange(&DepthsRange);

	// if new values are out of range - return
	if (line1 < LinesRange.minimum) return;
	if (line2 > LinesRange.maximum) return;

	if (depth1 < DepthsRange.minimum) return;
	if (depth2 > DepthsRange.maximum) return;

	// set new RF window size
	m_pUsgWindowRF->SetWindow(line1, line2, depth1, depth2);
}

void CsampleDlg::PW_LineSetPrevNext(int dir)
{
	if (!pw_line_ctrl)
		return;

	LONG val_cur;
	LONG val_idx;
	LONG val_count;

	pw_line_ctrl->get_Current(&val_cur);
	val_idx = -1;

	IUsgValues* usg_values = NULL;
	pw_line_ctrl->get_Values(&usg_values);
	if (usg_values == NULL) return;

	usg_values->get_Count(&val_count);

	for (LONG i1 = 0; i1 < val_count; i1++)
	{
		VARIANT item;
		LONG val;
		VariantInit(&item);
		usg_values->Item(i1, &item);
		val = (LONG)(item.pvRecord);
		if ((val_cur == val))
			val_idx = i1;
		VariantClear(&item);
	}

	if (val_idx >= 0)
	{
		val_idx += dir;
		if ((val_idx >= 0) && (val_idx < val_count))
		{
			VARIANT item;
			LONG val;
			VariantInit(&item);
			usg_values->Item(val_idx, &item);
			val = (LONG)item.pvRecord;
			if (val_cur != val)
			{
				usg_values->Item(val_idx, &item);
				val = (LONG)(item.pvRecord);
				pw_line_ctrl->put_Current(val);
			}
			VariantClear(&item);
		}
	}
	SAFE_RELEASE(usg_values);
} // void PW_LineSetPrevNext(int dir)

void CsampleDlg::PW_SampleVolumeMove(int dy)
{
	if (pw_sample_volume_ctrl == nullptr) return;

	LONG depth1 = 0;
	LONG depth2 = 0;

	// get current PW Doppler sample volume
	pw_sample_volume_ctrl->GetVolume(&depth1, &depth2);

	// calculate new PW Doppler sample volume
	depth1 += dy;
	depth2 += dy;

	VALUE_STEPPING DepthsRange = { 0,0,0 };
	pw_sample_volume_ctrl->get_DepthsRange(&DepthsRange);

	// if new values are out of range - return
	if (depth1 < DepthsRange.minimum) return;
	if (depth2 > DepthsRange.maximum) return;

	// set new PW Doppler sample volume
	pw_sample_volume_ctrl->SetVolume(depth1, depth2);
}

// change position of CD window
void CsampleDlg::CD_WindowMove(int dx, int dy)
{
	if (!cd_doppler_window_ctrl)
		return;

	LONG depth1, depth2;
	LONG line1, line2;

	// get current RF window size
	cd_doppler_window_ctrl->GetWindow(&line1, &line2, &depth1, &depth2);

	int dx2, dy2;
	dx2 = dx;
	dy2 = dy;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 90)
		{
			dx2 = -dy;
			dy2 = dx;
		}
		else if (r == 180)
		{
			dx2 = -dx;
			dy2 = -dy;
		}
		else if (r == 270)
		{
			dx2 = dy;
			dy2 = -dx;
		}
	}
	else
	{
		if (r == 0)
		{
			dx2 = -dx;
			dy2 = dy;
		}
		else if (r == 90)
		{
			dx2 = dy;
			dy2 = dx;
		}
		else if (r == 180)
		{
			dx2 = dx;
			dy2 = -dy;
		}
		else if (r == 270)
		{
			dx2 = -dy;
			dy2 = -dx;
		}
	}

	// calculate new CD window size
	line1 += dx2;
	line2 += dx2;
	depth1 += dy2;
	depth2 += dy2;
	VALUE_STEPPING LinesRange;
	VALUE_STEPPING DepthsRange;
	cd_doppler_window_ctrl->get_LinesRange(&LinesRange);
	cd_doppler_window_ctrl->get_DepthsRange(&DepthsRange);

	// if new values are out of range - return
	if (line1 < LinesRange.minimum) return;
	if (line2 > LinesRange.maximum) return;

	if (depth1 < DepthsRange.minimum) return;
	if (depth2 > DepthsRange.maximum) return;

	// set new CD window size
	cd_doppler_window_ctrl->SetWindow(line1, line2, depth1, depth2);
}
// change size of RF window
void CsampleDlg::RF_WindowSize(int dx, int dy)
{
	if (!m_pUsgWindowRF)
		return;

	LONG depth1, depth2;
	LONG line1, line2;

	// get current RF window size
	m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);

	int dx2, dy2;
	dx2 = dx;
	dy2 = dy;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 90)
		{
			dx2 = dy;
			dy2 = dx;
		}
		else if (r == 180)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 270)
		{
			dx2 = dy;
			dy2 = dx;
		}
	}
	else
	{
		if (r == 0)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 90)
		{
			dx2 = dy;
			dy2 = dx;
		}
		else if (r == 180)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 270)
		{
			dx2 = dy;
			dy2 = dx;
		}
	}

	// calculate new RF window size
	line1 -= dx2;
	line2 += dx2;
	depth1 -= dy2;
	depth2 += dy2;

	VALUE_STEPPING WidthRange;
	VALUE_STEPPING VolumeRange;
	m_pUsgWindowRF->get_WidthRange(&WidthRange);
	m_pUsgWindowRF->get_VolumesRange(&VolumeRange);

	VALUE_STEPPING LinesRange;
	VALUE_STEPPING DepthsRange;
	m_pUsgWindowRF->get_LinesRange(&LinesRange);
	m_pUsgWindowRF->get_DepthsRange(&DepthsRange);

	if (line1 < LinesRange.minimum)
		line1 = LinesRange.minimum;
	else if (line1 > LinesRange.maximum)
		line1 = LinesRange.maximum;

	if (line2 < LinesRange.minimum)
		line2 = LinesRange.minimum;
	else if (line2 > LinesRange.maximum)
		line2 = LinesRange.maximum;

	if (depth1 < DepthsRange.minimum)
		depth1 = DepthsRange.minimum;
	else if (depth1 > DepthsRange.maximum)
		depth1 = DepthsRange.maximum;

	if (depth2 < DepthsRange.minimum)
		depth2 = DepthsRange.minimum;
	else if (depth2 > DepthsRange.maximum)
		depth2 = DepthsRange.maximum;

	if ((line2 - line1) < WidthRange.minimum) return;
	if ((line2 - line1) > WidthRange.maximum) return;
	if ((depth2 - depth1) < VolumeRange.minimum) return;
	if ((depth2 - depth1) > VolumeRange.maximum) return;

	// set new RF window size
	m_pUsgWindowRF->SetWindow(line1, line2, depth1, depth2);

}
// change size of CD window
void CsampleDlg::CD_WindowSize(int dx, int dy)
{
	if (!cd_doppler_window_ctrl)
		return;

	LONG depth1, depth2;
	LONG line1, line2;

	// get current RF window size
	cd_doppler_window_ctrl->GetWindow(&line1, &line2, &depth1, &depth2);

	int dx2, dy2;
	dx2 = dx;
	dy2 = dy;

	bool is_mirror = B_ChangeScanDirectionGet();
	int r = B_RotationAngleGet();
	if (is_mirror == false)
	{
		if (r == 0)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 90)
		{
			dx2 = dy;
			dy2 = dx;
		}
		else if (r == 180)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 270)
		{
			dx2 = dy;
			dy2 = dx;
		}
	}
	else
	{
		if (r == 0)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 90)
		{
			dx2 = dy;
			dy2 = dx;
		}
		else if (r == 180)
		{
			dx2 = dx;
			dy2 = dy;
		}
		else if (r == 270)
		{
			dx2 = dy;
			dy2 = dx;
		}
	}

	// calculate new CD window size
	line1 -= dx2;
	line2 += dx2;
	depth1 -= dy2;
	depth2 += dy2;

	VALUE_STEPPING WidthRange;
	VALUE_STEPPING VolumeRange;
	cd_doppler_window_ctrl->get_WidthRange(&WidthRange);
	cd_doppler_window_ctrl->get_VolumesRange(&VolumeRange);

	VALUE_STEPPING LinesRange;
	VALUE_STEPPING DepthsRange;
	cd_doppler_window_ctrl->get_LinesRange(&LinesRange);
	cd_doppler_window_ctrl->get_DepthsRange(&DepthsRange);

	if (line1 < LinesRange.minimum)
		line1 = LinesRange.minimum;
	else if (line1 > LinesRange.maximum)
		line1 = LinesRange.maximum;

	if (line2 < LinesRange.minimum)
		line2 = LinesRange.minimum;
	else if (line2 > LinesRange.maximum)
		line2 = LinesRange.maximum;

	if (depth1 < DepthsRange.minimum)
		depth1 = DepthsRange.minimum;
	else if (depth1 > DepthsRange.maximum)
		depth1 = DepthsRange.maximum;

	if (depth2 < DepthsRange.minimum)
		depth2 = DepthsRange.minimum;
	else if (depth2 > DepthsRange.maximum)
		depth2 = DepthsRange.maximum;

	if ((line2 - line1) < WidthRange.minimum) return;
	if ((line2 - line1) > WidthRange.maximum) return;
	if ((depth2 - depth1) < VolumeRange.minimum) return;
	if ((depth2 - depth1) > VolumeRange.maximum) return;

	// set new CD window size
	cd_doppler_window_ctrl->SetWindow(line1, line2, depth1, depth2);
}

// change size of CD window
void CsampleDlg::PW_SampleVolumeSize(int dy)
{
	if (!pw_sample_volume_ctrl)
		return;

	LONG depth1, depth2;

	// get current PW Doppler sample volume
	pw_sample_volume_ctrl->GetVolume(&depth1, &depth2);
	depth2 += dy;

	VALUE_STEPPING DepthsRange = { 0,0,0 };
	pw_sample_volume_ctrl->get_DepthsRange(&DepthsRange);
	VALUE_STEPPING VolumesRange = { 0,0,0 };
	pw_sample_volume_ctrl->get_VolumesRange(&VolumesRange);

	// if new values are out of range - return
	if (depth1 < DepthsRange.minimum) return;
	if (depth2 > DepthsRange.maximum) return;
	if (depth1 >= depth2) return;

	// set new PW Doppler sample volume
	pw_sample_volume_ctrl->SetVolume(depth1, depth2);

}

// additional amplitude scaling for I;
// this scaling may be used if automatic scaling fits everything to near zero because of several large array values

void CsampleDlg::UpdateIScaleGUI()
{
	HWND hwnd = NULL;
	hwnd = (HWND)(*(GetDlgItem(IDC_I_SCALE_STATIC)));
	TCHAR buf[MAX_PATH];

	if (using_regs_line_mode)
	{
		swprintf_s(buf, MAX_PATH, L"Line 1 Scale: %.1f", rf_data_i_scale2);
		if (rf_data_source_point_id == 1)
		{
			int current_rf_line = m_nLineIndex + 1;
			if (current_rf_line % 2 == 0)
				swprintf_s(buf, MAX_PATH, L"Line 2 Scale: %.1f", rf_data_i_scale2);
		}
	}
	else
		swprintf_s(buf, MAX_PATH, L"I Scale: %.1f", rf_data_i_scale2);

	::SetWindowText(hwnd, buf);
}

void CsampleDlg::IScaleSetPrevNext(int dx)
{
	if (dx < 0)
	{
		double val;
		val = rf_data_i_scale2 - 0.1;
		if (val < 0.1)
			val = 0.1;
		rf_data_i_scale2 = val;
	}
	else if (dx > 0)
	{
		double val;
		val = rf_data_i_scale2 + 0.1;
		if (val > 5)
			val = 5;
		rf_data_i_scale2 = val;
	}
}

void CsampleDlg::OnBnClickedIScalePrevButton()
{
	ProcessControlCommand(IDC_I_SCALE_PREV_BUTTON, -1);
}

void CsampleDlg::OnBnClickedIScaleNextButton()
{
	ProcessControlCommand(IDC_I_SCALE_NEXT_BUTTON, 1);
}

// additional amplitude scaling for Q
void CsampleDlg::ShowHideQScaleControls()
{
	ULONG mode = SCAN_MODE_UNKNOWN;
	if (data_view)
		data_view->get_ScanMode(&mode);

	int show = SW_HIDE;
	if (rf_data_source_point_id == 4 && mode == SCAN_MODE_B)
		show = SW_SHOW;
	if (cdpwrf_data_source_point_id == 4 && (mode == SCAN_MODE_BCFM || mode == SCAN_MODE_BPW))
		show = SW_SHOW;
	//if (m_pUsgWindowRF == NULL)
	//	show = SW_HIDE;

	::ShowWindow((HWND)(*(GetDlgItem(IDC_Q_SCALE_STATIC))), show);
	::ShowWindow((HWND)(*(GetDlgItem(IDC_Q_SCALE_PREV_BUTTON))), show);
	::ShowWindow((HWND)(*(GetDlgItem(IDC_Q_SCALE_NEXT_BUTTON))), show);
}

void CsampleDlg::UpdateQScaleGUI()
{
	HWND hwnd = NULL;
	hwnd = (HWND)(*(GetDlgItem(IDC_Q_SCALE_STATIC)));
	TCHAR buf[MAX_PATH];

	if (using_regs_line_mode)
		swprintf_s(buf, MAX_PATH, L"Line 2 Scale: %.1f", rf_data_q_scale2);
	else
		swprintf_s(buf, MAX_PATH, L"Q Scale: %.1f", rf_data_q_scale2);

	::SetWindowText(hwnd, buf);
}

void CsampleDlg::QScaleSetPrevNext(int dx)
{
	if (dx < 0)
	{
		double val;
		val = rf_data_q_scale2 - 0.1;
		if (val < 0.1)
			val = 0.1;
		rf_data_q_scale2 = val;
	}
	else if (dx > 0)
	{
		double val;
		val = rf_data_q_scale2 + 0.1;
		if (val > 5)
			val = 5;
		rf_data_q_scale2 = val;
	}
}

void CsampleDlg::OnBnClickedQScalePrevButton()
{
	ProcessControlCommand(IDC_Q_SCALE_PREV_BUTTON, -1);
}

void CsampleDlg::OnBnClickedQScaleNextButton()
{
	ProcessControlCommand(IDC_Q_SCALE_NEXT_BUTTON, 1);
}

// process received Channel RF data sample
void CsampleDlg::ProcessSample(PBYTE pBuffer, int nBufferLen, PULTRASOUNDRF_CH_INFO pFrameInfo, int nSubFrameIndex, bool updateGUI)
{
	channel_data = true;
	float direction = 0;
	int start_point_sample = 200; // init constant
	PBYTE pbDescriptor = (PBYTE)(&pFrameInfo->ScanDescHeader + 1);
	for (int i = 0; i < (int)pFrameInfo->ScanDescHeader.DescriptorsNumber; i++)
	{
		PSCANFORMAT_DESCRIPTOR psfDesc = (PSCANFORMAT_DESCRIPTOR)pbDescriptor;
		if (psfDesc->DescId != FORMATDESC_Channel_TxBeamsPosition)
		{
			pbDescriptor += psfDesc->Size;
			continue;
		}
		PTX_BEAM_POSITION prfBeamPos = (PTX_BEAM_POSITION)(psfDesc + 1);
		direction = (float)prfBeamPos[0].rpVector.Direction.value;
		start_point_sample = prfBeamPos[0].nStartPointSample;
		break;
	}
	// function just logs new format then call ProcessSample with PULTRASOUNDRF_INFO parameter
	do
	{
		if (!updateGUI)
			break;

		if (write_ch_header == 0)
		{
			flag_ch_beam_vectors_exist = 0;
			PBYTE pbDescriptor = (PBYTE)(&pFrameInfo->ScanDescHeader + 1);
			for (int i = 0; i < (int)pFrameInfo->ScanDescHeader.DescriptorsNumber; i++)
			{
				PSCANFORMAT_DESCRIPTOR psfDesc = (PSCANFORMAT_DESCRIPTOR)pbDescriptor;
				if (psfDesc->DescId != FORMATDESC_Channel_TxBeamsPosition)
				{
					pbDescriptor += psfDesc->Size;
					continue;
				}
				flag_ch_beam_vectors_exist = 1; // tag of beam vectors (position and angle) exists
				break;
			}

			if (record_n_frames || record_single_frame)
			{
				LONG write_flag = (LONG)flag_ch_beam_vectors_exist;
				fwrite(&write_flag, sizeof(LONG), 1, ch_data_file_handle);
			}

			if (record_n_frames || record_single_frame)
			{
				LONG samling_period = pFrameInfo->UsgFrameInfoHeader.TimePerPoint;
				fwrite(&samling_period, sizeof(LONG), 1, ch_data_file_handle);
				fwrite(&(pFrameInfo->UsgFrameInfoHeader.BeamsPerFrame), sizeof(LONG), 1, ch_data_file_handle);
				fwrite(&(pFrameInfo->UsgFrameInfoHeader.SamplesPerChannel), sizeof(LONG), 1, ch_data_file_handle);
				fwrite(&(pFrameInfo->UsgFrameInfoHeader.ChannelsPerBeam), sizeof(LONG), 1, ch_data_file_handle);
				fwrite(&(pFrameInfo->UsgFrameInfoHeader.SampleBitCount), sizeof(LONG), 1, ch_data_file_handle);
				fwrite(&(pFrameInfo->UsgFrameInfoHeader.FrameSize), sizeof(LONG), 1, ch_data_file_handle);
				fwrite(&(pFrameInfo->SubFramesNumber), sizeof(LONG), 1, ch_data_file_handle);
				fwrite(&(pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber), sizeof(LONG), 1, ch_data_file_handle);
				fwrite(&nSubFrameIndex, sizeof(LONG), 1, ch_data_file_handle);

				if (record_single_frame)
					number_of_frames_to_record = 1;

				fwrite(&number_of_frames_to_record, sizeof(LONG), 1, ch_data_file_handle);
				LONG aperture_size = 0;
				glob->ch_active_channels_ctrl->get_MaxCount(&aperture_size);
				fwrite(&(aperture_size), sizeof(LONG), 1, ch_data_file_handle); // write aperture max size

				PLONG pDataBuffer = new LONG[aperture_size];
				glob->ch_active_channels_ctrl->GetActiveMask(aperture_size, pDataBuffer);

				for (int i = 0; i < aperture_size; i++)
				{
					LONG ch_mask = *(pDataBuffer + i);
					fwrite(&ch_mask, sizeof(LONG), 1, ch_data_file_handle);
				}
				delete[] pDataBuffer;
			}

			pbDescriptor = (PBYTE)(&pFrameInfo->ScanDescHeader + 1);
			for (int nDescIndex = 0; nDescIndex < (int)pFrameInfo->ScanDescHeader.DescriptorsNumber; nDescIndex++)
			{
				PSCANFORMAT_DESCRIPTOR psfDesc = (PSCANFORMAT_DESCRIPTOR)pbDescriptor;
				// process known descriptors
				do
				{
					if (psfDesc->DescId != FORMATDESC_Channel_ApertureCoordinate)
						break;
					// aperture coordinates. array of RFUSBEAM_POSITION structures
					PRFUSBEAM_POSITION prfAperturePosition = (PRFUSBEAM_POSITION)(psfDesc + 1);
					for (int nApertureIndex = 0; nApertureIndex < (int)psfDesc->EntriesCount; nApertureIndex++)
					{
						if (record_n_frames || record_single_frame)
						{
							fwrite(&(nApertureIndex), sizeof(LONG), 1, ch_data_file_handle);
							fwrite(&(prfAperturePosition[nApertureIndex].rpVector.StartPoint.x), sizeof(LONG), 1, ch_data_file_handle);
							fwrite(&(prfAperturePosition[nApertureIndex].rpVector.StartPoint.y), sizeof(LONG), 1, ch_data_file_handle);

							long angle = (long)(1000000 * (double)prfAperturePosition[nApertureIndex].rpVector.Direction.value * (double)prfAperturePosition[nApertureIndex].rpVector.Direction.ScaleFactor.Numerator / (double)prfAperturePosition[nApertureIndex].rpVector.Direction.ScaleFactor.Denominator);

							fwrite(&(angle), sizeof(LONG), 1, ch_data_file_handle);
							fwrite(&(prfAperturePosition[nApertureIndex].rpDummyChannels), sizeof(LONG), 1, ch_data_file_handle);
						}
					}

				} while (false);

				do
				{
					if (psfDesc->DescId != FORMATDESC_Channel_ChannelCoordinate)
						break;

					PUSGBEAM_VECTOR prfChannelPosition = (PUSGBEAM_VECTOR)(psfDesc + 1);
					for (int nChannelIndex = 0; nChannelIndex < (int)psfDesc->EntriesCount; nChannelIndex++)
					{

						if (record_n_frames || record_single_frame)
						{
							fwrite(&(nChannelIndex), sizeof(LONG), 1, ch_data_file_handle);
							fwrite(&(prfChannelPosition[nChannelIndex].StartPoint.x), sizeof(LONG), 1, ch_data_file_handle);
							fwrite(&(prfChannelPosition[nChannelIndex].StartPoint.y), sizeof(LONG), 1, ch_data_file_handle);

							long angle_ch = (long)(1000000 * (double)prfChannelPosition[nChannelIndex].Direction.value * (double)prfChannelPosition[nChannelIndex].Direction.ScaleFactor.Numerator / (double)prfChannelPosition[nChannelIndex].Direction.ScaleFactor.Denominator);
							fwrite(&(angle_ch), sizeof(LONG), 1, ch_data_file_handle);
						}

					}
				} while (false);

				do
				{
					if (psfDesc->DescId != FORMATDESC_Channel_TxPulsePosition)
						break;

					// pair of delay values. entry size INT32 * 2, or INT64, or REFERENCE_TIME.
					LARGE_INTEGER* pTxSamples = (LARGE_INTEGER*)(psfDesc + 1);
					CString strTrace;
					CString strData;
					for (int nSubFrameIndex = 0; nSubFrameIndex < (int)pFrameInfo->SubFramesNumber; nSubFrameIndex++)
					{
						for (int nBeamIndex = 0; nBeamIndex < (int)pFrameInfo->UsgFrameInfoHeader.BeamsPerFrame; nBeamIndex++)
						{
							for (int nSubBeamIndex = 0; nSubBeamIndex < (int)pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber; nSubBeamIndex++)
							{
								strTrace.Format(_T(" Delay values for subframe, beam, subbeam (%d, %d, %d):"), nSubFrameIndex, nBeamIndex, nSubBeamIndex);
								//ATLTRACE2(atlTraceGeneral, 0, " Delay values for subframe, beam, subbeam (%d, %d, %d):", nSubFrameIndex, nBeamIndex, nSubBeamIndex);
								for (int nChannelIndex = 0; nChannelIndex < (int)pFrameInfo->UsgFrameInfoHeader.ChannelsPerBeam; nChannelIndex++)
								{
									int nSamplePositionIndex =
										nSubFrameIndex * pFrameInfo->UsgFrameInfoHeader.BeamsPerFrame * pFrameInfo->UsgFrameInfoHeader.ChannelsPerBeam * pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber
										+ nBeamIndex * pFrameInfo->UsgFrameInfoHeader.ChannelsPerBeam * pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber
										+ nSubBeamIndex * pFrameInfo->UsgFrameInfoHeader.ChannelsPerBeam
										+ nChannelIndex;
									strData.Format(_T(" (%d, %d)"), pTxSamples[nSamplePositionIndex].LowPart, pTxSamples[nSamplePositionIndex].HighPart);
									strTrace += strData;

									if (record_n_frames || record_single_frame)
									{
										LONG Lpart = (LONG)pTxSamples[nSamplePositionIndex].LowPart;
										LONG Hpart = (LONG)pTxSamples[nSamplePositionIndex].HighPart;
										fwrite(&Lpart, sizeof(LONG), 1, ch_data_file_handle);
										fwrite(&Hpart, sizeof(LONG), 1, ch_data_file_handle);
									}
								}
								strTrace += _T("\n");
								ATLTRACE2(atlTraceGeneral, 0, strTrace);

							}
						}
					}
				} while (false);

				do
				{
					if (psfDesc->DescId != FORMATDESC_Channel_TxBeamsPosition)
					{
						break;
					}

					PTX_BEAM_POSITION prfBeamPos = (PTX_BEAM_POSITION)(psfDesc + 1);
					LONG start_index = (pFrameInfo->rcSource.left - prfBeamPos[0].nStartPointSample);
					if (record_n_frames || record_single_frame)
					{
						fwrite(&start_index, sizeof(LONG), 1, ch_data_file_handle);
					}
					for (int nSubFrameIndex = 0; nSubFrameIndex < (int)pFrameInfo->SubFramesNumber; nSubFrameIndex++)
					{
						for (int nBeamIndex = 0; nBeamIndex < (int)pFrameInfo->UsgFrameInfoHeader.BeamsPerFrame; nBeamIndex++)
						{
							int nVectorIndex = nSubFrameIndex * pFrameInfo->UsgFrameInfoHeader.BeamsPerFrame + nBeamIndex;
							ATLTRACE2(atlTraceGeneral, 0, " beam position [subframe %d, beam %d]: start point (%d, %d), direction (%d * %d / %d), start point sample %d\n", nSubFrameIndex, nBeamIndex, prfBeamPos[nVectorIndex].rpVector.StartPoint.x, prfBeamPos[nVectorIndex].rpVector.StartPoint.y, prfBeamPos[nVectorIndex].rpVector.Direction.value, prfBeamPos[nVectorIndex].rpVector.Direction.ScaleFactor.Numerator, prfBeamPos[nVectorIndex].rpVector.Direction.ScaleFactor.Denominator, prfBeamPos[nVectorIndex].nStartPointSample);

							if (record_n_frames || record_single_frame)
							{

								fwrite(&(long)prfBeamPos[nVectorIndex].rpVector.StartPoint.x, sizeof(LONG), 1, ch_data_file_handle);
								fwrite(&(long)prfBeamPos[nVectorIndex].rpVector.StartPoint.y, sizeof(LONG), 1, ch_data_file_handle);

								long angle_vector = (long)(1000000 * (double)prfBeamPos[nVectorIndex].rpVector.Direction.value * (double)prfBeamPos[nVectorIndex].rpVector.Direction.ScaleFactor.Numerator / (double)prfBeamPos[nVectorIndex].rpVector.Direction.ScaleFactor.Denominator);
								fwrite(&angle_vector, sizeof(LONG), 1, ch_data_file_handle);
							}

						}
					}
				} while (false);

				pbDescriptor += psfDesc->Size;

			}
			write_ch_header++;
		}

	} while (false);

	if (record_n_frames || record_single_frame)
	{
		INT16* arr = (INT16*)pBuffer;
		fwrite(arr, sizeof(INT16), (nBufferLen / 2), ch_data_file_handle);
	}

	if ((!record_n_frames || recorded_n_frames == number_of_frames_to_record - 1) && ch_data_file_handle != NULL)
	{
		StopChWrite();
	}
	ProcessSample(pBuffer, nBufferLen, (PULTRASOUNDRF_INFO)pFrameInfo, nSubFrameIndex, updateGUI);
}
// process received RF data sample
void CsampleDlg::ProcessSample(PBYTE pBuffer, int nBufferLen, PULTRASOUNDRF_INFO pFrameInfo, int nSubFrameIndex, bool updateGUI)
{
	const long long tCb = ScOwnDisplay::NowUs();     // 24.12 (TASK_artus_studio_tracking_latency.md, 3): arrival of the subframe (before PC Hilbert)
	if (rf_data_source_point_id == 5)
		channel_data = true;
	else
		channel_data = false;

	do
	{
		if (!pBuffer || !nBufferLen || !pFrameInfo)
			break;

		ULONG mode = SCAN_MODE_UNKNOWN;
		data_view->get_ScanMode(&mode);
		// ACI-цепочка (11.12): кадр Hilbert I+Q (B, 32 бита на отсчёт) -> вывод ScInterp / калибровка.
		// Здесь только копия кадра (try_lock, без ожиданий); расчёт — в потоке вывода ScInterp.
		// 21.12 (TASK_artus_studio_compound_live_fix.md): B Compound - one sample (callback) = one subframe; nSubFrameIndex =
		// AM_SAMPLE2_PROPERTIES::dwTypeSpecificFlags bits 7:4 (SampleCB / BufferCB below); the format (pFrameInfo) is common for all subframes,
		// beam vectors of subframe s: UsgBeamVector[s * BeamsPerFrame + k] (as SetRFDataI32_full_frame and the SDK sample Bext1.cpp:187-188).
		// Before 21.12 only nSubFrameIndex == 0 went to the ACI chain (with the vectors of subframe 0) - the compound got one angle.
		// Now every subframe s < SubFramesNumber goes, with its own vectors; an index outside SubFramesNumber - not given (counted).
		// 22.12e (TASK_artus_studio_pc_hilbert.md): or point 3 (Angle apodization output, 16 bit, I only) -> Hilbert on the PC (AciHilbert,
		// shift hilbert_shift_samples to the surface) -> the point 4 layout; from here the ACI path is the same for both points
		const bool p3 = rf_data_source_point_id == 3 && pFrameInfo->UsgFrameInfoHeader.SampleBitCount == 16;
		const bool aciIq = mode == SCAN_MODE_B && ((rf_data_source_point_id == 4 && pFrameInfo->UsgFrameInfoHeader.SampleBitCount == 32) || p3) && m_own.WantsIq();
		const int subN = pFrameInfo->SubFramesNumber > 0 ? (int)pFrameInfo->SubFramesNumber : 1;
		m_aci_sub_n = subN;
		if (aciIq && nSubFrameIndex != 0)
		{
			if (nSubFrameIndex < subN) { m_aci_sub_other++; m_aci_sub_last = nSubFrameIndex; }
			else m_aci_sub_bad++;
		}
		AciIqGeom g;
		if (aciIq && AciIqGeomFromRf(pFrameInfo, nSubFrameIndex, g))     // 21.12: geometry of this subframe (ScDisplay.cpp, same code as before + index)
		{
			// 23.12 (TASK_artus_studio_tracking_fast.md, 1.2): the first sample is at the start depth of the RF window (IUsgWindowRF,
			// mm; header start_depth of the RF records), read in the slow tick (ScRfWinRead) - before 23.12 always 0
			g.z0Mm = (double)m_rf_start_depth_mm.load();
			g.tCbUs = tCb;
			if (!p3) m_own.OnIqFrame(pBuffer, (size_t)nBufferLen, g);
			else
			{
				int dp = 0;
				if (g.beams >= 2 && m_hilb.Convert(pBuffer, (size_t)nBufferLen, g.beams, g.samples, g.pitchBytes, m_hilb_shift, m_hilb_buf, dp))
				{
					g.pitchBytes = dp; g.iqSrc = 3; g.shift = m_hilb_shift;
					m_own.OnIqFrame(m_hilb_buf.data(), m_hilb_buf.size(), g);
				}
				else m_hilb_bad++;
			}
		}
		int nOffset = 0;
		if (mode == SCAN_MODE_B)
		{
			m_nLineIndex = min((LONG)pFrameInfo->UsgFrameInfoHeader.BeamsPerFrame - 1, max(0, m_nLineIndex));

			nOffset = pFrameInfo->UsgFrameInfoHeader.Pitch * (m_nLineIndex);

			if (pFrameInfo->UsgFrameInfoHeader.ChannelsPerBeam)
				nOffset *= pFrameInfo->UsgFrameInfoHeader.ChannelsPerBeam;

			if (pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber)
				nOffset *= pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber;
		}
		else if (mode == SCAN_MODE_BCFM)
		{
			m_nLineIndexCD = min((LONG)pFrameInfo->UsgFrameInfoHeader.BeamsPerFrame - 1, max(0, m_nLineIndexCD));

			int nPackets = pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber;
			int nBeam = min((LONG)pFrameInfo->UsgFrameInfoHeader.BeamsPerFrame - 1, max(0, m_nLineIndexCD));

			m_nPacketIndexCD = min(max(0, m_nPacketIndexCD), nPackets - 1);

			nOffset = (nBeam * nPackets + m_nPacketIndexCD) * pFrameInfo->UsgFrameInfoHeader.Pitch;
		}
		else
		{
			nOffset = 0;
		}

		bool set_iq = true;
		if (scan_type_ctrl != NULL)
		{
			LONG scan_type;
			scan_type_ctrl->get_Current(&scan_type);
			if ((compound_is_supported) && (scan_type == SCAN_TYPE_COMPOUND) && (nSubFrameIndex != m_nSubFrameIndex))
				set_iq = false;
		}

		if (pFrameInfo->UsgFrameInfoHeader.SampleBitCount == 32)
		{
			if (set_iq)
			{
				SetRFDataI32((INT16*)(pBuffer + nOffset + 4), pFrameInfo->UsgFrameInfoHeader.SamplesPerChannel - 2);	// 4 bytes (two 16-bit samples) at the beginning are used for timestamp
				SetRFDataQ32((INT16*)(pBuffer + nOffset + 4), pFrameInfo->UsgFrameInfoHeader.SamplesPerChannel - 2);
			}

			// Writes full frame to file with step 2 (+= flag) for Hilbert transform output    

			if (check_for_stop || record_single_frame || record_n_frames)
			{
				SetRFDataI32_full_frame(pFrameInfo, pBuffer, 2, nSubFrameIndex);

				recorded_n_frames++;
				if ((recorded_n_frames >= number_of_frames_to_record) && record_n_frames)
				{
					record_n_frames = false;
					StopRfWrite();
				}
				else if (record_single_frame)
				{
					record_single_frame = false;
					StopRfWrite();
				}
				else if (check_for_stop && do_stop)
				{
					check_for_stop = false;
					do_stop = false;
					StopRfWrite();
				}
			}
		}

		else
		{
			if (set_iq)
			{
				SetRFDataI16((INT16*)(pBuffer + nOffset + 4), pFrameInfo->UsgFrameInfoHeader.SamplesPerChannel - 2);	// 4 bytes (two 16-bit samples) at the beginning are used for timestamp
				SetRFDataQ32(NULL, 0);		// do not paint
			}

			// Writes full frame to file (if exists) with step 1 (+= flag) for other 3 outputs  

			if (check_for_stop || record_single_frame || record_n_frames)
			{
				SetRFDataI32_full_frame(pFrameInfo, pBuffer, 1, nSubFrameIndex); // writes full frame while scanning

				recorded_n_frames++;
				if ((recorded_n_frames >= number_of_frames_to_record) && record_n_frames)
				{
					record_n_frames = false;
					StopRfWrite();
				}
				else if (record_single_frame)
				{
					record_single_frame = false;
					StopRfWrite();
				}
				else if (check_for_stop && do_stop)
				{
					check_for_stop = false;
					do_stop = false;
					StopRfWrite();
				}
			}
		}

		PaintRFData();

		// WriteToLog(_T("RF frame processed"));

		if (updateGUI)
			UpdateBitmap();

		m_nFramesNumberRF++;

	} while (false);

	if (using_rf_stream == true) // if using RF stream
	{
		if (freeze_after_scanning_frames_num > 0)
		{
			freeze_after_scanning_frames_num--;
			if (freeze_after_scanning_frames_num <= 0)
			{
				freeze_after_scanning_frames_num = 0;
				PostMessage(WM_MESSAGE_FREEZE_AFTER_SCANNING, 0, 0);
				//SendMessage(WM_MESSAGE_FREEZE_AFTER_SCANNING, 0, 0);
			}
		}
	}
}

void CsampleDlg::SetRFDataI32_full_frame(PULTRASOUNDRF_INFO pFrameInfo, PBYTE pBuffer, int flag, int nSubFrameIndex)
{
	if (rf_data_file_handle == NULL)
		return;

	if (data_view == NULL)
		return;

	ULONG scan_mode = SCAN_MODE_UNKNOWN;
	data_view->get_ScanMode(&scan_mode);

	// sampling period (25 ns)
	long int sampling_period = pFrameInfo->SamplingTime;
	// number of samples in a row
	long int length = pFrameInfo->UsgFrameInfoHeader.SamplesPerChannel - 2; // -2 to drop 4 bytes for time stamp 
	LONG nStartLine, nEndLine, nStartDepth, nEndDepth;


	if (scan_mode == SCAN_MODE_BCFM)
		cd_doppler_window_ctrl->GetWindow(&nStartLine, &nEndLine, &nStartDepth, &nEndDepth);
	else if (scan_mode == SCAN_MODE_B)
		m_pUsgWindowRF->GetWindow(&nStartLine, &nEndLine, &nStartDepth, &nEndDepth);
	else if (scan_mode == SCAN_MODE_BPW)
		pw_sample_volume_ctrl->GetVolume(&nStartDepth, &nEndDepth);

	// number of RF rows
	long int number_of_RF_rows = nEndLine - nStartLine + 1;
	if (scan_mode == SCAN_MODE_BPW)
		number_of_RF_rows = pFrameInfo->rcTarget.bottom;

	// Tx frequency
	long int tx_frequency;
	FREQUENCY3 freq;

	if (scan_mode == SCAN_MODE_B)
		b_frequency_ctrl->get_Current(&freq);
	else if (scan_mode == SCAN_MODE_BCFM)
		cd_frequency_ctrl->get_Current(&freq);
	else if (scan_mode == SCAN_MODE_BPW)
		pw_frequency_ctrl->get_Current(&freq);

	tx_frequency = freq.nFrequency;
	// Average frame rate
	long int AvgFPS;
	m_pUsgQualProp->get_AvgFrameRate(&AvgFPS); // B mode properties

	long int no_of_bits = pFrameInfo->UsgFrameInfoHeader.SampleBitCount;

	if (check_for_stop) // if recording is done using start/stop, the number of frames is not known
	{
		int tmp_val = 0;
		fwrite(&tmp_val, sizeof(int), 1, rf_data_file_handle);
	}
	else if (!record_single_frame)
		fwrite(&number_of_frames_to_record, sizeof(int), 1, rf_data_file_handle);
	else
	{
		int tmp_val = 1;
		fwrite(&tmp_val, sizeof(int), 1, rf_data_file_handle);
	}

	int DopplerPacketSize = 1;
	if (pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber > 1)
		DopplerPacketSize = pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber;


	// write size of header and RF data frame in bytes
	int header_size = 13 * 4 + number_of_RF_rows * 3 * 4 + DopplerPacketSize * 4;
	int rf_frame_size = 2 * number_of_RF_rows * length * DopplerPacketSize;

	if (rf_data_source_point_id == 4)
		rf_frame_size = rf_frame_size * 2;

	fwrite(&header_size, sizeof(int), 1, rf_data_file_handle);
	fwrite(&rf_frame_size, sizeof(int), 1, rf_data_file_handle);

	ULONG SC_MODE = 0;
	if (scan_mode == SCAN_MODE_BCFM)
		SC_MODE = 1;
	if (scan_mode == SCAN_MODE_BPW)
		SC_MODE = 2;

	fwrite(&SC_MODE, sizeof(int), 1, rf_data_file_handle); // SCAN MODE FLAG B = 0; CD = 1; PW = 3

	if (scan_mode == SCAN_MODE_BCFM || scan_mode == SCAN_MODE_BPW)
		fwrite(&cdpwrf_data_source_point_id, sizeof(int), 1, rf_data_file_handle);
	else
		fwrite(&rf_data_source_point_id, sizeof(int), 1, rf_data_file_handle);

	fwrite(&tx_frequency, sizeof(int), 1, rf_data_file_handle);
	fwrite(&AvgFPS, sizeof(int), 1, rf_data_file_handle);
	fwrite(&length, sizeof(int), 1, rf_data_file_handle);
	fwrite(&number_of_RF_rows, sizeof(int), 1, rf_data_file_handle);
	fwrite(&sampling_period, sizeof(int), 1, rf_data_file_handle);
	fwrite(&no_of_bits, sizeof(int), 1, rf_data_file_handle);
	// start depth of RF window
	fwrite(&nStartDepth, sizeof(int), 1, rf_data_file_handle);
	// Doppler PacketSize (if 1 mode is not Doppler)
	fwrite(&DopplerPacketSize, sizeof(int), 1, rf_data_file_handle);

	int row_start, row_end, row_step;
	LONG val;
	b_image_orientation_ctrl->get_Mirror(&val);
	if (val == 0)
	{
		row_start = 0;
		row_end = number_of_RF_rows;
		row_step = 1;
	}
	else
	{
		row_start = number_of_RF_rows - 1;
		row_end = -1;
		row_step = -1;
	}

	int j;
	j = row_start;
	while (j != row_end)
	{
		int beam_x = ((int)pFrameInfo->UsgBeamVector[j + nSubFrameIndex * number_of_RF_rows].rpVector.StartPoint.x);
		int beam_y = ((int)pFrameInfo->UsgBeamVector[j + nSubFrameIndex * number_of_RF_rows].rpVector.StartPoint.y);
		int angle = (int)(1000000 * (double)pFrameInfo->UsgBeamVector[j + nSubFrameIndex * number_of_RF_rows].rpVector.Direction.value * (double)pFrameInfo->UsgBeamVector[j + nSubFrameIndex * number_of_RF_rows].rpVector.Direction.ScaleFactor.Numerator / (double)pFrameInfo->UsgBeamVector[j + nSubFrameIndex * number_of_RF_rows].rpVector.Direction.ScaleFactor.Denominator);
		if (val == 1)
		{
			beam_x = -beam_x;
			angle = -angle;
		}
		fwrite(&beam_x, sizeof(int), 1, rf_data_file_handle);
		fwrite(&beam_y, sizeof(int), 1, rf_data_file_handle);
		fwrite(&angle, sizeof(int), 1, rf_data_file_handle);

		j += row_step;
	}

	// writes time stamps to RF data files
	if (scan_mode == SCAN_MODE_BCFM || scan_mode == SCAN_MODE_BPW)
	{
		// CD RF: frame layout [beam][packet][sample], one time stamp per line
		int nPackets = pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber;

		if (cdpwrf_data_source_point_id != 4)
		{
			WORD A[2];
			j = row_start;
			while (j != row_end)
			{
				for (int p = 0; p < nPackets; p++)
				{
					int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * (j * nPackets + p);
					INT16* arr = (INT16*)(pBuffer + nOffSet_full);
					INT16* pData = arr;
					for (int i = 0; i < 2; i++)
						A[i] = (WORD)pData[i];

					unsigned int time_stamps = A[1] * 256 * 256 + A[0];

					if (rf_data_file_handle != NULL)
						fwrite(&time_stamps, sizeof(unsigned int), 1, rf_data_file_handle);
				}
				j += row_step;
			}
		}
		// for rf_data_source_point_id = 4
		else
		{
			WORD A[2];
			j = row_start;
			while (j != row_end)
			{
				for (int p = 0; p < nPackets; p++)
				{
					int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * (j * nPackets + p);
					INT16* arr = (INT16*)(pBuffer + nOffSet_full);
					INT16* pData = arr;
					INT16* pData1 = arr + 1;

					A[0] = (WORD)pData[0];
					A[1] = (WORD)pData1[0];

					unsigned int time_stamps = A[1] * 256 * 256 + A[0];

					if (rf_data_file_handle != NULL)
						fwrite(&time_stamps, sizeof(unsigned int), 1, rf_data_file_handle);
				}
				j += row_step;
			}
		}
	}
	else
	{
		if (rf_data_source_point_id != 4)
		{
			WORD A[2];
			j = row_start;
			while (j != row_end)
			{
				int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * j;
				INT16* arr = (INT16*)(pBuffer + nOffSet_full);
				INT16* pData = arr;
				for (int i = 0; i < 2; i++)
					A[i] = (WORD)pData[i];

				unsigned int time_stamps = A[1] * 256 * 256 + A[0];

				if (rf_data_file_handle != NULL)
					fwrite(&time_stamps, sizeof(unsigned int), 1, rf_data_file_handle);

				j += row_step;
			}
		}
		// for rf_data_source_point_id = 4
		else
		{
			WORD A[2];
			j = row_start;
			while (j != row_end)
			{
				int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * j;
				INT16* arr = (INT16*)(pBuffer + nOffSet_full);
				INT16* pData = arr;
				INT16* pData1 = arr + 1;

				A[0] = (WORD)pData[0];
				A[1] = (WORD)pData1[0];

				unsigned int time_stamps = A[1] * 256 * 256 + A[0];

				if (rf_data_file_handle != NULL)
					fwrite(&time_stamps, sizeof(unsigned int), 1, rf_data_file_handle);

				j += row_step;
			}
		}
	}

	if (scan_mode == SCAN_MODE_BCFM || scan_mode == SCAN_MODE_BPW)
	{
		// CD RF: frame layout [beam][packet][sample]
		int nPackets = pFrameInfo->UsgFrameInfoHeader.SubBeamsNumber;

		if (cdpwrf_data_source_point_id == 4)
		{
			// I
			j = row_start;
			while (j != row_end)
			{
				for (int p = 0; p < nPackets; p++)
				{
					int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * (j * nPackets + p);
					INT16* arr = (INT16*)(pBuffer + nOffSet_full);
					INT16* pData = arr + 2;
					for (int i = 0; i < length; i++)
					{
						if (rf_data_file_handle != NULL)
							fwrite(pData, sizeof(INT16), 1, rf_data_file_handle);
						pData += flag;
					}
				}
				j += row_step;
			}

			// Q
			j = row_start;
			while (j != row_end)
			{
				for (int p = 0; p < nPackets; p++)
				{
					int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * (j * nPackets + p);
					INT16* arr = (INT16*)(pBuffer + nOffSet_full);
					INT16* pData = arr + 3;
					for (int i = 0; i < length; i++)
					{
						if (rf_data_file_handle != NULL)
							fwrite(pData, sizeof(INT16), 1, rf_data_file_handle);
						pData += flag;
					}
				}
				j += row_step;
			}
		}
		else
		{
			j = row_start;
			while (j != row_end)
			{
				for (int p = 0; p < nPackets; p++)
				{
					int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * (j * nPackets + p);
					INT16* arr = (INT16*)(pBuffer + nOffSet_full);
					INT16* pData = arr + 2;
					for (int i = 0; i < length; i++)
					{
						if (rf_data_file_handle != NULL)
							fwrite(pData, sizeof(INT16), 1, rf_data_file_handle);
						pData += flag;
					}
				}
				j += row_step;
			}
		}
	}
	else
	{
		if (rf_data_source_point_id == 4)
		{
			j = row_start;
			while (j != row_end)
			{
				int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * j;
				INT16* arr = (INT16*)(pBuffer + nOffSet_full);
				INT16* pData = arr + 2;
				for (int i = 0; i < length; i++)
				{
					if (rf_data_file_handle != NULL)
						fwrite(pData, sizeof(INT16), 1, rf_data_file_handle);
					pData += flag;
				}
				j += row_step;
			}

			j = row_start;
			while (j != row_end)
			{
				int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * j;
				INT16* arr = (INT16*)(pBuffer + nOffSet_full);
				INT16* pData = (arr + 3);
				for (int i = 0; i < length; i++)
				{
					if (rf_data_file_handle != NULL)
						fwrite(pData, sizeof(INT16), 1, rf_data_file_handle);
					pData += flag;
				}
				j += row_step;
			}
		}
		else
		{
			j = row_start;
			while (j != row_end)
			{
				int nOffSet_full = pFrameInfo->UsgFrameInfoHeader.Pitch * j;
				INT16* arr = (INT16*)(pBuffer + nOffSet_full);
				INT16* pData = arr + 2;
				for (int i = 0; i < length; i++)
				{
					if (rf_data_file_handle != NULL)
						fwrite(pData, sizeof(INT16), 1, rf_data_file_handle);
					pData += flag;
				}
				j += row_step;
			}
		}
	}

	number_of_KBs = ftell(rf_data_file_handle) / 1024;

	bool tmp_stop = false;
	if ((check_for_stop == false) && (record_single_frame == false) && (recorded_n_frames >= number_of_frames_to_record))
		tmp_stop = true;
	if (do_stop)
		tmp_stop = true;
	if (tmp_stop)
		StopRfWrite();

} // void CsampleDlg::SetRFDataI32_full_frame

//----------------------------------------------------------------
// begin: sample grabber  callback
//----------------------------------------------------------------
HRESULT __stdcall SampleGrabberCallback::QueryInterface(REFIID riid, void** ppObj)
{
	if ((riid == IID_IUnknown) || (riid == IID_ISampleGrabberCB))
	{
		*ppObj = (void*)(this);
		AddRef();
		return S_OK;
	}
	*ppObj = NULL;
	return E_NOINTERFACE;
}
HRESULT __stdcall SampleGrabberCallbackCD::QueryInterface(REFIID riid, void** ppObj)
{
	if ((riid == IID_IUnknown) || (riid == IID_ISampleGrabberCB))
	{
		*ppObj = (void*)(this);
		AddRef();
		return S_OK;
	}
	*ppObj = NULL;
	return E_NOINTERFACE;
}
ULONG STDMETHODCALLTYPE SampleGrabberCallback::AddRef(void)
{
	return InterlockedIncrement(&m_nRefCount);
}

ULONG STDMETHODCALLTYPE SampleGrabberCallback::Release(void)
{
	long nRefCount = 0;
	nRefCount = InterlockedDecrement(&m_nRefCount);
	if (nRefCount == 0)
		delete this;
	return nRefCount;
}
ULONG STDMETHODCALLTYPE SampleGrabberCallbackCD::AddRef(void)
{
	return InterlockedIncrement(&m_nRefCount);
}

ULONG STDMETHODCALLTYPE SampleGrabberCallbackCD::Release(void)
{
	long nRefCount = 0;
	nRefCount = InterlockedDecrement(&m_nRefCount);
	if (nRefCount == 0)
		delete this;
	return nRefCount;
}
SampleGrabberCallback::SampleGrabberCallback()
	: m_pMediaType(NULL)
{
	m_nRefCount = 0;
	m_plugin = NULL;
	m_usg_wnd = NULL;
	m_usg_x = 0;
	m_usg_y = 0;
}

SampleGrabberCallback::~SampleGrabberCallback()
{
	if (m_pMediaType)
		DeleteMediaType(m_pMediaType);
	m_pMediaType = NULL;
}
SampleGrabberCallbackCD::SampleGrabberCallbackCD()
	: m_pMediaType(NULL)
{
	m_nRefCount = 0;
	m_plugin = NULL;
	m_usg_wnd = NULL;
	m_usg_x = 0;
	m_usg_y = 0;
}

SampleGrabberCallbackCD::~SampleGrabberCallbackCD()
{
	if (m_pMediaType)
		DeleteMediaType(m_pMediaType);
	m_pMediaType = NULL;
}
void SampleGrabberCallback::SetUsgWnd(CsampleDlg* wnd, int x, int y)
{
	m_usg_wnd = wnd;
	m_usg_x = x;
	m_usg_y = y;
}
void SampleGrabberCallbackCD::SetUsgWnd(CsampleDlg* wnd, int x, int y)
{
	m_usg_wnd = wnd;
	m_usg_x = x;
	m_usg_y = y;
}
void SampleGrabberCallback::SetPlugin(ISampleGrabber* plugin)
{
	m_plugin = plugin;
	if (!m_plugin)
		return;

	AM_MEDIA_TYPE mt;
	if (SUCCEEDED(m_plugin->GetConnectedMediaType(&mt)))
	{
		if (m_pMediaType)
			DeleteMediaType(m_pMediaType);
		m_pMediaType = NULL;
		m_pMediaType = CreateMediaType(&mt);
		FreeMediaType(mt);
	}
}
void SampleGrabberCallbackCD::SetPlugin(ISampleGrabber* plugin)
{
	m_plugin = plugin;
	if (!m_plugin)
		return;

	AM_MEDIA_TYPE mt;
	if (SUCCEEDED(m_plugin->GetConnectedMediaType(&mt)))
	{
		if (m_pMediaType)
			DeleteMediaType(m_pMediaType);
		m_pMediaType = NULL;
		m_pMediaType = CreateMediaType(&mt);
		FreeMediaType(mt);
	}
}
// Return the number of bytes used to store a scanline for the DIB.
// Rounded up to the nearest 32-bit boundary.
// ScanBytes(infoHeader.biWidth, infoHeader.biBitCount)
int ScanBytes(long w, int bpp)
{
	return (int)(((w * bpp + 31) & (~31)) / 8);
}

STDMETHODIMP SampleGrabberCallback::BufferCB(double SampleTime, BYTE* pBuffer, long BufferLen)
{
	return S_OK;
}
STDMETHODIMP SampleGrabberCallbackCD::BufferCB(double SampleTime, BYTE* pBuffer, long BufferLen)
{
	return S_OK;
}
// here we receive RF data
STDMETHODIMP SampleGrabberCallbackCD::SampleCB(double SampleTime, IMediaSample* pSample)
{
	HRESULT hr = S_OK;
	bool fUpdateGUI = false;
	do
	{
		if (!pSample)
			break;

		// first try to retrieve media type
		AM_MEDIA_TYPE* pmt;
		hr = pSample->GetMediaType(&pmt);
		if (hr == S_OK)
		{
			if (m_pMediaType)
				DeleteMediaType(m_pMediaType);
			m_pMediaType = pmt;
			fUpdateGUI = true;
		}

		int nSubFrameIndex = 0;
		IMediaSample2* pSample2;
		AM_SAMPLE2_PROPERTIES aspSampleProps;
		if (SUCCEEDED(pSample->QueryInterface(IID_IMediaSample2, (void**)&pSample2)))
		{
			HRESULT hr = pSample2->GetProperties(sizeof(aspSampleProps), (PBYTE)&aspSampleProps);
			pSample2->Release();

			if (SUCCEEDED(hr))
			{
				nSubFrameIndex = (aspSampleProps.dwTypeSpecificFlags >> 4) & 0xf;
			}
		}

		if (!m_usg_wnd)
			break;
		if (!m_pMediaType || !m_pMediaType->pbFormat)
			break;

		if (!IsEqualGUID(m_pMediaType->majortype, KSDATAFORMAT_TYPE_ULTRASOUND))
			break;
		if (!IsEqualGUID(m_pMediaType->subtype, KSDATAFORMAT_SUBTYPE_ARTUSDEVICE))
			break;
		if (!IsEqualGUID(m_pMediaType->formattype, KSDATAFORMAT_SPECIFIER_ULTRASOUNDINFOCDRF) && !IsEqualGUID(m_pMediaType->formattype, KSDATAFORMAT_SPECIFIER_ULTRASOUNDINFOPWRF))
			break;

		BYTE* pBuffer = 0;
		long BufferLen = 0;

		hr = pSample->GetPointer(&pBuffer);
		if (FAILED(hr))
			break;

		if (!pBuffer)
			break;

		BufferLen = pSample->GetActualDataLength();
		if (!BufferLen)
			break;

		if (IsEqualGUID(m_pMediaType->formattype, KSDATAFORMAT_SPECIFIER_ULTRASOUNDINFOCDRF) || IsEqualGUID(m_pMediaType->formattype, KSDATAFORMAT_SPECIFIER_ULTRASOUNDINFOPWRF))
		{
			PULTRASOUNDRF_INFO pFrameInfo = (PULTRASOUNDRF_INFO)m_pMediaType->pbFormat;

			if (BufferLen >= (long)pFrameInfo->UsgFrameInfoHeader.FrameSize)
				m_usg_wnd->ProcessSample(pBuffer, BufferLen, pFrameInfo, nSubFrameIndex, fUpdateGUI);
		}

	} while (false);
	return S_OK;
}
// here we receive RF data
STDMETHODIMP SampleGrabberCallback::SampleCB(double SampleTime, IMediaSample* pSample)
{
	HRESULT hr = S_OK;
	bool fUpdateGUI = false;
	do
	{
		if (!pSample)
			break;

		// first try to retrieve media type
		AM_MEDIA_TYPE* pmt;
		hr = pSample->GetMediaType(&pmt);
		if (hr == S_OK)
		{
			if (m_pMediaType)
				DeleteMediaType(m_pMediaType);
			m_pMediaType = pmt;
			fUpdateGUI = true;
		}

		int nSubFrameIndex = 0;
		IMediaSample2* pSample2;
		AM_SAMPLE2_PROPERTIES aspSampleProps;
		if (SUCCEEDED(pSample->QueryInterface(IID_IMediaSample2, (void**)&pSample2)))
		{
			HRESULT hr = pSample2->GetProperties(sizeof(aspSampleProps), (PBYTE)&aspSampleProps);
			pSample2->Release();

			if (SUCCEEDED(hr))
			{
				nSubFrameIndex = (aspSampleProps.dwTypeSpecificFlags >> 4) & 0xf;
			}
		}


		if (!m_usg_wnd)
			break;
		if (!m_pMediaType || !m_pMediaType->pbFormat)
			break;

		if (!IsEqualGUID(m_pMediaType->majortype, KSDATAFORMAT_TYPE_ULTRASOUND))
			break;
		if (!IsEqualGUID(m_pMediaType->subtype, KSDATAFORMAT_SUBTYPE_ARTUSDEVICE))
			break;
		if (!IsEqualGUID(m_pMediaType->formattype, KSDATAFORMAT_SPECIFIER_ULTRASOUNDINFOCH) && !IsEqualGUID(m_pMediaType->formattype, KSDATAFORMAT_SPECIFIER_ULTRASOUNDINFORF))
			break;

		BYTE* pBuffer = 0;
		long BufferLen = 0;

		hr = pSample->GetPointer(&pBuffer);
		if (FAILED(hr))
			break;

		if (!pBuffer)
			break;

		BufferLen = pSample->GetActualDataLength();
		if (!BufferLen)
			break;

		if (IsEqualGUID(m_pMediaType->formattype, KSDATAFORMAT_SPECIFIER_ULTRASOUNDINFORF))
		{
			PULTRASOUNDRF_INFO pFrameInfo = (PULTRASOUNDRF_INFO)m_pMediaType->pbFormat;

			if (BufferLen >= (long)pFrameInfo->UsgFrameInfoHeader.FrameSize)
				m_usg_wnd->ProcessSample(pBuffer, BufferLen, pFrameInfo, nSubFrameIndex, fUpdateGUI);
		}
		else if (IsEqualGUID(m_pMediaType->formattype, KSDATAFORMAT_SPECIFIER_ULTRASOUNDINFOCH))
		{
			PULTRASOUNDRF_CH_INFO pFrameInfo = (PULTRASOUNDRF_CH_INFO)m_pMediaType->pbFormat;

			if (BufferLen >= (long)pFrameInfo->UsgFrameInfoHeader.FrameSize)
				m_usg_wnd->ProcessSample(pBuffer, BufferLen, pFrameInfo, nSubFrameIndex, fUpdateGUI);
		}

	} while (false);
	return S_OK;
}

//----------------------------------------------------------------
// end: sample grabber callback
//----------------------------------------------------------------

//----------------------------------------------------------------
// begin: scan converter callback
//----------------------------------------------------------------

HRESULT __stdcall ScanConverterCallback::QueryInterface(REFIID riid, void** ppObj)
{
	if (riid == IID_IUnknown || riid == IID_IUsgfwScanConverterPluginCB)
	{
		*ppObj = (void*)(this);
		AddRef();
		return S_OK;
	}
	*ppObj = NULL;
	return E_NOINTERFACE;
}

//------------------------------

ULONG STDMETHODCALLTYPE ScanConverterCallback::AddRef(void)
{
	return InterlockedIncrement(&m_nRefCount);
}

//------------------------------

ULONG STDMETHODCALLTYPE ScanConverterCallback::Release(void)
{
	long nRefCount = 0;
	nRefCount = InterlockedDecrement(&m_nRefCount);
	if (nRefCount == 0)
		delete this;
	return nRefCount;
}

//------------------------------

ScanConverterCallback::ScanConverterCallback()
{
	m_nRefCount = 0;
	m_plugin = NULL;
	m_usg_wnd = NULL;
	m_usg_x = 0;
	m_usg_y = 0;
}

//------------------------------

ScanConverterCallback::~ScanConverterCallback()
{
}

//------------------------------

void ScanConverterCallback::SetUsgWnd(HWND wnd, int x, int y)
{
	m_usg_wnd = wnd;
	m_usg_x = x;
	m_usg_y = y;
}

//------------------------------

void ScanConverterCallback::SetPlugin(IUsgfwScanConverterPlugin* plugin)
{
	m_plugin = plugin;
}

//------------------------------

HRESULT ScanConverterCallback::InterimOutBufferCB(THIS_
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
	if ((m_plugin == NULL) || (m_usg_wnd == NULL) || (pBufferOut == NULL) || (nOutBufferLen == NULL))
		return S_OK;

	AM_MEDIA_TYPE mtOut;
	VIDEOINFO* pVideoInfo = NULL;

	if (m_plugin->GetConnectedMediaType(PINDIR_OUTPUT, &mtOut) != S_OK)
		return S_OK;

	// get output image format
	pVideoInfo = (VIDEOINFO*)mtOut.pbFormat;
	if (pVideoInfo == NULL)
	{
		FreeMediaType(mtOut);
		return S_OK;
	}

	int output_width, output_height, output_bits_per_pixel, output_pitch;
	output_width = pVideoInfo->bmiHeader.biWidth;
	output_height = abs(pVideoInfo->bmiHeader.biHeight);
	output_bits_per_pixel = pVideoInfo->bmiHeader.biBitCount;
	output_pitch = ScanBytes(output_width, output_bits_per_pixel);

	if (IsEqualGUID(mtOut.subtype, MEDIASUBTYPE_RGB555))
		output_bits_per_pixel = 15;

	FreeMediaType(mtOut);
	//------------------------------------------------------
	if (using_rf_stream == false) // if using B stream
	{
		if (freeze_after_scanning_frames_num > 0)
		{
			freeze_after_scanning_frames_num--;
			if (freeze_after_scanning_frames_num <= 0)
			{
				freeze_after_scanning_frames_num = 0;
				::PostMessage(m_usg_wnd, WM_MESSAGE_FREEZE_AFTER_SCANNING, 0, 0);
				//::SendMessage(m_usg_wnd, WM_MESSAGE_FREEZE_AFTER_SCANNING, 0, 0);
			}
		}
	}
	//------------------------------------------------------

	return S_OK;
} // HRESULT ScanConverterCallback::BufferCB

//----------------------------------------------------------------
// end: scan converter callback
//----------------------------------------------------------------

// timer to update FPS
void CsampleDlg::OnTimer(UINT_PTR nIDEvent)
{
	ScWdScope wd_(L"OnTimer (исходный таймер RFDC: FPS, get_FramesDrawn/get_CurrentPosition, RF)");
	SCAN_STATE scan_state;
	data_view->get_ScanState(&scan_state);
	CINE_STATE state = CINE_STATE_PLAY;
	m_pUsgCine->get_State(&state);

	if ((number_of_KBs != 0) && (m_recording_controls != NULL))
		m_recording_controls->SetFileSizeKB(number_of_KBs);

	if ((scan_state == SCAN_STATE_RUN) && (state == CINE_STATE_STOP))
	{
		LARGE_INTEGER fps_time2;
		LARGE_INTEGER fps_freq;
		QueryPerformanceCounter(&fps_time2);
		QueryPerformanceFrequency(&fps_freq);
		double time_diff_s = 1;
		if (fps_freq.QuadPart != 0)
			time_diff_s = (double)(fps_time2.QuadPart - fps_time.QuadPart) / fps_freq.QuadPart;

		fps_time.QuadPart = fps_time2.QuadPart;

		TCHAR buf[MAX_PATH];
		LONGLONG nFramesScannedRF = 0;

		if (m_pUsgCineRFBCDPW)
			m_pUsgCineRFBCDPW->get_CurrentPosition(&nFramesScannedRF);
		else
			nFramesScannedRF = m_nFramesScannedRF = 0;

		int tmp_fps = (int)round((double)m_nFramesNumberRF / time_diff_s);
		int tmp_fps2 = (int)round((double)(nFramesScannedRF - m_nFramesScannedRF) / time_diff_s);
		if (using_regs_line_mode)
		{
			if (rf_data_source_point_id == 1) // lines 1, 2 interleaving
			{
				tmp_fps = m_nFramesNumberRF * regs_lines_num / 2;
				tmp_fps2 = tmp_fps2 * regs_lines_num / 2;
			}
			else if (rf_data_source_point_id == 4) // lines 1, 2 simultaneously
			{
				tmp_fps = m_nFramesNumberRF * regs_lines_num;
				tmp_fps2 = tmp_fps2 * regs_lines_num;
			}
			swprintf_s(buf, MAX_PATH, L"Lines FPS: %d / %d", tmp_fps, tmp_fps2);
		}
		else
			swprintf_s(buf, MAX_PATH, L"RF FPS: %d / %d", tmp_fps, tmp_fps2);
		m_nFramesScannedRF = nFramesScannedRF;
		m_lblFpsRF.SetWindowText(buf);

		LONG nFramesDrawn = 0;
		LONGLONG nFramesScanned = 0;

		if (m_pUsgCineB)
			m_pUsgCineB->get_CurrentPosition(&nFramesScanned);
		else
			nFramesScanned = m_nFramesScannedB = 0;

		if (m_pUsgQualProp)
			m_pUsgQualProp->get_FramesDrawn(&nFramesDrawn);
		else
			nFramesDrawn = m_nFramesDrawnB = 0;
		swprintf_s(buf, MAX_PATH, L"B FPS: %d / %d", (int)round((double)(nFramesDrawn - m_nFramesDrawnB) / time_diff_s), (int)round((double)(nFramesScanned - m_nFramesScannedB) / time_diff_s));
		m_nFramesDrawnB = nFramesDrawn;
		m_nFramesScannedB = nFramesScanned;
		m_lblFpsB.SetWindowText(buf);

		if (!m_pUsgQualProp)
			m_nFramesDrawnB = 0;

		m_nFramesNumberRF = 0;
	} // if (scan_state == SCAN_STATE_RUN)

	UpdateCineFrameIndicator();

	if ((scan_state == SCAN_STATE_RUN) && (state == CINE_STATE_PLAY))
		UpdateFrameSliderCurrent();

	__super::OnTimer(nIDEvent);
}

void CsampleDlg::StartTimer(void)
{
	// start timer
	m_nTimer = (int)SetTimer(1, 1000, 0);
}

void CsampleDlg::StopTimer(void)
{
	KillTimer(m_nTimer);
	m_nTimer = 0;
}

// previous cine frame button click
void CsampleDlg::OnBnClickedCinePrev()
{
	do
	{
		if (!m_pUsgCine)
			break;
		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);
		if (state == CINE_STATE_PLAY)
			m_pUsgCine->put_State(CINE_STATE_STOP);

		INT64 position;
		INT64 start;
		INT64 end;

		// get current cine position
		m_pUsgCine->get_CurrentPosition(&position);

		// get continuous interval (without time gaps)
		m_pUsgCine->GetContinuousInterval(position, &start, &end);

		// calculate new current position
		position = max(start, position - 1);

		// set new current position
		m_pUsgCine->put_CurrentPosition(position);

		UpdateCineFrameIndicator();
		UpdateFrameSliderCurrent();

	} while (false);
}

// cine play button click
void CsampleDlg::OnBnClickedCinePlay()
{
	do
	{
		if (!m_pUsgCine)
			break;

		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);

		if (state == CINE_STATE_PLAY)
			break;

		INT64 position;
		INT64 start;
		INT64 end;

		// get current cine position
		m_pUsgCine->get_CurrentPosition(&position);

		// get continuous interval (without time gaps)
		m_pUsgCine->GetContinuousInterval(position, &start, &end);

		// set stop position
		m_pUsgCine->put_StopPosition(end);


		// if we are at the end of cine, set new current positions at the beginning of cine
		if (position == end)
			m_pUsgCine->put_CurrentPosition(start);

		m_pUsgCine->put_State(CINE_STATE_PLAY);

		UpdateCineFrameIndicator();
		UpdateFrameSliderCurrent();
	}

	while (false);
}

// cine stop button click
void CsampleDlg::OnBnClickedCineStop()
{
	do
	{
		if (!m_pUsgCine)
			break;

		CINE_STATE state = CINE_STATE_STOP;
		m_pUsgCine->get_State(&state);

		if (state == CINE_STATE_STOP)
			break;

		m_pUsgCine->put_State(CINE_STATE_STOP);

		UpdateCineFrameIndicator();
		UpdateFrameSliderCurrent();

	} while (false);
}

// next cine frame button click
void CsampleDlg::OnBnClickedCineNext()
{
	do
	{
		if (!m_pUsgCine)
			break;
		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);

		if (state == CINE_STATE_PLAY)
			m_pUsgCine->put_State(CINE_STATE_STOP);

		INT64 position;
		INT64 start;
		INT64 end;

		// get current cine position
		m_pUsgCine->get_CurrentPosition(&position);

		// get continuous interval (without time gaps)
		m_pUsgCine->GetContinuousInterval(position, &start, &end);

		// calculate new current position
		position = min(end, position + 1);

		// set new current position
		m_pUsgCine->put_CurrentPosition(position);

		UpdateCineFrameIndicator();
		UpdateFrameSliderCurrent();

	} while (false);
}

// update string value on cine frame indicator
void CsampleDlg::UpdateCineFrameIndicator()
{
	CString str = L"-/-";

	if ((m_pUsgCine != NULL) && (data_view != NULL))
	{
		SCAN_STATE scan_state;
		data_view->get_ScanState(&scan_state);
		CINE_STATE state = CINE_STATE_PLAY;
		m_pUsgCine->get_State(&state);

		if ((scan_state == SCAN_STATE_RUN) && (state == CINE_STATE_STOP))
		{
			INT64 position;
			INT64 start;
			INT64 end;

			// get current cine position
			m_pUsgCine->get_CurrentPosition(&position);

			// get continuous interval (without time gaps)
			m_pUsgCine->GetContinuousInterval(position, &start, &end);

			int tmp_total;
			tmp_total = (int)(end - start + 1);

			str.Format(L"-/%d", tmp_total);
		}
		else
		{
			INT64 position;
			INT64 start;
			INT64 end;

			// get current cine position
			m_pUsgCine->get_CurrentPosition(&position);

			// get continuous interval (without time gaps)
			m_pUsgCine->GetContinuousInterval(position, &start, &end);

			int tmp_current;
			int tmp_total;
			tmp_current = (int)(position - start + 1);
			tmp_total = (int)(end - start + 1);

			str.Format(L"%d/%d", tmp_current, tmp_total);
		}
	}

	SetDlgItemText(IDC_CINE_FRAME, str);
}

// connected probe
HRESULT CsampleDlg::OnProbeArrive(IUnknown* pUsgProbe, ULONG* reserved)
{
	CString str;
	// *reserved - index in Usgfw2 ProbesCollection
	str.Format(L"OnProbeArrive; idx=%d;", *reserved);
	WriteToLog(str);
	PostMessage(WM_MESSAGE_PROBE_ARRIVE, 0, *reserved);
	return S_OK;
}

// connected beamformer
HRESULT CsampleDlg::OnBeamformerArrive(IUnknown* pUsgBeamformer, ULONG* reserved)
{
	CString str;
	// *reserved - index in Usgfw2 BeamformersCollection
	str.Format(L"OnBeamformerArrive; idx=%d;", *reserved);
	WriteToLog(str);
	return S_OK;
}

// removed probe
HRESULT CsampleDlg::OnProbeRemove(IUnknown* pUsgProbe, ULONG* reserved)
{
	CString str;
	// *reserved - index in Usgfw2 ProbesCollection
	str.Format(L"OnProbeRemove; idx=%d;", *reserved);
	WriteToLog(str);
	PostMessage(WM_MESSAGE_PROBE_REMOVE, 0, *reserved);
	return S_OK;
}

// removed beamformer
HRESULT CsampleDlg::OnBeamformerRemove(IUnknown* pUsgBeamformer, ULONG* reserved)
{
	CString str;
	// *reserved - index in Usgfw2 BeamformersCollection
	str.Format(L"OnBeamformerRemove; idx=%d;", *reserved);
	WriteToLog(str);
	return S_OK;
}

HRESULT CsampleDlg::OnProbeStateChanged(IUnknown* pUsgProbe, ULONG* reserved)
{
	WriteToLog(L"OnProbeStateChanged");
	return S_OK;
}

HRESULT CsampleDlg::OnBeamformerStateChanged(IUnknown* pUsgBeamformer, ULONG* reserved)
{
	WriteToLog(L"OnBeamformerStateChanged");
	return S_OK;
}

// check scanning type radiobutton depending on current value
void CsampleDlg::ScanTypeUpdateGUI()
{
	if (m_b_controls != NULL)
		m_b_controls->ScanTypeUpdateGUI();
}

LONG CsampleDlg::ScanTypeGet()
{
	LONG val = SCAN_TYPE_NORMAL;
	if (scan_type_ctrl != NULL)
		scan_type_ctrl->get_Current(&val);
	return val;
}

void CsampleDlg::ScanTypeSet(int id)
{
	if (scan_type_ctrl == NULL) return;
	scan_type_ctrl->put_Current(id);
}

void CsampleDlg::RecordNFramesUpdateGUI()
{
	if (m_recording_controls != NULL)
		m_recording_controls->RecordNFramesUpdateGUI();
}

// -----------------------------------------------
// begin: HID
// -----------------------------------------------

// find our HID device (with specified VID, PID, Usage Page, Usage) and start using it
void CsampleDlg::SetHidDevice()
{
	StopReading();			// before setting new device, stop using current device
	m_hid_device = NULL;

	CHidDevice* pHidDevice;
	pHidDevice = (CHidDevice*)GetFirstHidDevice();

	// loop through all hid devices and find our device
	while (pHidDevice)
	{
		if ((pHidDevice->m_HidAttributes.VendorID == m_vid)
			&& (pHidDevice->m_HidAttributes.ProductID == m_pid)
			&& (pHidDevice->m_HidCaps.UsagePage == m_usage_page)
			&& (pHidDevice->m_HidCaps.Usage == m_usage)
			&& (pHidDevice->m_pHidPpd != NULL)
			)
		{
			m_hid_device = pHidDevice;
			pHidDevice = NULL;
			StartReading(); // start reading input HID reports from device
		}
		else
		{
			pHidDevice = (CHidDevice*)GetNextHidDevice();
		}
	} // while (pHidDevice)

}

void CsampleDlg::HIDCallbackFunction(CsampleDlg* context, CHidDevice* pHidDevice, UINT uHidCode)
{
	if (g_app_closing != 0)
		return;

	// added HID device
	if (uHidCode == HIDCB_NOTIFY_DEVICE_ADDED)
	{
		if (pHidDevice != NULL)
		{
			int vid, pid;
			vid = pHidDevice->m_HidAttributes.VendorID;
			pid = pHidDevice->m_HidAttributes.ProductID;
			//if (context != NULL)
			//	context->
		}

		if (context != NULL)
			context->SetHidDevice();
	}
	// removed HID device
	else if (uHidCode == HIDCB_NOTIFY_DEVICE_REMOVED)
	{
		if (pHidDevice != NULL)
		{
			int vid, pid;
			vid = pHidDevice->m_HidAttributes.VendorID;
			pid = pHidDevice->m_HidAttributes.ProductID;
			//if (context != NULL)
			//	context->
		}

		if (context != NULL)
			context->SetHidDevice();
	}

}

// freeze/run message handler
LRESULT CsampleDlg::OnHidFreeze(WPARAM wParam, LPARAM lParam)
{
	FreezeRun();
	return 0;
}

// process received input HID report
void CsampleDlg::HandleReceivedData(HWND output_wnd)
{
	if (m_hid_device == NULL)
		return;
	if (m_hid_device->IsOpenForRead() == false)
		return;

	int len;
	len = m_hid_device->m_HidCaps.InputReportByteLength;
	if (len <= 1)
		return;

	//CString str;
	//CString str1;
	//str = "";
	//for (int i1=1; i1<len; i1++)
	//{
	//	str1 = "";
	//	str1.Format(L"0x%02X ", (byte)(m_hid_device->m_pInputReportBuffer[i1]));
	//	str += str1;
	//}
	//str += "\r\n";
	//OutputDebugString(str);

	if ((m_hid_device->m_pInputReportBuffer[1] == 1) && (output_wnd != NULL))
		::PostMessage(output_wnd, WM_MESSAGE_HID_FREEZE, 0, 0);
}

// start thread for reading input reports
void CsampleDlg::StartReading()
{
	if (m_hid_device == NULL)
		return;
	if (m_hid_device->IsOpenForRead() == false)
		return;
	ZeroMemory(&m_overlapped, sizeof(OVERLAPPED));
	m_overlapped.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
	m_thread_stop = 0;
	g_thread_finished = 0;

	m_read_thread = AfxBeginThread(&CsampleDlg::ReadThreadProc, this);
}

// stop reading input reports and wait for thread completion
void CsampleDlg::StopReading()
{
	if (m_hid_device == NULL)
		return;
	if (m_hid_device->IsOpenForRead() == false)
		return;
	InterlockedExchange(&m_thread_stop, 1);

	if (m_read_in_progress)
		CancelIoEx(m_hid_device->GetDeviceHandle(), NULL);

	for (int i1 = 0; i1 < 10; i1++)
	{
		if (g_thread_finished <= 0)
			Sleep(100);
	}

	g_thread_finished = 1;
	if (m_overlapped.hEvent != NULL)
	{
		CloseHandle(m_overlapped.hEvent);
		m_overlapped.hEvent = NULL;
	}
}

// read input report from HID device
// if is returned false, then reading loop (and thread) will be finished
bool CsampleDlg::ReadReport(HWND output_wnd)
{
	if (m_thread_stop > 0)
		return false;
	if (g_app_closing > 0)
		return false;
	if (output_wnd == NULL)
		return false;

	if (m_hid_device == NULL)
		return false;
	if (m_hid_device->IsOpenForRead() == false)
		return false;

	DWORD bytesRead;

	BOOL res;
	// read input report from HID device
	m_read_in_progress = true;
	res = ReadFile(m_hid_device->GetDeviceHandle(),
		m_hid_device->m_pInputReportBuffer,
		m_hid_device->m_HidCaps.InputReportByteLength,
		&bytesRead,
		&m_overlapped);
	m_read_in_progress = false;
	if (!res)
	{
		if (GetLastError() == ERROR_IO_PENDING)
		{
			DWORD resW = WaitForSingleObject(m_overlapped.hEvent, 100);
			if (resW != WAIT_OBJECT_0) // timeout
			{
				if (m_thread_stop > 0)
				{
					return false;
				}
				else
				{
					CancelIoEx(m_hid_device->GetDeviceHandle(), NULL);
					return true; // true, because we do not want to terminate reading
				}
			}

			if (m_hid_device == NULL)
				return false;
			res = GetOverlappedResult(m_hid_device->GetDeviceHandle(), &m_overlapped, &bytesRead, FALSE);
		}

	}
	if (!res)
		return false;

	if (m_hid_device == NULL)
		return false;
	if (bytesRead != m_hid_device->m_HidCaps.InputReportByteLength)
		return false;
	if (m_thread_stop > 0)
		return false;

	HandleReceivedData(output_wnd);

	if (m_thread_stop > 0)
		return false;

	return true;
}

// reading thread procedure
UINT CsampleDlg::ReadThreadProc(LPVOID pParam)
{
	CsampleDlg* dlg = (CsampleDlg*)pParam;

	if (dlg == NULL)
	{
		InterlockedIncrement(&g_thread_finished);
		return 1;
	}

	// read reports
	while (dlg->ReadReport(((CDialog*)dlg)->m_hWnd))
	{
	}

	InterlockedIncrement(&g_thread_finished);

	AfxEndThread(0, 1);

	return 0;

}

// -----------------------------------------------
// end: HID
// -----------------------------------------------

void CsampleDlg::OptionsSave()
{
	CString fn;
	fn = OptionsGetFn();

	CString section = L"Default";
	WriteSettingsInt(section, L"rf_data_source_point_id", rf_data_source_point_id, fn);
	WriteSettingsInt(section, L"rf_iq_autofit", rf_iq_autofit, fn);
	WriteSettingsInt(section, L"rf_number_of_frames_to_record", number_of_frames_to_record, fn);
	WriteSettingsFloat(section, L"rf_data_i_scale", (float)rf_data_i_scale2, fn);
	WriteSettingsFloat(section, L"rf_data_q_scale", (float)rf_data_q_scale2, fn);
	WriteSettingsInt(section, L"rf_iq_display_range_bits", display_range, fn);
	WriteSettingsInt(section, L"cine_size_mb", cine_size_mb, fn);
}

void CsampleDlg::OptionsLoad()
{
	CString fn;
	fn = OptionsGetFn();

	const int BUF_SIZE = 64;
	TCHAR buf[BUF_SIZE];
	CString section = L"Default";

	CString str;

	int id;
	if (GetPrivateProfileString(section, L"rf_data_source_point_id", L"", buf, BUF_SIZE, fn) > 0)
		id = _wtoi(buf);
	else
		id = 4;
	SetRfDataSourceByPointId(id);

	if (GetPrivateProfileString(section, L"rf_iq_autofit", L"", buf, BUF_SIZE, fn) > 0)
	{
		if (_wtoi(buf) == 1)
			rf_iq_autofit = true;
		else
			rf_iq_autofit = false;
	}

	if (GetPrivateProfileString(section, L"rf_number_of_frames_to_record", L"", buf, BUF_SIZE, fn) > 0)
		number_of_frames_to_record = _wtoi(buf);
	else
		number_of_frames_to_record = 100;
	if (number_of_frames_to_record <= 0)
		number_of_frames_to_record = 100;

	if (GetPrivateProfileString(section, L"rf_data_i_scale", L"", buf, BUF_SIZE, fn) > 0)
		rf_data_i_scale2 = _wtof(buf);
	else
		rf_data_i_scale2 = 1;
	if (rf_data_i_scale2 <= 0)
		rf_data_i_scale2 = 1;

	if (GetPrivateProfileString(section, L"rf_data_q_scale", L"", buf, BUF_SIZE, fn) > 0)
		rf_data_q_scale2 = _wtof(buf);
	else
		rf_data_q_scale2 = 1;
	if (rf_data_q_scale2 <= 0)
		rf_data_q_scale2 = 1;

	if (GetPrivateProfileString(section, L"rf_iq_display_range_bits", L"", buf, BUF_SIZE, fn) > 0)
		display_range = _wtoi(buf);
	else
		display_range = 8;
	if (display_range < 2)
		display_range = 8;
	if (display_range > 16)
		display_range = 16;

	if (GetPrivateProfileString(section, L"cine_size_mb", L"", buf, BUF_SIZE, fn) > 0)
		cine_size_mb = _wtoi(buf);
	else
		cine_size_mb = 0; // 0 means that cine size is left as is
}

CString CsampleDlg::OptionsGetFn()
{
	TCHAR path[_MAX_PATH];
	TCHAR fn[_MAX_PATH];
	TCHAR drive[_MAX_DRIVE];
	TCHAR dir[_MAX_DIR];
	TCHAR fname[_MAX_FNAME];
	TCHAR ext[_MAX_EXT];
	GetModuleFileName(NULL, path, _MAX_PATH);
	_wsplitpath_s(path, drive, _MAX_DRIVE, dir, _MAX_DIR, fname, _MAX_FNAME, ext, _MAX_EXT);
	_wmakepath_s(fn, _MAX_PATH, drive, dir, L"options", L"ini");
	return CString(fn);
}

void CsampleDlg::UpdateAutofitGUI()
{
	if (rf_iq_autofit)
		iq_autofit_check.SetCheck(BST_CHECKED);
	else
		iq_autofit_check.SetCheck(BST_UNCHECKED);

	CString str;
	if (using_regs_line_mode)
		str = L"Lines 1, 2 Autofit";
	else
		str = L"I, Q Autofit";
	SetDlgItemText(IDC_AUTOFIT_CHECK, str);

}

void CsampleDlg::OnBnClickedAutofitCheck()
{
	rf_iq_autofit = (iq_autofit_check.GetCheck() == BST_CHECKED);
	//	UpdateAutofitGUI();
	PaintRFData();
	OptionsSave();
	EnableDisableUserInterfaceControls();
}

void CsampleDlg::DisplayRangeUpdateGUI()
{
	CString str;
	if (using_regs_line_mode)
		str.Format(L"Lines 1, 2 Display Range: \u00B1%d bits", display_range);
	else
		str.Format(L"I, Q Display Range: \u00B1%d bits", display_range);
	SetDlgItemText(IDC_DISPLAY_RANGE_STATIC, str);
}

void CsampleDlg::DisplayRangeSetPrevNext(int dx)
{
	if (dx < 0)
	{
		display_range = display_range - 1;
		if (display_range < 2)
			display_range = 2;
	}
	else if (dx > 0)
	{
		display_range = display_range + 1;
		if (display_range > 16)
			display_range = 16;
	}
}

void CsampleDlg::OnBnClickedDisplayRangePrevButton()
{
	ProcessControlCommand(IDC_DISPLAY_RANGE_PREV_BUTTON, -1);
}

void CsampleDlg::OnBnClickedDisplayRangeNextButton()
{
	ProcessControlCommand(IDC_DISPLAY_RANGE_NEXT_BUTTON, 1);
}

void CsampleDlg::InitializeKsControl()
{
	do
	{
		if ((data_view == NULL) || (probe == NULL))
			return;

		CComBSTR device_path = L"";

		IUnknown* tmp_obj = NULL;
		probe->get_Beamformer(&tmp_obj);
		if (tmp_obj != NULL)
		{
			IBeamformer* tmp_beamformer = NULL;
			HRESULT hr = S_OK;
			hr = tmp_obj->QueryInterface(IID_IBeamformer, (void**)&tmp_beamformer);
			tmp_obj->Release();
			if ((hr != S_OK) || (tmp_beamformer == NULL))
				tmp_beamformer = NULL;
			if (tmp_beamformer != NULL)
			{
				tmp_beamformer->get_DisplayName(&device_path);
			}
			SAFE_RELEASE(tmp_beamformer);
		}

		CComPtr<IMoniker> moniker;
		IBaseFilter* pBaseFilter = NULL;

		CComPtr<ICreateDevEnum> devEnum;
		HRESULT hr = devEnum.CoCreateInstance(CLSID_SystemDeviceEnum);
		if (hr != S_OK)
			break;

		CComPtr<IEnumMoniker> enumMoniker;
		hr = devEnum->CreateClassEnumerator(CLSID_UltrasonicBeamformer, &enumMoniker, 0);
		if (hr != S_OK)
			break;

		LPOLESTR pDevicePath = NULL;
		while (enumMoniker->Next(1, &moniker, NULL) == S_OK)
		{
			LPOLESTR pDisplayName = NULL;
			if (moniker->GetDisplayName(NULL, NULL, &pDisplayName) != S_OK)
			{
				moniker.Release();
				continue;
			}

			do
			{
				CComPtr<IPersist> pPersist;

				if (moniker->BindToStorage(0, 0, IID_IPersist, (void**)&pPersist) != S_OK)
					break;

				VARIANT varFilterClsid;
				varFilterClsid.vt = VT_BSTR;
				CLSID clsidFilter;

				// Read CLSID string from property bag   
				hr = pPersist->GetClassID(&clsidFilter);

			} while (false);

			// check if device is supported
			_wcsupr(pDisplayName);
			bool ret = true; // (wcsstr(pDisplayName, L"VID_FFFF&PID_3430") != NULL)
			//|| (wcsstr(pDisplayName, L"VID_FFFF&PID_3436") != NULL)
			//|| (wcsstr(pDisplayName, L"VID_FFFF&PID_3438") != NULL)
			//|| (wcsstr(pDisplayName, L"VID_FFFF&PID_343B") != NULL);

		// check if enumerated device is device for that we created data_view
			bool ret2 = (_wcsicmp(pDisplayName, device_path) == 0);

			CoTaskMemFree(pDisplayName);

			if (!ret || !ret2)
			{
				moniker.Release();
				continue;
			}

			hr = moniker->BindToObject(NULL, NULL, __uuidof(IBaseFilter), (LPVOID*)&pBaseFilter);
			if (hr != S_OK)
				pBaseFilter = NULL;

			moniker.Release();
			if (!pBaseFilter)
				continue;

			m_iKsControl = pBaseFilter;
			pBaseFilter->Release();
			pBaseFilter = NULL;

			if (m_iKsControl)
				break;
		}

	} while (false);
}

void CsampleDlg::ReleaseKsControl()
{
	if (m_iKsControl)
		m_iKsControl.Release();
}

// ----------------------------------------
// begin: line registers
// ----------------------------------------

bool CsampleDlg::RegsAvailable()
{
	return (m_iKsControlRegs != NULL);
}

void CsampleDlg::RegsReset()
{
	if (data_view == NULL)
		return;
	regs_line1_idx = -1;
	regs_line2_idx = -1;
	if (m_l1l2_controls != NULL)
		m_l1l2_controls->UpdateLines();

	if (!m_iKsControlRegs)
		return;

	DWORD cbReturned = 0;
	KSPROPERTY_USBARTUSREGS_S prop;
	WORD wDataBuffer[2] = { 0,0 };

	prop.property.Set = KSPROPSETID_UsbArtUsRegisters;
	prop.property.Id = KSPROPERTY_MEMORY_REGS;
	prop.property.Flags = KSPROPERTY_TYPE_SET;
	prop.dwRegistersArray = 0;
	prop.dwRegistersOffset = 69;

	bool done_freeze = false;
	SCAN_STATE state;
	data_view->get_ScanState(&state);
	if (state != SCAN_STATE_FREEZE)
	{
		data_view->put_ScanState(SCAN_STATE_FREEZE);
		done_freeze = true;
	}

	m_iKsControlRegs->KsProperty((PKSPROPERTY)&prop, sizeof(KSPROPERTY_USBARTUSREGS_S), wDataBuffer, sizeof(WORD) * 2, &cbReturned);

	if (done_freeze)
	{
		data_view->put_ScanState(SCAN_STATE_RUN);
		ForcePostprocOff(L"Run после записи регистров");	// C:\rx: TASK_rfdc_postproc_off.md (б)
	}
}

void CsampleDlg::RegsAttach()
{
	do
	{
		if ((data_view == NULL) || (probe == NULL))
			return;

		CComBSTR device_path = L"";

		IUnknown* tmp_obj = NULL;
		probe->get_Beamformer(&tmp_obj);
		if (tmp_obj != NULL)
		{
			IBeamformer* tmp_beamformer = NULL;
			HRESULT hr = S_OK;
			hr = tmp_obj->QueryInterface(IID_IBeamformer, (void**)&tmp_beamformer);
			tmp_obj->Release();
			if ((hr != S_OK) || (tmp_beamformer == NULL))
				tmp_beamformer = NULL;
			if (tmp_beamformer != NULL)
			{
				tmp_beamformer->get_DisplayName(&device_path);
			}
			SAFE_RELEASE(tmp_beamformer);
		}

		CComPtr<IMoniker> moniker;
		IBaseFilter* pBaseFilter = NULL;

		CComPtr<ICreateDevEnum> devEnum;
		HRESULT hr = devEnum.CoCreateInstance(CLSID_SystemDeviceEnum);
		if (hr != S_OK)
			break;

		CComPtr<IEnumMoniker> enumMoniker;
		hr = devEnum->CreateClassEnumerator(CLSID_UltrasonicBeamformer, &enumMoniker, 0);
		if (hr != S_OK)
			break;

		LPOLESTR pDevicePath = NULL;
		while (enumMoniker->Next(1, &moniker, NULL) == S_OK)
		{
			LPOLESTR pDisplayName = NULL;
			if (moniker->GetDisplayName(NULL, NULL, &pDisplayName) != S_OK)
			{
				moniker.Release();
				continue;
			}

			do
			{
				CComPtr<IPersist> pPersist;

				if (moniker->BindToStorage(0, 0, IID_IPersist, (void**)&pPersist) != S_OK)
					break;

				VARIANT varFilterClsid;
				varFilterClsid.vt = VT_BSTR;
				CLSID clsidFilter;

				// Read CLSID string from property bag   
				hr = pPersist->GetClassID(&clsidFilter);

			} while (false);

			// check if device is supported
			_wcsupr(pDisplayName);
			bool ret = (wcsstr(pDisplayName, L"VID_FFFF&PID_3430") != NULL)
				|| (wcsstr(pDisplayName, L"VID_FFFF&PID_3436") != NULL)
				|| (wcsstr(pDisplayName, L"VID_FFFF&PID_3438") != NULL)
				|| (wcsstr(pDisplayName, L"VID_FFFF&PID_343B") != NULL);

			// check if enumerated device is device for that we created data_view
			bool ret2 = (_wcsicmp(pDisplayName, device_path) == 0);

			CoTaskMemFree(pDisplayName);

			if (!ret || !ret2)
			{
				moniker.Release();
				continue;
			}

			hr = moniker->BindToObject(NULL, NULL, __uuidof(IBaseFilter), (LPVOID*)&pBaseFilter);
			if (hr != S_OK)
				pBaseFilter = NULL;

			moniker.Release();
			if (!pBaseFilter)
				continue;

			m_iKsControlRegs = pBaseFilter;
			pBaseFilter->Release();
			pBaseFilter = NULL;

			if (m_iKsControlRegs)
				break;
		}

		if (!m_iKsControlRegs)
			break;

		// check if direct control property is available
		ULONG cbReturned = 0;
		ULONG uFlags = 0;
		KSPROPERTY KsProperty;

		KsProperty.Set = KSPROPSET_UsbEchoBlasterControl;
		KsProperty.Id = KSPROPERTY_USBRAWCTRL;
		KsProperty.Flags = KSPROPERTY_TYPE_BASICSUPPORT;

		hr = m_iKsControlRegs->KsProperty(&KsProperty, sizeof(KSPROPERTY), &uFlags, sizeof(ULONG), &cbReturned);
		if (FAILED(hr))
		{
			m_iKsControlRegs.Release();
			break;
		}
		if ((cbReturned < sizeof(ULONG)) || !(uFlags & KSPROPERTY_TYPE_SET) || !(uFlags & KSPROPERTY_TYPE_GET))
		{
			m_iKsControlRegs.Release();
		}

		cbReturned = 0;
		uFlags = 0;

		KsProperty.Set = KSPROPSETID_UsbArtUsRegisters;
		KsProperty.Id = KSPROPERTY_MEMORY_REGS;
		KsProperty.Flags = KSPROPERTY_TYPE_BASICSUPPORT;

		hr = m_iKsControlRegs->KsProperty(&KsProperty, sizeof(KSPROPERTY), &uFlags, sizeof(ULONG), &cbReturned);
		if (FAILED(hr))
			break;
		if ((cbReturned < sizeof(ULONG)) || !(uFlags & KSPROPERTY_TYPE_SET) || !(uFlags & KSPROPERTY_TYPE_GET))
			break;

	} while (false);
}

int CsampleDlg::RegsGetLine1()
{
	if (m_l1l2_controls != NULL)
		return m_l1l2_controls->GetLine1();
	return 0;
}

int CsampleDlg::RegsGetLine2()
{
	if (m_l1l2_controls != NULL)
		return m_l1l2_controls->GetLine2();
	return 0;
}

void CsampleDlg::RegsWrite()
{
	if (!data_view)
		return;

	if (!m_iKsControlRegs)
	{
		using_regs_line_mode = false;
		return;
	}

	WORD wDataBuffer[2];
	wDataBuffer[0] = 0;
	wDataBuffer[1] = 0;

	regs_line1_idx = RegsGetLine1() - 1;
	regs_line2_idx = RegsGetLine2() - 1;

	if (scan_line_properties_b != NULL)
	{
		wDataBuffer[0] = (WORD)regs_line1_idx;
		wDataBuffer[1] = (WORD)regs_line2_idx;

		LONG min_line_idx, max_line_idx;
		scan_line_properties_b->GetScanLinesRange(&min_line_idx, &max_line_idx);
		bool write_zeros = false;
		if ((regs_line1_idx == -1) || (regs_line2_idx == -1))
			write_zeros = true;
		else if ((regs_line1_idx < min_line_idx) || (regs_line1_idx > max_line_idx) || (regs_line2_idx < min_line_idx) || (regs_line2_idx > max_line_idx))
		{
			write_zeros = true;
			CString str = L"";
			str.Format(L"Error. Allowed line numbers are from interval [%d;%d] or 0 to reset.", min_line_idx + 1, max_line_idx + 1);
			MessageBox(str, L"Error", MB_OK);
		}
		if (write_zeros)
		{
			wDataBuffer[0] = 0;
			wDataBuffer[1] = 0;
		}
	}

	DWORD cbReturned = 0;
	KSPROPERTY_USBARTUSREGS_S prop;

	prop.property.Set = KSPROPSETID_UsbArtUsRegisters;
	prop.property.Id = KSPROPERTY_MEMORY_REGS;
	prop.property.Flags = KSPROPERTY_TYPE_SET;
	prop.dwRegistersArray = 0;
	prop.dwRegistersOffset = 69;

	bool done_freeze = false;
	SCAN_STATE state;
	data_view->get_ScanState(&state);
	if (state != SCAN_STATE_FREEZE)
	{
		data_view->put_ScanState(SCAN_STATE_FREEZE);
		done_freeze = true;
	}

	m_iKsControlRegs->KsProperty((PKSPROPERTY)&prop, sizeof(KSPROPERTY_USBARTUSREGS_S), wDataBuffer, sizeof(WORD) * 2, &cbReturned);

	if (done_freeze)
	{
		data_view->put_ScanState(SCAN_STATE_RUN);
		ForcePostprocOff(L"Run после записи регистров");	// C:\rx: TASK_rfdc_postproc_off.md (б)
	}
}

void CsampleDlg::RegsClose()
{
	regs_line1_idx = -1;
	regs_line2_idx = -1;
	if (m_iKsControlRegs)
		m_iKsControlRegs.Release();
}

// set window width from first to last line
void CsampleDlg::RegsSetWindowWidth()
{
	if (!m_pUsgWindowRF)
		return;

	LONG depth1, depth2;
	LONG line1, line2;

	// get current RF window size
	m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);

	VALUE_STEPPING LinesRange;
	m_pUsgWindowRF->get_LinesRange(&LinesRange);
	line1 = LinesRange.minimum;
	line2 = LinesRange.maximum;

	// set new RF window size
	m_pUsgWindowRF->SetWindow(line1, line2, depth1, depth2);
}

// read the number of lines
void CsampleDlg::RegsUpdateLinesNum()
{
	if (!m_pUsgWindowRF)
		return;
	LONG depth1, depth2;
	LONG line1, line2;
	m_pUsgWindowRF->GetWindow(&line1, &line2, &depth1, &depth2);
	regs_lines_num = line2 - line1 + 1;
}

// ----------------------------------------
// end: line registers
// ----------------------------------------

void CsampleDlg::OnBnClickedGoToFrameButton()
{
	if (data_view == NULL)
		return;
	if (!m_pUsgCine)
		return;

	CString str = L"";
	go_to_frame_edit_ctrl.GetWindowText(str);
	int val;
	val = _wtoi(str);
	if (val <= 0)
	{
		MessageBox(L"Error. Please check frame number.", L"Error", MB_OK);
		return;
	}

	INT64 position;
	INT64 start;
	INT64 end;
	m_pUsgCine->get_CurrentPosition(&position);
	m_pUsgCine->GetContinuousInterval(position, &start, &end);

	position = start + val - 1;
	if (position > end)
		position = end;

	m_pUsgCine->put_CurrentPosition(position);

	UpdateCineFrameIndicator();
	UpdateFrameSliderCurrent();
}

void CsampleDlg::UpdateFrameSliderRange()
{
	if (data_view == NULL)
		return;
	if (!m_pUsgCine)
		return;

	int val_count = 1;

	SCAN_STATE state;
	data_view->get_ScanState(&state);

	INT64 position;
	INT64 start;
	INT64 end;
	m_pUsgCine->get_CurrentPosition(&position);
	m_pUsgCine->GetContinuousInterval(position, &start, &end);

	val_count = (int)(end - start + 1);

	HWND hslider = NULL;
	hslider = (HWND)(*(GetDlgItem(IDC_FRAME_SLIDER)));
	if (hslider == NULL)
		return;

	int tmp_page;
	tmp_page = (int)::SendMessage(hslider, TBM_GETPAGESIZE, 0L, 0L);
	if (tmp_page != 1)
		::SendMessage(hslider, TBM_SETPAGESIZE, 0, 1);

	int tmp_min, tmp_max;
	tmp_min = (int)::SendMessage(hslider, TBM_GETRANGEMIN, 0L, 0L);
	tmp_max = (int)::SendMessage(hslider, TBM_GETRANGEMAX, 0L, 0L);

	if ((tmp_min != 0) || (tmp_max != val_count - 1))
		::SendMessage(hslider, TBM_SETRANGE, TRUE, (LPARAM)MAKELONG(0, val_count - 1));
}

void CsampleDlg::UpdateFrameSliderCurrent()
{
	if (data_view == NULL)
		return;
	if (!m_pUsgCine)
		return;

	SCAN_STATE state;
	data_view->get_ScanState(&state);

	INT64 position;
	INT64 start;
	INT64 end;
	m_pUsgCine->get_CurrentPosition(&position);
	m_pUsgCine->GetContinuousInterval(position, &start, &end);

	int val_idx;
	val_idx = (int)(position - start);

	HWND hslider = NULL;
	hslider = (HWND)(*(GetDlgItem(IDC_FRAME_SLIDER)));
	if (hslider == NULL)
		return;

	// perform asynchronous trackbar update in order to avoid locking
	if (val_idx >= 0)
	{
		int tmp_pos;
		tmp_pos = (int)::SendMessage(hslider, TBM_GETPOS, 0, 0);
		if (val_idx != tmp_pos)
			::PostMessage(hslider, TBM_SETPOS, 1, val_idx);
	}
}

void CsampleDlg::FrameSliderGoToFrame(int idx)
{
	if (data_view == NULL)
		return;
	if (!m_pUsgCine)
		return;
	if (idx < 0)
		return;

	SCAN_STATE state;
	data_view->get_ScanState(&state);
	if (state != SCAN_STATE_FREEZE)
		return;

	INT64 position;
	INT64 start;
	INT64 end;
	m_pUsgCine->get_CurrentPosition(&position);
	m_pUsgCine->GetContinuousInterval(position, &start, &end);
	LONGLONG val;
	val = start + idx;
	if (val > end)
		val = end;

	m_pUsgCine->put_CurrentPosition(val);
}

void CsampleDlg::OnLButtonDown(UINT nFlags, CPoint point)
{
	int x, y;
	x = point.x;
	y = point.y;
	if ((x < img_x) || (x > (img_x + img_w))
		|| (y < img_y) || (y > (img_y + img_h))
		)
	{
		// if the click was outside ultrasound, do default processing
		__super::OnLButtonDown(nFlags, point);
		return;
	}

	// if the click was on ultrasound, set RF line position
	//data_view->
	//if ()
	RF_LineSetByPoint(x - img_x, y - img_y);
	//else
		//CD_LineSetByPoint(x - img_x, y - img_y);
}

void CsampleDlg::OnBnClickedScanModeB()
{
	if (!data_view)
		return;

	// set B scanning mode
	data_view->put_ScanMode(SCAN_MODE_B);
	ForcePostprocOff(L"режим B");	// C:\rx: TASK_rfdc_postproc_off.md (б)

	// Cine stream selection
	if (!using_rf_stream)
		m_pUsgCine = m_pUsgCineB;
	else
	{
		m_pUsgCine = m_pUsgCineRF;
		m_pUsgCineRFBCDPW = m_pUsgCineRF;
	}

	ShowHideQScaleControls();
	EnableDisableUserInterfaceControls();
	UpdateBitmap();
}

void CsampleDlg::OnBnClickedScanModeCfm()
{
	if (!data_view)
		return;

	// set BCFM scanning mode
	data_view->put_ScanMode(SCAN_MODE_BCFM);
	ForcePostprocOff(L"режим B+CFM");	// C:\rx: TASK_rfdc_postproc_off.md (б)

	// Put CFM Window in a centre
	if (cd_doppler_window_ctrl)
	{
		// calculate and set some "default" CD window position and size
		VALUE_STEPPING LinesRange;
		VALUE_STEPPING DepthsRange;
		cd_doppler_window_ctrl->get_LinesRange(&LinesRange);
		cd_doppler_window_ctrl->get_DepthsRange(&DepthsRange);
		if (depth_ctrl)
		{
			depth_ctrl->get_Current(&DepthsRange.maximum);
		}
		m_nline1CD = LinesRange.minimum + (LinesRange.maximum - LinesRange.minimum) / 4;
		m_nline2CD = LinesRange.minimum + (LinesRange.maximum - LinesRange.minimum) * 3 / 4;
		m_ndepth1CD = DepthsRange.minimum + (DepthsRange.maximum - DepthsRange.minimum) / 4;
		m_ndepth2CD = DepthsRange.minimum + (DepthsRange.maximum - DepthsRange.minimum) * 3 / 4;

		// set RF window size
		cd_doppler_window_ctrl->SetWindow(m_nline1CD, m_nline2CD, m_ndepth1CD, m_ndepth2CD);
		m_nLineIndexCD = (m_nline2CD - m_nline1CD) / 2;
	}

	// Cine stream selection
	if (!using_cdrf_stream)
		m_pUsgCine = m_pUsgCineB;
	else
	{
		m_pUsgCine = m_pUsgCineCDRF;
		m_pUsgCineRFBCDPW = m_pUsgCineCDRF;
	}

	if (scan_type_ctrl)
		scan_type_ctrl->put_Current(SCAN_TYPE_NORMAL);
	ScanTypeUpdateGUI();


	ShowHideQScaleControls();
	EnableDisableUserInterfaceControls();
	UpdateBitmap();
}

void CsampleDlg::OnBnClickedScanModePw()
{
	if (!data_view)
		return;

	// set BCFM scanning mode
	data_view->put_ScanMode(SCAN_MODE_BPW);
	ForcePostprocOff(L"режим B+PW");	// C:\rx: TASK_rfdc_postproc_off.md (б)

	// Cine stream selection
	if (!using_pwrf_stream)
		m_pUsgCine = m_pUsgCineB;
	else
	{
		m_pUsgCine = m_pUsgCinePWRF;
		m_pUsgCineRFBCDPW = m_pUsgCinePWRF;
	}

	// Switch lines density to Standard if its high
	LONG Val = 0;
	if (b_lines_density_ctrl)
	{
		b_lines_density_ctrl->get_Current(&Val);
		if (Val == LINE_DENSITY_HIGH)
		{
			b_lines_density_ctrl->put_Current(LINE_DENSITY_STANDARD);
			B_LinesDensityUpdateGUI();
		}
	}

	if (scan_type_ctrl)
		scan_type_ctrl->put_Current(SCAN_TYPE_NORMAL);
	ScanTypeUpdateGUI();

	ShowHideQScaleControls();
	EnableDisableUserInterfaceControls();
	UpdateBitmap();
	// TODO: Add your control notification handler code here
}

void CsampleDlg::UpdateDopplerRfSourceRadioButtons(CWnd* dlg, int id)
{
	if (!dlg || !::IsWindow(dlg->GetSafeHwnd()))
		return;
	const UINT ids[4] = { IDC_RADIO_AFTER_SUMCD, IDC_RADIO_AFTER_TFCCD,
						  IDC_RADIO_AFTER_APODIZATIONCD, IDC_RADIO_AFTER_HILBERTCD };
	for (int i = 0; i < 4; i++)
		dlg->CheckDlgButton(ids[i], (id == i + 1) ? BST_CHECKED : BST_UNCHECKED);
}

void CsampleDlg::CdPwRfDataSourceUpdateGui()
{
	const int id = GetCdRfDataSourceByPointId();
	UpdateDopplerRfSourceRadioButtons(m_cdrf_controls, id);
	UpdateDopplerRfSourceRadioButtons(m_pwrf_controls, id);
	UpdateIScaleGUI();
	UpdateQScaleGUI();
}


// =================================================================================================
// ACI-цепочка (11.12, ACI chain task of 11.12): тракт «как reference» по Hilbert I+Q.
// Расчёт — AciChain (эталон C:\rx\aci_chain\aci_chain.py) в потоке вывода ScInterp (ScDisplay.cpp).
// Здесь: ini [aci], выбор P_cal, F2, вкладка «ACI», калибровка (CIRS), meta для записей.
// Передача, мощность, частота, фокус, TGC/DR/Gain прибора, аподизация, реестр — только читаются (для имени профиля).
// =================================================================================================
static std::wstring EdIniStr(const wchar_t* ini, const wchar_t* key, const wchar_t* def)
{
	wchar_t b[1024] = L"";
	GetPrivateProfileStringW(L"aci", key, def, b, 1024, ini);
	return b;
}

static std::wstring EdFileName(const std::wstring& path)
{
	size_t p = path.find_last_of(L"\\/");
	return p == std::wstring::npos ? path : path.substr(p + 1);
}

static std::wstring EdResolve(const std::wstring& dir, const std::wstring& f)
{
	if (f.empty()) return f;
	if (f.find(L':') != std::wstring::npos || f[0] == L'\\' || f[0] == L'/') return f;
	return dir + L"\\" + f;
}

std::wstring CsampleDlg::ScAciFreqStr(double mhz)
{
	wchar_t b[32]; swprintf_s(b, L"%.1f", mhz);
	std::wstring s = b;
	if (s.size() > 2 && s.compare(s.size() - 2, 2, L".0") == 0) s.resize(s.size() - 2);
	return s;
}

std::wstring CsampleDlg::ScAciProbeFile(const std::wstring& probe)
{
	std::wstring s;
	for (wchar_t c : probe) s += (c < 32 || wcschr(L"\\/:*?\"<>|_ ", c)) ? L'-' : c;
	while (!s.empty() && s.back() == L'-') s.pop_back();
	return s.empty() ? L"probe" : s;
}

CsampleDlg::AciAcq CsampleDlg::ScAciAcq()
{
	AciAcq a;
	if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_Name(&b)) && b) { a.probe = b; SysFreeString(b); } }
	if (b_frequency_ctrl) { FREQUENCY3 fq{}; if (SUCCEEDED(b_frequency_ctrl->get_Current(&fq))) a.freqMHz = fq.nFrequency / 1e6; }
	if (b_power_ctrl) { LONG v = 0; if (SUCCEEDED(b_power_ctrl->get_Current(&v))) a.power = v; }
	a.focus = B_FocusGet();
	if (depth_ctrl) { LONG d = 0; if (SUCCEEDED(depth_ctrl->get_Current(&d))) a.depth = d; }
	return a;
}

std::wstring CsampleDlg::ScAciTgcStr(const AciParams& p, const wchar_t* sep)
{
	std::wstring t;
	for (int k = 0; k < p.c.tgcCount; k++) { wchar_t b[32]; swprintf_s(b, L"%s%g", k ? sep : L"", p.tgc[k]); t += b; }
	return t;
}

// п.7 задания: все константы цепочки — из ini [aci] (по умолчанию — как в aci_chain.py). Возвращает «что изменилось» (для F9).
std::wstring CsampleDlg::ScAciLoadIni(const wchar_t* why)
{
	const wchar_t* f = m_sc_ini.c_str();
	auto D = [&](const wchar_t* key, double def) { std::wstring v = EdIniStr(f, key, L""); return v.empty() ? def : _wtof(v.c_str()); };
	const AciConsts old = m_aci.c, d;
	AciConsts c;
	c.gainMin = D(L"gain_min", d.gainMin); c.gainMax = D(L"gain_max", d.gainMax); c.gainStep = D(L"gain_step", d.gainStep);
	c.gainDefault = D(L"gain_default", d.gainDefault); c.gainRef = D(L"gain_ref", d.gainRef);
	c.drMin = D(L"dr_min", d.drMin); c.drMax = D(L"dr_max", d.drMax); c.drStep = D(L"dr_step", d.drStep); c.drDefault = D(L"dr_default", d.drDefault);
	c.pivotGray = D(L"pivot_gray", d.pivotGray);
	c.tgcCount = (int)std::lround(D(L"tgc_count", d.tgcCount)); c.tgcRangeDb = D(L"tgc_range_db", d.tgcRangeDb);
	c.tgcSigmaFrac = D(L"tgc_sigma_frac", d.tgcSigmaFrac); c.tgcBumpSigmaFrac = D(L"tgc_bump_sigma_frac", d.tgcBumpSigmaFrac);
	c.linePitchMm = D(L"line_pitch_mm", d.linePitchMm); c.samplePitchMm = D(L"sample_pitch_mm", d.samplePitchMm);
	c.aaFwhmFrac = D(L"aa_fwhm_frac", d.aaFwhmFrac); c.levelFloor = D(L"level_floor", d.levelFloor);
	std::wstring res;
	const std::wstring bad = c.Check();
	if (!bad.empty())
	{
		res = L"ERROR in ini [aci]: " + bad + L" - previous constants kept";
		c = m_aci_consts_loaded ? old : d;
	}
	else if (m_aci_consts_loaded) res = old.Diff(c);
	m_aci.c = c; m_aci_consts_loaded = true;
	m_aci_on = GetPrivateProfileIntW(L"aci", L"enabled", 0, f) != 0;
	auto snap = [](double v, double lo, double hi, double st) { v = (std::min)((std::max)(v, lo), hi); return (std::min)(lo + st * std::lround((v - lo) / st), hi); };
	m_aci.gain = snap(D(L"gain", c.gainDefault), c.gainMin, c.gainMax, c.gainStep);
	m_aci.dr = snap(D(L"dr", c.drDefault), c.drMin, c.drMax, c.drStep);
	std::wstring t = EdIniStr(f, L"tgc", L"");
	const wchar_t* q = t.c_str();
	for (int k = 0; k < ACI_TGC_MAX; k++)
	{
		wchar_t* e = nullptr;
		double v = (k < c.tgcCount && q && *q) ? wcstod(q, &e) : 0;
		m_aci.tgc[k] = k < c.tgcCount ? CScAciPage::kTgcStep * std::lround((std::min)((std::max)(v, -c.tgcRangeDb), c.tgcRangeDb) / CScAciPage::kTgcStep) : 0.0;
		q = e ? wcschr(e, L',') : nullptr;
		if (q) q++;
	}
	m_aci.tgcMode = _wcsicmp(EdIniStr(f, L"tgc_mode", L"pou").c_str(), L"bump") == 0 ? 0 : 1;   // по умолчанию pou (как reference, 10.12)
	m_aci.raster = GetPrivateProfileIntW(L"aci", L"reference_raster", 1, f) != 0;
	{	// 24.12 (TASK_artus_studio_speed2.md, 2.2): axial power average 1..3; default 2 since 25.12 (TASK_artus_studio_noise.md, item 4)
		std::wstring s = EdIniStr(f, L"axial_avg", L"2");
		// 25.12 item 4: one migration 1 -> 2 (marker axial_avg_migrated=20261225; after it the value of the user stays, also 1)
		if (EdIniStr(f, L"axial_avg_migrated", L"").empty())
		{
			if (s == L"1")
			{
				s = L"2";
				ScIni::Put(L"aci", L"axial_avg", L"2");
				ScLog(L"[ACI] [%s] ini [aci] axial_avg=1 -> 2 (new default, migrated once; marker axial_avg_migrated=20261225)", why);
				ScMsgLine(L"Axial average set to 2 (new default, once); ACI tab list to change", SC_MSG_INFO);
			}
			ScIni::Put(L"aci", L"axial_avg_migrated", L"20261225");
			ScIni::FlushSoon();
		}
		wchar_t* e = nullptr;
		const long v = wcstol(s.c_str(), &e, 10);
		if (s.empty() || !e || *e != 0 || v < 1 || v > 3) { ScLog(L"[ACI] [%s] ERROR in ini [aci]: axial_avg=%s must be 1..3 - 2 used", why, s.c_str()); m_aci.axialAvg = 2; }
		else m_aci.axialAvg = (int)v;
	}
	{	// 25.12 (TASK_artus_studio_noise.md, item 1): Noise reduction 0..100 %, default 0 (0 = the picture as before, bit for bit)
		const double nr = D(L"noise_reduction", 0.0);
		const double nrc = std::isfinite(nr) ? (double)std::lround((std::min)((std::max)(nr, 0.0), 100.0)) : 0.0;
		if (nrc != nr) ScLog(L"[ACI] [%s] ini [aci] noise_reduction=%g outside 0..100 (whole %%) - %g used", why, nr, nrc);
		m_aci.nrPct = nrc;
	}
	m_aci_dir = EdIniStr(f, L"calib_dir", L"");
	if (m_aci_dir.empty()) m_aci_dir = EdIniStr(f, L"dir", L"C:\\rx\\calib\\active");      // прежнее имя ключа; 15.12: по умолчанию C:\rx\calib\active
	while (!m_aci_dir.empty() && (m_aci_dir.back() == L'\\' || m_aci_dir.back() == L'/')) m_aci_dir.pop_back();
	m_aci_apod_in_use = EdIniStr(f, L"apodization_in_use", L"");     // 17.12: registry key of the apodization the driver uses - set by hand (the SDK does not report it)
	m_aci_target_file = EdResolve(m_aci_dir, EdIniStr(f, L"target", L"C:\\rx\\aci_chain\\target_reference_F8-11.csv"));   // 15.12: T is not in calib_dir
	{ std::wstring tn; m_aci_target_file = ScAciCompat::Target(m_aci_target_file, tn); if (!tn.empty()) ScLog(L"[ACI] [%s] %s", why, tn.c_str()); }   // 17.12: old target file name
	// 24.12c (TASK_artus_studio_fa_single.md, item 8): threads not more than the physical cores (and 8)
	const int phys = ScSysInfo::PhysicalCores();
	const int thrIni = (int)GetPrivateProfileIntW(L"aci", L"threads", 4, f);
	const int thr = (std::max)(1, (std::min)((std::min)(thrIni, 8), phys));
	if (thr != thrIni) ScLog(L"[ACI] [%s] ini [aci] threads=%d - %d used (physical cores %d, at most 8)", why, thrIni, thr, phys);
	m_own.SetAciThreads(thr);
	{	// 22.12f (TASK_artus_studio_speed.md): threads of the compound (rule, motion compensation); 0 = as [aci] threads; 1..8
		const int ct = (int)GetPrivateProfileIntW(L"compound", L"threads", 0, f);
		int ctc = (std::min)((std::max)(ct, 0), 8);
		if (ctc != ct) ScLog(L"[ACI] [%s] ini [compound] threads=%d outside 0..8 - %d used", why, ct, ctc);
		// 23.12 (TASK_artus_studio_tracking_fast.md): 0 = automatic, min(8, logical cores - 4), at least 1
		// 24.12c (TASK_artus_studio_fa_single.md, item 8): automatic = physical cores, at most 8 (on this PC the same 8);
		// a value from the ini - not more than the physical cores
		const int hw = (int)std::thread::hardware_concurrency();
		const bool autoT = ctc == 0;
		if (autoT) ctc = (std::max)(1, (std::min)(8, phys));
		else if (ctc > phys) { ScLog(L"[ACI] [%s] ini [compound] threads=%d more than the physical cores %d - %d used", why, ctc, phys, phys); ctc = phys; }
		m_own.SetCompThreads(ctc);
		m_thr_comp = ctc; m_thr_aci = thr;
		ScLog(L"[ACI] [%s] ini [compound] threads=%d (%s, physical cores %d, logical %d), [aci] threads=%d (level, LCC, output, FA adaptive, Hilbert)", why, ctc, autoT ? L"automatic: physical cores, at most 8" : L"from ini", phys, hw, thr);
	}
	{	// 22.12e (TASK_artus_studio_pc_hilbert.md): I/Q source and the depth shift of the PC Hilbert
		const std::wstring is = EdIniStr(f, L"iq_source", L"pc");
		const bool pc = _wcsicmp(is.c_str(), L"device") != 0;
		if (_wcsicmp(is.c_str(), L"pc") != 0 && _wcsicmp(is.c_str(), L"device") != 0) ScLog(L"[ACI] [%s] ini [aci] iq_source=%s unknown (pc | device) - pc used", why, is.c_str());
		const int sh = (int)GetPrivateProfileIntW(L"aci", L"hilbert_shift_samples", 3, f);
		const int shc = (std::min)((std::max)(sh, -16), 16);
		if (shc != sh) ScLog(L"[ACI] [%s] ini [aci] hilbert_shift_samples=%d outside -16..16 - %d used", why, sh, shc);
		if (pc != m_iq_pc && m_iq_init) { m_iq_init = false; m_iq_why = why; }     // F9: the point follows in the slow tick (message + beep)
		m_iq_pc = pc; m_hilb_shift = shc;
		m_hilb.SetThreads(thr);
		ScLog(L"[ACI] [%s] ini [aci]: iq_source=%s (%s), hilbert_shift_samples=%d (%.4f mm), Hilbert threads %d", why, pc ? L"pc" : L"device", ScIqPointName(pc ? 3 : 4).c_str(), shc, shc * 0.01925, thr);
	}
	{	// 24.12 (TASK_artus_studio_speed2.md, 2.1): AVX2 kernels of the chain; auto = by the CPU, sse2 = the code before (check / weak CPU)
		// 24.12c (TASK_artus_studio_fa_single.md, item 8): + avx2 (forced; only if the CPU and the OS have it, else SSE2 and an ERROR line)
		const std::wstring sm = EdIniStr(f, L"simd", L"auto");
		const bool sse = _wcsicmp(sm.c_str(), L"sse2") == 0, avx = _wcsicmp(sm.c_str(), L"avx2") == 0;
		if (!sse && !avx && _wcsicmp(sm.c_str(), L"auto") != 0) ScLog(L"[ACI] [%s] ini [aci] simd=%s unknown (auto | avx2 | sse2) - auto used", why, sm.c_str());
		if (avx && !AciSimdCpuAvx2()) ScLog(L"[ACI] [%s] ERROR in ini [aci] simd=avx2: this CPU / OS has no AVX2 (CPUID + XGETBV) - SSE2 used", why);
		AciSimdForce(sse ? 0 : avx ? 1 : -1);
		m_simd_ini = sse ? L"sse2" : avx ? L"avx2" : L"auto";
		ScLog(L"[ACI] [%s] SIMD: %s (ini [aci] simd=%s, CPU AVX2 %s)", why, AciSimdName(), m_simd_ini.c_str(), AciSimdCpuAvx2() ? L"yes" : L"no");
		ScLog(L"[SYS] [%s] %s", why, ScSysLine(false).c_str());     // 24.12c item 8: CPU, cores, SIMD path, GPU, driver, output
		{ const std::string sj = ScSysJson(); std::lock_guard<std::mutex> g(m_aci_meta_lock); m_sys_meta_json = sj; }
		if (m_settings_controls) m_settings_controls->UpdateSys();
	}
	{   // 21.12: floor of P_cal from noise, 0 = off, 0..30 dB
		const double nm = D(L"noise_margin_db", 10.0);
		m_aci_noise_margin = (std::isfinite(nm) ? (std::min)((std::max)(nm, 0.0), 30.0) : 10.0);
		if (m_aci_noise_margin != nm) ScLog(L"[ACI] [%s] ini [aci] noise_margin_db=%g outside 0..30 - %g used", why, nm, m_aci_noise_margin);
		// 25.12 (TASK_artus_studio_noise.md, item 2): noise band fix, 0 | 1 (default 0)
		const std::wstring bf = EdIniStr(f, L"noise_band_fix", L"0");
		m_aci_band_fix = bf == L"1";
		if (bf != L"0" && bf != L"1") ScLog(L"[ACI] [%s] ini [aci] noise_band_fix=%s unknown (0 | 1) - 0 used", why, bf.c_str());
	}
	m_aci_calib_key.clear();       // профиль выбрать заново
	ScLog(L"[ACI] [%s] ini [aci]: enabled=%d gain=%g dr=%g tgc=%s tgc_mode=%s reference_raster=%d calib_dir=%s target=%s threads=%d calib=%s noise_margin_db=%g noise_band_fix=%d; constants: %s%s%s", why,
		(int)m_aci_on, m_aci.gain, m_aci.dr, ScAciTgcStr(m_aci, L",").c_str(), m_aci.tgcMode ? L"pou" : L"bump", (int)m_aci.raster,
		m_aci_dir.c_str(), m_aci_target_file.c_str(), thr, EdIniStr(f, L"calib", L"(auto)").c_str(), m_aci_noise_margin, (int)m_aci_band_fix, ScAciConstsStr().c_str(),
		res.empty() ? L"" : L"; changes: ", res.c_str());
	return res;
}

std::wstring CsampleDlg::ScAciConstsStr()
{
	const AciConsts& c = m_aci.c;
	wchar_t b[640];
	swprintf_s(b, L"gain %g..%g step %g default %g, gain_ref %g; dr %g..%g step %g default %g; pivot_gray %g; tgc_count %d, tgc_range_db %g, tgc_sigma_frac %g, tgc_bump_sigma_frac %g; "
		L"line_pitch_mm %.10g, sample_pitch_mm %.10g, aa_fwhm_frac %g; level_floor %g",
		c.gainMin, c.gainMax, c.gainStep, c.gainDefault, c.gainRef, c.drMin, c.drMax, c.drStep, c.drDefault, c.pivotGray, c.tgcCount, c.tgcRangeDb,
		c.tgcSigmaFrac, c.tgcBumpSigmaFrac, c.linePitchMm, c.samplePitchMm, c.aaFwhmFrac, c.levelFloor);
	return b;
}

void CsampleDlg::ScAciSaveIni()
{
	const wchar_t* f = m_sc_ini.c_str();
	wchar_t b[160];
	{
	auto W = [&](const wchar_t* k, double v) { swprintf_s(b, L"%.10g", v); ScIni::Put(L"aci", k, b); };
	ScIni::Put(L"aci", L"enabled", m_aci_on ? L"1" : L"0");
	W(L"gain", m_aci.gain); W(L"dr", m_aci.dr);
	}
	ScIni::Put(L"aci", L"tgc", ScAciTgcStr(m_aci, L",").c_str());
	ScIni::Put(L"aci", L"tgc_mode", m_aci.tgcMode ? L"pou" : L"bump");
	ScIni::Put(L"aci", L"reference_raster", m_aci.raster ? L"1" : L"0");
	ScIni::Put(L"aci", L"axial_avg", std::to_wstring(m_aci.axialAvg).c_str());     // 24.12 speed2: ACI tab list, F9
	ScIni::Put(L"aci", L"noise_reduction", std::to_wstring((int)std::lround(m_aci.nrPct)).c_str());     // 25.12: ACI tab slider, F9
	ScIni::Put(L"aci", L"calib_dir", m_aci_dir.c_str());
	ScIni::Put(L"aci", L"dir", NULL);                     // прежнее имя ключа — убрать
	ScIni::Put(L"aci", L"target", m_aci_target_file.c_str());
	ScIni::PutDefault(L"aci", L"threads", L"4");      // 15.12d: no ini read on the main thread
	ScIni::PutDefault(L"compound", L"threads", L"0");     // 22.12f: compound threads, 0 = as [aci] threads (F9)
	ScIni::PutDefault(L"aci", L"apodization_in_use", L"");     // 17.12: the key appears empty in the ini; Dmitry fills it in by hand
	ScIni::PutDefault(L"aci", L"noise_margin_db", L"10");     // 21.12: floor of P_cal from noise (0 = off, 0..30 dB); edited by hand, F9
	ScIni::PutDefault(L"aci", L"noise_band_fix", L"0");       // 25.12 (noise, item 2): 1 = P_use = max(P', N + margin, N + T + 24); by hand, F9
	ScIni::Put(L"aci", L"iq_source", m_iq_pc ? L"pc" : L"device");     // 22.12e: ACI tab list / RF Controls point 3 or 4
	ScIni::PutDefault(L"aci", L"hilbert_shift_samples", L"3");          // 22.12e: by hand, F9
	ScIni::PutDefault(L"aci", L"simd", L"auto");                         // 24.12 (speed2): auto | sse2, by hand, F9
	ScIni::PutDefault(L"display", L"renderer", L"gdi");                  // 24.12 (speed2): gdi | d3d11, Settings tab
	ScIni::PutDefault(L"display", L"messages", L"status");               // 24.12c (fa_single, item 7): status | overlay
	// 15.12d constants: written only if the key is missing in the file (ScIni::PutDefault)
	auto W = [&](const wchar_t* k, double v) { ScIni::PutDefaultD(L"aci", k, v); };
	const AciConsts& c = m_aci.c;
	W(L"gain_min", c.gainMin); W(L"gain_max", c.gainMax); W(L"gain_step", c.gainStep); W(L"gain_default", c.gainDefault); W(L"gain_ref", c.gainRef);
	W(L"dr_min", c.drMin); W(L"dr_max", c.drMax); W(L"dr_step", c.drStep); W(L"dr_default", c.drDefault);
	W(L"pivot_gray", c.pivotGray); W(L"tgc_count", c.tgcCount); W(L"tgc_range_db", c.tgcRangeDb);
	W(L"tgc_sigma_frac", c.tgcSigmaFrac); W(L"tgc_bump_sigma_frac", c.tgcBumpSigmaFrac);
	W(L"line_pitch_mm", c.linePitchMm); W(L"sample_pitch_mm", c.samplePitchMm); W(L"aa_fwhm_frac", c.aaFwhmFrac); W(L"level_floor", c.levelFloor);
	if (m_lcc_consts_loaded) ScLccSaveIni();		// 15.12: [lcc]
}

// Выбор P_cal: точный (датчик, частота, мощность, фокус) -> ближайший по фокусу той же частоты и мощности -> любой того же датчика.
// Имя: calib_<датчик>_<частота>MHz_P<мощность>_F<фокус>[_N].csv; из нескольких одинаковых — с большим N (последняя калибровка).
bool CsampleDlg::ScAciSelectCalib(const wchar_t* why, bool force)
{
	AciAcq a = ScAciAcq();
	const std::wstring pn = ScAciProbeFile(a.probe);
	// 18.12 (TASK_artus_studio_calibration_tab.md, item 6): with an active set (C:\rx\calib\active.json) the density is a key too
	LONG densNow = 0; if (m_cal_active_ok && b_lines_density_ctrl) b_lines_density_ctrl->get_Current(&densNow);
	wchar_t kb[240]; swprintf_s(kb, L"%s|%s|%ld|%ld%s", pn.c_str(), ScAciFreqStr(a.freqMHz).c_str(), a.power, a.focus, m_cal_active_ok ? (L"|" + ScPlanDensityName(densNow) + L"|" + m_cal_active_dir).c_str() : L"");
	if (!force && m_aci_calib_key == kb) return false;
	m_aci_calib_key = kb;
	std::wstring chosen, note;
	const std::wstring over = EdIniStr(m_sc_ini.c_str(), L"calib", L"");
	// active set: exact point, or interpolation between focuses (linear) and powers (linear in dB); else the single files below (fallback)
	bool fromSet = false; AciProfile setCal; std::wstring setNote;
	m_aci_pick = ScCal::Pick(); m_aci_pick_str.clear();
	if (over.empty() && m_cal_active_ok)
	{
		ScCal::Pick pk; std::wstring err;
		const bool okp = ScCal::Choose(m_cal_active, (long)std::lround(a.freqMHz * 1e6), ScPlanDensityName(densNow), (double)a.focus, (double)a.power, pk);
		if (okp && ScCal::Blend(pk, setCal, &err))
		{
			std::wstring mm, serialNow;
			if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_SerialNumber(0, &b)) && b) { serialNow = b; SysFreeString(b); } }
			if (_wcsicmp(m_cal_active.probe.c_str(), a.probe.c_str()) != 0) mm += L"set probe " + m_cal_active.probe + L" != " + a.probe + L"; ";
			if (m_cal_active.serial != L"unavailable" && !serialNow.empty() && m_cal_active.serial != serialNow) mm += L"set serial " + m_cal_active.serial + L" != " + serialNow + L"; ";
			const std::wstring apNow = m_aci_apod_in_use.empty() ? L"unknown" : m_aci_apod_in_use;
			if (m_cal_active.apodInUse != apNow) mm += L"set apodization " + m_cal_active.apodInUse + L" != " + apNow + L"; ";
			if (!mm.empty()) { mm.resize(mm.size() - 2); pk.mode = L"not exact"; pk.note += (pk.note.empty() ? L"" : L"; ") + std::wstring(L"WARNING: ") + mm; }
			fromSet = true;
			m_aci_pick = pk; m_aci_pick_str = ScCal::PickStr(pk);
			chosen = m_cal_active.dir; note = L"active set: " + m_aci_pick_str;
		}
		else setNote = L"active set " + m_cal_active.dir + L": " + (okp ? err : pk.note) + L" -> fallback; ";
	}
	if (fromSet) {}
	else if (!over.empty())
	{
		// 15.12: P_cal only from calib_dir - a folder in ini [aci] calib is ignored
		const std::wstring fn = EdFileName(over);
		chosen = m_aci_dir + L"\\" + fn;
		note = fn == over ? L"set in ini [aci] calib" : L"set in ini [aci] calib (folder ignored: profiles only from calib_dir)";
	}
	else
	{
		struct C { std::wstring path, probe; double f = 0; long p = 0, foc = 0; int suf = 1; };
		std::vector<C> all;
		WIN32_FIND_DATAW fd;
		HANDLE h = FindFirstFileW((m_aci_dir + L"\\calib_*.csv").c_str(), &fd);
		if (h != INVALID_HANDLE_VALUE)
		{
			do
			{
				std::wstring n = fd.cFileName;
				std::wstring stem = n.substr(6, n.size() - 6 - 4);          // без «calib_» и «.csv»
				std::vector<std::wstring> tk;
				size_t s0 = 0;
				for (size_t i = 0; i <= stem.size(); i++) if (i == stem.size() || stem[i] == L'_') { tk.push_back(stem.substr(s0, i - s0)); s0 = i + 1; }
				C c; c.path = m_aci_dir + L"\\" + n;
				if (tk.size() >= 2 && !tk.back().empty() && wcsspn(tk.back().c_str(), L"0123456789") == tk.back().size()) { c.suf = _wtoi(tk.back().c_str()); tk.pop_back(); }
				if (tk.size() < 4) continue;
				const std::wstring tf = tk[tk.size() - 1], tp = tk[tk.size() - 2], tfr = tk[tk.size() - 3];
				if (tf.size() < 2 || tf[0] != L'F' || tp.size() < 2 || tp[0] != L'P' || tfr.size() < 4 || _wcsicmp(tfr.c_str() + tfr.size() - 3, L"MHz") != 0) continue;
				c.foc = _wtol(tf.c_str() + 1); c.p = _wtol(tp.c_str() + 1); c.f = _wtof(tfr.substr(0, tfr.size() - 3).c_str());
				for (size_t i = 0; i + 3 < tk.size(); i++) c.probe += (i ? L"_" : L"") + tk[i];
				all.push_back(c);
			} while (FindNextFileW(h, &fd));
			FindClose(h);
		}
		const C* best = nullptr;
		auto better = [](const C* b, const C& c, double score, double& bs) { if (!b || score < bs - 1e-9 || (std::fabs(score - bs) < 1e-9 && c.suf > b->suf)) { bs = score; return true; } return false; };
		double bs = 1e18;
		for (auto& c : all)                                                  // 1) точный
			if (_wcsicmp(c.probe.c_str(), pn.c_str()) == 0 && std::fabs(c.f - a.freqMHz) < 0.05 && c.p == a.power && c.foc == a.focus && better(best, c, 0, bs)) best = &c;
		if (best) note = L"exact";
		else
		{
			bs = 1e18;
			for (auto& c : all)                                              // 2) ближайший по фокусу (та же частота и мощность)
				if (_wcsicmp(c.probe.c_str(), pn.c_str()) == 0 && std::fabs(c.f - a.freqMHz) < 0.05 && c.p == a.power && better(best, c, std::fabs((double)c.foc - a.focus), bs)) best = &c;
			if (best) { wchar_t b[160]; swprintf_s(b, L"nearest by focus (F%ld instead of F%ld)", best->foc, a.focus); note = b; }
			else
			{
				bs = 1e18;
				for (auto& c : all)                                          // 3) любой того же датчика
					if (_wcsicmp(c.probe.c_str(), pn.c_str()) == 0 && better(best, c, std::fabs(c.f - a.freqMHz) * 100 + std::fabs((double)c.p - a.power) * 10 + std::fabs((double)c.foc - a.focus), bs)) best = &c;
				if (best)
				{
					wchar_t b[200]; swprintf_s(b, L"nearest of same probe (%s MHz P%ld F%ld instead of %s MHz P%ld F%ld)", ScAciFreqStr(best->f).c_str(), best->p, best->foc,
						ScAciFreqStr(a.freqMHz).c_str(), a.power, a.focus);
					note = b;
				}
				else if (!all.empty())                                       // 4) датчик не совпал ни с одним файлом
				{
					bs = 1e18;
					for (auto& c : all) if (better(best, c, std::fabs(c.f - a.freqMHz) * 100 + std::fabs((double)c.p - a.power) * 10 + std::fabs((double)c.foc - a.focus), bs)) best = &c;
					note = L"OTHER PROBE: no file for \"" + pn + L"\", using profile \"" + best->probe + L"\" - run Calibration (CIRS)";
				}
			}
		}
		if (best) chosen = best->path;
		else note = L"no calib_*.csv files in " + m_aci_dir + L" - run Calibration (CIRS)";
	}
	if (!fromSet)
	{
		m_aci_pick.mode = over.empty() ? L"fallback" : L"ini";
		if (!chosen.empty()) m_aci_pick.w.push_back({ chosen, 1.0 });
		m_aci_pick.note = setNote + (over.empty() ? (m_cal_active_ok ? L"" : L"no active set for this probe; ") : L"") + note;
		m_aci_pick_str = m_aci_pick.mode + L": " + EdFileName(chosen) + L" (" + m_aci_pick.note + L")";
		note = setNote + note;
	}
	m_aci_calib_mode = m_aci_pick.mode;
	AciProfile cal, tgt;
	std::wstring err;
	bool ok = fromSet || (!chosen.empty() && cal.Load(chosen, &err));
	if (fromSet) cal = setCal;
	if (ok && !tgt.Load(m_aci_target_file, &err)) ok = false;
	if (!ok && !err.empty()) note += L"; ERROR: " + err;
	// 21.12 (TASK_artus_studio_aci_noise_floor.md): P_use = max(P_cal, N + noise_margin_db), after the focus / power interpolation (Blend);
	// N from noise_*.csv of the active set for the same density (nearest frequency if not exact)
	m_aci_noise_on = false; m_aci_noise_from = -1; m_aci_noise_raised = 0; m_aci_noise_file.clear(); m_aci_noise_note.clear();
	if (ok && m_aci_noise_margin > 0)
	{
		std::wstring np, nn, ne;
		AciProfile noise;
		if (!m_cal_active_ok) nn = L"no active calibration set";
		else if (ScCal::FindNoise(m_cal_active.dir, (long)std::lround(a.freqMHz * 1e6), ScPlanDensityName(densNow), np, nn))
		{
			if (noise.Load(np, &ne))
			{
				m_aci_noise_raised = m_aci_band_fix ? ScCal::NoiseBandFix(cal, noise, tgt, m_aci_noise_margin, m_aci_noise_from)
					: ScCal::NoiseFloor(cal, noise, m_aci_noise_margin, m_aci_noise_from);
				m_aci_noise_on = true; m_aci_noise_file = np;
			}
			else nn = ne;
		}
		m_aci_noise_note = nn;
	}
	// 21.12 (TASK_artus_studio_compound_motion_gate.md): noise profile for the compound motion gate (blocks below noise + gate_snr_db are
	// stationary) - the same noise_*.csv of the active set, independent of noise_margin_db; loaded only when the file changes
	{
		std::wstring gp, gn;
		if (!(m_cal_active_ok && ScCal::FindNoise(m_cal_active.dir, (long)std::lround(a.freqMHz * 1e6), ScPlanDensityName(densNow), gp, gn))) gp.clear();
		if (gp != m_gate_noise_file)
		{
			AciProfile gnp; std::wstring ge;
			const bool gok = !gp.empty() && gnp.Load(gp, &ge);
			m_own.SetCompoundNoise(gok ? gnp.z : std::vector<double>(), gok ? gnp.v : std::vector<double>());
			ScLog(L"[COMPOUND] [%s] motion gate noise profile: %s%s%s", why, gok ? gp.c_str() : L"none - no noise mask (all blocks are tested)",
				gn.empty() ? L"" : L"; ", (gok ? gn : (ge.empty() ? gn : ge)).c_str());
			m_gate_noise_file = gp;     // the file tried (a failed load is not retried every second)
		}
	}
	// 25.12 (TASK_artus_studio_noise.md, item 1): N(z) of Noise reduction - noise_*.csv of the active set for the exact frequency and density
	// (no nearest: another frequency / density has another noise); none - Noise reduction not applied, a line on the ACI tab
	{
		m_aci_nr_noise = AciProfile(); m_aci_nr_file.clear(); m_aci_nr_why.clear();
		m_aci_nr_freq = ScAciFreqStr(a.freqMHz); m_aci_nr_dens = densNow > 0 ? ScPlanDensityName(densNow) : std::wstring(L"(density not known)");
		std::wstring np, nn, ne;
		if (!m_cal_active_ok) m_aci_nr_why = L"no active calibration set";
		else if (!ScCal::FindNoise(m_cal_active.dir, (long)std::lround(a.freqMHz * 1e6), ScPlanDensityName(densNow), np, nn)) m_aci_nr_why = nn;
		else if (!nn.empty()) m_aci_nr_why = L"only " + EdFileName(np) + L" (" + nn + L")";
		else if (!m_aci_nr_noise.Load(np, &ne)) { m_aci_nr_why = ne; m_aci_nr_noise = AciProfile(); }
		else m_aci_nr_file = np;
	}
	const bool changed = chosen != m_aci_calib_file || ok != m_aci_profiles_ok;
	m_aci_calib_file = chosen; m_aci_calib_note = note; m_aci_profiles_ok = ok;
	m_own.SetAciProfiles(ok ? cal : AciProfile(), ok ? tgt : AciProfile(), m_aci_nr_noise);
	m_aci_page.SetNrNote(ScNrStr(), m_aci_nr_file.empty());
	ScLog(L"[ACI] [%s] %s", why, ScNrStr().c_str());
	{ std::lock_guard<std::mutex> g(m_aci_meta_lock); m_lcc_meta_json = ScLccJson(); }
	ScLog(L"[ACI] [%s] P_cal profile: probe \"%s\" (file: %s), %s MHz, Power %ld dB, focus %ld mm, depth %ld mm -> %s (%s); T: %s%s; %s (raised samples %d)", why, a.probe.c_str(), pn.c_str(),
		ScAciFreqStr(a.freqMHz).c_str(), a.power, a.focus, a.depth, chosen.empty() ? L"-" : chosen.c_str(), note.c_str(), m_aci_target_file.c_str(), ok ? L"" : L" - ACI chain cannot work",
		ScAciNoiseStr().c_str(), m_aci_noise_raised);
	{ std::lock_guard<std::mutex> g(m_aci_meta_lock); m_aci_meta_json = ScAciJson(); }
	return changed;
}

std::string CsampleDlg::ScAciJson()
{
	char b[1024];
	std::string j = "{";
	sprintf_s(b, "\"enabled\": %s, \"gain\": %g, \"dr\": %g, \"tgc\": [%s], \"tgc_mode\": \"%s\", \"reference_raster\": %d, \"axial_avg\": %d, \"simd\": \"%s\", ",
		m_aci_on ? "true" : "false", m_aci.gain, m_aci.dr, ScUtf8(ScAciTgcStr(m_aci, L", ")).c_str(), m_aci.tgcMode ? "pou" : "bump", m_aci.raster ? 1 : 0, m_aci.axialAvg,
		AciSimdAvx2On() ? "AVX2" : "SSE2");     // 24.12 speed2
	j += b;
	const AciConsts& c = m_aci.c;      // п.7: константы цепочки на момент записи
	sprintf_s(b, "\"consts\": {\"gain_min\": %g, \"gain_max\": %g, \"gain_step\": %g, \"gain_default\": %g, \"gain_ref\": %g, \"dr_min\": %g, \"dr_max\": %g, \"dr_step\": %g, \"dr_default\": %g, "
		"\"pivot_gray\": %.10g, \"tgc_count\": %d, \"tgc_range_db\": %.10g, \"tgc_sigma_frac\": %.10g, \"tgc_bump_sigma_frac\": %.10g, \"line_pitch_mm\": %.10g, \"sample_pitch_mm\": %.10g, "
		"\"aa_fwhm_frac\": %.10g, \"level_floor\": %.10g}, ",
		c.gainMin, c.gainMax, c.gainStep, c.gainDefault, c.gainRef, c.drMin, c.drMax, c.drStep, c.drDefault, c.pivotGray, c.tgcCount, c.tgcRangeDb,
		c.tgcSigmaFrac, c.tgcBumpSigmaFrac, c.linePitchMm, c.samplePitchMm, c.aaFwhmFrac, c.levelFloor);
	j += b;
	j += "\"calib_file\": " + ScJsonStr(m_aci_calib_file) + ", \"calib_match\": " + ScJsonStr(m_aci_calib_note) + ", \"target_file\": " + ScJsonStr(m_aci_target_file);
	// 18.12: profile choice - mode exact / interpolated / not exact / fallback / ini, files with weights
	j += ", \"calib_mode\": " + ScJsonStr(m_aci_calib_mode) + ", \"calib_set\": " + ScJsonStr(m_aci_calib_mode == L"fallback" || m_aci_calib_mode == L"ini" ? std::wstring() : m_cal_active_dir) + ", \"calib_weights\": [";
	for (size_t i = 0; i < m_aci_pick.w.size(); i++) { char wb[48]; sprintf_s(wb, "%.4f", m_aci_pick.w[i].second); j += std::string(i ? ", " : "") + "{\"file\": " + ScJsonStr(m_aci_pick.w[i].first) + ", \"weight\": " + wb + "}"; }
	j += "], \"calib_note\": " + ScJsonStr(m_aci_pick.note);
	// 21.12: floor of P_cal from noise (P_use = max(P_cal, N + margin))
	{
		char fb[64]; if (m_aci_noise_on && m_aci_noise_from >= 0) sprintf_s(fb, "%.2f", m_aci_noise_from); else strcpy_s(fb, "null");
		sprintf_s(b, ", \"noise_floor\": {\"on\": %s, \"margin_db\": %g, \"band_fix\": %s, \"from_mm\": %s, \"raised_samples\": %d, ", m_aci_noise_on ? "true" : "false", m_aci_noise_margin,
			m_aci_band_fix ? "true" : "false", fb, m_aci_noise_raised);
		j += b;
		j += "\"noise_file\": " + ScJsonStr(m_aci_noise_file) + ", \"note\": " + ScJsonStr(m_aci_noise_note) + ", \"status\": " + ScJsonStr(ScAciNoiseStr()) + "}";
	}
	{	// 25.12 (TASK_artus_studio_noise.md, item 1): Noise reduction
		sprintf_s(b, ", \"noise_reduction\": {\"percent\": %g, \"a\": %.3f, \"applied\": %s, \"fwhm_depth_mm\": 0.6, \"fwhm_lateral_mm\": 0.8, ", m_aci.nrPct, 2.0 * m_aci.nrPct / 100.0,
			(m_aci.nrPct > 0 && !m_aci_nr_file.empty()) ? "true" : "false");
		j += b;
		j += "\"noise_file\": " + ScJsonStr(m_aci_nr_file) + ", \"status\": " + ScJsonStr(ScNrStr()) + "}";
	}
	// 22.12e (TASK_artus_studio_pc_hilbert.md): I/Q source, PC Hilbert (time of the last frame, shift, filter)
	sprintf_s(b, ", \"rf_source_point\": %d, \"iq_source\": \"%s\", \"iq_source_in_use\": \"%s\", \"hilbert\": {\"on_pc\": %s, \"shift_samples\": %d, \"shift_mm\": %.4f, "
		"\"last_ms\": %.3f, \"frames\": %lld, \"q_clipped\": %lld, \"not_converted\": %lld, \"filter\": \"FIR type III, 63 taps (32 non-zero), 0.05-0.45 fs, Parks-McClellan (AciHilbert.cpp = aci_chain/pc_hilbert.py)\"}}",
		(int)rf_data_source_point_id, m_iq_pc ? "pc" : "device", rf_data_source_point_id == 3 ? "pc (point 3)" : rf_data_source_point_id == 4 ? "device (point 4)" : "none",
		rf_data_source_point_id == 3 ? "true" : "false", m_hilb_shift, m_hilb_shift * 0.01925, m_hilb.LastMs(), m_hilb.Frames(), m_hilb.Saturated(), m_hilb_bad.load());
	j += b;
	return j;
}

// 25.12 (TASK_artus_studio_noise.md, item 1): state of Noise reduction for the ACI tab, log and header.json
std::wstring CsampleDlg::ScNrStr()
{
	wchar_t b[600];
	if (m_aci_nr_file.empty())
		swprintf_s(b, L"Noise reduction: no noise profile for %s MHz, %s - not applied%s%s", m_aci_nr_freq.c_str(), m_aci_nr_dens.c_str(),
			m_aci_nr_why.empty() ? L"" : L" (", m_aci_nr_why.empty() ? L"" : (m_aci_nr_why + L")").c_str());
	else if (!(m_aci.nrPct > 0)) swprintf_s(b, L"Noise reduction off (0 %%); noise profile %s", EdFileName(m_aci_nr_file).c_str());
	else swprintf_s(b, L"Noise reduction %g %% (a = %.2f; N: %s)", m_aci.nrPct, 2.0 * m_aci.nrPct / 100.0, EdFileName(m_aci_nr_file).c_str());
	return b;
}

// 25.12: Noise reduction slider (ACI tab): every step applied at once (frozen picture recomputed by the output thread);
// one log line and the ini write 250 ms after the last step or at release (as the Frame Averaging sliders, 24.12c item 6)
static const UINT_PTR kScNrSlTimer = 0x5C41;
void CALLBACK CsampleDlg::ScNrSlTimerProc(HWND h, UINT, UINT_PTR id, DWORD)
{
	::KillTimer(h, id);
	CsampleDlg* dlg = (CsampleDlg*)CWnd::FromHandlePermanent(h);
	if (dlg) dlg->ScNrSliderLog(L"slider stopped 250 ms");
}

void CsampleDlg::ScNrSliderMoved(bool released)
{
	m_nr_sl_pending = true;
	m_own.SetAciParams(m_aci);
	m_aci_page.SetNrNote(ScNrStr(), m_aci_nr_file.empty());
	std::wstring m = ScNrStr();
	if (!m_aci_on) m += L" - takes effect in the ACI chain (F2), which is off now";
	ScMsgLine(m, m_aci_nr_file.empty() && m_aci.nrPct > 0 ? SC_MSG_WARN : SC_MSG_INFO);
	if (released) { ScNrSliderLog(L"slider released"); return; }
	::SetTimer(CDialog::m_hWnd, kScNrSlTimer, 250, &CsampleDlg::ScNrSlTimerProc);
}

void CsampleDlg::ScNrSliderLog(const wchar_t* why)
{
	::KillTimer(CDialog::m_hWnd, kScNrSlTimer);
	if (!m_nr_sl_pending) return;
	m_nr_sl_pending = false;
	ScAciSaveIni();
	ScIni::FlushSoon();
	{ std::lock_guard<std::mutex> g(m_aci_meta_lock); m_aci_meta_json = ScAciJson(); }
	ScLog(L"[ACI] [Noise reduction slider, %s] ini [aci] noise_reduction=%d; %s", why, (int)std::lround(m_aci.nrPct), ScNrStr().c_str());
}

// 21.12 (TASK_artus_studio_aci_noise_floor.md): state of the noise floor for the ACI status, log and header.json
std::wstring CsampleDlg::ScAciNoiseStr()
{
	wchar_t b[400];
	if (!(m_aci_noise_margin > 0)) return L"noise floor off (noise_margin_db=0)";
	if (!m_aci_noise_on)
	{
		swprintf_s(b, L"no noise profile: no floor (margin %g dB%s%s)", m_aci_noise_margin, m_aci_noise_note.empty() ? L"" : L"; ", m_aci_noise_note.c_str());
		return b;
	}
	wchar_t from[64];
	if (m_aci_noise_from >= 0) swprintf_s(from, L"from %.2f mm", m_aci_noise_from); else swprintf_s(from, L"not reached (P_cal > N + margin at all depths)");
	swprintf_s(b, L"noise floor on, margin %g dB%s, %s (N: %s%s%s)", m_aci_noise_margin,
		m_aci_band_fix ? L", noise band fix (smoothing + N + T + 24 dB)" : L"", from, EdFileName(m_aci_noise_file).c_str(),
		m_aci_noise_note.empty() ? L"" : L"; ", m_aci_noise_note.c_str());
	return b;
}

// 15.12d: time of ScAciApply on the main thread (no ini writing in it any more): since the last report and since start
static long long g_eaN[2] = { 0, 0 }; static double g_eaSum[2] = { 0, 0 }, g_eaMax[2] = { 0, 0 };
struct ScEaTimer
{
	LARGE_INTEGER t0; ScEaTimer() { QueryPerformanceCounter(&t0); }
	~ScEaTimer()
	{
		LARGE_INTEGER t1, f; QueryPerformanceCounter(&t1); QueryPerformanceFrequency(&f);
		const double ms = (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart;
		for (int i = 0; i < 2; i++) { g_eaN[i]++; g_eaSum[i] += ms; if (ms > g_eaMax[i]) g_eaMax[i] = ms; }
	}
};

void CsampleDlg::ScAciApplyStatsLog(const wchar_t* why)
{
	const ScIni::Stats s = ScIni::GetStats();
	ScLog(L"[INI] [%s] ScAciApply: %lld calls, mean %.3f ms, max %.3f ms since the last report; since start %lld calls, mean %.3f ms, max %.3f ms; "
		L"ini: Put %lld, queued %lld, flushes %lld, keys written %lld, unchanged %lld, last flush %.1f ms, max %.1f ms (worker thread)", why,
		g_eaN[0], g_eaN[0] ? g_eaSum[0] / g_eaN[0] : 0.0, g_eaMax[0], g_eaN[1], g_eaN[1] ? g_eaSum[1] / g_eaN[1] : 0.0, g_eaMax[1],
		s.puts, s.queued, s.flushes, s.keysWritten, s.keysSame, s.lastFlushMs, s.maxFlushMs);
	g_eaN[0] = 0; g_eaSum[0] = 0; g_eaMax[0] = 0;
}

void CsampleDlg::ScAciApply(const wchar_t* why, const wchar_t* msg, bool error, bool beep)
{
	ScWdScope wd_(L"ScAciApply (ACI params, title; ini deferred)");
	ScEaTimer et_;
	m_aci.lcc.k = m_aci.lcc.c.KFor(m_aci.dr, m_aci.lcc.detailDr);     // 15.12b: k = DR / Detail DR
	m_own.SetAciParams(m_aci);
	m_own.SetAci(m_aci_on);
	if (mixer_control != NULL && m_mixer_tiny != (ScMixerTinyWanted() ? 1 : 0)) ScApplyMixerRect(m_aci_on ? L"ACI chain on" : L"ACI chain off");   // 24.12, 4.1
	m_aci_page.SetValues(m_aci, m_aci_on);
	m_aci_page.SetAxialAvg(m_aci.axialAvg);     // 24.12 speed2
	ScFaPageSync();                             // 24.12c: Frame Averaging tab follows ACI on / off at once
	ScAciSaveIni();
	{ std::lock_guard<std::mutex> g(m_aci_meta_lock); m_aci_meta_json = ScAciJson(); m_lcc_meta_json = ScLccJson(); m_aci_fa_meta_json = ScAciFaJson(); }	// 15.12c: aci_fa after_gray depends on DR
	ScLog(L"[ACI] [%s] ACI chain %s: G %g, DR %g, TGC %s (%s), raster %s, axial average %d; %s; Noise reduction %g %%; P_cal %s (%s)%s%s", why, m_aci_on ? L"ON" : L"off",
		m_aci.gain, m_aci.dr, ScAciTgcStr(m_aci, L",").c_str(), m_aci.tgcMode ? L"pou" : L"bump", m_aci.raster ? L"reference" : L"full", m_aci.axialAvg, ScLccStr(m_aci.lcc).c_str(), m_aci.nrPct,
		EdFileName(m_aci_calib_file).c_str(), m_aci_calib_note.c_str(), msg ? L"; message: " : L"", msg ? msg : L"");
	if (msg)
	{
		SetWindowText(ScStudioTitle(msg));
		m_sc_title_hold = GetTickCount64() + 5000;
		::SetTimer(CDialog::m_hWnd, kScTitleTimer, 5000, &CsampleDlg::ScTitleTimerProc);
		if (m_cmp_wnd.GetSafeHwnd()) m_cmp_wnd.SetSeriesStatus(msg);
		m_aci_page.SetStatus(msg);
		ScMsgLine(msg, error ? SC_MSG_ERROR : (wcsncmp(msg, L"WARNING", 7) == 0 ? SC_MSG_WARN : SC_MSG_INFO));     // 24.12c
		if (beep || error) MessageBeep(error ? MB_ICONHAND : MB_OK);
	}
}

// 24.12 (TASK_artus_studio_speed2.md, 2.3): renderer of the image window; the output thread switches and reports (ScAciTick)
void CsampleDlg::ScRendererSet(int r, const wchar_t* why)
{
	r = r == 1 ? 1 : 0;
	ScIni::Put(L"display", L"renderer", r ? L"d3d11" : L"gdi");
	m_own.SetRenderer(r);
	const wchar_t* m = r ? L"Image output: switching to Direct3D 11..." : L"Image output: switching to GDI...";
	SetWindowText(ScStudioTitle(m));
	m_sc_title_hold = GetTickCount64() + 5000;
	ScMsgLine(m, SC_MSG_INFO);     // 24.12c
	MessageBeep(MB_OK);
	ScLog(L"[DISPLAY] [%s] renderer %s asked (ini [display] renderer=%s)", why, r ? L"Direct3D 11" : L"GDI", r ? L"d3d11" : L"gdi");
}

// 24.12c (TASK_artus_studio_fa_single.md, item 8): this computer and the paths in use (log at startup / F9, Settings tab, header.json)
std::wstring CsampleDlg::ScSysLine(bool shortForm)
{
	wchar_t b[1024];
	const int out = m_own.RendererActive();
	if (shortForm)
		swprintf_s(b, L"Computer: %s; %d physical cores (%d logical); ACI kernels %s (ini simd=%s); threads: compound %d, ACI %d; GPU %s; output %s",
			ScSysInfo::CpuModel().c_str(), ScSysInfo::PhysicalCores(), ScSysInfo::LogicalCores(), AciSimdName(), m_simd_ini.c_str(),
			m_thr_comp, m_thr_aci, ScSysInfo::Gpu().c_str(), out ? L"Direct3D 11" : L"GDI");
	else
		swprintf_s(b, L"CPU %s, physical cores %d, logical %d, CPU AVX2 %s, SIMD path %s (ini [aci] simd=%s), threads compound %d / ACI %d, GPU %s, output %s",
			ScSysInfo::CpuModel().c_str(), ScSysInfo::PhysicalCores(), ScSysInfo::LogicalCores(), AciSimdCpuAvx2() ? L"yes" : L"no", AciSimdName(),
			m_simd_ini.c_str(), m_thr_comp, m_thr_aci, ScSysInfo::Gpu().c_str(), out ? L"Direct3D 11" : L"GDI");
	return b;
}

std::string CsampleDlg::ScSysJson()
{
	char b[256];
	std::string j = "{\"cpu\": \"" + ScSysInfo::JsonEscape(ScSysInfo::CpuModel()) + "\"";
	sprintf_s(b, ", \"physical_cores\": %d, \"logical_cores\": %d, \"cpu_avx2\": %s, \"simd_ini\": \"%s\", \"simd_path\": \"%s\", \"threads_compound\": %d, \"threads_aci\": %d",
		ScSysInfo::PhysicalCores(), ScSysInfo::LogicalCores(), AciSimdCpuAvx2() ? "true" : "false", ScSysInfo::JsonEscape(m_simd_ini).c_str(),
		ScSysInfo::JsonEscape(AciSimdName()).c_str(), m_thr_comp, m_thr_aci);
	j += b;
	j += ", \"gpu\": \"" + ScSysInfo::JsonEscape(ScSysInfo::Gpu()) + "\"";
	j += std::string(", \"output\": \"") + (m_own.RendererActive() ? "d3d11" : "gdi") + "\"}";
	return j;
}

// 22.12e (TASK_artus_studio_pc_hilbert.md, item 2.5): I/Q source of the ACI path
std::wstring CsampleDlg::ScIqPointName(int point)
{
	if (point == 3) return L"Hilbert on PC (point 3)";
	if (point == 4) return L"Device I+Q (point 4)";
	return L"point " + std::to_wstring(point) + L" (no I/Q)";
}

// pc: point 3 + Hilbert on the PC; false: point 4. ini [aci] iq_source, the ACI tab list; switchPoint: the RF point as the RF Controls buttons
// set it (SetRfDataSourceByPointId + scale controls + RF Controls radio buttons). Message in the title + beep when something changed.
void CsampleDlg::ScIqSourceSet(bool pc, const wchar_t* why, bool switchPoint)
{
	const bool ch = pc != m_iq_pc;
	m_iq_pc = pc;
	ScIni::Put(L"aci", L"iq_source", pc ? L"pc" : L"device");
	m_aci_page.SetIqSource(!pc);
	const int want = ScIqPoint();
	std::wstring sw;
	if (switchPoint && rf_data_source_point_id != want)
	{
		const int was = rf_data_source_point_id;
		WriteToLog(pc ? L"RF Data: After apodization (ACI I/Q source: Hilbert on PC)" : L"RF Data: After Hilbert transform (ACI I/Q source: device I+Q)");
		SetRfDataSourceByPointId(want);
		UpdateIScaleGUI(); UpdateQScaleGUI();
		RfDataSourcePointUpdateGui();
		sw = L"; RF point " + std::to_wstring(was) + L" -> " + std::to_wstring(want);
	}
	if (!ch && sw.empty() && !switchPoint) return;     // RF Controls: the same source again - nothing to say
	CString s;
	if (pc) s.Format(L"I/Q source: %s, Hilbert shift %d samples%s", ScIqPointName(want).c_str(), m_hilb_shift, sw.c_str());
	else s.Format(L"I/Q source: %s%s", ScIqPointName(want).c_str(), sw.c_str());
	if (!m_aci_on) s += L" - used when the ACI chain (F2) is on";
	ScAciApply(why, s, false, true);
}

void CsampleDlg::ScIqSourceFromRfControls(int point)
{
	if (point != 3 && point != 4) return;
	ScIqSourceSet(point == 3, L"RF Controls", false);
}

void CsampleDlg::ScAciSetOn(bool on, const wchar_t* why)
{
	CString s;
	if (on)
	{
		// 22.12e (TASK_artus_studio_pc_hilbert.md): the RF point is set by ini [aci] iq_source (3 - Hilbert on PC, 4 - device I+Q)
		std::wstring srcNote;
		if (rf_data_source_point_id != ScIqPoint())
		{
			const int was = rf_data_source_point_id;
			ScIqSourceSet(m_iq_pc, why, true);
			srcNote = L"; RF point " + std::to_wstring(was) + L" -> " + std::to_wstring(rf_data_source_point_id) + L" (I/Q source " + ScIqPointName(ScIqPoint()) + L")";
		}
		if (!m_aci_profiles_ok)
		{
			ScAciSelectCalib(why, true);
			if (!m_aci_profiles_ok)
			{
				m_aci_on = false;
				s.Format(L"ACI chain not enabled: no P_cal / T profile - %s", m_aci_calib_note.c_str());
				ScAciApply(why, s, true);
				return;
			}
		}
		std::wstring extra;
		if (!m_own_on) { m_own_on = true; ScOwnApply(L"ACI chain"); extra = L"; ScInterp output (F4) turned on"; }
		m_aci_on = true;
		s.Format(L"%s: ACI chain ON - G %g, DR %g; P_cal %s (%s)%s%s", why, m_aci.gain, m_aci.dr, EdFileName(m_aci_calib_file).c_str(), m_aci_calib_note.c_str(), extra.c_str(), srcNote.c_str());
		ScAciApply(why, s);
		ScRfWinEnsure(why);     // 16.12: full-frame RF window (own message if it changes)
		return;
	}
	else
	{
		m_aci_on = false;
		s.Format(L"%s: ACI chain off - ScInterp output back to Usgfw2 lines", why);
	}
	ScAciApply(why, s);
}

// 16.12 (TASK_artus_studio_rfwin_ui3.md, item 1): while the ACI chain (F2) is on, the RF window (IUsgWindowRF) is the full frame.
// Fact 16.12: after Scanning Type / compound / depth changes the SDK narrowed the window to 0..20 mm and the program kept it in the
// program ini (rf_window_*), so the ACI image ended at 20 mm. Checked on F2, at start and every second in the slow tick (any cause).
bool CsampleDlg::ScRfWinRead(ScRfWin& cur, ScRfWin& full, long& depth)
{
	if (!m_pUsgWindowRF) return false;
	LONG l1 = 0, l2 = 0, d1 = 0, d2 = 0;
	if (FAILED(m_pUsgWindowRF->GetWindow(&l1, &l2, &d1, &d2))) return false;
	cur.l1 = l1; cur.l2 = l2; cur.d1 = d1; cur.d2 = d2;
	m_rf_start_depth_mm.store(d1 > 0 ? (long)d1 : 0L);     // 23.12: start depth of the RF window for the ACI geometry (z0)
	VALUE_STEPPING lr{}, dr{};
	if (FAILED(m_pUsgWindowRF->get_LinesRange(&lr)) || FAILED(m_pUsgWindowRF->get_DepthsRange(&dr))) return false;
	LONG dc = 0;
	if (depth_ctrl) depth_ctrl->get_Current(&dc);
	depth = dc;
	full = ScRfWinFull(lr.minimum, lr.maximum, dr.minimum, dr.maximum, dc);
	return full.Valid();
}

void CsampleDlg::ScRfWinEnsure(const wchar_t* why)
{
	if (!m_aci_on || !m_pUsgWindowRF || !data_view || IsFreeze()) return;
	ScRfWin cur, full; long depth = 0;
	if (!ScRfWinRead(cur, full, depth)) return;
	const bool first = m_rfwin_first;
	m_rfwin_first = false;
	if (cur == full) { m_rfwin_refused = ScRfWin(); return; }
	if (full == m_rfwin_refused) return;          // the SDK did not accept this target before: no repeated messages
	const HRESULT hr = m_pUsgWindowRF->SetWindow(full.l1, full.l2, full.d1, full.d2);
	ScRfWin got, full2; long depth2 = 0;
	ScRfWinRead(got, full2, depth2);
	CString s;
	if (SUCCEEDED(hr) && got == full)
	{
		m_rfwin_refused = ScRfWin();
		m_nLineIndex = (full.l2 - full.l1) / 2;
		number_of_RF_rows = full.l2 - full.l1;
		s.Format(L"RF window set to full frame: lines %ld..%ld, depth %ld..%ld mm (%s; was %s%s)", full.l1, full.l2, full.d1, full.d2, why, cur.Str().c_str(),
			first ? L", saved in the program ini - ignored while ACI is on" : L"");
		ScLog(L"[RFWIN] [%s] %s -> %s (LinesRange/DepthsRange, depth %ld mm)", why, cur.Str().c_str(), full.Str().c_str(), depth);
		ScAciApply(why, s);
	}
	else
	{
		m_rfwin_refused = full;
		s.Format(L"RF window: the SDK did not accept the full frame (lines %ld..%ld, depth %ld..%ld mm; hr 0x%08X) - window now %s (%s)", full.l1, full.l2, full.d1, full.d2, (unsigned)hr, got.Str().c_str(), why);
		ScLog(L"[RFWIN] [%s] %s", why, (const wchar_t*)s);
		ScAciApply(why, s, true);
	}
}

std::wstring CsampleDlg::ScRfWinStatus(const AciStatus& s)
{
	std::wstring t;
	ScRfWin cur, full; long depth = 0;
	if (!ScRfWinRead(cur, full, depth)) return t;
	t = L"\nRF window: " + cur.Str() + (cur == full ? L" (full frame)" : L" - NOT the full frame (" + full.Str() + L")");
	const std::wstring w = ScRfWinFrameWarning(s.g.beams, s.g.samples, s.g.dzMm, s.g.z0Mm, full, depth);
	if (!w.empty()) t += L"\nWARNING: " + w;
	return t;
}

// 15.12d A3: line densities of IUsgLineDensity (Usgfw2_h.h LINE_DENSITY_*; names as on the B Controls tab, ScPlanDensityName)
static const long kLccDens[6] = { LINE_DENSITY_LOW, LINE_DENSITY_MEDIUM_FAST, LINE_DENSITY_MEDIUM, LINE_DENSITY_STANDARD_FAST, LINE_DENSITY_STANDARD, LINE_DENSITY_HIGH };

// 15.12d A3 test: wParam = LINE_DENSITY_* -> the same function as a real density change (only Detail DR, nothing on the device)
LRESULT CsampleDlg::OnScTestDensity(WPARAM w, LPARAM)
{
	for (long d : kLccDens) if ((long)w == d) { ScLccDensityChanged(d, L"test message (line density)"); return 1; }
	return 0;
}

LRESULT CsampleDlg::OnScAci(WPARAM w, LPARAM l)
{
	ScWdScope wd_(L"OnScAci (ACI tab)");
	switch (w)
	{
	case 1:     // ползунки, «Растр reference», режим TGC
	{
		AciParams p = m_aci_page.GetValues();
		const bool rasterCh = p.raster != m_aci.raster, modeCh = p.tgcMode != m_aci.tgcMode;
		m_aci = p;
		CString s;
		if (rasterCh) s.Format(L"ACI: %s", p.raster ? L"Reference raster ON (0.151 x 0.0641 mm, smoothing)" : L"Reference raster off - full detail, no smoothing");
		else if (modeCh) s.Format(L"ACI: TGC mode - %s", p.tgcMode ? L"pou (as reference, default)" : L"bump (comparison only)");
		ScAciApply(L"tab", s.IsEmpty() ? NULL : (LPCWSTR)s);
		break;
	}
	case 2:     // галка вкл/выкл
		ScAciSetOn(l != 0, L"checkbox");
		break;
	case 3:     // TGC = 0
		for (double& v : m_aci.tgc) v = 0;
		{ CString z; z.Format(L"ACI: TGC = 0 (all %d sliders)", m_aci.c.tgcCount); ScAciApply(L"TGC = 0", z); }
		break;
	case 4:     // калибровка
		ScAciCalibStart();
		break;
	case 5:     // 15.12: LCC (lParam 0 - sliders, 1 - LCC on/off checkbox, 2 - iq_bias_fix)
	{
		const AciParams p = m_aci_page.GetValues();
		m_aci.lcc = p.lcc;
		if (l == 1)
		{
			ScBanner(m_aci.lcc.on ? L"LCC ON" : L"LCC OFF");     // 24.12c: overlay mode only
			std::wstring m = L"checkbox: " + ScLccStr(m_aci.lcc);
			if (!m_aci_on) m += L" - takes effect only in the ACI chain (F2), which is off now";
			ScAciApply(L"LCC checkbox", m.c_str());
		}
		else if (l == 2) { std::wstring m = std::wstring(L"LCC: iq_bias_fix ") + (m_aci.lcc.iqBias ? L"ON (I, Q + 0.5 before the level)" : L"off"); ScAciApply(L"iq_bias_fix", m.c_str()); }
		else if (l == 3) { std::wstring m = std::wstring(L"LCC knee mode: ") + LccKneeModeName(m_aci.lcc.kneeMode) + L" - " + ScLccStr(m_aci.lcc); ScAciApply(L"knee mode", m.c_str()); }
		else
		{
			m_lcc_det[m_lcc_density > 0 ? m_lcc_density : (long)LINE_DENSITY_HIGH] = m_aci.lcc.detailDr;     // 15.12d A3: remembered for the current density
			// slider: new value in the title and on the tab (large digits); no beep on every slider step
			std::wstring m = L"LCC slider: " + ScLccStr(m_aci.lcc);
			ScAciApply(L"LCC slider", m.c_str(), false, false);
		}
		break;
	}
	case 6:     // 15.12b: frame averaging list (lParam = ACI_FA_*)
		if (l >= 0 && l < ACI_FA_MODES) { m_aci_fa.mode = (int)l; ScAciFaApply(L"Frame averaging list", true); }
		break;
	case 8:     // 15.12c: FA position list (lParam = ACI_FA_BEFORE_LCC / ACI_FA_AFTER_GRAY)
		if ((l == ACI_FA_BEFORE_LCC || l == ACI_FA_AFTER_GRAY) && l != m_aci_fa.order) { m_aci_fa.order = (int)l; ScAciFaApply(L"FA position list", true); }
		break;
	case 9:     // 15.12d: slider released (TB_ENDTRACK / TB_THUMBPOSITION) - write the changed ini keys now (worker thread)
		ScIni::FlushSoon();
		ScAciApplyStatsLog(L"slider released");
		break;
	case 10:    // 18.12: Compound checkbox (lParam 0/1)
	{
		m_comp.enabled = l != 0;
		std::wstring m = std::wstring(L"Compound ") + (m_comp.enabled ? L"ON (rolling, ACI chain, before L): " : L"off - steered subframes ignored, 0 deg only: ") + ScCompParamStr();
		if (m_comp.enabled && !m_aci_on) m += L" - takes effect in the ACI chain (F2), which is off now";
		ScCompApply(L"Compound checkbox", m.c_str());
		break;
	}
	case 11:    // 18.12: Geometry list (lParam = ACI_COMP_*)
		if ((l == ACI_COMP_CORRECTED || l == ACI_COMP_NAIVE) && l != m_comp.geom)
		{
			m_comp.geom = (int)l;
			std::wstring m = std::wstring(L"Compound geometry ") + AciCompGeomTitle(m_comp.geom) + (m_comp.geom == ACI_COMP_NAIVE ? L" (z = r, for A/B)" : L" (z = r cos(theta), offsets, level)");
			ScCompApply(L"Geometry list", m.c_str());
		}
		break;
	case 12:    // 22.12b: compound rule list (lParam = ACI_RULE_*)
		if (l >= 0 && l < ACI_RULE_COUNT && l != m_comp.rule)
		{
			m_comp.rule = (int)l;
			std::wstring m = std::wstring(L"Compound rule: ") + AciCompRuleTitle(m_comp.rule) + L" (Ctrl+F3 cycles)";
			if (!m_comp.enabled || !m_aci_on) m += L" - takes effect with Compound on in the ACI chain (F2)";
			ScCompApply(L"Rule list", m.c_str());
		}
		break;
	case 13:    // 22.12b: motion target list (lParam = ACI_GT_*)
		if (l >= 0 && l < ACI_GT_COUNT && l != m_comp.gateTarget)
		{
			m_comp.gateTarget = (int)l;
			std::wstring m = std::wstring(L"Compound motion target: ") + AciCompTargetTitle(m_comp.gateTarget)
				+ (m_comp.gateTarget == ACI_GT_CENTER ? L" (moving parts: steered subframes go to the 0 deg one)" : L" (moving parts: the newest subframe)");
			if (m_comp.rule == ACI_RULE_SDK_PYRAMID) m += L" - not used by SDK pyramid (own motion detector)";
			if (!m_comp.gate) m += L" - motion gate is off (ini [compound] motion_gate=0)";
			ScCompApply(L"Motion list", m.c_str());
		}
		break;
	case 14: case 15: case 16: case 17: case 18: case 19:     // 22.12d: Compound tab (presets, Save, motion comp, sliders, show motion, Hold)
		ScCompPageMsg(w, l);
		break;
	case 20:    // 22.12e (TASK_artus_studio_pc_hilbert.md): I/Q source list (lParam 0 - Hilbert on PC (point 3), 1 - device I+Q (point 4))
		ScIqSourceSet(l == 0, L"I/Q source list", true);
		break;
	case 21:    // 24.12 (TASK_artus_studio_speed2.md, 2.2): "Axial average" list (lParam 1 = off, 2, 3)
		if (l >= 1 && l <= 3 && l != m_aci.axialAvg)
		{
			m_aci.axialAvg = (int)l;
			wchar_t b[260];
			if (l == 1) swprintf_s(b, L"Axial average: off (every sample of the beam, as before)");
			else swprintf_s(b, L"Axial average: %d - power of %d samples averaged before the log (%.3f mm rows); compound buffer restarts", (int)l, (int)l, 0.01925 * l);
			ScAciApply(L"Axial average list", b, false, true);
		}
		break;
	case 22:    // 25.12 (TASK_artus_studio_noise.md, item 1): Noise reduction slider (lParam = 0..100 %, + 0x10000 released)
	{
		const int v = (int)(l & 0xFFFF);
		if (v >= 0 && v <= 100) m_aci.nrPct = v;
		ScNrSliderMoved((l & 0x10000) != 0);
		break;
	}
	case 7:     // 15.12b: Cool tint
	{
		m_tint = l != 0;
		m_own.SetTint(m_tint, m_tint_rgb[0], m_tint_rgb[1], m_tint_rgb[2]);
		ScIni::Put(L"display", L"tint_enabled", m_tint ? L"1" : L"0");
		{ std::lock_guard<std::mutex> g(m_aci_meta_lock); m_aci_fa_meta_json = ScAciFaJson(); }
		wchar_t b[160]; swprintf_s(b, L"Cool tint %s (R %.2f, G %.2f, B %.2f; display only, RF not affected)", m_tint ? L"ON" : L"off", m_tint_rgb[0], m_tint_rgb[1], m_tint_rgb[2]);
		ScAciApply(L"tint", b);
		break;
	}
	}
	return 0;
}

void CsampleDlg::ScAciCalibStart()
{
	CString s;
	if (!ScIqPointOk())     // 22.12e: point 3 (Hilbert on PC) or 4 (device I+Q)
	{
		s.Format(L"Calibration (CIRS): needs I/Q - RF point 3 (Hilbert on PC) or 4 (device I+Q), now point %d (ACI tab, I/Q source)", (int)rf_data_source_point_id);
		ScAciApply(L"calibration", s, true);
		return;
	}
	std::wstring why;
	if (!m_own.StartCalib(20, CDialog::m_hWnd, WM_MESSAGE_SC_ACI_CALIB, &why))
	{
		s.Format(L"Calibration (CIRS): not started - %s", why.c_str());
		ScAciApply(L"calibration", s, true);
		return;
	}
	m_aci_calib_acq = ScAciAcq();
	m_aci_calib_t0 = GetTickCount64();
	m_aci_page.SetCalibButton(L"Calibration: recording 20 frames...", false);
	s.Format(L"Calibration (CIRS): recording 20 frames... hold the probe still on the phantom (%s, %s MHz, P%ld, F%ld mm)", m_aci_calib_acq.probe.c_str(),
		ScAciFreqStr(m_aci_calib_acq.freqMHz).c_str(), m_aci_calib_acq.power, m_aci_calib_acq.focus);
	ScLog(L"[ACI] %s", (LPCWSTR)s);
	SetWindowText(ScStudioTitle(s));
	m_sc_title_hold = (ULONGLONG)-1;           // держать до конца
	if (m_cmp_wnd.GetSafeHwnd()) m_cmp_wnd.SetSeriesStatus(s);
	m_aci_page.SetStatus((LPCWSTR)s);
	MessageBeep(MB_OK);
}

LRESULT CsampleDlg::OnScAciCalib(WPARAM w, LPARAM)
{
	ScWdScope wd_(L"OnScAciCalib (profile save)");
	std::vector<double> zq, pq; AciIqGeom g; int n = 0; std::wstring err;
	const bool ok = m_own.TakeCalibResult(zq, pq, g, n, err) && w != 0 && !zq.empty();
	m_aci_calib_t0 = 0;
	m_aci_page.SetCalibButton(L"Calibration (CIRS): 20 frames", true);
	m_sc_title_hold = 0;
	CString s;
	if (!ok)
	{
		s.Format(L"calibration error (CIRS): %s", err.empty() ? L"profile not computed" : err.c_str());
		ScAciApply(L"calibration", s, true);
		return 0;
	}
	const AciAcq& a = m_aci_calib_acq;
	CreateDirectoryW(m_aci_dir.c_str(), NULL);
	wchar_t base[260];
	swprintf_s(base, L"calib_%s_%sMHz_P%ld_F%ld", ScAciProbeFile(a.probe).c_str(), ScAciFreqStr(a.freqMHz).c_str(), a.power, a.focus);
	std::wstring path = m_aci_dir + L"\\" + base + L".csv";
	for (int i = 2; GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && i < 1000; i++)   // существующий файл не перезаписывать
	{ wchar_t b[32]; swprintf_s(b, L"_%d.csv", i); path = m_aci_dir + L"\\" + base + b; }
	FILE* f = NULL;
	if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f)
	{
		s.Format(L"calibration error (CIRS): cannot create %s", path.c_str());
		ScAciApply(L"calibration", s, true);
		return 0;
	}
	SYSTEMTIME st; GetLocalTime(&st);
	std::string pr = ScUtf8(a.probe.c_str());
	char hb[1024];
	sprintf_s(hb, "# z_mm,P_dB  ArtUs %s Hilbert |I+jQ| 20lg, lateral median, %d frames, 1 mm smoothing; CIRS 040GSE; %s MHz, Power %ld dB, focus %ld mm, depth %ld mm\r\n"
		"# date %04d-%02d-%02d %02d:%02d:%02d; ArtUs Studio, button Calibration (CIRS); L=%d R=%d dz=%.5f mm dx=%.4f mm\r\n",
		pr.c_str(), n, ScUtf8(ScAciFreqStr(a.freqMHz).c_str()).c_str(), a.power, a.focus, a.depth,
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, g.samples, g.beams, g.dzMm, g.dxMm);
	fwrite(hb, 1, strlen(hb), f);
	for (size_t i = 0; i < zq.size(); i++) { char lb[64]; int k = sprintf_s(lb, "%.2f,%.2f\r\n", zq[i], pq[i]); fwrite(lb, 1, k, f); }
	const bool wok = ferror(f) == 0;
	fclose(f);
	if (!wok) { s.Format(L"calibration error (CIRS): write error %s", path.c_str()); ScAciApply(L"calibration", s, true); return 0; }
	ScLog(L"[ACI] calibration saved: %s (%d frames, %d profile points; P(12-20 mm) see the file selection below)", path.c_str(), n, (int)zq.size());
	ScAciSelectCalib(L"calibration", true);    // новый файл — точный и самый свежий
	s.Format(L"saved: %s, %d frames (CIRS calibration); P_cal now %s (%s)", path.c_str(), n, EdFileName(m_aci_calib_file).c_str(), m_aci_calib_note.c_str());
	ScAciApply(L"calibration", s);
	return 0;
}

std::wstring CsampleDlg::ScAciStatusText(bool forLog)
{
	AciStatus s = m_own.GetAciStatus(forLog ? 1 : 0);
	wchar_t b[1400];
	// 22.12e: I/Q source, Hilbert time and shift (point 3)
	std::wstring src = ScIqPointOk() ? ScIqPointName(rf_data_source_point_id) : L"NO I/Q: RF point " + std::to_wstring((int)rf_data_source_point_id) + L" - point 3 or 4 needed (ACI tab, I/Q source)";
	if (rf_data_source_point_id == 3)
	{
		double ha = 0, hm = 0; long long hn = 0; m_hilb.TakeTiming(forLog ? 1 : 0, ha, hm, hn);
		wchar_t hb[200]; swprintf_s(hb, L", Hilbert %.2f / max %.2f ms per frame (%lld frames), shift %d samples%s", ha, hm, hn, m_hilb_shift,
			m_hilb_bad.load() ? (L", NOT converted " + std::to_wstring(m_hilb_bad.load())).c_str() : L"");
		src += hb;
		if (m_hilb.Saturated() > 0) src += L", Q clipped " + std::to_wstring(m_hilb.Saturated());
	}
	if (forLog)
	{
		// 15.12d A2: I/Q received, FA frames (FA thread, before_lcc), FA dropped (queue full), displayed frames
		wchar_t fa[300];
		if (m_aci_fa.mode == ACI_FA_OFF) swprintf_s(fa, L"FA off");
		else if (s.faThread) swprintf_s(fa, L"FA %s before LCC at the acquisition rate (FA thread): level %.2f / max %.2f ms, FA %.2f / max %.2f ms per frame", AciFaModeName(m_aci_fa.mode), s.faLevelMsAvg, s.faLevelMsMax, s.faMsAvg, s.faMsMax);
		else swprintf_s(fa, L"FA %s %s (display rate): %.2f / max %.2f ms", AciFaModeName(m_aci_fa.mode), AciFaOrderName(m_aci_fa.order), s.faMsAvg, s.faMsMax);
		swprintf_s(b, L"%s; ACI frames %lld, I/Q received %lld (to FA thread %lld), FA frames %lld, FA dropped %lld, Cine not averaged %lld, displayed frames %lld; %s; compute %.2f / max %.2f ms (LCC %.2f / max %.2f ms, box %dx%d); input %dx%d (dz %.5f, dx %.4f mm) -> %dx%d (%.4f x %.4f mm); G %g DR %g; %s; P_cal %s (%s)%s%s",
			s.on ? L"ON" : L"off", s.frames, s.iqIn, s.faQueued, s.faThFrames, s.faDropped, s.faCineSkipped, s.displayed, fa, s.msAvg, s.msMax, s.lccMsAvg, s.lccMsMax, s.lccWz, s.lccWx, s.g.samples, s.g.beams, s.g.dzMm, s.g.dxMm, s.nz, s.nx, s.outDz, s.outDx,
			m_aci.gain, m_aci.dr, ScLccStr(m_aci.lcc).c_str(), EdFileName(m_aci_calib_file).c_str(), m_aci_calib_note.c_str(), s.problem.empty() ? L"" : L"; PROBLEM: ", s.problem.c_str());
		return std::wstring(b) + L"; I/Q source " + src;     // 22.12e
	}
	if (s.g.dzMm > 0 && s.g.dxMm > 0) { m_lcc_geom_dz = s.g.dzMm; m_lcc_geom_dx = s.g.dxMm; }
	std::wstring t = m_aci_on ? L"ACI chain: ON" : L"ACI chain: off (F2)";
	if (m_aci_on && !m_own_on) t += L" - ScInterp output is off (F4), no image";
	if (m_own_fallback) t += L"\n" + m_own_fallback_why;     // 21.12: "ACI: no output (reason ...)" / "Own display: compound not supported ..."
	t += L"; " + ScLccStr(m_aci.lcc);
	if (m_aci.lcc.on && s.lccWz > 0) { wchar_t bx[48]; swprintf_s(bx, L", box %dx%d", s.lccWz, s.lccWx); t += bx; }
	if (m_aci_on && s.nrApplied) { wchar_t nb[64]; swprintf_s(nb, L"; Noise reduction %.2f ms", s.nrMs); t += nb; }     // 25.12
	// 15.12b: frame averaging / frozen frame
	if (m_aci_on && s.fromAvg)
	{
		wchar_t fb[220]; swprintf_s(fb, L"\nFROZEN: averaged frame (%s, %lld frames) recomputed; recomputed %lld", AciFaModeTitle(s.avgMode), s.avgFrames, s.recomputed);
		t += fb;
	}
	else if (m_aci_on && s.single)
	{
		wchar_t fb[260];
		if (s.cineFrames > 0) swprintf_s(fb, L"\nFROZEN / Cine: I+Q frames shown one by one, no frame averaging (%lld); recomputed %lld", s.cineFrames, s.recomputed);
		else swprintf_s(fb, L"\nFROZEN: one frame recomputed from its I+Q, no frame averaging (%s after Run); recomputed %lld", AciFaModeTitle(m_aci_fa.mode), s.recomputed);
		t += fb;
	}
	else
	{
		t += L"\n" + ScAciFaStr();
		if (m_aci_fa.mode != ACI_FA_OFF) t += m_aci_fa.order == ACI_FA_AFTER_GRAY ? L" (display rate)" : L" (acquisition rate)";     // 15.12d A2
		if (m_aci_on && m_aci_fa.mode != ACI_FA_OFF)
		{
			wchar_t fb[200];
			if (m_aci_fa.mode == ACI_FA_ADAPTIVE) swprintf_s(fb, L"; dt %.1f ms, weight %.3f (min %.3f, max %.2f); frames %lld", s.faDtMs, s.faAlpha, s.faKLo, s.faKHi, s.faFrames);
			else swprintf_s(fb, L"; dt %.1f ms, weight %.3f; frames %lld", s.faDtMs, s.faAlpha, s.faFrames);
			t += fb;
		}
	}
	{
		const AciCompStatus cs0 = m_own.GetCompStatus(0);
		t += L"\n" + ScCompStatusLine(cs0);      // 18.12
		if (cs0.mcSetNote != m_trk_thin_note)
		{	// 25.12 (TASK_artus_studio_noise.md, item 5): Tracking thinning on / off - log line and the message line
			m_trk_thin_note = cs0.mcSetNote;
			ScLog(L"[COMPOUND] %s", m_trk_thin_note.empty() ? L"Tracking thinning off: every set of angles used" : m_trk_thin_note.c_str());
			if (!m_trk_thin_note.empty()) ScMsgLine(m_trk_thin_note, SC_MSG_INFO);
		}
	}
	t += L"\nRF source: " + src;
	t += L"\nP_cal: " + (m_aci_calib_file.empty() ? std::wstring(L"-") : EdFileName(m_aci_calib_file)) + L" (" + m_aci_calib_note + L")";
	t += L"\nT: " + EdFileName(m_aci_target_file);
	t += L"\n" + ScAciNoiseStr();      // 21.12: floor of P_cal from noise
	t += m_aci_apod_in_use.empty() ? std::wstring(L"\napodization in use: unknown (set [aci] apodization_in_use)")      // 17.12
	                                : L"\napodization in use: " + m_aci_apod_in_use + L" (set by hand in ini [aci])";
	if (m_aci_on)
	{
		swprintf_s(b, L"\nI/Q frame: %d x %d (dz %.4f, dx %.3f mm) -> raster %dx%d; compute %.2f / max %.2f ms (LCC %.2f, FA %.2f)\nI/Q received %lld (to FA %lld), FA frames %lld, FA dropped %lld, displayed frames %lld",
			s.g.samples, s.g.beams, s.g.dzMm, s.g.dxMm, s.nz, s.nx, s.msAvg, s.msMax, s.lccMsAvg, s.faMsAvg, s.iqIn, s.faQueued, s.faThFrames, s.faDropped, s.displayed);
		t += b;
		t += ScRfWinStatus(s);     // 16.12: RF window and I+Q frame size check
		if (!s.problem.empty()) t += L"\nPROBLEM: " + s.problem;
	}
	return t;
}

// 21.12 (TASK_artus_studio_compound_live_fix.md, item 3-4): own output watchdog, every PlanTick (200 ms), main thread.
// Own output (ScInterp window, ACI or ScInterp lines) draws nothing for > 0.5 s while frames arrive (I+Q for ACI, scan converter input
// otherwise) and not frozen -> own window hidden, full Usgfw2 picture, title + status line "ACI: no output (reason ...)", one beep.
// ScInterp lines in the 2D format (B Compound) -> at once "Own display: compound not supported, Usgfw2 picture shown".
// Back to the own picture when the own output has drawn again (it keeps computing into the hidden window).
void CsampleDlg::ScOwnWatchdog(ULONGLONG now)
{
	if (!m_own_on || m_sc == NULL || data_view == NULL || !m_own.GetSafeHwnd())
	{
		m_wd_drawn = -1; m_wd_in = -1;
		return;
	}
	const bool aci = m_aci_on;
	if (aci != m_wd_aci) { m_wd_aci = aci; m_wd_drawn = -1; m_wd_in = -1; }
	const long long drawn = m_own.Drawn();
	const long long in = aci ? m_own.IqIn() : (long long)m_sc->FramesIn();
	if (drawn != m_wd_drawn) { m_wd_drawn = drawn; m_wd_drawn_t = now; }
	if (in != m_wd_in) { m_wd_in = in; m_wd_in_t = now; }
	const bool acq = !IsFreeze() && now - m_wd_in_t < 500;
	const ScFormat f = m_sc->GetFormat();
	std::wstring why;
	if (!aci && f.scan2D)
		why = f.compound ? L"Own display: compound not supported, Usgfw2 picture shown"
		                 : L"Own display: steering / virtual convex not supported, Usgfw2 picture shown";
	else if (acq && now - m_wd_drawn_t > 500)
		why = std::wstring(aci ? L"ACI: no output (reason: " : L"Own display: no output (reason: ") + m_own.StallHint() + L") - Usgfw2 picture shown";
	if (!m_own_fallback)
	{
		if (why.empty()) return;
		m_own_fallback = true; m_own_fallback_why = why; m_own_fallback_t = now;
		m_own.ShowWindow(SW_HIDE);
		ScApplyMixerRect(L"own output gives nothing");
		SetWindowText(ScStudioTitle(why.c_str()));
		m_sc_title_hold = now + 6000;
		ScMsgLine(why, SC_MSG_WARN);
		MessageBeep(MB_ICONEXCLAMATION);
		ScLog(L"[OWN] %s; ACI %s, I/Q received %lld, scan converter input %ld, own frames drawn %lld; subframe angles (index:deg) %s",
			why.c_str(), aci ? L"on" : L"off", m_own.IqIn(), m_sc->FramesIn(), drawn, m_own.SubAnglesStr().c_str());
		return;
	}
	if (why.empty() && m_wd_drawn_t > m_own_fallback_t && now - m_wd_drawn_t < 500)
	{	// the own output draws again
		const std::wstring was = m_own_fallback_why;
		m_own_fallback = false; m_own_fallback_why.clear();
		m_own.ShowWindow(SW_SHOWNOACTIVATE);
		m_own.SetWindowPos(&CWnd::wndTop, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		m_own.Invalidate(FALSE);
		ScApplyMixerRect(L"own output draws again");
		const std::wstring msg = std::wstring(aci ? L"ACI output restored - own picture shown" : L"Own display restored - own picture shown");
		SetWindowText(ScStudioTitle(msg.c_str()));
		m_sc_title_hold = now + 4000;
		ScMsgLine(msg, SC_MSG_INFO);
		ScLog(L"[OWN] %s (was: %s); %.1f s on the Usgfw2 picture", msg.c_str(), was.c_str(), (now - m_own_fallback_t) / 1000.0);
		return;
	}
	if (!why.empty() && why != m_own_fallback_why)
	{	// other reason while the Usgfw2 picture is shown: text only, no new beep
		m_own_fallback_why = why;
		SetWindowText(ScStudioTitle(why.c_str()));
		m_sc_title_hold = now + 6000;
		ScMsgLine(why, SC_MSG_WARN);
		ScLog(L"[OWN] %s (still on the Usgfw2 picture)", why.c_str());
	}
}

void CsampleDlg::ScAciTick()
{
	if (!m_aci_page.GetSafeHwnd()) return;
	ScWdScope wd_(L"ScAciTick (ACI chain)");
	const ULONGLONG now = GetTickCount64();
	ScOwnWatchdog(now);     // 21.12: every 200 ms
	ScMsgTick(now);         // 24.12c: message line expires (3 s info, 6 s warning / error)
	// калибровка: ход сбора и тайм-аут
	if (m_own.CalibBusy())
	{
		const int k = m_own.CalibCollected();
		if (k < 20 && m_aci_calib_t0 && now - m_aci_calib_t0 > 15000 && m_own.CancelCalib())
		{
			m_aci_calib_t0 = 0; m_sc_title_hold = 0;
			m_aci_page.SetCalibButton(L"Calibration (CIRS): 20 frames", true);
			CString s; s.Format(L"calibration error (CIRS): only %d of 20 Hilbert I+Q frames in 15 s - cancelled (is scanning running? is RF source Hilbert I+Q?)", k);
			ScAciApply(L"calibration", s, true);
		}
		else
		{
			wchar_t b[64]; swprintf_s(b, k < 20 ? L"Calibration: collected %d / 20..." : L"Calibration: computing profile...", k);
			m_aci_page.SetCalibButton(b, false);
		}
	}
	if (now - m_aci_tick_t < 500) return;
	if (m_test_no_device && !m_test_no_device_shown)
	{	// 16.12: visible notice of the test mode
		m_test_no_device_shown = true;
		SetWindowText(ScStudioTitle(L"TEST MODE: ini [test] no_device=1 - the device is not opened"));
		m_sc_title_hold = GetTickCount64() + 6000;
		MessageBeep(MB_OK);
	}
	if (!m_ini_migrate_shown && !m_ini_migrate_note.empty() && GetTickCount64() >= m_sc_title_hold)
	{	// 17.12: visible notice of the ini migration (old names [edan] ... -> [aci] ...)
		m_ini_migrate_shown = true;
		SetWindowText(ScStudioTitle((L"ini: " + m_ini_migrate_note).c_str()));
		m_sc_title_hold = GetTickCount64() + 8000;
		MessageBeep(m_ini_migrate_note.find(L"ERROR") != std::wstring::npos ? MB_ICONHAND : MB_OK);
	}
	const bool slow = (now / 1000) != (m_aci_tick_t / 1000);
	m_aci_tick_t = now;
	{	// 24.12 (TASK_artus_studio_speed2.md, 2.3): result of a renderer switch / Direct3D error (output thread) -> title, beep, Settings tab
		std::wstring rm; bool re = false;
		if (m_own.TakeRendererMsg(rm, re))
		{
			SetWindowText(ScStudioTitle(rm.c_str()));
			m_sc_title_hold = GetTickCount64() + 6000;
			ScMsgLine(rm, re ? SC_MSG_ERROR : SC_MSG_INFO);     // 24.12c
			MessageBeep(re ? MB_ICONHAND : MB_OK);
			if (m_settings_controls) m_settings_controls->SetRenderer(m_own.RendererActive(), rm.c_str());
		}
	}
	// 15.12b: Freeze / Cine -> one frame without averaging (also set directly in FreezeRun); dark interface once all windows exist
	if (data_view) m_own.SetFrozen(IsFreeze());
	if (!m_dark_applied && m_dark_ui) { m_dark_applied = true; ScDarkUi::Apply(CDialog::m_hWnd); ScLog(L"[ACI] dark interface applied (ini [display] dark_ui=1): %s", ScDarkUi::Report().c_str()); }
	if (!m_clip_checked && now > m_clip_check_t)
	{	// 16.12 item 4: one log line per text that does not fit
		m_clip_checked = true;
		const std::wstring all = ScDarkUi::ClippedTexts(CDialog::m_hWnd);
		size_t a = 0;
		while (a <= all.size())
		{
			size_t e = all.find(L'\n', a); if (e == std::wstring::npos) e = all.size();
			if (e > a) ScLog(L"[UI] texts check: %s", all.substr(a, e - a).c_str());
			a = e + 1;
		}
	}
	if (slow && data_view)
	{
		// 15.12b: frequency / depth / line density / probe / focus / power changed -> frame averaging anew
		const AciAcq a = ScAciAcq();
		LONG dens = 0; if (b_lines_density_ctrl) b_lines_density_ctrl->get_Current(&dens);
		if (dens > 0 && dens != m_lcc_density) ScLccDensityChanged(dens, L"line density");     // 15.12d A3: Detail DR of this density
		ScRfWinEnsure(m_rfwin_first ? L"start" : L"scan type / compound / depth / line density / probe changed the window");     // 16.12: full-frame RF window
		m_own.SetCompoundFreq(a.freqMHz * 1e6);		// 18.12: compound offsets / level correction are valid at one frequency
		wchar_t k[300]; swprintf_s(k, L"%s|%.3f|%ld|%ld|%ld|%ld", a.probe.c_str(), a.freqMHz, a.power, a.focus, a.depth, (long)dens);
		if (m_aci_fa_key != k) { if (!m_aci_fa_key.empty()) { m_own.ResetAciFa(); ScLog(L"[ACI] frame averaging reset: acquisition changed (%s -> %s)", m_aci_fa_key.c_str(), k); } m_aci_fa_key = k; }
	}
	if (slow && data_view)
	{
		if (m_aci_on && !ScIqPointOk())     // 22.12e: point 3 (Hilbert on PC) or 4 (device I+Q)
		{
			m_aci_on = false;
			CString s; s.Format(L"ACI chain off: RF source changed to point %d - the ACI chain needs point 3 (Hilbert on PC) or 4 (device I+Q), ACI tab I/Q source", (int)rf_data_source_point_id);
			ScAciApply(L"RF source", s, true);
		}
		// 22.12e: after start the RF point is set by ini [aci] iq_source (once, when the RF source control exists)
		if (!m_iq_init && m_pUsgDataSourceRF)
		{
			m_iq_init = true;
			if (rf_data_source_point_id != ScIqPoint()) ScIqSourceSet(m_iq_pc, m_iq_why.c_str(), true);
			else m_aci_page.SetIqSource(!m_iq_pc);
			m_iq_why = L"start";
		}
		if (!m_own.CalibBusy() && ScAciSelectCalib(L"probe / frequency / power / focus change", false) && m_aci_on)
		{
			CString s; s.Format(L"ACI: P_cal profile - %s (%s)", EdFileName(m_aci_calib_file).c_str(), m_aci_calib_note.c_str());
			ScAciApply(L"profile", s, !m_aci_profiles_ok);
		}
	}
	m_aci_page.SetStatus(ScAciStatusText(false));
	if (m_comp_page.GetSafeHwnd()) m_comp_page.SetStatus(ScCompPageStatus(m_own.GetCompStatus(2)));   // 22.12d Compound tab
	// 15.12: device state for RF header.json (SDK getters - main thread), every 3 s; repaint after the F12 banner
	if (now - m_device_json_t >= 3000)
	{
		m_device_json_t = now;
		if (m_settings_controls) m_settings_controls->UpdateSys();     // 24.12c: Settings tab line of the computer (output may change)
		const std::string dj = ScDeviceJson(), lj = ScLccJson(), sj = ScSysJson();
		std::lock_guard<std::mutex> g(m_aci_meta_lock); m_device_meta_json = dj; m_lcc_meta_json = lj; m_sys_meta_json = sj;
	}
	if (m_lcc_banner_until && now > m_lcc_banner_until) { m_lcc_banner_until = 0; if (m_own.GetSafeHwnd()) m_own.Invalidate(FALSE); }
	if (m_aci_on && now - m_aci_log_t >= 2000)
	{
		m_aci_log_t = now;
		ScLog(L"[ACI] %s", ScAciStatusText(true).c_str());
	}
	if (now - m_comp_log_t >= 5000)
	{	// 18.12: compound every 5 s (when steered subframes have come or other subframe indices are seen): time avg / max, frame balance
		m_comp_log_t = now;
		const AciCompStatus c = m_own.GetCompStatus(1);
		{ const std::string cj = ScCompJson(); std::lock_guard<std::mutex> g(m_aci_meta_lock); m_comp_meta_json = cj; }
		if (c.steeredIn > 0 || m_aci_sub_other.load() > 0 || m_aci_sub_bad.load() > 0)
			ScLog(L"[COMPOUND] %s; compound %.2f / max %.2f ms per output (P of the new subframe %.2f ms; rule part %.2f / max %.2f ms), %lld outputs in 5 s; since start: outputs %lld, waiting for the full set %lld, "
				L"set without 0 deg %lld, buffer resets %lld (last: %s); steered subframes received %lld, ignored (compound off) %lld; I/Q received %lld (to FA thread %lld); "
				L"subframes with nSubFrameIndex != 0 (21.12: given to the ACI chain) %lld (last index %d), index >= SubFramesNumber %d (not used) %lld; subframe angles (index:deg) %s; "
				L"calibration / capture: steered subframes skipped %lld; own output: %s",
				ScCompStatusLine(c).c_str(), c.msAvg, c.msMax, c.pMsAvg, c.ruleMsAvg, c.ruleMsMax, c.msN, c.outputs, c.waiting, c.noZero, c.resets, c.lastReset.empty() ? L"-" : c.lastReset.c_str(),
				c.steeredIn, c.ignored, m_own.IqIn(), m_own.FaQueued(), m_aci_sub_other.load(), m_aci_sub_last.load(), m_aci_sub_n.load(), m_aci_sub_bad.load(),
				m_own.SubAnglesStr().c_str(), m_own.CalibSteeredSkipped(), m_own_fallback ? m_own_fallback_why.c_str() : L"own picture");
		if (c.steeredIn > 0)     // 22.12e (TASK_artus_studio_pc_hilbert.md, section 3): own line (the line above is near the 2048 limit of ScLog)
			ScLog(L"[COMPOUND] intake: subframes taken %lld (%.1f/s), outputs %.1f/s, outputs skipped %lld, subframes lost %lld, set resets %lld; intake %.2f / max %.2f ms per subframe, "
				L"output %.2f / max %.2f ms; oldest angle at output %.0f / max %.0f ms; queue max %d",
				c.subIn, c.subPerS, c.outPerS, c.outSkipped, c.subLost, c.resets, c.intakeMsAvg, c.intakeMsMax, c.outMsAvg, c.outMsMax, c.spanMsLast, c.spanMsMax, c.queueMax);
		if (c.steeredIn > 0 && m_comp.motionComp)     // 24.12c (TASK_artus_studio_tracking_contact.md, 2.5)
			ScLog(L"[COMPOUND] Contact: %d of 16 lines (median SNR %.0f dB)%s%s; tracking: step %d (0 compensated, 3 Steady), run %d of %d, %s, estimate %s %s, "
				L"lateral shift %s (kx %.3f, kz %.3f)",
				c.contactLines, c.contactMedDb, c.contactMeasured ? L"" : L" not measurable - assumed", c.contactOk ? L"" : L" - tracking off: Steady",
				c.mcStep, c.mcRun, m_comp.mcEnterCount, c.mcEngaged ? L"engaged" : L"not engaged", c.mcMode == 1 ? L"tracking" : (c.mcMode == 2 ? L"full search" : L"none"),
				c.mcAccepted ? L"accepted" : L"not accepted", c.mcLatObs ? L"observable" : L"not observable", c.mcKx, c.mcKz);
		if (c.latN > 0)          // 24.12 (TASK_artus_studio_tracking_latency.md, section 3)
			ScLog(L"[COMPOUND] Latency: input to screen %.1f ms (95 %% %.1f, max %.1f), picture age before update %.1f ms (95 %% %.1f, max %.1f), %lld pictures; parts: queue %.1f, compound %.1f, "
				L"wait %.1f, output and draw %.1f ms; intake 95 %% %.2f ms, output 95 %% %.2f ms; axial average %d (ini mc_axial_avg=%d), %d rows",
				c.latMsAvg, c.latMsP95, c.latMsMax, c.ageMsAvg, c.ageMsP95, c.ageMsMax, c.latN, c.latQueueMs, c.latCompMs, c.latWaitMs, c.latDrawMs, c.intakeMsP95, c.outMsP95,
				c.axialAvg, m_comp.mcAxialAvg, c.outRows);
	}
}


// =================================================================================================
// LCC (15.12, C:\rx\TASK_artus_studio_lcc.md): local speckle contrast compression in the ACI chain.
// Calculation: AciChain (reference C:\rx\aci_chain\lcc.py) in the ScInterp output thread. Here: ini [lcc], F12 A/B,
// status, header.json blocks lcc and device. Device state is only read (SDK getters, registry KEY_READ).
// =================================================================================================
std::wstring CsampleDlg::ScLccDensKey(long dens)
{
	std::wstring n = ScPlanDensityName(dens), k = L"detail_dr_";
	for (wchar_t ch : n) k += ch == L' ' ? L'_' : (wchar_t)towlower(ch);
	return k;            // detail_dr_high, detail_dr_medium, detail_dr_low, detail_dr_medium_s, ...
}

// value set for this density (ini or slider); otherwise default: High = detail_dr, Medium = High + 4, Low = High + 8;
// other densities - the nearest of High / Medium / Low by IUsgLineDensity value (lines per unit; tie -> the denser one)
double CsampleDlg::ScLccDetailFor(long dens, const LccConsts& c)
{
	if (dens <= 0) dens = LINE_DENSITY_HIGH;          // not known yet (no probe): High
	auto it = m_lcc_det.find(dens);
	if (it != m_lcc_det.end()) return it->second;
	auto snap = [&](double v) { v = (std::min)((std::max)(v, c.detailMin), c.detailMax); return (std::min)(c.detailMin + c.detailStep * std::lround((v - c.detailMin) / c.detailStep), c.detailMax); };
	if (dens == LINE_DENSITY_HIGH) return snap(m_lcc_det_base);
	if (dens == LINE_DENSITY_MEDIUM) return snap(ScLccDetailFor(LINE_DENSITY_HIGH, c) + 4);
	if (dens == LINE_DENSITY_LOW) return snap(ScLccDetailFor(LINE_DENSITY_HIGH, c) + 8);
	long best = LINE_DENSITY_HIGH, bd = 1 << 30;
	for (long d : { (long)LINE_DENSITY_HIGH, (long)LINE_DENSITY_MEDIUM, (long)LINE_DENSITY_LOW })
		if (std::labs(d - dens) < bd) { bd = std::labs(d - dens); best = d; }
	return ScLccDetailFor(best, c);
}

// line density changed (B Controls, plan, probe) or test message WM_MESSAGE_SC_TEST_DENSITY: slider shows the Detail DR of this density
void CsampleDlg::ScLccDensityChanged(long dens, const wchar_t* why)
{
	const long was = m_lcc_density;
	m_lcc_density = dens;
	const double v = ScLccDetailFor(dens, m_aci.lcc.c);
	const double old = m_aci.lcc.detailDr;
	m_aci.lcc.detailDr = v;
	wchar_t b[260];
	swprintf_s(b, L"Detail DR %g dB for %s lines", v, ScPlanDensityName(dens).c_str());
	ScLog(L"[ACI] [%s] line density %s -> %s: Detail DR %g -> %g dB (%s)", why, was > 0 ? ScPlanDensityName(was).c_str() : L"(not known)", ScPlanDensityName(dens).c_str(), old, v,
		m_lcc_det.count(dens) ? L"value set for this density" : L"default of this density");
	ScAciApply(why, b);       // visible message + beep; slider, ini, header.json
}

static double LccIniD(const wchar_t* ini, const wchar_t* key, double def)
{
	wchar_t b[128] = L"";
	GetPrivateProfileStringW(L"lcc", key, L"", b, 128, ini);
	if (!b[0]) return def;
	if (_wcsicmp(b, L"off") == 0) return LCC_KNEE_OFF;
	return _wtof(b);
}

std::wstring CsampleDlg::ScLccStr(const LccParams& p)
{
	wchar_t b[260];
	wchar_t kn[32]; if (p.kneeDb >= LCC_KNEE_OFF) wcscpy_s(kn, L"off"); else swprintf_s(kn, L"%g dB %s", p.kneeDb, LccKneeModeName(p.kneeMode));
	swprintf_s(b, L"LCC %s (Detail DR %g dB, k %.2f%s, knee %s, window %.1f mm%s)", p.on ? L"ON" : L"off", p.detailDr, p.k,
		p.k >= 1.0 ? L" = no effect" : L"", kn, p.windowMm, p.iqBias ? L", iq_bias_fix" : L"");
	return b;
}

// all values and ranges from ini [lcc]; invalid ranges -> previous constants kept, message "ERROR ..."
// 15.12b: Detail DR is the input (detail_dr), k = DR / Detail DR (written to ini as derived only); knee_mode flat | return | return_bright
std::wstring CsampleDlg::ScLccLoadIni(const wchar_t* why)
{
	const wchar_t* f = m_sc_ini.c_str();
	const LccParams old = m_aci.lcc;
	const LccConsts d;
	LccConsts c;
	c.kMin = LccIniD(f, L"k_min", d.kMin); c.kMax = LccIniD(f, L"k_max", d.kMax);
	c.detailMin = LccIniD(f, L"detail_min", d.detailMin); c.detailMax = LccIniD(f, L"detail_max", d.detailMax);
	c.detailStep = LccIniD(f, L"detail_step", d.detailStep); c.detailDefault = LccIniD(f, L"detail_default", d.detailDefault);
	c.kneeMin = LccIniD(f, L"knee_min", d.kneeMin); c.kneeMax = LccIniD(f, L"knee_max", d.kneeMax); c.kneeStep = LccIniD(f, L"knee_step", d.kneeStep);
	c.kneeDefault = LccIniD(f, L"knee_default", d.kneeDefault);
	c.windowMin = LccIniD(f, L"window_min", d.windowMin); c.windowMax = LccIniD(f, L"window_max", d.windowMax); c.windowStep = LccIniD(f, L"window_step", d.windowStep);
	c.windowDefault = LccIniD(f, L"window_default", d.windowDefault);
	std::wstring res;
	const std::wstring bad = c.Check();
	if (!bad.empty())
	{
		res = L"ERROR in ini [lcc]: " + bad + L" - previous constants kept";
		c = m_lcc_consts_loaded ? old.c : d;
	}
	LccParams p;
	p.c = c;
	p.on = GetPrivateProfileIntW(L"lcc", L"enabled", 0, f) != 0;
	p.iqBias = GetPrivateProfileIntW(L"lcc", L"iq_bias_fix", 0, f) != 0;
	auto snap = [](double v, double lo, double hi, double st) { v = (std::min)((std::max)(v, lo), hi); return (std::min)(lo + st * std::lround((v - lo) / st), hi); };
	p.detailDr = snap(LccIniD(f, L"detail_dr", c.detailDefault), c.detailMin, c.detailMax, c.detailStep);
	// 15.12d A3: Detail DR per line density. detail_dr = value for High and base of the defaults; detail_dr_<density> overrides
	m_lcc_det_base = p.detailDr;
	m_lcc_det.clear();
	for (long d : kLccDens)
	{
		const double v = LccIniD(f, ScLccDensKey(d).c_str(), -1);
		if (v > 0) m_lcc_det[d] = snap(v, c.detailMin, c.detailMax, c.detailStep);
	}
	if (b_lines_density_ctrl) { LONG d = 0; if (SUCCEEDED(b_lines_density_ctrl->get_Current(&d)) && d > 0) m_lcc_density = d; }
	p.detailDr = ScLccDetailFor(m_lcc_density, c);
	p.k = c.KFor(m_aci.dr, p.detailDr);
	const double kn = LccIniD(f, L"knee_db", c.kneeDefault);
	p.kneeDb = kn >= LCC_KNEE_OFF ? LCC_KNEE_OFF : snap(kn, c.kneeMin, c.kneeMax, c.kneeStep);
	p.windowMm = snap(LccIniD(f, L"window_mm", c.windowDefault), c.windowMin, c.windowMax, c.windowStep);
	{
		wchar_t km[64] = L"";
		GetPrivateProfileStringW(L"lcc", L"knee_mode", L"return_bright", km, 64, f);
		const int m = LccKneeModeFromName(km);
		if (m < 0) { res += std::wstring(res.empty() ? L"" : L"; ") + L"ERROR in ini [lcc]: knee_mode=" + km + L" (flat | return | return_bright) - return_bright used"; p.kneeMode = LCC_KNEE_RETURN_BRIGHT; }
		else p.kneeMode = m;
	}
	if (m_lcc_consts_loaded && bad.empty())
	{
		// visible message with new values (F9)
		std::wstring ch;
		auto add = [&](const wchar_t* n, const std::wstring& a, const std::wstring& b) { if (a != b) { ch += (ch.empty() ? L"" : L"; ") + std::wstring(n) + L": " + a + L" -> " + b; } };
		auto num = [](double v) { wchar_t b[32]; if (v >= LCC_KNEE_OFF) return std::wstring(L"off"); swprintf_s(b, L"%g", v); return std::wstring(b); };
		add(L"enabled", old.on ? L"1" : L"0", p.on ? L"1" : L"0");
		add(L"detail_dr", num(old.detailDr), num(p.detailDr)); add(L"knee_db", num(old.kneeDb), num(p.kneeDb)); add(L"window_mm", num(old.windowMm), num(p.windowMm));
		add(L"knee_mode", LccKneeModeName(old.kneeMode), LccKneeModeName(p.kneeMode));
		add(L"iq_bias_fix", old.iqBias ? L"1" : L"0", p.iqBias ? L"1" : L"0");
		const std::wstring cd = old.c.Diff(c);
		if (!cd.empty()) ch += (ch.empty() ? L"" : L"; ") + cd;
		res = res.empty() ? ch : res + (ch.empty() ? L"" : L"; " + ch);
	}
	m_aci.lcc = p; m_lcc_consts_loaded = true;
	ScLog(L"[ACI] [%s] ini [lcc]: %s; ranges Detail DR %g..%g step %g dB, k %g..%g, knee %g..%g step %g (+off), window %g..%g step %g mm%s%s", why, ScLccStr(p).c_str(),
		c.detailMin, c.detailMax, c.detailStep, c.kMin, c.kMax, c.kneeMin, c.kneeMax, c.kneeStep, c.windowMin, c.windowMax, c.windowStep, res.empty() ? L"" : L"; changes: ", res.c_str());
	return res;
}

void CsampleDlg::ScLccSaveIni()
{
	const wchar_t* f = m_sc_ini.c_str();
	wchar_t b[64];
	auto W = [&](const wchar_t* k, double v) { swprintf_s(b, L"%.10g", v); ScIni::Put(L"lcc", k, b); };
	const LccParams& p = m_aci.lcc;
	ScIni::Put(L"lcc", L"enabled", p.on ? L"1" : L"0");
	// 15.12d A3: detail_dr = value for High (base of the defaults); detail_dr_<density> for High, Medium, Low and any other density used
	W(L"detail_dr", ScLccDetailFor(LINE_DENSITY_HIGH, p.c));
	for (long d : { (long)LINE_DENSITY_HIGH, (long)LINE_DENSITY_MEDIUM, (long)LINE_DENSITY_LOW }) W(ScLccDensKey(d).c_str(), ScLccDetailFor(d, p.c));
	for (auto& kv : m_lcc_det) if (kv.first != LINE_DENSITY_HIGH && kv.first != LINE_DENSITY_MEDIUM && kv.first != LINE_DENSITY_LOW) W(ScLccDensKey(kv.first).c_str(), kv.second);
	swprintf_s(b, L"%.4f", p.k); ScIni::Put(L"lcc", L"k", b);    // derived (DR / Detail DR), not read
	if (p.kneeDb >= LCC_KNEE_OFF) ScIni::Put(L"lcc", L"knee_db", L"off"); else W(L"knee_db", p.kneeDb);
	ScIni::Put(L"lcc", L"knee_mode", LccKneeModeName(p.kneeMode));
	W(L"window_mm", p.windowMm);
	ScIni::Put(L"lcc", L"iq_bias_fix", p.iqBias ? L"1" : L"0");
	const LccConsts& c = p.c;
	auto D = [&](const wchar_t* k, double v) { ScIni::PutDefaultD(L"lcc", k, v); };     // 15.12d: constants only if missing
	D(L"k_min", c.kMin); D(L"k_max", c.kMax);
	D(L"detail_min", c.detailMin); D(L"detail_max", c.detailMax); D(L"detail_step", c.detailStep); D(L"detail_default", c.detailDefault);
	D(L"knee_min", c.kneeMin); D(L"knee_max", c.kneeMax); D(L"knee_step", c.kneeStep); D(L"knee_default", c.kneeDefault);
	D(L"window_min", c.windowMin); D(L"window_max", c.windowMax); D(L"window_step", c.windowStep); D(L"window_default", c.windowDefault);
}

std::string CsampleDlg::ScLccJson()
{
	const LccParams& p = m_aci.lcc;
	const double gdz = m_lcc_geom_dz, gdx = m_lcc_geom_dx;      // last I/Q geometry (ScAciStatusText)
	char b[900];
	std::string bw = "\"unavailable\"";
	if (gdz > 0 && gdx > 0)
	{
		sprintf_s(b, "[%d, %d]", AciChain::LccBoxWidth(p.windowMm, gdz), AciChain::LccBoxWidth(p.windowMm, gdx));
		bw = b;
	}
	char kn[32]; if (p.kneeDb >= LCC_KNEE_OFF) strcpy_s(kn, "\"off\""); else sprintf_s(kn, "%g", p.kneeDb);
	const std::wstring kmw = LccKneeModeName(p.kneeMode); const std::string km(kmw.begin(), kmw.end());
	sprintf_s(b, "{\"enabled\": %s, \"detail_dr\": %g, \"k\": %.4f, \"k_note\": \"k = DR / Detail DR within k_min..k_max (DR %g)\", \"knee_db\": %s, \"knee_mode\": \"%s\", "
		"\"window_mm\": %g, \"iq_bias_fix\": %d, \"box_widths\": %s, "
		"\"box_widths_note\": \"[wz, wx] for the last I/Q geometry (dz %.5f mm, dx %.4f mm)\", "
		"\"consts\": {\"k_min\": %g, \"k_max\": %g, \"detail_min\": %g, \"detail_max\": %g, \"detail_step\": %g, \"knee_min\": %g, \"knee_max\": %g, \"knee_step\": %g, \"window_min\": %g, \"window_max\": %g, \"window_step\": %g}}",
		p.on ? "true" : "false", p.detailDr, p.k, m_aci.dr, kn, km.c_str(), p.windowMm, p.iqBias ? 1 : 0, bw.c_str(), gdz, gdx,
		p.c.kMin, p.c.kMax, p.c.detailMin, p.c.detailMax, p.c.detailStep, p.c.kneeMin, p.c.kneeMax, p.c.kneeStep, p.c.windowMin, p.c.windowMax, p.c.windowStep);
	// 15.12d A3: line density and Detail DR per density
	std::string s = b;
	char e[400];
	const long dn = m_lcc_density > 0 ? m_lcc_density : (long)LINE_DENSITY_HIGH;
	sprintf_s(e, ", \"line_density\": %s, \"line_density_value\": %ld, \"detail_dr_by_density\": {\"high\": %g, \"medium\": %g, \"low\": %g}, \"detail_dr_note\": \"detail_dr is the value of line_density%s\"",
		ScJsonStr(ScPlanDensityName(dn)).c_str(), dn, ScLccDetailFor(LINE_DENSITY_HIGH, p.c), ScLccDetailFor(LINE_DENSITY_MEDIUM, p.c), ScLccDetailFor(LINE_DENSITY_LOW, p.c),
		m_lcc_density > 0 ? "" : " (density not known yet: High)");
	s.insert(s.size() - 1, e);
	return s;
}

// ---------- 15.12b: frame averaging in the ACI chain (ini [aci_fa]), tint and dark interface (ini [display]) ----------
std::wstring CsampleDlg::ScAciFaLoadIni(const wchar_t* why)
{
	const wchar_t* f = m_sc_ini.c_str();
	const AciFaParams old = m_aci_fa;
	std::wstring res;
	wchar_t b[64] = L"";
	GetPrivateProfileStringW(L"aci_fa", L"mode", L"off", b, 64, f);
	int m = AciFaModeFromName(b);
	if (m < 0) { res = std::wstring(L"ERROR in ini [aci_fa]: mode=") + b + L" (off | trad1 | trad2 | trad3 | adaptive) - off used"; m = ACI_FA_OFF; }
	m_aci_fa.mode = m;
	const wchar_t* tk[3] = { L"tau_trad1_ms", L"tau_trad2_ms", L"tau_trad3_ms" };
	const double td[3] = { 16, 27, 50 };
	for (int i = 0; i < 3; i++)
	{
		GetPrivateProfileStringW(L"aci_fa", tk[i], L"", b, 64, f);
		const double v = b[0] ? _wtof(b) : td[i];
		if (!(v >= 1 && v <= 2000)) { res += std::wstring(res.empty() ? L"" : L"; ") + L"ERROR in ini [aci_fa]: " + tk[i] + L" must be 1..2000 ms - " + std::to_wstring((int)td[i]) + L" used"; m_aci_fa.tauMs[i] = td[i]; }
		else m_aci_fa.tauMs[i] = v;
	}
	// 15.12c: position in the chain and own parameters of Adaptive (ini [fa] is not read for the ACI chain)
	GetPrivateProfileStringW(L"aci_fa", L"order", L"before_lcc", b, 64, f);
	int o = AciFaOrderFromName(b);
	if (o < 0) { res += std::wstring(res.empty() ? L"" : L"; ") + L"ERROR in ini [aci_fa]: order=" + b + L" (before_lcc | after_gray) - before_lcc used"; o = ACI_FA_BEFORE_LCC; }
	m_aci_fa.order = o;
	struct AdKey { const wchar_t* k; double def, lo, hi; double* dst; const wchar_t* unit; };
	const AdKey ak[3] = { { L"tau_adaptive_s", 0.20, 0.05, 1.5, &m_aci_fa.tauAdS, L"s" },
	                      { L"thr_adaptive_db", 2.34, 0.5, 15.0, &m_aci_fa.thrAdDb, L"dB" },
	                      { L"win_adaptive_mm", 1.00, 0.5, 3.0, &m_aci_fa.winAdMm, L"mm" } };
	for (const AdKey& a : ak)
	{
		GetPrivateProfileStringW(L"aci_fa", a.k, L"", b, 64, f);
		const double v = b[0] ? _wtof(b) : a.def;
		if (!(v >= a.lo && v <= a.hi))
		{
			wchar_t e[200]; swprintf_s(e, L"ERROR in ini [aci_fa]: %s must be %g..%g %s - %g used", a.k, a.lo, a.hi, a.unit, a.def);
			res += std::wstring(res.empty() ? L"" : L"; ") + e; *a.dst = a.def;
		}
		else *a.dst = v;
	}
	if (res.empty() && m_aci_fa != old && wcscmp(why, L"startup") != 0) res = ScAciFaParamStr();
	ScLog(L"[ACI] [%s] ini [aci_fa]: %s%s%s", why, ScAciFaParamStr().c_str(), res.empty() ? L"" : L"; ", res.c_str());
	return res;
}

std::wstring CsampleDlg::ScAciFaParamStr()
{
	const AciFaParams& p = m_aci_fa;
	wchar_t c[300];
	swprintf_s(c, L"mode %s, order %s, tau trad1/2/3 %g / %g / %g ms, adaptive tau %.2f s, threshold %.2f dB, window %.2f mm",
		AciFaModeName(p.mode), AciFaOrderName(p.order), p.tauMs[0], p.tauMs[1], p.tauMs[2], p.tauAdS, p.thrAdDb, p.winAdMm);
	return c;
}

void CsampleDlg::ScAciFaSaveIni()
{
	const wchar_t* f = m_sc_ini.c_str();
	ScIni::Put(L"aci_fa", L"mode", AciFaModeName(m_aci_fa.mode));
	const wchar_t* tk[3] = { L"tau_trad1_ms", L"tau_trad2_ms", L"tau_trad3_ms" };
	for (int i = 0; i < 3; i++) { wchar_t b[32]; swprintf_s(b, L"%g", m_aci_fa.tauMs[i]); ScIni::Put(L"aci_fa", tk[i], b); }
	ScIni::Put(L"aci_fa", L"order", AciFaOrderName(m_aci_fa.order));
	wchar_t b[32];
	swprintf_s(b, L"%g", m_aci_fa.tauAdS); ScIni::Put(L"aci_fa", L"tau_adaptive_s", b);
	swprintf_s(b, L"%g", m_aci_fa.thrAdDb); ScIni::Put(L"aci_fa", L"thr_adaptive_db", b);
	swprintf_s(b, L"%g", m_aci_fa.winAdMm); ScIni::Put(L"aci_fa", L"win_adaptive_mm", b);
}

std::wstring CsampleDlg::ScAciFaStr()
{
	const AciFaParams& p = m_aci_fa;
	wchar_t b[260];
	if (p.mode >= ACI_FA_TRAD1 && p.mode <= ACI_FA_TRAD3) swprintf_s(b, L"Frame averaging: %s, %s (tau %g ms)", AciFaModeTitle(p.mode), AciFaOrderTitle(p.order), p.tauMs[p.mode - ACI_FA_TRAD1]);
	else if (p.mode == ACI_FA_ADAPTIVE)
	{
		if (p.order == ACI_FA_BEFORE_LCC) swprintf_s(b, L"Frame averaging: Adaptive, Before LCC (tau %.2f s, threshold %.2f dB, window %.2f mm)", p.tauAdS, p.thrAdDb, p.winAdMm);
		else swprintf_s(b, L"Frame averaging: Adaptive, After gray (tau %.2f s, threshold %.2f dB = %.1f levels at DR %g, window %.2f mm)", p.tauAdS, p.thrAdDb, p.thrAdDb * 256.0 / m_aci.dr, m_aci.dr, p.winAdMm);
	}
	else swprintf_s(b, L"Frame averaging: Off (position %s)", AciFaOrderTitle(p.order));
	return b;
}

// mode -> output thread, tab, ini, header.json block; msg - visible message + banner + beep
void CsampleDlg::ScAciFaApply(const wchar_t* why, bool banner)
{
	const bool frozen = m_own.Frozen() && m_aci_on;
	m_own.SetAciFa(m_aci_fa);         // the output thread applies it to live frames only (after Run when frozen)
	m_own.ResetAciFa();
	m_aci_page.SetFaMode(m_aci_fa.mode);
	m_aci_page.SetFaOrder(m_aci_fa.order);
	ScFaPageSync();                   // 24.12c: Frame Averaging tab - the same mode as the ACI tab list
	ScAciFaSaveIni();
	{ std::lock_guard<std::mutex> g(m_aci_meta_lock); m_aci_fa_meta_json = ScAciFaJson(); }
	if (banner && frozen)
	{
		// 15.12c: frozen - the image stays as it is; message + beep
		std::wstring m = std::wstring(why) + L": FA change applies after Run - " + ScAciFaStr();
		ScAciApply(why, m.c_str());
		return;
	}
	if (banner)
	{
		ScBanner(std::wstring(L"FA: ") + AciFaModeTitle(m_aci_fa.mode));     // 24.12c: only with [display] messages=overlay
		std::wstring m = std::wstring(why) + L": " + ScAciFaStr();
		if (m_fa_map && m_aci_on && m_aci_fa.mode != ACI_FA_ADAPTIVE) m += L"; motion map (F3) - Adaptive only";
		if (!m_aci_on) m += L" - acts only in the ACI chain (F2), which is off now";
		ScAciApply(why, m.c_str());
	}
}

// =================================================================================================
// 18.12 (C:\rx\TASK_artus_studio_compound.md): rolling spatial compound in the ACI chain. Calculation: AciCompound
// (= C:\rx\aci_chain\compound.py) in the FA thread of ScOwnDisplay, before L. Here: ini [compound], tab, Shift+F3, status, header.json.
// The program never switches scan type, compound angle or number of subframes (transmit side): Dmitry sets them.
// =================================================================================================
// 22.12d (TASK_artus_studio_compound_panel.md, item 2.5): ini default of motion_comp in ONE place. If the time requirement
// (whole compound <= 28 ms per subframe on average) is not met, set it to "0" here: it is used for the [compound] block of a new
// ini, for PutDefault of an older ini and as the default when the key is missing. The struct default (AciCompParams) stays false.
// 22.12d result: tools\compound_test section 4 - 128.6 ms mean per subframe (4 threads, in vivo 2595 x 384) > 28 ms -> "0"
#define SC_MC_INI_DEFAULT "0"
static const wchar_t* kMcIniDefault = L"" SC_MC_INI_DEFAULT;
// 22.12d: keys of the Compound tab (comments of the [compound] block of a new ini)
#define SC_COMP_INI_BLOCK_22D \
	"; 22.12d (TASK_artus_studio_compound_panel.md): motion compensation - subframes moved to the time of the newest one before the sum\r\n" \
	"; (Compound tab: Motion compensation); 0 - the output of TASK_artus_studio_compound_rules bit for bit\r\n" \
	"motion_comp=" SC_MC_INI_DEFAULT "\r\n" \
	"; global shift search per cycle, mm: +-mc_search_mm lateral, +-mc_search_mm/4 axial (1..30)\r\n" \
	"mc_search_mm=10\r\n" \
	"; 23.12 (TASK_artus_studio_tracking_fast.md): acceptance of the estimate (0..1): search around the prediction (+-3 mm lateral,\r\n" \
	"; +-0.6 mm axial) and the full search at the start / after a loss (+ confirmation by registration); below - Steady (24.12c: the\r\n" \
	"; rule without a gate, the change over 3 subframes); the old key mc_min_corr is not read\r\n" \
	"mc_min_corr_track=0.45\r\n" \
	"mc_min_corr_full=0.60\r\n" \
	"; 1 - each moved subframe registered to the newest one (one global dx, dz)\r\n" \
	"mc_refine=1\r\n" \
	"; Sensitivity of the motion detector 0..100: c_hi and c_lo + (gate_sensitivity - 50) / 50 * 0.2 (50 - as set above)\r\n" \
	"gate_sensitivity=50\r\n" \
	"; pyramid rules (sdk_pyramid, pyramid_db): Smoothing / Edges / Reflectors 0..1, Detail 0..1.5 (Compound tab: value * 100)\r\n" \
	"pyr_smoothing=0.20\r\n" \
	"pyr_edges=1.0\r\n" \
	"pyr_reflectors=1.0\r\n" \
	"pyr_detail=1.0\r\n" \
	"; 24.12 (TASK_artus_studio_tracking_latency.md): with motion compensation the power I^2 + Q^2 is averaged over mc_axial_avg samples\r\n" \
	"; along the beam (mean, not decimation) and the tracking, rule, LCC and output use those rows (3: 2595 -> 865 rows); 1 - as before; F9\r\n" \
	"mc_axial_avg=3\r\n" \
	"; 24.12c (TASK_artus_studio_tracking_contact.md): probe contact, 16 lines, median SNR at 6..20 mm over the noise profile; a line\r\n" \
	"; comes into contact above contact_on_db and leaves it below contact_off_db (dB); fewer than contact_min_lines (share 0..1) of the\r\n" \
	"; lines in contact - the tracking is off and the output is Steady (Pyramid dB without a gate); F9 after editing\r\n" \
	"contact_on_db=12\r\n" \
	"contact_off_db=8\r\n" \
	"contact_min_lines=0.3\r\n" \
	"; the compensation comes on after this many accepted estimates in a row (velocity change <= 60 mm/s between neighbours), over 3 subframes\r\n" \
	"mc_enter_count=4\r\n" \
	"; 24.12: this ini already has the Steady defaults (an older one is changed once at the start, the values before go to the log)\r\n" \
	"migrated_steady_20261224=1\r\n" \
	"; last preset chosen on the Compound tab: steady | smooth | tracking | sdk_pyramid | sdk_original | user1 | user2 (sharp = steady)\r\n" \
	"preset=steady\r\n" \
	"; User 1 / User 2 presets (Save on the Compound tab): key=value;key=value... (geometry, rule, gate_target, motion_comp, gate_max,\r\n" \
	"; gate_sensitivity, gate_release_cycles, pyr_smoothing, pyr_edges, pyr_reflectors, pyr_detail, show_motion); empty - not saved yet\r\n" \
	"preset_user1=\r\n" \
	"preset_user2=\r\n"
static const char* kCompIniBlock =
	"[compound]\r\n"
	"; 18.12 (C:\\rx\\TASK_artus_studio_compound.md): rolling spatial compound in the ACI chain, before L\r\n"
	"enabled=1\r\n"
	"; corrected (z = r cos(theta), lateral offsets, level correction) | naive (z = r, for A/B comparison)\r\n"
	"geometry=corrected\r\n"
	"; lateral displacement d(theta), mm, \"angle_deg:d\" list; valid only at offsets_freq_hz\r\n"
	"offsets_mm=-10:0.234,10:-0.206\r\n"
	"offsets_freq_hz=10000000\r\n"
	"; level correction of steered subframes, dB = level_a0_db + level_a1_db_per_mm * z (valid at offsets_freq_hz, |angle| = 10)\r\n"
	"level_a0_db=0.417\r\n"
	"level_a1_db_per_mm=0.05657\r\n"
	"cycle_timeout_s=0.5\r\n"
	"; 21.12 (TASK_artus_studio_compound_motion_gate.md): motion gate - where the subframes of one angle (one cycle apart) do not correlate,\r\n"
	"; the output takes the newest subframe instead of the compound: P = (1 - m) P_compound + m P_newest; F9 after editing\r\n"
	"motion_gate=1\r\n"
	"; correlation blocks, mm (also the Gaussian sigma of the map)\r\n"
	"gate_block_mm=2\r\n"
	"; m = clip((c_hi - c) / (c_hi - c_lo), 0, 1)\r\n"
	"gate_c_hi=0.90\r\n"
	"gate_c_lo=0.60\r\n"
	"; release of m, cycles of subframes (attack at once)\r\n"
	"gate_release_cycles=3\r\n"
	"; blocks below noise + gate_snr_db (noise_*.csv of the active set) are noise blocks: no own correlation (task: 6; 16 = no false motion on the static Leeds phantom)\r\n"
	"gate_snr_db=16\r\n"
	"; 22.12 (TASK_artus_studio_compound_gate_fill.md): 1 - noise blocks take m from the reliable blocks around (Gaussian gate_fill_mm,\r\n"
	"; radius 2 gate_fill_mm; none there - median of the frame); 0 - noise blocks are stationary (as on 21.12)\r\n"
	"gate_fill=1\r\n"
	"gate_fill_mm=4\r\n"
	"; width of the smooth transition of the newest subframe at its coverage edge, mm (0 - hard switch, as on 21.12)\r\n"
	"gate_edge_mm=2\r\n"
	"; 1 - tint blocks with m > 0.5 (light amber) to see where the gate works\r\n"
	"show_motion=0\r\n"
	"; 22.12b (TASK_artus_studio_compound_rules.md): how the subframes are combined, F9 after editing (Ctrl+F3 / Compound tab: Rule)\r\n"
	"; mean - mean of the intensities (as before) | sdk_pyramid - pyramid of the gray levels as the Usgfw2 SDK scan converter\r\n"
	"; (8 bits at Gain/DR/TGC, own SDK motion detector) | pyramid_db - pyramid of u = 68.5 + 256/60 (L - P_cal + T), common motion gate\r\n"
	"rule=pyramid_db\r\n"
	"; motion gate target: center - where m > 0 the steered subframes go to the 0 deg one (P_j' = (1 - m) P_j + m P_0) |\r\n"
	"; newest - the output goes to the newest subframe (as before). sdk_pyramid uses its own detector.\r\n"
	"gate_target=center\r\n"
	"; m = min(m, gate_max), 0..1 (Compound tab: Motion = gate_max * 100 %); 0 - the motion detector is not computed (Steady)\r\n"
	"gate_max=0\r\n"
	SC_COMP_INI_BLOCK_22D;

std::wstring CsampleDlg::ScCompLoadIni(const wchar_t* why)
{
	const wchar_t* f = m_sc_ini.c_str();
	std::wstring res;
	auto err = [&](const std::wstring& e) { res += (res.empty() ? L"" : L"; ") + e; };
	{	// section missing: append it with its comments (task 2.4); the values below then come from it
		wchar_t sec[256] = L"";
		if (GetPrivateProfileSectionW(L"compound", sec, 256, f) == 0 && GetFileAttributesW(f) != INVALID_FILE_ATTRIBUTES)
		{
			ScIni::FlushSync(3000);
			FILE* fp = NULL;
			if (_wfopen_s(&fp, f, L"ab+") == 0 && fp)
			{
				fseek(fp, 0, SEEK_END);
				const long n = ftell(fp);
				bool nl = true;
				if (n > 0) { fseek(fp, n - 1, SEEK_SET); const int c = fgetc(fp); nl = c == '\n'; fseek(fp, 0, SEEK_END); }
				if (!nl) fputs("\r\n", fp);
				fputs(kCompIniBlock, fp);
				fclose(fp);
				ScLog(L"[COMPOUND] [%s] ini: section [compound] was missing - added with the default values and comments", why);
			}
			else err(L"ERROR: ini [compound] missing and the ini could not be opened for writing - defaults used");
		}
	}
	const AciCompParams old = m_comp, def;
	AciCompParams c;
	wchar_t b[512] = L"";
	GetPrivateProfileStringW(L"compound", L"enabled", L"1", b, 512, f);
	if (wcscmp(b, L"0") && wcscmp(b, L"1")) { err(std::wstring(L"ERROR in ini [compound]: enabled=") + b + L" (0 | 1) - 1 used"); c.enabled = true; }
	else c.enabled = b[0] == L'1';
	GetPrivateProfileStringW(L"compound", L"geometry", L"corrected", b, 512, f);
	const int g = AciCompGeomFromName(b);
	if (g < 0) err(std::wstring(L"ERROR in ini [compound]: geometry=") + b + L" (corrected | naive) - corrected used");
	c.geom = g < 0 ? ACI_COMP_CORRECTED : g;
	GetPrivateProfileStringW(L"compound", L"offsets_mm", def.OffsetsText().c_str(), b, 512, f);
	{
		std::wstring e;
		if (!AciCompParams::ParseOffsets(b, c.offsets, &e)) { err(std::wstring(L"ERROR in ini [compound]: offsets_mm=") + b + L": " + e + L" - " + def.OffsetsText() + L" used"); c.offsets = def.offsets; }
	}
	struct K { const wchar_t* k; double def, lo, hi; double* dst; };
	const K ks[4] = { { L"offsets_freq_hz", def.offsetsFreqHz, 1e6, 30e6, &c.offsetsFreqHz },
	                  { L"level_a0_db", def.a0, -10, 10, &c.a0 },
	                  { L"level_a1_db_per_mm", def.a1, -1, 1, &c.a1 },
	                  { L"cycle_timeout_s", def.cycleTimeoutS, 0.05, 5, &c.cycleTimeoutS } };
	for (const K& k : ks)
	{
		GetPrivateProfileStringW(L"compound", k.k, L"", b, 512, f);
		wchar_t* e = nullptr;
		const double v = b[0] ? wcstod(b, &e) : k.def;
		if (b[0] && (!e || *e != 0 || !(v >= k.lo && v <= k.hi)))
		{
			wchar_t m[200]; swprintf_s(m, L"ERROR in ini [compound]: %s=%s must be %g..%g - %g used", k.k, b, k.lo, k.hi, k.def);
			err(m); *k.dst = k.def;
		}
		else *k.dst = v;
	}
	// 24.12 (TASK_artus_studio_tracking_latency.md, 2.3): an ini made before 24.12 is changed once to Steady: preset=steady, gate_max=0,
	// motion_comp=0 (the values before are written to the log); marker key migrated_steady_20261224=1
	{
		wchar_t mk[16] = L"";
		GetPrivateProfileStringW(L"compound", L"migrated_steady_20261224", L"", mk, 16, f);
		if (!mk[0])
		{
			wchar_t op[512] = L"", og[64] = L"", om[64] = L"";
			GetPrivateProfileStringW(L"compound", L"preset", L"(missing)", op, 512, f);
			GetPrivateProfileStringW(L"compound", L"gate_max", L"(missing)", og, 64, f);
			GetPrivateProfileStringW(L"compound", L"motion_comp", L"(missing)", om, 64, f);
			ScIni::Put(L"compound", L"preset", L"steady");
			ScIni::Put(L"compound", L"gate_max", L"0");
			ScIni::Put(L"compound", L"motion_comp", L"0");
			ScIni::Put(L"compound", L"migrated_steady_20261224", L"1");
			const bool ok = ScIni::FlushSync(3000);
			ScLog(L"[COMPOUND] [%s] ini [compound] changed to the Steady defaults (TASK_artus_studio_tracking_latency.md): preset %s -> steady, gate_max %s -> 0, "
				L"motion_comp %s -> 0%s", why, op, og, om, ok ? L"" : L" (WRITE NOT CONFIRMED in 3 s)");
		}
	}
	// 21.12 motion gate (TASK_artus_studio_compound_motion_gate.md): keys missing in an older [compound] -> written with the defaults
	{
		ScIni::PutDefault(L"compound", L"motion_gate", L"1");
		ScIni::PutDefault(L"compound", L"gate_block_mm", L"2");
		ScIni::PutDefault(L"compound", L"gate_c_hi", L"0.90");
		ScIni::PutDefault(L"compound", L"gate_c_lo", L"0.60");
		ScIni::PutDefault(L"compound", L"gate_release_cycles", L"3");
		ScIni::PutDefault(L"compound", L"gate_snr_db", L"16");
		ScIni::PutDefault(L"compound", L"show_motion", L"0");
		ScIni::PutDefault(L"compound", L"gate_fill", L"1");          // 22.12 TASK_artus_studio_compound_gate_fill.md
		ScIni::PutDefault(L"compound", L"gate_fill_mm", L"4");
		ScIni::PutDefault(L"compound", L"gate_edge_mm", L"2");
		auto flag = [&](const wchar_t* key, bool def, bool& dst)
		{
			GetPrivateProfileStringW(L"compound", key, def ? L"1" : L"0", b, 512, f);
			if (wcscmp(b, L"0") && wcscmp(b, L"1")) { err(std::wstring(L"ERROR in ini [compound]: ") + key + L"=" + b + L" (0 | 1) - " + (def ? L"1" : L"0") + L" used"); dst = def; }
			else dst = b[0] == L'1';
		};
		flag(L"motion_gate", def.gate, c.gate);
		flag(L"show_motion", def.showMotion, c.showMotion);
		flag(L"gate_fill", def.gateFill, c.gateFill);
		const K gk[7] = { { L"gate_block_mm", def.gateBlockMm, 0.5, 10, &c.gateBlockMm },
		                  { L"gate_c_hi", def.gateCHi, 0.05, 1, &c.gateCHi },
		                  { L"gate_c_lo", def.gateCLo, -1, 0.99, &c.gateCLo },
		                  { L"gate_release_cycles", def.gateReleaseCycles, 0.1, 50, &c.gateReleaseCycles },
		                  { L"gate_snr_db", def.gateSnrDb, 0, 40, &c.gateSnrDb },
		                  { L"gate_fill_mm", def.gateFillMm, 0.5, 20, &c.gateFillMm },
		                  { L"gate_edge_mm", def.gateEdgeMm, 0, 10, &c.gateEdgeMm } };
		for (const K& k : gk)
		{
			GetPrivateProfileStringW(L"compound", k.k, L"", b, 512, f);
			wchar_t* e = nullptr;
			const double v = b[0] ? wcstod(b, &e) : k.def;
			if (b[0] && (!e || *e != 0 || !(v >= k.lo && v <= k.hi)))
			{
				wchar_t m[200]; swprintf_s(m, L"ERROR in ini [compound]: %s=%s must be %g..%g - %g used", k.k, b, k.lo, k.hi, k.def);
				err(m); *k.dst = k.def;
			}
			else *k.dst = v;
		}
		if (!(c.gateCHi - c.gateCLo >= 0.01))
		{
			wchar_t m[200]; swprintf_s(m, L"ERROR in ini [compound]: gate_c_lo=%g must be below gate_c_hi=%g by 0.01 or more - %g / %g used", c.gateCLo, c.gateCHi, def.gateCHi, def.gateCLo);
			err(m); c.gateCHi = def.gateCHi; c.gateCLo = def.gateCLo;
		}
	}
	// 22.12b compound rules (TASK_artus_studio_compound_rules.md): ini defaults pyramid_db / center / 1.0 (missing keys written)
	{
		ScIni::PutDefault(L"compound", L"rule", L"pyramid_db");
		ScIni::PutDefault(L"compound", L"gate_target", L"center");
		ScIni::PutDefault(L"compound", L"gate_max", L"0");     // 24.12: Steady
		GetPrivateProfileStringW(L"compound", L"rule", L"pyramid_db", b, 512, f);
		const int r = AciCompRuleFromName(b);
		if (r < 0) err(std::wstring(L"ERROR in ini [compound]: rule=") + b + L" (mean | sdk_pyramid | pyramid_db) - pyramid_db used");
		c.rule = r < 0 ? ACI_RULE_PYRAMID_DB : r;
		GetPrivateProfileStringW(L"compound", L"gate_target", L"center", b, 512, f);
		const int t = AciCompTargetFromName(b);
		if (t < 0) err(std::wstring(L"ERROR in ini [compound]: gate_target=") + b + L" (center | newest) - center used");
		c.gateTarget = t < 0 ? ACI_GT_CENTER : t;
		GetPrivateProfileStringW(L"compound", L"gate_max", L"0", b, 512, f);
		wchar_t* e = nullptr;
		const double v = b[0] ? wcstod(b, &e) : 0.0;
		if (b[0] && (!e || *e != 0 || !(v >= 0 && v <= 1)))
		{
			wchar_t m[200]; swprintf_s(m, L"ERROR in ini [compound]: gate_max=%s must be 0..1 - 0 used", b);
			err(m); c.gateMax = 0.0;
		}
		else c.gateMax = v;
	}
	// 22.12d (TASK_artus_studio_compound_panel.md): motion compensation, Compound tab sliders, presets (missing keys written)
	std::wstring preset = L"steady", user[2];     // 24.12
	{
		ScIni::PutDefault(L"compound", L"motion_comp", kMcIniDefault);
		ScIni::PutDefault(L"compound", L"mc_search_mm", L"10");
		ScIni::PutDefault(L"compound", L"mc_min_corr_track", L"0.45");     // 23.12 (mc_min_corr is not read)
		ScIni::PutDefault(L"compound", L"mc_min_corr_full", L"0.60");
		ScIni::PutDefault(L"compound", L"mc_refine", L"1");
		ScIni::PutDefault(L"compound", L"gate_sensitivity", L"50");
		ScIni::PutDefault(L"compound", L"pyr_smoothing", L"0.20");
		ScIni::PutDefault(L"compound", L"pyr_edges", L"1.0");
		ScIni::PutDefault(L"compound", L"pyr_reflectors", L"1.0");
		ScIni::PutDefault(L"compound", L"pyr_detail", L"1.0");
		ScIni::PutDefault(L"compound", L"preset", L"steady");     // 24.12
		ScIni::PutDefault(L"compound", L"mc_axial_avg", L"3");    // 24.12
		ScIni::PutDefault(L"compound", L"contact_on_db", L"12");      // 24.12c (TASK_artus_studio_tracking_contact.md)
		ScIni::PutDefault(L"compound", L"contact_off_db", L"8");
		ScIni::PutDefault(L"compound", L"contact_min_lines", L"0.3");
		ScIni::PutDefault(L"compound", L"mc_enter_count", L"4");
		ScIni::PutDefault(L"compound", L"preset_user1", L"");
		ScIni::PutDefault(L"compound", L"preset_user2", L"");
		auto flag = [&](const wchar_t* key, const wchar_t* def, bool& dst)
		{
			GetPrivateProfileStringW(L"compound", key, def, b, 512, f);
			if (wcscmp(b, L"0") && wcscmp(b, L"1")) { err(std::wstring(L"ERROR in ini [compound]: ") + key + L"=" + b + L" (0 | 1) - " + def + L" used"); dst = def[0] == L'1'; }
			else dst = b[0] == L'1';
		};
		flag(L"motion_comp", kMcIniDefault, c.motionComp);
		flag(L"mc_refine", L"1", c.mcRefine);
		const K mk[8] = { { L"mc_search_mm", 10.0, 1, 30, &c.mcSearchMm },
		                  { L"mc_min_corr_track", 0.45, 0, 1, &c.mcMinCorrTrack },
		                  { L"mc_min_corr_full", 0.60, 0, 1, &c.mcMinCorrFull },
		                  { L"gate_sensitivity", 50.0, 0, 100, &c.gateSens },
		                  { L"pyr_smoothing", 0.20, 0, 1, &c.pyrSpeckle },
		                  { L"pyr_edges", 1.0, 0, 1, &c.pyrEdge },
		                  { L"pyr_reflectors", 1.0, 0, 1, &c.pyrSelect },
		                  { L"pyr_detail", 1.0, 0, 1.5, &c.pyrDetail } };
		for (const K& k : mk)
		{
			GetPrivateProfileStringW(L"compound", k.k, L"", b, 512, f);
			wchar_t* e = nullptr;
			const double v = b[0] ? wcstod(b, &e) : k.def;
			if (b[0] && (!e || *e != 0 || !(v >= k.lo && v <= k.hi)))
			{
				wchar_t m[200]; swprintf_s(m, L"ERROR in ini [compound]: %s=%s must be %g..%g - %g used", k.k, b, k.lo, k.hi, k.def);
				err(m); *k.dst = k.def;
			}
			else *k.dst = v;
		}
		{	// 24.12 (TASK_artus_studio_tracking_latency.md, 4.2): mc_axial_avg 1..8
			GetPrivateProfileStringW(L"compound", L"mc_axial_avg", L"3", b, 512, f);
			wchar_t* e = nullptr;
			const long v = wcstol(b, &e, 10);
			if (!b[0] || !e || *e != 0 || v < 1 || v > 8) { err(std::wstring(L"ERROR in ini [compound]: mc_axial_avg=") + b + L" must be 1..8 - 3 used"); c.mcAxialAvg = 3; }
			else c.mcAxialAvg = (int)v;
		}
		{	// 24.12c (TASK_artus_studio_tracking_contact.md, 2.5): contact and entry of the tracking
			const K ck[3] = { { L"contact_on_db", 12.0, -20, 60, &c.contactOnDb },
			                  { L"contact_off_db", 8.0, -20, 60, &c.contactOffDb },
			                  { L"contact_min_lines", 0.3, 0, 1, &c.contactMinLines } };
			for (const K& k : ck)
			{
				GetPrivateProfileStringW(L"compound", k.k, L"", b, 512, f);
				wchar_t* e = nullptr;
				const double v = b[0] ? wcstod(b, &e) : k.def;
				if (b[0] && (!e || *e != 0 || !(v >= k.lo && v <= k.hi)))
				{
					wchar_t m[200]; swprintf_s(m, L"ERROR in ini [compound]: %s=%s must be %g..%g - %g used", k.k, b, k.lo, k.hi, k.def);
					err(m); *k.dst = k.def;
				}
				else *k.dst = v;
			}
			if (c.contactOffDb > c.contactOnDb)
			{
				wchar_t m[200]; swprintf_s(m, L"ERROR in ini [compound]: contact_off_db=%g is above contact_on_db=%g - 8 and 12 used", c.contactOffDb, c.contactOnDb);
				err(m); c.contactOnDb = 12.0; c.contactOffDb = 8.0;
			}
			GetPrivateProfileStringW(L"compound", L"mc_enter_count", L"4", b, 512, f);
			wchar_t* e = nullptr;
			const long v = wcstol(b, &e, 10);
			if (!b[0] || !e || *e != 0 || v < 1 || v > 20) { err(std::wstring(L"ERROR in ini [compound]: mc_enter_count=") + b + L" must be 1..20 - 4 used"); c.mcEnterCount = 4; }
			else c.mcEnterCount = (int)v;
		}
		GetPrivateProfileStringW(L"compound", L"preset", L"steady", b, 512, f);
		if (CScCompPage::PresetFromName(b) < 0) err(std::wstring(L"ERROR in ini [compound]: preset=") + b + L" (steady | smooth | tracking | sdk_pyramid | sdk_original | user1 | user2; sharp = steady) - steady used");
		else preset = CScCompPage::PresetName(CScCompPage::PresetFromName(b));
		for (int u = 0; u < 2; u++)
		{
			const wchar_t* key = u ? L"preset_user2" : L"preset_user1";
			std::vector<wchar_t> big(4096, 0);
			GetPrivateProfileStringW(L"compound", key, L"", big.data(), (DWORD)big.size(), f);
			user[u] = big.data();
			std::wstring pe; AciCompParams t = c;
			if (!user[u].empty() && !CScCompPage::PresetApply(CScCompPage::PRESET_USER1 + u, user[u], t, &pe))
				err(std::wstring(L"ERROR in ini [compound]: ") + key + L": " + pe + L" - the button will report it");
		}
	}
	m_comp_preset = preset; m_comp_user[0] = user[0]; m_comp_user[1] = user[1];
	m_comp = c;
	if (res.empty() && m_comp != old && wcscmp(why, L"startup") != 0) res = L"changed: " + ScCompParamStr();
	if (res.empty() && m_comp.showMotion != old.showMotion && wcscmp(why, L"startup") != 0) res = std::wstring(L"changed: show_motion ") + (m_comp.showMotion ? L"1" : L"0");
	ScLog(L"[COMPOUND] [%s] ini [compound]: %s%s%s", why, ScCompParamStr().c_str(), res.empty() ? L"" : L"; ", res.c_str());
	return res;
}

void CsampleDlg::ScCompSaveIni()
{
	ScIni::Put(L"compound", L"enabled", m_comp.enabled ? L"1" : L"0");
	ScIni::Put(L"compound", L"geometry", AciCompGeomName(m_comp.geom));
	ScIni::Put(L"compound", L"rule", AciCompRuleName(m_comp.rule));                 // 22.12b
	ScIni::Put(L"compound", L"gate_target", AciCompTargetName(m_comp.gateTarget));
	// 22.12d Compound tab (TASK_artus_studio_compound_panel.md): motion compensation, sliders, show motion, preset
	ScIni::Put(L"compound", L"motion_comp", m_comp.motionComp ? L"1" : L"0");
	ScIni::Put(L"compound", L"show_motion", m_comp.showMotion ? L"1" : L"0");
	ScIni::PutD(L"compound", L"gate_max", m_comp.gateMax, L"%g");
	ScIni::PutD(L"compound", L"gate_sensitivity", m_comp.gateSens, L"%g");
	ScIni::PutD(L"compound", L"gate_release_cycles", m_comp.gateReleaseCycles, L"%g");
	ScIni::PutD(L"compound", L"pyr_smoothing", m_comp.pyrSpeckle, L"%g");
	ScIni::PutD(L"compound", L"pyr_edges", m_comp.pyrEdge, L"%g");
	ScIni::PutD(L"compound", L"pyr_reflectors", m_comp.pyrSelect, L"%g");
	ScIni::PutD(L"compound", L"pyr_detail", m_comp.pyrDetail, L"%g");
	ScIni::Put(L"compound", L"preset", m_comp_preset.c_str());
}

std::wstring CsampleDlg::ScCompParamStr()
{
	wchar_t b[900];
	wchar_t fe[120];     // 22.12 gate_fill / gate_edge_mm
	if (m_comp.gateFill) swprintf_s(fe, L", fill %g mm", m_comp.gateFillMm); else wcscpy_s(fe, L", fill off");
	{ const size_t n = wcslen(fe); if (m_comp.gateEdgeMm > 0) swprintf_s(fe + n, 120 - n, L", edge %g mm", m_comp.gateEdgeMm); else wcscat_s(fe, L", edge off"); }
	swprintf_s(b, L"%s, %s, offsets %s mm at %g MHz, level %+.3f %+.5f*z dB, cycle_timeout %.2f s; motion gate %s (block %g mm, c %.2f..%.2f, release %g cycles, snr %g dB%s)%s; "
		L"rule %s, motion target %s, gate max %g",
		m_comp.enabled ? L"ON" : L"off", AciCompGeomTitle(m_comp.geom),
		m_comp.OffsetsText().c_str(), m_comp.offsetsFreqHz / 1e6, m_comp.a0, m_comp.a1, m_comp.cycleTimeoutS,
		m_comp.gate ? L"ON" : L"off", m_comp.gateBlockMm, m_comp.gateCLo, m_comp.gateCHi, m_comp.gateReleaseCycles, m_comp.gateSnrDb, fe,
		m_comp.showMotion ? L", show_motion 1" : L"",
		AciCompRuleTitle(m_comp.rule), AciCompTargetTitle(m_comp.gateTarget), m_comp.gateMax);
	// 22.12d (TASK_artus_studio_compound_panel.md): motion compensation, Compound tab sliders, preset
	wchar_t d[600];
	swprintf_s(d, L"; motion comp %s (search %g mm, min corr track %g / full %g, refine %s, axial average %d samples, contact on %g / off %g dB, min lines %g, enter after %d), "
		L"sensitivity %g (c shift %+.2f), pyramid smoothing %g, edges %g, reflectors %g, detail %g; preset %s%s",
		m_comp.motionComp ? L"ON" : L"off", m_comp.mcSearchMm, m_comp.mcMinCorrTrack, m_comp.mcMinCorrFull, m_comp.mcRefine ? L"on" : L"off", m_comp.mcAxialAvg,
		m_comp.contactOnDb, m_comp.contactOffDb, m_comp.contactMinLines, m_comp.mcEnterCount, m_comp.gateSens, m_comp.SensShift(),
		m_comp.pyrSpeckle, m_comp.pyrEdge, m_comp.pyrSelect, m_comp.pyrDetail, m_comp_preset.c_str(), ScCompPresetModified() ? L" (changed since)" : L"");
	return std::wstring(b) + d;
}

void CsampleDlg::ScCompApply(const wchar_t* why, const wchar_t* msg, bool beep)
{
	m_own.SetCompound(m_comp);
	ScCompPageSync();                                               // 22.12d: Compound tab (the controls moved there from the ACI tab)
	ScCompSaveIni();
	{ const std::string cj = ScCompJson(); std::lock_guard<std::mutex> g(m_aci_meta_lock); m_comp_meta_json = cj; }
	ScLog(L"[COMPOUND] [%s] %s%s%s", why, ScCompParamStr().c_str(), msg ? L"; message: " : L"", msg ? msg : L"");
	if (msg)
	{
		SetWindowText(ScStudioTitle(msg));
		m_sc_title_hold = GetTickCount64() + 5000;
		ScMsgLine(msg, wcsstr(msg, L"ERROR") ? SC_MSG_ERROR : SC_MSG_INFO);     // 24.12c
		if (beep) MessageBeep(MB_OK);
	}
	m_aci_page.SetStatus(ScAciStatusText(false));
}

// "Compound: 3 angles (-10, 0, +10), Corrected, offsets 10 MHz, level on, 1.4 ms" or a warning
std::wstring CsampleDlg::ScCompStatusLine(const AciCompStatus& s)
{
	const bool recent = s.steerAgoS >= 0 && s.steerAgoS < 1.5;
	if (!s.enabled)
		return recent ? L"Compound subframes ignored (ACI compound off): 0 deg frames only" : L"Compound: off (Compound tab or ini [compound] enabled=0)";
	if (!s.active)
		return std::wstring(L"Compound: on, ") + AciCompGeomTitle(m_comp.geom) + L" - no steered subframes (scan type is not Compound, or no frames)";
	if (!s.problem.empty()) return L"Compound: ERROR - " + s.problem;
	if (s.angles.empty()) return L"Compound: collecting the set of angles (one full cycle of subframes)...";
	std::wstring a;
	bool zero = false;
	for (size_t i = 0; i < s.angles.size(); i++) { wchar_t b[24]; swprintf_s(b, s.angles[i] == 0 ? L"%s0" : L"%s%+g", i ? L", " : L"", s.angles[i]); a += b; if (s.angles[i] == 0) zero = true; }
	if (!zero) return L"Compound: no 0 deg subframe in the set (" + a + L") - subframes shown one by one, no compound";
	wchar_t b[400];
	if (m_comp.geom == ACI_COMP_NAIVE)
		swprintf_s(b, L"Compound: %d angles (%s), Naive (z = r, no offsets, no level), %.1f ms", (int)s.angles.size(), a.c_str(), s.msAvg);
	else if (!s.note.empty())
		swprintf_s(b, L"Compound: %d angles (%s), Corrected, %s (d = 0, level off), %.1f ms", (int)s.angles.size(), a.c_str(), s.note.c_str(), s.msAvg);
	else
		swprintf_s(b, L"Compound: %d angles (%s), Corrected, offsets %g MHz, level %s, %.1f ms", (int)s.angles.size(), a.c_str(), m_comp.offsetsFreqHz / 1e6, s.levelOn ? L"on" : L"off", s.msAvg);
	// 25.12 (TASK_artus_studio_noise.md, item 5): "Subframe rate 90/s: tracking uses every second set" first, so it is seen
	return (s.mcSetNote.empty() ? std::wstring() : s.mcSetNote + L"; ") + std::wstring(b) + L"; " + ScCompGateStr(s) + L"; " + ScCompRuleStr(s);
}

// 22.12b (TASK_artus_studio_compound_rules.md): Ctrl+F3 - next rule; banner on the image, message in the title, beep, ini saved
void CsampleDlg::ScCompCycleRule(const wchar_t* why)
{
	m_comp.rule = (m_comp.rule + 1) % ACI_RULE_COUNT;
	ScBanner(m_comp.rule == ACI_RULE_MEAN ? L"COMPOUND MEAN" : m_comp.rule == ACI_RULE_SDK_PYRAMID ? L"COMPOUND SDK PYRAMID" : L"COMPOUND PYRAMID DB");     // 24.12c: overlay mode only
	std::wstring m = std::wstring(why) + L": compound rule " + AciCompRuleTitle(m_comp.rule);
	if (m_comp.rule == ACI_RULE_MEAN) m += L" (mean of the intensities, as before)";
	else if (m_comp.rule == ACI_RULE_SDK_PYRAMID) m += L" (gray pyramid as the Usgfw2 SDK, own motion detector)";
	else m += std::wstring(L" (pyramid of u, motion ") + AciCompTargetTitle(m_comp.gateTarget) + L")";
	if (!m_comp.enabled) m += L" - compound is off (Compound tab)";
	else if (!m_aci_on) m += L" - takes effect in the ACI chain (F2), which is off now";
	ScCompApply(why, m.c_str());
}

// 22.12b (TASK_artus_studio_compound_rules.md): "rule Pyramid dB, motion Center, gate max 1, rule 18.3 ms" (+ note)
std::wstring CsampleDlg::ScCompRuleStr(const AciCompStatus& s)
{
	wchar_t b[400];
	if (m_comp.rule == ACI_RULE_SDK_PYRAMID)
		swprintf_s(b, L"rule SDK pyramid (own SDK motion detector: motion %.0f %%), rule %.1f ms", 100.0 * s.sdkGateMean, s.ruleMsAvg);
	else
		swprintf_s(b, L"rule %s, motion %s%s, gate max %g, rule %.1f ms", AciCompRuleTitle(m_comp.rule), AciCompTargetTitle(m_comp.gateTarget),
			m_comp.gateTarget == ACI_GT_CENTER && s.ruleUsed >= 0 && !s.centerUsed && m_comp.gate ? L" (gate not active yet)" : L"", m_comp.gateMax, s.ruleMsAvg);
	std::wstring r = b;
	if (!s.ruleNote.empty()) r += L", " + s.ruleNote;
	return r;
}

// 21.12 (TASK_artus_studio_compound_motion_gate.md): "gate on: motion 23 % (5 s), 0.9 ms" / "gate off" / "gate on: no noise profile ..."
std::wstring CsampleDlg::ScCompGateStr(const AciCompStatus& s)
{
	if (!m_comp.gate) return L"motion gate off";
	wchar_t b[300];
	swprintf_s(b, L"motion gate on: motion %.0f %% (mean m, 5 s), %.1f ms%s%s", 100.0 * s.gateMean5s, s.gateMsAvg,
		s.gateNoise ? L"" : L", NO noise profile (no noise mask)", m_comp.showMotion ? L", show_motion" : L"");
	return b;
}

// block compound for header.json: settings, angles of the last set, applied (true / false and the reason)
std::string CsampleDlg::ScCompJson()
{
	const AciCompStatus s = m_own.GetCompStatus(0);
	char b[1536];      // 21.12: motion_gate block with its rule
	std::string j = "{";
	sprintf_s(b, "\"enabled\": %s, \"geometry\": \"%s\", \"angles_deg\": [", m_comp.enabled ? "true" : "false", ScUtf8(AciCompGeomName(m_comp.geom)).c_str());
	j += b;
	for (size_t i = 0; i < s.angles.size(); i++) { sprintf_s(b, "%s%g", i ? ", " : "", s.angles[i]); j += b; }
	j += "], \"offsets_mm\": {";
	for (size_t i = 0; i < m_comp.offsets.size(); i++) { sprintf_s(b, "%s\"%g\": %g", i ? ", " : "", m_comp.offsets[i].first, m_comp.offsets[i].second); j += b; }
	sprintf_s(b, "}, \"offsets_freq_hz\": %.0f, \"level_a0_db\": %g, \"level_a1_db_per_mm\": %g, \"cycle_timeout_s\": %g, \"frequency_hz\": %.0f, ",
		m_comp.offsetsFreqHz, m_comp.a0, m_comp.a1, m_comp.cycleTimeoutS, s.freqHz);
	j += b;
	bool zero = false; for (double a : s.angles) if (a == 0) zero = true;
	const bool applied = s.enabled && s.active && m_aci_on && zero && s.outputs > 0 && s.problem.empty();
	std::wstring why;
	if (applied) why = m_comp.geom == ACI_COMP_NAIVE ? L"naive geometry (A/B): z = r, no offsets, no level correction"
		: (s.note.empty() ? L"corrected: offsets and level correction applied" : L"corrected without offsets and level correction: " + s.note);
	else if (!s.enabled) why = (s.steerAgoS >= 0 && s.steerAgoS < 1.5) ? L"compound off: steered subframes ignored, 0 deg only" : L"compound off";
	else if (!m_aci_on) why = L"ACI chain off";
	else if (!s.active) why = L"no steered subframes (scan type is not Compound)";
	else if (!s.problem.empty()) why = L"error: " + s.problem;
	else if (s.angles.empty()) why = L"set of angles not complete yet";
	else if (!zero) why = L"no 0 deg subframe in the set";
	else why = L"no compound output yet";
	sprintf_s(b, "\"applied\": %s, \"applied_reason\": ", applied ? "true" : "false");
	j += b + ScJsonStr(why);
	sprintf_s(b, ", \"level_correction\": %s, \"offsets_applied\": %s, \"outputs\": %lld, \"subframes_ignored\": %lld, \"subframes_in\": %lld, \"outputs_skipped\": %lld, \"subframes_lost\": %lld, \"set_resets\": %lld",
		applied && s.levelOn ? "true" : "false", applied && s.offsetsOn ? "true" : "false", s.outputs, s.ignored, s.subIn, s.outSkipped, s.subLost, s.resets);     // 22.12e
	j += b;
	// 24.12 (TASK_artus_studio_tracking_latency.md, section 3): latency of the last 5 s, axial average of the compensation
	sprintf_s(b, ", \"mc_axial_avg\": %d, \"axial_avg_used\": %d, \"output_rows\": %d, \"latency\": {\"frames\": %lld,\"input_to_screen_ms\": %.1f, \"input_to_screen_p95_ms\": %.1f, \"input_to_screen_max_ms\": %.1f, "
		"\"picture_age_before_update_ms\": %.1f, \"picture_age_p95_ms\": %.1f, \"queue_ms\": %.1f, \"compute_ms\": %.1f, \"wait_ms\": %.1f, \"draw_ms\": %.1f, "
		"\"rule\": \"input = time of the newest subframe in SampleCB; latency = time on screen (after SetDIBitsToDevice) - input; age = time of the next screen update - input of the picture shown\"}",
		m_comp.mcAxialAvg, s.axialAvg, s.outRows, s.latN, s.latMsAvg, s.latMsP95, s.latMsMax, s.ageMsAvg, s.ageMsP95, s.latQueueMs, s.latCompMs, s.latWaitMs, s.latDrawMs);
	j += b;
	// 21.12 motion gate (TASK_artus_studio_compound_motion_gate.md)
	// 22.12 (TASK_artus_studio_compound_gate_fill.md): fill, fill_mm, edge_mm and the rule
	sprintf_s(b, ", \"motion_gate\": {\"on\": %s, \"active\": %s, \"block_mm\": %g, \"c_hi\": %g, \"c_lo\": %g, \"release_cycles\": %g, \"snr_db\": %g, \"fill\": %s, \"fill_mm\": %g, \"edge_mm\": %g, \"show_motion\": %s, "
		"\"noise_profile\": %s, \"motion_mean_5s\": %.4f, \"motion_last\": %.4f, \"noise_blocks\": %d, \"blocks\": %d, "
		"\"rule\": \"P_out = (1 - m) P_compound + m P_newest; m = clip((c_hi - c) / (c_hi - c_lo), 0, 1), c - correlation of L = 10 lg(P + 1) of the subframe and the previous one of its angle in blocks; "
		"blocks below noise + snr_db: fill ? sum(w m) / sum(w) over the other blocks within 2 fill_mm (Gaussian fill_mm; none - median) : m = 0; Gaussian sigma block_mm; attack at once, release release_cycles cycles; "
		"P_newest: newest subframe covering the pixel, blended to the next one over edge_mm at its coverage edge\"}",
		m_comp.gate ? "true" : "false", applied && m_comp.gate && s.gateActive ? "true" : "false", m_comp.gateBlockMm, m_comp.gateCHi, m_comp.gateCLo, m_comp.gateReleaseCycles, m_comp.gateSnrDb,
		m_comp.gateFill ? "true" : "false", m_comp.gateFillMm, m_comp.gateEdgeMm,
		m_comp.showMotion ? "true" : "false", s.gateNoise ? "true" : "false", s.gateMean5s, s.gateMeanLast, s.gateNoiseBlocks, s.gateBlocks);
	j += b;
	// 22.12b (TASK_artus_studio_compound_rules.md): rule, gate_target, gate_max
	sprintf_s(b, ", \"rule\": \"%s\", \"gate_target\": \"%s\", \"gate_max\": %g, \"rule_ms\": %.2f, \"center_used\": %s",
		ScUtf8(AciCompRuleName(m_comp.rule)).c_str(), ScUtf8(AciCompTargetName(m_comp.gateTarget)).c_str(), m_comp.gateMax, s.ruleMsAvg,
		applied && s.centerUsed ? "true" : "false");
	j += b;
	if (!s.ruleNote.empty()) j += ", \"rule_note\": " + ScJsonStr(s.ruleNote);
	// 22.12d (TASK_artus_studio_compound_panel.md): motion compensation and the Compound tab settings; state of the last output
	sprintf_s(b, ", \"motion_comp\": %s, \"mc_search_mm\": %g, \"mc_min_corr_track\": %g, \"mc_min_corr_full\": %g, \"mc_refine\": %s, \"gate_sensitivity\": %g, \"gate_c_shift\": %g, "
		"\"pyr_smoothing\": %g, \"pyr_edges\": %g, \"pyr_reflectors\": %g, \"pyr_detail\": %g, \"preset\": \"%s\", \"preset_changed\": %s, "
		"\"mc_active\": %s, \"mc_corr\": %.4f, \"mc_speed_mm_s\": %.3f, \"mc_dx_mm\": %.4f, \"mc_dz_mm\": %.4f, \"mc_mean_m\": %.4f, \"mc_ms\": %.2f, \"cycle_ms\": %.2f, \"hold_zero\": %s",
		m_comp.motionComp ? "true" : "false", m_comp.mcSearchMm, m_comp.mcMinCorrTrack, m_comp.mcMinCorrFull, m_comp.mcRefine ? "true" : "false", m_comp.gateSens, m_comp.SensShift(),
		m_comp.pyrSpeckle, m_comp.pyrEdge, m_comp.pyrSelect, m_comp.pyrDetail, ScUtf8(m_comp_preset).c_str(), ScCompPresetModified() ? "true" : "false",
		applied && s.mcActive ? "true" : "false", s.mcCorr, s.mcSpeedMmS, s.mcDxMm, s.mcDzMm, s.mcMean, s.mcMsAvg, s.cycleMs, s.holdZero ? "true" : "false");
	j += b;
	// 23.12 (TASK_artus_studio_tracking_fast.md): tracking state of the last output, start depth of the RF window
	sprintf_s(b, ", \"mc_step\": %d, \"mc_search_mode\": \"%s\", \"mc_accepted\": %s, \"start_depth_mm\": %.3f",
		s.mcStep, s.mcMode == 1 ? "tracking" : (s.mcMode == 2 ? "full" : "none"), s.mcAccepted ? "true" : "false", s.z0Mm);
	j += b;
	// 24.12c (TASK_artus_studio_tracking_contact.md): contact, lateral observability, entry
	sprintf_s(b, ", \"contact\": {\"text\": \"Contact: %d of 16 lines (median SNR %.0f dB)\", \"lines\": %d, \"of\": 16, \"median_snr_db\": %.1f, \"measured\": %s, \"noise_profile\": %s, \"ok\": %s, "
		"\"contact_on_db\": %g, \"contact_off_db\": %g, \"contact_min_lines\": %g, \"rule\": \"16 lines, 28 points at 6..20 mm (mean of 0.25 mm of P), SNR = 10 lg P - noise profile, median per line; "
		"line in contact above contact_on_db, out below contact_off_db; lines in contact < contact_min_lines * 16 - no tracking, Steady\"}, "
		"\"mc_lateral_observable\": %s, \"mc_kx\": %.4f, \"mc_kz\": %.4f, \"mc_run\": %d, \"mc_enter_count\": %d, \"mc_engaged\": %s",
		s.contactLines, s.contactMedDb, s.contactLines, s.contactMedDb, s.contactMeasured ? "true" : "false", s.contactProfile ? "true" : "false", s.contactOk ? "true" : "false",
		m_comp.contactOnDb, m_comp.contactOffDb, m_comp.contactMinLines,
		s.mcLatObs ? "true" : "false", s.mcKx, s.mcKz, s.mcRun, m_comp.mcEnterCount, s.mcEngaged ? "true" : "false");
	j += b;
	j += "}";
	return j;
}

// =================================================================================================
// 22.12d (C:\rx\tasks\running\TASK_artus_studio_compound_panel.md, section 3): tab "Compound" (ScCompPage.cpp).
// Presets: 22.12e - every built-in preset sets all settings of the tab (CScCompPage::PresetApply); User 1 / User 2 = all settings of the tab except the
// Compound checkbox (ini [compound] preset_user1 / preset_user2, CScCompPage::PresetText). Every action: title message + beep
// (ScCompApply / ScCompMsg); sliders: no message while moving, one message + beep when released.
// =================================================================================================
bool CsampleDlg::ScCompPresetModified()
{
	const int k = CScCompPage::PresetFromName(m_comp_preset.c_str());
	if (k < 0) return false;
	const std::wstring ut = k >= CScCompPage::PRESET_USER1 ? m_comp_user[k - CScCompPage::PRESET_USER1] : std::wstring();
	return !CScCompPage::PresetMatches(k, ut, m_comp);
}

void CsampleDlg::ScCompPageSync()
{
	if (!m_comp_page.GetSafeHwnd()) return;
	const int k = CScCompPage::PresetFromName(m_comp_preset.c_str());
	m_comp_page.SetValues(m_comp, k >= 0 ? CScCompPage::PresetTitle(k) : L"-", ScCompPresetModified());
}

void CsampleDlg::ScCompMsg(const wchar_t* why, const std::wstring& msg, UINT beep)
{
	ScLog(L"[COMPOUND] [%s] message: %s", why, msg.c_str());
	SetWindowText(ScStudioTitle(msg.c_str()));
	m_sc_title_hold = GetTickCount64() + 5000;
	ScMsgLine(msg, beep == MB_ICONHAND ? SC_MSG_ERROR : beep == MB_ICONEXCLAMATION ? SC_MSG_WARN : SC_MSG_INFO);     // 24.12c
	MessageBeep(beep);
}

void CsampleDlg::ScCompPageMsg(WPARAM w, LPARAM l)
{
	auto where = [&]() -> std::wstring
	{
		if (!m_comp.enabled) return L" - compound is off (Compound checkbox)";
		if (!m_aci_on) return L" - takes effect in the ACI chain (F2), which is off now";
		return L"";
	};
	switch (w)
	{
	case 14:    // preset button (lParam CScCompPage::PRESET_*)
	{
		const int k = (int)l;
		if (k < 0 || k >= CScCompPage::PRESET_COUNT) return;
		const bool user = k >= CScCompPage::PRESET_USER1;
		const std::wstring ut = user ? m_comp_user[k - CScCompPage::PRESET_USER1] : std::wstring();
		AciCompParams p = m_comp; std::wstring e;
		if (!CScCompPage::PresetApply(k, ut, p, &e))
		{
			std::wstring m = std::wstring(CScCompPage::PresetTitle(k)) + (e == L"empty"
				? L" is empty: press Save next to it to store the current settings - nothing changed"
				: L" not applied: ERROR in ini [compound] " + std::wstring(k == CScCompPage::PRESET_USER1 ? L"preset_user1" : L"preset_user2") + L": " + e + L" - nothing changed");
			ScCompMsg(L"Preset", m, MB_ICONEXCLAMATION);
			ScCompPageSync();
			return;
		}
		m_comp = p;
		m_comp_preset = CScCompPage::PresetName(k);
		std::wstring m = std::wstring(L"Preset ") + CScCompPage::PresetTitle(k) + L": " + (user ? CScCompPage::TuningStr(m_comp) : CScCompPage::PresetDescr(k)) + where();
		ScCompApply(L"Preset", m.c_str());
		ScIni::FlushSoon();
		return;
	}
	case 15:    // Save next to User 1 / User 2 (lParam 1 / 2)
	{
		if (l != 1 && l != 2) return;
		const int u = (int)l - 1;
		m_comp_user[u] = CScCompPage::PresetText(m_comp);
		ScIni::Put(L"compound", u ? L"preset_user2" : L"preset_user1", m_comp_user[u].c_str());
		m_comp_preset = CScCompPage::PresetName(CScCompPage::PRESET_USER1 + u);     // the current settings are now this preset
		std::wstring m = std::wstring(L"saved: ") + CScCompPage::PresetTitle(CScCompPage::PRESET_USER1 + u) + L" = " + CScCompPage::TuningStr(m_comp)
			+ L" (ini [compound] " + (u ? L"preset_user2" : L"preset_user1") + L")";
		ScCompApply(L"Save", m.c_str());
		ScIni::FlushSoon();
		return;
	}
	case 16:    // Motion compensation checkbox
	{
		m_comp.motionComp = l != 0;
		std::wstring m = m_comp.motionComp ? L"Motion compensation ON: subframes moved to the time of the newest one before the sum"
		                                   : L"Motion compensation off: subframes summed where they are (as TASK_artus_studio_compound_rules)";
		ScCompApply(L"Motion compensation checkbox", (m + where()).c_str());
		ScIni::FlushSoon();
		return;
	}
	case 17:    // slider: index | pos << 8 | flag << 24 (0 moving, 1 released, 2 double click = default)
	{
		const int i = (int)(l & 0xFF), pos = (int)((l >> 8) & 0xFFFF), flag = (int)((l >> 24) & 0xFF);
		if (i < 0 || i >= CScCompPage::SL_COUNT) return;
		CScCompPage::SliderApply(m_comp, i, pos);
		if (flag == 0) { m_own.SetCompound(m_comp); return; }     // acts at once; message, ini and header.json when released
		wchar_t b[300];
		switch (i)
		{
		case CScCompPage::SL_MOTION: swprintf_s(b, L"Compound Motion = %d %% (gate_max %g)", pos, m_comp.gateMax); break;
		case CScCompPage::SL_SENS: swprintf_s(b, L"Compound Sensitivity = %d (c_hi %.2f, c_lo %.2f)", pos, m_comp.gateCHi + m_comp.SensShift(), m_comp.gateCLo + m_comp.SensShift()); break;
		case CScCompPage::SL_RELEASE: swprintf_s(b, L"Compound Release = %d cycles", pos); break;
		case CScCompPage::SL_SMOOTH: swprintf_s(b, L"Compound Smoothing = %d (pyr_smoothing %g)", pos, m_comp.pyrSpeckle); break;
		case CScCompPage::SL_EDGES: swprintf_s(b, L"Compound Edges = %d (pyr_edges %g)", pos, m_comp.pyrEdge); break;
		case CScCompPage::SL_REFL: swprintf_s(b, L"Compound Reflectors = %d (pyr_reflectors %g)", pos, m_comp.pyrSelect); break;
		default: swprintf_s(b, L"Compound Detail = %d (pyr_detail %g)", pos, m_comp.pyrDetail); break;
		}
		std::wstring m = b;
		if (flag == 2) m += L" - default (double click)";
		if (!CScCompPage::SliderUsed(m_comp, i)) m += std::wstring(L" - not used by the rule ") + AciCompRuleTitle(m_comp.rule) + (m_comp.gate ? L"" : L" / motion_gate=0");
		m += where();
		ScCompApply(L"slider", m.c_str());
		ScIni::FlushSoon();
		return;
	}
	case 18:    // Show motion checkbox
	{
		m_comp.showMotion = l != 0;
		std::wstring m = m_comp.showMotion ? L"Show motion ON: light amber tint where the motion map m > 0.5 (display only)" : L"Show motion off";
		if (m_comp.showMotion && !m_comp.gate) m += L" - motion gate is off (ini [compound] motion_gate=0): no tint";
		else if (m_comp.showMotion && m_comp.rule == ACI_RULE_SDK_PYRAMID) m += L" - SDK pyramid uses its own motion detector: tint only where the common gate map is computed";
		ScCompApply(L"Show motion checkbox", (m + where()).c_str());
		ScIni::FlushSoon();
		return;
	}
	case 19:    // Hold to compare (lParam 1 pressed, 0 released)
	{
		const bool on = l != 0;
		if (on == m_comp_hold) return;
		m_comp_hold = on;
		m_own.SetCompoundHold(on);
		std::wstring m = on ? L"Hold to compare: 0 deg subframe only (no compound) - release the button to return" : L"Hold released: compound output again";
		if (on && IsFreeze()) m += L" - frozen: takes effect on live frames";
		if (on) m += where();
		ScCompMsg(L"Hold to compare", m);
		return;
	}
	}
}

// 22.12d status of the Compound tab: angles, cycle, outputs per second, shift mm/s, mean m, compute time
std::wstring CsampleDlg::ScCompPageStatus(const AciCompStatus& s)
{
	std::wstring t;
	bool zero = false;
	std::wstring a;
	for (size_t i = 0; i < s.angles.size(); i++) { wchar_t b[24]; swprintf_s(b, s.angles[i] == 0 ? L"%s0" : L"%s%+g", i ? L", " : L"", s.angles[i]); a += b; if (s.angles[i] == 0) zero = true; }
	const bool running = s.enabled && s.active && s.problem.empty() && !s.angles.empty() && zero;
	if (!m_aci_on) t = L"ACI chain off (F2): the compound works only in the ACI chain\n";
	if (!running) t += ScCompStatusLine(s);
	else
	{
		wchar_t b[600];
		swprintf_s(b, L"Angles: %s (%d per cycle), %s | cycle %.0f ms | %.1f outputs/s", a.c_str(), (int)s.angles.size(), AciCompGeomTitle(m_comp.geom), s.cycleMs, s.outPerS);
		t += b;
		// shift and motion compensation
		if (m_comp.motionComp)
		{	// 24.12c (TASK_artus_studio_tracking_contact.md, 2.5): contact of the probe
			if (!s.contactMeasured) swprintf_s(b, L"\nContact: not measurable (depth below 13.4 mm) - assumed");
			else swprintf_s(b, L"\nContact: %d of 16 lines (median SNR %.0f dB)%s%s", s.contactLines, s.contactMedDb,
				s.contactProfile ? L"" : L", noise from the lowest 10 % of the depth", s.contactOk ? L"" : L" - tracking off: Steady");
			t += b;
		}
		const wchar_t* stepTxt = s.mcStep == 0 ? L"compensated"
			: (s.mcStep >= 3 ? (s.contactOk ? L"not compensated: Steady" : L"not compensated: Steady (no contact)")
			                 : (s.mcEngaged ? L"compensation coming on" : L"lost: change to Steady"));
		if (!m_comp.motionComp) swprintf_s(b, L"\nShift: motion compensation off");
		else if (s.mcCorr < 0) swprintf_s(b, L"\nShift: not measured yet (motion compensation on) - %s", stepTxt);
		else
			swprintf_s(b, L"\nShift: %.1f mm/s (%+.2f / %+.2f mm per cycle), correlation %.2f (%s, %s%s), run %d of %d - %s", s.mcSpeedMmS, s.mcDxMm, s.mcDzMm, s.mcCorr,
				s.mcMode == 1 ? L"tracking" : (s.mcMode == 2 ? L"full search" : L"no search"), s.mcAccepted ? L"accepted" : L"not accepted",
				s.mcMode != 0 && !s.mcLatObs ? L", lateral shift not observable" : L"", s.mcRun, m_comp.mcEnterCount, stepTxt);
		t += b;
		// mean m
		if (s.mcActive) swprintf_s(b, L"\nMean m: %.2f (after the shift)", s.mcMean);
		else if (m_comp.motionComp) swprintf_s(b, L"\nMean m: no motion gate in Tracking (Steady until the compensation is on)");     // 24.12c
		else if (m_comp.rule == ACI_RULE_SDK_PYRAMID) swprintf_s(b, L"\nMean m: SDK pyramid own detector, motion %.0f %%", 100.0 * s.sdkGateMean);
		else if (m_comp.gate) swprintf_s(b, L"\nMean m: %.2f (motion gate; 5 s mean %.2f)", s.gateMeanLast, s.gateMean5s);
		else swprintf_s(b, L"\nMean m: motion gate off (ini motion_gate=0)");
		t += b;
		swprintf_s(b, L"\nCompute: %.1f ms per output (max %.1f; rule %.1f, gate %.1f, motion comp %.1f ms)", s.msAvg, s.msMax, s.ruleMsAvg, s.gateMsAvg, s.mcMsAvg);
		t += b;
		if (!s.ruleNote.empty()) t += L"\n" + s.ruleNote;
	}
	{	// 22.12e (TASK_artus_studio_pc_hilbert.md, item 3.4): every subframe taken; outputs skipped / subframes lost / set resets apart
		wchar_t b[400];
		swprintf_s(b, L"\nSubframes in %.1f/s, outputs %.1f/s | outputs skipped %lld | subframes lost %lld | set resets %lld\nIntake %.1f ms per subframe (max %.1f), output %.1f ms (max %.1f), oldest angle %.0f ms (max %.0f)",
			s.subPerS, s.outPerS, s.outSkipped, s.subLost, s.resets, s.intakeMsAvg, s.intakeMsMax, s.outMsAvg, s.outMsMax, s.spanMsLast, s.spanMsMax);
		t += b;
		// 24.12c (TASK_artus_studio_fa_single.md, item 8): a weak computer - say which preset it does not keep up with (lost subframes
		// in the last 5 s); the message line once per episode (after 10 s without losses)
		static long long lostPrev = -1; static ULONGLONG lostT = 0;
		const ULONGLONG nowL = GetTickCount64();
		if (lostPrev >= 0 && s.subLost > lostPrev)
		{
			if (lostT == 0 || nowL - lostT > 10000)
			{
				swprintf_s(b, L"WARNING: this computer does not keep up with the preset %s (subframes lost; %d physical cores, compound threads %d) - choose Steady or a lighter frame averaging",
					m_comp_preset.c_str(), ScSysInfo::PhysicalCores(), m_thr_comp);
				ScMsgLine(b, SC_MSG_WARN);
				ScLog(L"[COMPOUND] %s", b);
			}
			lostT = nowL;
		}
		lostPrev = s.subLost;
		if (lostT != 0 && nowL - lostT < 5000)
		{
			swprintf_s(b, L"\nWARNING: the computer does not keep up with %s - subframes are lost (%d physical cores); Steady or a lighter frame averaging", m_comp_preset.c_str(), ScSysInfo::PhysicalCores());
			t += b;
		}
	}
	{	// 24.12 (TASK_artus_studio_tracking_latency.md, section 3): latency over about 1 s (the tab is refreshed more often - keep the last window)
		static double lat = -1, latMax = 0, age = 0, acc[3] = {0, 0, 0}; static long long n = 0; static ULONGLONG t0 = 0;
		const ULONGLONG now = GetTickCount64();
		if (s.latN > 0)
		{
			if (n == 0) { acc[0] = 0; acc[1] = 0; acc[2] = 0; }
			acc[0] += s.latMsAvg * s.latN; acc[1] = (std::max)(acc[1], s.latMsMax); acc[2] += s.ageMsAvg * s.latN; n += s.latN;
		}
		if (n > 0 && now - t0 >= 1000) { lat = acc[0] / n; latMax = acc[1]; age = acc[2] / n; n = 0; t0 = now; }
		else if (n == 0 && now - t0 >= 3000) lat = -1;
		wchar_t b[200];
		if (lat >= 0) swprintf_s(b, L"\nLatency: input to screen %.0f ms (max %.0f), picture age before update %.0f ms", lat, latMax, age);
		else swprintf_s(b, L"\nLatency: no pictures from the compound yet");
		t += b;
	}
	if (m_comp_hold || s.holdZero) t += L"\nHOLD: 0 deg subframe only (Hold to compare)";
	t += L"\nSettings: " + CScCompPage::TuningStr(m_comp);
	return t;
}

std::string CsampleDlg::ScAciFaJson()
{
	const AciFaParams& p = m_aci_fa;
	const std::wstring nw = AciFaModeName(p.mode); const std::string n(nw.begin(), nw.end());
	const std::wstring ow = AciFaOrderName(p.order); const std::string on(ow.begin(), ow.end());
	const bool bl = p.order == ACI_FA_BEFORE_LCC;
	const char* grid = bl ? "native" : "raster";
	const char* where = bl ? "level L = 20*lg(|I+jQ|+0.5), dB, native I+Q grid, before LCC and -P_cal+T" : "float gray of the output raster, after LCC and gray, before 8 bits";
	char b[1000];
	if (p.mode >= ACI_FA_TRAD1 && p.mode <= ACI_FA_TRAD3)
		sprintf_s(b, "{\"mode\": \"%s\", \"order\": \"%s\", \"grid\": \"%s\", \"tau_ms\": %g, \"rule\": \"y <- y + a*(x - y), a = 1 - exp(-dt/tau), dt = actual interval between I+Q frames; on %s\"}",
			n.c_str(), on.c_str(), grid, p.tauMs[p.mode - ACI_FA_TRAD1], where);
	else if (p.mode == ACI_FA_ADAPTIVE)
	{
		if (bl)
			sprintf_s(b, "{\"mode\": \"adaptive\", \"order\": \"%s\", \"grid\": \"%s\", \"tau_adaptive_s\": %g, \"thr_adaptive_db\": %g, \"win_adaptive_mm\": %g, \"fa_mode\": \"simple\", \"thr_levels\": %g, \"input\": \"x256 = round((L + %g) * %g), 1 level = %g dB\", \"rule\": \"FrameAverager (FrameAvg.cpp) on %s\"}",
				on.c_str(), grid, p.tauAdS, p.thrAdDb, p.winAdMm, p.thrAdDb * FA_DB_LEVELS, (double)FA_DB_OFFSET, (double)FA_DB_X256, 1.0 / FA_DB_LEVELS, where);
		else
			sprintf_s(b, "{\"mode\": \"adaptive\", \"order\": \"%s\", \"grid\": \"%s\", \"tau_adaptive_s\": %g, \"thr_adaptive_db\": %g, \"win_adaptive_mm\": %g, \"fa_mode\": \"simple\", \"thr_levels\": %g, \"dr\": %g, \"rule\": \"FrameAverager (FrameAvg.cpp) on %s, 8.8 input\"}",
				on.c_str(), grid, p.tauAdS, p.thrAdDb, p.winAdMm, p.thrAdDb * 256.0 / m_aci.dr, m_aci.dr, where);
	}
	else sprintf_s(b, "{\"mode\": \"off\", \"order\": \"%s\", \"grid\": \"%s\"}", on.c_str(), grid);
	char v[300];
	sprintf_s(v, ", \"view\": {\"tint_enabled\": %d, \"tint_rgb\": [%g, %g, %g], \"dark_ui\": %d, \"tint_note\": \"display palette only, RF data not affected\"}",
		m_tint ? 1 : 0, m_tint_rgb[0], m_tint_rgb[1], m_tint_rgb[2], m_dark_ui ? 1 : 0);
	std::string s = b; s.insert(s.size() - 1, v);
	return s;
}

std::wstring CsampleDlg::ScViewLoadIni()
{
	const wchar_t* f = m_sc_ini.c_str();
	m_dark_ui = GetPrivateProfileIntW(L"display", L"dark_ui", 1, f) != 0;
	// 15.12d part B: palette of the dark interface (R,G,B 0..255); a bad value -> default of that key + ERROR in the message
	std::wstring res;
	{
		ScDarkUi::Palette pal;
		struct K { const wchar_t* k; COLORREF* c; };
		const K ks[9] = { { L"ui_bg", &pal.bg }, { L"ui_ctl", &pal.ctl }, { L"ui_border", &pal.border }, { L"ui_text", &pal.text }, { L"ui_value", &pal.value }, { L"ui_accent", &pal.accent },
			{ L"ui_text_disabled", &pal.disabled },     // 16.12 item 3
			{ L"ui_warn", &pal.warn }, { L"ui_error", &pal.error } };     // 24.12c: message line
		for (const K& k : ks)
		{
			wchar_t v[64] = L"";
			GetPrivateProfileStringW(L"display", k.k, L"", v, 64, f);
			COLORREF c;
			if (!v[0]) continue;
			if (ScDarkUi::ParseRgb(v, c)) *k.c = c;
			else res += std::wstring(res.empty() ? L"" : L"; ") + L"ERROR in ini [display]: " + k.k + L"=" + v + L" (R,G,B 0..255) - default used";
		}
		if (pal != ScDarkUi::Pal())
		{
			wchar_t pb[200]; swprintf_s(pb, L"palette bg %d,%d,%d text %d,%d,%d accent %d,%d,%d", GetRValue(pal.bg), GetGValue(pal.bg), GetBValue(pal.bg),
				GetRValue(pal.text), GetGValue(pal.text), GetBValue(pal.text), GetRValue(pal.accent), GetGValue(pal.accent), GetBValue(pal.accent));
			res += std::wstring(res.empty() ? L"" : L"; ") + pb;
			ScDarkUi::SetPalette(pal);
		}
	}
	{	// 24.12c (TASK_artus_studio_fa_single.md, item 7): messages=status (default) | overlay (large text on the image as before)
		wchar_t mv[32] = L"";
		GetPrivateProfileStringW(L"display", L"messages", L"status", mv, 32, f);
		const bool ov = _wcsicmp(mv, L"overlay") == 0;
		if (!ov && _wcsicmp(mv, L"status") != 0) res += std::wstring(res.empty() ? L"" : L"; ") + L"ERROR in ini [display]: messages=" + mv + L" (status | overlay) - status used";
		if (ov != m_msg_overlay) { if (m_msg_init) res += std::wstring(res.empty() ? L"" : L"; ") + L"messages " + (ov ? L"overlay (large text on the image)" : L"status (line under the image)"); }
		m_msg_overlay = ov; m_msg_init = true;
		ScLog(L"ini: [display] messages=%s", ov ? L"overlay" : L"status");
	}
	m_tint = GetPrivateProfileIntW(L"display", L"tint_enabled", 0, f) != 0;
	wchar_t b[128] = L"";
	GetPrivateProfileStringW(L"display", L"tint_rgb", L"0.87,0.91,1.00", b, 128, f);
	double r = 0.87, g = 0.91, bl = 1.0;
	if (swscanf_s(b, L"%lf,%lf,%lf", &r, &g, &bl) == 3 && r >= 0 && r <= 2 && g >= 0 && g <= 2 && bl >= 0 && bl <= 2) { m_tint_rgb[0] = r; m_tint_rgb[1] = g; m_tint_rgb[2] = bl; }
	else ScLog(L"[ACI] ini [display] tint_rgb=%s not understood (3 numbers 0..2) - 0.87,0.91,1.00 used", b);
	m_own.SetTint(m_tint, m_tint_rgb[0], m_tint_rgb[1], m_tint_rgb[2]);
	if (m_aci_page.GetSafeHwnd()) m_aci_page.SetTint(m_tint);
	return res;
}

// registry, read only (KEY_READ, 64-bit view)
static bool LccRegStr(HKEY root, const std::wstring& key, const wchar_t* name, std::wstring& out)
{
	HKEY h = NULL;
	if (RegOpenKeyExW(root, key.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &h) != ERROR_SUCCESS) return false;
	wchar_t b[1024]; DWORD sz = sizeof(b), type = 0;
	const LONG r = RegQueryValueExW(h, name, NULL, &type, (BYTE*)b, &sz);
	RegCloseKey(h);
	if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return false;
	b[(std::min)((size_t)sz / sizeof(wchar_t), (size_t)1023)] = 0;
	out = b;
	return true;
}
static bool LccRegDword(HKEY root, const std::wstring& key, const wchar_t* name, DWORD& out)
{
	HKEY h = NULL;
	if (RegOpenKeyExW(root, key.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &h) != ERROR_SUCCESS) return false;
	DWORD sz = sizeof(out), type = 0;
	const LONG r = RegQueryValueExW(h, name, NULL, &type, (BYTE*)&out, &sz);
	RegCloseKey(h);
	return r == ERROR_SUCCESS && type == REG_DWORD;
}
static std::string LccSha256(const std::wstring& path)
{
	FILE* f = NULL;
	if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return "";
	std::vector<BYTE> d; BYTE buf[65536]; size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) d.insert(d.end(), buf, buf + n);
	fclose(f);
	BCRYPT_ALG_HANDLE alg = NULL; BCRYPT_HASH_HANDLE hh = NULL; BYTE hash[32];
	std::string res;
	if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0)
	{
		if (BCryptCreateHash(alg, &hh, NULL, 0, NULL, 0, 0) == 0 && BCryptHashData(hh, d.data(), (ULONG)d.size(), 0) == 0 && BCryptFinishHash(hh, hash, 32, 0) == 0)
		{ char h2[65]; for (int i = 0; i < 32; i++) sprintf_s(h2 + 2 * i, 3, "%02x", hash[i]); res = h2; }
		if (hh) BCryptDestroyHash(hh);
		BCryptCloseAlgorithmProvider(alg, 0);
	}
	return res;
}

// WISHLIST 14.12: device state for header.json. Main thread only (SDK getters). Missing -> "unavailable".
std::string CsampleDlg::ScDeviceJson()
{
	const std::string NA = "\"unavailable\"";
	auto L = [&](bool ok, long v) { return ok ? std::to_string(v) : NA; };
	std::string j = "{";
	std::wstring pname;
	if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_Name(&b)) && b) { pname = b; SysFreeString(b); } }
	j += "\"probe\": " + (pname.empty() ? NA : ScJsonStr(pname));
	{
		std::string sn = NA, sn1 = NA;
		if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_SerialNumber(0, &b)) && b) { sn = ScJsonStr(std::wstring(b)); SysFreeString(b); } }
		if (probe) { BSTR b = NULL; if (SUCCEEDED(probe->get_SerialNumber(1, &b)) && b) { sn1 = ScJsonStr(std::wstring(b)); SysFreeString(b); } }
		j += ", \"serial_number\": " + sn + ", \"serial_number_index1\": " + sn1;
	}
	// frequency + Pulse Period (registry: Services\ArtUs\Parameters\Probes Data\<probe>\Beamformer Udata\Frequencies\Frequency NNNN)
	long fHz = 0; bool fOk = false; int thi = 0;
	if (b_frequency_ctrl) { FREQUENCY3 fq{}; if (SUCCEEDED(b_frequency_ctrl->get_Current(&fq))) { fHz = fq.nFrequency; thi = (int)fq.nThiMode; fOk = true; } }
	j += ", \"frequency_hz\": " + L(fOk, fHz) + ", \"thi_mode\": " + L(fOk, thi);
	{
		std::string pp = NA, ftx = NA;
		const std::wstring base = L"SYSTEM\\CurrentControlSet\\Services\\ArtUs\\Parameters\\Probes Data\\" + pname + L"\\Beamformer Udata\\Frequencies";
		DWORD nf = 0;
		if (fOk && !pname.empty() && LccRegDword(HKEY_LOCAL_MACHINE, base, L"Frequencies Number", nf))
			for (DWORD i = 0; i < nf && i < 64; i++)
			{
				wchar_t k[64]; swprintf_s(k, L"\\Frequency %04u", i);
				DWORD fr = 0, per = 0;
				if (LccRegDword(HKEY_LOCAL_MACHINE, base + k, L"Frequency", fr) && (long)fr == fHz && LccRegDword(HKEY_LOCAL_MACHINE, base + k, L"Pulse Period", per))
				{ pp = std::to_string(per); char b[32]; sprintf_s(b, "%.3f", 1000.0 / ((per + 1) * 12.5)); ftx = b; break; }
			}
		j += ", \"pulse_period\": " + pp + ", \"tx_frequency_mhz_from_pulse_period\": " + ftx;
	}
	{ LONG v = 0; bool ok = b_power_ctrl && SUCCEEDED(b_power_ctrl->get_Current(&v)); j += ", \"power_db\": " + L(ok, v); }
	j += ", \"focus_mm\": " + std::to_string(B_FocusGet());
	{ LONG v = 0; bool ok = depth_ctrl && SUCCEEDED(depth_ctrl->get_Current(&v)); j += ", \"depth_mm\": " + L(ok, v); }
	{
		LONG v = 0; bool ok = b_lines_density_ctrl && SUCCEEDED(b_lines_density_ctrl->get_Current(&v));
		j += ", \"line_density\": " + L(ok, v) + ", \"line_density_name\": " + (ok ? ScJsonStr(ScPlanDensityName(v)) : NA);
	}
	{ LONG v = 0; bool ok = b_gain_ctrl && SUCCEEDED(b_gain_ctrl->get_Current(&v)); j += ", \"b_gain\": " + L(ok, v); }
	{ LONG v = 0; bool ok = b_dynamic_range_ctrl && SUCCEEDED(b_dynamic_range_ctrl->get_Current(&v)); j += ", \"dynamic_range\": " + L(ok, v); }
	{ LONG v = 0; bool ok = b_icontrast_ctrl && SUCCEEDED(b_icontrast_ctrl->get_Current(&v)); j += ", \"icontrast\": " + L(ok, v); }
	{ LONG v = 0; bool ok = scan_type_ctrl && SUCCEEDED(scan_type_ctrl->get_Current(&v)); j += ", \"scan_type\": " + L(ok, v) + ", \"scan_type_note\": \"SCAN_TYPE: 1 normal, 2 virtual convex, 3 compound, 4/5 compound slope left/right\""; }
	{ LONG v = 0; bool ok = compound_frames_ctrl && SUCCEEDED(compound_frames_ctrl->get_Current(&v)); j += ", \"compound_frames\": " + L(ok, v); }
	{ LONG v = 0; bool ok = compound_angle_ctrl && SUCCEEDED(compound_angle_ctrl->get_Current(&v)); j += ", \"compound_angle\": " + L(ok, v); }
	// TGC: all control points (value, position, depth via PositionToDepth)
	{
		LONG n = 0;
		if (tgc_ctrl && SUCCEEDED(tgc_ctrl->get_CtlPointsCount(&n)) && n > 0 && n < 64)
		{
			j += ", \"tgc\": [";
			for (LONG i = 0; i < n; i++)
			{
				LONG v = 0, pos = 0, dep = 0;
				const bool okv = SUCCEEDED(tgc_ctrl->get_Current(i, &v));
				const bool okp = SUCCEEDED(tgc_ctrl->get_CtlPointPos(i, &pos));
				const bool okd = okp && SUCCEEDED(tgc_ctrl->PositionToDepth(pos, &dep));
				j += std::string(i ? ", " : "") + "{\"value\": " + L(okv, v) + ", \"pos\": " + L(okp, pos) + ", \"depth\": " + L(okd, dep) + "}";
			}
			j += "], \"tgc_note\": \"value - TGC control point value (SDK units, % of the slider); pos - IUsgTgc::CtlPointPos; depth - IUsgTgc::PositionToDepth(pos) (SDK units)\"";
		}
		else j += ", \"tgc\": " + NA;
	}
	// apodization file from the registry (driver ArtUs): Probes Data\<probe>\Parameters, "Apodization Filter"; + other keys "<probe>,..."
	{
		std::wstring wd; { wchar_t b[MAX_PATH]; GetWindowsDirectoryW(b, MAX_PATH); wd = b; }
		auto one = [&](const std::wstring& keyName) -> std::string
		{
			std::wstring v;
			if (!LccRegStr(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\ArtUs\\Parameters\\Probes Data\\" + keyName + L"\\Parameters", L"Apodization Filter", v)) return "";
			std::wstring path = v;
			if (_wcsnicmp(path.c_str(), L"\\SystemRoot\\", 12) == 0) path = wd + path.substr(11);
			const std::string h = LccSha256(path);
			return "{\"registry_key\": " + ScJsonStr(keyName) + ", \"file\": " + ScJsonStr(v) + ", \"path\": " + ScJsonStr(path) + ", \"sha256\": " + (h.empty() ? NA : "\"" + h + "\"") + "}";
		};
		// 17.12 (TASK_artus_studio_aci_rename.md, item 7): ALL keys of the probe in one list, none marked as active -
		// the base key "<probe>" and the variants "<probe>,..." (e.g. "L15-7H40-A5,ver.2"). Which one the driver uses is not
		// reported by the SDK; it is written by hand in ini [aci] apodization_in_use (16.12 the base key was read as "in use" - wrong).
		std::string alt = pname.empty() ? "" : one(pname);
		HKEY h = NULL;
		if (!pname.empty() && RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\ArtUs\\Parameters\\Probes Data", 0, KEY_READ | KEY_WOW64_64KEY, &h) == ERROR_SUCCESS)
		{
			wchar_t nm[256];
			for (DWORD i = 0; ; i++)
			{
				DWORD len = 256;
				if (RegEnumKeyExW(h, i, nm, &len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
				if (_wcsnicmp(nm, (pname + L",").c_str(), pname.size() + 1) == 0) { std::string o = one(nm); if (!o.empty()) alt += (alt.empty() ? "" : ", ") + o; }
			}
			RegCloseKey(h);
		}
		j += ", \"apodization_keys\": [" + alt + "], \"apodization_keys_note\": \"all registry keys found for this probe (Probes Data\\\\<probe> and <probe>,...); none is marked as active: the SDK does not report which one the driver uses\"";
		j += ", \"apodization_in_use\": " + (m_aci_apod_in_use.empty() ? std::string("\"unknown\"") : ScJsonStr(m_aci_apod_in_use))
			+ ", \"apodization_in_use_note\": \"set by hand in ini [aci] apodization_in_use" + (m_aci_apod_in_use.empty() ? " (empty)" : "") + "\"";
	}
	SYSTEMTIME st; GetLocalTime(&st);
	char ts[48]; sprintf_s(ts, "%04d-%02d-%02dT%02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	j += std::string(", \"read_at\": \"") + ts + "\"}";
	return j;
}

void CsampleDlg::ScLccToggle(const wchar_t* why)
{
	m_aci.lcc.on = !m_aci.lcc.on;
	const bool on = m_aci.lcc.on;
	ScBanner(on ? L"LCC ON" : L"LCC OFF");     // 24.12c: overlay mode only
	std::wstring m = std::wstring(why) + L": " + ScLccStr(m_aci.lcc);
	if (!m_aci_on) m += L" - takes effect only in the ACI chain (F2), which is off now";
	ScAciApply(why, m.c_str());
}
