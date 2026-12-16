
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CCDRFControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CCDRFControls, CDialogEx)

CCDRFControls::CCDRFControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_CDRF_CONTROLS, pParent), CControlSelector()
{
}

CCDRFControls::~CCDRFControls()
{
}

BOOL CCDRFControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	CheckDlgButton(IDC_RADIO_AFTER_HILBERTCD, BST_CHECKED);
	SelectorSetClientWnd(this);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_SUMCD);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_TFCCD);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_APODIZATIONCD);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_HILBERTCD);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_POSITION_UP, IDC_BUTTON_POSITION_DOWN, 0);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_POSITION_LEFT, IDC_BUTTON_POSITION_RIGHT, 0);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_SIZE_UP, IDC_BUTTON_SIZE_DOWN, 0);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_SIZE_LEFT, IDC_BUTTON_SIZE_RIGHT, 0);
	SelectorAddTwoButtonCtrl(IDC_LINE_PREV_BUTTON, IDC_LINE_NEXT_BUTTON);
	SelectorAddSlider(IDC_CD_GAIN_SLIDER, 1);
	SelectorAddTwoButtonCtrl(IDC_PS_REV_PREV_BUTTON, IDC_PS_REV_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_CDSTEERANGLE_PREV_BUTTON, IDC_CDSTEERANGLE_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_PS_PREV_BUTTON, IDC_PS_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_PRF_PREV_BUTTON, IDC_PRF_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_CDFREQ_PREV_BUTTON, IDC_CDFREQ_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_LD_PREV_BUTTON, IDC_LD_NEXT_BUTTON);
	SelectorAttachToControls();

	return TRUE;
}

void CCDRFControls::OnClose()
{
	SelectorDetachFromControls();
	__super::OnClose();
}

void CCDRFControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CCDRFControls, CDialogEx)
	ON_BN_CLICKED(IDC_RADIO_AFTER_SUMCD, &CCDRFControls::OnBnClickedRadioAfterSumCD)
	ON_BN_CLICKED(IDC_RADIO_AFTER_TFCCD, &CCDRFControls::OnBnClickedRadioAfterTfcCD)
	ON_BN_CLICKED(IDC_RADIO_AFTER_APODIZATIONCD, &CCDRFControls::OnBnClickedRadioAfterApodizationCD)
	ON_BN_CLICKED(IDC_RADIO_AFTER_HILBERTCD, &CCDRFControls::OnBnClickedRadioAfterHilbertCD)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_UP, &CCDRFControls::OnBnClickedButtonPositionUp)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_DOWN, &CCDRFControls::OnBnClickedButtonPositionDown)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_LEFT, &CCDRFControls::OnBnClickedButtonPositionLeft)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_RIGHT, &CCDRFControls::OnBnClickedButtonPositionRight)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_UP, &CCDRFControls::OnBnClickedButtonSizeUp)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_DOWN, &CCDRFControls::OnBnClickedButtonSizeDown)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_LEFT, &CCDRFControls::OnBnClickedButtonSizeLeft)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_RIGHT, &CCDRFControls::OnBnClickedButtonSizeRight)
	ON_BN_CLICKED(IDC_LINE_PREV_BUTTON, &CCDRFControls::OnBnClickedLinePrevButton)
	ON_BN_CLICKED(IDC_LINE_NEXT_BUTTON, &CCDRFControls::OnBnClickedLineNextButton)
	ON_BN_CLICKED(IDC_PRF_PREV_BUTTON, &CCDRFControls::OnBnClickedPrfPrevButton)
	ON_BN_CLICKED(IDC_PRF_NEXT_BUTTON, &CCDRFControls::OnBnClickedPrfNextButton)
	ON_BN_CLICKED(IDC_PS_PREV_BUTTON, &CCDRFControls::OnBnClickedPsPrevButton)
	ON_BN_CLICKED(IDC_PS_NEXT_BUTTON, &CCDRFControls::OnBnClickedPsNextButton)
	ON_BN_CLICKED(IDC_LD_PREV_BUTTON, &CCDRFControls::OnBnClickedLdPrevButton)
	ON_BN_CLICKED(IDC_LD_NEXT_BUTTON, &CCDRFControls::OnBnClickedLdNextButton)
	ON_BN_CLICKED(IDC_CDFREQ_PREV_BUTTON, &CCDRFControls::OnBnClickedCdfreqPrevButton)
	ON_BN_CLICKED(IDC_CDFREQ_NEXT_BUTTON, &CCDRFControls::OnBnClickedCdfreqNextButton)
	ON_WM_HSCROLL()
	ON_WM_MOUSEMOVE()
	ON_WM_PAINT()
	ON_WM_MOUSEWHEEL()
	ON_BN_CLICKED(IDC_PS_REV_PREV_BUTTON, &CCDRFControls::OnBnClickedPsRevPrevButton)
	ON_BN_CLICKED(IDC_PS_REV_NEXT_BUTTON, &CCDRFControls::OnBnClickedPsRevNextButton)
	ON_BN_CLICKED(IDC_CDSTEERANGLE_PREV_BUTTON, &CCDRFControls::OnBnClickedCdsteeranglePrevButton)
	ON_BN_CLICKED(IDC_CDSTEERANGLE_NEXT_BUTTON, &CCDRFControls::OnBnClickedCdsteerangleNextButton)
