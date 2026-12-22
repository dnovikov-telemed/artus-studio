
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CRFControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CRFControls, CDialogEx)

CRFControls::CRFControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_RF_CONTROLS, pParent), CControlSelector()
	, sampling_rate_update_gui_in_progress(false)
{
}

CRFControls::~CRFControls()
{
}

BOOL CRFControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	CheckDlgButton(IDC_RADIO_AFTER_HILBERT, BST_CHECKED);
	CheckDlgButton(IDC_SAMPLING_PERIOD_AUTO_RADIO, BST_CHECKED);

	SelectorSetClientWnd(this);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_SUM);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_TFC);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_APODIZATION);
	SelectorAddRadiobutton(IDC_RADIO_AFTER_HILBERT);
	SelectorAddRadiobutton(IDC_RADIO_CHANNEL);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_POSITION_UP, IDC_BUTTON_POSITION_DOWN, 0);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_POSITION_LEFT, IDC_BUTTON_POSITION_RIGHT, 0);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_SIZE_UP, IDC_BUTTON_SIZE_DOWN, 0);
	SelectorAddTwoButtonCtrl(IDC_BUTTON_SIZE_LEFT, IDC_BUTTON_SIZE_RIGHT, 0);
	SelectorAddTwoButtonCtrl(IDC_LINE_PREV_BUTTON, IDC_LINE_NEXT_BUTTON);
	SelectorAddRadiobutton(IDC_SAMPLING_PERIOD_AUTO_RADIO);
	SelectorAddRadiobutton(IDC_SAMPLING_PERIOD_MANUAL_RADIO);
	SelectorAttachToControls();

	return TRUE;
}

void CRFControls::OnClose()
{
	SelectorDetachFromControls();
	__super::OnClose();
}

void CRFControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_SAMPLING_PERIOD_MANUAL_COMBO, m_sampling_period_combo);
}

BEGIN_MESSAGE_MAP(CRFControls, CDialogEx)
	ON_BN_CLICKED(IDC_RADIO_AFTER_SUM, &CRFControls::OnBnClickedRadioAfterSum)
	ON_BN_CLICKED(IDC_RADIO_AFTER_TFC, &CRFControls::OnBnClickedRadioAfterTfc)
	ON_BN_CLICKED(IDC_RADIO_AFTER_APODIZATION, &CRFControls::OnBnClickedRadioAfterApodization)
	ON_BN_CLICKED(IDC_RADIO_AFTER_HILBERT, &CRFControls::OnBnClickedRadioAfterHilbert)
	ON_BN_CLICKED(IDC_RADIO_CHANNEL, &CRFControls::OnBnClickedRadioChannel)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_UP, &CRFControls::OnBnClickedButtonPositionUp)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_DOWN, &CRFControls::OnBnClickedButtonPositionDown)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_LEFT, &CRFControls::OnBnClickedButtonPositionLeft)
	ON_BN_CLICKED(IDC_BUTTON_POSITION_RIGHT, &CRFControls::OnBnClickedButtonPositionRight)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_UP, &CRFControls::OnBnClickedButtonSizeUp)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_DOWN, &CRFControls::OnBnClickedButtonSizeDown)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_LEFT, &CRFControls::OnBnClickedButtonSizeLeft)
	ON_BN_CLICKED(IDC_BUTTON_SIZE_RIGHT, &CRFControls::OnBnClickedButtonSizeRight)
	ON_BN_CLICKED(IDC_LINE_PREV_BUTTON, &CRFControls::OnBnClickedLinePrevButton)
	ON_BN_CLICKED(IDC_LINE_NEXT_BUTTON, &CRFControls::OnBnClickedLineNextButton)
	ON_BN_CLICKED(IDC_SAMPLING_PERIOD_AUTO_RADIO, &CRFControls::OnBnClickedSamplingPeriodAutoRadio)
	ON_BN_CLICKED(IDC_SAMPLING_PERIOD_MANUAL_RADIO, &CRFControls::OnBnClickedSamplingPeriodManualRadio)
	ON_CBN_SELCHANGE(IDC_SAMPLING_PERIOD_MANUAL_COMBO, &CRFControls::OnCbnSelchangeSamplingPeriodManualCombo)
	ON_WM_HSCROLL()
	ON_WM_MOUSEMOVE()
	ON_WM_PAINT()
	ON_WM_MOUSEWHEEL()
