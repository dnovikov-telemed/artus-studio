
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CL1L2Controls.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

extern CsampleDlg* glob;

IMPLEMENT_DYNAMIC(CL1L2Controls, CDialogEx)

CL1L2Controls::CL1L2Controls(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_L1L2_CONTROLS, pParent)
{
}

CL1L2Controls::~CL1L2Controls()
{
}

BOOL CL1L2Controls::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	return TRUE;
}

void CL1L2Controls::OnClose()
{
	__super::OnClose();
}

void CL1L2Controls::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_LINE1_EDIT, m_edtCtrl1);
	DDX_Control(pDX, IDC_LINE2_EDIT, m_edtCtrl2);
}

BEGIN_MESSAGE_MAP(CL1L2Controls, CDialogEx)
	ON_BN_CLICKED(IDC_REGS_WRITE_BUTTON, &CL1L2Controls::OnBnClickedRegsWriteButton)
	ON_BN_CLICKED(IDC_L1L2_INTERLEAVING_RADIO, &CL1L2Controls::OnBnClickedL1l2InterleavingRadio)
	ON_BN_CLICKED(IDC_L1L2_SIMULTANEOUSLY_RADIO, &CL1L2Controls::OnBnClickedL1l2SimultaneouslyRadio)
END_MESSAGE_MAP()


void CL1L2Controls::UpdateLines()
{
	if (glob == NULL)
		return;
	if ((glob->regs_line1_idx == -1) && (glob->regs_line2_idx == -1))
	{
		m_edtCtrl1.SetWindowText(L"0");
		m_edtCtrl2.SetWindowText(L"0");
	}
}

int CL1L2Controls::GetLine1()
{
	CString str = L"";
	m_edtCtrl1.GetWindowText(str);
	int val;
	val = _wtoi(str);
	return val;
}

int CL1L2Controls::GetLine2()
{
	CString str = L"";
	m_edtCtrl2.GetWindowText(str);
	int val;
	val = _wtoi(str);
	return val;
}

void CL1L2Controls::OnBnClickedRegsWriteButton()
{
	if (glob == NULL)
		return;
	if ((glob->RegsGetLine1() > 0) && (glob->RegsGetLine2() > 0))
	{
		glob->using_regs_line_mode = true;
		if ((glob->GetRfDataSourceByPointId() != 1) && (glob->GetRfDataSourceByPointId() != 4))
		{
			glob->SetRfDataSourceByPointId(1);
			glob->RfDataSourcePointUpdateGui();
		}
	}
	else
		glob->using_regs_line_mode = false;

	if (glob->using_regs_line_mode)
		glob->ScanTypeSet(SCAN_TYPE_NORMAL);
	glob->ScanTypeUpdateGUI();

	if (glob->using_regs_line_mode)
	{
		glob->B_LinesDensitySet(LINE_DENSITY_STANDARD);
		glob->RegsSetWindowWidth();
	}
	glob->RegsUpdateLinesNum();
	glob->RegsWrite();

	glob->UpdateBitmap();
	glob->UpdateIScaleGUI();
	glob->UpdateQScaleGUI();
	glob->DisplayRangeUpdateGUI();
	glob->UpdateAutofitGUI();
	glob->RF_LineUpdateGUI();
	glob->EnableDisableUserInterfaceControls();
}

void CL1L2Controls::EnableDisableUserInterfaceControls()
{
	if (glob == NULL)
		return;

	BOOL have_probe = glob->HaveProbe();
	BOOL is_run = glob->IsRun();
	BOOL have_rf = glob->HaveRf();

	bool enable_regs_controls;
	enable_regs_controls = glob->RegsAvailable() && have_probe && is_run && have_rf;

	glob->EnableCtrl(this, IDC_REGS_WRITE_BUTTON, enable_regs_controls);
	glob->EnableCtrl(this, IDC_LINE1_EDIT, enable_regs_controls);
	glob->EnableCtrl(this, IDC_LINE2_EDIT, enable_regs_controls);
	glob->EnableCtrl(this, IDC_L1L2_INTERLEAVING_RADIO, have_rf && is_run && glob->using_regs_line_mode);
	glob->EnableCtrl(this, IDC_L1L2_SIMULTANEOUSLY_RADIO, have_rf && is_run && glob->using_regs_line_mode);
}

void CL1L2Controls::RfDataSourcePointUpdateGui()
{
	if (glob == NULL)
		return;

	int id = glob->GetRfDataSourceByPointId();

	if (id != 1)
		CheckDlgButton(IDC_L1L2_INTERLEAVING_RADIO, BST_UNCHECKED);
	if (id != 4)
		CheckDlgButton(IDC_L1L2_SIMULTANEOUSLY_RADIO, BST_UNCHECKED);

	if (id == 1)
		CheckDlgButton(IDC_L1L2_INTERLEAVING_RADIO, BST_CHECKED);
	else if (id == 4)
		CheckDlgButton(IDC_L1L2_SIMULTANEOUSLY_RADIO, BST_CHECKED);

	glob->UpdateIScaleGUI();
	glob->UpdateQScaleGUI();
}

void CL1L2Controls::OnBnClickedL1l2InterleavingRadio()
{
	if (glob == NULL)
		return;
	if (IsDlgButtonChecked(IDC_L1L2_INTERLEAVING_RADIO) == BST_CHECKED)
	{
		glob->WriteToLog(L"L1 + L2: Interleaving");
		glob->SetRfDataSourceByPointId(1);
		glob->UpdateIScaleGUI();
		glob->UpdateQScaleGUI();
	}
}

void CL1L2Controls::OnBnClickedL1l2SimultaneouslyRadio()
{
	if (glob == NULL)
		return;
	if (IsDlgButtonChecked(IDC_L1L2_SIMULTANEOUSLY_RADIO) == BST_CHECKED)
	{
		glob->WriteToLog(L"L1 + L2: Simultaneously");
		glob->SetRfDataSourceByPointId(4);
		glob->UpdateIScaleGUI();
		glob->UpdateQScaleGUI();
	}
}
