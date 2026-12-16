
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CAGCControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CAGCControls, CDialogEx)

CAGCControls::CAGCControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_AGC, pParent)
{
	m_agc_depth_value_arr.clear();
	m_agc_depth_value_arr_copy.clear();
	m_selected_index = -1;
	set_agc_depth_text_in_progress = false;
	set_agc_value_text_in_progress = false;
	is_left_button_down = false;
}

CAGCControls::~CAGCControls()
{
	m_agc_depth_value_arr.clear();
	m_agc_depth_value_arr_copy.clear();
}

BOOL CAGCControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	m_agc_depth_value_list.SetExtendedStyle(LVS_EX_FULLROWSELECT);
	m_agc_depth_value_list.InsertColumn(0, L"Depth", LVCFMT_LEFT, 50);
	m_agc_depth_value_list.InsertColumn(1, L"Value", LVCFMT_LEFT, 50);

	GetDlgItem(IDC_AGC_CURVE_STATIC)->GetWindowRect(&client_rect);
	ScreenToClient(&client_rect);

	axes_rect = CRect(client_rect.left + 30, client_rect.top + 20, client_rect.right - 22, client_rect.bottom - 35);

	return TRUE;
}

void CAGCControls::OnClose()
{
	__super::OnClose();
}

void CAGCControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_AGC_DEPTH_EDIT, m_agc_depth_edit);
	DDX_Control(pDX, IDC_AGC_VALUE_EDIT, m_agc_value_edit);
	DDX_Control(pDX, IDC_AGC_DEPTH_VALUE_LIST, m_agc_depth_value_list);
}

BEGIN_MESSAGE_MAP(CAGCControls, CDialogEx)
	ON_WM_PAINT()
	ON_BN_CLICKED(IDC_COPY_AGC_CURVE_BUTTON, &CAGCControls::OnBnClickedCopyAgcCurveButton)
	ON_BN_CLICKED(IDC_PASTE_AGC_CURVE_BUTTON, &CAGCControls::OnBnClickedPasteAgcCurveButton)
	ON_BN_CLICKED(IDC_SAVE_AGC_CURVE_BUTTON, &CAGCControls::OnBnClickedSaveAgcCurveButton)
	ON_BN_CLICKED(IDC_LOAD_AGC_CURVE_BUTTON, &CAGCControls::OnBnClickedLoadAgcCurveButton)
	ON_EN_CHANGE(IDC_AGC_DEPTH_EDIT, &CAGCControls::OnEnChangeAgcDepthEdit)
	ON_NOTIFY(UDN_DELTAPOS, IDC_AGC_DEPTH_SPIN, &CAGCControls::OnDeltaposAgcDepthSpin)
	ON_EN_CHANGE(IDC_AGC_VALUE_EDIT, &CAGCControls::OnEnChangeAgcValueEdit)
	ON_NOTIFY(UDN_DELTAPOS, IDC_AGC_VALUE_SPIN, &CAGCControls::OnDeltaposAgcValueSpin)
	ON_BN_CLICKED(IDC_ADD_BUTTON, &CAGCControls::OnBnClickedAddButton)
	ON_BN_CLICKED(IDC_INSERT_BUTTON, &CAGCControls::OnBnClickedInsertButton)
	ON_BN_CLICKED(IDC_SORT_BUTTON, &CAGCControls::OnBnClickedSortButton)
	ON_BN_CLICKED(IDC_DELETE_BUTTON, &CAGCControls::OnBnClickedDeleteButton)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_AGC_DEPTH_VALUE_LIST, &CAGCControls::OnLvnItemchangedAgcDepthValueList)
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_RBUTTONDOWN()
	ON_WM_MOUSEMOVE()
END_MESSAGE_MAP()

