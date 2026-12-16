
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CBControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CBControls, CDialogEx)

CBControls::CBControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_B_CONTROLS, pParent), CControlSelector()
{
}

CBControls::~CBControls()
{
}

BOOL CBControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	SelectorSetClientWnd(this);
	SelectorAddRadiobutton(IDC_RADIO_B_STANDARD);
	SelectorAddRadiobutton(IDC_RADIO_B_WIDEVIEW);
	SelectorAddRadiobutton(IDC_RADIO_B_COMPOUND);
	SelectorAddTwoButtonCtrl(IDC_WIDEVIEW_ANGLE_PREV_BUTTON, IDC_WIDEVIEW_ANGLE_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_COMPOUND_ANGLE_PREV_BUTTON, IDC_COMPOUND_ANGLE_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_COMPOUND_FRAMES_PREV_BUTTON, IDC_COMPOUND_FRAMES_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_COMPOUND_SUBFRAME_PREV_BUTTON, IDC_COMPOUND_SUBFRAME_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_STEERING_ANGLE_PREV_BUTTON, IDC_STEERING_ANGLE_NEXT_BUTTON);
	SelectorAddCheckbox(IDC_CHANGE_SCAN_DIRECTION_CHECK);
	SelectorAddTwoButtonCtrl(IDC_VIEW_AREA_PREV_BUTTON, IDC_VIEW_AREA_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_DYNAMIC_RANGE_PREV_BUTTON, IDC_DYNAMIC_RANGE_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_LINES_DENSITY_PREV_BUTTON, IDC_LINES_DENSITY_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_DEPTH_PREV_BUTTON, IDC_DEPTH_NEXT_BUTTON);
	SelectorAddSlider(IDC_B_ICONTRAST_SLIDER, 1);
	SelectorAddSlider(IDC_B_GAIN_SLIDER, 2);
	SelectorAddSlider(IDC_B_POWER_SLIDER, 1);
	SelectorAddTwoButtonCtrl(IDC_FOCUS_PREV_BUTTON, IDC_FOCUS_NEXT_BUTTON);
	SelectorAddTwoButtonCtrl(IDC_FREQUENCY_PREV_BUTTON, IDC_FREQUENCY_NEXT_BUTTON);
	SelectorAddSlider(IDC_TGC_SLIDER1, 2);
	SelectorAddSlider(IDC_TGC_SLIDER2, 2);
	SelectorAddSlider(IDC_TGC_SLIDER3, 2);
	SelectorAddSlider(IDC_TGC_SLIDER4, 2);
	SelectorAddSlider(IDC_TGC_SLIDER5, 2);
	SelectorAttachToControls();

	return TRUE;
}

void CBControls::OnClose()
{
	SelectorDetachFromControls();

	__super::OnClose();
}

void CBControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_CHANGE_SCAN_DIRECTION_CHECK, m_change_scan_direction_ctrl);
}