END_MESSAGE_MAP()

void CRFControls::OnMouseMove(UINT nFlags, CPoint point)
{
	SelectorOnMouseMove(nFlags, point);

	CDialogEx::OnMouseMove(nFlags, point);
}

BOOL CRFControls::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if (SelectorOnMouseWheel(nFlags, zDelta, pt))
		return 0;
	return CDialogEx::OnMouseWheel(nFlags, zDelta, pt);
}

BOOL CRFControls::PreTranslateMessage(MSG* pMsg)
{
	if (SelectorPreTranslateMessage(pMsg))
		return TRUE;
	return FALSE;
}

// process messages from sliders
void CRFControls::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	SelectorOnHScroll(nSBCode, nPos, pScrollBar);
}

void CRFControls::OnPaint()
{
	CPaintDC dc(this);
	SelectorOnPaint(dc);
}

// return true if further processing is not required
bool CRFControls::ProcessControlCommand(int id, int dx)
{
	if (glob == NULL)
		return false;

	if (id == IDC_RADIO_AFTER_SUM)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"RF Data: After sum");
			glob->SetRfDataSourceByPointId(1);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
		}
		return true;
	}

	if (id == IDC_RADIO_AFTER_TFC)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"RF Data: After TFC filter");
			glob->SetRfDataSourceByPointId(2);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
		}
		return true;
	}

	if (id == IDC_RADIO_AFTER_APODIZATION)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"RF Data: After apodization");
			glob->SetRfDataSourceByPointId(3);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
			glob->ScIqSourceFromRfControls(3);     // 22.12e: ACI tab "I/Q source" follows (Hilbert on PC)
		}
		return true;
	}

	if (id == IDC_RADIO_AFTER_HILBERT)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"RF Data: After Hilbert transform");
			glob->SetRfDataSourceByPointId(4);
			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
			glob->ScIqSourceFromRfControls(4);     // 22.12e: ACI tab "I/Q source" follows (device I+Q)
		}
		return true;
	}

	if (id == IDC_RADIO_CHANNEL)
	{
		if (dx > 0)
		{
			glob->WriteToLog(L"RF Data: Channel data");
			glob->SetRfDataSourceByPointId(5);

			if (glob->b_frequency_ctrl != NULL)
			{
				FREQUENCY3 val_cur;
				LONG val_idx = 0;
				LONG val_count = 0;
				glob->b_frequency_ctrl->get_Current(&val_cur);

				if (val_cur.nThiMode == 258)
				{
					IUsgValues* usg_values = NULL;
					glob->b_frequency_ctrl->get_Values(&usg_values);
					if (usg_values != NULL)
					{
						usg_values->get_Count(&val_count);

						for (LONG i1 = 0; i1 < val_count; i1++)
						{
							VARIANT item;
							FREQUENCY3* val;
							VariantInit(&item);
							usg_values->Item(i1, &item);
							val = (FREQUENCY3*)(item.pvRecord);
							if (val->nThiMode == 258)
							{
								val_idx = i1 - 1;
								break;
							}
							VariantClear(&item);
						}
						VARIANT item;
						FREQUENCY3* val;
						VariantInit(&item);
						usg_values->Item(val_idx, &item);
						val = (FREQUENCY3*)(item.pvRecord);
						glob->b_frequency_ctrl->put_Current(*val);
					}
				}
			}
			LONG val = glob->B_LinesDensityGet();
			if (val == 22)
				glob->B_LinesDensitySet(24);

			glob->UpdateIScaleGUI();
			glob->UpdateQScaleGUI();
		}
		return true;
	}

	if ((id == IDC_BUTTON_POSITION_UP) || (id == IDC_BUTTON_POSITION_DOWN))
	{
		glob->RF_WindowMove(0, dx);
		return true;
	}

	if ((id == IDC_BUTTON_POSITION_LEFT) || (id == IDC_BUTTON_POSITION_RIGHT))
	{
		glob->RF_WindowMove(dx, 0);
		return true;
	}

	if ((id == IDC_BUTTON_SIZE_UP) || (id == IDC_BUTTON_SIZE_DOWN))
	{
		glob->RF_WindowSize(0, dx);
		return true;
	}

	if ((id == IDC_BUTTON_SIZE_LEFT) || (id == IDC_BUTTON_SIZE_RIGHT))
	{
		glob->RF_WindowSize(dx, 0);
		return true;
	}

	if ((id == IDC_LINE_PREV_BUTTON) || (id == IDC_LINE_NEXT_BUTTON))
	{
		glob->RF_LineMove(dx);
		return true;
	}

	if (id == IDC_SAMPLING_PERIOD_AUTO_RADIO)
	{
		if (!sampling_rate_update_gui_in_progress)
		{
			glob->SamplingRateAutoSet(true);
			glob->EnableDisableUserInterfaceControls();
		}
		return true;
	}

	if (id == IDC_SAMPLING_PERIOD_MANUAL_RADIO)
	{
		if (!sampling_rate_update_gui_in_progress)
		{
			glob->SamplingRateAutoSet(false);
			glob->EnableDisableUserInterfaceControls();
		}
		return true;
	}

	return true;
}
// ---------------------------------------------------------

