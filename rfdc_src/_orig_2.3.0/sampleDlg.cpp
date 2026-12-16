#include "stdafx.h"
#include "sample.h"
#include "sampleDlg.h"

#include <mtype.h>
#include <math.h>
#include <time.h>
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

		// set B ultrasound output rectangle
		mixer_control->SetOutputRect(&rect1);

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
			SAFE_RELEASE(tmp_unk);
		}

		// register COM callback object and specify method(s) to callback
		if ((m_plugin != NULL) && (m_scan_converter_callback != NULL))
		{
			hr = m_plugin->SetCallback(m_scan_converter_callback, USPC_BUFFER_INTERIM_OUTPUT);
			m_scan_converter_callback->SetPlugin(m_plugin);
		}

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
void CsampleDlg::OnClose()
{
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

END_MESSAGE_MAP()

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
	SetWindowText(str);


	InitializeCriticalSection(&paint_cs);
	InitializeCriticalSection(&paint_rf_data_cs);
	paint_hdc = NULL;
	paint_hbmp = NULL;
	img_x = 20;
	img_y = 40;
	img_w = 512;
	img_h = 512;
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
			SetWindowText(str);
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

	ULONG scan_mode = SCAN_MODE_UNKNOWN;
	data_view->get_ScanMode(&scan_mode);

	if (scan_mode == SCAN_MODE_B)
	{
		static int nColor = 0;
		EnterCriticalSection(&paint_rf_data_cs);

		int rf_left, rf_right, rf_top, rf_bottom, dy;
		int bmp_w, bmp_h;

		rf_left = 550;
		rf_right = 750;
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

		rf_left = 550;
		rf_right = 750;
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
		data_view->put_ScanState(SCAN_STATE_RUN);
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
		data_view->put_ScanState(SCAN_STATE_RUN);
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