void CAGCControls::EnableDisableUserInterfaceControls(bool enable)
{
	if (glob == NULL)
		return;

	bool enable_com = (glob->HaveCh() && glob->IsRun() && enable);
	glob->EnableCtrl(this, IDC_AGC_DEPTH_VALUE_LIST, enable_com);
	glob->EnableCtrl(this, IDC_COPY_AGC_CURVE_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_PASTE_AGC_CURVE_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_SAVE_AGC_CURVE_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_LOAD_AGC_CURVE_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_AGC_DEPTH_EDIT, enable_com);
	glob->EnableCtrl(this, IDC_AGC_DEPTH_SPIN, enable_com);
	glob->EnableCtrl(this, IDC_AGC_VALUE_EDIT, enable_com);
	glob->EnableCtrl(this, IDC_AGC_VALUE_SPIN, enable_com);
	glob->EnableCtrl(this, IDC_ADD_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_INSERT_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_SORT_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_DELETE_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_AGC_CURVE_STATIC, enable_com);
	glob->EnableCtrl(this, IDD_AGC, enable_com);
}

void CAGCControls::OnPaint()
{
	CPaintDC dc(this);

	// rectangle background and border
	{
		CPen pen(PS_SOLID, 1, RGB(128, 128, 128));
		CBrush brush(RGB(255, 255, 255));
		dc.SelectObject(pen);
		dc.SelectObject(brush);
		dc.Rectangle(&client_rect);
	}

	// axes
	{
		CPen pen(PS_SOLID, 1, RGB(0, 50, 150));
		dc.SelectObject(pen);

		dc.MoveTo(axes_rect.left, axes_rect.top);
		dc.LineTo(axes_rect.left, axes_rect.bottom);
		dc.LineTo(axes_rect.right, axes_rect.bottom);
	}

	// labels around axes
	{
		CPen pen(PS_SOLID, 1, RGB(0, 0, 0));
		dc.SelectObject(pen);
		dc.SetBkColor(RGB(255, 255, 255));

		CString str = L"AGC(mm,code)";
		dc.TextOut(axes_rect.left + (axes_rect.right - axes_rect.left) / 2 - 30, axes_rect.top - 18, str);
		str = L"Value";
		dc.TextOut(axes_rect.left - 18, axes_rect.top - 18, str);
		str = L"255";
		dc.TextOut(axes_rect.left - 25, axes_rect.top, str);
		str = L"(0,0)";
		dc.TextOut(axes_rect.left - 28, axes_rect.bottom - 18, str);
		str = L"Depth";
		dc.TextOut(axes_rect.right - 24, axes_rect.bottom - 40, str);
		str.Format(L"%d", GetMaxPossibleAgcDepth());
		dc.TextOut(axes_rect.right - 14, axes_rect.bottom - 22, str);
	}

	// AGC curve
	{
		CPen pen(PS_SOLID, 1, RGB(0, 150, 90));
		CBrush brush(RGB(0, 150, 90));
		dc.SelectObject(pen);
		dc.SelectObject(brush);

		// curve
		if (m_agc_depth_value_arr.size() > 0)
			dc.MoveTo(UnitsToPixels(m_agc_depth_value_arr[0]));
		for (int i1 = 1; i1 < (int)m_agc_depth_value_arr.size(); i1++)
			dc.LineTo(UnitsToPixels(m_agc_depth_value_arr[i1]));

		// filled circles on control points
		int dx = 3;
		for (int i1 = 0; i1 < (int)m_agc_depth_value_arr.size(); i1++)
		{
			CPoint pnt = UnitsToPixels(m_agc_depth_value_arr[i1]);
			CRect r = CRect(CPoint(pnt.x - dx, pnt.y - dx), CPoint(pnt.x + dx, pnt.y + dx));
			dc.Ellipse(&r);
		}
	}

	// vertical lines from control points to bottom scale line
	{
		CPen pen(PS_DOT, 1, RGB(150, 200, 0));
		dc.SelectObject(pen);
		dc.SelectObject(GetStockObject(NULL_BRUSH));

		for (int i1 = 0; i1 < (int)m_agc_depth_value_arr.size(); i1++)
		{
			CPoint pnt = UnitsToPixels(m_agc_depth_value_arr[i1]);
			dc.MoveTo(pnt.x, pnt.y);
			dc.LineTo(pnt.x, axes_rect.bottom);
		}
	}

	// depths and values of control points below horizontal axis
	{
		CPen pen(PS_SOLID, 1, RGB(0, 0, 0));
		dc.SelectObject(pen);
		dc.SetBkColor(RGB(255, 255, 255));
		for (int i1 = 0; i1 < (int)m_agc_depth_value_arr.size(); i1++)
		{
			CPoint pnt = UnitsToPixels(m_agc_depth_value_arr[i1]);
			CString str = L"";
			str.Format(L"%d", m_agc_depth_value_arr[i1].x);
			dc.TextOut(pnt.x - 2, axes_rect.bottom + 1, str);
			str.Format(L"%d", m_agc_depth_value_arr[i1].y);
			dc.TextOut(pnt.x - 2, axes_rect.bottom + 17, str);
		}
	}

	// rectangle indicator of selected curve point
	{
		int i1 = m_selected_index;
		if ((i1 >= 0) && (i1 < (int)m_agc_depth_value_arr.size()))
		{
			int dx = 6;
			CPoint pnt = UnitsToPixels(m_agc_depth_value_arr[i1]);
			CRect r = CRect(CPoint(pnt.x - dx, pnt.y - dx), CPoint(pnt.x + dx, pnt.y + dx));
			CPen pen(PS_SOLID, 1, RGB(0, 50, 255));
			dc.SelectObject(pen);
			dc.SelectObject(GetStockObject(NULL_BRUSH));
			dc.Rectangle(&r);
		}
	}
}

