
#pragma once
#include "stdafx.h"

#include "CTxPulsesControls.h"
#include "CApertureControls.h"
#include "CChannelMappingControls.h"
#include "CAGCControls.h"
#include "CAFEControls.h"

class CChannelRFControls : public CDialogEx
{
	DECLARE_DYNAMIC(CChannelRFControls)

public:
	CChannelRFControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CChannelRFControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_CHANNEL_RF_CONTROLS };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

public:
	void EnableDisableUserInterfaceControls(bool enable);
	void UpdateUserInterfaceControls();
	void UpdateGUI();

	CEdit m_channel_frames_edit;
	afx_msg void OnBnClickedChannelFramesConfirmButton();

	CTabCtrl m_transmit_tab;
	// transmit tab pages
	CTxPulsesControls* m_tx_pulses_controls;
	CApertureControls* m_aperture_controls;

	CTabCtrl m_receive_tab;
	// receive tab pages
	CChannelMappingControls* m_channel_mapping_controls;
	CAGCControls* m_agc_controls;
	CAFEControls* m_afe_controls;

	void OnSelchangeTransmitTabcontrol(NMHDR* pNMHDR, LRESULT* pResult);
	void OnSelchangeReceiveTabcontrol(NMHDR* pNMHDR, LRESULT* pResult);

};