void CRFControls::OnBnClickedRadioAfterSum()
{
	ProcessControlCommand(IDC_RADIO_AFTER_SUM, (IsDlgButtonChecked(IDC_RADIO_AFTER_SUM) == BST_CHECKED) ? 1 : -1);
	glob->EnableDisableUserInterfaceControls();
	glob->draw_rf_window = true;
	glob->UpdateChannelControls();
}

void CRFControls::OnBnClickedRadioAfterTfc()
{
	ProcessControlCommand(IDC_RADIO_AFTER_TFC, (IsDlgButtonChecked(IDC_RADIO_AFTER_TFC) == BST_CHECKED) ? 1 : -1);
	glob->EnableDisableUserInterfaceControls();
	glob->draw_rf_window = true;
	glob->UpdateChannelControls();
}

void CRFControls::OnBnClickedRadioAfterApodization()
{
	ProcessControlCommand(IDC_RADIO_AFTER_APODIZATION, (IsDlgButtonChecked(IDC_RADIO_AFTER_APODIZATION) == BST_CHECKED) ? 1 : -1);
	glob->EnableDisableUserInterfaceControls();
	glob->draw_rf_window = true;
	glob->UpdateChannelControls();
}

void CRFControls::OnBnClickedRadioAfterHilbert()
{
	ProcessControlCommand(IDC_RADIO_AFTER_HILBERT, (IsDlgButtonChecked(IDC_RADIO_AFTER_HILBERT) == BST_CHECKED) ? 1 : -1);
	glob->EnableDisableUserInterfaceControls();
	glob->draw_rf_window = true;
	glob->UpdateChannelControls();
}

void CRFControls::OnBnClickedRadioChannel()
{
	ProcessControlCommand(IDC_RADIO_CHANNEL, (IsDlgButtonChecked(IDC_RADIO_CHANNEL) == BST_CHECKED) ? 1 : -1);
	glob->EnableDisableUserInterfaceControls();
	glob->UpdateChannelControls();
}

void CRFControls::RfDataSourcePointUpdateGui()
{
	if (glob == NULL)
		return;

	int id = glob->GetRfDataSourceByPointId();

	if (id != 1)
		CheckDlgButton(IDC_RADIO_AFTER_SUM, BST_UNCHECKED);
	if (id != 2)
		CheckDlgButton(IDC_RADIO_AFTER_TFC, BST_UNCHECKED);
	if (id != 3)
		CheckDlgButton(IDC_RADIO_AFTER_APODIZATION, BST_UNCHECKED);
	if (id != 4)
		CheckDlgButton(IDC_RADIO_AFTER_HILBERT, BST_UNCHECKED);
	if (id != 5)
		CheckDlgButton(IDC_RADIO_CHANNEL, BST_UNCHECKED);

	if (id == 1)
		CheckDlgButton(IDC_RADIO_AFTER_SUM, BST_CHECKED);
	else if (id == 2)
		CheckDlgButton(IDC_RADIO_AFTER_TFC, BST_CHECKED);
	else if (id == 3)
		CheckDlgButton(IDC_RADIO_AFTER_APODIZATION, BST_CHECKED);
	else if (id == 4)
		CheckDlgButton(IDC_RADIO_AFTER_HILBERT, BST_CHECKED);
	else if (id == 5)
		CheckDlgButton(IDC_RADIO_CHANNEL, BST_CHECKED);

	if (glob->using_regs_line_mode)
	{
		SetDlgItemText(IDC_RADIO_AFTER_SUM, L"Line1, Line2 interleaving");
		SetDlgItemText(IDC_RADIO_AFTER_TFC, L"-");
		SetDlgItemText(IDC_RADIO_AFTER_APODIZATION, L"-");
		SetDlgItemText(IDC_RADIO_AFTER_HILBERT, L"Line1, Line2 simultaneously");
	}
	else
	{
		SetDlgItemText(IDC_RADIO_AFTER_SUM, L"Beamformer output (I, 16 bit)");
		SetDlgItemText(IDC_RADIO_AFTER_TFC, L"TFC filter output (I, 16 bit)");
		SetDlgItemText(IDC_RADIO_AFTER_APODIZATION, L"Angle apodization output (I, 16 bit)");
		SetDlgItemText(IDC_RADIO_AFTER_HILBERT, L"Hilbert transform output (I+Q, 16 bit + 16 bit)");
	}

	glob->UpdateIScaleGUI();
	glob->UpdateQScaleGUI();
}

