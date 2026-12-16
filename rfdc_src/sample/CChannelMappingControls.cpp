
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CChannelMappingControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CChannelMappingControls, CDialogEx)

CChannelMappingControls::CChannelMappingControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_CHANNEL_MAPPING, pParent)
	, m_ppButtons(NULL)
	, m_nButtonsCount(0)
{
}

BOOL CChannelMappingControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	m_fGUI_initialized = false;
	font.CreatePointFont(8 * 10, _T("MS Shell Dlg"));
	return TRUE;
}

void CChannelMappingControls::OnClose()
{
	if (m_ppButtons)
	{
		for (int i1 = 0; i1 < m_nButtonsCount; i1++)
		{
			if (m_ppButtons[i1] != NULL)
			{
				m_ppButtons[i1]->DestroyWindow();
				m_ppButtons[i1] = NULL;
			}
		}
		delete[] m_ppButtons;
		m_ppButtons = NULL;
	}
	m_nButtonsCount = 0;

	font.DeleteObject();

	__super::OnClose();
}

CChannelMappingControls::~CChannelMappingControls()
{
	if (m_ppButtons)
	{
		for (int i1 = 0; i1 < m_nButtonsCount; i1++)
		{
			if (m_ppButtons[i1] != NULL)
			{
				delete m_ppButtons[i1];
				m_ppButtons[i1] = NULL;
			}
		}
		delete[] m_ppButtons;
		m_ppButtons = NULL;
	}
	m_nButtonsCount = 0;
}

void CChannelMappingControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CChannelMappingControls, CDialogEx)
	ON_BN_CLICKED(IDC_ALL_BUTTON, &CChannelMappingControls::OnBnClickedAllButton)
	ON_BN_CLICKED(IDC_NONE_BUTTON, &CChannelMappingControls::OnBnClickedNoneButton)
	ON_BN_CLICKED(IDC_APPLY_BUTTON, &CChannelMappingControls::OnBnClickedApplyButton)
	ON_BN_CLICKED(IDC_CHANNEL_CHECK, &CChannelMappingControls::OnBnClickedChannelCheck)
	ON_WM_PAINT()
END_MESSAGE_MAP()

void CChannelMappingControls::EnableDisableUserInterfaceControls(bool enable)
{
	if (glob == NULL)
		return;

	bool enable_com = (glob->HaveCh() && glob->IsRun() && enable);
	glob->EnableCtrl(this, IDC_ALL_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_NONE_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_APPLY_BUTTON, enable_com);

	/*
	LONG channels_count = 0;
	if (glob->ch_active_channels_ctrl)
	{
		glob->ch_active_channels_ctrl->get_MaxCount(&channels_count);

		for (int i1 = 0; i1 < channels_count; i1++)
	{
			if (m_ppButtons[i1] != NULL)
				m_ppButtons[i1]->EnableWindow(enable_com);
		}
	}
	*/
}

void CChannelMappingControls::OnBnClickedChannelCheck()
{
	const MSG* message = GetCurrentMessage();
	HWND hwnd = (HWND)message->lParam;

	LONG channels_count = 0;
	glob->ch_active_channels_ctrl->get_MaxCount(&channels_count);

	for (int i1 = 0; i1 < channels_count; i1++)
	{
		if (m_ppButtons[i1]->GetSafeHwnd() == hwnd)
		{
			// process click of checkbox
			if (m_ppButtons[i1]->GetCheck() == BST_CHECKED)
			{
			}
			else
			{
			}
			return;
		}
	}
}

void CChannelMappingControls::OnBnClickedAllButton()
{
	do
	{
		LONG channels_count = 0;
		HRESULT hr = glob->ch_active_channels_ctrl->get_MaxCount(&channels_count);

		if (hr != S_OK)
			break;

		for (int i1 = 0; i1 < channels_count; i1++)
			m_ppButtons[i1]->SetCheck(BST_CHECKED);

	} while (false);
}

void CChannelMappingControls::OnBnClickedNoneButton()
{
	do
	{
		LONG channels_count = 0;
		HRESULT hr = glob->ch_active_channels_ctrl->get_MaxCount(&channels_count);

		if (hr != S_OK)
			break;

		for (int i1 = 0; i1 < channels_count; i1++)
			m_ppButtons[i1]->SetCheck(BST_UNCHECKED);

	} while (false);
}

void CChannelMappingControls::OnBnClickedApplyButton()
{
	do
	{
		if (!m_ppButtons || !glob || !glob->ch_active_channels_ctrl)
			break;

		LONG channels_count = 0;
		HRESULT hr = glob->ch_active_channels_ctrl->get_MaxCount(&channels_count);

		if (hr != S_OK)
			break;

		LONG* pMask = new LONG[channels_count];
		for (int i1 = 0; i1 < channels_count; i1++)
		{
			if (m_ppButtons[i1]->GetCheck() == BST_CHECKED)
			{
				pMask[i1] = 1;
			}
			else
			{
				pMask[i1] = 0;
			}
		}

		if (glob->ch_active_channels_ctrl)
			glob->ch_active_channels_ctrl->SetActiveMask(channels_count, pMask);

		delete[] pMask;

	} while (false);
}

void CChannelMappingControls::InitializeGUI(void)
{
	do
	{
		if (m_fGUI_initialized)
			break;
		if (!glob || !glob->ch_active_channels_ctrl)
			break;

		LONG nMaxChannelsNumber = 0;
		glob->ch_active_channels_ctrl->get_MaxCount(&nMaxChannelsNumber);

		if (!nMaxChannelsNumber)
			break;

		// create number of buttons according aperture size
		m_ppButtons = new CButton * [nMaxChannelsNumber];
		ZeroMemory(m_ppButtons, sizeof(CButton*) * nMaxChannelsNumber);
		m_nButtonsCount = nMaxChannelsNumber;

		int x1, y1, x2, y2, w, h, dx, dy, start_x, start_y;
		start_x = 20;
		start_y = 35;
		w = 35; h = 20;
		dx = 10; dy = 5;
		x1 = start_x;
		y1 = start_y;
		x2 = x1 + w;
		y2 = y1 + h;
		for (int i1 = 0; i1 < m_nButtonsCount; i1++)
		{
			CString str = L"";
			str.Format(L"%d", i1 + 1);
			CButton* btn = new CButton();
			btn->Create(str, WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, CRect(x1, y1, x2, y2), this, IDC_CHANNEL_CHECK);
			btn->SetFont(&font);
			m_ppButtons[i1] = btn;
			x1 += (w + dx);
			if ((i1 + 1) % 8 == 0)
			{
				x1 = start_x;
				y1 += (h + dy);
				y2 = y1 + h;
			}
			x2 = x1 + w;
		}

		// get and apply current state
		PLONG pDataBuffer = new LONG[m_nButtonsCount];
		ZeroMemory(pDataBuffer, m_nButtonsCount);

		glob->ch_active_channels_ctrl->GetActiveMask(m_nButtonsCount, pDataBuffer);

		for (int i = 0; i < m_nButtonsCount; i++)
		{
			if (!m_ppButtons[i])
				continue;

			m_ppButtons[i]->SetCheck(pDataBuffer[i] ? BST_CHECKED : BST_UNCHECKED);
		}
		delete[] pDataBuffer;

		m_fGUI_initialized = true;
	} while (false);
}
