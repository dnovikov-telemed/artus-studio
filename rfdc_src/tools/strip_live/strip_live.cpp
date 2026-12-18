// strip_live.cpp - 18.12d (TASK_artus_studio_calib_strip.md, check 2): the calibration strip on the image without the device.
// ScOwnDisplay (the same code as ArtUs Studio) shows ELEV1 frames through the ACI chain; the live uniformity of the strip
// (ScCal::StripUniformity on the current I+Q frame) and SetStripOverlay with the colours of CsampleDlg::ScCalStripOverlay;
// the window is captured (PrintWindow) -> <out>\strip_x<+N>.bmp. Strip 8 mm at x = 0 and x = -10 mm.
#include "stdafx.h"
#include <initguid.h>
#include "ScDisplay.h"
#include "AciChain.h"
#include "ScCalibMath.h"
#include <cstdio>
#include <algorithm>
#include <chrono>
#include <thread>
#include <io.h>
#include <fcntl.h>

static std::vector<char> ReadAll(const std::wstring& f)
{
	std::vector<char> d; FILE* fp = nullptr;
	if (_wfopen_s(&fp, f.c_str(), L"rb") || !fp) return d;
	fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
	d.resize(n); fread(d.data(), 1, n, fp); fclose(fp); return d;
}
static bool SaveBmp(HWND h, const std::wstring& file)
{
	RECT r; ::GetClientRect(h, &r); const int w = r.right, hh = r.bottom;
	HDC wdc = ::GetDC(h), mdc = ::CreateCompatibleDC(wdc);
	HBITMAP bm = ::CreateCompatibleBitmap(wdc, w, hh); HGDIOBJ ob = ::SelectObject(mdc, bm);
	::PrintWindow(h, mdc, PW_CLIENTONLY | 2);
	BITMAPINFOHEADER bi{}; bi.biSize = sizeof bi; bi.biWidth = w; bi.biHeight = hh; bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
	const int stride = ((w * 3 + 3) & ~3);
	std::vector<BYTE> px((size_t)stride * hh);
	::SelectObject(mdc, ob);
	::GetDIBits(mdc, bm, 0, hh, px.data(), (BITMAPINFO*)&bi, DIB_RGB_COLORS);
	::DeleteObject(bm); ::DeleteDC(mdc); ::ReleaseDC(h, wdc);
	FILE* f = nullptr; if (_wfopen_s(&f, file.c_str(), L"wb") || !f) return false;
	BITMAPFILEHEADER fh{}; fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi; fh.bfSize = fh.bfOffBits + (DWORD)px.size();
	fwrite(&fh, sizeof fh, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(px.data(), 1, px.size(), f); fclose(f);
	return true;
}

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) return 2;
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\calib_strip";
	ScLogInit(out + L"\\strip_live_sc_interp.log");
	auto rd = ReadAll(L"C:\\rx\\recordings\\ELEV1\\ArtUs_20261210\\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin");
	const int L = 2075, R = 384, pitchBytes = 4 * (L + 1) + 16;
	std::vector<std::vector<BYTE>> frames;
	size_t off = 6;
	while (rd.size() > 6 && off + 52 <= rd.size() && frames.size() < 20)
	{
		const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
		if (A[10] != 32 || A[7] != L || A[8] != R) break;
		off += 16 * (size_t)R;
		const int16_t* x = (const int16_t*)(rd.data() + off); off += 4 * (size_t)L * R;
		std::vector<BYTE> b((size_t)pitchBytes * R, 0);
		for (int c = 0; c < R; c++) { int16_t* d = (int16_t*)(b.data() + (size_t)c * pitchBytes); for (int l = 0; l < L; l++) { d[2 + 2 * l] = x[(size_t)c * L + l]; d[3 + 2 * l] = x[(size_t)L * R + (size_t)c * L + l]; } }
		frames.push_back(std::move(b));
	}
	wprintf(L"ELEV1 frames: %zu\n", frames.size());
	if (frames.empty()) return 2;
	AciIqGeom g; g.beams = R; g.samples = L; g.pitchBytes = pitchBytes; g.dzMm = 25e-9 * 1540.0 / 2.0 * 1000.0; g.x0Mm = -19.2; g.xStepMm = 0.1; g.dxMm = 0.1; g.z0Mm = 0;
	ScMap nat; nat.width = 1000; nat.height = 800; nat.beams = 128; nat.points = 1040; nat.pitch = 1040;
	const double pitchN = 0.3, dzN = 0.0385, Wmm = 128 * pitchN, Hmm = 1039 * dzN;
	const double s = (std::min)(nat.width / Wmm, nat.height / Hmm), x0 = (nat.width - Wmm * s) / 2;
	nat.u.assign(nat.width, -1); nat.v.assign(nat.height, -1);
	for (int x = 0; x < nat.width; x++) { double uu = (x + 0.5 - x0) / s / pitchN - 0.5; if (uu >= -0.5 && uu <= 127.5) nat.u[x] = (float)(std::min)((std::max)(uu, 0.0), 127.0); }
	for (int y = 0; y < nat.height; y++) { double v = (y / s) / dzN; if (v <= 1039) nat.v[y] = (float)v; }
	for (int i = 0; i < 128; i++) nat.lineXmm.push_back((float)(-19.05 + i * pitchN));
	nat.beamPitchMm = pitchN; nat.dzMm = dzN; nat.layoutMode = 1; nat.scalePxPerMm = s; nat.fillOutside = true;
	nat.BuildKernels();
	AciProfile cal, tgt; std::wstring err;
	cal.Load(L"C:\\rx\\aci_chain\\calib_stdapod_20261211\\calib_L15-7H40-A5_10MHz_P0_F13.csv", &err); tgt.Load(L"C:\\rx\\aci_chain\\target_reference_F8-11.csv", &err);
	CWnd host;
	host.CreateEx(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, AfxRegisterWndClass(0), L"strip_live", WS_POPUP | WS_VISIBLE, CRect(0, 0, 1000, 800), NULL, 0);
	ScOwnDisplay disp;
	disp.CreateDisplay(&host, CRect(0, 0, 1000, 800));
	disp.ShowWindow(SW_SHOW);
	disp.SetMap(std::make_shared<ScMap>(nat));
	disp.SetAciProfiles(cal, tgt);
	AciParams p; disp.SetAciParams(p);
	disp.SetAciThreads(4); disp.SetMaxFps(60); disp.SetEnabled(true); disp.SetAci(true);
	int fails = 0;
	for (double xs : { 0.0, -10.0 })
	{
		for (int k = 0; k < 6; k++) { disp.OnIqFrame(frames[k].data(), frames[k].size(), g); std::this_thread::sleep_for(std::chrono::milliseconds(40)); }
		AciInput a; a.I = (const int16_t*)frames[5].data() + 2; a.Q = (const int16_t*)frames[5].data() + 3; a.beamStride = pitchBytes / 2; a.sampleStride = 2;
		a.L = L; a.R = R; a.dzMm = g.dzMm; a.dxMm = g.dxMm;
		int c0, c1; ScCal::StripBeams(R, 0.1, 8, xs, c0, c1);
		ScCal::StripStats st; ScCal::StripUniformity(ScCal::StripView(a, c0, c1), st, 3.0, 0.5, 2.0, 40.0);
		const COLORREF col = st.verdict == 0 ? RGB(60, 220, 60) : st.verdict == 1 ? RGB(255, 210, 0) : RGB(255, 70, 60);
		disp.SetStripOverlay(true, xs - 4, xs + 4, ScCal::StripVerdictText(st), col);
		for (int k = 0; k < 20; k++) { MSG m; while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); } std::this_thread::sleep_for(std::chrono::milliseconds(25)); }
		wchar_t fn[64]; swprintf_s(fn, L"\\strip_x%+03.0f.bmp", xs);
		const bool ok = SaveBmp(disp.GetSafeHwnd(), out + fn);
		wprintf(L"strip 8 mm at x %+.0f mm (beams %d..%d): %s -> %s %s\n", xs, c0, c1 - 1, ScCal::StripVerdictText(st).c_str(), (out + fn).c_str(), ok ? L"saved" : L"NOT saved");
		if (!ok || !st.ok) fails++;
	}
	disp.SetStripOverlay(false, 0, 0, L"", 0);
	disp.SetAci(false); disp.SetEnabled(false); disp.Shutdown();
	return fails;
}
