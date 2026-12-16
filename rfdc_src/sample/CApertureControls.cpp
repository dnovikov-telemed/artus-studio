
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CApertureControls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CApertureControls, CDialogEx)

CApertureControls::CApertureControls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_APERTURE, pParent)
{
}

BOOL CApertureControls::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	m_fGUI_initialized = false;
	return TRUE;
}

void CApertureControls::OnClose()
{
	__super::OnClose();
}

CApertureControls::~CApertureControls()
{
}

void CApertureControls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_DELAYS_USAGEMODE_COMBO, m_comboUsageModes);

}

BEGIN_MESSAGE_MAP(CApertureControls, CDialogEx)
	ON_BN_CLICKED(IDC_UPLOAD_FILE_BUTTON, &CApertureControls::OnBnClickedUploadFileButton)
	ON_BN_CLICKED(IDC_SAVE_FILE_BUTTON, &CApertureControls::OnBnClickedSaveFileButton)
	ON_BN_CLICKED(IDC_UPLOAD_FILE_ARBITRARY_BEAMS, &CApertureControls::OnBnClickedUploadFileArbitraryBeams)
	ON_CBN_SELCHANGE(IDC_DELAYS_USAGEMODE_COMBO, &CApertureControls::OnCbnSelchangeDelaysUsagemodeCombo)
	ON_WM_PAINT()
END_MESSAGE_MAP()

void CApertureControls::EnableDisableUserInterfaceControls(bool enable)
{
	if (glob == NULL)
		return;

	bool enable_com = (glob->HaveCh() && glob->IsRun() && enable);

	LONG nMode = 0;
	if (glob->ch_tx_pulses_ctrl)
		glob->ch_transmit_delays_ctrl->GetUsageMode(&nMode);

	bool mode = false;
	if (nMode != 0)
		mode = false;
	else
		mode = true;

	LONG nSource = 0;
	if (glob->m_pUsgDataSourceRF)
		glob->m_pUsgDataSourceRF->get_Current(&nSource);
	bool enable_source = false;
	if (nSource != 4)
		enable_source = false;
	else
		enable_source = true;

	enable_com = (mode && enable_com && enable_source);

	glob->EnableCtrl(this, IDC_UPLOAD_FILE_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_BEAM_NUMBER_EDIT, enable_com);
	glob->EnableCtrl(this, IDC_CONFIRM_BUTTON, enable_com);
	glob->EnableCtrl(this, IDC_UPLOAD_FILE_ARBITRARY_BEAMS, enable_com);
	glob->EnableCtrl(this, IDC_DELAYS_USAGEMODE_COMBO, (enable_source));
}

void CApertureControls::InitializeGUI(void)
{
	do
	{
		if (!glob)
			break;
		if (!glob->ch_transmit_delays_ctrl)
			break;
		if (m_fGUI_initialized)
			break;

		// reference mode control initialization.
		LONG nRefModesCount = 0;
		glob->ch_transmit_delays_ctrl->GetUsageModesCount(&nRefModesCount);
		if (nRefModesCount)
		{
			LONG* pUsageModes = new LONG[nRefModesCount];
			glob->ch_transmit_delays_ctrl->GetUsageModeValues(nRefModesCount, pUsageModes);
			CString strEntryName;
			CString strFreq;

			for (int i = 0; i < nRefModesCount; i++)
			{
				switch (pUsageModes[i])
				{
					case 0:
						// custom mode
						strEntryName = "Custom mode";
						break;
					case 1:		// B-mode
					case 2:		// M-mode
						strEntryName = "B mode";
						break;
					default:
						strEntryName = "unknown mode";
						break;
				}
				m_comboUsageModes.AddString(strEntryName);
			}

			m_fGUI_initialized = true;
			// init B mode as a primary usage mode
			LONG usageMode;
			int nItemsCount = m_comboUsageModes.GetCount();
			for (int i = 0; i < nItemsCount; i++)
			{
				usageMode = 1;
				HRESULT hr = glob->ch_transmit_delays_ctrl->SetUsageMode(usageMode);
				m_comboUsageModes.SetCurSel(1);
				break;
			}
		}

		//EnableDisableUserInterfaceControls(false);
	} while (false);
}

