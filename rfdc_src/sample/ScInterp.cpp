// ScInterp.cpp — см. ScInterp.h. НЕ СОБИРАЛОСЬ: написано без компилятора; ожидаются мелкие правки при первой сборке.
#include "stdafx.h"
#include "ScInterp.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <sstream>
#include <cstdarg>
#include <thread>

static const double kPi = 3.14159265358979323846;

// --- C:\rx: DPI через GetProcAddress ------------------------------------------------------------
typedef HRESULT(WINAPI* PFN_SetProcessDpiAwareness)(int);
typedef HANDLE(WINAPI* PFN_GetThreadDpiAwarenessContext)(void);
typedef HANDLE(WINAPI* PFN_SetThreadDpiAwarenessContext)(HANDLE);
typedef int(WINAPI* PFN_GetAwarenessFromDpiAwarenessContext)(HANDLE);
typedef UINT(WINAPI* PFN_GetDpiForWindow)(HWND);
typedef UINT(WINAPI* PFN_GetDpiForSystem)(void);

template<class T> static T U32(const char* n) { return (T)GetProcAddress(GetModuleHandleW(L"user32.dll"), n); }

HRESULT ScSetProcessSystemDpiAware()
{
	HMODULE sh = LoadLibraryW(L"shcore.dll");
	PFN_SetProcessDpiAwareness f = sh ? (PFN_SetProcessDpiAwareness)GetProcAddress(sh, "SetProcessDpiAwareness") : NULL;
	if (f) return f(1);                                  // 1 = PROCESS_SYSTEM_DPI_AWARE
	return SetProcessDPIAware() ? S_OK : E_FAIL;         // Windows 7
}

int ScDpiAwareness()
{
	auto g = U32<PFN_GetThreadDpiAwarenessContext>("GetThreadDpiAwarenessContext");
	auto a = U32<PFN_GetAwarenessFromDpiAwarenessContext>("GetAwarenessFromDpiAwarenessContext");
	return (g && a) ? a(g()) : -1;
}

UINT ScDpiForWindow(HWND h) { auto f = U32<PFN_GetDpiForWindow>("GetDpiForWindow"); return f ? f(h) : 0; }
UINT ScDpiForSystem() { auto f = U32<PFN_GetDpiForSystem>("GetDpiForSystem"); return f ? f() : 0; }

UINT ScRealSystemDpi()
{
	auto s = U32<PFN_SetThreadDpiAwarenessContext>("SetThreadDpiAwarenessContext");
	if (!s) return ScDpiForSystem();
	HANDLE old = s((HANDLE)-2);                          // DPI_AWARENESS_CONTEXT_SYSTEM_AWARE
	UINT d = ScDpiForSystem();
	if (old) s(old);
	return d;
}

// --- C:\rx: файл-лог ----------------------------------------------------------------------------
static std::mutex g_logLock;
static std::wstring g_logPath;

// 16.12 (rfwin_ui3, item 2): the previous log is not erased. It is moved to <log folder>\logs\<name>_<YYYYMMDD_HHMMSS>.log:
// time of day from its first line ("HH:MM:SS.mmm [tid] ..."), date from the file's last write (one day back if the first line
// is later in the day than the last write: the session went over midnight); no first-line time -> last write time.
// If moving fails, the old file is copied; if copying fails too, the new lines are appended (nothing is lost).
static std::wstring g_logRotNote;
std::wstring ScLogRotateNote() { std::lock_guard<std::mutex> g(g_logLock); return g_logRotNote; }

static bool ScLogRotate(const std::wstring& path, std::wstring& note)
{
	WIN32_FILE_ATTRIBUTE_DATA fa{};
	if (!::GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) { note = L"no previous log"; return true; }
	if (fa.nFileSizeHigh == 0 && fa.nFileSizeLow <= 3) { note = L"previous log empty"; return true; }
	FILETIME lft{}; SYSTEMTIME st{};
	::FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lft); ::FileTimeToSystemTime(&lft, &st);
	int hh = -1, mm = -1, ss = -1;
	FILE* f = NULL;
	if (_wfopen_s(&f, path.c_str(), L"rb") == 0 && f)
	{
		char b[32] = {}; const size_t n = fread(b, 1, sizeof(b) - 1, f); fclose(f);
		const char* p = (n >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) ? b + 3 : b;
		if (sscanf_s(p, "%2d:%2d:%2d", &hh, &mm, &ss) != 3 || hh > 23 || mm > 59 || ss > 59) hh = mm = ss = -1;
	}
	if (hh >= 0)
	{
		if (hh * 3600 + mm * 60 + ss > st.wHour * 3600 + st.wMinute * 60 + st.wSecond + 60)
		{	// started on the day before the last write
			ULARGE_INTEGER u; u.LowPart = lft.dwLowDateTime; u.HighPart = lft.dwHighDateTime; u.QuadPart -= 864000000000ULL;
			FILETIME t2{ u.LowPart, u.HighPart }; ::FileTimeToSystemTime(&t2, &st);
		}
		st.wHour = (WORD)hh; st.wMinute = (WORD)mm; st.wSecond = (WORD)ss;
	}
	const size_t sl = path.find_last_of(L"\\/");
	const std::wstring dir = (sl == std::wstring::npos ? std::wstring(L".") : path.substr(0, sl)) + L"\\logs";
	std::wstring stem = sl == std::wstring::npos ? path : path.substr(sl + 1);
	const size_t dot = stem.find_last_of(L'.');
	const std::wstring ext = dot == std::wstring::npos ? L"" : stem.substr(dot);
	if (dot != std::wstring::npos) stem = stem.substr(0, dot);
	::CreateDirectoryW(dir.c_str(), NULL);
	wchar_t ts[32]; swprintf_s(ts, L"_%04u%02u%02u_%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	std::wstring dst = dir + L"\\" + stem + ts + ext;
	for (int k = 2; ::GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES && k < 1000; k++)
		dst = dir + L"\\" + stem + ts + L"_" + std::to_wstring(k) + ext;
	const wchar_t* how = hh >= 0 ? L"time from its first line, date from the file" : L"time of the file";
	if (::MoveFileExW(path.c_str(), dst.c_str(), MOVEFILE_COPY_ALLOWED)) { note = L"previous log moved to " + dst + L" (" + how + L")"; return true; }
	const DWORD e1 = ::GetLastError();
	if (::CopyFileW(path.c_str(), dst.c_str(), TRUE)) { note = L"previous log copied to " + dst + L" (moving failed, error " + std::to_wstring(e1) + L")"; return true; }
	note = L"ERROR: previous log could not be moved or copied (error " + std::to_wstring(e1) + L"/" + std::to_wstring(::GetLastError()) + L") - new lines are appended to it";
	return false;
}

void ScLogInit(const std::wstring& path)
{
	std::lock_guard<std::mutex> g(g_logLock);
	g_logPath = path;
	const bool fresh = ScLogRotate(path, g_logRotNote);
	FILE* f = NULL;
	if (fresh) { if (_wfopen_s(&f, g_logPath.c_str(), L"wb") == 0 && f) { fwrite("\xEF\xBB\xBF", 1, 3, f); fclose(f); } }
	else if (_wfopen_s(&f, g_logPath.c_str(), L"ab") == 0 && f) { fwrite("\r\n----- new start -----\r\n", 1, 25, f); fclose(f); }
}

std::wstring ScLogPath() { std::lock_guard<std::mutex> g(g_logLock); return g_logPath; }
bool ScLogLockBusy() { if (!g_logLock.try_lock()) return true; g_logLock.unlock(); return false; }

void ScLog(const wchar_t* fmt, ...)
{
	wchar_t msg[2048];
	va_list a; va_start(a, fmt);
	_vsnwprintf_s(msg, _countof(msg), _TRUNCATE, fmt, a);
	va_end(a);
	SYSTEMTIME t; GetLocalTime(&t);
	wchar_t line[2200];
	swprintf_s(line, L"%02d:%02d:%02d.%03d [%5lu] %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentThreadId(), msg);
	OutputDebugStringW(line);
	char u8[6600];
	int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, u8, sizeof(u8), NULL, NULL);
	std::lock_guard<std::mutex> g(g_logLock);
	if (g_logPath.empty() || n <= 1) return;
	FILE* f = NULL;
	if (_wfopen_s(&f, g_logPath.c_str(), L"ab") == 0 && f) { fwrite(u8, 1, n - 1, f); fclose(f); }
}