END_MESSAGE_MAP()

void CCDRFControls::OnMouseMove(UINT nFlags, CPoint point)
{
	SelectorOnMouseMove(nFlags, point);

	CDialogEx::OnMouseMove(nFlags, point);
}

BOOL CCDRFControls::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if (SelectorOnMouseWheel(nFlags, zDelta, pt))
		return 0;
	return CDialogEx::OnMouseWheel(nFlags, zDelta, pt);
}

BOOL CCDRFControls::PreTranslateMessage(MSG* pMsg)
{
	if (SelectorPreTranslateMessage(pMsg))
		return TRUE;
	return FALSE;
}

// process messages from sliders
void CCDRFControls::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	SelectorOnHScroll(nSBCode, nPos, pScrollBar);
}

void CCDRFControls::OnPaint()
{
	CPaintDC dc(this);
	SelectorOnPaint(dc);
}

// return true if further processing is not required
bool CCDRFControls::ProcessControlCommand(int id, int dx)
{
	if (glob == NULL)
		return false;

	if (id == IDC_RADIO_AFTER_SUMCD)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"CD RF Data: After sum");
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
			glob->WriteToLog(L"CD RF Data: After TFC filter");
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
			glob->WriteToLog(L"CD RF Data: After apodization");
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
			glob->WriteToLog(L"CD RF Data: After Hilbert transform");
			glob->SetCdPwRfDataSourceByPointId(4);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
		}
		return true;
	}

	if ((id == IDC_BUTTON_POSITION_UP) || (id == IDC_BUTTON_POSITION_DOWN))
	{
		glob->CD_WindowMove(0, dx);
		glob->CD_LineUpdateGUI();
		return true;
	}

	if ((id == IDC_BUTTON_POSITION_LEFT) || (id == IDC_BUTTON_POSITION_RIGHT))
	{
		glob->CD_WindowMove(dx, 0);
		glob->CD_LineUpdateGUI();
		return true;
	}

	if ((id == IDC_BUTTON_SIZE_UP) || (id == IDC_BUTTON_SIZE_DOWN))
	{
		glob->CD_WindowSize(0, dx);
		glob->CD_LineUpdateGUI();
		return true;
	}

	if ((id == IDC_BUTTON_SIZE_LEFT) || (id == IDC_BUTTON_SIZE_RIGHT))
	{
		glob->CD_WindowSize(dx, 0);
		glob->CD_LineUpdateGUI();
		return true;
	}

	if ((id == IDC_LINE_PREV_BUTTON) || (id == IDC_LINE_NEXT_BUTTON))
	{
		glob->CD_LineMove(dx);
		glob->CD_LineUpdateGUI();
		return true;
	}
	if ((id == IDC_PRF_PREV_BUTTON) || (id == IDC_PRF_NEXT_BUTTON))
	{

		glob->CD_PRF_Set(dx);
		glob->CD_PRFUpdateGUI();
		return true;
	}
	if ((id == IDC_PS_PREV_BUTTON) || (id == IDC_PS_NEXT_BUTTON))
	{

		glob->CD_PacketSize_Set(dx);
		glob->CD_PacketSizeUpdateGUI();
		return true;
	}
	if ((id == IDC_LD_PREV_BUTTON) || (id == IDC_LD_NEXT_BUTTON))
	{

		glob->CD_LinesDensity_Set(dx);
		glob->CD_LinesDensityUpdateGUI();
		return true;
	}
	if ((id == IDC_CDFREQ_PREV_BUTTON) || (id == IDC_CDFREQ_NEXT_BUTTON))
	{

		glob->CD_Frequency_Set(dx);
		glob->CD_FrequencyUpdateGUI();
		return true;
	}
	if (id == IDC_CD_GAIN_SLIDER)
	{
		glob->CD_GainSetByIdx(dx);
		glob->CD_GainUpdateGUI();
		return true;
	}
	if ((id == IDC_PS_REV_PREV_BUTTON) || (id == IDC_PS_REV_NEXT_BUTTON))
	{
		glob->CD_PacketSelect(dx);
		glob->CD_PacketIndexUpdateGUI();
		return true;
	}

	if ((id == IDC_CDSTEERANGLE_PREV_BUTTON) || (id == IDC_CDSTEERANGLE_NEXT_BUTTON))
	{
		glob->CD_SteeringAngleSetPrevNext(dx);
		glob->CD_SteeringAngleUpdateGUI();
		return true;
	}

	return true;
}
// ---------------------------------------------------------

