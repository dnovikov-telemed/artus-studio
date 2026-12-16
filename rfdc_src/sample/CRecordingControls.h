
#pragma once
#include "stdafx.h"

class CRecordingControls : public CDialogEx
{
	DECLARE_DYNAMIC(CRecordingControls)

public:
	CRecordingControls(CWnd* pParent = nullptr);   // standard constructor
	virtual ~CRecordingControls();
	virtual BOOL OnInitDialog();
	afx_msg void OnClose();

	// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_RECORDING_CONTROLS };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual void OnOK() {};

	DECLARE_MESSAGE_MAP()

	afx_msg void OnBnClickedRadioWriteRf();
	afx_msg void OnBnClickedRadioStopRf();
	afx_msg void OnBnClickedRecordSingleFrameButton();
	afx_msg void OnBnClickedRecordNFramesButton();
	afx_msg void OnBnClickedSaveButton();

	CStatic RFFileSize;			// label for RF file size
	CEdit m_record_n_frames_edit;
	CEdit save_from_edit;
	CEdit save_to_edit;

public:
	void RecordNFramesUpdateGUI();
	void SetFileSizeKB(int size);
	void CheckRecordingStop();
	void SetRfFileName(CString str);
	void EnableDisableUserInterfaceControls();
};
