
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CRecordingControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CRecordingControls, CDialogEx)

CRecordingControls::CRecordingControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_RECORDING_CONTROLS, pParent)
{
}

CRecordingControls::~CRecordingControls()
{
}

BOOL CRecordingControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	CheckDlgButton(IDC_RADIO_STOP_RF, BST_CHECKED);
	m_record_n_frames_edit.SetWindowText(L"100");

	return TRUE;
}

void CRecordingControls::OnClose()
{
	__super::OnClose();
}

void CRecordingControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_LBL_FSize_RF, RFFileSize);
	DDX_Control(pDX, IDC_RECORD_N_FRAMES_EDIT, m_record_n_frames_edit);
	DDX_Control(pDX, IDC_SAVE_FROM_EDIT, save_from_edit);
	DDX_Control(pDX, IDC_SAVE_TO_EDIT, save_to_edit);
}

BEGIN_MESSAGE_MAP(CRecordingControls, CDialogEx)
	ON_BN_CLICKED(IDC_RADIO_WRITE_RF, &CRecordingControls::OnBnClickedRadioWriteRf)
	ON_BN_CLICKED(IDC_RADIO_STOP_RF, &CRecordingControls::OnBnClickedRadioStopRf)
	ON_BN_CLICKED(IDC_RECORD_SINGLE_FRAME_BUTTON, &CRecordingControls::OnBnClickedRecordSingleFrameButton)
	ON_BN_CLICKED(IDC_RECORD_N_FRAMES_BUTTON, &CRecordingControls::OnBnClickedRecordNFramesButton)
	ON_BN_CLICKED(IDC_SAVE_BUTTON, &CRecordingControls::OnBnClickedSaveButton)
END_MESSAGE_MAP()

void CRecordingControls::EnableDisableUserInterfaceControls()
{
	BOOL have_probe = glob->HaveProbe();
	BOOL is_run = glob->IsRun();
	BOOL have_rf = glob->HaveRf();

	glob->EnableCtrl(this, IDC_RADIO_WRITE_RF, have_rf && is_run && (!glob->record_n_frames) && (glob->rf_data_source_point_id != 5 || is_run == 0));
	glob->EnableCtrl(this, IDC_RADIO_STOP_RF, have_rf && is_run && (!glob->record_n_frames) && (glob->rf_data_source_point_id != 5 || is_run == 0));
	glob->EnableCtrl(this, IDC_LBL_FSize_RF, have_rf && have_probe && (glob->rf_data_source_point_id != 5 || is_run == 0));

	glob->EnableCtrl(this, IDC_RECORD_SINGLE_FRAME_BUTTON, have_rf && have_probe && (!glob->check_for_stop) && (!glob->record_n_frames) && (glob->rf_data_source_point_id != 5 || is_run == 0));

	glob->EnableCtrl(this, IDC_RECORD_N_FRAMES_BUTTON, have_rf && have_probe && (!glob->check_for_stop) && (!glob->record_n_frames) && (glob->rf_data_source_point_id != 5 || is_run == 0));
	glob->EnableCtrl(this, IDC_RECORD_N_FRAMES_EDIT, have_rf && have_probe && (!glob->check_for_stop) && (!glob->record_n_frames) && (glob->rf_data_source_point_id != 5 || is_run == 0));

	glob->EnableCtrl(this, IDC_SAVE_FROM_EDIT, have_rf && have_probe && !is_run && (glob->rf_data_source_point_id != 5 || is_run == 0) && (glob->rf_data_source_point_id != 5 || is_run == 0));
	glob->EnableCtrl(this, IDC_SAVE_TO_EDIT, have_rf && have_probe && !is_run && (glob->rf_data_source_point_id != 5 || is_run == 0) && (glob->rf_data_source_point_id != 5 || is_run == 0));
	glob->EnableCtrl(this, IDC_SAVE_BUTTON, have_rf && have_probe && !is_run && (glob->rf_data_source_point_id != 5 || is_run == 0) && (glob->rf_data_source_point_id != 5 || is_run == 0));

	if (!is_run && have_probe)
	{
		SetDlgItemText(IDC_RECORD_N_FRAMES_BUTTON, L"Record N Frames (from memory to disk)");
		SetDlgItemText(IDC_RECORD_SINGLE_FRAME_BUTTON, L"Record Single Frame (from memory to disk)");
	}
	else
	{
		SetDlgItemText(IDC_RECORD_N_FRAMES_BUTTON, L"Record N Frames (directly to disk)");
		SetDlgItemText(IDC_RECORD_SINGLE_FRAME_BUTTON, L"Record Single Frame (directly to disk)");
	}
}