void CCDRFControls::OnBnClickedRadioAfterSumCD()
{
	ProcessControlCommand(IDC_RADIO_AFTER_SUMCD, (IsDlgButtonChecked(IDC_RADIO_AFTER_SUMCD) == BST_CHECKED) ? 1 : -1);
	if (glob)
		glob->EnableDisableUserInterfaceControls();
}

void CCDRFControls::OnBnClickedRadioAfterTfcCD()
{
	ProcessControlCommand(IDC_RADIO_AFTER_TFCCD, (IsDlgButtonChecked(IDC_RADIO_AFTER_TFCCD) == BST_CHECKED) ? 1 : -1);
	if (glob)
		glob->EnableDisableUserInterfaceControls();
}

void CCDRFControls::OnBnClickedRadioAfterApodizationCD()
{
	ProcessControlCommand(IDC_RADIO_AFTER_APODIZATIONCD, (IsDlgButtonChecked(IDC_RADIO_AFTER_APODIZATIONCD) == BST_CHECKED) ? 1 : -1);
	if (glob)
		glob->EnableDisableUserInterfaceControls();
}

void CCDRFControls::OnBnClickedRadioAfterHilbertCD()
{
	ProcessControlCommand(IDC_RADIO_AFTER_HILBERTCD, (IsDlgButtonChecked(IDC_RADIO_AFTER_HILBERTCD) == BST_CHECKED) ? 1 : -1);
	if (glob)
		glob->EnableDisableUserInterfaceControls();
}


void CCDRFControls::CDRfDataSourcePointUpdateGui()
{
	if (glob == NULL)
		return;

	int id = glob->GetCdRfDataSourceByPointId();

	if (id != 1)
		CheckDlgButton(IDC_RADIO_AFTER_SUMCD, BST_UNCHECKED);
	if (id != 2)
		CheckDlgButton(IDC_RADIO_AFTER_TFCCD, BST_UNCHECKED);
	if (id != 3)
		CheckDlgButton(IDC_RADIO_AFTER_APODIZATIONCD, BST_UNCHECKED);
	if (id != 4)
		CheckDlgButton(IDC_RADIO_AFTER_HILBERTCD, BST_UNCHECKED);


	if (id == 1)
		CheckDlgButton(IDC_RADIO_AFTER_SUMCD, BST_CHECKED);
	else if (id == 2)
		CheckDlgButton(IDC_RADIO_AFTER_TFCCD, BST_CHECKED);
	else if (id == 3)
		CheckDlgButton(IDC_RADIO_AFTER_APODIZATIONCD, BST_CHECKED);
	else if (id == 4)
		CheckDlgButton(IDC_RADIO_AFTER_HILBERTCD, BST_CHECKED);


	SetDlgItemText(IDC_RADIO_AFTER_SUMCD, L"Beamformer output (I, 16 bit)");
	SetDlgItemText(IDC_RADIO_AFTER_TFCCD, L"TFC filter output (I, 16 bit)");
	SetDlgItemText(IDC_RADIO_AFTER_APODIZATIONCD, L"Angle apodization output (I, 16 bit)");
	SetDlgItemText(IDC_RADIO_AFTER_HILBERTCD, L"Hilbert transform output (I+Q, 16 bit + 16 bit)");

	glob->UpdateIScaleGUI();
	glob->UpdateQScaleGUI();
}

