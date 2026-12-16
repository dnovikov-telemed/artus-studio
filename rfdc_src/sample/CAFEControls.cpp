
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CAFEControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CAFEControls, CDialogEx)

CAFEControls::CAFEControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_AFE, pParent)
{
}

CAFEControls::~CAFEControls()
{
}

BOOL CAFEControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	m_fGUI_initialized = false;
	return TRUE;
}

void CAFEControls::OnClose()
{
	__super::OnClose();
}

void CAFEControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_RIN_GAIN_COMBO, m_rin_gain_combo);
	DDX_Control(pDX, IDC_LPF_BW_COMBO, m_lpf_bw_combo);
	DDX_Control(pDX, IDC_HPF_BW_COMBO, m_hpf_bw_combo);
	DDX_Control(pDX, IDC_HPF_ATT_COMBO, m_hpf_att_combo);
	DDX_Control(pDX, IDC_STATIC_RIN_GAIN, m_lblRinGain);
	DDX_Control(pDX, IDC_STATIC_LPF_BW, m_lblLPF_BW);
	DDX_Control(pDX, IDC_STATIC_HPF_BW, m_lblHPF_BW);
	DDX_Control(pDX, IDC_STATIC_HPF_ATT, m_lblHPF_ATT);
}

BEGIN_MESSAGE_MAP(CAFEControls, CDialogEx)
	ON_CBN_SELCHANGE(IDC_RIN_GAIN_COMBO, &CAFEControls::OnCbnSelchangeRinGainCombo)
	ON_CBN_SELCHANGE(IDC_LPF_BW_COMBO, &CAFEControls::OnCbnSelchangeLpfBwCombo)
	ON_CBN_SELCHANGE(IDC_HPF_BW_COMBO, &CAFEControls::OnCbnSelchangeHpfBwCombo)
	ON_CBN_SELCHANGE(IDC_HPF_ATT_COMBO, &CAFEControls::OnCbnSelchangeHpfAttCombo)
	ON_WM_PAINT()
END_MESSAGE_MAP()

void CAFEControls::EnableDisableUserInterfaceControls(bool enable)
{
	bool enable_com = (glob->HaveCh() && glob->IsRun() && enable);
	glob->EnableCtrl(this, IDC_RIN_GAIN_COMBO, enable_com);
	glob->EnableCtrl(this, IDC_LPF_BW_COMBO, enable_com);
	glob->EnableCtrl(this, IDC_HPF_BW_COMBO, enable_com);
	glob->EnableCtrl(this, IDC_HPF_ATT_COMBO, enable_com);

}