void CRecordingControls::OnBnClickedRadioWriteRf()
{
	if (glob == NULL)
		return;

	if (IsDlgButtonChecked(IDC_RADIO_WRITE_RF) == BST_CHECKED)
	{
		glob->record_single_frame = false;
		glob->record_n_frames = false;
		glob->do_stop = false;
		glob->StartRfWrite();
		glob->check_for_stop = true;
	}
	glob->EnableDisableUserInterfaceControls();
}

void CRecordingControls::OnBnClickedRadioStopRf()
{
	if (glob == NULL)
		return;

	if (IsDlgButtonChecked(IDC_RADIO_STOP_RF) == BST_CHECKED)
	{
		glob->do_stop = true;
		glob->record_single_frame = false;
		glob->record_n_frames = false;
	}
	glob->EnableDisableUserInterfaceControls();
}

void CRecordingControls::CheckRecordingStop()
{
	CheckDlgButton(IDC_RADIO_STOP_RF, BST_CHECKED);
	CheckDlgButton(IDC_RADIO_WRITE_RF, BST_UNCHECKED);
}

// record single RF frame button click
void CRecordingControls::OnBnClickedRecordSingleFrameButton()
{
	if (glob == NULL)
		return;

	glob->record_n_frames = false;
	glob->check_for_stop = false;
	glob->do_stop = false;
	CheckDlgButton(IDC_RADIO_STOP_RF, BST_CHECKED);

	SCAN_STATE tmp_scan_state = glob->GetScanState();
	CINE_STATE tmp_cine_state = glob->GetCineState();

	int old_number_of_frames_to_record;
	old_number_of_frames_to_record = glob->number_of_frames_to_record;

	if (glob->channel_data == false)
	{
		glob->StartRfWrite();
		glob->record_single_frame = true;
		if ((tmp_scan_state != SCAN_STATE_RUN) && (tmp_cine_state != CINE_STATE_PLAY))
			glob->PushCurrentFrame();
	}
	else
	{
		glob->StartChWrite();
		glob->record_single_frame = true;
		if ((tmp_scan_state != SCAN_STATE_RUN) && (tmp_cine_state != CINE_STATE_PLAY))
			glob->PushCurrentFrame();
	}

	glob->number_of_frames_to_record = old_number_of_frames_to_record;
}

void CRecordingControls::RecordNFramesUpdateGUI()
{
	CString str = L"";
	str.Format(L"%d", glob->number_of_frames_to_record);
	m_record_n_frames_edit.SetWindowText(str);
}

