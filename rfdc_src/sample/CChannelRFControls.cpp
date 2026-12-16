
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CChannelRFControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

#include "CTxPulsesControls.h"
#include "CApertureControls.h"
#include "CChannelMappingControls.h"
#include "CAGCControls.h"
#include "CAFEControls.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CChannelRFControls, CDialogEx)

CChannelRFControls::CChannelRFControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_CHANNEL_RF_CONTROLS, pParent)
{
}

CChannelRFControls::~CChannelRFControls()
{
}

BOOL CChannelRFControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	TCITEM tcItem;
	tcItem.mask = TCIF_TEXT;

	// add items to transmit tab control
	tcItem.pszText = _T("Transmit Pulses");
	m_transmit_tab.InsertItem(0, &tcItem);
	tcItem.pszText = _T("Aperture");
	m_transmit_tab.InsertItem(1, &tcItem);

	// add items to receive tab control
	tcItem.pszText = _T("Channel mapping");
	m_receive_tab.InsertItem(0, &tcItem);
	tcItem.pszText = _T("AGC");
	m_receive_tab.InsertItem(1, &tcItem);
	tcItem.pszText = _T("AFE");
	m_receive_tab.InsertItem(2, &tcItem);

	// create transmit tab pages
	m_tx_pulses_controls = new CTxPulsesControls();
	m_tx_pulses_controls->Create(IDD_TX_PULSES, &m_transmit_tab);
	m_tx_pulses_controls->InitializeGUI();

	m_aperture_controls = new CApertureControls();
	m_aperture_controls->Create(IDD_APERTURE, &m_transmit_tab);
	m_aperture_controls->InitializeGUI();

	// create receive tab pages
	m_channel_mapping_controls = new CChannelMappingControls();
	m_channel_mapping_controls->Create(IDD_CHANNEL_MAPPING, &m_receive_tab);
	m_channel_mapping_controls->InitializeGUI();

	m_agc_controls = new CAGCControls();
	m_agc_controls->Create(IDD_AGC, &m_receive_tab);
	m_agc_controls->UpdateUserInterfaceControls();

	m_afe_controls = new CAFEControls();
	m_afe_controls->Create(IDD_AFE, &m_receive_tab);
	m_afe_controls->InitializeGUI();

	CRect rcItem;
	CRect rcPage;
	int x, y, w, h;

	// set position of transmit tab pages
	m_transmit_tab.GetItemRect(0, &rcItem);
	m_transmit_tab.GetWindowRect(&rcPage);
	m_transmit_tab.AdjustRect(FALSE, &rcPage);
	x = rcItem.left;
	y = rcItem.bottom + 1;
	w = rcPage.Width() + 2;
	h = rcPage.Height() + 2;
	m_tx_pulses_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_aperture_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);

	// set position of receive tab pages
	m_receive_tab.GetItemRect(0, &rcItem);
	m_receive_tab.GetWindowRect(&rcPage);
	m_receive_tab.AdjustRect(FALSE, &rcPage);
	x = rcItem.left;
	y = rcItem.bottom + 1;
	w = rcPage.Width() + 2;
	h = rcPage.Height() + 2;
	m_channel_mapping_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_agc_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);
	m_afe_controls->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER);

	// show first transmit tab page and hide others
	m_tx_pulses_controls->ShowWindow(SW_SHOW);
	m_aperture_controls->ShowWindow(SW_HIDE);
	// show first receive tab page and hide others
	m_channel_mapping_controls->ShowWindow(SW_SHOW);
	m_agc_controls->ShowWindow(SW_HIDE);
	m_afe_controls->ShowWindow(SW_HIDE);

	return TRUE;
}

void CChannelRFControls::OnClose()
{
	if (m_tx_pulses_controls != NULL)
		m_tx_pulses_controls->DestroyWindow();
	if (m_aperture_controls != NULL)
		m_aperture_controls->DestroyWindow();
	if (m_channel_mapping_controls != NULL)
		m_channel_mapping_controls->DestroyWindow();
	if (m_agc_controls != NULL)
		m_agc_controls->DestroyWindow();
	if (m_afe_controls != NULL)
		m_afe_controls->DestroyWindow();

	__super::OnClose();
}

void CChannelRFControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_CHANNEL_FRAMES_EDIT, m_channel_frames_edit);
	DDX_Control(pDX, IDC_TRANSMIT_TAB, m_transmit_tab);
	DDX_Control(pDX, IDC_RECEIVE_TAB, m_receive_tab);
}

BEGIN_MESSAGE_MAP(CChannelRFControls, CDialogEx)
	ON_BN_CLICKED(IDC_CHANNEL_FRAMES_CONFIRM_BUTTON, &CChannelRFControls::OnBnClickedChannelFramesConfirmButton)
	ON_NOTIFY(TCN_SELCHANGE, IDC_TRANSMIT_TAB, &CChannelRFControls::OnSelchangeTransmitTabcontrol)
	ON_NOTIFY(TCN_SELCHANGE, IDC_RECEIVE_TAB, &CChannelRFControls::OnSelchangeReceiveTabcontrol)
	ON_WM_PAINT()
END_MESSAGE_MAP()