void CAFEControls::InitializeGUI(void)
{
	do
	{
		if (m_fGUI_initialized)
			break;
		if (!glob)
			break;
		if (!glob->ch_afe_ctrl)
			break;

		LONG nAfeParamsCount = 0;
		// parameter index: GUI controls pair:
		// 0 - m_rin_gain_combo, m_lblRinGain
		// 1 - m_lpf_bw_combo, m_lblLPF_BW
		// 2 - m_hpf_bw_combo, m_lblHPF_BW
		// 3 - m_hpf_att_combo, m_lblHPF_ATT
		glob->ch_afe_ctrl->GetParametersCount(&nAfeParamsCount);

		if (nAfeParamsCount > 0)
		{
			// fill data for parameter index 0;
			LONG nValuesCount = 0;
			HRESULT hr = glob->ch_afe_ctrl->GetValuesCount(AFE_PARAMETER_IN_RESISTOR_GAIN, &nValuesCount);
			if (hr != S_OK)
				break;

			CString strName = _T("IN resistor/Gain");

			// label fill
			m_lblRinGain.SetWindowText(strName);

			// values fill.
			for (int i = 1; i < nValuesCount; i++)
			{
				LONG nSubparametersCount = 0;
				hr = glob->ch_afe_ctrl->GetSubParametersCount(AFE_PARAMETER_IN_RESISTOR_GAIN, &nSubparametersCount);
				if (hr != S_OK)
					break;

				CString strUnitConn;
				CString strUnit;
				CString strValue;
				CString strInterim;
				float parameter = 0;
				// connect Values if more than one subparameter
				for (int j = 0; j < nSubparametersCount; j++)
				{
					LONG nCurrentValue = 0;
					LONG nNumerator = 0;
					LONG nDenominator = 0;
					LONG nUnitsCode = 0;
					hr = glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_IN_RESISTOR_GAIN, j, i, &nCurrentValue, &nNumerator, &nDenominator, &nUnitsCode);

					if (hr != S_OK)
						break;

					parameter = (((float)nCurrentValue * (float)nNumerator) / (float)nDenominator);
					strInterim.Format(_T("%2.1f"), parameter);
					strInterim += " ";
					strValue += strInterim;

					strUnitConn.Empty();
					strUnit.Empty();
					if (nUnitsCode == AFE_UNIT_NONE)
					{
						strUnit += ("-");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_OHM)
					{
						strUnit += ("Ohm");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_DB)
					{
						strUnit += ("dB");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_HZ)
					{
						strUnit += ("Mhz");
						strUnit += " ";
					}
					strUnitConn += " [";
					strUnitConn += strUnit;
					strUnitConn += "]";
					strValue += strUnitConn;
				}
				m_rin_gain_combo.SetItemData(m_rin_gain_combo.AddString(strValue), i);
			}

			// initialize to default value 7
			int nItemsCount = m_rin_gain_combo.GetCount();
			for (int i = 0; i < nItemsCount; i++)
			{
				if (m_rin_gain_combo.GetItemData(i) == 8)
				{
					m_rin_gain_combo.SetCurSel(i);

					LONG rin_gain_val = 0;
					LONG rin_gain_numerator = 0;
					LONG rin_gain_denominator = 0;
					LONG rin_gain_units = 0;
					glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_IN_RESISTOR_GAIN, 0, i, &rin_gain_val, &rin_gain_numerator, &rin_gain_denominator, &rin_gain_units);
					glob->ch_afe_ctrl->SetCode(AFE_PARAMETER_IN_RESISTOR_GAIN, 0, i, rin_gain_val, rin_gain_numerator, rin_gain_denominator, rin_gain_units);
					break;
				}
			}
		}

		if (nAfeParamsCount > 1)
		{
			LONG nValuesCount = 0;
			HRESULT hr = glob->ch_afe_ctrl->GetValuesCount(AFE_PARAMETER_BANDWIDTH, &nValuesCount);
			if (hr != S_OK)
				break;

			CString strName = _T("Bandwidth");

			// label fill
			m_lblLPF_BW.SetWindowText(strName);

			// values fill
			for (int i = 1; i < nValuesCount; i++)
			{
				LONG nSubparametersCount = 0;
				hr = glob->ch_afe_ctrl->GetSubParametersCount(AFE_PARAMETER_BANDWIDTH, &nSubparametersCount);
				if (hr != S_OK)
					break;

				CString strUnitConn;
				CString strUnit;
				CString strValue;
				CString strInterim;
				float parameter = 0;

				// connect Values if more than one subparameter
				for (int j = 0; j < nSubparametersCount; j++)
				{

					LONG nCurrentValue = 0;
					LONG nNumerator = 0;
					LONG nDenominator = 0;
					LONG nUnitsCode = 0;
					hr = glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_BANDWIDTH, j, i, &nCurrentValue, &nNumerator, &nDenominator, &nUnitsCode);
					if (hr != S_OK)
						break;

					parameter = (((float)nCurrentValue * (float)nNumerator) / (float)nDenominator);
					strInterim.Format(_T("%2.1f"), parameter);
					strInterim += " ";
					strValue += strInterim;

					strUnitConn.Empty();
					strUnit.Empty();
					if (nUnitsCode == AFE_UNIT_NONE)
					{
						strUnit += ("-");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_OHM)
					{
						strUnit += ("Ohm");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_DB)
					{
						strUnit += ("dB");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_HZ)
					{
						strUnit += ("Mhz");
						strUnit += " ";
					}
					strUnitConn += " [";
					strUnitConn += strUnit;
					strUnitConn += "]";
					strValue += strUnitConn;
				}
				m_lpf_bw_combo.SetItemData(m_lpf_bw_combo.AddString(strValue), i);
			}

			// init to default value 18 Mhz (3)
			int nItemsCount = m_lpf_bw_combo.GetCount();
			for (int i = 0; i < nItemsCount; i++)
			{
				if (m_lpf_bw_combo.GetItemData(i) == 4)
				{
					m_lpf_bw_combo.SetCurSel(i);

					LONG bandwidth_val = 0;
					LONG bandwidth_numerator = 0;
					LONG bandwidth_denominator = 0;
					LONG bandwidth_units = 0;
					glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_BANDWIDTH, 0, i, &bandwidth_val, &bandwidth_numerator, &bandwidth_denominator, &bandwidth_units);
					glob->ch_afe_ctrl->SetCode(AFE_PARAMETER_BANDWIDTH, 0, i, bandwidth_val, bandwidth_numerator, bandwidth_denominator, bandwidth_units);
					break;
				}
			}
		}

		if (nAfeParamsCount > 2)
		{
			LONG nSubparametersCount = 0;
			HRESULT hr = glob->ch_afe_ctrl->GetSubParametersCount(AFE_PARAMETER_HIGH_PASS_FILTER, &nSubparametersCount);
			if (hr != S_OK)
				break;

			LONG nValuesCount = 0;
			hr = glob->ch_afe_ctrl->GetValuesCount(AFE_PARAMETER_HIGH_PASS_FILTER, &nValuesCount);
			if (hr != S_OK)
				break;

			CString strName = _T("High-pass Filter cut-off");

			// label fill
			m_hpf_bw_combo.SetWindowText(strName);

			// values fill.
			for (int i = 1; i < nValuesCount; i++)
			{

				LONG nSubparametersCount = 0;
				hr = glob->ch_afe_ctrl->GetSubParametersCount(AFE_PARAMETER_HIGH_PASS_FILTER, &nSubparametersCount);
				if (hr != S_OK)
					break;

				CString strUnitConn;
				CString strUnit;
				CString strValue;
				CString strInterim;
				float parameter = 0;

				// connect Values if more than one subparameter
				for (int j = 0; j < nSubparametersCount; j++)
				{

					LONG nCurrentValue = 0;
					LONG nNumerator = 0;
					LONG nDenominator = 0;
					LONG nUnitsCode = 0;
					hr = glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_HIGH_PASS_FILTER, j, i, &nCurrentValue, &nNumerator, &nDenominator, &nUnitsCode);
					if (hr != S_OK)
						break;

					parameter = (((float)nCurrentValue * (float)nNumerator) / (float)nDenominator);
					strInterim.Format(_T("%2.5f"), parameter);
					strInterim += " ";
					strValue += strInterim;

					strUnitConn.Empty();
					strUnit.Empty();
					if (nUnitsCode == AFE_UNIT_NONE)
					{
						strUnit += ("-");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_OHM)
					{
						strUnit += ("Ohm");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_DB)
					{
						strUnit += ("dB");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_HZ)
					{
						strUnit += ("Mhz");
						strUnit += " ";
					}
					strUnitConn += " [";
					strUnitConn += strUnit;
					strUnitConn += "]";
					strValue += strUnitConn;
				}
				m_hpf_bw_combo.SetItemData(m_hpf_bw_combo.AddString(strValue), i);
			}

			// init to default value (10)
			int nItemsCount = m_hpf_bw_combo.GetCount();
			for (int i = 0; i < nItemsCount; i++)
			{
				if (m_hpf_bw_combo.GetItemData(i) == 11)
				{
					m_hpf_bw_combo.SetCurSel(i);

					LONG Highpass_val = 0;
					LONG Highpass_numerator = 0;
					LONG Highpass_denominator = 0;
					LONG Highpass_units = 0;
					glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_HIGH_PASS_FILTER, 0, i, &Highpass_val, &Highpass_numerator, &Highpass_denominator, &Highpass_units);
					glob->ch_afe_ctrl->SetCode(AFE_PARAMETER_HIGH_PASS_FILTER, 0, i, Highpass_val, Highpass_numerator, Highpass_denominator, Highpass_units);
					break;
				}
			}
		}

		if (nAfeParamsCount > 3)
		{
			LONG nSubparametersCount = 0;
			HRESULT hr = glob->ch_afe_ctrl->GetSubParametersCount(AFE_PARAMETER_HIGH_PASS_FILTER_ATTENUATION, &nSubparametersCount);
			if (hr != S_OK)
				break;

			LONG nValuesCount = 0;
			hr = glob->ch_afe_ctrl->GetValuesCount(AFE_PARAMETER_HIGH_PASS_FILTER_ATTENUATION, &nValuesCount);
			if (hr != S_OK)
				break;

			CString strName = _T("High-pass filter attenuation");

			// label fill
			m_lblHPF_ATT.SetWindowText(strName);

			// values fill.
			for (int i = 1; i < nValuesCount; i++)
			{
				LONG nSubparametersCount = 0;
				hr = glob->ch_afe_ctrl->GetSubParametersCount(AFE_PARAMETER_HIGH_PASS_FILTER_ATTENUATION, &nSubparametersCount);
				if (hr != S_OK)
					break;

				CString strUnitConn;
				CString strUnit;
				CString strValue;
				CString strInterim;
				float parameter = 0;

				// connect Values if more than one subparameter
				for (int j = 0; j < nSubparametersCount; j++)
				{

					LONG nCurrentValue = 0;
					LONG numerator = 0;
					LONG denominator = 0;
					LONG nUnitsCode = 0;
					hr = glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_HIGH_PASS_FILTER_ATTENUATION, j, i, &nCurrentValue, &numerator, &denominator, &nUnitsCode);
					if (hr != S_OK)
						break;

					parameter = (((float)nCurrentValue * (float)numerator) / (float)denominator);
					strInterim.Format(_T("%2.2f"), parameter);
					strInterim += " ";
					strValue += strInterim;

					strUnitConn.Empty();
					strUnit.Empty();
					if (nUnitsCode == AFE_UNIT_NONE)
					{
						strUnit += ("-");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_OHM)
					{
						strUnit += ("Ohm");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_DB)
					{
						strUnit += ("dB");
						strUnit += " ";
					}
					else if (nUnitsCode == AFE_UNIT_HZ)
					{
						strUnit += ("Mhz");
						strUnit += " ";
					}
					strUnitConn += " [";
					strUnitConn += strUnit;
					strUnitConn += "]";
					strValue += strUnitConn;
				}
				m_hpf_att_combo.SetItemData(m_hpf_att_combo.AddString(strValue), i);
			}

			// init to default value 0 dB (3)
			int nItemsCount = m_hpf_att_combo.GetCount();
			for (int i = 0; i < nItemsCount; i++)
			{
				if (m_hpf_att_combo.GetItemData(i) == 1)
				{
					m_hpf_att_combo.SetCurSel(i);

					LONG Highpassatt_val = 0;
					LONG Highpassatt_numerator = 0;
					LONG Highpassatt_denominator = 0;
					LONG Highpassatt_units = 0;
					glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_HIGH_PASS_FILTER_ATTENUATION, 0, i, &Highpassatt_val, &Highpassatt_numerator, &Highpassatt_denominator, &Highpassatt_units);
					glob->ch_afe_ctrl->SetCode(AFE_PARAMETER_HIGH_PASS_FILTER_ATTENUATION, 0, i, Highpassatt_val, Highpassatt_numerator, Highpassatt_denominator, Highpassatt_units);
					break;
				}
			}
		}

		LONG nSource = 0;
		if (glob->m_pUsgDataSourceRF)
			glob->m_pUsgDataSourceRF->get_Current(&nSource);

		if (nSource == 4)
			m_fGUI_initialized = true;

	} while (false);
}