void CApertureControls::OnBnClickedUploadFileButton()
{
	do
	{
		if (!glob || !glob->ch_transmit_delays_ctrl)
			break;

		CFileDialog dialog(TRUE, L"txt", NULL, OFN_HIDEREADONLY | OFN_FILEMUSTEXIST, L"Focusing Files (*.txt)|*.txt|", NULL, NULL, FALSE);
		if (dialog.DoModal() != IDOK)
			break;

		CString strFileName;
		strFileName = dialog.GetPathName();

		// create header, fill it from file selected
		int nScanType = GetPrivateProfileInt(_T("TX_header"), _T("Scan Type"), -1, strFileName);
		if ((nScanType < 0) || (nScanType > 2))
		{
			MessageBox(_T("Invalid scan type field value!"));
			break;
		}

		LONG nApertureSize = GetPrivateProfileInt(_T("TX_header"), _T("Aperture Size"), -1, strFileName);
		LONG nBeamsNumber = GetPrivateProfileInt(_T("TX_header"), _T("Beams Number"), -1, strFileName);
		LONG nSubBeamsNumber = GetPrivateProfileInt(_T("TX_header"), _T("SubBeams Number"), -1, strFileName);
		LONG nSubFramesNumber = GetPrivateProfileInt(_T("TX_header"), _T("SubFrames Number"), -1, strFileName);

		LONG size = sizeof(LONG) * nApertureSize * nBeamsNumber * nSubBeamsNumber * nSubFramesNumber;

		CString strSection;
		CString strEntryName;
		PLONG pDelaysData = new LONG[size];
		for (int nSubFrameIndex = 0; nSubFrameIndex < nSubFramesNumber; nSubFrameIndex++)
		{
			for (int nBeamIndex = 0; nBeamIndex < nBeamsNumber; nBeamIndex++)
			{
				for (int nSubBeamIndex = 0; nSubBeamIndex < nSubBeamsNumber; nSubBeamIndex++)
				{
					strSection.Format(_T("Frame.%d.Beam.%d.SubBeam.%d"), nSubFrameIndex, nBeamIndex, nSubBeamIndex);
					for (int nElementIndex = 0; nElementIndex < nApertureSize; nElementIndex++)
					{
						strEntryName.Format(_T("Element.%d"), nElementIndex);
						LONG nDelay = GetPrivateProfileInt(strSection, strEntryName, 0, strFileName);

						if (nDelay < 0) // check if delays are positive values
						{
							strSection.Format(_T("Negative Delay Entered"));
							MessageBox(strSection);
							break;
						}

						*(pDelaysData + nElementIndex
							+ nSubBeamIndex * nApertureSize
							+ nBeamIndex * nSubBeamsNumber * nApertureSize
							+ nSubFrameIndex * nBeamsNumber * nSubBeamsNumber * nApertureSize) = nDelay;
					}
				}
			}
		}

		HRESULT hr = glob->ch_transmit_delays_ctrl->SetDelays(nScanType, nApertureSize, nBeamsNumber, nSubBeamsNumber, nSubFramesNumber, pDelaysData);

		delete[] pDelaysData;

		if (FAILED(hr))
		{
			strSection.Format(_T("Set delays failed with code: 0x%08X"), hr);
			MessageBox(strSection);
		}
		dialog.Detach();
	} while (false);
}

void CApertureControls::OnBnClickedSaveFileButton()
{
	do
	{
		if (!glob || !glob->ch_transmit_delays_ctrl)
			break;

		CFileDialog dialog(FALSE, _T("txt"), NULL, OFN_HIDEREADONLY | OFN_OVERWRITEPROMPT, _T("Focusing Files (*.txt)|*.txt|"), NULL, NULL, FALSE);
		if (dialog.DoModal() != IDOK)
			break;

		CString fn;
		fn = dialog.GetPathName();

		LONG nScanType = 0;
		LONG nApertureSize = 0;
		LONG nBeamsNumber = 0;
		LONG nSubBeamsNumber = 0;
		LONG nSubFramesNumber = 0;

		if (glob->ch_transmit_delays_ctrl)
			glob->ch_transmit_delays_ctrl->GetDelaysHeader(&nScanType, &nApertureSize, &nBeamsNumber, &nSubBeamsNumber, &nSubFramesNumber);
		else
			break;

		LONG* pElementsDelays = new LONG[nApertureSize * nBeamsNumber * nSubBeamsNumber * nSubFramesNumber];

		if (glob->ch_transmit_delays_ctrl)
			glob->ch_transmit_delays_ctrl->GetDelays(nScanType, nApertureSize, nBeamsNumber, nSubBeamsNumber, nSubFramesNumber, pElementsDelays);
		else
		{
			delete[] pElementsDelays;
			break;
		}

		if ((nApertureSize < 1)
			|| (nBeamsNumber < 1)
			|| (nSubBeamsNumber < 1)
			|| (nSubFramesNumber < 1))
		{
			break;
		}

		CString strScanType;
		strScanType.Empty();
		if (nScanType == 0)
		{
			strScanType.Format(_T("%d"), (int)nScanType);
			WritePrivateProfileStringW(_T("TX_header"), _T("Scan Type"), strScanType, fn);
			strScanType.ReleaseBuffer();
		}
		else if (nScanType == 1)
		{
			strScanType.Format(_T("%d"), (int)nScanType);
			WritePrivateProfileStringW(_T("TX_header"), _T("Scan Type"), strScanType, fn);
			strScanType.ReleaseBuffer();
		}
		else if (nScanType == 2)
		{
			strScanType.Format(_T("%d"), (int)nScanType);
			WritePrivateProfileStringW(_T("TX_header"), _T("Scan Type"), strScanType, fn);
			strScanType.ReleaseBuffer();
		}
		CString strAperture;
		strAperture.Empty();
		strAperture.Format(_T("%d"), (int)nApertureSize);
		WritePrivateProfileStringW(_T("TX_header"), _T("Aperture Size"), strAperture, fn);
		strAperture.ReleaseBuffer();

		CString strSubBeams;
		strSubBeams.Empty();
		strSubBeams.Format(_T("%d"), (int)nSubBeamsNumber);
		WritePrivateProfileStringW(_T("TX_header"), _T("SubBeams Number"), strSubBeams, fn);
		strSubBeams.ReleaseBuffer();

		CString strBeams;
		strBeams.Empty();
		strBeams.Format(_T("%d"), (int)nBeamsNumber);
		WritePrivateProfileStringW(_T("TX_header"), _T("Beams Number"), strBeams, fn);
		strBeams.ReleaseBuffer();

		CString strFrames;
		strFrames.Empty();
		strFrames.Format(_T("%d"), (int)nSubFramesNumber);
		WritePrivateProfileStringW(_T("TX_header"), _T("SubFrames Number"), strFrames, fn);
		strFrames.ReleaseBuffer();

		CString strEntryName;
		CString strDelays;
		for (int nSubFrameIndex = 0; nSubFrameIndex < nSubFramesNumber; nSubFrameIndex++)
		{
			for (int nBeamIndex = 0; nBeamIndex < nBeamsNumber; nBeamIndex++)
			{
				for (int nSubBeamIndex = 0; nSubBeamIndex < nSubBeamsNumber; nSubBeamIndex++)
				{
					CString strSection;
					strSection.Format(_T("Frame.%d.Beam.%d.SubBeam.%d"), nSubFrameIndex, nBeamIndex, nSubBeamIndex);
					for (int nElementIndex = 0; nElementIndex < nApertureSize; nElementIndex++)
					{
						int nDelay = (int)*(pElementsDelays + nElementIndex
							+ nSubBeamIndex * nApertureSize
							+ nBeamIndex * nSubBeamsNumber * nApertureSize
							+ nSubFrameIndex * nBeamsNumber * nSubBeamsNumber * nApertureSize);

						strEntryName.Empty();
						strEntryName.Format(_T("Element.%d"), (int)nElementIndex);
						strDelays.Empty();
						strDelays.Format(_T("%d"), (int)nDelay);
						WritePrivateProfileStringW(strSection, strEntryName, strDelays, fn);
						strEntryName.ReleaseBuffer();
						strDelays.ReleaseBuffer();
					}
				}
			}
		}
		delete[] pElementsDelays;
	} while (false);
}