// Ланцош-a: L(s) = sinc(s)·sinc(s/a) = a·sin(πs)·sin(πs/a)/(πs)² при |s|<a, иначе 0.
// Для a=3 выражение то же, что в прежней Lanczos3() (побитное совпадение F7 = Ланцош 3 с прежней сборкой).
static float LanczosA(float s, double A)
{
	s = std::fabs(s);
	if (s < 1e-6f) return 1.0f;
	if (s >= (float)A) return 0.0f;
	double a = kPi * s;
	return (float)(A * std::sin(a) * std::sin(a / A) / (a * a));
}

// Кэтмулл-Ром (Митчелл–Нетравали B=0, C=0.5)
static float CatRom(float s)
{
	s = std::fabs(s);
	if (s < 1.0f) return 1.5f * s * s * s - 2.5f * s * s + 1.0f;
	if (s < 2.0f) return -0.5f * s * s * s + 2.5f * s * s - 4.0f * s + 2.0f;
	return 0.0f;
}

const int ScMap::KN[SC_K_COUNT] = { 2, 4, 4, 6 };

const wchar_t* ScKernelName(ScKernel k)
{
	static const wchar_t* n[] = { L"билинейное", L"Кэтмулл-Ром", L"Ланцош 2", L"Ланцош 3" };
	return (k >= 0 && k < SC_K_COUNT) ? n[k] : L"?";
}
const wchar_t* ScKernelShort(ScKernel k)
{
	static const wchar_t* n[] = { L"ScInterp-BL", L"ScInterp-CR", L"ScInterp-L2", L"ScInterp-L3" };
	return (k >= 0 && k < SC_K_COUNT) ? n[k] : L"ScInterp-?";
}
const char* ScKernelId(ScKernel k)
{
	static const char* n[] = { "bilinear", "catrom", "lanczos2", "lanczos3" };
	return (k >= 0 && k < SC_K_COUNT) ? n[k] : "?";
}
ScKernel ScKernelFromId(const wchar_t* s, ScKernel def)
{
	if (!s) return def;
	if (!_wcsicmp(s, L"bilinear")) return SC_K_BILINEAR;
	if (!_wcsicmp(s, L"catrom")) return SC_K_CATROM;
	if (!_wcsicmp(s, L"lanczos2")) return SC_K_LANCZOS2;
	if (!_wcsicmp(s, L"lanczos3")) return SC_K_LANCZOS3;
	return def;
}

void ScMap::BuildKernels()
{
	for (int k = 0; k < SC_K_COUNT; k++) { kidx[k].assign(width * KN[k], 0); kw[k].assign(width * KN[k], 0.0f); }
	maxWeightSumErr = 0;
	for (int x = 0; x < width; x++)
	{
		float uu = u[x];
		if (uu < 0) continue;
		int i0 = (int)std::floor(uu);
		// Кэтмулл-Ром (лучи i0-1..i0+2), Ланцош 2 (i0-1..i0+2), Ланцош 3 (i0-2..i0+3); у края повторяем крайний луч
		for (int kk = SC_K_CATROM; kk < SC_K_COUNT; kk++)
		{
			const int K = KN[kk], first = i0 - K / 2 + 1;
			int* ix = kidx[kk].data() + x * K;
			float* wx = kw[kk].data() + x * K;
			float sum = 0;
			for (int k = 0; k < K; k++)
			{
				int j = first + k;
				float w = (kk == SC_K_CATROM) ? CatRom(uu - (float)j) : LanczosA(uu - (float)j, kk == SC_K_LANCZOS2 ? 2.0 : 3.0);
				ix[k] = (std::min)((std::max)(j, 0), beams - 1);
				wx[k] = w; sum += w;
			}
			if (std::fabs(sum) > 1e-6f)
				for (int k = 0; k < K; k++) wx[k] /= sum;
			float s2 = 0; for (int k = 0; k < K; k++) s2 += wx[k];
			maxWeightSumErr = (std::max)(maxWeightSumErr, (double)std::fabs(s2 - 1.0f));
		}
		// билинейная: строки ib, ib+1 (как раньше)
		int ib = (std::min)((std::max)((int)std::floor(uu), 0), beams - 2);
		float f = (std::min)((std::max)(uu - (float)ib, 0.0f), 1.0f);
		kidx[SC_K_BILINEAR][x * 2] = ib; kidx[SC_K_BILINEAR][x * 2 + 1] = ib + 1;
		kw[SC_K_BILINEAR][x * 2] = 1.0f - f; kw[SC_K_BILINEAR][x * 2 + 1] = f;
		maxWeightSumErr = (std::max)(maxWeightSumErr, (double)std::fabs((1.0f - f) + f - 1.0f));
	}

	// вдоль луча: шаг dv (точек на ряд) по соседним рядам; dv > 1 — сжатие -> треугольник полуширины dv
	aOff.assign(height, 0); aCnt.assign(height, 0); aIdx.clear(); aW.clear(); axialAArows = 0;
	if (!axialAA) return;
	for (int y = 0; y < height; y++)
	{
		float vv = v[y];
		if (vv < 0) continue;
		float dv = 0;
		if (y + 1 < height && v[y + 1] >= 0) dv = std::fabs(v[y + 1] - vv);
		else if (y > 0 && v[y - 1] >= 0) dv = std::fabs(vv - v[y - 1]);
		if (dv <= 1.0f) continue;                                   // растяжение или 1:1 — линейно
		int lo = (int)std::ceil(vv - dv), hi = (int)std::floor(vv + dv);
		aOff[y] = (int)aIdx.size();
		float sum = 0;
		for (int i = lo; i <= hi; i++)
		{
			float w = 1.0f - std::fabs((float)i - vv) / dv;
			if (w <= 0) continue;
			aIdx.push_back((std::min)((std::max)(i, 0), points - 1));
			aW.push_back(w); sum += w;
		}
		aCnt[y] = (int)aIdx.size() - aOff[y];
		if (aCnt[y] == 0 || sum <= 0) { aCnt[y] = 0; aIdx.resize(aOff[y]); aW.resize(aOff[y]); continue; }
		for (int i = 0; i < aCnt[y]; i++) aW[aOff[y] + i] /= sum;
		float s2 = 0; for (int i = 0; i < aCnt[y]; i++) s2 += aW[aOff[y] + i];
		maxWeightSumErr = (std::max)(maxWeightSumErr, (double)std::fabs(s2 - 1.0f));
		axialAArows++;
	}
}

// ---------------------------------------------------------------------------------------------

ScInterpCallback::ScInterpCallback(HWND notifyWnd) : m_notifyWnd(notifyWnd)
{
	wchar_t dir[MAX_PATH];
	GetCurrentDirectoryW(MAX_PATH, dir);
	m_dumpDir = std::wstring(dir) + L"\\sc_dumps";
	// C:\rx: продолжать нумерацию серий после уже сохранённых series_NNN (не затирать)
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW((m_dumpDir + L"\\series_*").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		int mx = -1;
		do { int k = -1; if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && swscanf_s(fd.cFileName, L"series_%d", &k) == 1 && k > mx) mx = k; }
		while (FindNextFileW(h, &fd));
		FindClose(h);
		m_seriesCounter = mx + 1;
	}
}

ScInterpCallback::~ScInterpCallback() {}

STDMETHODIMP ScInterpCallback::QueryInterface(REFIID riid, void** ppv)
{
	if (!ppv) return E_POINTER;
	if (riid == IID_IUnknown || riid == IID_IUsgfwScanConverterPluginCB2)
	{
		*ppv = static_cast<IUsgfwScanConverterPluginCB2*>(this);
		AddRef();
		return S_OK;
	}
	*ppv = NULL;
	return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) ScInterpCallback::AddRef() { return (ULONG)++m_ref; }
STDMETHODIMP_(ULONG) ScInterpCallback::Release()
{
	long r = --m_ref;
	if (r == 0) delete this;
	return (ULONG)r;
}

ScFormat ScInterpCallback::GetFormat()
{
	std::lock_guard<std::mutex> g(m_lock);
	return m_fmt;
}

void ScInterpCallback::SetMap(std::shared_ptr<ScMap> map)
{
	std::lock_guard<std::mutex> g(m_lock);
	m_map = map;
}