// ---------------------------------------------------------

// RF window position up
void CCDRFControls::OnBnClickedButtonPositionUp()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_UP, -1);
}

// RF window position down
void CCDRFControls::OnBnClickedButtonPositionDown()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_DOWN, 1);
}

// RF window position left
void CCDRFControls::OnBnClickedButtonPositionLeft()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_LEFT, -1);
}

// RF window position right
void CCDRFControls::OnBnClickedButtonPositionRight()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_RIGHT, 1);
}

// ---------------------------------------------------------

// RF window size up
void CCDRFControls::OnBnClickedButtonSizeUp()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_UP, 1);
}

// RF window size down
void CCDRFControls::OnBnClickedButtonSizeDown()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_DOWN, -1);
}

// RF window size left
void CCDRFControls::OnBnClickedButtonSizeLeft()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_LEFT, -1);
}

// RF window size right
void CCDRFControls::OnBnClickedButtonSizeRight()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_RIGHT, 1);
}

// ---------------------------------------------------------

// previous RF scan line
void CCDRFControls::OnBnClickedLinePrevButton()
{
	ProcessControlCommand(IDC_LINE_PREV_BUTTON, -1);
}

// next RF scan line
void CCDRFControls::OnBnClickedLineNextButton()
{
	ProcessControlCommand(IDC_LINE_NEXT_BUTTON, 1);
}

void CCDRFControls::CD_LineUpdateGui()
{
	if (glob == NULL)
		return;

	CString str = L"CD Scan Line: -/-";

	int tmp_current = 0;
	int tmp_total = 0;

	glob->CD_LineGet2(tmp_current, tmp_total);

	str.Format(L"CD Scan Line: %d/%d", tmp_current, tmp_total);

	SetDlgItemText(IDC_CDRF_LINE, str);
}
void CCDRFControls::CD_PacketRevUpdateGui()
{
	if (glob == NULL)
		return;

	CString str = L"CD Packet: -/-";

	int tmp_current = 0;
	int tmp_total = 0;

	glob->CD_PacketGet2(tmp_current, tmp_total);

	str.Format(L"CD Packet: %d/%d", tmp_current, tmp_total);

	SetDlgItemText(IDC_CDPACKET, str);
}

// -------------------------------------------------------- -