void CAFEControls::OnCbnSelchangeRinGainCombo()
{
	do
	{
		if (!glob || !glob->ch_afe_ctrl)
			break;

		LONG nData = (LONG)m_rin_gain_combo.GetItemData(m_rin_gain_combo.GetCurSel());

		LONG rin_gain_val = 0;
		LONG rin_gain_numerator = 0;
		LONG rin_gain_denominator = 0;
		LONG rin_gain_units = 0;
		glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_IN_RESISTOR_GAIN, 0, nData, &rin_gain_val, &rin_gain_numerator, &rin_gain_denominator, &rin_gain_units);
		glob->ch_afe_ctrl->SetCode(AFE_PARAMETER_IN_RESISTOR_GAIN, 0, nData, rin_gain_val, rin_gain_numerator, rin_gain_denominator, rin_gain_units);

	} while (false);
}

void CAFEControls::OnCbnSelchangeLpfBwCombo()
{
	do
	{
		if (!glob || !glob->ch_afe_ctrl)
			break;

		LONG nData = (LONG)m_lpf_bw_combo.GetItemData(m_lpf_bw_combo.GetCurSel());
		LONG bandwidth_val = 0;
		LONG bandwidth_numerator = 0;
		LONG bandwidth_denominator = 0;
		LONG bandwidth_units = 0;
		glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_BANDWIDTH, 0, nData, &bandwidth_val, &bandwidth_numerator, &bandwidth_denominator, &bandwidth_units);
		glob->ch_afe_ctrl->SetCode(AFE_PARAMETER_BANDWIDTH, 0, nData, bandwidth_val, bandwidth_numerator, bandwidth_denominator, bandwidth_units);

	} while (false);
}

