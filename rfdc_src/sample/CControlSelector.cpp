
#pragma once
#include "stdafx.h"
#include "CControlSelector.h"

LRESULT CALLBACK SelectorSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
	return ((CControlSelector*)dwRefData)->SelectorSubclassProc(hWnd, uMsg, wParam, lParam, uIdSubclass, dwRefData);
}

CControlSelector::CControlSelector()
{
	active_ctrl_id = 0;
	active_ctrl_id_old = 0;
	client_wnd = NULL;
	attached_to_controls = false;
}

CControlSelector::~CControlSelector()
{
	SelectorDetachFromControls();
}

void CControlSelector::SelectorSetClientWnd(CWnd* wnd)
{
	client_wnd = wnd;
}

void CControlSelector::SelectorAddTwoButtonCtrl(int left_ctrl_id, int right_ctrl_id, int caption_height)
{
	ctrl_id_arr1.Add(left_ctrl_id);
	ctrl_id_arr2.Add(right_ctrl_id);
	ctrl_type_id_arr.Add(ID_SELECTOR_CTRL_TYPE_TWO_BUTTONS);
	ctrl_wheel_step_arr.Add(1);
	ctrl_caption_height_arr.Add(caption_height);
}

void CControlSelector::SelectorAddSlider(int ctrl_id, int wheel_step, int caption_height)
{
	ctrl_id_arr1.Add(ctrl_id);
	ctrl_id_arr2.Add(ctrl_id);
	ctrl_type_id_arr.Add(ID_SELECTOR_CTRL_TYPE_SLIDER);
	ctrl_wheel_step_arr.Add(wheel_step);
	ctrl_caption_height_arr.Add(caption_height);
}

void CControlSelector::SelectorAddCheckbox(int ctrl_id, int caption_height)
{
	ctrl_id_arr1.Add(ctrl_id);
	ctrl_id_arr2.Add(ctrl_id);
	ctrl_type_id_arr.Add(ID_SELECTOR_CTRL_TYPE_CHECKBOX);
	ctrl_wheel_step_arr.Add(1);
	ctrl_caption_height_arr.Add(caption_height);
}

void CControlSelector::SelectorAddRadiobutton(int ctrl_id, int caption_height)
{
	ctrl_id_arr1.Add(ctrl_id);
	ctrl_id_arr2.Add(ctrl_id);
	ctrl_type_id_arr.Add(ID_SELECTOR_CTRL_TYPE_RADIOBUTTON);
	ctrl_wheel_step_arr.Add(1);
	ctrl_caption_height_arr.Add(caption_height);
}

void CControlSelector::SelectorAddButton(int ctrl_id, int caption_height)
{
	ctrl_id_arr1.Add(ctrl_id);
	ctrl_id_arr2.Add(ctrl_id);
	ctrl_type_id_arr.Add(ID_SELECTOR_CTRL_TYPE_BUTTON);
	ctrl_wheel_step_arr.Add(1);
	ctrl_caption_height_arr.Add(caption_height);
}

void CControlSelector::SelectorAttachToControls()
{
	if (attached_to_controls)
		return;
	for (int i1 = 0; i1 < ctrl_id_arr1.GetCount(); i1++)
	{
		SetWindowSubclass(client_wnd->GetDlgItem(ctrl_id_arr1[i1])->GetSafeHwnd(), ::SelectorSubclassProc, ctrl_id_arr1[i1], (DWORD_PTR)this);
		if (ctrl_type_id_arr[i1] == ID_SELECTOR_CTRL_TYPE_TWO_BUTTONS)
			SetWindowSubclass(client_wnd->GetDlgItem(ctrl_id_arr2[i1])->GetSafeHwnd(), ::SelectorSubclassProc, ctrl_id_arr2[i1], (DWORD_PTR)this);
	}
	attached_to_controls = true;
}

void CControlSelector::SelectorDetachFromControls()
{
	if (!attached_to_controls)
		return;

	for (int i1 = 0; i1 < ctrl_id_arr1.GetCount(); i1++)
	{
		RemoveWindowSubclass(client_wnd->GetDlgItem(ctrl_id_arr1[i1])->GetSafeHwnd(), ::SelectorSubclassProc, ctrl_id_arr1[i1]);
		if (ctrl_type_id_arr[i1] == ID_SELECTOR_CTRL_TYPE_TWO_BUTTONS)
			RemoveWindowSubclass(client_wnd->GetDlgItem(ctrl_id_arr2[i1])->GetSafeHwnd(), ::SelectorSubclassProc, ctrl_id_arr2[i1]);
	}
	attached_to_controls = false;
}