// record N RF frames button click
void CRecordingControls::OnBnClickedRecordNFramesButton()
{
	if (glob == NULL)
		return;
	if (glob->record_n_frames)
		return;

	int ret = 0;

	do
	{
		glob->recorded_n_frames = 0;
		CString str = L"";
		m_record_n_frames_edit.GetWindowText(str);
		int val;
		val = _wtoi(str);
		if (val <= 0)
		{
			ret = -1;
			break;
		}

		int tmp_num_frames = val;

		glob->record_single_frame = false;
		glob->check_for_stop = false;
		glob->do_stop = false;
		CheckDlgButton(IDC_RADIO_STOP_RF, BST_CHECKED);

		if (tmp_num_frames <= 0)
		{
			glob->EnableDisableUserInterfaceControls();
			ret = -2;
			break;
		}

		SCAN_STATE tmp_scan_state = glob->GetScanState();
		CINE_STATE tmp_cine_state = glob->GetCineState();

		if (tmp_scan_state == SCAN_STATE_RUN)
		{
			glob->number_of_frames_to_record = tmp_num_frames;
			glob->StartRfWrite();
			glob->record_n_frames = true;
			glob->EnableDisableUserInterfaceControls();
		}
		else
		{
			if (tmp_cine_state != CINE_STATE_PLAY)
			{
				INT64 position;
				INT64 start;
				INT64 end;
				glob->GetCinePositions(position, start, end);

				if ((position + tmp_num_frames - 1) <= end)
				{
					glob->number_of_frames_to_record = tmp_num_frames;

					if (glob->channel_data == false)
					{
						glob->StartRfWrite();
						glob->record_n_frames = true;
						for (int i = 0; i < tmp_num_frames; i++)
							glob->SetCinePosition(position + i);
					}
					else
					{
						glob->StartChWrite();
						glob->record_n_frames = true;
						for (int i = 0; i < tmp_num_frames; i++)
							glob->SetCinePosition(position + i);

					}
				}
				else
				{
					ret = -3;
					glob->record_n_frames = false;
				}
			}
			glob->UpdateCineFrameIndicator();
			glob->UpdateFrameSliderCurrent();
		}

		glob->EnableDisableUserInterfaceControls();
	} while (false);

	if (ret != 0)
		MessageBox(L"Error. Please check cine and saving frame numbers.", L"Error", MB_OK);

}

// save RF frames from-to
void CRecordingControls::OnBnClickedSaveButton()
{
	int ret = 0;
	do
	{
		int save_from = 1;
		int save_to = 1;
		CString str = L"";

		save_from_edit.GetWindowText(str);
		save_from = _wtoi(str);

		save_to_edit.GetWindowText(str);
		save_to = _wtoi(str);

		int tmp_num_frames;
		tmp_num_frames = save_to - save_from + 1;

		if ((save_from <= 0) || (save_to <= 0) || (tmp_num_frames <= 0))
		{
			ret = -1;
			break;
		}

		if (tmp_num_frames <= 0)
		{
			glob->EnableDisableUserInterfaceControls();
			ret = -2;
			break;
		}

		CINE_STATE tmp_cine_state = glob->GetCineState();
		if (tmp_cine_state == CINE_STATE_PLAY)
			glob->SetCineState(CINE_STATE_STOP);

		INT64 position;
		INT64 start;
		INT64 end;
		glob->GetCinePositions(position, start, end);

		if ((start + save_from - 1) > end)
		{
			ret = -3;
			break;
		}
		if ((start + save_to - 1) > end)
		{
			ret = -4;
			break;
		}

		glob->recorded_n_frames = 0;
		glob->record_single_frame = false;
		glob->check_for_stop = false;
		glob->do_stop = false;
		CheckDlgButton(IDC_RADIO_STOP_RF, BST_CHECKED);

		if (glob->channel_data == false)
		{
			glob->StartRfWrite();
		}
		else
		{
			glob->StartChWrite();
		}

		int old_number_of_frames_to_record;
		old_number_of_frames_to_record = glob->number_of_frames_to_record;

		glob->number_of_frames_to_record = tmp_num_frames;
		glob->record_n_frames = true;
		for (int i = 0; i < tmp_num_frames; i++)
			glob->SetCinePosition(start + save_from - 1 + i);

		glob->number_of_frames_to_record = old_number_of_frames_to_record;

		glob->UpdateCineFrameIndicator();
		glob->UpdateFrameSliderCurrent();
		glob->EnableDisableUserInterfaceControls();
	} while (false);

	if (ret != 0)
		MessageBox(L"Error. Please check cine and saving frame numbers.", L"Error", MB_OK);
}

void CRecordingControls::SetFileSizeKB(int size)
{
	TCHAR buf[MAX_PATH];
	if (size > 1024)
		swprintf_s(buf, MAX_PATH, L"File size, MB: %d", size / 1024);
	else
		swprintf_s(buf, MAX_PATH, L"File size, KB: %d", size);
	RFFileSize.SetWindowText(buf);
}

void CRecordingControls::SetRfFileName(CString str)
{
	SetDlgItemText(IDC_FILE_NAME_STATIC, str);
}
