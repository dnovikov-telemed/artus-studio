// AciSimd.h - TASK_artus_studio_speed2.md (24.12.2026), item 1: AVX2 kernels of the ACI chain (Hilbert FIR, P and its axial mean,
// row pass of the compound rules, pyramid passes, LCC, level, gray). The kernels are in AciSimdAvx2.cpp, built with /arch:AVX2;
// they are called only when AciSimdAvx2On() (CPU with AVX2 and OS support of the YMM state, checked once in AciSimd.cpp), else the
// SSE2 code (the code before this task) runs. Every kernel gives the same floats bit for bit as the SSE2 / scalar code it replaces
// (same operations per element in the same order, no FMA: #pragma fp_contract(off), /fp:precise), except L20Off (the level of
// AciChain::LevelRows: log10 by the series of Db20Sqrt instead of std::log10, |dL| <= 0.0001 dB).
// This header has no STL (it is included by the /arch:AVX2 file: no template / inline code of it may reach the SSE2 files).
#pragma once
#include <cstdint>
#include <cstddef>

extern int g_aciAvx2;                 // 1: the AVX2 kernels are used (read on every call)
inline bool AciSimdAvx2On() { return g_aciAvx2 != 0; }
bool AciSimdCpuAvx2();                // the CPU (and OS) can run AVX2
void AciSimdForce(int level);         // -1 auto (by the CPU, default), 0 SSE2, 1 AVX2 if the CPU has it (ini [aci] simd, tests)
const wchar_t* AciSimdName();         // "AVX2" / "SSE2"

// Tracking (AciCompound::CalcMc): one subframe moved onto one output row, float (|dL| <= 0.02 dB vs the double code).
// The source coordinates are linear in j: ci(j) = ciI + ci0 + ci1 j, cj(j) = cjI + cj0 + cj1 j (integer part apart: the fraction of
// the interpolation keeps ~1e-6 sample; clamped to the subframe);
// [ja, jb] - the beams the double code takes (ok), found by the caller with the double formulas; outside: ph = c = dh = 0, v = 0.
struct McShiftK
{
	int ciI = 0, cjI = 0;
	float ci0 = 0, ci1 = 0, cj0 = 0, cj1 = 0;
	int ja = 0, jb = -1, S = 0, B = 0;
	bool zero = false;                  // 0 deg subframe: edge ramps of the moving edge; else the steered edge weights
	float dx0 = 0, dx1 = 0;             // 0 deg: Dx(j) = dx0 + dx1 j, mm
	float dz = 0, step0 = 0, xw0 = 0;   // 0 deg: depth step, beam step, (B - 1) step0
	float skAbsCl = 0, dzcr = 0;        // steered: |sk| cl, dz cr
	bool ruleMean = false, levOn = false;
	float act = 0, lev = 1;
	float edgeGrow = 0.5f, rampMc = 3.0f, wmin = 0.3f, rampMm = 1.28f, rampHole = 3.0f;
	const float* P = nullptr;           // the subframe [S][B]
};

