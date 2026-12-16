
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CTxPulsesControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CTxPulsesControls, CDialogEx)

CTxPulsesControls::CTxPulsesControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_TX_PULSES, pParent)
	, m_pUsageModeValues(NULL)
	, m_pFrequenciesValues(NULL)
	, m_pFrequenciesHarmonic(NULL)
	, m_pState(NULL)
	, m_pDuration(NULL)
	, nEntriesNumber(0)
	, nClockFormatType(0)
	, nClockNumerator(0)
	, nClockDenominator(0)
	, m_nPulsesNum(0)
	, m_nPulsePeriod(0)
	, m_nPulserAmperage(0)
	, m_nPulseWidth(0)
	, m_nPulsePolarity(0)
	, m_nflag(false)
{

}

CTxPulsesControls::~CTxPulsesControls()
{
	if (m_pState)
		delete[] m_pState;
	if (m_pDuration)
		delete[] m_pDuration;
	if (m_pUsageModeValues)
		delete[] m_pUsageModeValues;
}

BOOL CTxPulsesControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	m_fGUI_initialized = false;
	return TRUE;
}

void CTxPulsesControls::OnClose()
{
	__super::OnClose();
}

void CTxPulsesControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_PERIODS_EDIT, m_periods_edit);
	DDX_Control(pDX, IDC_PULSE_PERIOD_EDIT, m_pulse_period_edit);
	DDX_Control(pDX, IDC_PULSE_WIDTH_EDIT, m_pulse_width_edit);
	DDX_Control(pDX, IDC_FIRST_PULSE_POLARITY_COMBO, m_first_pulse_polarity_combo);
	DDX_Control(pDX, IDC_PULSE_CURRENT_COMBO, m_pulse_current_combo);
	DDX_Control(pDX, IDC_WAVEFORM_USAGEMODE_COMBO, m_comboUsageModes);
}

BEGIN_MESSAGE_MAP(CTxPulsesControls, CDialogEx)
	ON_NOTIFY(UDN_DELTAPOS, IDC_PERIODS_SPIN, &CTxPulsesControls::OnDeltaposPeriodsSpin)
	ON_NOTIFY(UDN_DELTAPOS, IDC_PULSE_PERIOD_SPIN, &CTxPulsesControls::OnDeltaposPulsePeriodSpin)
	ON_NOTIFY(UDN_DELTAPOS, IDC_PULSE_WIDTH_SPIN, &CTxPulsesControls::OnDeltaposPulseWidthSpin)
	ON_EN_CHANGE(IDC_PERIODS_EDIT, &CTxPulsesControls::OnEnChangePeriodsEdit)
	ON_EN_CHANGE(IDC_PULSE_PERIOD_EDIT, &CTxPulsesControls::OnEnChangePulsePeriodEdit)
	ON_EN_CHANGE(IDC_PULSE_WIDTH_EDIT, &CTxPulsesControls::OnEnChangePulseWidthEdit)
	ON_CBN_SELCHANGE(IDC_FIRST_PULSE_POLARITY_COMBO, &CTxPulsesControls::OnCbnSelchangeFirstPulsePolarityCombo)
	ON_CBN_SELCHANGE(IDC_PULSE_CURRENT_COMBO, &CTxPulsesControls::OnCbnSelchangePulseCurrentCombo)
	ON_CBN_SELCHANGE(IDC_WAVEFORM_USAGEMODE_COMBO, &CTxPulsesControls::OnCbnSelchangeWaveformUsagemodeCombo)
	ON_WM_PAINT()
	ON_WM_DRAWITEM()
	ON_BN_CLICKED(IDC_BTN_UPDATEWF, &CTxPulsesControls::OnBnClickedBtnUpdatewf)
END_MESSAGE_MAP()