BEGIN_MESSAGE_MAP(CBControls, CDialogEx)
	ON_WM_HSCROLL()
	ON_BN_CLICKED(IDC_DEPTH_PREV_BUTTON, &CBControls::OnBnClickedDepthPrevButton)
	ON_BN_CLICKED(IDC_DEPTH_NEXT_BUTTON, &CBControls::OnBnClickedDepthNextButton)
	ON_BN_CLICKED(IDC_FREQUENCY_PREV_BUTTON, &CBControls::OnBnClickedBFrequencyPrevButton)
	ON_BN_CLICKED(IDC_FREQUENCY_NEXT_BUTTON, &CBControls::OnBnClickedBFrequencyNextButton)
	ON_BN_CLICKED(IDC_LINES_DENSITY_PREV_BUTTON, &CBControls::OnBnClickedBLinesDensityPrevButton)
	ON_BN_CLICKED(IDC_LINES_DENSITY_NEXT_BUTTON, &CBControls::OnBnClickedBLinesDensityNextButton)
	ON_BN_CLICKED(IDC_FOCUS_PREV_BUTTON, &CBControls::OnBnClickedBFocusPrevButton)
	ON_BN_CLICKED(IDC_FOCUS_NEXT_BUTTON, &CBControls::OnBnClickedBFocusNextButton)
	ON_BN_CLICKED(IDC_WIDEVIEW_ANGLE_PREV_BUTTON, &CBControls::OnBnClickedWideviewAnglePrevButton)
	ON_BN_CLICKED(IDC_WIDEVIEW_ANGLE_NEXT_BUTTON, &CBControls::OnBnClickedWideviewAngleNextButton)
	ON_BN_CLICKED(IDC_COMPOUND_ANGLE_PREV_BUTTON, &CBControls::OnBnClickedCompoundAnglePrevButton)
	ON_BN_CLICKED(IDC_COMPOUND_ANGLE_NEXT_BUTTON, &CBControls::OnBnClickedCompoundAngleNextButton)
	ON_BN_CLICKED(IDC_COMPOUND_FRAMES_PREV_BUTTON, &CBControls::OnBnClickedCompoundFramesPrevButton)
	ON_BN_CLICKED(IDC_COMPOUND_FRAMES_NEXT_BUTTON, &CBControls::OnBnClickedCompoundFramesNextButton)
	ON_BN_CLICKED(IDC_RADIO_B_STANDARD, &CBControls::OnBnClickedRadioBStandard)
	ON_BN_CLICKED(IDC_RADIO_B_WIDEVIEW, &CBControls::OnBnClickedRadioBWideview)
	ON_BN_CLICKED(IDC_RADIO_B_COMPOUND, &CBControls::OnBnClickedRadioBCompound)
	ON_BN_CLICKED(IDC_STEERING_ANGLE_PREV_BUTTON, &CBControls::OnBnClickedSteeringAnglePrevButton)
	ON_BN_CLICKED(IDC_STEERING_ANGLE_NEXT_BUTTON, &CBControls::OnBnClickedSteeringAngleNextButton)
	ON_BN_CLICKED(IDC_COMPOUND_SUBFRAME_PREV_BUTTON, &CBControls::OnBnClickedCompoundSubframePrevButton)
	ON_BN_CLICKED(IDC_COMPOUND_SUBFRAME_NEXT_BUTTON, &CBControls::OnBnClickedCompoundSubframeNextButton)
	ON_BN_CLICKED(IDC_CHANGE_SCAN_DIRECTION_CHECK, &CBControls::OnBnClickedChangeScanDirectionCheck)
	ON_BN_CLICKED(IDC_VIEW_AREA_PREV_BUTTON, &CBControls::OnBnClickedBViewAreaPrevButton)
	ON_BN_CLICKED(IDC_VIEW_AREA_NEXT_BUTTON, &CBControls::OnBnClickedBViewAreaNextButton)
	ON_BN_CLICKED(IDC_DYNAMIC_RANGE_PREV_BUTTON, &CBControls::OnBnClickedBDynamicRangePrevButton)
	ON_BN_CLICKED(IDC_DYNAMIC_RANGE_NEXT_BUTTON, &CBControls::OnBnClickedBDynamicRangeNextButton)
	ON_WM_MOUSEMOVE()
	ON_WM_PAINT()
	ON_WM_MOUSEWHEEL()
END_MESSAGE_MAP()

void CBControls::OnMouseMove(UINT nFlags, CPoint point)
{
	SelectorOnMouseMove(nFlags, point);
	CDialogEx::OnMouseMove(nFlags, point);
}

BOOL CBControls::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if (SelectorOnMouseWheel(nFlags, zDelta, pt))
		return 0;
	return CDialogEx::OnMouseWheel(nFlags, zDelta, pt);
}

BOOL CBControls::PreTranslateMessage(MSG* pMsg)
{
	if (SelectorPreTranslateMessage(pMsg))
		return TRUE;
	return FALSE;
}

// process messages from sliders
void CBControls::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	SelectorOnHScroll(nSBCode, nPos, pScrollBar);
}

void CBControls::OnPaint()
{
	CPaintDC dc(this);
	SelectorOnPaint(dc);
}