void CAGCControls::UpdateUserInterfaceControls()
{
	if (!glob || !glob->ch_agc_ctrl)
		return;

	LONG keys_number = 0;
	HRESULT hres = glob->ch_agc_ctrl->GetKeysNumber(&keys_number);

	m_agc_depth_value_arr.clear();
	m_selected_index = -1;

	if (keys_number > 0)
	{
		int processed_entries = 0;
		PLONG agc_depths = new LONG[keys_number];
		PLONG agc_values = new LONG[keys_number];

		hres = glob->ch_agc_ctrl->GetDepthsValues(keys_number, agc_depths, agc_values);

		for (int i1 = 0; i1 < keys_number; i1++)
			m_agc_depth_value_arr.push_back(CPoint(agc_depths[i1], agc_values[i1]));

		delete[] agc_depths;
		delete[] agc_values;
	}

	m_selected_index = -1;
	SetAgcDepthText(L"");
	SetAgcValueText(L"");
	FillList();
	Invalidate();
}

// send AGC values to ultrasound scanner
void CAGCControls::SendToScanner()
{
	if (!glob || !glob->ch_agc_ctrl)
		return;

	int keys_number = (int)m_agc_depth_value_arr.size();
	if (keys_number <= 0)
		return;

	int processed_entries = 0;
	PLONG agc_depths = new LONG[keys_number];
	PLONG agc_values = new LONG[keys_number];
	for (int i1 = 0; i1 < keys_number; i1++)
	{
		agc_depths[i1] = m_agc_depth_value_arr[i1].x;
		agc_values[i1] = m_agc_depth_value_arr[i1].y;
	}

	glob->ch_agc_ctrl->SetDepthsValues(keys_number, agc_depths, agc_values);

	delete[] agc_depths;
	delete[] agc_values;
}

int CAGCControls::GetMinPossibleAgcDepth()
{
	VALUE_STEPPING pVal = { 0, 0, 0 };
	do
	{
		if (!glob || !glob->ch_agc_ctrl)
			break;

		glob->ch_agc_ctrl->get_DepthsRange(&pVal);

	} while (false);
	return (int)pVal.minimum;
}

