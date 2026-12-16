// edanpage.cpp — снимок вкладки «Edan» (CScEdanPage) в BMP для проверки раскладки, без прибора.
// Размер — как у панели B Controls (диалог 311×433 DLU при шрифте MS Shell Dlg 8 pt).
#include "stdafx.h"
#include "ScEdanPage.h"
#include "ScDarkUi.h"
#include <cstdio>

int wmain(int argc, wchar_t** argv)
{
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) return 2;
	std::wstring out = argc > 1 ? argv[1] : L"edanpage.bmp";
	CFont font; font.CreatePointFont(80, L"MS Shell Dlg");
	// DLU -> пиксели по средней ширине/высоте символа шрифта диалога
	CWnd host;
	host.CreateEx(0, AfxRegisterWndClass(0, 0, (HBRUSH)(COLOR_WINDOW + 1)), L"edanpage", WS_POPUP | WS_VISIBLE, CRect(-3000, 0, -3000 + 2000, 2000), NULL, 0);
	CClientDC dc(&host);
	CFont* of = dc.SelectObject(&font);
	TEXTMETRIC tm; dc.GetTextMetrics(&tm);
	CSize sz = dc.GetTextExtent(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", 52);
	dc.SelectObject(of);
	const int bx = (sz.cx / 26 + 1) / 2, by = tm.tmHeight;
	const int W = MulDiv(311, bx, 4), H = MulDiv(433, by, 8);
	host.SetWindowPos(NULL, -3000, 0, W, H, SWP_NOZORDER);
	CScEdanPage page;
	page.CreatePage(&host, &host, CRect(0, 0, W, H), &font);
	EdanParams p; p.tgc[3] = 27.5; p.tgc[7] = -4.5; p.lcc.on = true; p.lcc.detailDr = 78; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr); p.lcc.kneeDb = argc > 3 ? 99 : 12; p.lcc.windowMm = 1.5;
	if (argc > 2) { p.c.tgcCount = _wtoi(argv[2]); p.c.gainMin = 0; p.c.gainMax = 100; p.c.gainStep = 2; p.gain = 50; p.tgc[10] = -12.5; page.SetConsts(p.c); }
	page.SetValues(p, true);
	page.SetFaMode(EDAN_FA_ADAPTIVE); page.SetFaOrder(EDAN_FA_BEFORE_LCC);
	page.SetStatus(L"Edan chain: ON; LCC ON (Detail DR 78 dB, k 0.77, knee 12 dB return_bright, window 1.5 mm), box 67x13\n"
		L"Frame averaging: Adaptive, Before LCC (tau 0.20 s, threshold 2.34 dB, window 1.00 mm); dt 30.2 ms, weight 0.142 (min 0.141, max 1.00); frames 120\nRF source: Hilbert I+Q\nP_cal: calib_L15-7H40-A5_10MHz_P0_F18.csv (exact)\n"
		L"T: target_edan_L12-5HQ_F8-11.csv\nI/Q frame: 2075 x 384 (dz 0.0193, dx 0.100 mm) -> raster 623x254\nCompute: 6.10 / max 7.20 ms (LCC 2.40, averaging 0.35); frames 195");
	page.ShowWindow(SW_SHOW);
	if (out.find(L"dark") != std::wstring::npos) ScDarkUi::Apply(host.m_hWnd);   // 15.12b: dark interface
	MSG m; for (int i = 0; i < 50; i++) { while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); } Sleep(10); }
	CClientDC hdc(&host);
	CDC mem; mem.CreateCompatibleDC(&hdc);
	CBitmap bmp; bmp.CreateCompatibleBitmap(&hdc, W, H);
	CBitmap* ob = mem.SelectObject(&bmp);
	::PrintWindow(host.m_hWnd, mem.m_hDC, PW_CLIENTONLY | 2 /*PW_RENDERFULLCONTENT*/);
	mem.SelectObject(ob);
	BITMAPINFOHEADER bi{}; bi.biSize = sizeof(bi); bi.biWidth = W; bi.biHeight = H; bi.biPlanes = 1; bi.biBitCount = 24;
	const int stride = (W * 3 + 3) & ~3;
	std::vector<BYTE> px((size_t)stride * H);
	GetDIBits(hdc.m_hDC, bmp, 0, H, px.data(), (BITMAPINFO*)&bi, DIB_RGB_COLORS);
	BITMAPFILEHEADER fh{}; fh.bfType = 0x4D42; fh.bfOffBits = sizeof(fh) + sizeof(bi); fh.bfSize = fh.bfOffBits + (DWORD)px.size();
	FILE* f = nullptr; _wfopen_s(&f, out.c_str(), L"wb");
	if (f) { fwrite(&fh, sizeof(fh), 1, f); fwrite(&bi, sizeof(bi), 1, f); fwrite(px.data(), 1, px.size(), f); fclose(f); }
	wprintf(L"tab %dx%d px (DLU %dx%d) -> %s\n", W, H, bx, by, out.c_str());
	page.DestroyWindow(); host.DestroyWindow();
	return 0;
}