// return true if further processing is not required
bool CBControls::ProcessControlCommand(int id, int dx)
{
	if (glob == NULL)
		return false;

	if ((id == IDC_DEPTH_PREV_BUTTON) || (id == IDC_DEPTH_NEXT_BUTTON))
	{
		glob->DepthSetPrevNext(dx);
		glob->DepthUpdateGUI();
		return true;
	}
	if ((id == IDC_FREQUENCY_PREV_BUTTON) || (id == IDC_FREQUENCY_NEXT_BUTTON))
	{
		glob->B_FrequencySetPrevNext(dx);
		glob->B_FrequencyUpdateGUI();
		return true;
	}
	if ((id == IDC_LINES_DENSITY_PREV_BUTTON) || (id == IDC_LINES_DENSITY_NEXT_BUTTON))
	{
		glob->B_LinesDensitySetPrevNext(dx);
		glob->B_LinesDensityUpdateGUI();
		return true;
	}
	if ((id == IDC_FOCUS_PREV_BUTTON) || (id == IDC_FOCUS_NEXT_BUTTON))
	{
		glob->B_FocusSetPrevNext(dx);
		glob->B_FocusUpdateGUI();
		return true;
	}
	if ((id == IDC_WIDEVIEW_ANGLE_PREV_BUTTON) || (id == IDC_WIDEVIEW_ANGLE_NEXT_BUTTON))
	{
		glob->WideViewAngleSetPrevNext(dx);
		glob->WideViewAngleUpdateGUI();
		return true;
	}
	if ((id == IDC_COMPOUND_ANGLE_PREV_BUTTON) || (id == IDC_COMPOUND_ANGLE_NEXT_BUTTON))
	{
		glob->CompoundAngleSetPrevNext(dx);
		glob->CompoundAngleUpdateGUI();
		return true;
	}
	if ((id == IDC_COMPOUND_FRAMES_PREV_BUTTON) || (id == IDC_COMPOUND_FRAMES_NEXT_BUTTON))
	{
		glob->CompoundFramesSetPrevNext(dx);
		glob->CompoundFramesUpdateGUI();
		glob->CompoundSubframeUpdateGUI();
		glob->UpdateBitmap();
		return true;
	}
	if (id == IDC_RADIO_B_STANDARD)
	{
		if (dx > 0)
		{
			glob->ScanTypeSet(SCAN_TYPE_NORMAL);
			glob->ScanTypeUpdateGUI();
			glob->EnableDisableUserInterfaceControls();
		}
		return true;
	}
	if (id == IDC_RADIO_B_WIDEVIEW)
	{
		if (dx > 0)
		{
			glob->ScanTypeSet(SCAN_TYPE_VIRTUALCONVEX);
			glob->ScanTypeUpdateGUI();
			glob->EnableDisableUserInterfaceControls();
		}
		return true;
	}
	if (id == IDC_RADIO_B_COMPOUND)
	{
		if (dx > 0)
		{
			glob->ScanTypeSet(SCAN_TYPE_COMPOUND);
			glob->ScanTypeUpdateGUI();
			glob->EnableDisableUserInterfaceControls();
		}
		return true;
	}
	if ((id == IDC_STEERING_ANGLE_PREV_BUTTON) || (id == IDC_STEERING_ANGLE_NEXT_BUTTON))
	{
		glob->B_SteeringAngleSetPrevNext(dx);
		glob->B_SteeringAngleUpdateGUI();
		return true;
	}
	if ((id == IDC_COMPOUND_SUBFRAME_PREV_BUTTON) || (id == IDC_COMPOUND_SUBFRAME_NEXT_BUTTON))
	{
		glob->CompoundSubframeSetPrevNext(dx);
		glob->CompoundSubframeUpdateGUI();
		glob->UpdateBitmap();
		return true;
	}
	if (id == IDC_CHANGE_SCAN_DIRECTION_CHECK)
	{
		glob->B_ChangeScanDirectionSet((dx > 0) ? true : false);
		return true;
	}
	if ((id == IDC_VIEW_AREA_PREV_BUTTON) || (id == IDC_VIEW_AREA_NEXT_BUTTON))
	{
		glob->B_ViewAreaSetPrevNext(dx);
		glob->B_ViewAreaUpdateGUI();
		return true;
	}
	if ((id == IDC_DYNAMIC_RANGE_PREV_BUTTON) || (id == IDC_DYNAMIC_RANGE_NEXT_BUTTON))
	{
		glob->B_DynamicRangeSetPrevNext(dx);
		glob->B_DynamicRangeUpdateGUI();
		return true;
	}
	if (id == IDC_B_ICONTRAST_SLIDER)
	{
		glob->B_iContrastSetByIdx(dx);
		glob->B_iContrastUpdateGUI();
		return true;
	}
	if (id == IDC_B_GAIN_SLIDER)
	{
		glob->B_GainSetByIdx(dx);
		glob->B_GainUpdateGUI();
		return true;
	}
	if (id == IDC_B_POWER_SLIDER)
	{
		glob->B_PowerSetByIdx(dx);
		glob->B_PowerUpdateGUI();
		return true;
	}
	if (id == IDC_TGC_SLIDER1)
	{
		glob->TGC_SetByIdx(0, dx);
		TgcUpdateGUI(0);
		return true;
	}
	if (id == IDC_TGC_SLIDER2)
	{
		glob->TGC_SetByIdx(1, dx);
		TgcUpdateGUI(1);
		return true;
	}
	if (id == IDC_TGC_SLIDER3)
	{
		glob->TGC_SetByIdx(2, dx);
		TgcUpdateGUI(2);
		return true;
	}
	if (id == IDC_TGC_SLIDER4)
	{
		glob->TGC_SetByIdx(3, dx);
		TgcUpdateGUI(3);
		return true;
	}
	if (id == IDC_TGC_SLIDER5)
	{
		glob->TGC_SetByIdx(4, dx);
		TgcUpdateGUI(4);
		return true;
	}

	return false;
} // bool CBControls::ProcessControlCommand