int CAGCControls::GetMaxPossibleAgcDepth()
{
	VALUE_STEPPING pVal = { 0, 0, 0 };
	do
	{
		if (!glob || !glob->ch_agc_ctrl)
			break;

		glob->ch_agc_ctrl->get_DepthsRange(&pVal);

	} while (false);
	return (int)pVal.maximum;
}

int CAGCControls::GetMinPossibleAgcValue()
{
	VALUE_STEPPING pVal = { 0, 0, 0 };
	do
	{
		if (!glob || !glob->ch_agc_ctrl)
			break;

		glob->ch_agc_ctrl->get_ValuesRange(&pVal);

	} while (false);
	return (int)pVal.minimum;
}

int CAGCControls::GetMaxPossibleAgcValue()
{
	VALUE_STEPPING pVal = { 0, 0, 0 };
	do
	{
		if (!glob || !glob->ch_agc_ctrl)
			break;

		glob->ch_agc_ctrl->get_ValuesRange(&pVal);

	} while (false);
	return (int)pVal.maximum;
}

CPoint CAGCControls::UnitsToPixels(CPoint& u)
{
	LONG x = axes_rect.left + u.x * (axes_rect.right - axes_rect.left) / (GetMaxPossibleAgcDepth() - GetMinPossibleAgcDepth());
	LONG y = axes_rect.bottom - u.y * (axes_rect.bottom - axes_rect.top) / (GetMaxPossibleAgcValue() - GetMinPossibleAgcValue());
	return CPoint(x, y);
}

CPoint CAGCControls::PixelsToUnits(CPoint& p)
{
	LONG depth = (p.x - axes_rect.left) * (GetMaxPossibleAgcDepth() - GetMinPossibleAgcDepth()) / (axes_rect.right - axes_rect.left);
	LONG value = (axes_rect.bottom - p.y) * (GetMaxPossibleAgcValue() - GetMinPossibleAgcValue()) / (axes_rect.bottom - axes_rect.top);
	return CPoint(depth, value);
}

void CAGCControls::UpdateSelection()
{
	int i1 = m_selected_index;
	if ((i1 >= 0) && (i1 < (int)m_agc_depth_value_arr.size()))
	{
		CString str = L"";

		str.Format(L"%d", m_agc_depth_value_arr[i1].x);
		SetAgcDepthText(str);

		str.Format(L"%d", m_agc_depth_value_arr[i1].y);
		SetAgcValueText(str);
	}
	else
	{
		SetAgcDepthText(L"");
		SetAgcValueText(L"");
	}
	Invalidate();
}

void CAGCControls::AddPointToGuiList(int idx, int depth, int value)
{
	CString str = L"";
	str.Format(L"%d", depth);
	int n = m_agc_depth_value_list.InsertItem(idx, str);
	str.Format(L"%d", value);
	m_agc_depth_value_list.SetItemText(n, 1, str);
}

void CAGCControls::FillList()
{
	m_agc_depth_value_list.DeleteAllItems();
	for (int i1 = 0; i1 < (int)m_agc_depth_value_arr.size(); i1++)
		AddPointToGuiList(i1, m_agc_depth_value_arr[i1].x, m_agc_depth_value_arr[i1].y);
}

// distance in pixels between mouse click point and curve point when we assume that curve point was hit
#define AGC_EDIT_MOUSE_DIST 5