void CTxPulsesControls::EnableDisableUserInterfaceControls(bool enable)
{
	if (glob == NULL)
		return;

	bool enable_com = (enable && glob->HaveCh() && glob->IsRun());

	LONG nSource = 0;
	if (glob->m_pUsgDataSourceRF)
		glob->m_pUsgDataSourceRF->get_Current(&nSource);

	bool enable_source = false;
	if (nSource != 4)
		enable_source = false;
	else
		enable_source = true;

	LONG nMode = 0;
	LONG nFrequency = 0;
	LONG nHarmonic = 0;
	if (glob->ch_tx_pulses_ctrl)
		glob->ch_tx_pulses_ctrl->GetUsageMode(&nMode, &nFrequency, &nHarmonic);

	bool mode = false;
	if (nMode != 0)
		mode = false;
	else
		mode = true;

	enable_com = mode && enable_com;

	glob->EnableCtrl(this, IDC_PERIODS_EDIT, enable_com);
	glob->EnableCtrl(this, IDC_PERIODS_SPIN, enable_com);
	glob->EnableCtrl(this, IDC_PULSE_PERIOD_EDIT, enable_com);
	glob->EnableCtrl(this, IDC_PULSE_PERIOD_SPIN, enable_com);
	glob->EnableCtrl(this, IDC_PULSE_WIDTH_EDIT, enable_com);
	glob->EnableCtrl(this, IDC_PULSE_WIDTH_SPIN, enable_com);
	glob->EnableCtrl(this, IDC_FIRST_PULSE_POLARITY_COMBO, enable_com);
	glob->EnableCtrl(this, IDC_PULSE_CURRENT_COMBO, enable_com);
	glob->EnableCtrl(this, IDC_WAVEFORM_USAGEMODE_COMBO, (enable_source && glob->HaveCh() && glob->IsRun()));
	glob->EnableCtrl(this, IDC_PIC_WAVEFORM, enable_com);
	glob->EnableCtrl(this, IDC_BTN_UPDATEWF, enable_com);
}