// ---------------------------------------------------------

// pevious depth (decrease)
void CBControls::OnBnClickedDepthPrevButton()
{
	ProcessControlCommand(IDC_DEPTH_PREV_BUTTON, -1);
}

// next depth (increase)
void CBControls::OnBnClickedDepthNextButton()
{
	ProcessControlCommand(IDC_DEPTH_NEXT_BUTTON, 1);
}

void CBControls::DepthUpdateGUI()
{
	if (glob == NULL)
		return;
	LONG val;
	CString str;
	val = glob->DepthGet();
	str.Format(L"%d mm", val);
	SetDlgItemText(IDC_DEPTH_STATIC, str);
}

// ---------------------------------------------------------

// pevious B frequency (decrease)
void CBControls::OnBnClickedBFrequencyPrevButton()
{
	ProcessControlCommand(IDC_FREQUENCY_PREV_BUTTON, -1);
}

// next B frequency (increase)
void CBControls::OnBnClickedBFrequencyNextButton()
{
	ProcessControlCommand(IDC_FREQUENCY_NEXT_BUTTON, 1);
}

void CBControls::B_FrequencyUpdateGUI()
{
	if (glob == NULL)
		return;
	int freq = 0;
	int thi = 0;
	glob->B_FrequencyGet(freq, thi);
	CString str;
	CString thi_str = L"";
	if (thi == THI_MODE2)
		thi_str = L"THI";
	else if (thi == THI_MODE2_ITHI)
		thi_str = L"ITHI";
	str.Format(L"%.1f MHz %s", (double)freq / 1000000, thi_str);
	SetDlgItemText(IDC_FREQUENCY_STATIC, str);
}

// ---------------------------------------------------------
// B View Area

void CBControls::OnBnClickedBViewAreaPrevButton()
{
	ProcessControlCommand(IDC_VIEW_AREA_PREV_BUTTON, -1);
}

void CBControls::OnBnClickedBViewAreaNextButton()
{
	ProcessControlCommand(IDC_VIEW_AREA_NEXT_BUTTON, 1);
}

void CBControls::B_ViewAreaUpdateGUI()
{
	if (glob == NULL)
		return;

	LONG val;
	CString str;
	val = glob->B_ViewAreaGet();
	str.Format(L"%d %%", val);
	SetDlgItemText(IDC_VIEW_AREA_STATIC, str);
}

// ---------------------------------------------------------
// B Dynamic Range

void CBControls::OnBnClickedBDynamicRangePrevButton()
{
	ProcessControlCommand(IDC_DYNAMIC_RANGE_PREV_BUTTON, -1);
}

void CBControls::OnBnClickedBDynamicRangeNextButton()
{
	ProcessControlCommand(IDC_DYNAMIC_RANGE_NEXT_BUTTON, 1);
}