void CAGCControls::OnLButtonDown(UINT nFlags, CPoint point)
{
	if (glob == NULL)
		return;
	if (glob->IsEnabledCtrl(this, IDC_AGC_DEPTH_VALUE_LIST) == FALSE)
		return;

	is_left_button_down = true;

	// add or select point

	double dist = 10000;
	int idx = -1;

	// find index and distance of nearest point to clicked one
	for (int i1 = 0; i1 < (int)m_agc_depth_value_arr.size(); i1++)
	{
		CPoint pt = UnitsToPixels(m_agc_depth_value_arr[i1]);
		double d2 = GetPointsDist(point, pt);
		if (d2 < dist)
		{
			dist = d2;
			idx = i1;
		}
	}

	int selection_idx = -1;
	// if found point is at some small distance from click, will select it
	if ((dist < AGC_EDIT_MOUSE_DIST) && (idx >= 0))
	{
		selection_idx = idx;
	}
	else // otherwise insert new point
	{
		CPoint pt = PixelsToUnits(point);
		if ((pt.x >= GetMinPossibleAgcDepth()) && (pt.x <= GetMaxPossibleAgcDepth())
			&& (pt.y >= GetMinPossibleAgcValue()) && (pt.y <= GetMaxPossibleAgcValue())
			)
		{
			int idx2 = -1; // index where new point will be added
			for (int i1 = 0; i1 < (int)m_agc_depth_value_arr.size(); i1++)
			{
				if (pt.x > m_agc_depth_value_arr[i1].x)
					idx2 = i1 + 1;
			}

			if (idx2 < 0)
				idx2 = 0;

			// insert new point at index idx2
			if ((idx2 >= 0) && (idx2 < (int)m_agc_depth_value_arr.size()))
			{
				// to the list of values
				m_agc_depth_value_arr.insert(m_agc_depth_value_arr.begin() + idx2, pt);

				// to GUI list control
				AddPointToGuiList(idx2, pt.x, pt.y);

				selection_idx = idx2;
			}
			else // add new point to the end
			{
				// to the list of values
				m_agc_depth_value_arr.push_back(pt);

				// to GUI list control
				AddPointToGuiList((int)m_agc_depth_value_arr.size() - 1, pt.x, pt.y);

				selection_idx = (int)m_agc_depth_value_arr.size() - 1;
			}
		}

		SendToScanner();
	}

	if (selection_idx >= 0)
		SelectListItem(selection_idx);

	CDialogEx::OnLButtonDown(nFlags, point);
}

void CAGCControls::OnLButtonUp(UINT nFlags, CPoint point)
{
	if (glob == NULL)
		return;
	if (glob->IsEnabledCtrl(this, IDC_AGC_DEPTH_VALUE_LIST) == FALSE)
		return;
	is_left_button_down = false;
	CDialogEx::OnLButtonUp(nFlags, point);
}

double CAGCControls::GetPointsDist(CPoint pt1, CPoint pt2)
{
	return sqrt(pow(pt1.x - pt2.x, 2) + pow(pt1.y - pt2.y, 2));
}

void CAGCControls::OnRButtonDown(UINT nFlags, CPoint point)
{
	if (glob == NULL)
		return;
	if (glob->IsEnabledCtrl(this, IDC_AGC_DEPTH_VALUE_LIST) == FALSE)
		return;

	// delete AGC curve point

	double dist = 10000;
	int idx = -1;

	// find index and distance of nearest point to clicked one
	for (int i1 = 0; i1 < (int)m_agc_depth_value_arr.size(); i1++)
	{
		CPoint pt = UnitsToPixels(m_agc_depth_value_arr[i1]);
		double d2 = GetPointsDist(point, pt);
		if (d2 < dist)
		{
			dist = d2;
			idx = i1;
		}
	}

	// if found point is at some small distance from click, delete it
	if ((dist < AGC_EDIT_MOUSE_DIST) && (idx >= 0))
	{
		// erase from the list of values
		m_agc_depth_value_arr.erase(m_agc_depth_value_arr.begin() + idx);

		// and from GUI control
		m_agc_depth_value_list.DeleteItem(idx);

		m_selected_index = -1;
		SetAgcDepthText(L"");
		SetAgcValueText(L"");
		Invalidate();
		SendToScanner();
	}

	CDialogEx::OnRButtonDown(nFlags, point);
}