std::wstring ScInterpCallback::StatusText()
{
	std::wstringstream s;
	bool valid;
	{
		std::lock_guard<std::mutex> g(m_lock);
		valid = m_map && m_map->Valid();
	}
	ScMode md = m_mode.load();
	s << L"SC: ";
	if (md == SC_NATIVE) s << L"РОДНОЙ (F5)";
	else if (md == SC_OWN_BILINEAR) s << L"ScInterp-BL: билинейное (F6)";
	else s << L"ядро ScInterp (F7): " << ScKernelName(m_kernel.load()) << L" (" << ScKernelShort(m_kernel.load()) << L")";
	s << L" [ядро F7: " << ScKernelName(m_kernel.load()) << L"]";
	wchar_t rb[48];
	double ms = LastRenderMs();
	if (ms > 0) swprintf_s(rb, L" | Render %.1f мс", ms); else swprintf_s(rb, L" | Render —");
	s << rb << L" | " << LayoutText()
	  << L" | кадров input " << m_framesIn.load()
	  << L", ScInterp " << m_framesRendered.load() << L", несовпадений размера " << m_sizeMismatch.load()
	  << L" | карта " << (valid ? L"готова" : L"НЕТ") << L" | F8 — серия";
	return s.str();
}

std::wstring ScInterpCallback::LayoutText()
{
	std::shared_ptr<ScMap> m;
	{ std::lock_guard<std::mutex> g(m_lock); m = m_map; }
	if (!m) return L"Раскладка: карты нет";
	if (!m->layoutNote.empty()) return m->layoutNote;
	return L"Раскладка: SDK";
}

void ScInterpCallback::NoteRenderTime(long long us, const ScMap& m, ScMode mode)
{
	m_tSumUs += us; m_tMaxUs = (std::max)(m_tMaxUs, us); m_tCount++;
	if (m_tCount < 100) return;
	long avg = (long)(m_tSumUs / m_tCount);
	m_lastAvgUs = avg;
	ScLog(L"Render: режим %s, ядро %s, interim %dx%d, лучей %d x точек %d, вдоль луча %s; за %d кадров среднее %.2f мс, макс %.2f мс",
		mode == SC_OWN_BILINEAR ? L"F6" : L"F7", ScKernelName(ModeKernel(mode)), m.width, m.height, m.beams, m.points,
		(m.axialAA && m.axialAArows > 0) ? L"усреднение" : L"линейно", m_tCount, avg / 1000.0, m_tMaxUs / 1000.0);
	m_tSumUs = 0; m_tMaxUs = 0; m_tCount = 0;
}

static long long ScNowUs()
{
	LARGE_INTEGER c, fq; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&fq);
	return (c.QuadPart / fq.QuadPart) * 1000000LL + (c.QuadPart % fq.QuadPart) * 1000000LL / fq.QuadPart;
}

// --- колбэки (поток обработки SDK; SDK-контролы отсюда НЕ вызывать) --------------------------

// 21.12 (TASK_artus_studio_compound_live_fix.md): GUIDs of usgfw.h:111-122 (local copies, no DEFINE_GUID linkage needed)
static const GUID kScFormatInfo2D = { 0x958be04d, 0xa92c, 0x4fe7, { 0x8f, 0x7b, 0xf9, 0x37, 0x15, 0x06, 0x63, 0x23 } };   // FORMAT_UltrasoundInfo2D
static const GUID kScSubCompound2D = { 0x1a81084a, 0xf70d, 0x4804, { 0x88, 0xca, 0x9e, 0x65, 0xba, 0x4e, 0x3c, 0xb0 } };  // MEDIASUBTYPE_Compound2D

// input format of the scan converter: FORMAT_BUltrasoundInfo -> BULTRASOUND_INFOHEADER (Guide 6.6.0, p. 139-140);
// FORMAT_UltrasoundInfo2D (B Compound / Steering / Virtual Convex) -> ULTRASOUND2D_INFO (as the SDK sample b_auto\usg_ext1\Bext1.cpp:163-188)
bool ScParseInputFormat(const AM_MEDIA_TYPE* pmt, ScFormat& f)
{
	if (!pmt || !pmt->pbFormat) return false;
	if (IsEqualGUID(pmt->formattype, kScFormatInfo2D))
	{
		if (pmt->cbFormat < sizeof(ULTRASOUND2D_INFOHEADER)) return false;
		const ULTRASOUND2D_INFO* fi = (const ULTRASOUND2D_INFO*)pmt->pbFormat;
		f.beams = (int)fi->UsgFrameInfoHeader.BeamsPerFrame;
		f.points = (int)fi->UsgFrameInfoHeader.PointsPerBeam;
		f.pitch = (int)fi->UsgFrameInfoHeader.Pitch;
		f.bits = (int)fi->UsgFrameInfoHeader.BitCount;
		f.pointTime = fi->PointTime;
		f.rcSource = fi->rcSource;
		f.rcTarget = fi->rcTarget;
		f.scan2D = true;
		f.compound = IsEqualGUID(pmt->subtype, kScSubCompound2D) != FALSE;
		f.scanningFlags = fi->ScanningFlags;
		const size_t off = offsetof(ULTRASOUND2D_INFO, UsgBeamVector);
		const size_t nv = pmt->cbFormat > off ? (pmt->cbFormat - off) / sizeof(USGBEAM_VECTOR) : 0;
		f.subFrames = f.beams > 0 ? (std::max)(1, (int)(nv / (size_t)f.beams)) : 1;
		f.subAngleRad.clear();
		for (int s = 0; s < f.subFrames && f.beams > 0 && (size_t)(s + 1) * f.beams <= nv; s++)
		{
			const USGBEAM_VECTOR& v = fi->UsgBeamVector[(size_t)s * f.beams];
			const double den = (double)v.Direction.ScaleFactor.Denominator;
			f.subAngleRad.push_back(den != 0 ? (double)v.Direction.value * (double)v.Direction.ScaleFactor.Numerator / den : 0.0);
		}
		return true;
	}
	if (pmt->cbFormat < sizeof(BULTRASOUND_INFOHEADER)) return false;
	const BULTRASOUND_INFOHEADER* fi = (const BULTRASOUND_INFOHEADER*)pmt->pbFormat;
	f.beams = (int)fi->UsgFrameInfoHeader.BeamsPerFrame;
	f.points = (int)fi->UsgFrameInfoHeader.PointsPerBeam;
	f.pitch = (int)fi->UsgFrameInfoHeader.Pitch;
	f.bits = (int)fi->UsgFrameInfoHeader.BitCount;
	f.pointTime = fi->PointTime;
	f.rcSource = fi->rcSource;
	f.rcTarget = fi->rcTarget;
	f.scan2D = false; f.compound = false; f.scanningFlags = 0; f.subFrames = 1; f.subAngleRad.clear();
	return true;
}

STDMETHODIMP ScInterpCallback::MediaTypeCB(AM_MEDIA_TYPE* pmt, BOOL bOutputPin)
{
	if (!pmt || !pmt->pbFormat) return S_OK;
	{
		std::lock_guard<std::mutex> g(m_lock);
		if (!bOutputPin)
			ScParseInputFormat(pmt, m_fmt);   // 21.12: B or 2D (compound) input
		else if (pmt->formattype == FORMAT_VideoInfo && pmt->cbFormat >= sizeof(VIDEOINFOHEADER))
		{
			VIDEOINFOHEADER* vi = (VIDEOINFOHEADER*)pmt->pbFormat;
			m_fmt.outW = vi->bmiHeader.biWidth;
			m_fmt.outH = std::abs(vi->bmiHeader.biHeight);
			m_fmt.outBits = vi->bmiHeader.biBitCount;
			m_fmt.outSrc = 1;
		}
	}
	{
		ScFormat f = GetFormat();
		std::wstring sub;
		if (f.scan2D)
		{	// 21.12: 2D format (compound): subframes and their angles
			wchar_t b[96]; swprintf_s(b, L"; 2D format (%s), flags 0x%lX, subframes %d, angles", f.compound ? L"Compound" : L"Steering / Virtual Convex", (unsigned long)f.scanningFlags, f.subFrames);
			sub = b;
			for (double a : f.subAngleRad) { swprintf_s(b, L" %+.2f", a * 57.29577951308232); sub += b; }
			sub += L" deg";
		}
		ScLog(L"CB2 MediaTypeCB(output=%d): input beams=%d points=%d pitch=%d bits=%d pointTime=%lu; output %dx%d %d бит (источник %d)%s",
			(int)bOutputPin, f.beams, f.points, f.pitch, f.bits, (unsigned long)f.pointTime, f.outW, f.outH, f.outBits, f.outSrc, sub.c_str());
	}
	if (m_notifyWnd) ::PostMessage(m_notifyWnd, WM_MESSAGE_SC_REBUILD, 0, 0);
	return S_OK;
}