//---------------------------------------------------
void CTxPulsesControls::InitializeGUI(void)
{
	bool enable = false;
	do
	{
		if (!glob)
			break;
		if (!glob->ch_tx_pulses_ctrl)
			break;
		if (m_fGUI_initialized)
			break;

		VALUE_STEPPING nRepeatCnt = { 0,0,0 };
		VALUE_STEPPING nPatternWdth = { 0,0,0 };
		VALUE_STEPPING nPulseWdth = { 0,0,0 };
		VALUE_STEPPING nPulseSt = { 0,0,0 };
		VALUE_STEPPING nPulserAmp = { 0,0,0 };

		HRESULT hr = glob->ch_tx_pulses_ctrl->GetPatternCaps(&nRepeatCnt, &nPatternWdth, &nPulseWdth, &nPulseSt, &nPulserAmp);
		if (hr == S_FALSE)
			break;

		nEntriesNumber = 0;
		if (glob->ch_tx_pulses_ctrl->GetWaveformSize(&nEntriesNumber) == S_OK)
		{
			m_pState = new LONG[nEntriesNumber];
			m_pDuration = new LONG[nEntriesNumber];

			if (glob->ch_tx_pulses_ctrl->GetWaveform(nEntriesNumber, m_pState, m_pDuration) != S_OK)
			{
				delete[] m_pState;
				m_pState = NULL;
				delete[] m_pDuration;
				m_pDuration = NULL;
			}
		}

		// get clock format for waveform
		nClockFormatType = 0;
		nClockNumerator = 0;
		nClockDenominator = 0;
		hr = glob->ch_tx_pulses_ctrl->GetWaveformClockFormat(&nClockFormatType, &nClockNumerator, &nClockDenominator);
		if (hr != S_OK)
			break;

		// get current pulses state
		LONG nPulsesCount = 0;
		LONG nPulsePeriod = 0;
		LONG nPulseWidth = 0;
		LONG nFirstPulseNegative = 0;
		LONG nPulserAmperage = 0;

		glob->ch_tx_pulses_ctrl->GetPattern(&nPulsesCount, &nPulsePeriod, &nPulseWidth, &nFirstPulseNegative, &nPulserAmperage);

		// init Pulses Values
		m_nPulsesNum = nPulsesCount;
		CString strPulsePeriod;
		strPulsePeriod.Format(_T("%d"), m_nPulsesNum);
		m_periods_edit.SetWindowText(strPulsePeriod);

		m_nPulseWidth = nPulseWidth;
		strPulsePeriod.Format(_T("%d"), m_nPulseWidth);
		m_pulse_width_edit.SetWindowText(strPulsePeriod);

		m_nPulsePeriod = nPulsePeriod;
		strPulsePeriod.Format(_T("%d"), m_nPulsePeriod);
		m_pulse_period_edit.SetWindowText(strPulsePeriod);

		// set range
		CSpinButtonCtrl* pSpin = (CSpinButtonCtrl*)GetDlgItem(IDC_PERIODS_SPIN);
		pSpin->SetRange((short)nRepeatCnt.minimum, (short)nRepeatCnt.maximum);
		pSpin = (CSpinButtonCtrl*)GetDlgItem(IDC_PULSE_PERIOD_SPIN);
		pSpin->SetRange((short)nPatternWdth.minimum, (short)nPatternWdth.maximum);
		pSpin = (CSpinButtonCtrl*)GetDlgItem(IDC_PULSE_WIDTH_SPIN);
		pSpin->SetRange((short)nPulseWdth.minimum, (short)nPulseWdth.maximum);

		m_first_pulse_polarity_combo.SetItemData(m_first_pulse_polarity_combo.AddString(_T("Negative")), 0);
		m_first_pulse_polarity_combo.SetItemData(m_first_pulse_polarity_combo.AddString(_T("Positive")), 1);
		m_nPulsePolarity = nFirstPulseNegative;

		if (m_nPulsePolarity < 0)
			m_first_pulse_polarity_combo.SetCurSel(0);
		else
			m_first_pulse_polarity_combo.SetCurSel(1);

		OnBnClickedBtnUpdatewf();
		m_nflag = true;

		// fill data for pulserAmperage Values
		LONG nValuesCount = 0;
		hr = glob->ch_tx_pulses_ctrl->GetValuesCount(0, &nValuesCount);
		if (hr != S_OK)
			break;
		// values fill.
		for (int i = 1; i < nValuesCount; i++)
		{
			LONG nNumerator = 0;
			LONG nDenominator = 0;
			LONG nUnitsCode = 0;
			LONG nValue = 0;

			if (hr != S_OK)
				break;

			hr = glob->ch_tx_pulses_ctrl->GetCode(PULSER_PARAMETER_PULSER_AMPERAGE, 0, i, &nValue, &nNumerator, &nDenominator, &nUnitsCode);

			if (hr != S_OK)
				break;

			CString strName;
			float fVal = ((float)nValue * (float)nNumerator) / ((float)nDenominator);
			strName.Format(_T("%2.1f"), fVal);

			CString strUnit;
			if (nUnitsCode == TX_UNIT_AMPER)
			{
				strUnit = " [";
				strUnit += _T("A");
				strUnit += "]";
			}
			strName = strName + strUnit;

			m_pulse_current_combo.SetItemData(m_pulse_current_combo.AddString(strName), (i - 1));
		}

		nPulsesCount = 0;
		nPulsePeriod = 0;
		nPulseWidth = 0;
		nFirstPulseNegative = 0;
		nPulserAmperage = 0;

		glob->ch_tx_pulses_ctrl->GetPattern(&nPulsesCount, &nPulsePeriod, &nPulseWidth, &nFirstPulseNegative, &nPulserAmperage);

		int nItemsCount = m_pulse_current_combo.GetCount();
		for (int i = 0; i < nItemsCount; i++)
		{
			if (m_pulse_current_combo.GetItemData(i) == ((nValuesCount - 2) - nPulserAmperage))
			{
				m_pulse_current_combo.SetCurSel(i);
				break;
			}
		}

		UpdateControls();

		// reference mode control initialization.
		LONG nRefModesCount = 0;
		glob->ch_tx_pulses_ctrl->GetUsageModesCount(&nRefModesCount);
		if (nRefModesCount)
		{
			if (m_pUsageModeValues)
				delete[] m_pUsageModeValues;

			m_pUsageModeValues = new LONG[nRefModesCount];
			m_pFrequenciesValues = new LONG[nRefModesCount];
			m_pFrequenciesHarmonic = new LONG[nRefModesCount];

			HRESULT hr = glob->ch_tx_pulses_ctrl->GetUsageModeValues(nRefModesCount, m_pUsageModeValues, m_pFrequenciesValues, m_pFrequenciesHarmonic);

			if (hr != S_OK)
				break;

			CString strEntryName;
			CString strFreq;
			int usage_mode = 0;
			for (int i = 0; i < nRefModesCount; i++)
			{
				switch (m_pUsageModeValues[i])
				{
					case 0:
						// custom mode
						strEntryName = "Custom mode";
						break;
					case 1:		// B-mode
					case 2:
						strEntryName = "B mode";
						if (m_pFrequenciesValues[i])
						{
							strFreq.Format(_T(" %.2f MHz"), (float)m_pFrequenciesValues[i] / 1000000.);
						}
						else
						{
							strFreq = ", Freq. Auto";
						}
						strEntryName += strFreq;
						break;
					case 3:
					case 4:
					case 5:
					case 6:
					case 7:
					case 9:
					default:
						strEntryName = "unknown mode";
						break;
				}
				m_comboUsageModes.SetItemDataPtr(m_comboUsageModes.AddString(strEntryName), &m_pUsageModeValues[i]);

			}

			// Check usage mode and enable/disable controls
			LONG UsageMode = 0;
			LONG Frequency = 0;
			LONG Harmonic = 0;
			HRESULT hr_usage_mode = glob->ch_tx_pulses_ctrl->GetUsageMode(&UsageMode, &Frequency, &Harmonic);
			if (hr_usage_mode == S_OK)
			{
				if (UsageMode != 0)
				{
					enable = false;
				}
				else
				{
					enable = true;
				}
			}
			int nItemsCount = m_comboUsageModes.GetCount();
			for (int i = 0; i < nItemsCount; i++)
			{
				if (i == UsageMode)
				{
					m_comboUsageModes.SetCurSel(i);
					break;
				}
			}
		}
		m_fGUI_initialized = true;

	} while (false);
}