void CBControls::B_DynamicRangeUpdateGUI()
{
	if (glob == NULL)
		return;
	LONG val;
	CString str;
	val = glob->B_DynamicRangeGet();
	str.Format(L"%d dB", val);
	SetDlgItemText(IDC_DYNAMIC_RANGE_STATIC, str);
}

// ---------------------------------------------------------

// pevious B lines density (decrease)
void CBControls::OnBnClickedBLinesDensityPrevButton()
{
	ProcessControlCommand(IDC_LINES_DENSITY_PREV_BUTTON, -1);
}

// next B lines density (increase)
void CBControls::OnBnClickedBLinesDensityNextButton()
{
	ProcessControlCommand(IDC_LINES_DENSITY_NEXT_BUTTON, 1);
}

void CBControls::B_LinesDensityUpdateGUI()
{
	if (glob == NULL)
		return;

	LONG val = glob->B_LinesDensityGet();
	CString str = L"";
	if (val >= 1000)
	{
		val = val - 1000;
		str.Format(L"%d", val);
	}
	else
	{
		if (val == LINE_DENSITY_LOW)
			str = L"Low";
		else if (val == LINE_DENSITY_MEDIUM_FAST)
			str = L"Medium S";
		else if (val == LINE_DENSITY_MEDIUM)
			str = L"Medium";
		else if (val == LINE_DENSITY_STANDARD_FAST)
			str = L"Standard S";
		else if (val == LINE_DENSITY_STANDARD)
			str = L"Standard";
		else if (val == LINE_DENSITY_HIGH)
			str = L"High";
		else
			str.Format(L"%d", val);
	}
	SetDlgItemText(IDC_LINES_DENSITY_STATIC, str);
}

// ---------------------------------------------------------

// pevious B focus
void CBControls::OnBnClickedBFocusPrevButton()
{
	ProcessControlCommand(IDC_FOCUS_PREV_BUTTON, -1);
}

// next B focus
void CBControls::OnBnClickedBFocusNextButton()
{
	ProcessControlCommand(IDC_FOCUS_NEXT_BUTTON, 1);
}

void CBControls::B_FocusUpdateGUI()
{
	int val = 0;
	if (glob != NULL)
		val = glob->B_FocusGet();
	CString str;
	str.Format(L"%d mm", val);
	SetDlgItemText(IDC_FOCUS_STATIC, str);
}

// ---------------------------------------------------------

void CBControls::OnBnClickedSteeringAnglePrevButton()
{
	ProcessControlCommand(IDC_STEERING_ANGLE_PREV_BUTTON, -1);
}

void CBControls::OnBnClickedSteeringAngleNextButton()
{
	ProcessControlCommand(IDC_STEERING_ANGLE_NEXT_BUTTON, 1);
}

void CBControls::B_SteeringAngleUpdateGUI()
{
	if (glob == NULL)
		return;
	LONG val = glob->B_SteeringAngleGet();
	CString str = L"";
	str.Format(L"%d\u00B0", val);
	SetDlgItemText(IDC_STEERING_ANGLE_STATIC, str);
}

// ---------------------------------------------------------

void CBControls::OnBnClickedWideviewAnglePrevButton()
{
	ProcessControlCommand(IDC_WIDEVIEW_ANGLE_PREV_BUTTON, -1);
}

void CBControls::OnBnClickedWideviewAngleNextButton()
{
	ProcessControlCommand(IDC_WIDEVIEW_ANGLE_NEXT_BUTTON, 1);
}

void CBControls::WideViewAngleUpdateGUI()
{
	if (glob == NULL)
		return;
	LONG val = glob->WideViewAngleGet();
	CString str = L"";
	str.Format(L"%d\u00B0", val);
	SetDlgItemText(IDC_WIDEVIEW_ANGLE_STATIC, str);
}

// ---------------------------------------------------------

void CBControls::OnBnClickedCompoundAnglePrevButton()
{
	ProcessControlCommand(IDC_COMPOUND_ANGLE_PREV_BUTTON, -1);
}

void CBControls::OnBnClickedCompoundAngleNextButton()
{
	ProcessControlCommand(IDC_COMPOUND_ANGLE_NEXT_BUTTON, 1);
}

void CBControls::CompoundAngleUpdateGUI()
{
	if (glob == NULL)
		return;
	LONG val = glob->CompoundAngleGet();
	CString str = L"";
	str.Format(L"%d\u00B0", val);
	SetDlgItemText(IDC_COMPOUND_ANGLE_STATIC, str);
}