void CCDRFControls::EnableDisableUserInterfaceControls(BOOL activeCDRF)
{
	if (glob == NULL)
		return;

	BOOL is_run = glob->IsRun();
	BOOL have_cdrf = glob->HaveCdRf();

	ULONG scan_mode = SCAN_MODE_UNKNOWN;
	glob->EnableCtrl(this, IDC_RADIO_AFTER_SUMCD, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_TFCCD, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_APODIZATIONCD, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_HILBERTCD, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_UP, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_LEFT, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_RIGHT, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_DOWN, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_UP, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_LEFT, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_RIGHT, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_DOWN, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_LINE_PREV_BUTTON, have_cdrf && activeCDRF);
	glob->EnableCtrl(this, IDC_LINE_NEXT_BUTTON, have_cdrf && activeCDRF);
	glob->EnableCtrl(this, IDC_PRF_PREV_BUTTON, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_PRF_NEXT_BUTTON, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_PS_PREV_BUTTON, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_PS_NEXT_BUTTON, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_LD_PREV_BUTTON, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_LD_NEXT_BUTTON, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_CDFREQ_PREV_BUTTON, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_CDFREQ_NEXT_BUTTON, have_cdrf && is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_CD_GAIN_SLIDER, have_cdrf & is_run && activeCDRF);
	glob->EnableCtrl(this, IDC_PS_REV_PREV_BUTTON, have_cdrf && activeCDRF);
	glob->EnableCtrl(this, IDC_PS_REV_NEXT_BUTTON, have_cdrf && activeCDRF);

	bool angle_ctrl_is = 0;
	if (glob->cd_steering_angle_ctrl)
		angle_ctrl_is = 1;

	glob->EnableCtrl(this, IDC_CDSTEERANGLE_PREV_BUTTON, have_cdrf & is_run && activeCDRF && angle_ctrl_is);
	glob->EnableCtrl(this, IDC_CDSTEERANGLE_NEXT_BUTTON, have_cdrf & is_run && activeCDRF && angle_ctrl_is);
}
void CCDRFControls::OnBnClickedPrfPrevButton()
{
	ProcessControlCommand(IDC_PRF_PREV_BUTTON, -1);
}
void CCDRFControls::OnBnClickedPrfNextButton()
{
	ProcessControlCommand(IDC_PRF_NEXT_BUTTON, 1);
}
void CCDRFControls::OnBnClickedPsPrevButton()
{
	ProcessControlCommand(IDC_PS_PREV_BUTTON, -1);
}
void CCDRFControls::OnBnClickedPsNextButton()
{
	ProcessControlCommand(IDC_PS_NEXT_BUTTON, 1);
}
void CCDRFControls::OnBnClickedLdPrevButton()
{
	ProcessControlCommand(IDC_LD_PREV_BUTTON, -1);
}
void CCDRFControls::OnBnClickedLdNextButton()
{
	ProcessControlCommand(IDC_LD_NEXT_BUTTON, 1);
}
void CCDRFControls::OnBnClickedCdfreqPrevButton()
{
	ProcessControlCommand(IDC_CDFREQ_PREV_BUTTON, -1);
}
void CCDRFControls::OnBnClickedCdfreqNextButton()
{
	ProcessControlCommand(IDC_CDFREQ_NEXT_BUTTON, 1);
}
void CCDRFControls::CD_PRFUpdateGUI()
{
	if (glob == NULL)
		return;

	LONG val;
	CString str;
	glob->CD_PRF_Get(val);
	str.Format(L"%d Hz", val);
	SetDlgItemText(IDC_PRF_VALUE, str);
}
void CCDRFControls::CD_PacketSizeUpdateGUI()
{
	if (glob == NULL)
		return;

	LONG val;
	CString str;
	glob->CD_PacketSize_Get(val);
	str.Format(L"%d", val);
	SetDlgItemText(IDC_PACKETSIZE_VALUE, str);
}
void CCDRFControls::CD_LinesDensityUpdateGUI()
{
	if (glob == NULL)
		return;

	LONG val;
	CString str;
	glob->CD_LinesDensity_Get(val);
	str.Format(L"%d", val);
	SetDlgItemText(IDC_LINESDENSITY_VALUE, str);
}
void CCDRFControls::CD_FrequencyUpdateGUI()
{
	if (glob == NULL)
		return;

	LONG val;
	CString str;
	glob->CD_Frequency_Get(val);
	str.Format(L"%.2f MHz", (float)val / 1000000.0f);
	SetDlgItemText(IDC_CDFREQ_VALUE, str);
}
void CCDRFControls::CD_GainUpdateGUI()
{
	if (glob == NULL) return;

	LONG val_cur = 0;
	LONG val_count = 0;
	LONG val_idx = 0;
	glob->CD_GainGet3(val_cur, val_count, val_idx);

	CString str;
	str.Format(L"%d %%", val_cur);
	SetDlgItemText(IDC_CD_GAIN_STATIC, str);

	HWND hslider = NULL;
	hslider = (HWND)(*(GetDlgItem(IDC_CD_GAIN_SLIDER)));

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
void CCDRFControls::OnBnClickedPsRevPrevButton()
{
	ProcessControlCommand(IDC_PS_REV_PREV_BUTTON, -1);
}

void CCDRFControls::OnBnClickedPsRevNextButton()
{
	ProcessControlCommand(IDC_PS_REV_NEXT_BUTTON, 1);
}

void CCDRFControls::OnBnClickedCdsteeranglePrevButton()
{
	ProcessControlCommand(IDC_CDSTEERANGLE_PREV_BUTTON, -1);
}

void CCDRFControls::OnBnClickedCdsteerangleNextButton()
{
	ProcessControlCommand(IDC_CDSTEERANGLE_NEXT_BUTTON, 1);
}
void CCDRFControls::CD_SteeringAngleUpdateGUI()
{
	if (glob == NULL)
		return;

	int val;
	CString str;
	glob->CD_SteeringAngleGet(val);
	str.Format(L"%.1f", (float)val);
	SetDlgItemText(IDC_CDSTEERANGLE_VALUE, str);
}