STDMETHODIMP ScInterpCallback::ParameterCB(void)
{
	if (m_notifyWnd) ::PostMessage(m_notifyWnd, WM_MESSAGE_SC_REBUILD, 0, 0);
	return S_OK;
}

STDMETHODIMP ScInterpCallback::InputBufferCB(PBYTE pBuffer, LONG n, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR)
{
	if (!pBuffer || n <= 0) return S_OK;
	std::lock_guard<std::mutex> g(m_lock);
	m_input.assign(pBuffer, pBuffer + n);
	long k = ++m_framesIn;
	if (!m_loggedInput.exchange(true)) ScLog(L"CB2 первый InputBufferCB: %ld байт", (long)n);
	if (k == 100 || k == 1000) ScLog(L"CB2 после %ld кадров input: %s", k, CallbackStats().c_str());
	return S_OK;
}

// --- C:\rx: наблюдение за остальными колбэками и размер interim -------------------------------

std::wstring ScInterpCallback::CallbackStats()
{
	wchar_t s[256];
	swprintf_s(s, L"InterimBufferCB=%ld, InInterimBufferCB=%ld, InterimOutBufferCB=%ld, OutputBufferCB=%ld; источник для «Сравнения»=%d",
		m_nInterim.load(), m_nInInterim.load(), m_nInterimOut.load(), m_nOutput.load(), m_bestSrc.load());
	return s;
}

void ScInterpCallback::SetOutputHint(int w, int h, int bits, int src)
{
	bool set = false;
	{
		std::lock_guard<std::mutex> g(m_lock);
		if (m_fmt.outSrc != 1 && w > 0 && h > 0 && (m_fmt.outW != w || m_fmt.outH != h || m_fmt.outSrc != src))
		{
			m_fmt.outW = w; m_fmt.outH = h; m_fmt.outBits = bits; m_fmt.outSrc = src;
			set = true;
		}
	}
	if (set)
		ScLog(L"Размер выхода/interim: %dx%d, %d бит — из %s", w, h, bits, src == 2 ? L"GetCurrentMediaType" : L"SetOutputRect");
}

void ScInterpCallback::CheckInterimSize(const wchar_t* who, LONG n)
{
	ScFormat f = GetFormat();
	if (f.outW > 0 && f.outH > 0)
		ScLog(L"%s: буфер %ld байт; ожидается %dx%d (источник %d) -> stride = %ld, остаток %ld, stride - ширина = %ld%s",
			who, (long)n, f.outW, f.outH, f.outSrc, (long)(n / f.outH), (long)(n % f.outH), (long)(n / f.outH - f.outW),
			(n % f.outH == 0 && n / f.outH >= f.outW) ? L"" : L"  НЕ СХОДИТСЯ");
	else
		ScLog(L"%s: буфер %ld байт; размер выхода ещё неизвестен", who, (long)n);
}

bool ScInterpCallback::CompareSourceOk(int src)
{
	int best = m_bestSrc.load();
	while (src < best && !m_bestSrc.compare_exchange_weak(best, src)) {}
	return src <= m_bestSrc.load();
}

// снимок для «Сравнения»: buf — штатный кадр (копируется); oursRendered — кадр ScInterp, если уже построен
void ScInterpCallback::CompareCapture(PBYTE buf, LONG n, int src, ScMode liveMode, const BYTE* oursRendered)
{
	std::shared_ptr<ScMap> map;
	std::vector<BYTE> in;
	ScFormat fmt;
	{
		std::lock_guard<std::mutex> g(m_lock);
		map = m_map; in = m_input; fmt = m_fmt;
	}
	ScCompareFrame f;
	f.liveMode = liveMode;
	f.oursMode = (liveMode != SC_NATIVE) ? liveMode : m_cmpOwnMode.load();
	f.oursKernel = ModeKernel(f.oursMode);
	f.frameNo = m_framesIn.load();
	f.source = src;
	if (map && map->Valid()) { f.w = map->width; f.h = map->height; }
	else { f.w = fmt.outW; f.h = fmt.outH; }
	if (f.w <= 0 || f.h <= 0 || n < (LONG)f.w * f.h) return;
	if (src == SC_SRC_OUTPUT8 && !(fmt.outBits == 8 || (fmt.outBits == 0 && n == (LONG)f.w * f.h))) return;   // выход не 8 бит
	f.stride = (int)(n / f.h);
	f.native.assign(buf, buf + n);
	const bool canRender = map && map->Valid() && fmt.bits == 8
		&& (long long)in.size() >= (long long)map->pitch * (map->beams - 1) + map->points;
	if (oursRendered)
		f.ours.assign(oursRendered, oursRendered + n);
	else if (canRender)
	{
		f.ours = f.native;                               // пиксели вне карты остаются штатными
		Render(in, *map, f.ours.data(), n, f.oursMode);
	}
	std::unique_lock<std::mutex> g(m_cmpLock, std::try_to_lock);   // BUGS п.3: колбэк не ждёт главный поток — занято, снимок пропускается
	if (!g.owns_lock()) return;
	f.seq = m_cmp.seq + 1;
	m_cmp = std::move(f);
}