void CAGCControls::OnMouseMove(UINT nFlags, CPoint point)
{
	if (glob == NULL)
		return;
	if (glob->IsEnabledCtrl(this, IDC_AGC_DEPTH_VALUE_LIST) == FALSE)
		return;

	if (is_left_button_down == false)
		return;
	if (m_selected_index < 0)
		return;

	// move selected AGC point

	CPoint pt = PixelsToUnits(point);

	if ((pt.x >= GetMinPossibleAgcDepth()) && (pt.x <= GetMaxPossibleAgcDepth())
		&& (pt.y >= GetMinPossibleAgcValue()) && (pt.y <= GetMaxPossibleAgcValue())
		)
	{
		// update list of values (selected point is moved only vertically)
		m_agc_depth_value_arr[m_selected_index] = CPoint(m_agc_depth_value_arr[m_selected_index].x, pt.y);

		// update GUI list
		CString str = L"";
		str.Format(L"%d", pt.y);
		m_agc_depth_value_list.SetItemText(m_selected_index, 1, str);

		// update textbox
		SetAgcValueText(str);

		Invalidate();
		SendToScanner();
	}

	CDialogEx::OnMouseMove(nFlags, point);
}

void CAGCControls::OnBnClickedCopyAgcCurveButton()
{
	m_agc_depth_value_arr_copy.clear();
	m_agc_depth_value_arr_copy.assign(m_agc_depth_value_arr.begin(), m_agc_depth_value_arr.end());
}

void CAGCControls::OnBnClickedPasteAgcCurveButton()
{
	m_agc_depth_value_arr.clear();
	m_agc_depth_value_arr.assign(m_agc_depth_value_arr_copy.begin(), m_agc_depth_value_arr_copy.end());

	SetAgcDepthText(L"");
	SetAgcValueText(L"");
	FillList();
	m_selected_index = -1;
	Invalidate();
	SendToScanner();
}

