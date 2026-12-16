
#pragma once
#include "stdafx.h"

#define ID_SELECTOR_CTRL_TYPE_TWO_BUTTONS	1
#define ID_SELECTOR_CTRL_TYPE_SLIDER		2
#define ID_SELECTOR_CTRL_TYPE_CHECKBOX		3
#define ID_SELECTOR_CTRL_TYPE_RADIOBUTTON	4
#define ID_SELECTOR_CTRL_TYPE_BUTTON		5

class CControlSelector
{
public:
	CControlSelector();
	virtual ~CControlSelector();

	void SelectorOnPaint(CDC& dc);
	void SelectorOnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	void SelectorOnMouseMove(UINT nFlags, CPoint point);
	BOOL SelectorOnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	BOOL SelectorPreTranslateMessage(MSG* pMsg);
	LRESULT SelectorSubclassProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);

	// command processing must be implemented in derived class; must return true if further processing is not required
	virtual bool ProcessControlCommand(int id, int dx);

	void SelectorAddTwoButtonCtrl(int left_ctrl_id, int right_ctrl_id, int caption_height = 30);
	void SelectorAddSlider(int ctrl_id, int wheel_step, int caption_height = 30);
	void SelectorAddCheckbox(int ctrl_id, int caption_height = 0);
	void SelectorAddRadiobutton(int ctrl_id, int caption_height = 0);
	void SelectorAddButton(int ctrl_id, int caption_height = 0);
	void SelectorAttachToControls();
	void SelectorDetachFromControls();
	void SelectorSetClientWnd(CWnd* wnd);
	int SelectorGetSliderShiftPos(int ctrl_id, int dx);

private:
	CWnd* client_wnd;
	bool attached_to_controls;
	int active_ctrl_id_old;
	int active_ctrl_id;

	CArray<int> ctrl_id_arr1;
	CArray<int> ctrl_id_arr2;
	CArray<int> ctrl_type_id_arr;
	CArray<int> ctrl_wheel_step_arr;
	CArray<int> ctrl_caption_height_arr;

private:
	bool IsSlider(int ctrl_id);
	void AdjustInputFocus();
	CRect GetControlSelectionRect(int ctrl_id, int rect_id);
	CRect GetControlRect(int ctrl_id);
	int GetControlCaptionHeight(int ctrl_id);
	void PaintActiveCtrl();
	bool PreProcessControlCommand(int ctrl_id, short zDelta, bool wheel, UINT nFlags, CPoint pt, int& ret_id, int& ret_dx);
};
