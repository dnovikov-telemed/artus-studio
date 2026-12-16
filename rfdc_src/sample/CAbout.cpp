
#pragma once
#include "stdafx.h"
#include "sample.h"
#include "CAbout.h"
#include "afxdialogex.h"
#include "sampleDlg.h"

IMPLEMENT_DYNAMIC(CAbout, CDialogEx)

CAbout::CAbout(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_ABOUT, pParent)
{

}

CAbout::~CAbout()
{
}

BOOL CAbout::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	return TRUE;
}

void CAbout::OnClose()
{
	__super::OnClose();
}

void CAbout::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CAbout, CDialogEx)
END_MESSAGE_MAP()

void CAbout::EnableDisableUserInterfaceControls()
{
}