CString CAGCControls::GetGeneratedFileName()
{
	CString fn = L"";
	SYSTEMTIME t;
	GetLocalTime(&t);
	fn.Format(L"%04d%02d%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	fn += L".txt";
	return fn;
}

void CAGCControls::OnBnClickedSaveAgcCurveButton()
{
	CString fn = GetGeneratedFileName();
	CFileDialog dlg(FALSE, L"TXT", fn, OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, L"Text files (*.txt)|*.txt||");
	dlg.m_ofn.lpstrTitle = L"Save";
	if (dlg.DoModal() == IDOK)
	{
		fn = dlg.GetPathName();

		FILE* f = NULL;
		errno_t err = _wfopen_s(&f, fn, L"w+t");
		if (err != 0)
			return;

		if (f != NULL)
		{
			int num = (int)m_agc_depth_value_arr.size();
			fwprintf_s(f, L"%d\r\n", num);
			for (int i1 = 0; i1 < num; i1++)
				fwprintf_s(f, L"%d\t%d\r\n", m_agc_depth_value_arr[i1].x, m_agc_depth_value_arr[i1].y);

			fclose(f);
		}
	}
}

void CAGCControls::OnBnClickedLoadAgcCurveButton()
{
	CFileDialog dlg(TRUE, L"TXT", NULL, OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, L"Text files (*.txt)|*.txt||");
	dlg.m_ofn.lpstrTitle = L"Open";
	if (dlg.DoModal() == IDOK)
	{
		CString fn = dlg.GetPathName();

		FILE* f = NULL;
		errno_t err = _wfopen_s(&f, fn, L"r+t");
		if (err != 0)
			return;

		m_agc_depth_value_arr.clear();
		int num = 0;
		if (f != NULL)
		{
			if (fwscanf_s(f, L"%d", &num) != EOF)
			{
				int agc_depth, agc_value;
				while (fwscanf_s(f, L"%d %d", &agc_depth, &agc_value) != EOF)
					m_agc_depth_value_arr.push_back(CPoint(agc_depth, agc_value));
			}

			fclose(f);
		}

		SetAgcDepthText(L"");
		SetAgcValueText(L"");
		FillList();
		m_selected_index = -1;
		Invalidate();
		SendToScanner();
	}
}

void CAGCControls::SelectListItem(int idx)
{
	m_agc_depth_value_list.SetItemState(-1, 0, LVIS_SELECTED);
	m_agc_depth_value_list.EnsureVisible(idx, FALSE);
	m_agc_depth_value_list.SetItemState(idx, LVIS_SELECTED, LVIS_SELECTED);
}

void CAGCControls::OnBnClickedAddButton()
{
	// add item

	// to the list of values
	m_agc_depth_value_arr.push_back(CPoint(0, 0));

	// to GUI list control
	int i1 = (int)m_agc_depth_value_arr.size() - 1;
	AddPointToGuiList(i1, 0, 0);

	SelectListItem(i1);

	SendToScanner();
}

void CAGCControls::OnBnClickedInsertButton()
{
	int i1 = m_selected_index;
	if ((i1 < 0) || (i1 >= (int)m_agc_depth_value_arr.size()))
		i1 = 0;

	// insert item

	// to the list of values
	m_agc_depth_value_arr.insert(m_agc_depth_value_arr.begin() + i1, CPoint(0, 0));

	// to GUI list control
	AddPointToGuiList(i1, 0, 0);

	SelectListItem(i1);

	SendToScanner();
}

void CAGCControls::OnBnClickedDeleteButton()
{
	int i1 = m_selected_index;
	if ((i1 < 0) || (i1 >= (int)m_agc_depth_value_arr.size()))
		return;

	// erase from the list of values
	m_agc_depth_value_arr.erase(m_agc_depth_value_arr.begin() + i1);

	// and from GUI control
	m_agc_depth_value_list.DeleteItem(i1);

	if (i1 >= (int)m_agc_depth_value_arr.size())
		i1 = (int)m_agc_depth_value_arr.size() - 1;
	if (i1 >= 0)
		SelectListItem(i1);
	else
		m_selected_index = -1;

	SendToScanner();
}

void CAGCControls::OnBnClickedSortButton()
{
	int num = (int)m_agc_depth_value_arr.size();
	if (num <= 0)
		return;

	for (int i1 = 0; i1 < num; i1++)
	{
		for (int i2 = i1 + 1; i2 < num; i2++)
		{
			bool do_swap = false;
			// sort by depths ascending
			if (m_agc_depth_value_arr[i1].x > m_agc_depth_value_arr[i2].x)
				do_swap = true;
			// if depths are equal, sort by values ascending
			else if (m_agc_depth_value_arr[i1].x == m_agc_depth_value_arr[i2].x)
			{
				if (m_agc_depth_value_arr[i1].y > m_agc_depth_value_arr[i2].y)
					do_swap = true;
			}

			if (do_swap)
			{
				CPoint pt = m_agc_depth_value_arr[i1];
				m_agc_depth_value_arr[i1] = m_agc_depth_value_arr[i2];
				m_agc_depth_value_arr[i2] = pt;
			}
		}
	}

	SetAgcDepthText(L"");
	SetAgcValueText(L"");
	FillList();
	m_selected_index = -1;
	Invalidate();
	SendToScanner();
}

void CAGCControls::OnLvnItemchangedAgcDepthValueList(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMLISTVIEW pNMLV = reinterpret_cast<LPNMLISTVIEW>(pNMHDR);

	if ((pNMLV->uNewState & LVIS_SELECTED) == LVIS_SELECTED)
	{
		m_selected_index = pNMLV->iItem;
		UpdateSelection();
		//*pResult = 1;
	}

	*pResult = 0;
}

void CAGCControls::SetAgcDepthText(CString str)
{
	set_agc_depth_text_in_progress = true;
	m_agc_depth_edit.SetWindowText(str);
	set_agc_depth_text_in_progress = false;
}

int CAGCControls::GetSelectedAgcDepth()
{
	int i1 = m_selected_index;
	if ((i1 < 0) || (i1 >= (int)m_agc_depth_value_arr.size()))
		return 0;
	return m_agc_depth_value_arr[i1].x;
}

void CAGCControls::SetSelectedAgcDepth(int val, bool set_textbox)
{
	int i1 = m_selected_index;
	if ((i1 < 0) || (i1 >= (int)m_agc_depth_value_arr.size()))
		return;

	if ((val < GetMinPossibleAgcDepth()) || (val > GetMaxPossibleAgcDepth()))
		return;

	CPoint pt = m_agc_depth_value_arr[i1];
	m_agc_depth_value_arr[i1] = CPoint(val, pt.y);

	CString str = L"";
	str.Format(L"%d", val);
	m_agc_depth_value_list.SetItemText(i1, 0, str);

	if (set_textbox)
	{
		CString str = L"";
		str.Format(L"%d", GetSelectedAgcDepth());
		SetAgcDepthText(str);
	}

	Invalidate();
	SendToScanner();
}

void CAGCControls::OnEnChangeAgcDepthEdit()
{
	if (set_agc_depth_text_in_progress)
		return;
	CString str = L"";
	m_agc_depth_edit.GetWindowText(str);
	int val = _wtoi(str);
	SetSelectedAgcDepth(val, false);
}

void CAGCControls::OnDeltaposAgcDepthSpin(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMUPDOWN pNMUpDown = reinterpret_cast<LPNMUPDOWN>(pNMHDR);

	int dx = 0;
	if (pNMUpDown->iDelta < 0)
		dx = 1;
	else if (pNMUpDown->iDelta > 0)
		dx = -1;

	SetSelectedAgcDepth(GetSelectedAgcDepth() + dx, true);

	*pResult = 0;
}

void CAGCControls::SetAgcValueText(CString str)
{
	set_agc_value_text_in_progress = true;
	m_agc_value_edit.SetWindowText(str);
	set_agc_value_text_in_progress = false;
}

int CAGCControls::GetSelectedAgcValue()
{
	int i1 = m_selected_index;
	if ((i1 < 0) || (i1 >= (int)m_agc_depth_value_arr.size()))
		return 0;
	return m_agc_depth_value_arr[i1].y;
}

void CAGCControls::SetSelectedAgcValue(int val, bool set_textbox)
{
	int i1 = m_selected_index;
	if ((i1 < 0) || (i1 >= (int)m_agc_depth_value_arr.size()))
		return;

	if ((val < GetMinPossibleAgcValue()) || (val > GetMaxPossibleAgcValue()))
		return;

	CPoint pt = m_agc_depth_value_arr[i1];
	m_agc_depth_value_arr[i1] = CPoint(pt.x, val);

	CString str = L"";
	str.Format(L"%d", val);
	m_agc_depth_value_list.SetItemText(i1, 1, str);

	if (set_textbox)
	{
		CString str = L"";
		str.Format(L"%d", GetSelectedAgcValue());
		SetAgcValueText(str);
	}

	Invalidate();
	SendToScanner();
}

void CAGCControls::OnEnChangeAgcValueEdit()
{
	if (set_agc_value_text_in_progress)
		return;
	CString str = L"";
	m_agc_value_edit.GetWindowText(str);
	int val = _wtoi(str);
	SetSelectedAgcValue(val, false);
}

void CAGCControls::OnDeltaposAgcValueSpin(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMUPDOWN pNMUpDown = reinterpret_cast<LPNMUPDOWN>(pNMHDR);

	int dx = 0;
	if (pNMUpDown->iDelta < 0)
		dx = 1;
	else if (pNMUpDown->iDelta > 0)
		dx = -1;

	SetSelectedAgcValue(GetSelectedAgcValue() + dx, true);

	*pResult = 0;
}
