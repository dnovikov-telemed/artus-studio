// ScCompareWnd.h — окно «Сравнение» (C:\rx, этап 1).
// Две панели рядом: слева штатный interim, справа ScInterp (F6/F7) из того же кадра.
// Рисуем сами, пиксель в пиксель (SetDIBitsToDevice 1:1), серая шкала 0–255 одинаковая для обеих панелей.
// Под панелями — лупа x2/x3 на выбранный мышью участок, увеличение повтором пикселей (без сглаживания).
// Обновление по таймеру 33 мс (не чаще 30 раз/с); кадр берётся копией под мьютексом из ScInterpCallback.
// SDK отсюда не вызывается.
#pragma once

#include "stdafx.h"
#include <vector>
#include <string>
#include "ScInterp.h"

class CScCompareWnd : public CWnd
{
public:
	CScCompareWnd();
	virtual ~CScCompareWnd();

	// ppSc — адрес указателя на колбэк в главном окне (читается в UI-потоке на каждом тике; может стать NULL)
	BOOL CreateCompare(CWnd* owner, ScInterpCallback* const* ppSc, const std::wstring& iniPath);
	void ShowCompare(bool show);
	bool IsShown() const { return m_shown; }
	void ReloadIni();
	void SetNoScText(const std::wstring& s) { m_noScText = s; if (m_hWnd) Invalidate(FALSE); }
	void SetSeriesStatus(const wchar_t* s);         // статус записи серии в заголовке окна
	void SetPostprocStatus(const wchar_t* s);       // строка «Постобработка: …» в заголовке окна
	void SetMetaStatus(const wchar_t* s);           // «плотность=…, глубина=… мм» в заголовке окна
	void SetUsgfwInfo(const wchar_t* s);            // C:\rx 25.11: «Usgfw2 x.x.x.x» в конце заголовка (ArtUs Studio, шаг 1 п.0.4)
	void SetPlanStatus(const wchar_t* s, bool running);   // C:\rx 25.11: «План <id>: шаг k из N — …» первой в заголовке; кнопка «Выполнить/Остановить план»

protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnTimer(UINT_PTR id);
	afx_msg void OnClose();
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnRecordSeries();                  // кнопка «Записать серию (20 кадров)» = F8
	afx_msg void OnPlanButton();                    // C:\rx 25.11: «Выполнить план» / «Остановить план»
	afx_msg void OnRecInputButton();                // C:\rx 25.11: «Записать вход 15 с»
	DECLARE_MESSAGE_MAP()

private:
	void Layout(int w, int h);                      // размеры панелей и окна под кадр w x h
	void PickPoint(CPoint pt);                      // выбор центра лупы мышью
	void Blit8(HDC hdc, int x, int y, const BYTE* src, int w, int h, int srcStride, bool flip);
	void BlitLoupe(HDC hdc, int x, int y, const BYTE* src, int srcStride, bool flip);
	void ComputeDiff();
	void UpdateTitle();
	std::wstring m_postproc;       // «Постобработка: …»
	std::wstring m_series;         // статус серии
	std::wstring m_meta;           // плотность линий и глубина
	std::wstring m_plan;           // C:\rx 25.11: строка плана
	bool m_planRunning = false;
	CButton m_btnPlan;             // «Выполнить план» / «Остановить план»
	CButton m_btnRecInput;         // «Записать вход 15 с»
	std::wstring m_usgfw;          // «Usgfw2 x.x.x.x»
	// C:\rx 25.11 (TASK_rfdc_plan_mode.md ч.0.2): панели показываются уменьшенными, чтобы окно влезло в рабочую область
	double m_disp = 1.0;           // масштаб показа (<= 1, одинаковый для обеих панелей)
	int m_dw = 0, m_dh = 0;        // размер панели на экране
	int m_loupeHeff = 320;         // высота лупы на экране (может быть меньше loupe_h, если не влезает)
	void BlitScaled(HDC hdc, int x, int y, const BYTE* src, int w, int h, int srcStride, bool flip);

