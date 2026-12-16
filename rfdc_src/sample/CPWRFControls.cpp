
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CPWRFControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CPWRFControls, CDialogEx)

CPWRFControls::CPWRFControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_PWRF_CONTROLS, pParent), CControlSelector()
{
}

CPWRFControls::~CPWRFControls()
{
}

BOOL CPWRFControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	CheckDlgButton(IDC_RADIO_AFTER_HILBERTCD, BST_CHECKED);
	SelectorSetClientWnd(this);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_SUMCD);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_TFCCD);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_APODIZATIONCD);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_HILBERTCD);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_POSITION_UPPW, IDC_BUTTON_POSITION_DOWNPW, 0);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_POSITION_LEFTPW, IDC_BUTTON_POSITION_RIGHTPW, 0);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_SIZE_UPPW, IDC_BUTTON_SIZE_DOWNPW, 0);
	SelectorAddSlider(IDC_PW_GAIN_SLIDER, 1);
	SelectorAddTwoButtonCtrl(IDC_PWSTEERANGLE_PREV_BUTTON, IDC_PWSTEERANGLE_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_PWFREQ_PREV_BUTTON, IDC_PWFREQ_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_PRF_PREV_BUTTONPW, IDC_PWFREQ_NEXT_BUTTON);
	SelectorAttachToControls();
	return TRUE;
}

void CPWRFControls::OnClose()
{
	SelectorDetachFromControls();
	__super::OnClose();
}

void CPWRFControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CPWRFControls, CDialogEx)

	ON_BN_CLICKED(IDC_BUTTON_POSITION_UPPW, &CPWRFControls::OnBnClickedButtonPositionUpPw)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_DOWNPW, &CPWRFControls::OnBnClickedButtonPositionDownPw)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_LEFTPW, &CPWRFControls::OnBnClickedButtonPositionLeftPw)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_RIGHTPW, &CPWRFControls::OnBnClickedButtonPositionRightPw)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_UPPW, &CPWRFControls::OnBnClickedButtonSizeUpPw)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_DOWNPW, &CPWRFControls::OnBnClickedButtonSizeDownPw)
	ON_BN_CLICKED(IDC_PRF_PREV_BUTTONPW, &CPWRFControls::OnBnClickedPrfPrevButtonPw)
	ON_BN_CLICKED(IDC_PRF_NEXT_BUTTONPW, &CPWRFControls::OnBnClickedPrfNextButtonPw)
	ON_BN_CLICKED(IDC_PWFREQ_PREV_BUTTON, &CPWRFControls::OnBnClickedPwfreqPrevButton)
	ON_BN_CLICKED(IDC_PWFREQ_NEXT_BUTTON, &CPWRFControls::OnBnClickedPwfreqNextButton)
	ON_WM_HSCROLL()
	ON_WM_MOUSEMOVE()
	ON_WM_PAINT()
	ON_WM_MOUSEWHEEL()
	ON_BN_CLICKED(IDC_PWSTEERANGLE_PREV_BUTTON, &CPWRFControls::OnBnClickedPwsteeranglePrevButton)
	ON_BN_CLICKED(IDC_PWSTEERANGLE_NEXT_BUTTON, &CPWRFControls::OnBnClickedPwsteerangleNextButton)
	ON_BN_CLICKED(IDC_RADIO_AFTER_SUMCD, &CPWRFControls::OnBnClickedRadioAfterSumcd)
	ON_BN_CLICKED(IDC_RADIO_AFTER_APODIZATIONCD, &CPWRFControls::OnBnClickedRadioAfterApodizationcd)
	ON_BN_CLICKED(IDC_RADIO_AFTER_HILBERTCD, &CPWRFControls::OnBnClickedRadioAfterHilbertcd)
	ON_BN_CLICKED(IDC_RADIO_AFTER_TFCCD, &CPWRFControls::OnBnClickedRadioAfterTfccd)
END_MESSAGE_MAP()

void CPWRFControls::OnMouseMove(UINT nFlags, CPoint point)
{
	SelectorOnMouseMove(nFlags, point);

	CDialogEx::OnMouseMove(nFlags, point);
}

BOOL CPWRFControls::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if (SelectorOnMouseWheel(nFlags, zDelta, pt))
		return 0;
	return CDialogEx::OnMouseWheel(nFlags, zDelta, pt);
}

BOOL CPWRFControls::PreTranslateMessage(MSG* pMsg)
{
	if (SelectorPreTranslateMessage(pMsg))
		return TRUE;
	return FALSE;
}

// process messages from sliders
void CPWRFControls::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	SelectorOnHScroll(nSBCode, nPos, pScrollBar);
}

void CPWRFControls::OnPaint()
{
	CPaintDC dc(this);
	SelectorOnPaint(dc);
}

