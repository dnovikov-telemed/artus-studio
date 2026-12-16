
#pragma once
#include "stdafx.h"

class CTxPulsesControls : public CDialogEx
{
	DECLARE_DYNAMIC(CTxPulsesControls)

public:
	CTxPulsesControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CTxPulsesControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_TX_PULSES };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

	void SetWavefromPattern(int nPulsesNum, int nPulsePeriod, int nPulseWidth, int nPulsePolarity, int nPulserAmperage);
	void UpdateControls(void);

	PLONG m_pUsageModeValues;
	PLONG m_pFrequenciesValues;
	PLONG m_pFrequenciesHarmonic;
	PLONG m_pState;
	PLONG m_pDuration;
	LONG nEntriesNumber;
	LONG nClockFormatType;
	LONG nClockNumerator;
	LONG nClockDenominator;
	int m_nPulsesNum;
	int m_nPulsePeriod;
	int m_nPulserAmperage;
	int m_nPulseWidth;
	int m_nPulsePolarity;
	bool m_nflag;
public:
	void EnableDisableUserInterfaceControls(bool enbale);
	void InitializeGUI(void);
	afx_msg void OnDeltaposPeriodsSpin(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnDeltaposPulsePeriodSpin(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnDeltaposPulseWidthSpin(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnEnChangePeriodsEdit();
	afx_msg void OnEnChangePulsePeriodEdit();
	afx_msg void OnEnChangePulseWidthEdit();
	afx_msg void OnCbnSelchangeFirstPulsePolarityCombo();
	afx_msg void OnCbnSelchangePulseCurrentCombo();
	afx_msg void OnCbnSelchangeWaveformUsagemodeCombo();
	afx_msg void OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct);
	afx_msg void OnBnClickedBtnUpdatewf();
	CEdit m_periods_edit;
	CEdit m_pulse_period_edit;
	CEdit m_pulse_width_edit;
	bool m_fGUI_initialized;
	CComboBox m_first_pulse_polarity_combo;
	CComboBox m_pulse_current_combo;
	CComboBox m_harmonic_combo;
	CComboBox m_comboUsageModes;
};