	ScInterpCallback* const* m_ppSc = nullptr;
	std::wstring m_ini;
	std::wstring m_noScText;       // что показать, если колбэка нет
	bool m_shown = false;

	ScCompareFrame m_f;            // последний снимок
	long m_lastSeq = 0;
	bool m_have = false;

	// раскладка (физические пиксели клиентской области)
	int m_w = 0, m_h = 0;          // размер кадра
	int m_M = 8, m_th = 18;        // поле, высота строки текста
	int m_headY = 0;               // строка заголовков панелей (под кнопкой)
	CButton m_btnSeries;           // «Записать серию (20 кадров)»
	int m_panelY = 0, m_loupeLabelY = 0, m_loupeY = 0;
	int m_loupeH = 320;            // высота лупы, px
	int m_zoom = 2;                // 2 или 3
	int m_cx = -1, m_cy = -1;      // центр лупы в координатах кадра
	bool m_showRect = true;        // рамка выбранного участка на панелях
	bool m_flipY = false;          // показать строки interim снизу вверх
	int m_defW = 640, m_defH = 640;

	// статистика ScInterp - штатный
	double m_meanAbs = 0; int m_maxAbs = 0; double m_fracGt1 = 0; bool m_diffValid = false;

	std::vector<BYTE> m_tmp;       // буфер с выравниванием строк DIB
	struct { BITMAPINFOHEADER h; RGBQUAD pal[256]; } m_bmi;
	CFont m_font;
};

// C:\rx 25.11 (ArtUs Studio, шаг 1 п.1.3): сценарий записи входа — крупно поверх всех окон текущий шаг и обратный отсчёт.
// Кнопка «Остановить запись» -> WM_MESSAGE_SC_PLAN wParam 6.
class CScScriptWnd : public CWnd
{
public:
	void ShowScript(CWnd* owner, const std::wstring& title);
	void Update(const std::wstring& step, const std::wstring& countdown, const std::wstring& info, const std::wstring& next);
	void HideScript();
	void SetPlace(const CRect& screenRc) { m_place = screenRc; }   // где показывать (экранные координаты): сбоку от изображения
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnClose() {}                       // крестиком не закрывается — только кнопкой
	afx_msg void OnStop();
	DECLARE_MESSAGE_MAP()
private:
	CWnd* m_owner = nullptr;
	CFont m_huge, m_big, m_small;
	CButton m_btn;
	std::wstring m_step, m_count, m_info, m_next;
	int m_btnH = 40;
	CRect m_place;
};

// C:\rx 25.11 (TASK_rfdc_plan_mode.md п.5): крупное сообщение поверх всех окон.
// kind 0 — пауза оператора: кнопки «Продолжить» и «Остановить план» (WM_MESSAGE_SC_PLAN, wParam 2 / 3);
// kind 1 — сообщение (ошибка, итог): кнопка «OK» (wParam 4). Окно не модальное: программа продолжает работать.
class CScPlanMsgWnd : public CWnd
{
public:
	void ShowMsg(CWnd* owner, const std::wstring& title, const std::wstring& text, int kind, COLORREF color);
	void HideMsg();
	bool IsShown() const { return m_hWnd && ::IsWindowVisible(m_hWnd); }
	int Kind() const { return m_kind; }
	void SetPlace(const CRect& screenRc) { m_place = screenRc; }   // где показывать (экранные координаты): сбоку от изображения
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnClose();
	afx_msg void OnBtn1();
	afx_msg void OnBtn2();
	DECLARE_MESSAGE_MAP()
private:
	void Send(WPARAM w);
	CWnd* m_owner = nullptr;
	CFont m_big, m_small;
	CButton m_b1, m_b2;
	std::wstring m_text;
	int m_kind = 1;
	COLORREF m_color = RGB(0, 0, 0);
	int m_btnH = 40;
	CRect m_place;
};