LRESULT CControlSelector::SelectorSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
	if (::IsWindowEnabled(hWnd) == FALSE)
		return DefSubclassProc(hWnd, uMsg, wParam, lParam);

	if (uMsg == WM_MOUSEMOVE)
	{
		int id = ::GetDlgCtrlID(hWnd);

		// set new active control
		if (id != active_ctrl_id)
		{
			active_ctrl_id_old = active_ctrl_id;
			active_ctrl_id = id;
		}

		AdjustInputFocus();

		// repaint active control
		PaintActiveCtrl();
	}
	else if (uMsg == WM_MOUSEWHEEL)
	{
		int id = ::GetDlgCtrlID(hWnd);

		UINT nFlags = GET_KEYSTATE_WPARAM(wParam);
		CPoint pt = CPoint(GET_X_LPARAM(lParam), GET_X_LPARAM(lParam));
		short zDelta = GET_WHEEL_DELTA_WPARAM(wParam);

		bool ret = false;
		int ret_id, ret_dx;
		if (PreProcessControlCommand(id, zDelta, true, nFlags, pt, ret_id, ret_dx))
			ret = ProcessControlCommand(ret_id, ret_dx);
		if (ret)
			return NULL;
	}
	return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

BOOL CControlSelector::SelectorPreTranslateMessage(MSG* pMsg)
{
	if (pMsg == NULL)
		return FALSE;

	if ((pMsg->message == WM_KEYDOWN) && (active_ctrl_id != 0))
	{
		// for sliders use default processing
		if (IsSlider(active_ctrl_id))
			return FALSE;

		// change control values using left and right keyboard keys
		BOOL ret = FALSE;
		int dx = 0;
		if (pMsg->wParam == VK_LEFT)
		{
			dx = -1;
			ret = TRUE;
		}
		else if (pMsg->wParam == VK_RIGHT)
		{
			dx = 1;
			ret = TRUE;
		}

		if (dx != 0)
			ProcessControlCommand(active_ctrl_id, dx);

		if (ret)
			return ret;
	}

	return FALSE;
}

void CControlSelector::SelectorOnMouseMove(UINT nFlags, CPoint point)
{
	// when mouse is moved over dialog, check if it is in rectangle that we defined for ultrasound control (containing several GUI controls) like Depth, Gain
	int id = 0;

	for (int i1 = 0; i1 < ctrl_id_arr1.GetCount(); i1++)
	{
		CRect r = GetControlRect(ctrl_id_arr1[i1]);
		if ((point.x >= r.left) && (point.x <= r.right) && (point.y >= r.top) && (point.y <= r.bottom))
		{
			id = ctrl_id_arr1[i1];
			break;
		}
		if (ctrl_type_id_arr[i1] == ID_SELECTOR_CTRL_TYPE_TWO_BUTTONS)
		{
			CRect r = GetControlRect(ctrl_id_arr2[i1]);
			if ((point.x >= r.left) && (point.x <= r.right) && (point.y >= r.top) && (point.y <= r.bottom))
			{
				id = ctrl_id_arr2[i1];
				break;
			}
		}
	}

	if ((id != 0) && (::IsWindowEnabled(client_wnd->GetDlgItem(id)->GetSafeHwnd())))
	{
		if (id != active_ctrl_id)
		{
			active_ctrl_id_old = active_ctrl_id;
			active_ctrl_id = id;
			AdjustInputFocus();
		}
	}
	else
	{
		if (active_ctrl_id != 0)
		{
			active_ctrl_id_old = active_ctrl_id;
			active_ctrl_id = 0;
			AdjustInputFocus();
		}
	}

	PaintActiveCtrl();
}