// return true if further processing is not required
bool CPWRFControls::ProcessControlCommand(int id, int dx)
{
	if (glob == NULL)
		return false;

	if (id == IDC_RADIO_AFTER_SUMCD)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"PW RF Data: After sum");
			glob->SetCdPwRfDataSourceByPointId(1);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
		}
		return true;
	}

	if (id == IDC_RADIO_AFTER_TFCCD)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"PW RF Data: After TFC filter");
			glob->SetCdPwRfDataSourceByPointId(2);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
		}
		return true;
	}

	if (id == IDC_RADIO_AFTER_APODIZATIONCD)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"PW RF Data: After apodization");
			glob->SetCdPwRfDataSourceByPointId(3);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
		}
		return true;
	}

	if (id == IDC_RADIO_AFTER_HILBERTCD)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"PW RF Data: After Hilbert transform");
			glob->SetCdPwRfDataSourceByPointId(4);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
		}
		return true;
	}

	if ((id == IDC_BUTTON_POSITION_UPPW) || (id == IDC_BUTTON_POSITION_DOWNPW))
	{
		glob->PW_SampleVolumeMove(dx);
		glob->PW_SVUpdateGUI();
		return true;
	}

	if ((id == IDC_BUTTON_POSITION_LEFTPW) || (id == IDC_BUTTON_POSITION_RIGHTPW))
	{
		glob->PW_LineSetPrevNext(dx);
		return true;
	}

	if ((id == IDC_BUTTON_SIZE_UPPW) || (id == IDC_BUTTON_SIZE_DOWNPW))
	{
		glob->PW_SampleVolumeSize(dx);
		glob->PW_SVUpdateGUI();
		return true;
	}

	if ((id == IDC_PRF_PREV_BUTTONPW) || (id == IDC_PRF_NEXT_BUTTONPW))
	{

		glob->PW_PRF_Set(dx);
		glob->PW_PRFUpdateGUI();
		return true;
	}

	if ((id == IDC_PWFREQ_PREV_BUTTON) || (id == IDC_PWFREQ_NEXT_BUTTON))
	{

		glob->PW_Frequency_Set(dx);
		glob->PW_FrequencyUpdateGUI();
		return true;
	}
	if (id == IDC_PW_GAIN_SLIDER)
	{
		glob->PW_GainSetByIdx(dx);
		glob->PW_GainUpdateGUI();
		return true;
	}

	if ((id == IDC_PWSTEERANGLE_PREV_BUTTON) || (id == IDC_PWSTEERANGLE_NEXT_BUTTON))
	{
		glob->PW_SteeringAngleSetPrevNext(dx);
		glob->PW_SteeringAngleUpdateGUI();
		return true;
	}

	return true;
}
// ---------------------------------------------------------
void CPWRFControls::OnBnClickedButtonPositionUpPw()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_UPPW, -1);
}

void CPWRFControls::OnBnClickedButtonPositionDownPw()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_DOWNPW, 1);
}

void CPWRFControls::OnBnClickedButtonPositionLeftPw()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_LEFTPW, -1);
}

void CPWRFControls::OnBnClickedButtonPositionRightPw()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_RIGHTPW, 1);
}

// ---------------------------------------------------------
void CPWRFControls::OnBnClickedButtonSizeUpPw()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_UPPW, 1);
}

void CPWRFControls::OnBnClickedButtonSizeDownPw()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_DOWNPW, -1);
}
// -------------------------------------------------------- -

void CPWRFControls::EnableDisableUserInterfaceControls(BOOL activePWRF)
{
	if (glob == NULL)
		return;

	BOOL is_run = glob->IsRun();
	BOOL have_pwrf = glob->HavePwRf();

	glob->EnableCtrl(this, IDC_RADIO_AFTER_SUMCD, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_TFCCD, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_APODIZATIONCD, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_HILBERTCD, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_UPPW, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_LEFTPW, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_RIGHTPW, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_DOWNPW, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_UPPW, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_DOWNPW, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_PRF_PREV_BUTTONPW, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_PRF_NEXT_BUTTONPW, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_PWFREQ_PREV_BUTTON, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_PWFREQ_NEXT_BUTTON, have_pwrf && is_run && activePWRF);
	glob->EnableCtrl(this, IDC_PW_GAIN_SLIDER, have_pwrf & is_run && activePWRF);

	bool angle_ctrl_is = 0;
	if (glob->pw_steering_angle_ctrl)
		angle_ctrl_is = 1;

	glob->EnableCtrl(this, IDC_PWSTEERANGLE_PREV_BUTTON, have_pwrf & is_run && activePWRF && angle_ctrl_is);
	glob->EnableCtrl(this, IDC_PWSTEERANGLE_NEXT_BUTTON, have_pwrf & is_run && activePWRF && angle_ctrl_is);
}
void CPWRFControls::OnBnClickedPrfPrevButtonPw()
{
	ProcessControlCommand(IDC_PRF_PREV_BUTTONPW, -1);
}
void CPWRFControls::OnBnClickedPrfNextButtonPw()
{
	ProcessControlCommand(IDC_PRF_NEXT_BUTTONPW, 1);
}
void CPWRFControls::OnBnClickedPwfreqPrevButton()
{
	ProcessControlCommand(IDC_PWFREQ_PREV_BUTTON, -1);
}
void CPWRFControls::OnBnClickedPwfreqNextButton()
{
	ProcessControlCommand(IDC_PWFREQ_NEXT_BUTTON, 1);
}
void CPWRFControls::PW_PRFUpdateGUI()
{
	if (glob == NULL)
		return;

	LONG val;
	CString str;
	glob->PW_PRF_Get(val);
	str.Format(L"%d Hz", val);
	SetDlgItemText(IDC_PRF_VALUEPW, str);
}