// ---------------------------------------------------------

void CBControls::OnBnClickedCompoundFramesPrevButton()
{
	ProcessControlCommand(IDC_COMPOUND_FRAMES_PREV_BUTTON, -1);
}

void CBControls::OnBnClickedCompoundFramesNextButton()
{
	ProcessControlCommand(IDC_COMPOUND_FRAMES_NEXT_BUTTON, 1);
}

void CBControls::CompoundFramesUpdateGUI()
{
	if (glob == NULL)
		return;
	LONG val = glob->CompoundFramesGet();
	CString str = L"";
	str.Format(L"%d", val);
	SetDlgItemText(IDC_COMPOUND_FRAMES_STATIC, str);
}

// ---------------------------------------------------------

void CBControls::OnBnClickedCompoundSubframePrevButton()
{
	ProcessControlCommand(IDC_COMPOUND_SUBFRAME_PREV_BUTTON, -1);
}

void CBControls::OnBnClickedCompoundSubframeNextButton()
{
	ProcessControlCommand(IDC_COMPOUND_SUBFRAME_NEXT_BUTTON, 1);
}

void CBControls::CompoundSubframeUpdateGUI()
{
	if (glob == NULL)
		return;
	glob->CompoundSubframeCheckRange();
	int val = glob->CompoundSubframeGet();
	CString str = L"";
	str.Format(L"%d", val);
	SetDlgItemText(IDC_COMPOUND_SUBFRAME_STATIC, str);
}

// ---------------------------------------------------------

void CBControls::ScanTypeUpdateGUI()
{
	if (glob == NULL)
		return;

	CheckDlgButton(IDC_RADIO_B_STANDARD, BST_UNCHECKED);
	CheckDlgButton(IDC_RADIO_B_WIDEVIEW, BST_UNCHECKED);
	CheckDlgButton(IDC_RADIO_B_COMPOUND, BST_UNCHECKED);

	LONG val = glob->ScanTypeGet();
	if (val == SCAN_TYPE_NORMAL)
		CheckDlgButton(IDC_RADIO_B_STANDARD, BST_CHECKED);
	else if (val == SCAN_TYPE_VIRTUALCONVEX)
		CheckDlgButton(IDC_RADIO_B_WIDEVIEW, BST_CHECKED);
	else if (val == SCAN_TYPE_COMPOUND)
		CheckDlgButton(IDC_RADIO_B_COMPOUND, BST_CHECKED);
	else
		CheckDlgButton(IDC_RADIO_B_STANDARD, BST_CHECKED);
}

void CBControls::OnBnClickedRadioBStandard()
{
	ProcessControlCommand(IDC_RADIO_B_STANDARD, 1);
}

void CBControls::OnBnClickedRadioBWideview()
{
	ProcessControlCommand(IDC_RADIO_B_WIDEVIEW, 1);
}

void CBControls::OnBnClickedRadioBCompound()
{
	ProcessControlCommand(IDC_RADIO_B_COMPOUND, 1);
}

// ---------------------------------------------------------

void CBControls::OnBnClickedChangeScanDirectionCheck()
{
	ProcessControlCommand(IDC_CHANGE_SCAN_DIRECTION_CHECK, (m_change_scan_direction_ctrl.GetCheck() == BST_CHECKED) ? 1 : -1);
}

void CBControls::B_ChangeScanDirectionUpdateGui()
{
	bool val = false;
	if (glob != NULL)
		val = glob->B_ChangeScanDirectionGet();
	if ((m_change_scan_direction_ctrl.GetCheck() == BST_CHECKED) && !val)
		m_change_scan_direction_ctrl.SetCheck(BST_UNCHECKED);
	else if ((m_change_scan_direction_ctrl.GetCheck() != BST_CHECKED) && val)
		m_change_scan_direction_ctrl.SetCheck(BST_CHECKED);
}

// ---------------------------------------------------------

// update displayed gain label value
void CBControls::B_GainUpdateGUI()
{
	if (glob == NULL) return;

	LONG val_cur = 0;
	LONG val_count = 0;
	LONG val_idx = 0;
	glob->B_GainGet3(val_cur, val_count, val_idx);

	CString str;
	str.Format(L"%d %%", val_cur);
	SetDlgItemText(IDC_B_GAIN_STATIC, str);

	HWND hslider = NULL;
	hslider = (HWND)(*(GetDlgItem(IDC_B_GAIN_SLIDER)));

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

} // void CBControls::B_GainUpdateGUI