void CChannelRFControls::OnSelchangeTransmitTabcontrol(NMHDR* pNMHDR, LRESULT* pResult)
{
	if (pResult != NULL)
		*pResult = 0;

	int idx = m_transmit_tab.GetCurSel();
	if (idx == 0)
		m_tx_pulses_controls->ShowWindow(SW_SHOW);
	if (idx == 1)
		m_aperture_controls->ShowWindow(SW_SHOW);
	if (idx != 0)
		m_tx_pulses_controls->ShowWindow(SW_HIDE);
	if (idx != 1)
		m_aperture_controls->ShowWindow(SW_HIDE);
}

void CChannelRFControls::OnSelchangeReceiveTabcontrol(NMHDR* pNMHDR, LRESULT* pResult)
{
	if (pResult != NULL)
		*pResult = 0;

	LONG nSource = 0;
	if (glob->m_pUsgDataSourceRF)
		glob->m_pUsgDataSourceRF->get_Current(&nSource);

	bool enable_com = false;
	if (nSource != 4)
		enable_com = false;
	else
		enable_com = true;

	int idx = m_receive_tab.GetCurSel();
	if (idx == 0)
	{
		m_channel_mapping_controls->ShowWindow(SW_SHOW);
		m_channel_mapping_controls->EnableDisableUserInterfaceControls(enable_com);
	}
	if (idx == 1 && glob->HaveCh())
	{
		m_agc_controls->ShowWindow(SW_SHOW);
		m_agc_controls->UpdateUserInterfaceControls();
		m_agc_controls->EnableDisableUserInterfaceControls(enable_com);
	}
	else
		m_agc_controls->ShowWindow(SW_HIDE);

	if (idx == 2)
	{
		m_afe_controls->ShowWindow(SW_SHOW);
		m_afe_controls->EnableDisableUserInterfaceControls(enable_com);
	}

	if (idx != 0)
		m_channel_mapping_controls->ShowWindow(SW_HIDE);
	if (idx != 1)
		m_agc_controls->ShowWindow(SW_HIDE);
	if (idx != 2)
		m_afe_controls->ShowWindow(SW_HIDE);
}

void CChannelRFControls::EnableDisableUserInterfaceControls(bool enable)
{
	if (glob == NULL)
		return;

	bool enable_com = (glob->HaveCh() && glob->IsRun() && enable);

	glob->EnableCtrl(this, IDC_CHANNEL_FRAMES_EDIT, enable_com);
	glob->EnableCtrl(this, IDC_CHANNEL_FRAMES_CONFIRM_BUTTON, enable_com);

	LONG nSource = 0;
	if (glob->m_pUsgDataSourceRF)
		glob->m_pUsgDataSourceRF->get_Current(&nSource);

	if (nSource != 4)
		enable_com = false;
	else
		enable_com = true;

	if (m_tx_pulses_controls != NULL)
		m_tx_pulses_controls->EnableDisableUserInterfaceControls(enable_com);
	if (m_aperture_controls != NULL)
		m_aperture_controls->EnableDisableUserInterfaceControls(enable_com);
	if (m_channel_mapping_controls != NULL)
		m_channel_mapping_controls->EnableDisableUserInterfaceControls(enable_com);
	if (m_agc_controls != NULL)
		m_agc_controls->EnableDisableUserInterfaceControls(enable_com);
	if (m_afe_controls != NULL)
		m_afe_controls->EnableDisableUserInterfaceControls(enable_com);
}

void CChannelRFControls::UpdateUserInterfaceControls()
{
	if (m_agc_controls != NULL)
		m_agc_controls->UpdateUserInterfaceControls();
}

void CChannelRFControls::OnBnClickedChannelFramesConfirmButton()
{
	CString strValue;
	m_channel_frames_edit.GetWindowTextW(strValue);
	int n_B_to_channels = _tstoi(strValue.GetString());
	do
	{
		if (n_B_to_channels < 0 || n_B_to_channels > 1023)
			break;


		if (!glob || !glob->ch_b_frames_to_channel_ctrl)
			break;

		HRESULT hr = glob->ch_b_frames_to_channel_ctrl->SetProportion(SCAN_MODE_B, SCAN_MODE_RFB, n_B_to_channels);

		if (hr != S_OK)
			break;

	} while (false);
}

void CChannelRFControls::UpdateGUI()
{
	m_tx_pulses_controls->InitializeGUI();
	m_aperture_controls->InitializeGUI();
	m_channel_mapping_controls->InitializeGUI();
	m_agc_controls->UpdateUserInterfaceControls();
	m_afe_controls->InitializeGUI();

	LONG n_B_to_channels = 0;
	if (glob->ch_b_frames_to_channel_ctrl)
		glob->ch_b_frames_to_channel_ctrl->GetProportion(SCAN_MODE_B, SCAN_MODE_RFB, &n_B_to_channels);

	CString tProportion;
	if (glob)
	{
		tProportion.Format(_T("%d"), n_B_to_channels);
		m_channel_frames_edit.SetWindowTextW(tProportion);
	}
	else
	{
		tProportion.Format(_T("N/A"));
		m_channel_frames_edit.SetWindowTextW(tProportion);
	}
}