void CTxPulsesControls::OnEnChangePeriodsEdit()
{
	// TODO:  If this is a RICHEDIT control, the control will not
	// send this notification unless you override the CDialogEx::OnInitDialog()
	// function and call CRichEditCtrl().SetEventMask()
	// with the ENM_CHANGE flag ORed into the mask.

}

void CTxPulsesControls::OnDeltaposPeriodsSpin(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMUPDOWN pNMUpDown = reinterpret_cast<LPNMUPDOWN>(pNMHDR);

	LONG nPulsesNum = (pNMUpDown->iDelta) + m_nPulsesNum;
	SetWavefromPattern(nPulsesNum, m_nPulsePeriod, m_nPulseWidth, m_nPulsePolarity, m_nPulserAmperage);
	*pResult = 0;
}

//---------------------------------------------------

void CTxPulsesControls::OnEnChangePulsePeriodEdit()
{
	// TODO:  If this is a RICHEDIT control, the control will not
	// send this notification unless you override the CDialogEx::OnInitDialog()
	// function and call CRichEditCtrl().SetEventMask()
	// with the ENM_CHANGE flag ORed into the mask.

}

void CTxPulsesControls::OnDeltaposPulsePeriodSpin(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMUPDOWN pNMUpDown = reinterpret_cast<LPNMUPDOWN>(pNMHDR);

	LONG nPulsePeriod = (pNMUpDown->iDelta) + m_nPulsePeriod; // pNMUpDown->iPos + 
	CSpinButtonCtrl* pSpin = (CSpinButtonCtrl*)GetDlgItem(IDC_PULSE_WIDTH_EDIT);
	LONG nPulseWidth = m_nPulseWidth;
	if (nPulseWidth > nPulsePeriod)
	{
		nPulseWidth = nPulsePeriod;
	}
	pSpin->SetRange(1, (short)nPulsePeriod);
	pSpin->SetPos(nPulseWidth);

	SetWavefromPattern(m_nPulsesNum, nPulsePeriod, nPulseWidth, m_nPulsePolarity, m_nPulserAmperage);

	*pResult = 0;
}