void CApertureControls::OnCbnSelchangeDelaysUsagemodeCombo()
{
	do
	{
		if (!glob || !glob->ch_transmit_delays_ctrl)
			break;

		LONG nMode = (LONG)m_comboUsageModes.GetCurSel();
		HRESULT hr = glob->ch_transmit_delays_ctrl->SetUsageMode(nMode);
		if (hr != S_OK)
			break;

		if (nMode != 0) // not draw RF window for custom mode
		{
			glob->draw_rf_window = true;
			EnableDisableUserInterfaceControls(false);
			glob->UpdateAlphaBitmap();
		}
		else
		{
			glob->draw_rf_window = false;
			EnableDisableUserInterfaceControls(true);
			glob->UpdateAlphaBitmap();
		}

	} while (false);
}

void CApertureControls::OnBnClickedUploadFileArbitraryBeams()
{
	do
	{
		if (!glob || !glob->ch_arbitrary_beams_ctrl)
			break;
		CFileDialog dlg(TRUE, _T("txt"), NULL, OFN_HIDEREADONLY | OFN_FILEMUSTEXIST, _T("Arbitrary Beams Files (*.txt)|*.txt|)"));
		if (dlg.DoModal() != IDOK)
			break;

		CString strFileName;
		strFileName = dlg.GetPathName();
		int nBeamsNumber = 0;

		int nScanType = GetPrivateProfileInt(_T("Beams_header"), _T("Scan Type"), -1, strFileName);
		if ((nScanType < 0) || (nScanType > 2))
		{
			MessageBox(_T("Invalid scan type field value!"));
			break;
		}

		nBeamsNumber = GetPrivateProfileInt(_T("Beams_header"), _T("Beams Number"), -1, strFileName);

		if (nBeamsNumber < 2)
		{
			MessageBox(_T("Invalid header value!"));
			break;
		}

		CString strSection;
		CString strEntryName;
		LONG* pBeams = new LONG[nBeamsNumber];
		for (int nBeamIndex = 0; nBeamIndex < nBeamsNumber; nBeamIndex++)
		{
			strSection.Format(_T("Beams indexes"));
			strEntryName.Format(_T("Beam.%d"), nBeamIndex);
			int nBeam = GetPrivateProfileInt(strSection, strEntryName, 0, strFileName);
			*(pBeams + nBeamIndex) = nBeam;
		}

		HRESULT hr = glob->ch_arbitrary_beams_ctrl->SetBeams(nBeamsNumber, pBeams);
		if (FAILED(hr))
		{
			strSection.Format(_T("Set arbitrary beams failed with code: 0x%08X"), hr);
			MessageBox(strSection);
		}

	} while (false);
}