STDMETHODIMP ScInterpCallback::InInterimBufferCB(PBYTE pIn, int nIn, PBYTE pInterim, int nInterim, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR)
{
	long callNo = ++m_nInInterim;
	const long long tFrameUs = ScNowUs();   // ArtUs Studio шаг 2: одна метка времени кадра для FA и записи входа
	if (!m_loggedInInterim.exchange(true))
	{
		ScLog(L"CB2 первый InInterimBufferCB: input %d байт, interim %d байт", nIn, nInterim);
		CheckInterimSize(L"InInterimBufferCB(interim)", nInterim);
	}
	if (pInterim && nInterim > 0 && m_cmpOn.load() && CompareSourceOk(SC_SRC_IN_INTERIM) && CompareDue())
		CompareCapture(pInterim, nInterim, SC_SRC_IN_INTERIM, m_mode.load(), nullptr);

	// C:\rx: время Render на кадр (TASK_scinterp_layout_kernels.md п.4). InterimBufferCB (замена кадра) на этом приборе
	// не вызывается, поэтому в режимах F6/F7 считаем тот же кадр в свой буфер — только для замера; экран не трогаем.
	// C:\rx 25.11 (TASK_rfdc_own_display.md п.1.3): вывод ScInterp — только копия input под блокировкой (расчёт в потоке вывода)
	ScFrameSink* sink = m_sink.load();
	if (sink && pIn && nIn > 0)
	{
		int b, p, pt, bits; bool s2d;
		{ std::lock_guard<std::mutex> g(m_lock); b = m_fmt.beams; p = m_fmt.points; pt = m_fmt.pitch; bits = m_fmt.bits; s2d = m_fmt.scan2D; }
		// 21.12: 2D format (B Compound): one input = one steered subframe, the compounding is inside Usgfw2 - the own ScInterp output
		// does not draw it (the window shows the Usgfw2 picture, message "Own display: compound not supported"); FA of 8-bit lines - neither
		if (!s2d) sink->OnInputFrame(pIn, nIn, b, p, pt, bits, callNo, tFrameUs);
		else m_n2D++;
	}
	// C:\rx 25.11: длинная запись входа (ArtUs Studio): только копия в очередь, на диск пишет поток записи
	if (ScFrameSink* rs = m_recSink.load())
	{
		if (pIn && nIn > 0)
		{
			int b, p, pt, bits;
			{ std::lock_guard<std::mutex> g(m_lock); b = m_fmt.beams; p = m_fmt.points; pt = m_fmt.pitch; bits = m_fmt.bits; }
			rs->OnInputFrame(pIn, nIn, b, p, pt, bits, callNo, tFrameUs);
		}
	}
	{
		ScMode md = m_mode.load();
		if (md != SC_NATIVE && pIn && nIn > 0 && pInterim && nInterim > 0 && !(sink && sink->SinkActive()))   // при выводе ScInterp Render меряет поток вывода
		{
			std::shared_ptr<ScMap> map; int bits;
			{ std::lock_guard<std::mutex> g(m_lock); map = m_map; bits = m_fmt.bits; }
			if (map && map->Valid() && bits == 8 && (long long)nIn >= (long long)map->pitch * (map->beams - 1) + map->points
				&& nInterim >= map->width * map->height)
			{
				m_timingIn.assign(pIn, pIn + nIn);
				m_timingBuf.assign(pInterim, pInterim + nInterim);
				long long t0 = ScNowUs();
				Render(m_timingIn, *map, m_timingBuf.data(), nInterim, md);
				NoteRenderTime(ScNowUs() - t0, *map, md);
			}
		}
	}

	// F8: серия из SC_SERIES_LEN подряд идущих кадров. Каждый вызов = один кадр: input и штатный interim этого вызова.
	// Здесь только копии (экран не трогаем); расчёт F6/F7 и запись — в своём потоке после последнего кадра.
	if (m_dumpRequested.exchange(false))
	{
		if (m_seriesLeft > 0 || m_seriesWriting.load())
			ScLog(L"F8: серия %03d ещё %s — новое нажатие пропущено", m_seriesIdx, m_seriesLeft > 0 ? L"снимается" : L"пишется на диск");
		else
		{
			int len = (std::min)((std::max)(m_reqFrames.load(), 1), 200);   // C:\rx 25.11: число кадров из плана (по умолчанию 20)
			m_seriesIdx = m_seriesCounter++;
			m_seriesLeft = len;
			m_seriesBusy = true;
			m_series.clear();
			m_series.reserve(len);
			{ std::lock_guard<std::mutex> g(m_lock); m_seriesMeta = m_uiMeta + m_reqMeta; m_reqMeta.clear(); }   // метки UI и плана на момент начала
			m_reqFrames = SC_SERIES_LEN;
			ScLog(L"F8: начата серия %03d (%d кадров) с вызова InInterimBufferCB №%ld", m_seriesIdx, len, callNo);
			if (m_notifyWnd) ::PostMessage(m_notifyWnd, WM_MESSAGE_SC_SERIES, 0, MAKELPARAM(m_seriesIdx, len));
		}
	}
	if (m_seriesLeft > 0 && pIn && nIn > 0 && pInterim && nInterim > 0)
	{
		ScDumpFrame fr;
		fr.in.assign(pIn, pIn + nIn);
		fr.native.assign(pInterim, pInterim + nInterim);
		{
			std::lock_guard<std::mutex> g(m_lock);
			fr.map = m_map; fr.f = m_fmt;
		}
		fr.live = m_mode.load();
		fr.kernel = m_kernel.load();
		fr.inputNo = m_framesIn.load();
		fr.interimNo = callNo;
		if (ScFrameSink* fs = m_sink.load()) fs->GetFaFrame(callNo, fr.fa, fr.faMeta);   // шаг 2: выход FA этого кадра
		LARGE_INTEGER c, fq; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&fq);
		fr.tUs = (c.QuadPart / fq.QuadPart) * 1000000LL + (c.QuadPart % fq.QuadPart) * 1000000LL / fq.QuadPart;
		GetLocalTime(&fr.st);
		m_series.push_back(std::move(fr));
		if (--m_seriesLeft == 0)
		{
			m_seriesWriting = true;
			m_seriesBusy = false;
			int idx = m_seriesIdx;
			std::vector<ScDumpFrame> frames;
			frames.swap(m_series);
			AddRef();                                    // объект жив, пока пишется серия
			std::thread([this, idx, frames = std::move(frames), meta = m_seriesMeta]() mutable {
				int count = (int)frames.size();
				ScSeriesInfo info;
				WriteSeries(idx, std::move(frames), std::move(meta), &info);
				{ std::lock_guard<std::mutex> g(m_lock); m_lastSeries = info; }
				m_seriesWriting = false;
				if (m_notifyWnd) ::PostMessage(m_notifyWnd, WM_MESSAGE_SC_SERIES, 1, MAKELPARAM(idx, count));
				Release();
			}).detach();
		}
	}
	return S_OK;
}

STDMETHODIMP ScInterpCallback::InterimOutBufferCB(PBYTE pInterim, int nInterim, PBYTE pOut, int nOut, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR)
{
	m_nInterimOut++;
	if (!m_loggedInterimOut.exchange(true))
	{
		ScLog(L"CB2 первый InterimOutBufferCB: interim %d байт, output %d байт", nInterim, nOut);
		CheckInterimSize(L"InterimOutBufferCB(interim)", nInterim);
	}
	if (pInterim && nInterim > 0 && m_cmpOn.load() && CompareSourceOk(SC_SRC_INTERIM_OUT) && CompareDue())
		CompareCapture(pInterim, nInterim, SC_SRC_INTERIM_OUT, m_mode.load(), nullptr);
	return S_OK;
}

STDMETHODIMP ScInterpCallback::OutputBufferCB(PBYTE pBuffer, LONG n, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR)
{
	m_nOutput++;
	if (!m_loggedOutput.exchange(true))
	{
		ScLog(L"CB2 первый OutputBufferCB: %ld байт (биты выхода: %d)", (long)n, GetFormat().outBits);
		CheckInterimSize(L"OutputBufferCB", n);
	}
	if (pBuffer && n > 0 && m_cmpOn.load() && CompareSourceOk(SC_SRC_OUTPUT8) && CompareDue())
		CompareCapture(pBuffer, n, SC_SRC_OUTPUT8, m_mode.load(), nullptr);
	return S_OK;
}

STDMETHODIMP ScInterpCallback::InterimBufferCB(PBYTE pBuffer, LONG n, LONG_PTR, LONG_PTR, LONG_PTR, LONG_PTR)
{
	if (!pBuffer || n <= 0) return S_OK;
	m_nInterim++;
	if (!m_loggedInterim.exchange(true))
	{
		ScLog(L"CB2 первый InterimBufferCB: %ld байт", (long)n);
		CheckInterimSize(L"InterimBufferCB", n);
	}
	ScMode mode = m_mode.load();
	const bool dump = false;     // C:\rx: дамп F8 перенесён в InInterimBufferCB (InterimBufferCB не вызывается)
	bool cmp = m_cmpOn.load() && CompareSourceOk(SC_SRC_INTERIM) && CompareDue();   // C:\rx: «Сравнение», не чаще 30 раз/с
	if (mode == SC_NATIVE && !dump && !cmp) return S_OK;

	std::shared_ptr<ScMap> map;
	std::vector<BYTE> in;
	int bits;
	{
		std::lock_guard<std::mutex> g(m_lock);
		map = m_map;
		in = m_input;
		bits = m_fmt.bits;
		m_lastInterimSize = n;
	}
	std::vector<BYTE> native;
	if (dump || cmp) native.assign(pBuffer, pBuffer + n);   // штатный interim — до перезаписи

	const bool canRender = map && map->Valid() && bits == 8
		&& (long long)in.size() >= (long long)map->pitch * (map->beams - 1) + map->points
		&& n >= (LONG)map->width * map->height;

	bool rendered = false;
	if (mode != SC_NATIVE && canRender)
	{
		long long t0 = ScNowUs();
		Render(in, *map, pBuffer, n, mode);
		NoteRenderTime(ScNowUs() - t0, *map, mode);
		m_framesRendered++;
		rendered = true;
	}
	else if (mode != SC_NATIVE)
		m_sizeMismatch++;

	if (cmp)   // C:\rx: левая панель — штатный interim до перезаписи, правая — тот же кадр интерполятором ScInterp
		CompareCapture(native.data(), n, SC_SRC_INTERIM, mode, rendered ? pBuffer : nullptr);

	return S_OK;
}

bool ScInterpCallback::CompareDue()
{
	LARGE_INTEGER c, fq;
	QueryPerformanceCounter(&c);
	QueryPerformanceFrequency(&fq);
	long long us = (c.QuadPart / fq.QuadPart) * 1000000LL + (c.QuadPart % fq.QuadPart) * 1000000LL / fq.QuadPart;
	if (us - m_cmpLastUs < 33333) return false;
	m_cmpLastUs = us;
	return true;
}