void CControlSelector::AdjustInputFocus()
{
	bool is_radiobutton = false;
	for (int i1 = 0; i1 < ctrl_id_arr1.GetCount(); i1++)
	{
		if ((ctrl_id_arr1[i1] == active_ctrl_id) || (ctrl_id_arr2[i1] == active_ctrl_id))
		{
			if (ctrl_type_id_arr[i1] == ID_SELECTOR_CTRL_TYPE_RADIOBUTTON)
				is_radiobutton = true;
			break;
		}
	}

	if ((active_ctrl_id == 0) || is_radiobutton)
	{
		// if movement is over radiobutton or dialog, set focus to dialog, because radiobutton focusing causes that it is checked (MFC by design)
		if (::GetFocus() != client_wnd->GetSafeHwnd())
			client_wnd->SetFocus();
	}
	else if (active_ctrl_id != 0)
	{
		HWND hwnd = client_wnd->GetDlgItem(active_ctrl_id)->GetSafeHwnd();
		if (::GetFocus() != hwnd)
			::SetFocus(hwnd);
	}
}

int CControlSelector::GetControlCaptionHeight(int ctrl_id)
{
	for (int i1 = 0; i1 < ctrl_id_arr1.GetCount(); i1++)
	{
		if ((ctrl_id_arr1[i1] == ctrl_id) || (ctrl_id_arr2[i1] == ctrl_id))
			return ctrl_caption_height_arr[i1];
	}
	return 0;
}

CRect CControlSelector::GetControlRect(int ctrl_id)
{
	CRect r = CRect(0, 0, 0, 0);
	if (ctrl_id == 0)
		return r;
	CRect r1 = GetControlSelectionRect(ctrl_id, 1);
	CRect r2 = GetControlSelectionRect(ctrl_id, 2);
	r = CRect(r1.left, r1.top - GetControlCaptionHeight(ctrl_id), r2.right, r1.bottom);
	return r;
}

CRect CControlSelector::GetControlSelectionRect(int ctrl_id, int rect_id)
{
	CRect r = CRect(0, 0, 0, 0);
	if (ctrl_id == 0)
		return r;
	int id = ctrl_id;

	int idx = -1;
	for (int i1 = 0; i1 < ctrl_id_arr1.GetCount(); i1++)
	{
		if ((ctrl_id_arr1[i1] == ctrl_id) || (ctrl_id_arr2[i1] == ctrl_id))
		{
			idx = i1;
			if (ctrl_type_id_arr[i1] == ID_SELECTOR_CTRL_TYPE_TWO_BUTTONS)
			{
				if (rect_id == 1)
					id = ctrl_id_arr1[i1];
				else if (rect_id == 2)
					id = ctrl_id_arr2[i1];
				break;
			}
		}
	}

	CWnd* wnd2 = client_wnd->GetDlgItem(id);
	wnd2->GetWindowRect(&r);
	client_wnd->ScreenToClient(&r);
	int tmp_top = r.top;
	int tmp_bottom = r.bottom;

	if (idx >= 0)
	{
		CRect r1;
		wnd2 = client_wnd->GetDlgItem(ctrl_id_arr1[idx]);
		wnd2->GetWindowRect(&r1);
		client_wnd->ScreenToClient(&r1);
		CRect r2;
		wnd2 = client_wnd->GetDlgItem(ctrl_id_arr2[idx]);
		wnd2->GetWindowRect(&r2);
		client_wnd->ScreenToClient(&r2);
		tmp_top = min(r1.top, r2.top);
		tmp_bottom = max(r1.bottom, r2.bottom);
	}

	if (rect_id == 1)
		r = CRect(r.left - 6, tmp_top, r.left - 3, tmp_bottom);
	else if (rect_id == 2)
		r = CRect(r.right + 3, tmp_top, r.right + 6, tmp_bottom);
	else
		r = CRect(0, 0, 0, 0);
	return r;
}

void CControlSelector::PaintActiveCtrl()
{
	CRect r;
	r = GetControlSelectionRect(active_ctrl_id_old, 1);
	client_wnd->InvalidateRect(&r, TRUE);
	r = GetControlSelectionRect(active_ctrl_id_old, 2);
	client_wnd->InvalidateRect(&r, TRUE);
	r = GetControlSelectionRect(active_ctrl_id, 1);
	client_wnd->InvalidateRect(&r);
	r = GetControlSelectionRect(active_ctrl_id, 2);
	client_wnd->InvalidateRect(&r);
}

