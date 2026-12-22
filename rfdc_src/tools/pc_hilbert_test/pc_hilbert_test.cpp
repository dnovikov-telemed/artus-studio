// pc_hilbert_test.cpp - PC Hilbert of point 3 (TASK_artus_studio_pc_hilbert.md, section 5), without the device:
//  1) frames of C:\rx\recordings\HILB1 19.35.27 (point 3, 16 bit, 30 frames) in the layout of the device buffer
//     (beam j at j * pitch, int16[0..1] time stamp, int16[2 + i] sample i) -> AciHilbert::Convert (4 threads, shift 3)
//     -> the point 4 layout -> AciChain::LevelL (the ACI chain level, floor 0.5);
//     dumps of frame 0 (I, Q int16 [R][L], L float [L][R]) for pc_hilbert_cmp.py (C++ = Python);
//  2) time of Convert per frame (High, 50 mm: 382 x 2595), 1 and 4 threads, 300 frames;
//  3) the point 4 frames (19.40.10) are not touched by the code (the program gives them to OnIqFrame as before): nothing to run here.
// Usage: pc_hilbert_test.exe <out dir>
#include "AciHilbert.h"
#include "AciChain.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <io.h>
#include <fcntl.h>

static FILE* g_rep = nullptr;
static void P(const wchar_t* f, ...) { va_list a; va_start(a, f); vwprintf(f, a); va_end(a); if (g_rep) { va_start(a, f); vfwprintf(g_rep, f, a); va_end(a); fflush(g_rep); } }

static bool ReadAll(const wchar_t* fn, std::vector<char>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn, L"rb") || !f) return false;
	fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); v.resize(n);
	const bool ok = fread(v.data(), 1, n, f) == (size_t)n; fclose(f); return ok;
}
static void WriteAll(const std::wstring& fn, const void* p, size_t n) { FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"wb") || !f) return; fwrite(p, 1, n, f); fclose(f); }

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\pc_hilbert";
	_wfopen_s(&g_rep, (out + L"\\pc_hilbert_test.txt").c_str(), L"w, ccs=UTF-8");
	const wchar_t* rec = L"C:\\rx\\recordings\\HILB1\\19.35.27_22-12-2026_L15-7H40-A5-4646.bin";
	std::vector<char> rd;
	if (!ReadAll(rec, rd)) { P(L"cannot open %s\n", rec); return 2; }
	struct Fr { std::vector<uint8_t> buf; };
	std::vector<Fr> frames;
	int L = 0, R = 0, pitch = 0;
	size_t off = 6;
	while (off + 52 <= rd.size())
	{
		const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
		const int fL = A[7], fR = A[8], bits = A[10], Pp = (std::max)(1, A[12]);
		if (bits != 16 || Pp != 1 || A[4] != 3) break;
		L = fL; R = fR; pitch = 2 * (L + 2) + 8;            // a pitch a little longer than the beam (as the device may give)
		off += 12 * (size_t)R;
		const uint32_t* ts = (const uint32_t*)(rd.data() + off); off += 4 * (size_t)R;
		const int16_t* x = (const int16_t*)(rd.data() + off); off += 2 * (size_t)L * R;
		if (off > rd.size()) break;
		Fr f; f.buf.assign((size_t)pitch * R, 0);
		for (int c = 0; c < R; c++)
		{
			int16_t* d = (int16_t*)(f.buf.data() + (size_t)c * pitch);
			memcpy(d, &ts[c], 4);
			memcpy(d + 2, x + (size_t)c * L, 2 * (size_t)L);
		}
		frames.push_back(std::move(f));
	}
	P(L"HILB1 19.35.27 point 3: %zu frames, %d samples x %d beams, source pitch %d bytes\n", frames.size(), L, R, pitch);
	if (frames.empty()) return 2;
	int fail = 0;
	// 1) frame 0 -> dumps
	{
		AciHilbert h; h.SetThreads(4);
		std::vector<uint8_t> iq; int dp = 0;
		const bool ok = h.Convert(frames[0].buf.data(), frames[0].buf.size(), R, L, pitch, 3, iq, dp);
		P(L"1) Convert frame 0: %s, dst pitch %d bytes, Q clipped %lld\n", ok ? L"ok" : L"FAILED", dp, h.Saturated());
		if (!ok) return 1;
		std::vector<int16_t> I((size_t)R * L), Q((size_t)R * L);
		bool tsOk = true;
		for (int c = 0; c < R; c++)
		{
			const int16_t* o = (const int16_t*)(iq.data() + (size_t)c * dp);
			const int16_t* s = (const int16_t*)(frames[0].buf.data() + (size_t)c * pitch);
			if (o[0] != s[0] || o[1] != s[1]) tsOk = false;
			for (int l = 0; l < L; l++) { I[(size_t)c * L + l] = o[2 + 2 * l]; Q[(size_t)c * L + l] = o[3 + 2 * l]; }
		}
		WriteAll(out + L"\\cpp_frame0_I.i16", I.data(), I.size() * 2);
		WriteAll(out + L"\\cpp_frame0_Q.i16", Q.data(), Q.size() * 2);
		AciChain ch; ch.SetThreads(4);
		AciInput in; in.I = (const int16_t*)iq.data() + 2; in.Q = (const int16_t*)iq.data() + 3; in.beamStride = dp / 2; in.sampleStride = 2;
		in.L = L; in.R = R; in.dzMm = 0.01925; in.dxMm = 0.1;
		AciParams p; std::vector<float> x;
		ch.LevelL(in, p, x);
		WriteAll(out + L"\\cpp_frame0_L.f32", x.data(), x.size() * 4);
		P(L"   dumps: cpp_frame0_I.i16, cpp_frame0_Q.i16 ([R][L] int16), cpp_frame0_L.f32 ([L][R], AciChain::LevelL, floor %.2f); time stamps copied: %s\n", p.c.levelFloor, tsOk ? L"yes" : L"NO");
		if (!tsOk) fail++;
	}
	// 2) time
	for (int thr : { 1, 2, 4 })
	{
		AciHilbert h; h.SetThreads(thr);
		std::vector<uint8_t> iq; int dp = 0;
		h.Convert(frames[0].buf.data(), frames[0].buf.size(), R, L, pitch, 3, iq, dp);     // warm-up (pool, buffers)
		double a, m; long long n; h.TakeTiming(2, a, m, n);
		std::vector<double> t;
		for (int k = 0; k < 300; k++)
		{
			const Fr& f = frames[k % frames.size()];
			h.Convert(f.buf.data(), f.buf.size(), R, L, pitch, 3, iq, dp);
			t.push_back(h.LastMs());
		}
		std::sort(t.begin(), t.end());
		h.TakeTiming(2, a, m, n);
		P(L"2) Convert, %d thread(s), 300 frames %d x %d: mean %.3f ms, median %.3f, 95 %% %.3f, max %.3f ms\n", thr, R, L, a, t[t.size() / 2], t[t.size() * 95 / 100], m);
		if (thr == 4 && a > 3.0) { P(L"   -> requirement <= 3 ms: FAILED\n"); fail++; }
		else if (thr == 4) P(L"   -> requirement <= 3 ms (4 threads, as ini [aci] threads): OK\n");
	}
	P(L"\nRESULT: %s\n", fail ? L"FAILED" : L"OK (C++ = Python: pc_hilbert_cmp.py)");
	if (g_rep) fclose(g_rep);
	return fail ? 1 : 0;
}