bool ScInterpCallback::GetCompareFrame(ScCompareFrame& out, long lastSeq)
{
	std::lock_guard<std::mutex> g(m_cmpLock);
	if (m_cmp.seq == lastSeq || m_cmp.native.empty()) return false;
	out = m_cmp;
	return true;
}

void ScInterpCallback::RenderK(const std::vector<BYTE>& in, const ScMap& m, PBYTE interim, LONG size, ScKernel kern)
{
	const int stride = (int)(size / m.height);           // строка interim может быть выровнена
	std::vector<float> col(m.beams);                       // значения всех строк (лучей) на текущей глубине
	if (kern < 0 || kern >= SC_K_COUNT) kern = SC_K_BILINEAR;
	const int K = ScMap::KN[kern];
	const int* idx = m.kidx[kern].data();
	const float* w = m.kw[kern].data();
	const bool aa = m.axialAA && (int)m.aCnt.size() == m.height;

	for (int y = 0; y < m.height; y++)
	{
		float vv = m.v[y];
		int yy = m.flipY ? (m.height - 1 - y) : y;
		BYTE* row = interim + (size_t)yy * stride;
		if (vv < 0)
		{
			if (m.fillOutside) memset(row, 0, m.width);       // fit=1: вне изображения — чёрный
			continue;
		}
		if (aa && m.aCnt[y] > 0)                            // вдоль строки — треугольное усреднение (сжатие)
		{
			const int* ai = m.aIdx.data() + m.aOff[y];
			const float* aw = m.aW.data() + m.aOff[y];
			const int n = m.aCnt[y];
			for (int j = 0; j < m.beams; j++)
			{
				const BYTE* L = in.data() + (size_t)j * m.pitch;
				float acc = 0;
				for (int i = 0; i < n; i++) acc += aw[i] * L[ai[i]];
				col[j] = acc;
			}
		}
		else
		{
			int i0 = (std::min)((int)vv, m.points - 2);
			float t = vv - (float)i0;
			for (int j = 0; j < m.beams; j++)                  // вдоль строки — линейно (как раньше)
			{
				const BYTE* L = in.data() + (size_t)j * m.pitch;
				col[j] = L[i0] + t * (float)(L[i0 + 1] - L[i0]);
			}
		}
		for (int x = 0; x < m.width; x++)
		{
			if (m.u[x] < 0) { if (m.fillOutside) row[x] = 0; continue; }
			const int* ix = idx + x * K;
			const float* wx = w + x * K;
			float acc = 0;
			for (int k = 0; k < K; k++) acc += wx[k] * col[ix[k]];
			int q = (int)std::lround(acc);
			row[x] = (BYTE)(std::min)((std::max)(q, 0), 255);
		}
	}
}

static void WriteBin(const std::wstring& path, const void* p, size_t n)
{
	FILE* f = NULL;
	if (_wfopen_s(&f, path.c_str(), L"wb") == 0 && f) { fwrite(p, 1, n, f); fclose(f); }
}

// C:\rx: один кадр серии F8. fr — копии input и штатного interim из ОДНОГО вызова InInterimBufferCB (один кадр).
// Наши F6 и F7 считаются из ЭТОГО ЖЕ input. Экран не трогается.
// Файлы (совместимы с sc_dump_analyze.py, номер кадра в серии = номер дампа): dump_KK_input.bin, _interim_native.bin,
// _interim_bilinear.bin (F6), _interim_lanczos3.bin (F7), _interim_ours.bin (= Ланцош, для сравнения зерна в скрипте),
// _map_u.f32, _map_v.f32, _meta.txt
bool ScInterpCallback::WriteDumpFrame(const std::wstring& base, const ScDumpFrame& fr, int k, long long t0, std::wstring* note,
	const std::string& uiMeta, double fps)
{
	const std::shared_ptr<ScMap>& m = fr.map;
	const ScFormat& f = fr.f;
	const LONG size = (LONG)fr.native.size();
	const int outW = (m && m->Valid()) ? m->width : f.outW;
	const int outH = (m && m->Valid()) ? m->height : f.outH;
	const long stride = outH > 0 ? (long)(size / outH) : 0;

	// пиксели вне карты остаются штатными (как было бы на экране); при fit=1 — 0
	// C:\rx 25.11: все четыре ядра из одного и того же input + время каждого (render_ms_*)
	std::vector<BYTE> out[SC_K_COUNT];
	double ms[SC_K_COUNT] = { 0, 0, 0, 0 };
	if (!m || !m->Valid()) *note = L"карта не построена";
	else if (f.bits != 8) *note = L"input не 8 бит";
	else if ((long long)fr.in.size() < (long long)m->pitch * (m->beams - 1) + m->points) *note = L"input короче beams*pitch";
	else if (size < (LONG)m->width * m->height) *note = L"interim меньше карты";
	else
	{
		for (int k = 0; k < SC_K_COUNT; k++)
		{
			out[k] = fr.native;
			long long t1 = ScNowUs();
			RenderK(fr.in, *m, out[k].data(), size, (ScKernel)k);
			ms[k] = (ScNowUs() - t1) / 1000.0;
		}
	}
	const bool have = !out[0].empty();

	WriteBin(base + L"input.bin", fr.in.data(), fr.in.size());
	WriteBin(base + L"interim_native.bin", fr.native.data(), fr.native.size());
	if (!fr.fa.empty()) WriteBin(base + L"fa.bin", fr.fa.data(), fr.fa.size());   // ArtUs Studio шаг 2: выход FA (сетка лучей, как input.bin)
	if (have)
	{
		for (int k = 0; k < SC_K_COUNT; k++)
		{
			std::string id = ScKernelId((ScKernel)k);
			WriteBin(base + L"interim_" + std::wstring(id.begin(), id.end()) + L".bin", out[k].data(), out[k].size());
		}
		WriteBin(base + L"interim_ours.bin", out[SC_K_LANCZOS3].data(), out[SC_K_LANCZOS3].size());   // совместимость = lanczos3
	}
	if (m && m->Valid())
	{
		WriteBin(base + L"map_u.f32", m->u.data(), m->u.size() * sizeof(float));
		WriteBin(base + L"map_v.f32", m->v.data(), m->v.size() * sizeof(float));
	}
	FILE* t = NULL;
	if (_wfopen_s(&t, (base + L"meta.txt").c_str(), L"w") == 0 && t)
	{
		fprintf(t, "source=InInterimBufferCB\nseries_frame=%d\ninput_frame_no=%ld\ninterim_call_no=%ld\n", k, fr.inputNo, fr.interimNo);
		fprintf(t, "time_us=%lld\ntime_from_series_start_us=%lld\n", fr.tUs, fr.tUs - t0);
		fprintf(t, "local_time=%04d-%02d-%02d %02d:%02d:%02d.%03d\n", fr.st.wYear, fr.st.wMonth, fr.st.wDay,
			fr.st.wHour, fr.st.wMinute, fr.st.wSecond, fr.st.wMilliseconds);
		fprintf(t, "mode=%d\ninput_size=%zu\ninterim_size=%ld\n", (int)fr.live, fr.in.size(), (long)size);
		fprintf(t, "beams=%d\npoints=%d\npitch=%d\nbits=%d\npoint_time=%lu\n", f.beams, f.points, f.pitch, f.bits, (unsigned long)f.pointTime);
		fprintf(t, "rcSource=%ld,%ld,%ld,%ld\nrcTarget=%ld,%ld,%ld,%ld\n", f.rcSource.left, f.rcSource.top, f.rcSource.right, f.rcSource.bottom,
			f.rcTarget.left, f.rcTarget.top, f.rcTarget.right, f.rcTarget.bottom);
		fprintf(t, "out_w=%d\nout_h=%d\nstride=%ld\nout_bits=%d\nout_size_source=%d\n", outW, outH, stride, f.outBits, f.outSrc);
		if (m) fprintf(t, "map_w=%d\nmap_h=%d\nflip_y=%d\n", m->width, m->height, m->flipY ? 1 : 0);
		fprintf(t, "ours_file=lanczos3\nhave_ours=%d\n", have ? 1 : 0);
		// C:\rx 25.11 (TASK_scinterp_layout_kernels.md п.1.5, 4.3)
		fprintf(t, "kernel_live=%s\n", fr.live == SC_NATIVE ? "native" : fr.live == SC_OWN_BILINEAR ? "bilinear" : ScKernelId(fr.kernel));
		fprintf(t, "kernel_f7=%s\n", ScKernelId(fr.kernel));
		fprintf(t, "axial_aa=%d\naxial_aa_rows=%d\n", (m && m->axialAA) ? 1 : 0, m ? m->axialAArows : 0);
		fprintf(t, "layout_mode=%s\nscale_px_per_mm=%.4f\n", !m ? "none" : m->layoutMode == 1 ? "fit" : m->layoutMode == 2 ? "affine" : "sdk",
			m ? m->scalePxPerMm : 0.0);
		fprintf(t, "interim_w=%d\ninterim_h=%d\n", outW, outH);
		fprintf(t, "weight_sum_max_err=%.3g\n", m ? m->maxWeightSumErr : 0.0);
		for (int k = 0; k < SC_K_COUNT; k++) fprintf(t, "render_ms_%s=%.3f\n", ScKernelId((ScKernel)k), ms[k]);
		// C:\rx: метки UI (line_density_value, line_density_text, depth_mm) и fps по длительности серии
		if (!fr.faMeta.empty()) fputs(fr.faMeta.c_str(), t); else fputs("fa_on=0\n", t);   // ArtUs Studio шаг 2
		if (!uiMeta.empty()) fputs(uiMeta.c_str(), t);
		else fputs("line_density_value=\nline_density_text=\ndepth_mm=\n", t);
		fprintf(t, "fps_measured=%.1f\n", fps);
		fclose(t);
	}
	return have;
}