namespace AciAvx2
{
	void McShiftRow(const McShiftK& k, float* ph, float* c, uint8_t* v, float* dh);
	// ---- compound rules row pass (AciCompound.cpp SseWarpFast ... SseInc8, the L20 lambda) ----
	void WarpFast(float* w, const float* A, const float* Bq, const float* e, int a, int b, float frf, float gi, float fi, float lev);
	void Edge(float* e, float* vv, const float* uf, int a, int b, float sf, float hif, float lat, float ed, float wmin);
	void Center(float* w, const float* m, const float* p0, int a, int b);
	void U(float* ur, const float* lv, int a, int b, float pivot, float uk, float ox, float xmin);
	void Base(float* num, float* den, const float* e, const float* ak, int a, int b);
	void Axpy(float* s, const float* a, float w, int n);             // s += w a
	void Div(float* o, const float* a, const float* b, int n);       // o = a / b
	void Inc8(uint8_t* n, int a, int b);                             // n[a..b]++
	void L20(const float* p, float* o, int n, float fl);             // o = 20 lg(sqrt(max(p, 0)) + fl) (Db20Sqrt4 series)
	void Db10P1(const float* P, float* o, size_t n);                 // o = 10 lg(P + 1) (Db10_4 series)
	// horizontal taps of the lo grid: o[q] = sum_t tw[q T + t] sp[tj[q T + t]] (t ascending), times iv[q] if iv
	void HTaps(const float* sp, float* o, const int* tj, const float* tw, int nx, int T, const float* iv);
	// output: c[j] = (Da[a] (1 - t) + Da[b] t) (1 - ti) + (Db[a] (1 - t) + Db[b] t) ti, a = j0[j], b = min(a + 1, nx - 1), t = tj[j]
	void UpRow(float* c, const float* Da, const float* Db, const int* j0, const float* tj, float ti, int B, int nx);
	void Madd(float* o, const float* bs, const float* c, float k, int n);   // o = bs + c k
	// P = I^2 + Q^2 (I, Q + bias) of the interleaved layout (Q = I + 1, sampleStride 2, the device / PC Hilbert buffer), rows
	// r0..r1-1 of the output [So][B] (P0 - row r0); f > 1: mean of the f samples f r .. f r + f - 1 (acc += p, then acc * inv)
	void ToPInterleaved(const int16_t* I, ptrdiff_t beamStride, int B, int r0, int r1, int f, float bias, float inv, float* P0);
	// ---- pyramid (AciCompound.cpp Fuse, PyrReduceH / V, PyrExpandRow) ----
	void AxpyV(float* f, const float* w, const float* s, int n);     // f += w s
	void MulV(float* f, const float* m, int n);                      // f *= m
	void SelectPos(float* g, const float* w0, const float* a, const float* f, int n);   // g = w0 > 0 ? a : f
	void PyrReduceHRow(const float* r, float* hr, int w, int bw, const float* k5);     // one row of PyrReduceH
	void PyrExpandRowK(const float* s0, const float* s1, int w, int w2, bool odd, float* d);   // PyrExpandRow: rows t (s0) and t + 1 (s1)
	void Sub(float* l, const float* g, int n);                       // l = g - l
	void SqSum3(float* v, const float* la, const float* l, const float* lb, int n);   // v = la la + l l + lb lb
	void Box3(float* e, const float* v, int w);                      // e[x] = v[x-1] + v[x] + v[x+1], edges repeated (w >= 2)
	void FuseSum(float* sn, float* sd, float* sm, const float* l, const float* wr, const float* e, int n);   // e may be null, sm may be null
	void FuseRecon(float* f, const float* nm, const float* dn, const float* mm, int w, float fgS, float fgE, float fT2, float fTS, float fDP,
		float fDHI, float fDinv, float fSEL, bool useMx);
	// ---- AciChain (LCC, z pass, gray, level) ----
	void LccAccAdd(double* a, const float* s, int n);                // a += s
	void LccAccUpd(double* a, const float* si, const float* so, int n);   // a += (double)si - (double)so
	void LccAccOut(const double* a, float* d, int n, double inv);    // d = (float)(a inv)
	void LccCompressRow(float* x, const float* m, int n, float k, float knee, float kk, bool noKnee, float off, int mode, float k2, float knee2);
	void Scale(float* y, const float* x, float w, int n);            // y = w x
	void GrayRow(const float* yr, const int* xIdx, const float* xW, int taps, int nx, float base, float sc, uint8_t* orow);
	void L20Off(float* x, int n, float fl, float off);               // x = 20 lg(sqrt(x) + fl) + off (series: |dL| <= 0.0001 dB vs std::log10)
	// ---- 25.12 Noise reduction (TASK_artus_studio_noise.md, item 1), the same floats as the SSE2 code of AciChain.cpp ----
	void NrExp10(const float* x, float* p, int n);                   // p = 10^(x / 10) (2^y: rounding + Cephes polynomial)
	void NrSym(float* o, const float* a, const float* b, float w, int n);   // o = o + w (a + b)
	void NrRowX(const float* tp, float* o, const float* g, int r, int n);   // o[c] = g0 tp[c + r] + sum_t g[t] (tp[c + r - t] + tp[c + r + t])
	void NrApply(float* x, const float* ps, int n, float na);       // x = x + 10 lg max(1 - na / ps, 0.001) (Db10 series)
	// ---- AciHilbert ----
	// Q = sum_t g[t] (x[n - m] - x[n + m]), m = 2 t + 1, float as AciHilbert::Beam; I, Q interleaved (Q = I + 1, os = 2)
	void HilbertBeam(const int16_t* x, int S, int shift, int16_t* IQ, float* work, long long& sat, const float* g, int nz, int H);
}