void CPWRFControls::PW_FrequencyUpdateGUI()
{
	if (glob == NULL)
		return;

	LONG val;
	CString str;
	glob->PW_Frequency_Get(val);
	str.Format(L"%.2f MHz", (float)val / 1000000.0f);
	SetDlgItemText(IDC_PWFREQ_VALUE, str);
}
void CPWRFControls::PW_GainUpdateGUI()
{
	if (glob == NULL) return;

	LONG val_cur = 0;
	LONG val_count = 0;
	LONG val_idx = 0;
	glob->PW_GainGet3(val_cur, val_count, val_idx);

	CString str;
	str.Format(L"%d %%", val_cur);
	SetDlgItemText(IDC_PW_GAIN_STATIC, str);

	HWND hslider = NULL;
	hslider = (HWND)(*(GetDlgItem(IDC_PW_GAIN_SLIDER)));

	int tmp_page;
	tmp_page = (int)::SendMessage(hslider, TBM_GETPAGESIZE, 0L, 0L);
	if (tmp_page != 1)
		::SendMessage(hslider, TBM_SETPAGESIZE, 0, 1);

	int tmp_min, tmp_max;
	tmp_min = (int)::SendMessage(hslider, TBM_GETRANGEMIN, 0L, 0L);
	tmp_max = (int)::SendMessage(hslider, TBM_GETRANGEMAX, 0L, 0L);

	if ((tmp_min != 0) || (tmp_max != val_count - 1))
		::SendMessage(hslider, TBM_SETRANGE, TRUE, (LPARAM)MAKELONG(0, val_count - 1));

	// perform asynchronous trackbar update in order to avoid locking
	if (val_idx >= 0)
	{
		int tmp_pos;
		tmp_pos = (int)::SendMessage(hslider, TBM_GETPOS, 0, 0);
		if (val_idx != tmp_pos)
			::PostMessage(hslider, TBM_SETPOS, 1, val_idx);
	}
}

void CPWRFControls::OnBnClickedPwsteeranglePrevButton()
{
	ProcessControlCommand(IDC_PWSTEERANGLE_PREV_BUTTON, -1);
}

void CPWRFControls::OnBnClickedPwsteerangleNextButton()
{
	ProcessControlCommand(IDC_PWSTEERANGLE_NEXT_BUTTON, 1);
}
void CPWRFControls::PW_SteeringAngleUpdateGUI()
{
	if (glob == NULL)
		return;

	int val;
	CString str;
	glob->PW_SteeringAngleGet(val);
	str.Format(L"%.1f", (float)val);
	SetDlgItemText(IDC_PWSTEERANGLE_VALUE, str);
}

void CPWRFControls::PW_SVUpdateGui()
{
	if (glob == NULL)
		return;

	int val;
	CString str;
	glob->PW_SampleVolumeGet(val);
	str.Format(L"%d mm", val);
	SetDlgItemText(IDC_SV_VALUE, str);
}
void CPWRFControls::OnBnClickedRadioAfterSumcd()
{
	ProcessControlCommand(IDC_RADIO_AFTER_SUMCD, (IsDlgButtonChecked(IDC_RADIO_AFTER_SUMCD) == BST_CHECKED) ? 1 : -1);
	if (glob)
		glob->EnableDisableUserInterfaceControls();
}

void CPWRFControls::OnBnClickedRadioAfterApodizationcd()
{
	ProcessControlCommand(IDC_RADIO_AFTER_APODIZATIONCD, (IsDlgButtonChecked(IDC_RADIO_AFTER_APODIZATIONCD) == BST_CHECKED) ? 1 : -1);
	if (glob)
		glob->EnableDisableUserInterfaceControls();
}

void CPWRFControls::OnBnClickedRadioAfterHilbertcd()
{
	ProcessControlCommand(IDC_RADIO_AFTER_HILBERTCD, (IsDlgButtonChecked(IDC_RADIO_AFTER_HILBERTCD) == BST_CHECKED) ? 1 : -1);
	if (glob)
		glob->EnableDisableUserInterfaceControls();
}

void CPWRFControls::OnBnClickedRadioAfterTfccd()
{
	ProcessControlCommand(IDC_RADIO_AFTER_TFCCD, (IsDlgButtonChecked(IDC_RADIO_AFTER_TFCCD) == BST_CHECKED) ? 1 : -1);
	if (glob)
		glob->EnableDisableUserInterfaceControls();
}