// C:\rx: запись серии F8 в sc_dumps\series_NNN\ (отдельный поток) + series.txt со сводкой по кадрам
void ScInterpCallback::WriteSeries(int seriesIdx, std::vector<ScDumpFrame> frames, std::string uiMeta, ScSeriesInfo* info)
{
	CreateDirectoryW(m_dumpDir.c_str(), NULL);
	wchar_t sub[64];
	swprintf_s(sub, L"\\series_%03d", seriesIdx);
	std::wstring dir = m_dumpDir + sub;
	CreateDirectoryW(dir.c_str(), NULL);

	const long long t0 = frames.empty() ? 0 : frames[0].tUs;
	// кадр/с по длительности серии — та же формула, что в строке лога «F8 серия … записана»
	const long long span = frames.size() > 1 ? frames.back().tUs - t0 : 0;
	const double fps = span > 0 ? (frames.size() - 1) * 1e6 / span : 0.0;
	int withOurs = 0, gaps = 0;
	std::wstring firstNote;
	FILE* s = NULL;
	_wfopen_s(&s, (dir + L"\\series.txt").c_str(), L"w");
	if (s) fprintf(s, "frames=%zu\nsource=InInterimBufferCB\n# k input_frame_no interim_call_no time_from_start_us dt_us have_ours\n", frames.size());
	for (size_t k = 0; k < frames.size(); k++)
	{
		wchar_t pre[32];
		swprintf_s(pre, L"\\dump_%03d_", (int)k);
		std::wstring note;
		bool ours = WriteDumpFrame(dir + pre, frames[k], (int)k, t0, &note, uiMeta, fps);
		withOurs += ours ? 1 : 0;
		if (!ours && firstNote.empty()) firstNote = note;
		long long dt = k ? frames[k].tUs - frames[k - 1].tUs : 0;
		if (k && frames[k].interimNo != frames[k - 1].interimNo + 1) gaps++;
		if (s) fprintf(s, "%zu %ld %ld %lld %lld %d\n", k, frames[k].inputNo, frames[k].interimNo, frames[k].tUs - t0, dt, ours ? 1 : 0);
	}
	if (s) { fprintf(s, "gaps_in_interim_calls=%d\n", gaps); fclose(s); }

	ScLog(L"F8 серия %03d записана: %s; кадров %zu, с F6/F7 %d%s%s; пропусков между вызовами %d; длительность %.1f мс (%.1f кадр/с)",
		seriesIdx, dir.c_str(), frames.size(), withOurs, firstNote.empty() ? L"" : L" — причина: ", firstNote.c_str(), gaps,
		span / 1000.0, fps);
	if (info) { info->idx = seriesIdx; info->frames = (int)frames.size(); info->withOurs = withOurs; info->gaps = gaps; info->fps = fps; info->dir = dir; }
}

// --- построение карты (UI-поток) ---------------------------------------------------------------

static double IniDouble(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, double def)
{
	wchar_t buf[64];
	GetPrivateProfileStringW(sec, key, L"", buf, 64, ini.c_str());
	return buf[0] ? _wtof(buf) : def;
}