// ---------------------------------------------------------

// RF window position up
void CRFControls::OnBnClickedButtonPositionUp()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_UP, -1);
}

// RF window position down
void CRFControls::OnBnClickedButtonPositionDown()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_DOWN, 1);
}

// RF window position left
void CRFControls::OnBnClickedButtonPositionLeft()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_LEFT, -1);
}

// RF window position right
void CRFControls::OnBnClickedButtonPositionRight()
{
	ProcessControlCommand(IDC_BUTTON_POSITION_RIGHT, 1);
}

// ---------------------------------------------------------

// RF window size up
void CRFControls::OnBnClickedButtonSizeUp()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_UP, 1);
}

// RF window size down
void CRFControls::OnBnClickedButtonSizeDown()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_DOWN, -1);
}

// RF window size left
void CRFControls::OnBnClickedButtonSizeLeft()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_LEFT, -1);
}

// RF window size right
void CRFControls::OnBnClickedButtonSizeRight()
{
	ProcessControlCommand(IDC_BUTTON_SIZE_RIGHT, 1);
}

// ---------------------------------------------------------

// previous RF scan line
void CRFControls::OnBnClickedLinePrevButton()
{
	ProcessControlCommand(IDC_LINE_PREV_BUTTON, -1);
}

// next RF scan line
void CRFControls::OnBnClickedLineNextButton()
{
	ProcessControlCommand(IDC_LINE_NEXT_BUTTON, 1);
}

void CRFControls::RF_LineUpdateGui()
{
	if (glob == NULL)
		return;

	CString str = L"RF Scan Line: -/-";

	int tmp_current = 0;
	int tmp_total = 0;

	glob->RF_LineGet2(tmp_current, tmp_total);

	if (glob->using_regs_line_mode)
		str.Format(L"Viewing Line: %d/%d", tmp_current, tmp_total);
	else
		str.Format(L"RF Scan Line: %d/%d", tmp_current, tmp_total);

	SetDlgItemText(IDC_RF_LINE, str);
}

// ---------------------------------------------------------

void CRFControls::OnBnClickedSamplingPeriodAutoRadio()
{
	ProcessControlCommand(IDC_SAMPLING_PERIOD_AUTO_RADIO, (IsDlgButtonChecked(IDC_SAMPLING_PERIOD_AUTO_RADIO) == BST_UNCHECKED) ? 1 : -1);
}

void CRFControls::OnBnClickedSamplingPeriodManualRadio()
{
	ProcessControlCommand(IDC_SAMPLING_PERIOD_MANUAL_RADIO, (IsDlgButtonChecked(IDC_SAMPLING_PERIOD_MANUAL_RADIO) == BST_UNCHECKED) ? 1 : -1);
	OnCbnSelchangeSamplingPeriodManualCombo();
}

void CRFControls::OnCbnSelchangeSamplingPeriodManualCombo()
{
	if (glob == NULL)
		return;

	int idx = m_sampling_period_combo.GetCurSel();
	if (idx == CB_ERR)
		return;
	CString str;
	m_sampling_period_combo.GetLBText(idx, str);

	LONG val = _ttoi(str);
	glob->SamplingRateSet(val);
}