//---------------------------------------------------

void CTxPulsesControls::OnEnChangePulseWidthEdit()
{
	// TODO:  If this is a RICHEDIT control, the control will not
	// send this notification unless you override the CDialogEx::OnInitDialog()
	// function and call CRichEditCtrl().SetEventMask()
	// with the ENM_CHANGE flag ORed into the mask.

}

void CTxPulsesControls::OnDeltaposPulseWidthSpin(NMHDR* pNMHDR, LRESULT* pResult)
{
	LPNMUPDOWN pNMUpDown = reinterpret_cast<LPNMUPDOWN>(pNMHDR);
	// TODO: Add your control notification handler code here
	LONG nPulseWidth = pNMUpDown->iDelta + m_nPulseWidth;
	SetWavefromPattern(m_nPulsesNum, m_nPulsePeriod, nPulseWidth, m_nPulsePolarity, m_nPulserAmperage);
	*pResult = 0;
}

//---------------------------------------------------

void CTxPulsesControls::OnCbnSelchangeFirstPulsePolarityCombo()
{
	m_nflag = false;
	int nPulsePolarity = m_first_pulse_polarity_combo.GetCurSel() == 1 ? 1 : -1;
	SetWavefromPattern(m_nPulsesNum, m_nPulsePeriod, m_nPulseWidth, nPulsePolarity, m_nPulserAmperage);
}

//---------------------------------------------------

void CTxPulsesControls::OnCbnSelchangePulseCurrentCombo()
{
	LONG nValuesCount = 0;
	glob->ch_tx_pulses_ctrl->GetValuesCount(0, &nValuesCount);
	nValuesCount = nValuesCount - 2; // - 2 indexing from zero and discard unknown value
	int nPulserAmperage = m_pulse_current_combo.GetCurSel();
	SetWavefromPattern(m_nPulsesNum, m_nPulsePeriod, m_nPulseWidth, m_nPulsePolarity, nValuesCount - nPulserAmperage);
}
void CTxPulsesControls::OnCbnSelchangeWaveformUsagemodeCombo()
{
	do
	{
		if (!glob || !glob->ch_tx_pulses_ctrl)
			break;

		LONG nMode = m_comboUsageModes.GetCurSel();

		HRESULT hr = glob->ch_tx_pulses_ctrl->SetUsageMode(nMode, m_pFrequenciesValues[nMode], m_pFrequenciesHarmonic[nMode]);
		if (hr != S_OK)
			break;

		if (nMode == 0)
		{
			LONG nPulsesCount = 0;
			LONG nPulsePeriod = 0;
			LONG nPulseWidth = 0;
			LONG nFirstPulseNegative = 0;
			LONG nPulserAmperage = 0;

			glob->ch_tx_pulses_ctrl->GetPattern(&nPulsesCount, &nPulsePeriod, &nPulseWidth, &nFirstPulseNegative, &nPulserAmperage);

			m_nPulsePolarity = nFirstPulseNegative;
			if (m_nPulsePolarity < 0)
				m_first_pulse_polarity_combo.SetCurSel(0);
			else
				m_first_pulse_polarity_combo.SetCurSel(1);
		}
		// custom mode, redraw pulses
		OnBnClickedBtnUpdatewf();

		if (nMode != 0)
		{
			EnableDisableUserInterfaceControls(false);
			OnBnClickedBtnUpdatewf();
		}
		else
		{
			EnableDisableUserInterfaceControls(true);
			OnBnClickedBtnUpdatewf();
		}
	} while (false);
}