std::shared_ptr<ScMap> BuildScMap(IUsgImageProperties* ip, IUsgScanLineProperties2* slp,
                                  const ScFormat& fmt, const std::wstring& ini, std::wstring* log, int forceFit)
{
	std::wstringstream L;
	auto m = std::make_shared<ScMap>();
	m->width = fmt.outW; m->height = fmt.outH;
	m->beams = fmt.beams; m->points = fmt.points; m->pitch = fmt.pitch;
	m->flipY = GetPrivateProfileIntW(L"map", L"flip_y", 0, ini.c_str()) != 0;
	if (m->width <= 0 || m->height <= 0 || m->beams < 2 || m->points < 2)
	{
		L << L"карта: формат ещё не известен (w=" << m->width << L" h=" << m->height << L" beams=" << m->beams << L" points=" << m->points << L")";
		if (log) *log = L.str();
		return nullptr;
	}
	m->u.assign(m->width, -1.0f);
	m->v.assign(m->height, -1.0f);

	if (GetPrivateProfileIntW(L"map", L"override_affine", 0, ini.c_str()))
	{
		// карта, подобранная по дампу (sc_dump_analyze.py): u = ux_a*x + ux_b, v = vy_a*y + vy_b
		double ua = IniDouble(ini, L"map", L"ux_a", 0), ub = IniDouble(ini, L"map", L"ux_b", 0);
		double va = IniDouble(ini, L"map", L"vy_a", 0), vb = IniDouble(ini, L"map", L"vy_b", 0);
		for (int x = 0; x < m->width; x++) { double u = ua * x + ub; if (u >= -0.5 && u <= m->beams - 0.5) m->u[x] = (float)(std::min)((std::max)(u, 0.0), m->beams - 1.0); }
		for (int y = 0; y < m->height; y++) { double v = va * y + vb; if (v >= 0 && v <= m->points - 1) m->v[y] = (float)v; }
		L << L"карта из ini (affine): ux " << ua << L"," << ub << L" vy " << va << L"," << vb;
	}
	else if (ip && slp)
	{
		LONG l0 = 0, l1 = -1;
		slp->GetScanLinesRange(&l0, &l1);
		int nl = (std::min)((int)(l1 - l0 + 1), m->beams);
		if (nl < 2)
		{
			L << L"карта: GetScanLinesRange вернул " << l0 << L".." << l1 << L" — нужна аффинная карта из ini";
			if (log) *log = L.str();
			return nullptr;
		}
		if (nl != m->beams)
			L << L"ВНИМАНИЕ: строк в геометрии " << (l1 - l0 + 1) << L", во входе " << m->beams << L". ";
		std::vector<float> lx(nl), ldx(nl);
		// 21.12 compound: lines of the subframe with the smallest angle (0 deg if it is in the set); before 21.12 always subframe 0
		// (in B Compound 10 deg / 3 it is -10 deg - steered lines, the "fit" layout was refused)
		int sf = 0;
		if (fmt.scan2D && fmt.subAngleRad.size() > 1)
			for (int s = 1; s < (int)fmt.subAngleRad.size(); s++) if (std::fabs(fmt.subAngleRad[s]) < std::fabs(fmt.subAngleRad[sf])) sf = s;
		for (int i = 0; i < nl; i++)
		{
			FLOAT x1 = 0, y1 = 0, x2 = 0, y2 = 0;
			HRESULT hc = slp->GetCoordinates4(l0 + i, sf, &x1, &y1, &x2, &y2, 0.0f, 0.01f);   // метры
			if (FAILED(hc) && sf != 0) { sf = 0; i = -1; continue; }                          // subframe index not accepted -> 0, anew
			lx[i] = x1;
			ldx[i] = x2 - x1;                                                 // наклон луча (для проверки «линейный»)
		}
		if (fmt.scan2D)
			L << L"2D format (" << (fmt.compound ? L"Compound" : L"Steering / Virtual Convex") << L", subframes " << fmt.subFrames
			  << L"): line geometry of subframe " << sf << L" (" << (sf < (int)fmt.subAngleRad.size() ? fmt.subAngleRad[sf] * 57.29577951308232 : 0.0) << L" deg). ";
		bool inc = nl > 1 && lx[nl - 1] > lx[0];

		// ряд y -> глубина: dz, d0 — общие для обеих раскладок
		double dz = IniDouble(ini, L"map", L"dz_m", 0);
		if (dz <= 0) dz = fmt.pointTime * 1e-9 * 1540.0 / 2.0;   // ПРЕДПОЛОЖЕНИЕ: PointTime в нс; проверить по дампу
		double d0 = IniDouble(ini, L"map", L"d0_m", 0);
		// ACI-цепочка (11.12): координаты строк и d0 — для карты растра reference (ScDisplay BuildAciMap)
		m->lineXmm.resize(nl);
		for (int i = 0; i < nl; i++) m->lineXmm[i] = lx[i] * 1000.0f;
		m->d0Mm = d0 * 1000.0;

		// C:\rx 25.11: раскладка «по габариту» (TASK_scinterp_layout_kernels.md п.2), [map] fit=1
		const bool wantFit = forceFit >= 0 ? forceFit != 0 : GetPrivateProfileIntW(L"map", L"fit", 0, ini.c_str()) != 0;
		bool linear = true;
		// 21.12: compound without a 0 deg subframe - parallel steered lines of a linear probe: start points on the array, layout by them
		const bool steerOk = fmt.compound;
		for (int i = 0; i < nl; i++) if (std::fabs(ldx[i] - ldx[0]) > 1e-5f || (!steerOk && std::fabs(ldx[i]) > 1e-4f)) { linear = false; break; }
		if (wantFit && !linear)
		{
			m->layoutNote = L"раскладка по габариту: только линейные датчики, оставлено SDK";
			L << m->layoutNote << L" (наклон лучей dx: " << ldx[0] * 1000 << L".." << ldx[nl - 1] * 1000 << L" мм на 10 мм). ";
		}
		if (wantFit && linear && dz > 0)
		{
			const double pitchM = std::fabs(lx[nl - 1] - lx[0]) / (nl - 1);          // шаг лучей, м
			const double Wmm = (std::fabs(lx[nl - 1] - lx[0]) + pitchM) * 1000.0;
			const double Hmm = ((m->points - 1) * dz + d0) * 1000.0;
			const double s = (std::min)(m->width / Wmm, m->height / Hmm);           // пикс/мм
			const double imgW = Wmm * s, x0 = (m->width - imgW) / 2.0;              // по центру по горизонтали
			const double pitchMm = pitchM * 1000.0, dzMm = dz * 1000.0;
			for (int x = 0; x < m->width; x++)
			{
				double xmm = (x + 0.5 - x0) / s;                                     // от левого края изображения
				double uu = xmm / pitchMm - 0.5;                                     // луч 0 — в центре первого шага
				if (uu < -0.5 || uu > m->beams - 0.5) continue;
				uu = (std::min)((std::max)(uu, 0.0), m->beams - 1.0);
				if (!inc) uu = (m->beams - 1.0) - uu;                                // меньшая координата x — слева
				m->u[x] = (float)uu;
			}
			for (int y = 0; y < m->height; y++)
			{
				double v = (y / s) / dzMm;                                            // ряд 0 = глубина d0
				if (v >= 0 && v <= m->points - 1) m->v[y] = (float)v;
			}
			m->layoutMode = 1;
			m->scalePxPerMm = s;
			m->beamPitchMm = pitchMm; m->dzMm = dzMm;
			m->fillOutside = true;
			wchar_t nb[96]; swprintf_s(nb, L"Раскладка: по габариту, s = %.1f пикс/мм", s);
			m->layoutNote = nb;
			L << L"карта по габариту: ширина изображения " << Wmm << L" мм (лучей " << nl << L", шаг " << pitchMm
			  << L" мм), высота " << Hmm << L" мм (dz " << dzMm << L" мм, d0 " << d0 * 1000 << L" мм), s = " << s
			  << L" пикс/мм, изображение " << imgW << L"x" << (std::min)(Hmm * s, (double)m->height) << L" пикс, x0 = " << x0;
		}
		else
		{
		// столбец x -> дробный номер строки (линейный датчик: зависит только от x)
		float ym = (float)m->height / 2;
		for (int x = 0; x < m->width; x++)
		{
			FLOAT xu, yu;
			ip->PixelsToUnits((FLOAT)x, ym, &xu, &yu, PIXELS_ORIGIN_OUTPUTRECT);
			float half = std::fabs(lx[1] - lx[0]) / 2;
			float lo = inc ? lx[0] : lx[nl - 1], hi = inc ? lx[nl - 1] : lx[0];
			if (xu < lo - half || xu > hi + half) continue;
			// поиск отрезка
			int a = 0;
			while (a < nl - 2 && (inc ? xu > lx[a + 1] : xu < lx[a + 1])) a++;
			float f = (xu - lx[a]) / (lx[a + 1] - lx[a]);
			m->u[x] = (std::min)((std::max)((float)a + f, 0.0f), (float)(m->beams - 1));
		}
		// ряд y -> дробный номер точки (глубина зависит только от y)
		float xc = (float)m->width / 2;
		for (int y = 0; y < m->height; y++)
		{
			FLOAT xu, yu, d = 0;
			ip->PixelsToUnits(xc, (FLOAT)y, &xu, &yu, PIXELS_ORIGIN_OUTPUTRECT);
			slp->GetPointDepth(xu, yu, &d);                                    // метры
			double v = (d - d0) / dz;
			if (v >= 0 && v <= m->points - 1) m->v[y] = (float)v;
		}
		// масштаб SDK по центру кадра (для строки статуса и meta)
		{
			FLOAT xa, ya, xb, yb;
			ip->PixelsToUnits(xc, (float)m->height / 2, &xa, &ya, PIXELS_ORIGIN_OUTPUTRECT);
			ip->PixelsToUnits(xc + 100.0f, (float)m->height / 2, &xb, &yb, PIXELS_ORIGIN_OUTPUTRECT);
			double dmm = std::fabs(xb - xa) * 1000.0;
			m->scalePxPerMm = dmm > 0 ? 100.0 / dmm : 0;
			m->beamPitchMm = std::fabs(lx[1] - lx[0]) * 1000.0; m->dzMm = dz * 1000.0;
		}
		m->layoutMode = 0;
		if (m->layoutNote.empty())
		{
			wchar_t nb[96]; swprintf_s(nb, L"Раскладка: SDK, s = %.1f пикс/мм", m->scalePxPerMm);
			m->layoutNote = nb;
		}
		L << L"карта из геометрии SDK: строк " << nl << L" (x " << lx[0] * 1000 << L".." << lx[nl - 1] * 1000
		  << L" мм), dz " << dz * 1000 << L" мм/точка, d0 " << d0 * 1000 << L" мм, s = " << m->scalePxPerMm << L" пикс/мм";
		}   // else (SDK)
	}
	if (m->layoutMode == 0 && GetPrivateProfileIntW(L"map", L"override_affine", 0, ini.c_str()))
		m->layoutMode = 2, m->layoutNote = L"Раскладка: аффинная из ini";
	m->axialAA = GetPrivateProfileIntW(L"kernel", L"axial_aa", 0, ini.c_str()) != 0;   // [kernel] axial_aa (нет ключа — 0, как раньше)
	m->BuildKernels();
	{
		wchar_t kb[160];
		swprintf_s(kb, L" | вдоль луча: axial_aa=%d, рядов с усреднением %d; max |сумма весов−1| = %.2g",
			(int)m->axialAA, m->axialAArows, m->maxWeightSumErr);
		L << kb;
	}
	int cu = 0, cv = 0;
	for (float u : m->u) cu += (u >= 0);
	for (float v : m->v) cv += (v >= 0);
	L << L" | столбцов в изображении " << cu << L"/" << m->width << L", рядов " << cv << L"/" << m->height;
	if (log) *log = L.str();
	return m;
}