void CRFControls::RF_SamplingRateUpdateGui()
{
	if (glob == NULL)
		return;

	sampling_rate_update_gui_in_progress = true;

	CString str = L"";
	CArray<LONG> arr;
	glob->SamplingRateGetValues(arr);
	m_sampling_period_combo.ResetContent();
	for (int i1 = 0; i1 <= arr.GetUpperBound(); i1++)
	{
		if (arr[i1] != SAMPLING_RATE_AUTO_VAL)
		{
			str.Format(L"%d", arr[i1]);
			m_sampling_period_combo.AddString(str);
		}
	}

	LONG val = glob->SamplingRateGet();
	str.Format(L"%d", val);
	m_sampling_period_combo.SelectString(0, str);

	bool is_auto = glob->SamplingRateAutoGet();
	if (is_auto)
	{
		if (IsDlgButtonChecked(IDC_SAMPLING_PERIOD_AUTO_RADIO) == BST_UNCHECKED)
			CheckDlgButton(IDC_SAMPLING_PERIOD_AUTO_RADIO, BST_CHECKED);
		if (IsDlgButtonChecked(IDC_SAMPLING_PERIOD_MANUAL_RADIO) == BST_CHECKED)
			CheckDlgButton(IDC_SAMPLING_PERIOD_MANUAL_RADIO, BST_UNCHECKED);
	}
	else
	{
		if (IsDlgButtonChecked(IDC_SAMPLING_PERIOD_MANUAL_RADIO) == BST_UNCHECKED)
			CheckDlgButton(IDC_SAMPLING_PERIOD_MANUAL_RADIO, BST_CHECKED);
		if (IsDlgButtonChecked(IDC_SAMPLING_PERIOD_AUTO_RADIO) == BST_CHECKED)
			CheckDlgButton(IDC_SAMPLING_PERIOD_AUTO_RADIO, BST_UNCHECKED);
	}

	sampling_rate_update_gui_in_progress = false;
}

// ---------------------------------------------------------

void CRFControls::EnableDisableUserInterfaceControls(BOOL is_active_mode_brf)
{
	if (glob == NULL)
		return;

	BOOL is_run = glob->IsRun();
	BOOL have_rf = glob->HaveRf();
	BOOL have_ch = glob->HaveCh();

	glob->EnableCtrl(this, IDC_RADIO_AFTER_SUM, have_rf && is_run && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_TFC, have_rf && is_run && !glob->using_regs_line_mode && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_APODIZATION, have_rf && is_run && !glob->using_regs_line_mode && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_RADIO_AFTER_HILBERT, have_rf && is_run && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_RADIO_CHANNEL, glob->m_fChannelModeSupported && have_rf && is_run && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_UP, have_rf && is_run && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_LEFT, have_rf && is_run && !glob->using_regs_line_mode && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_RIGHT, have_rf && is_run && !glob->using_regs_line_mode && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_BUTTON_POSITION_DOWN, have_rf && is_run && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_UP, have_rf && is_run && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_LEFT, have_rf && is_run && !glob->using_regs_line_mode && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_RIGHT, have_rf && is_run && !glob->using_regs_line_mode && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_BUTTON_SIZE_DOWN, have_rf && is_run && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_LINE_PREV_BUTTON, have_rf && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_LINE_NEXT_BUTTON, have_rf && is_active_mode_brf);
	bool have_sampling_rate = glob->SamplingRateAvailable();
	bool is_auto = glob->SamplingRateAutoGet();
	glob->EnableCtrl(this, IDC_SAMPLING_PERIOD_AUTO_RADIO, (have_rf || have_ch) && is_run && have_sampling_rate && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_SAMPLING_PERIOD_MANUAL_RADIO, (have_rf || have_ch) && is_run && have_sampling_rate && is_active_mode_brf);
	glob->EnableCtrl(this, IDC_SAMPLING_PERIOD_MANUAL_COMBO, (have_rf || have_ch) && is_run && have_sampling_rate && !is_auto && is_active_mode_brf);

	if (glob)
	{
		glob->SamplingRateSet(glob->SamplingRateGet());
		glob->SamplingRateUpdateGUI();
	}
}