// ---------------------------------------------------------

// update displayed iContrast label value
void CBControls::B_iContrastUpdateGUI()
{
	if (glob == NULL) return;

	LONG val_cur = 0;
	LONG val_count = 0;
	LONG val_idx = 0;
	glob->B_iContrastGet3(val_cur, val_count, val_idx);

	CString str;
	str.Format(L"%d", val_cur);
	SetDlgItemText(IDC_B_ICONTRAST_STATIC, str);

	HWND hslider = NULL;
	hslider = (HWND)(*(GetDlgItem(IDC_B_ICONTRAST_SLIDER)));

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

} // void CBControls::B_iContrastUpdateGUI
// ---------------------------------------------------------

void CBControls::TgcUpdateGUI()
{
	if (glob == NULL) return;

	for (int i1 = 0; i1 < glob->TGC_ControlPointsGetCount(); i1++)
		TgcUpdateGUI(i1);
}

int CBControls::TgcGetStaticId(int idx)
{
	if (idx == 0) return IDC_TGC_STATIC1;
	if (idx == 1) return IDC_TGC_STATIC2;
	if (idx == 2) return IDC_TGC_STATIC3;
	if (idx == 3) return IDC_TGC_STATIC4;
	if (idx == 4) return IDC_TGC_STATIC5;
	return 0;
}

int CBControls::TgcGetSliderId(int idx)
{
	if (idx == 0) return IDC_TGC_SLIDER1;
	if (idx == 1) return IDC_TGC_SLIDER2;
	if (idx == 2) return IDC_TGC_SLIDER3;
	if (idx == 3) return IDC_TGC_SLIDER4;
	if (idx == 4) return IDC_TGC_SLIDER5;
	return 0;
}