void CTxPulsesControls::SetWavefromPattern(int nPulsesNum, int nPulsePeriod, int nPulseWidth, int nPulsePolarity, int nPulserAmperage)
{
	do
	{
		if (!glob)
			break;
		if (!glob->ch_tx_pulses_ctrl)
			break;

		int nCount = nPulsesNum;
		int nPeriod = nPulsePeriod;
		int nWidth = nPulseWidth;
		int nPolarity = nPulsePolarity;

		VALUE_STEPPING nRepeatCnt = { 0,0,0 };
		VALUE_STEPPING nPatternWdth = { 0,0,0 };
		VALUE_STEPPING nPulseWdth = { 0,0,0 };
		VALUE_STEPPING nPulseSt = { 0,0,0 };
		VALUE_STEPPING nPulserAmp = { 0,0,0 };

		HRESULT hr = glob->ch_tx_pulses_ctrl->GetPatternCaps(&nRepeatCnt, &nPatternWdth, &nPulseWdth, &nPulseSt, &nPulserAmp);
		if (hr == S_OK)
		{
			nCount = min(nRepeatCnt.maximum, max(nRepeatCnt.minimum, nCount));
			nPeriod = min(nPatternWdth.maximum, max(nPatternWdth.minimum, nPeriod));
			nWidth = min(nPulseWdth.maximum, max(nPulseWdth.minimum, nWidth));
			nWidth = min(nWidth, nPeriod);
		}

		bool fPatternChanged = false;
		if ((nCount != m_nPulsesNum) || (nPeriod != m_nPulsePeriod) || (m_nPulseWidth != nWidth) || (m_nPulsePolarity != nPulsePolarity) || (m_nPulserAmperage != nPulserAmperage))
		{
			// pattern must be changed.
			fPatternChanged = true;
			if (glob && glob->ch_tx_pulses_ctrl)
			{
				HRESULT hr = glob->ch_tx_pulses_ctrl->SetPattern(nCount, nPeriod, nWidth, nPulsePolarity, nPulserAmperage);
				if (hr != S_OK)
					break;

				m_nPulsesNum = nCount;
				m_nPulsePeriod = nPeriod;
				m_nPulseWidth = nWidth;
				m_nPulsePolarity = nPulsePolarity;
				m_nPulserAmperage = nPulserAmperage;
			}
		}

		UpdateControls();

		if (!fPatternChanged)
			break;

		LONG UsageMode = 0;
		LONG Frequency = 0;
		LONG Harmonic = 0;
		hr = glob->ch_tx_pulses_ctrl->GetUsageMode(&UsageMode, &Frequency, &Harmonic);
		if (hr != S_OK)
			break;
		if (UsageMode != 0)
			break;
		// custom mode, redraw pulses
		OnBnClickedBtnUpdatewf();
	} while (false);
}

void CTxPulsesControls::UpdateControls(void)
{
	do
	{
		CString strPulsesCount;
		CString strPulseWidth;
		CString strPulsePeriod;

		if (nClockFormatType == 2)
		{
			// known data format
			float dblNewValue = (float)m_nPulsePeriod * (float)nClockDenominator / (float)nClockNumerator;
			dblNewValue /= 1000000000.;
			strPulsePeriod.Format(_T("%.3f [ns]"), dblNewValue);

			dblNewValue = (float)m_nPulseWidth * (float)nClockDenominator / (float)nClockNumerator;
			dblNewValue /= 1000000000.;
			strPulseWidth.Format(_T("%.3f [ns]"), dblNewValue);
		}
		else if (nClockFormatType == 1)
		{
			// known data format
			float dblNewValue = (float)m_nPulsePeriod * (float)nClockDenominator / (float)nClockNumerator;
			dblNewValue /= 10.;
			strPulsePeriod.Format(_T("%.3f [ns]"), dblNewValue);

			dblNewValue = (float)m_nPulseWidth * (float)nClockDenominator / (float)nClockNumerator;
			dblNewValue /= 10.;
			strPulseWidth.Format(_T("%.3f [ns]"), dblNewValue);
		}
		else
		{
			// unknown format specified.
			strPulsePeriod.Format(_T("%d"), m_nPulsePeriod);
			strPulseWidth.Format(_T("%d"), m_nPulseWidth);
		}
		strPulsesCount.Format(_T("%d"), m_nPulsesNum);

		m_periods_edit.SetWindowText(strPulsesCount);
		m_pulse_period_edit.SetWindowText(strPulsePeriod);
		m_pulse_width_edit.SetWindowText(strPulseWidth);
		if (m_nflag == false)
		{
			//m_first_pulse_polarity_combo.SetCurSel(m_nPulsePolarity < 0 ? 1 : 0);
			OnBnClickedBtnUpdatewf();
		}

	} while (false);
}