void CAFEControls::OnCbnSelchangeHpfBwCombo()
{
	do
	{
		if (!glob || !glob->ch_afe_ctrl)
			break;

		LONG nData = (LONG)m_hpf_bw_combo.GetItemData(m_hpf_bw_combo.GetCurSel());

		LONG Highpass_val = 0;
		LONG Highpass_numerator = 0;
		LONG Highpass_denominator = 0;
		LONG Highpass_units = 0;
		glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_HIGH_PASS_FILTER, 0, nData, &Highpass_val, &Highpass_numerator, &Highpass_denominator, &Highpass_units);
		glob->ch_afe_ctrl->SetCode(AFE_PARAMETER_HIGH_PASS_FILTER, 0, nData, Highpass_val, Highpass_numerator, Highpass_denominator, Highpass_units);

	} while (false);
}

void CAFEControls::OnCbnSelchangeHpfAttCombo()
{
	do
	{
		if (!glob || !glob->ch_afe_ctrl)
			break;

		LONG nData = (LONG)m_hpf_att_combo.GetItemData(m_hpf_att_combo.GetCurSel());

		LONG Highpassatt_val = 0;
		LONG Highpassatt_numerator = 0;
		LONG Highpassatt_denominator = 0;
		LONG Highpassatt_units = 0;
		glob->ch_afe_ctrl->GetCode(AFE_PARAMETER_HIGH_PASS_FILTER_ATTENUATION, 0, nData, &Highpassatt_val, &Highpassatt_numerator, &Highpassatt_denominator, &Highpassatt_units);
		glob->ch_afe_ctrl->SetCode(AFE_PARAMETER_HIGH_PASS_FILTER_ATTENUATION, 0, nData, Highpassatt_val, Highpassatt_numerator, Highpassatt_denominator, Highpassatt_units);

	} while (false);
}