void CControlSelector::SelectorOnPaint(CDC& dc)
{
	if (active_ctrl_id != 0)
	{
		// paint control selection rectangles
		for (int i1 = 1; i1 <= 2; i1++)
		{
			CRect r = GetControlSelectionRect(active_ctrl_id, i1);
			dc.SetDCPenColor(RGB(0, 220, 0));
			dc.SetDCBrushColor(RGB(0, 220, 0));
			dc.SelectObject(GetStockObject(DC_PEN));
			dc.SelectObject(GetStockObject(DC_BRUSH));
			dc.RoundRect(r.left, r.top, r.right, r.bottom, 0, 0);
		}
	}
}

int CControlSelector::SelectorGetSliderShiftPos(int ctrl_id, int dx)
{
	HWND hslider = (HWND)(*(client_wnd->GetDlgItem(ctrl_id)));
	int tmp_min = (int)::SendMessage(hslider, TBM_GETRANGEMIN, 0L, 0L);
	int tmp_max = (int)::SendMessage(hslider, TBM_GETRANGEMAX, 0L, 0L);
	int tmp_pos = (int)::SendMessage(hslider, TBM_GETPOS, 0, 0);
	tmp_pos = max(min(tmp_pos + dx, tmp_max), tmp_min);
	return tmp_pos;
}

BOOL CControlSelector::SelectorOnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	int ret_id, ret_dx;
	if (PreProcessControlCommand(0, zDelta, true, nFlags, pt, ret_id, ret_dx))
	{
		if (ProcessControlCommand(ret_id, ret_dx))
			return TRUE;
	}
	else
		return FALSE;
	return FALSE;
}

// process messages from sliders
void CControlSelector::SelectorOnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	if (pScrollBar == NULL)
		return;

	bool get_pos = false;

	switch (nSBCode)
	{
		case SB_LEFT:
			get_pos = true;
			//dx = -999999; // min
			break;

		case SB_RIGHT:
			get_pos = true;
			//dx = 999999; // max
			break;

		case SB_ENDSCROLL:
			break;

		case SB_LINELEFT:
		case SB_PAGELEFT:
			get_pos = true;
			//dx = -1;
			break;

		case SB_LINERIGHT:
		case SB_PAGERIGHT:
			get_pos = true;
			//dx = 1;
			break;

		case SB_THUMBPOSITION:
		case SB_THUMBTRACK:
			break;
	}

	if (nSBCode != SB_ENDSCROLL)
	{
		if ((nSBCode == SB_THUMBPOSITION) || (nSBCode == SB_THUMBTRACK) || get_pos)
		{
			int id = pScrollBar->GetDlgCtrlID();
			int tmp_pos = nPos;
			if (get_pos)
				tmp_pos = SelectorGetSliderShiftPos(id, 0);
			int ret_id, ret_dx;
			if (PreProcessControlCommand(id, tmp_pos, false, 0, CPoint(0, 0), ret_id, ret_dx))
				ProcessControlCommand(ret_id, ret_dx);
		}
	}
}

bool CControlSelector::ProcessControlCommand(int id, int dx)
{
	return false;
}

bool CControlSelector::IsSlider(int ctrl_id)
{
	for (int i1 = 0; i1 < ctrl_id_arr1.GetCount(); i1++)
	{
		if ((ctrl_id_arr1[i1] == ctrl_id) || (ctrl_id_arr2[i1] == ctrl_id))
		{
			if (ctrl_type_id_arr[i1] == ID_SELECTOR_CTRL_TYPE_SLIDER)
				return true;
		}
	}
	return false;
}

bool CControlSelector::PreProcessControlCommand(int ctrl_id, short zDelta, bool wheel, UINT nFlags, CPoint pt, int& ret_id, int& ret_dx)
{
	int id = active_ctrl_id;
	if (id == 0)
		return false;

	int dx = zDelta;
	if (wheel)
	{
		if (zDelta > 0)
			dx = 1;
		else if (zDelta < 0)
			dx = -1;
		else
			return false;

		for (int i1 = 0; i1 < ctrl_id_arr1.GetCount(); i1++)
		{
			if ((ctrl_id_arr1[i1] == id) || (ctrl_id_arr2[i1] == id))
			{
				int step = ctrl_wheel_step_arr[i1];
				dx = dx * ctrl_wheel_step_arr[i1];
				break;
			}
		}
	}

	if (IsSlider(id))
	{
		if (wheel)
			dx = SelectorGetSliderShiftPos(id, dx);
		else
			dx = zDelta; // for sliders at SelectorOnHScroll we pass absolute position
	}

	ret_id = id;
	ret_dx = dx;

	return true;
}