void CTxPulsesControls::OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct)
{
	do
	{
		if (nIDCtl != IDC_PIC_WAVEFORM)
			break;

		// fill rect and draw cross
		RECT rcClient;
		::GetClientRect(lpDrawItemStruct->hwndItem, &rcClient);
		::ExtTextOut(lpDrawItemStruct->hDC, 0, 0, ETO_OPAQUE, &rcClient, NULL, 0, NULL);
		int x = 0;
		int y = 0;

		if (!m_pState)
		{
			::MoveToEx(lpDrawItemStruct->hDC, x, y, NULL);
			::LineTo(lpDrawItemStruct->hDC, rcClient.right - 1, rcClient.bottom - 1);
			::LineTo(lpDrawItemStruct->hDC, rcClient.right - 1, rcClient.top);
			::LineTo(lpDrawItemStruct->hDC, rcClient.left, rcClient.bottom - 1);
			::LineTo(lpDrawItemStruct->hDC, rcClient.left, rcClient.top);
			::LineTo(lpDrawItemStruct->hDC, rcClient.right, rcClient.bottom);
			break;
		}

		int nPulsesNum = nEntriesNumber;
		int nCenter = (rcClient.top + rcClient.bottom) / 2;
		y = nCenter;
		::MoveToEx(lpDrawItemStruct->hDC, x, y, NULL);
		for (int i = 0; i < nEntriesNumber; i++)
		{
			if (*(m_pState + i) > 0)
				y = rcClient.top;
			else if (*(m_pState + i) < 0)
				y = rcClient.bottom - 1;
			else
				y = nCenter;

			::LineTo(lpDrawItemStruct->hDC, x, y);
			x += *(m_pDuration + i) * 2;
			::LineTo(lpDrawItemStruct->hDC, x, y);
		}
		::LineTo(lpDrawItemStruct->hDC, x, nCenter);
		::LineTo(lpDrawItemStruct->hDC, rcClient.right, nCenter);



	} while (false);

	CDialogEx::OnDrawItem(nIDCtl, lpDrawItemStruct);
}

void CTxPulsesControls::OnBnClickedBtnUpdatewf()
{
	do
	{
		if (m_pState)
		{
			delete[] m_pState;
			m_pState = NULL;
		}
		if (m_pDuration)
		{
			delete[] m_pDuration;
			m_pDuration = NULL;
		}

		if (!glob)
			break;
		if (!glob->ch_tx_pulses_ctrl)
			break;

		nEntriesNumber = 0;
		if (glob->ch_tx_pulses_ctrl->GetWaveformSize(&nEntriesNumber) == S_OK)
		{
			m_pState = new LONG[nEntriesNumber];
			m_pDuration = new LONG[nEntriesNumber];
			if (glob->ch_tx_pulses_ctrl->GetWaveform(nEntriesNumber, m_pState, m_pDuration) != S_OK)
			{
				delete[] m_pState;
				m_pState = NULL;
				delete[] m_pDuration;
				m_pDuration = NULL;
			}
		}

	} while (false);

	CWnd* pWnd = GetDlgItem(IDC_PIC_WAVEFORM);
	if (pWnd)
	{
		pWnd->Invalidate();
		pWnd->UpdateWindow();
	}
}