// update single TGC GUI control with passed index
void CBControls::TgcUpdateGUI(int idx)
{
	if (glob == NULL) return;

	LONG val_cur = glob->TGC_ControlPointGetValue(idx);
	LONG val_count = glob->TGC_ControlPointGetValuesCount();
	LONG val_idx = val_cur;
	LONG val_depth = glob->TGC_ControlPointGetDepth(idx);

	CString str;
	str.Format(L"%d mm: %d %%", val_depth, val_cur);
	SetDlgItemText(TgcGetStaticId(idx), str);

	HWND hslider = NULL;
	hslider = (HWND)(*(GetDlgItem(TgcGetSliderId(idx))));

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

// ---------------------------------------------------------

// update displayed power label value
void CBControls::B_PowerUpdateGUI()
{
	if (glob == NULL) return;

	LONG val_cur = 0;
	LONG val_idx = 0;
	LONG val_count = 0;

	glob->B_PowerGet3(val_cur, val_count, val_idx);

	CString str;
	str.Format(L"%d dB", val_cur);
	SetDlgItemText(IDC_B_POWER_STATIC, str);

	HWND hslider = NULL;
	hslider = (HWND)(*(GetDlgItem(IDC_B_POWER_SLIDER)));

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

} // void CBControls::B_PowerUpdateGUI

// ---------------------------------------------------------

void CBControls::EnableDisableUserInterfaceControls()
{
	if (glob == NULL)
		return;

	BOOL is_run = glob->IsRun();

	ULONG sc_mode = SCAN_MODE_UNKNOWN;
	if (glob->data_view)
		glob->data_view->get_ScanMode(&sc_mode);

	BOOL is_b_mode = false;
	if (sc_mode == SCAN_MODE_B)
		is_b_mode = true;

	glob->EnableCtrl(this, IDC_DEPTH_PREV_BUTTON, is_run);
	glob->EnableCtrl(this, IDC_DEPTH_NEXT_BUTTON, is_run);
	glob->EnableCtrl(this, IDC_B_ICONTRAST_SLIDER, is_run && glob->B_iContrastIsSupported());
	glob->EnableCtrl(this, IDC_B_GAIN_SLIDER, is_run);
	for (int i1 = 0; i1 < glob->TGC_ControlPointsGetCount(); i1++)
		glob->EnableCtrl(this, TgcGetSliderId(i1), is_run);
	glob->EnableCtrl(this, IDC_B_POWER_SLIDER, is_run);
	glob->EnableCtrl(this, IDC_FREQUENCY_PREV_BUTTON, is_run);
	glob->EnableCtrl(this, IDC_FREQUENCY_NEXT_BUTTON, is_run);
	glob->EnableCtrl(this, IDC_VIEW_AREA_PREV_BUTTON, is_run);
	glob->EnableCtrl(this, IDC_VIEW_AREA_NEXT_BUTTON, is_run);
	glob->EnableCtrl(this, IDC_DYNAMIC_RANGE_PREV_BUTTON, is_run);
	glob->EnableCtrl(this, IDC_DYNAMIC_RANGE_NEXT_BUTTON, is_run);
	glob->EnableCtrl(this, IDC_LINES_DENSITY_PREV_BUTTON, is_run && !glob->using_regs_line_mode);
	glob->EnableCtrl(this, IDC_LINES_DENSITY_NEXT_BUTTON, is_run && !glob->using_regs_line_mode);
	glob->EnableCtrl(this, IDC_FOCUS_PREV_BUTTON, is_run && !glob->using_regs_line_mode);
	glob->EnableCtrl(this, IDC_FOCUS_NEXT_BUTTON, is_run && !glob->using_regs_line_mode);

	glob->EnableCtrl(this, IDC_CHANGE_SCAN_DIRECTION_CHECK, is_run);

	glob->EnableCtrl(this, IDC_RADIO_B_STANDARD, is_run && !glob->using_regs_line_mode);
	glob->EnableCtrl(this, IDC_RADIO_B_WIDEVIEW, is_b_mode && is_run && glob->wideview_is_supported && !glob->using_regs_line_mode);
	glob->EnableCtrl(this, IDC_RADIO_B_COMPOUND, is_b_mode && is_run && glob->compound_is_supported && !glob->using_regs_line_mode);

	glob->EnableCtrl(this, IDC_STEERING_ANGLE_PREV_BUTTON, is_b_mode && is_run && glob->B_SteeringAngleAvailable() && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_NORMAL));
	glob->EnableCtrl(this, IDC_STEERING_ANGLE_NEXT_BUTTON, is_b_mode && is_run && glob->B_SteeringAngleAvailable() && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_NORMAL));

	glob->EnableCtrl(this, IDC_WIDEVIEW_ANGLE_PREV_BUTTON, is_b_mode && is_run && glob->WideViewAngleAvailable() && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_VIRTUALCONVEX));
	glob->EnableCtrl(this, IDC_WIDEVIEW_ANGLE_NEXT_BUTTON, is_b_mode && is_run && glob->WideViewAngleAvailable() && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_VIRTUALCONVEX));

	glob->EnableCtrl(this, IDC_COMPOUND_ANGLE_PREV_BUTTON, is_b_mode && is_run && glob->CompoundAngleAvailable() && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_COMPOUND));
	glob->EnableCtrl(this, IDC_COMPOUND_ANGLE_NEXT_BUTTON, is_b_mode && is_run && glob->CompoundAngleAvailable() && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_COMPOUND));

	glob->EnableCtrl(this, IDC_COMPOUND_FRAMES_PREV_BUTTON, is_b_mode && is_run && glob->CompoundFramesAvailable() && glob->compound_frames_enabled && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_COMPOUND));
	glob->EnableCtrl(this, IDC_COMPOUND_FRAMES_NEXT_BUTTON, is_b_mode && is_run && glob->CompoundFramesAvailable() && glob->compound_frames_enabled && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_COMPOUND));

	glob->EnableCtrl(this, IDC_COMPOUND_SUBFRAME_PREV_BUTTON, is_b_mode && is_run && glob->CompoundFramesAvailable() && glob->compound_frames_enabled && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_COMPOUND));
	glob->EnableCtrl(this, IDC_COMPOUND_SUBFRAME_NEXT_BUTTON, is_b_mode && is_run && glob->CompoundFramesAvailable() && glob->compound_frames_enabled && !glob->using_regs_line_mode && (glob->ScanTypeGet() == SCAN_TYPE_COMPOUND));
}
