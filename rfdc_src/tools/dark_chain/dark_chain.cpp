// dark_chain.cpp - 15.12d part B check: chain output bitwise equal with the dark interface off / on / removed again.
// Live path as in ArtUs Studio (ScOwnDisplay output thread, Edan chain, LCC ON, FA off so that the result does not depend on frame timing):
// 30 I/Q frames (the 20 frames of a recording in a loop) -> Freeze -> EdanShot raster (rm) + RenderFrame screen buffer + pixels of the display window (PrintWindow).
// The host window also holds a button, a trackbar, a check box and a static text so that ScDarkUi::Apply has controls and containers to change.
#include "stdafx.h"
#include <initguid.h>
#include <commctrl.h>
#include <io.h>
#include <fcntl.h>
#include <thread>
#include <chrono>
#include "ScDisplay.h"
#include "EdanChain.h"
#include "ScDarkUi.h"
#include "ScInterp.h"

static std::vector<BYTE> ReadAll(const std::wstring& p)
{
	std::vector<BYTE> b; FILE* f = nullptr;
	if (_wfopen_s(&f, p.c_str(), L"rb") || !f) return b;
	fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); b.resize(n); fread(b.data(), 1, n, f); fclose(f); return b;
}
static unsigned long long Fnv(const BYTE* p, size_t n) { unsigned long long h = 1469598103934665603ULL; for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; } return h; }

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	if (!AfxWinInit(::GetModuleHandle(NULL), NULL, ::GetCommandLine(), 0)) return 2;
	INITCOMMONCONTROLSEX ic{ sizeof(ic), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES | ICC_TAB_CLASSES | ICC_UPDOWN_CLASS }; InitCommonControlsEx(&ic);
	std::wstring out = argc > 1 ? argv[1] : L".";
	ScLogInit(out + L"\\dark_chain_sc_interp.log");
	const std::wstring dir = L"C:\\rx\\edan_chain";
	const std::wstring rec = L"C:\\rx\\recordings\\ELEV1\\ArtUs_20261210\\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin";
	auto rd = ReadAll(rec);
	const int L = 2075, R = 384, pitchBytes = 4 * (L + 1) + 16;
	std::vector<std::vector<BYTE>> frames;
	size_t off = 6;
	while (rd.size() > 6 && off + 52 <= rd.size() && frames.size() < 30)
	{
		const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
		const int fL = A[7], fR = A[8], bits = A[10], P = (std::max)(1, A[12]);
		if (bits != 32 || fL != L || fR != R || P != 1) break;
		off += 12 * (size_t)fR + 4 * (size_t)fR;
		const int16_t* x = (const int16_t*)(rd.data() + off); off += 2 * 2 * (size_t)L * R;
		std::vector<BYTE> b((size_t)pitchBytes * R, 0);
		for (int c = 0; c < R; c++)
		{
			int16_t* d = (int16_t*)(b.data() + (size_t)c * pitchBytes);
			for (int l = 0; l < L; l++) { d[2 + 2 * l] = x[(size_t)c * L + l]; d[3 + 2 * l] = x[(size_t)L * R + (size_t)c * L + l]; }
		}
		frames.push_back(std::move(b));
	}
	wprintf(L"I/Q frames read: %zu (%d x %d)\n", frames.size(), L, R);
	if (frames.size() < 20) return 2;
	EdanIqGeom g; g.beams = R; g.samples = L; g.pitchBytes = pitchBytes; g.dzMm = 25e-9 * 1540.0 / 2.0 * 1000.0;
	g.x0Mm = -19.2; g.xStepMm = 0.1; g.dxMm = 0.1; g.z0Mm = 0;

	ScMap nat; nat.width = 1000; nat.height = 800; nat.beams = 128; nat.points = 1040; nat.pitch = 1040;
	const double pitchN = 0.3, dzN = 0.0385, Wmm = 128 * pitchN, Hmm = 1039 * dzN;
	const double s = (std::min)(nat.width / Wmm, nat.height / Hmm), x0 = (nat.width - Wmm * s) / 2;
	nat.u.assign(nat.width, -1); nat.v.assign(nat.height, -1);
	for (int x = 0; x < nat.width; x++) { double uu = (x + 0.5 - x0) / s / pitchN - 0.5; if (uu >= -0.5 && uu <= 127.5) nat.u[x] = (float)(std::min)((std::max)(uu, 0.0), 127.0); }
	for (int y = 0; y < nat.height; y++) { double v = (y / s) / dzN; if (v <= 1039) nat.v[y] = (float)v; }
	for (int i = 0; i < 128; i++) nat.lineXmm.push_back((float)(-19.05 + i * pitchN));
	nat.beamPitchMm = pitchN; nat.dzMm = dzN; nat.layoutMode = 1; nat.scalePxPerMm = s; nat.fillOutside = true;
	nat.BuildKernels();
	auto natP = std::make_shared<ScMap>(nat);
	EdanProfile cal, tgt; std::wstring err;
	cal.Load(dir + L"\\calib_stdapod_20261211\\calib_L15-7H40-A5_10MHz_P0_F13.csv", &err); tgt.Load(dir + L"\\target_edan_L12-5HQ_F8-11.csv", &err);

	CWnd host;
	host.CreateEx(0, AfxRegisterWndClass(0), L"dark_chain", WS_POPUP | WS_VISIBLE, CRect(0, 0, 1300, 800), NULL, 0);
	CWnd panel; panel.CreateEx(0, AfxRegisterWndClass(0), L"", WS_CHILD | WS_VISIBLE, CRect(1000, 0, 1300, 800), &host, 1);
	::CreateWindowExW(0, L"Button", L"Freeze/Run", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 10, 10, 120, 30, panel.m_hWnd, (HMENU)2, NULL, NULL);
	::CreateWindowExW(0, L"Button", L"LCC on", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 10, 50, 120, 20, panel.m_hWnd, (HMENU)3, NULL, NULL);
	::CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE, 10, 80, 250, 30, panel.m_hWnd, (HMENU)4, NULL, NULL);
	::CreateWindowExW(0, L"Static", L"Gain, dB", WS_CHILD | WS_VISIBLE, 10, 120, 120, 20, panel.m_hWnd, (HMENU)5, NULL, NULL);
	// 16.12 (rfwin_ui3): layer 3 and disabled controls too - group box, tab control with scroll arrows, disabled check box / button / text
	::CreateWindowExW(0, L"Button", L"Scan Mode:", WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 5, 150, 280, 90, panel.m_hWnd, (HMENU)6, NULL, NULL);
	::CreateWindowExW(0, L"Button", L"SCAN MODE B", WS_CHILD | WS_VISIBLE | WS_DISABLED | BS_AUTORADIOBUTTON, 15, 170, 150, 20, panel.m_hWnd, (HMENU)7, NULL, NULL);
	::CreateWindowExW(0, L"Button", L"TGC = 0", WS_CHILD | WS_VISIBLE | WS_DISABLED | BS_PUSHBUTTON, 15, 200, 100, 28, panel.m_hWnd, (HMENU)8, NULL, NULL);
	::CreateWindowExW(0, L"Static", L"knee mode:", WS_CHILD | WS_VISIBLE | WS_DISABLED, 130, 205, 100, 20, panel.m_hWnd, (HMENU)9, NULL, NULL);
	{
		HWND tab = ::CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 5, 260, 280, 200, panel.m_hWnd, (HMENU)10, NULL, NULL);
		const wchar_t* names[] = { L"B Controls", L"Frame Averaging", L"Edan", L"RF Controls", L"CD RF Controls", L"PW RF Controls" };
		for (int i = 0; i < 6; i++) { TCITEMW it{}; it.mask = TCIF_TEXT; it.pszText = (LPWSTR)names[i]; ::SendMessageW(tab, TCM_INSERTITEMW, i, (LPARAM)&it); }
	}

	ScOwnDisplay disp;
	disp.CreateDisplay(&host, CRect(0, 0, 1000, 800));
	disp.SetMap(natP);
	disp.SetEdanProfiles(cal, tgt);
	EdanParams p; p.lcc.on = true; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.kneeDb = 14; p.lcc.detailDr = 86; p.lcc.k = p.lcc.c.KFor(p.dr, p.lcc.detailDr); p.lcc.windowMm = 2.5;
	disp.SetEdanParams(p);
	EdanFaParams fap; fap.mode = EDAN_FA_OFF; disp.SetEdanFa(fap);
	disp.SetEdanThreads(4); disp.SetMaxFps(60); disp.SetEnabled(true); disp.SetEdan(true);

	struct Res { unsigned long long rm = 0, scr = 0, win = 0; int nz = 0, nx = 0; size_t n = 0; };
	auto pump = [](int ms) { auto t = std::chrono::steady_clock::now(); MSG m; while (std::chrono::steady_clock::now() - t < std::chrono::milliseconds(ms)) { while (::PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { ::TranslateMessage(&m); ::DispatchMessageW(&m); } Sleep(5); } };
	auto run = [&](const wchar_t* name) -> Res
	{
		Res r;
		disp.SetFrozen(false);
		pump(100);
		auto t0 = std::chrono::steady_clock::now();
		for (int k = 0; k < 30; k++)
		{
			const auto& fr = frames[k % frames.size()]; disp.OnIqFrame(fr.data(), fr.size(), g);
			std::this_thread::sleep_until(t0 + std::chrono::microseconds(30200LL * (k + 1)));
			pump(0);
		}
		pump(300);
		disp.SetFrozen(true);
		pump(400);
		ScOwnDisplay::EdanShot sh; disp.GetEdanShot(sh);
		r.rm = Fnv(sh.rm.data(), sh.rm.size()); r.nz = sh.nz; r.nx = sh.nx; r.n = sh.rm.size();
		// screen buffer as the output thread makes it (same static functions)
		std::wstring note, why;
		EdanChain ch; ch.SetProfiles(cal, tgt);
		auto em = ScOwnDisplay::BuildEdanMap(nat, sh.nz, sh.nx, 40.0 / 624.0, 0.151, g, &note);
		std::vector<uint8_t> tr; std::vector<BYTE> scr;
		// RenderFrame of the raster transposed [nx][nz] (the same operation in all three runs)
		tr.resize(sh.rm.size()); for (int z = 0; z < sh.nz; z++) for (int x = 0; x < sh.nx; x++) tr[(size_t)x * sh.nz + z] = sh.rm[(size_t)z * sh.nx + x];
		if (em && ScOwnDisplay::RenderFrame(tr, *em, scr, SC_K_CATROM, &why)) r.scr = Fnv(scr.data(), scr.size());
		// pixels of the display window (WM_PRINT -> its WM_PAINT blit of the last frame)
		HWND hd = ::GetWindow(host.m_hWnd, GW_CHILD);
		while (hd && hd == panel.m_hWnd) hd = ::GetWindow(hd, GW_HWNDNEXT);
		HDC wdc = ::GetDC(hd); HDC mdc = ::CreateCompatibleDC(wdc); HBITMAP bmp = ::CreateCompatibleBitmap(wdc, 1000, 800); ::SelectObject(mdc, bmp);
		::PrintWindow(hd, mdc, PW_CLIENTONLY | 2);
		BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = 1000; bi.bmiHeader.biHeight = -800; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
		std::vector<BYTE> px((size_t)1000 * 800 * 4); ::GetDIBits(mdc, bmp, 0, 800, px.data(), &bi, DIB_RGB_COLORS);
		::DeleteObject(bmp); ::DeleteDC(mdc); ::ReleaseDC(hd, wdc);
		size_t nonBlack = 0; for (size_t i = 0; i < px.size(); i += 4) if (px[i] | px[i + 1] | px[i + 2]) nonBlack++;
		r.win = Fnv(px.data(), px.size());
		wprintf(L"%-28s raster %dx%d hash %016llx | RenderFrame hash %016llx | display window pixels hash %016llx (%zu non-black px)\n", name, r.nz, r.nx, r.rm, r.scr, r.win, nonBlack);
		return r;
	};
	Res a = run(L"dark_ui=0 (system look)");
	ScDarkUi::Apply(host.m_hWnd); pump(200);
	wprintf(L"   ScDarkUi::Apply: %s\n", ScDarkUi::Report().c_str());
	Res b = run(L"dark_ui=1 (dark interface)");
	wprintf(L"   ScDarkUi::Stats: %s\n", ScDarkUi::Stats().c_str());
	ScDarkUi::Remove(host.m_hWnd); pump(200);
	Res c = run(L"dark_ui=0 again (Remove)");
	disp.Shutdown();
	const bool ok = a.rm == b.rm && b.rm == c.rm && a.scr == b.scr && b.scr == c.scr && a.win == b.win && b.win == c.win && a.n > 0;
	wprintf(L"RESULT: %s\n", ok ? L"BITWISE EQUAL (raster, RenderFrame, display window pixels)" : L"DIFFERENT");
	return ok ? 0 : 1;
}
