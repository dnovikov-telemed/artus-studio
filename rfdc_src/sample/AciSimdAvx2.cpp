// AciSimdAvx2.cpp - AVX2 kernels, see AciSimd.h (TASK_artus_studio_speed2.md, 24.12.2026, item 1). Built with /arch:AVX2.
// Rules of this file: no STL and no inline functions of other headers (their COMDAT copies built with AVX2 could be picked by the
// linker for the SSE2 files); only static helpers and the AciAvx2 functions. Each kernel: the same float operations per element in
// the same order as the SSE2 / scalar code it replaces (comments name it); 8 elements per step, the scalar tails are that code;
// no FMA contraction (pragma below + /fp:precise) -> bit for bit (tools\speed2 cmp).
#include "AciSimd.h"
#include <immintrin.h>
#pragma fp_contract(off)

namespace
{
	inline __m256 Db20Sqrt8(__m256 p, __m256 fl)
	{	// = Db20Sqrt4 of AciCompound.cpp, 8 lanes
		const __m256 x = _mm256_add_ps(_mm256_sqrt_ps(p), fl);
		const __m256i b = _mm256_castps_si256(x);
		const __m256 e = _mm256_cvtepi32_ps(_mm256_sub_epi32(_mm256_srli_epi32(b, 23), _mm256_set1_epi32(127)));
		const __m256 m = _mm256_castsi256_ps(_mm256_or_si256(_mm256_and_si256(b, _mm256_set1_epi32(0x007FFFFF)), _mm256_set1_epi32(0x3F800000)));
		const __m256 one = _mm256_set1_ps(1.0f);
		const __m256 t = _mm256_div_ps(_mm256_sub_ps(m, one), _mm256_add_ps(m, one)), t2 = _mm256_mul_ps(t, t);
		__m256 pl = _mm256_add_ps(_mm256_set1_ps(0.4121985831111324f), _mm256_mul_ps(t2, _mm256_set1_ps(0.3205989f)));
		pl = _mm256_add_ps(_mm256_set1_ps(0.5770780163555854f), _mm256_mul_ps(t2, pl));
		pl = _mm256_add_ps(_mm256_set1_ps(0.9617966939259756f), _mm256_mul_ps(t2, pl));
		pl = _mm256_add_ps(_mm256_set1_ps(2.8853900817779268f), _mm256_mul_ps(t2, pl));
		return _mm256_mul_ps(_mm256_add_ps(e, _mm256_mul_ps(t, pl)), _mm256_set1_ps(6.020599913279624f));
	}
	inline __m256 Db10_8(__m256 x)
	{	// = Db10_4 of AciCompound.cpp, 8 lanes
		const __m256i b = _mm256_castps_si256(x);
		const __m256 e = _mm256_cvtepi32_ps(_mm256_sub_epi32(_mm256_srli_epi32(b, 23), _mm256_set1_epi32(127)));
		const __m256 m = _mm256_castsi256_ps(_mm256_or_si256(_mm256_and_si256(b, _mm256_set1_epi32(0x007FFFFF)), _mm256_set1_epi32(0x3F800000)));
		const __m256 one = _mm256_set1_ps(1.0f);
		const __m256 t = _mm256_div_ps(_mm256_sub_ps(m, one), _mm256_add_ps(m, one)), t2 = _mm256_mul_ps(t, t);
		__m256 pl = _mm256_add_ps(_mm256_set1_ps(0.4121985831111324f), _mm256_mul_ps(t2, _mm256_set1_ps(0.3205989f)));
		pl = _mm256_add_ps(_mm256_set1_ps(0.5770780163555854f), _mm256_mul_ps(t2, pl));
		pl = _mm256_add_ps(_mm256_set1_ps(0.9617966939259756f), _mm256_mul_ps(t2, pl));
		pl = _mm256_add_ps(_mm256_set1_ps(2.8853900817779268f), _mm256_mul_ps(t2, pl));
		return _mm256_mul_ps(_mm256_add_ps(e, _mm256_mul_ps(t, pl)), _mm256_set1_ps(3.010299956639812f));
	}
	// evens / odds of 16 consecutive floats lo (0..7), hi (8..15)
	inline __m256 Evens(__m256 lo, __m256 hi)
	{
		const __m256 t = _mm256_shuffle_ps(lo, hi, _MM_SHUFFLE(2, 0, 2, 0));
		return _mm256_castpd_ps(_mm256_permute4x64_pd(_mm256_castps_pd(t), _MM_SHUFFLE(3, 1, 2, 0)));
	}
	inline __m256 Odds(__m256 lo, __m256 hi)
	{
		const __m256 t = _mm256_shuffle_ps(lo, hi, _MM_SHUFFLE(3, 1, 3, 1));
		return _mm256_castpd_ps(_mm256_permute4x64_pd(_mm256_castps_pd(t), _MM_SHUFFLE(3, 1, 2, 0)));
	}
	inline int ClampI(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
	inline __m256i Lanes() { return _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7); }
	// I (low 16 bits) and Q (high 16 bits) of interleaved pairs -> P = (I + bias)^2 + (Q + bias)^2 as the scalar code
	inline __m256 PairP(__m256i x, __m256 vb)
	{
		const __m256 a = _mm256_add_ps(_mm256_cvtepi32_ps(_mm256_srai_epi32(_mm256_slli_epi32(x, 16), 16)), vb);
		const __m256 b = _mm256_add_ps(_mm256_cvtepi32_ps(_mm256_srai_epi32(x, 16)), vb);
		return _mm256_add_ps(_mm256_mul_ps(a, a), _mm256_mul_ps(b, b));
	}
}

namespace AciAvx2
{
// ---------------------------------------------------------------------------------------------------------------- Tracking shift
void McShiftRow(const McShiftK& k, float* ph, float* c, uint8_t* v, float* dh)
{
	const int B = k.B, S = k.S;
	const int ja = k.ja < 0 ? 0 : k.ja, jb = k.jb > B - 1 ? B - 1 : k.jb;
	for (int j = 0; j < B && j < ja; j++) { ph[j] = 0; c[j] = 0; v[j] = 0; dh[j] = 0; }
	for (int j = (jb + 1 > 0 ? jb + 1 : 0); j < B; j++) { ph[j] = 0; c[j] = 0; v[j] = 0; dh[j] = 0; }
	if (jb < ja) return;
	const __m256 z = _mm256_setzero_ps(), one = _mm256_set1_ps(1.0f);
	const __m256 Sm1 = _mm256_set1_ps((float)(S - 1)), Bm1 = _mm256_set1_ps((float)(B - 1));
	const __m256 ci0 = _mm256_set1_ps(k.ci0), ci1 = _mm256_set1_ps(k.ci1), cj0 = _mm256_set1_ps(k.cj0), cj1 = _mm256_set1_ps(k.cj1);
	const __m256i ciI = _mm256_set1_epi32(k.ciI), cjI = _mm256_set1_epi32(k.cjI);
	const __m256i iS2 = _mm256_set1_epi32(S - 2), iB2 = _mm256_set1_epi32(B - 2), iB = _mm256_set1_epi32(B);
	const __m256 act = _mm256_set1_ps(k.act), act1 = _mm256_set1_ps(1.0f - k.act), lev = _mm256_set1_ps(k.levOn ? k.lev : 1.0f);
	const __m256 rHole = _mm256_set1_ps(1.0f / k.rampHole), rMc = _mm256_set1_ps(1.0f / k.rampMc);
	const __m256 step = _mm256_set1_ps(k.step0), vdz = _mm256_set1_ps(k.dz), xw0 = _mm256_set1_ps(k.xw0);
	const __m256 dx0 = _mm256_set1_ps(k.dx0), dx1 = _mm256_set1_ps(k.dx1), rGrow = _mm256_set1_ps(1.0f / k.edgeGrow);
	const __m256 rampMc = _mm256_set1_ps(k.rampMc), skc = _mm256_set1_ps(k.skAbsCl), dzcr = _mm256_set1_ps(k.dzcr);
	const __m256 wmin = _mm256_set1_ps(k.wmin), rMm = _mm256_set1_ps(1.0f / k.rampMm);
	const __m256 lane = _mm256_setr_ps(0, 1, 2, 3, 4, 5, 6, 7);
	alignas(32) float tph[8], tc[8], tdh[8];
	for (int j = ja; j <= jb; j += 8)
	{
		const __m256 jj = _mm256_add_ps(_mm256_set1_ps((float)j), lane);
		const __m256 ui = _mm256_add_ps(ci0, _mm256_mul_ps(ci1, jj)), uj = _mm256_add_ps(cj0, _mm256_mul_ps(cj1, jj));   // fractions
		const __m256 fi = _mm256_floor_ps(ui), fj = _mm256_floor_ps(uj);
		const __m256i ri = _mm256_add_epi32(ciI, _mm256_cvtps_epi32(fi)), rj = _mm256_add_epi32(cjI, _mm256_cvtps_epi32(fj));
		const __m256 ci = _mm256_min_ps(Sm1, _mm256_max_ps(z, _mm256_add_ps(_mm256_cvtepi32_ps(ri), _mm256_sub_ps(ui, fi))));
		const __m256 cj = _mm256_min_ps(Bm1, _mm256_max_ps(z, _mm256_add_ps(_mm256_cvtepi32_ps(rj), _mm256_sub_ps(uj, fj))));
		__m256 E, Emc, din;
		if (k.zero)
		{
			E = one;
			const __m256 Dx = _mm256_add_ps(dx0, _mm256_mul_ps(dx1, jj));
			const __m256 xr = _mm256_mul_ps(cj, step);
			const __m256 gL = _mm256_min_ps(one, _mm256_max_ps(z, _mm256_mul_ps(Dx, rGrow)));
			const __m256 gR = _mm256_min_ps(one, _mm256_max_ps(z, _mm256_sub_ps(z, _mm256_mul_ps(Dx, rGrow))));
			const __m256 mL = _mm256_cmp_ps(gL, z, _CMP_GT_OQ), mR = _mm256_cmp_ps(gR, z, _CMP_GT_OQ);
			const __m256 dL = _mm256_mul_ps(rampMc, _mm256_blendv_ps(one, gL, mL)), dR = _mm256_mul_ps(rampMc, _mm256_blendv_ps(one, gR, mR));
			const __m256 eL = _mm256_blendv_ps(one, _mm256_min_ps(one, _mm256_max_ps(z, _mm256_div_ps(xr, dL))), mL);
			const __m256 eR = _mm256_blendv_ps(one, _mm256_min_ps(one, _mm256_max_ps(z, _mm256_div_ps(_mm256_sub_ps(xw0, xr), dR))), mR);
			Emc = _mm256_min_ps(eL, eR);
			din = _mm256_min_ps(_mm256_mul_ps(_mm256_min_ps(cj, _mm256_sub_ps(Bm1, cj)), step),
				_mm256_mul_ps(_mm256_min_ps(ci, _mm256_sub_ps(Sm1, ci)), vdz));
		}
		else
		{
			const __m256 Dl = _mm256_mul_ps(_mm256_min_ps(cj, _mm256_sub_ps(Bm1, cj)), skc);
			const __m256 bot = _mm256_mul_ps(_mm256_sub_ps(Sm1, ci), dzcr);
			E = k.ruleMean ? one : _mm256_min_ps(one, _mm256_max_ps(wmin, _mm256_mul_ps(_mm256_min_ps(Dl, bot), rMm)));
			Emc = _mm256_min_ps(one, _mm256_max_ps(z, _mm256_mul_ps(Dl, rMc)));
			din = _mm256_min_ps(Dl, _mm256_min_ps(bot, _mm256_mul_ps(ci, dzcr)));
		}
		// cell and fraction from the split coordinate: i0 = min(max(ri, 0), S - 2), a = clip(ri - i0 + frac, 0, 1)
		const __m256i i0 = _mm256_min_epi32(_mm256_max_epi32(ri, _mm256_setzero_si256()), iS2);
		const __m256i j0 = _mm256_min_epi32(_mm256_max_epi32(rj, _mm256_setzero_si256()), iB2);
		const __m256 a = _mm256_min_ps(one, _mm256_max_ps(z, _mm256_add_ps(_mm256_cvtepi32_ps(_mm256_sub_epi32(ri, i0)), _mm256_sub_ps(ui, fi))));
		const __m256 b = _mm256_min_ps(one, _mm256_max_ps(z, _mm256_add_ps(_mm256_cvtepi32_ps(_mm256_sub_epi32(rj, j0)), _mm256_sub_ps(uj, fj))));
		const __m256i ia = _mm256_add_epi32(_mm256_mullo_epi32(i0, iB), j0), ib = _mm256_add_epi32(ia, iB);
		const __m256 pa0 = _mm256_i32gather_ps(k.P, ia, 4), pa1 = _mm256_i32gather_ps(k.P + 1, ia, 4);
		const __m256 pb0 = _mm256_i32gather_ps(k.P, ib, 4), pb1 = _mm256_i32gather_ps(k.P + 1, ib, 4);
		const __m256 a1 = _mm256_sub_ps(one, a), b1 = _mm256_sub_ps(one, b);
		const __m256 top = _mm256_add_ps(_mm256_mul_ps(pa0, b1), _mm256_mul_ps(pa1, b));
		const __m256 btm = _mm256_add_ps(_mm256_mul_ps(pb0, b1), _mm256_mul_ps(pb1, b));
		const __m256 val = _mm256_mul_ps(_mm256_add_ps(_mm256_mul_ps(top, a1), _mm256_mul_ps(btm, a)), lev);
		const __m256 cc = _mm256_add_ps(_mm256_mul_ps(act1, E), _mm256_mul_ps(act, Emc));
		const __m256 hh = _mm256_min_ps(one, _mm256_max_ps(z, _mm256_mul_ps(din, rHole)));
		const int n = jb - j + 1;
		if (n >= 8)
		{
			_mm256_storeu_ps(ph + j, val); _mm256_storeu_ps(c + j, cc); _mm256_storeu_ps(dh + j, hh);
			for (int q = 0; q < 8; q++) v[j + q] = 1;
		}
		else
		{
			_mm256_store_ps(tph, val); _mm256_store_ps(tc, cc); _mm256_store_ps(tdh, hh);
			for (int q = 0; q < n; q++) { ph[j + q] = tph[q]; c[j + q] = tc[q]; dh[j + q] = tdh[q]; v[j + q] = 1; }
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------- compound rules
void WarpFast(float* w, const float* A, const float* Bq, const float* e, int a, int b, float frf, float gi, float fi, float lev)
{	// SseWarpFast
	int j = a;
	const __m256 vfr = _mm256_set1_ps(frf), one = _mm256_set1_ps(1.0f), vgi = _mm256_set1_ps(gi), vfi = _mm256_set1_ps(fi), vl = _mm256_set1_ps(lev);
	for (; j + 7 <= b; j += 8)
	{
		const __m256 fj = _mm256_add_ps(vfr, _mm256_loadu_ps(e + j)), gj = _mm256_sub_ps(one, fj);
		const __m256 t0 = _mm256_add_ps(_mm256_mul_ps(_mm256_loadu_ps(A + j), vgi), _mm256_mul_ps(_mm256_loadu_ps(Bq + j), vfi));
		const __m256 t1 = _mm256_add_ps(_mm256_mul_ps(_mm256_loadu_ps(A + j + 1), vgi), _mm256_mul_ps(_mm256_loadu_ps(Bq + j + 1), vfi));
		_mm256_storeu_ps(w + j, _mm256_mul_ps(_mm256_add_ps(_mm256_mul_ps(t0, gj), _mm256_mul_ps(t1, fj)), vl));
	}
	for (; j <= b; j++)
	{
		const float fj = frf + e[j], gj = 1.0f - fj;
		w[j] = ((A[j] * gi + Bq[j] * fi) * gj + (A[j + 1] * gi + Bq[j + 1] * fi) * fj) * lev;
	}
}

void Edge(float* e, float* vv, const float* uf, int a, int b, float sf, float hif, float lat, float ed, float wmin)
{	// SseEdge
	int j = a;
	const __m256 vs = _mm256_set1_ps(sf), vh = _mm256_set1_ps(hif), vl = _mm256_set1_ps(lat), ve = _mm256_set1_ps(ed), vw = _mm256_set1_ps(wmin), one = _mm256_set1_ps(1.0f);
	for (; j + 7 <= b; j += 8)
	{
		const __m256 cj = _mm256_add_ps(_mm256_loadu_ps(uf + j), vs);
		__m256 d = _mm256_mul_ps(_mm256_min_ps(cj, _mm256_sub_ps(vh, cj)), vl);
		d = _mm256_min_ps(ve, d);
		_mm256_storeu_ps(e + j, _mm256_min_ps(_mm256_max_ps(vw, d), one));
		_mm256_storeu_ps(vv + j, one);
	}
	for (; j <= b; j++)
	{
		const float cj = uf[j] + sf;
		float d = (cj < hif - cj ? cj : hif - cj) * lat;
		if (ed < d) d = ed;
		e[j] = d > 1.0f ? 1.0f : (d < wmin ? wmin : d);
		vv[j] = 1.0f;
	}
}

void Center(float* w, const float* m, const float* p0, int a, int b)
{	// SseCenter
	int j = a;
	const __m256 one = _mm256_set1_ps(1.0f);
	for (; j + 7 <= b; j += 8)
	{
		const __m256 mv = _mm256_loadu_ps(m + j);
		_mm256_storeu_ps(w + j, _mm256_add_ps(_mm256_mul_ps(_mm256_sub_ps(one, mv), _mm256_loadu_ps(w + j)), _mm256_mul_ps(mv, _mm256_loadu_ps(p0 + j))));
	}
	for (; j <= b; j++) w[j] = (1.0f - m[j]) * w[j] + m[j] * p0[j];
}

void U(float* ur, const float* lv, int a, int b, float pivot, float uk, float ox, float xmin)
{	// SseU
	int j = a;
	const __m256 vp = _mm256_set1_ps(pivot), vu = _mm256_set1_ps(uk), vo = _mm256_set1_ps(ox), vx = _mm256_set1_ps(xmin);
	for (; j + 7 <= b; j += 8) _mm256_storeu_ps(ur + j, _mm256_add_ps(vp, _mm256_mul_ps(vu, _mm256_max_ps(_mm256_add_ps(_mm256_loadu_ps(lv + j), vo), vx))));
	for (; j <= b; j++) { const float x = lv[j] + ox; ur[j] = pivot + uk * (x > xmin ? x : xmin); }
}

void Base(float* num, float* den, const float* e, const float* ak, int a, int b)
{	// SseBase
	int j = a;
	for (; j + 7 <= b; j += 8)
	{
		const __m256 ev = _mm256_loadu_ps(e + j);
		_mm256_storeu_ps(num + j, _mm256_add_ps(_mm256_loadu_ps(num + j), _mm256_mul_ps(ev, _mm256_loadu_ps(ak + j))));
		_mm256_storeu_ps(den + j, _mm256_add_ps(_mm256_loadu_ps(den + j), ev));
	}
	for (; j <= b; j++) { num[j] += e[j] * ak[j]; den[j] += e[j]; }
}

void Axpy(float* s, const float* a, float w, int n)
{	// SseAxpy, PyrReduceV, LoSum, ZPass: s = s + w a
	int j = 0;
	const __m256 vw = _mm256_set1_ps(w);
	for (; j + 8 <= n; j += 8) _mm256_storeu_ps(s + j, _mm256_add_ps(_mm256_loadu_ps(s + j), _mm256_mul_ps(vw, _mm256_loadu_ps(a + j))));
	for (; j < n; j++) s[j] += w * a[j];
}

void Div(float* o, const float* a, const float* b, int n)
{	// SseDiv
	int j = 0;
	for (; j + 8 <= n; j += 8) _mm256_storeu_ps(o + j, _mm256_div_ps(_mm256_loadu_ps(a + j), _mm256_loadu_ps(b + j)));
	for (; j < n; j++) o[j] = a[j] / b[j];
}

void Inc8(uint8_t* n, int a, int b)
{	// SseInc8
	int j = a;
	const __m256i one = _mm256_set1_epi8(1);
	for (; j + 31 <= b; j += 32) _mm256_storeu_si256((__m256i*)(n + j), _mm256_add_epi8(_mm256_loadu_si256((const __m256i*)(n + j)), one));
	for (; j <= b; j++) n[j]++;
}

void L20(const float* p, float* o, int n, float fl)
{	// the L20 lambdas of CalcRules / CalcMc: max(p, 0) -> Db20Sqrt; tail padded with zeros
	const __m256 vfl = _mm256_set1_ps(fl), z = _mm256_setzero_ps();
	int j = 0;
	for (; j + 8 <= n; j += 8) _mm256_storeu_ps(o + j, Db20Sqrt8(_mm256_max_ps(_mm256_loadu_ps(p + j), z), vfl));
	if (j < n)
	{
		float t8[8] = { 0, 0, 0, 0, 0, 0, 0, 0 }, o8[8];
		for (int q = 0; j + q < n; q++) t8[q] = p[j + q] > 0.0f ? p[j + q] : 0.0f;    // = (std::max)(0.0f, p): -0 and NaN -> 0
		_mm256_storeu_ps(o8, Db20Sqrt8(_mm256_loadu_ps(t8), vfl));
		for (int q = 0; j + q < n; q++) o[j + q] = o8[q];
	}
}

void Db10P1(const float* P, float* o, size_t n)
{	// Intake gate L: Db10_4(P + 1), tail padded with zeros (P + 1 of the pad = 1)
	const __m256 one = _mm256_set1_ps(1.0f);
	size_t k = 0;
	for (; k + 8 <= n; k += 8) _mm256_storeu_ps(o + k, Db10_8(_mm256_add_ps(_mm256_loadu_ps(P + k), one)));
	if (k < n)
	{
		float t8[8] = { 0, 0, 0, 0, 0, 0, 0, 0 }, o8[8];
		for (size_t q = 0; k + q < n; q++) t8[q] = P[k + q];
		_mm256_storeu_ps(o8, Db10_8(_mm256_add_ps(_mm256_loadu_ps(t8), one)));
		for (size_t q = 0; k + q < n; q++) o[k + q] = o8[q];
	}
}

void HTaps(const float* sp, float* o, const int* tj, const float* tw, int nx, int T, const float* iv)
{	// for q: v = 0; for t: v += tw[q T + t] sp[tj[q T + t]]; o[q] = iv ? v iv[q] : v
	int q = 0;
	const __m256i base = _mm256_mullo_epi32(Lanes(), _mm256_set1_epi32(T));
	for (; q + 8 <= nx; q += 8)
	{
		__m256 v = _mm256_setzero_ps();
		const __m256i bq = _mm256_add_epi32(base, _mm256_set1_epi32(q * T));
		for (int t = 0; t < T; t++)
		{
			const __m256i ix = _mm256_add_epi32(bq, _mm256_set1_epi32(t));
			const __m256 w = _mm256_i32gather_ps(tw, ix, 4);
			const __m256i jj = _mm256_i32gather_epi32(tj, ix, 4);
			v = _mm256_add_ps(v, _mm256_mul_ps(w, _mm256_i32gather_ps(sp, jj, 4)));
		}
		if (iv) v = _mm256_mul_ps(v, _mm256_loadu_ps(iv + q));
		_mm256_storeu_ps(o + q, v);
	}
	for (; q < nx; q++) { float v = 0; for (int t = 0; t < T; t++) v += tw[q * T + t] * sp[tj[q * T + t]]; o[q] = iv ? v * iv[q] : v; }
}

void UpRow(float* c, const float* Da, const float* Db, const int* j0, const float* tj, float ti, int B, int nx)
{	// output loop of CalcRules / CalcMc
	int j = 0;
	const __m256 one = _mm256_set1_ps(1.0f), vti = _mm256_set1_ps(ti), v1ti = _mm256_set1_ps(1 - ti);
	const __m256i last = _mm256_set1_epi32(nx - 1), i1 = _mm256_set1_epi32(1);
	for (; j + 8 <= B; j += 8)
	{
		const __m256i a = _mm256_loadu_si256((const __m256i*)(j0 + j)), b = _mm256_min_epi32(_mm256_add_epi32(a, i1), last);
		const __m256 t = _mm256_loadu_ps(tj + j), u = _mm256_sub_ps(one, t);
		const __m256 ra = _mm256_add_ps(_mm256_mul_ps(_mm256_i32gather_ps(Da, a, 4), u), _mm256_mul_ps(_mm256_i32gather_ps(Da, b, 4), t));
		const __m256 rb = _mm256_add_ps(_mm256_mul_ps(_mm256_i32gather_ps(Db, a, 4), u), _mm256_mul_ps(_mm256_i32gather_ps(Db, b, 4), t));
		_mm256_storeu_ps(c + j, _mm256_add_ps(_mm256_mul_ps(ra, v1ti), _mm256_mul_ps(rb, vti)));
	}
	for (; j < B; j++)
	{
		const int a = j0[j], b = (a + 1 < nx - 1 ? a + 1 : nx - 1); const float tj2 = tj[j];
		c[j] = (Da[a] * (1 - tj2) + Da[b] * tj2) * (1 - ti) + (Db[a] * (1 - tj2) + Db[b] * tj2) * ti;
	}
}

void Madd(float* o, const float* bs, const float* c, float k, int n)
{	// Lr = bs + c ku
	int j = 0;
	const __m256 vk = _mm256_set1_ps(k);
	for (; j + 8 <= n; j += 8) _mm256_storeu_ps(o + j, _mm256_add_ps(_mm256_loadu_ps(bs + j), _mm256_mul_ps(_mm256_loadu_ps(c + j), vk)));
	for (; j < n; j++) o[j] = bs[j] + c[j] * k;
}

void ToPInterleaved(const int16_t* I, ptrdiff_t beamStride, int B, int r0, int r1, int f, float bias, float inv, float* P0)
{	// ToP: sample l of beam c - I[c beamStride + 2 l], Q one int16 later; 8 beams by one 32-bit gather per sample (I | Q << 16)
	const __m256 vb = _mm256_set1_ps(bias), vinv = _mm256_set1_ps(inv);
	const int B8 = B & ~7;
	for (int rb = r0; rb < r1; rb += 32)
	{
		const int re = rb + 32 < r1 ? rb + 32 : r1;
		for (int c = 0; c < B8; c += 8)
		{
			const __m256i idx = _mm256_mullo_epi32(_mm256_add_epi32(Lanes(), _mm256_set1_epi32(c)), _mm256_set1_epi32((int)(beamStride * 2)));   // bytes
			for (int r = rb; r < re; r++)
			{
				float* o = P0 + (size_t)(r - r0) * B + c;
				if (f <= 1)
				{
					const char* base = (const char*)(I + (ptrdiff_t)r * 2);
					_mm256_storeu_ps(o, PairP(_mm256_i32gather_epi32((const int*)base, idx, 1), vb));
					continue;
				}
				__m256 acc = _mm256_setzero_ps();
				for (int t = 0; t < f; t++)
				{
					const char* base = (const char*)(I + (ptrdiff_t)(r * f + t) * 2);
					acc = _mm256_add_ps(acc, PairP(_mm256_i32gather_epi32((const int*)base, idx, 1), vb));
				}
				_mm256_storeu_ps(o, _mm256_mul_ps(acc, vinv));
			}
		}
		for (int c = B8; c < B; c++)
		{
			const int16_t* pi = I + c * beamStride; const int16_t* pq = pi + 1;
			for (int r = rb; r < re; r++)
			{
				if (f <= 1)
				{
					const float a = (float)pi[(ptrdiff_t)r * 2] + bias, b = (float)pq[(ptrdiff_t)r * 2] + bias;
					P0[(size_t)(r - r0) * B + c] = a * a + b * b;
					continue;
				}
				float acc = 0.0f;
				for (int t = 0; t < f; t++)
				{
					const ptrdiff_t l = (ptrdiff_t)(r * f + t) * 2;
					const float a = (float)pi[l] + bias, b = (float)pq[l] + bias;
					acc += a * a + b * b;
				}
				P0[(size_t)(r - r0) * B + c] = acc * inv;
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------- pyramid
void AxpyV(float* f, const float* w, const float* s, int n)
{	// fill: f += w s
	int x = 0;
	for (; x + 8 <= n; x += 8) _mm256_storeu_ps(f + x, _mm256_add_ps(_mm256_loadu_ps(f + x), _mm256_mul_ps(_mm256_loadu_ps(w + x), _mm256_loadu_ps(s + x))));
	for (; x < n; x++) f[x] += w[x] * s[x];
}

void MulV(float* f, const float* m, int n)
{
	int x = 0;
	for (; x + 8 <= n; x += 8) _mm256_storeu_ps(f + x, _mm256_mul_ps(_mm256_loadu_ps(f + x), _mm256_loadu_ps(m + x)));
	for (; x < n; x++) f[x] *= m[x];
}

void SelectPos(float* g, const float* w0, const float* a, const float* f, int n)
{	// g = w0 > 0 ? a : f
	int x = 0;
	const __m256 z = _mm256_setzero_ps();
	for (; x + 8 <= n; x += 8)
		_mm256_storeu_ps(g + x, _mm256_blendv_ps(_mm256_loadu_ps(f + x), _mm256_loadu_ps(a + x), _mm256_cmp_ps(_mm256_loadu_ps(w0 + x), z, _CMP_GT_OQ)));
	for (; x < n; x++) g[x] = w0[x] > 0.0f ? a[x] : f[x];
}

void PyrReduceHRow(const float* r, float* hr, int w, int bw, const float* k5)
{	// PyrReduceH: interior k0 r[c-2] + k1 r[c-1] + k2 r[c] + k3 r[c+1] + k4 r[c+2] (left to right), edges clamped
	const __m256 K0 = _mm256_set1_ps(k5[0]), K1 = _mm256_set1_ps(k5[1]), K2 = _mm256_set1_ps(k5[2]), K3 = _mm256_set1_ps(k5[3]), K4 = _mm256_set1_ps(k5[4]);
	int x = 0;
	for (; x < bw; x++)
	{
		const int c = 2 * x;
		if (c >= 2 && c + 2 <= w - 1) break;
		float v = 0.0f; for (int dx = 0; dx < 5; dx++) v += k5[dx] * r[ClampI(c + dx - 2, 0, w - 1)];
		hr[x] = v;
	}
	for (; x + 8 <= bw && 2 * x + 17 <= w - 1; x += 8)
	{
		const float* p = r + 2 * x;
		const __m256 em2 = Evens(_mm256_loadu_ps(p - 2), _mm256_loadu_ps(p + 6)), om1 = Odds(_mm256_loadu_ps(p - 2), _mm256_loadu_ps(p + 6));
		const __m256 a0 = _mm256_loadu_ps(p), a1 = _mm256_loadu_ps(p + 8);
		const __m256 e0 = Evens(a0, a1), op1 = Odds(a0, a1);
		const __m256 ep2 = Evens(_mm256_loadu_ps(p + 2), _mm256_loadu_ps(p + 10));
		__m256 v = _mm256_add_ps(_mm256_mul_ps(K0, em2), _mm256_mul_ps(K1, om1));
		v = _mm256_add_ps(v, _mm256_mul_ps(K2, e0));
		v = _mm256_add_ps(v, _mm256_mul_ps(K3, op1));
		v = _mm256_add_ps(v, _mm256_mul_ps(K4, ep2));
		_mm256_storeu_ps(hr + x, v);
	}
	for (; x < bw; x++)
	{
		const int c = 2 * x;
		float v;
		if (c >= 2 && c + 2 <= w - 1) v = k5[0] * r[c - 2] + k5[1] * r[c - 1] + k5[2] * r[c] + k5[3] * r[c + 1] + k5[4] * r[c + 2];
		else { v = 0.0f; for (int dx = 0; dx < 5; dx++) v += k5[dx] * r[ClampI(c + dx - 2, 0, w - 1)]; }
		hr[x] = v;
	}
}

void PyrExpandRowK(const float* s0, const float* s1, int w, int w2, bool odd, float* d)
{	// PyrExpandRow: hrow(t) -> d; odd y: d = 0.5 (d + hrow(t + 1)); hrow: even x - s[x/2], odd x - 0.5 (s[t] + s[min(t + 1, w2 - 1)])
	const __m128 h = _mm_set1_ps(0.5f);
	const __m256 h8 = _mm256_set1_ps(0.5f);
	int x = 0;
	for (; x + 8 <= w && (x >> 1) + 4 <= w2 - 1; x += 8)
	{
		const int t = x >> 1;
		const __m128 a = _mm_loadu_ps(s0 + t), b = _mm_loadu_ps(s0 + t + 1), o = _mm_mul_ps(h, _mm_add_ps(a, b));
		__m256 r0 = _mm256_set_m128(_mm_unpackhi_ps(a, o), _mm_unpacklo_ps(a, o));
		if (odd)
		{
			const __m128 a1 = _mm_loadu_ps(s1 + t), b1 = _mm_loadu_ps(s1 + t + 1), o1 = _mm_mul_ps(h, _mm_add_ps(a1, b1));
			const __m256 r1 = _mm256_set_m128(_mm_unpackhi_ps(a1, o1), _mm_unpacklo_ps(a1, o1));
			r0 = _mm256_mul_ps(h8, _mm256_add_ps(r0, r1));
		}
		_mm256_storeu_ps(d + x, r0);
	}
	for (; x < w; x++)
	{
		const int t = x >> 1, t1 = t + 1 < w2 - 1 ? t + 1 : w2 - 1;
		const float v0 = (x & 1) ? 0.5f * (s0[t] + s0[t1]) : s0[t];
		if (!odd) { d[x] = v0; continue; }
		const float v1 = (x & 1) ? 0.5f * (s1[t] + s1[t1]) : s1[t];
		d[x] = 0.5f * (v0 + v1);
	}
}

void Sub(float* l, const float* g, int n)
{
	int x = 0;
	for (; x + 8 <= n; x += 8) _mm256_storeu_ps(l + x, _mm256_sub_ps(_mm256_loadu_ps(g + x), _mm256_loadu_ps(l + x)));
	for (; x < n; x++) l[x] = g[x] - l[x];
}

void SqSum3(float* v, const float* la, const float* l, const float* lb, int n)
{
	int x = 0;
	for (; x + 8 <= n; x += 8)
	{
		const __m256 a = _mm256_loadu_ps(la + x), b = _mm256_loadu_ps(l + x), c = _mm256_loadu_ps(lb + x);
		_mm256_storeu_ps(v + x, _mm256_add_ps(_mm256_add_ps(_mm256_mul_ps(a, a), _mm256_mul_ps(b, b)), _mm256_mul_ps(c, c)));
	}
	for (; x < n; x++) v[x] = la[x] * la[x] + l[x] * l[x] + lb[x] * lb[x];
}

void Box3(float* e, const float* v, int w)
{	// e[0] = v0 + v0 + v1, e[w-1] = v[w-2] + v[w-1] + v[w-1], e[x] = v[x-1] + v[x] + v[x+1]
	e[0] = v[0] + v[0] + v[1]; e[w - 1] = v[w - 2] + v[w - 1] + v[w - 1];
	int x = 1;
	for (; x + 8 <= w - 1; x += 8)
		_mm256_storeu_ps(e + x, _mm256_add_ps(_mm256_add_ps(_mm256_loadu_ps(v + x - 1), _mm256_loadu_ps(v + x)), _mm256_loadu_ps(v + x + 1)));
	for (; x < w - 1; x++) e[x] = v[x - 1] + v[x] + v[x + 1];
}

void FuseSum(float* sn, float* sd, float* sm, const float* l, const float* wr, const float* e, int n)
{	// Fuse build of one subframe row: wf = wr e (or wr); sn += wf l; sd += wf; sel: c = (wr > 0.05 && l > 0) ? l : 0, sm = sm > c ? sm : c
	int x = 0;
	const __m256 z = _mm256_setzero_ps(), t05 = _mm256_set1_ps(0.05f);
	for (; x + 8 <= n; x += 8)
	{
		const __m256 wv = _mm256_loadu_ps(wr + x), lv = _mm256_loadu_ps(l + x);
		const __m256 wf = e ? _mm256_mul_ps(wv, _mm256_loadu_ps(e + x)) : wv;
		_mm256_storeu_ps(sn + x, _mm256_add_ps(_mm256_loadu_ps(sn + x), _mm256_mul_ps(wf, lv)));
		_mm256_storeu_ps(sd + x, _mm256_add_ps(_mm256_loadu_ps(sd + x), wf));
		if (sm)
		{
			const __m256 c = _mm256_and_ps(_mm256_and_ps(_mm256_cmp_ps(wv, t05, _CMP_GT_OQ), _mm256_cmp_ps(lv, z, _CMP_GT_OQ)), lv);
			const __m256 s = _mm256_loadu_ps(sm + x);
			_mm256_storeu_ps(sm + x, _mm256_blendv_ps(c, s, _mm256_cmp_ps(s, c, _CMP_GT_OQ)));
		}
	}
	for (; x < n; x++)
	{
		const float wf = e ? wr[x] * e[x] : wr[x];
		const float nr = wf * l[x], dr = wf;
		sn[x] += nr; sd[x] += dr;
		if (sm) { const float c = (wr[x] > 0.05f && l[x] > 0.0f) ? l[x] : 0.0f; sm[x] = sm[x] > c ? sm[x] : c; }
	}
}

void FuseRecon(float* f, const float* nm, const float* dn, const float* mm, int w, float fgS, float fgE, float fT2, float fTS, float fDP,
	float fDHI, float fDinv, float fSEL, bool useMx)
{	// reconstruction of Fuse, per x (dn <= 1e-6: f unchanged)
	int x = 0;
	const __m256 z = _mm256_setzero_ps(), one = _mm256_set1_ps(1.0f), eight = _mm256_set1_ps(8.0f), eps = _mm256_set1_ps(1e-6f);
	const __m256 vgS = _mm256_set1_ps(fgS), vgE = _mm256_set1_ps(fgE), vT2 = _mm256_set1_ps(fT2), vTS = _mm256_set1_ps(fTS), vDP = _mm256_set1_ps(fDP);
	const __m256 vDHI = _mm256_set1_ps(fDHI), vDinv = _mm256_set1_ps(fDinv), vSEL = _mm256_set1_ps(fSEL), v1gS = _mm256_set1_ps(1 - fgS);
	for (; x + 8 <= w; x += 8)
	{
		const __m256 dv = _mm256_loadu_ps(dn + x), fv = _mm256_loadu_ps(f + x);
		const __m256 ok = _mm256_cmp_ps(dv, eps, _CMP_GT_OQ);
		if (_mm256_movemask_ps(ok) == 0) continue;
		const __m256 v = _mm256_div_ps(_mm256_loadu_ps(nm + x), dv);
		__m256 d = _mm256_mul_ps(_mm256_sub_ps(vDHI, fv), vDinv);
		d = _mm256_blendv_ps(d, one, _mm256_cmp_ps(d, one, _CMP_GT_OQ));
		d = _mm256_blendv_ps(d, z, _mm256_cmp_ps(d, z, _CMP_LT_OQ));
		d = _mm256_mul_ps(d, vDP);
		const __m256 d81 = _mm256_add_ps(one, _mm256_mul_ps(eight, d));
		__m256 g = vgE;
		if (fT2 > 0)
		{
			const __m256 Tv = _mm256_blendv_ps(vT2, _mm256_mul_ps(vT2, d81), _mm256_cmp_ps(v, z, _CMP_GT_OQ));
			const __m256 vv = _mm256_mul_ps(v, v);
			const __m256 s = _mm256_div_ps(vv, _mm256_add_ps(vv, Tv));
			const __m256 sm = _mm256_blendv_ps(vgS, _mm256_add_ps(vgS, _mm256_mul_ps(v1gS, d)), _mm256_cmp_ps(v, z, _CMP_LT_OQ));
			g = _mm256_add_ps(sm, _mm256_mul_ps(_mm256_sub_ps(vgE, sm), s));
		}
		__m256 ov = _mm256_mul_ps(g, v);
		if (useMx)
		{
			const __m256 m = _mm256_loadu_ps(mm + x);
			const __m256 use = _mm256_and_ps(_mm256_cmp_ps(m, z, _CMP_GT_OQ), _mm256_cmp_ps(m, ov, _CMP_GT_OQ));
			if (_mm256_movemask_ps(use))
			{
				const __m256 TS2 = _mm256_mul_ps(_mm256_mul_ps(vTS, vTS), d81), m4 = _mm256_mul_ps(_mm256_mul_ps(_mm256_mul_ps(m, m), m), m);
				const __m256 nv = _mm256_add_ps(ov, _mm256_div_ps(_mm256_mul_ps(_mm256_mul_ps(_mm256_sub_ps(m, ov), vSEL), m4), _mm256_add_ps(m4, _mm256_mul_ps(TS2, TS2))));
				ov = _mm256_blendv_ps(ov, nv, use);
			}
		}
		_mm256_storeu_ps(f + x, _mm256_blendv_ps(fv, _mm256_add_ps(fv, ov), ok));
	}
	for (; x < w; x++)
	{
		if (!(dn[x] > 1e-6f)) continue;
		const float v = nm[x] / dn[x];
		float d = (fDHI - f[x]) * fDinv; d = (d < 0.0f ? 0.0f : (d > 1.0f ? 1.0f : d)) * fDP;
		float g = fgE;
		if (fT2 > 0)
		{
			const float Tv = v > 0 ? fT2 * (1 + 8 * d) : fT2;
			const float s = v * v / (v * v + Tv);
			const float sm = v < 0 ? fgS + (1 - fgS) * d : fgS;
			g = sm + (fgE - sm) * s;
		}
		float ov = g * v;
		if (useMx)
		{
			const float m = mm[x];
			if (m > 0 && m > ov)
			{
				const float TS2 = fTS * fTS * (1 + 8 * d), m4 = m * m * m * m;
				ov = ov + (m - ov) * fSEL * m4 / (m4 + TS2 * TS2);
			}
		}
		f[x] += ov;
	}
}

// ---------------------------------------------------------------------------------------------------------------- AciChain
void LccAccAdd(double* a, const float* s, int n)
{
	int c = 0;
	for (; c + 4 <= n; c += 4) _mm256_storeu_pd(a + c, _mm256_add_pd(_mm256_loadu_pd(a + c), _mm256_cvtps_pd(_mm_loadu_ps(s + c))));
	for (; c < n; c++) a[c] += s[c];
}

void LccAccUpd(double* a, const float* si, const float* so, int n)
{
	int c = 0;
	for (; c + 4 <= n; c += 4)
		_mm256_storeu_pd(a + c, _mm256_add_pd(_mm256_loadu_pd(a + c), _mm256_sub_pd(_mm256_cvtps_pd(_mm_loadu_ps(si + c)), _mm256_cvtps_pd(_mm_loadu_ps(so + c)))));
	for (; c < n; c++) a[c] += (double)si[c] - (double)so[c];
}

void LccAccOut(const double* a, float* d, int n, double inv)
{
	int c = 0;
	const __m256d vi = _mm256_set1_pd(inv);
	for (; c + 4 <= n; c += 4) _mm_storeu_ps(d + c, _mm256_cvtpd_ps(_mm256_mul_pd(_mm256_loadu_pd(a + c), vi)));
	for (; c < n; c++) d[c] = (float)(a[c] * inv);
}

void LccCompressRow(float* x, const float* m, int n, float k, float knee, float kk, bool noKnee, float off, int mode, float k2, float knee2)
{	// AciChain.cpp LccCompressRow (modes: 0 flat, 1 return, 2 return_bright)
	if (noKnee)
	{
		int c = 0;
		const __m256 K = _mm256_set1_ps(k), OF = _mm256_set1_ps(off);
		for (; c + 8 <= n; c += 8)
		{
			const __m256 mv = _mm256_loadu_ps(m + c), d = _mm256_sub_ps(_mm256_loadu_ps(x + c), mv);
			_mm256_storeu_ps(x + c, _mm256_add_ps(_mm256_add_ps(mv, _mm256_mul_ps(K, d)), OF));
		}
		for (; c < n; c++) { const float d = x[c] - m[c]; x[c] = (m[c] + k * d) + off; }
		return;
	}
	const __m256 K = _mm256_set1_ps(k), KN = _mm256_set1_ps(knee), KK = _mm256_set1_ps(kk), OF = _mm256_set1_ps(off), SG = _mm256_set1_ps(-0.0f);
	if (mode != 0)
	{
		const __m256 K2 = _mm256_set1_ps(k2), KN2 = _mm256_set1_ps(knee2), Z = _mm256_setzero_ps();
		const __m256 ALLRET = mode == 1 ? _mm256_castsi256_ps(_mm256_set1_epi32(-1)) : Z;
		int c = 0;
		for (; c + 8 <= n; c += 8)
		{
			const __m256 mv = _mm256_loadu_ps(m + c), d = _mm256_sub_ps(_mm256_loadu_ps(x + c), mv);
			const __m256 sg = _mm256_and_ps(d, SG), a = _mm256_andnot_ps(SG, d);
			const __m256 lin = _mm256_mul_ps(K, d);
			const __m256 flat = _mm256_xor_ps(_mm256_sub_ps(_mm256_add_ps(KK, a), KN), sg);
			const __m256 r1 = _mm256_xor_ps(_mm256_add_ps(KK, _mm256_mul_ps(K2, _mm256_sub_ps(a, KN))), sg);
			const __m256 le2 = _mm256_cmp_ps(a, KN2, _CMP_LE_OS);
			const __m256 ret = _mm256_or_ps(_mm256_and_ps(le2, r1), _mm256_andnot_ps(le2, d));
			const __m256 useRet = _mm256_or_ps(ALLRET, _mm256_cmp_ps(d, Z, _CMP_GT_OS));
			const __m256 sat = _mm256_or_ps(_mm256_and_ps(useRet, ret), _mm256_andnot_ps(useRet, flat));
			const __m256 le = _mm256_cmp_ps(a, KN, _CMP_LE_OS);
			const __m256 y = _mm256_or_ps(_mm256_and_ps(le, lin), _mm256_andnot_ps(le, sat));
			_mm256_storeu_ps(x + c, _mm256_add_ps(_mm256_add_ps(mv, y), OF));
		}
		for (; c < n; c++)
		{
			const float d = x[c] - m[c], a = d < 0.0f ? -d : d;
			float y;
			if (a <= knee) y = k * d;
			else if (mode == 1 || d > 0.0f) { const float r = kk + k2 * (a - knee); y = a <= knee2 ? (d < 0.0f ? -r : r) : d; }
			else { const float s = kk + a - knee; y = d < 0.0f ? -s : s; }
			x[c] = (m[c] + y) + off;
		}
		return;
	}
	int c = 0;
	for (; c + 8 <= n; c += 8)
	{
		const __m256 mv = _mm256_loadu_ps(m + c), d = _mm256_sub_ps(_mm256_loadu_ps(x + c), mv);
		const __m256 a = _mm256_andnot_ps(SG, d);
		const __m256 lin = _mm256_mul_ps(K, d);
		const __m256 s = _mm256_sub_ps(_mm256_add_ps(KK, a), KN);
		const __m256 sat = _mm256_xor_ps(s, _mm256_and_ps(d, SG));
		const __m256 le = _mm256_cmp_ps(a, KN, _CMP_LE_OS);
		const __m256 y = _mm256_or_ps(_mm256_and_ps(le, lin), _mm256_andnot_ps(le, sat));
		_mm256_storeu_ps(x + c, _mm256_add_ps(_mm256_add_ps(mv, y), OF));
	}
	for (; c < n; c++)
	{
		const float d = x[c] - m[c], a = d < 0.0f ? -d : d;
		const float lin = k * d, s = kk + a - knee, sat = d < 0.0f ? -s : s;
		x[c] = (m[c] + (a <= knee ? lin : sat)) + off;
	}
}

void Scale(float* y, const float* x, float w, int n)
{	// ZPass first tap: y = w x
	int c = 0;
	const __m256 vw = _mm256_set1_ps(w);
	for (; c + 8 <= n; c += 8) _mm256_storeu_ps(y + c, _mm256_mul_ps(vw, _mm256_loadu_ps(x + c)));
	for (; c < n; c++) y[c] = w * x[c];
}

void GrayRow(const float* yr, const int* xIdx, const float* xW, int taps, int nx, float base, float sc, uint8_t* orow)
{	// AciChain::Render xgray: s = sum_t w yr[id] (t ascending); g = base + sc s, clip 0..255, round to nearest even
	int j = 0;
	const __m256i bq = _mm256_mullo_epi32(Lanes(), _mm256_set1_epi32(taps));
	const __m256 vb = _mm256_set1_ps(base), vs = _mm256_set1_ps(sc), z = _mm256_setzero_ps(), mx = _mm256_set1_ps(255.0f);
	for (; j + 8 <= nx; j += 8)
	{
		__m256 s = _mm256_setzero_ps();
		const __m256i b0 = _mm256_add_epi32(bq, _mm256_set1_epi32(j * taps));
		for (int t = 0; t < taps; t++)
		{
			const __m256i ix = _mm256_add_epi32(b0, _mm256_set1_epi32(t));
			s = _mm256_add_ps(s, _mm256_mul_ps(_mm256_i32gather_ps(xW, ix, 4), _mm256_i32gather_ps(yr, _mm256_i32gather_epi32(xIdx, ix, 4), 4)));
		}
		__m256 g = _mm256_add_ps(vb, _mm256_mul_ps(vs, s));
		g = _mm256_blendv_ps(g, z, _mm256_cmp_ps(g, z, _CMP_LT_OQ));       // g < 0 ? 0 : (g > 255 ? 255 : g)
		g = _mm256_blendv_ps(g, mx, _mm256_cmp_ps(g, mx, _CMP_GT_OQ));
		alignas(32) int q[8];
		_mm256_store_si256((__m256i*)q, _mm256_cvtps_epi32(g));
		for (int u = 0; u < 8; u++) orow[j + u] = (uint8_t)q[u];
	}
	for (; j < nx; j++)
	{
		const int* id = &xIdx[(size_t)j * taps];
		const float* w = &xW[(size_t)j * taps];
		float s = 0;
		for (int t = 0; t < taps; t++) s += w[t] * yr[id[t]];
		float g = base + sc * s;
		g = g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g);
		orow[j] = (uint8_t)_mm_cvtss_si32(_mm_set_ss(g));
	}
}

void L20Off(float* x, int n, float fl, float off)
{	// AciChain::LevelRows: 20 lg(sqrt(x) + fl) + off with the series of Db20Sqrt (x >= 0)
	const __m256 vfl = _mm256_set1_ps(fl), vo = _mm256_set1_ps(off);
	int c = 0;
	for (; c + 8 <= n; c += 8) _mm256_storeu_ps(x + c, _mm256_add_ps(Db20Sqrt8(_mm256_loadu_ps(x + c), vfl), vo));
	if (c < n)
	{
		float t8[8] = { 0, 0, 0, 0, 0, 0, 0, 0 }, o8[8];
		for (int q = 0; c + q < n; q++) t8[q] = x[c + q];
		_mm256_storeu_ps(o8, _mm256_add_ps(Db20Sqrt8(_mm256_loadu_ps(t8), vfl), vo));
		for (int q = 0; c + q < n; q++) x[c + q] = o8[q];
	}
}

// ---------------------------------------------------------------------------------------------------------------- AciHilbert
void HilbertBeam(const int16_t* x, int S, int shift, int16_t* IQ, float* work, long long& sat, const float* g, int nz, int H)
{	// AciHilbert::Beam with xStride 1, os 2, Q = I + 1
	float* xf = work;
	float* acc = work + S + 2 * H + 4;
	for (int k = 0; k < H; k++) { xf[k] = 0.0f; xf[S + H + k] = 0.0f; }
	int n = 0;
	for (; n + 8 <= S; n += 8) _mm256_storeu_ps(xf + H + n, _mm256_cvtepi32_ps(_mm256_cvtepi16_epi32(_mm_loadu_si128((const __m128i*)(x + n)))));
	for (; n < S; n++) xf[H + n] = (float)x[n];
	for (n = 0; n < S; n++) acc[n] = 0.0f;
	for (int t = 0; t < nz; t++)
	{
		const int m = 2 * t + 1;
		const __m256 gv = _mm256_set1_ps(g[t]);
		const float* a = xf + H - m; const float* b = xf + H + m;
		n = 0;
		for (; n + 8 <= S; n += 8)
			_mm256_storeu_ps(acc + n, _mm256_add_ps(_mm256_loadu_ps(acc + n), _mm256_mul_ps(gv, _mm256_sub_ps(_mm256_loadu_ps(a + n), _mm256_loadu_ps(b + n)))));
		for (; n < S; n++) acc[n] = acc[n] + g[t] * (a[n] - b[n]);
	}
	long long st = 0;
	// n with src = n + shift in [0, S): na .. nb - 1
	const int na = shift < 0 ? -shift : 0, nb = S - shift < S ? S - shift : S;
	int* o32 = (int*)IQ;      // I, Q pairs (int16 each) as one int32 per sample (IQ is 4-byte aligned: buffer + 4 bytes of the pitch)
	for (n = 0; n < na && n < S; n++) o32[n] = 0;
	n = na;
	const __m256 hi = _mm256_set1_ps(32767.0f), lo = _mm256_set1_ps(-32768.0f), half = _mm256_set1_ps(0.5f);
	for (; n + 8 <= nb; n += 8)
	{
		const __m256 iv = _mm256_loadu_ps(xf + H + n + shift);
		__m256 q = _mm256_floor_ps(_mm256_add_ps(_mm256_loadu_ps(acc + n + shift), half));
		const __m256 gt = _mm256_cmp_ps(q, hi, _CMP_GT_OQ), lt = _mm256_cmp_ps(q, lo, _CMP_LT_OQ);
		st += _mm_popcnt_u32((unsigned)_mm256_movemask_ps(_mm256_or_ps(gt, lt)));
		q = _mm256_blendv_ps(q, hi, gt); q = _mm256_blendv_ps(q, lo, lt);
		const __m256i ii = _mm256_and_si256(_mm256_cvttps_epi32(iv), _mm256_set1_epi32(0xFFFF));
		const __m256i qq = _mm256_slli_epi32(_mm256_cvttps_epi32(q), 16);
		_mm256_storeu_si256((__m256i*)(o32 + n), _mm256_or_si256(ii, qq));
	}
	for (; n < S; n++)
	{
		const int src = n + shift;
		int16_t iv = 0, qv = 0;
		if (src >= 0 && src < S)
		{
			iv = (int16_t)xf[H + src];
			float q = acc[src] + 0.5f;
			q = (float)_mm_cvtss_f32(_mm_floor_ss(_mm_setzero_ps(), _mm_set_ss(q)));
			if (q > 32767.0f) { q = 32767.0f; st++; }
			else if (q < -32768.0f) { q = -32768.0f; st++; }
			qv = (int16_t)q;
		}
		IQ[2 * n] = iv; IQ[2 * n + 1] = qv;
	}
	sat += st;
}

// ---- 25.12 Noise reduction (TASK_artus_studio_noise.md, item 1): = NrExp10_4 / NrDb10_4 / scalar code of AciChain.cpp, 8 lanes ----
static float NrExp10S(float x)
{
	float y = x * 0.33219280948873623f;
	y = y < -126.0f ? -126.0f : (y > 126.0f ? 126.0f : y);
	const int n = _mm_cvtss_si32(_mm_set_ss(y));
	const float f = y - (float)n;
	float p = 1.535336188319500e-4f;
	p = p * f + 1.339887440266574e-3f; p = p * f + 9.618437357674640e-3f; p = p * f + 5.550332471162809e-2f;
	p = p * f + 2.402264791363012e-1f; p = p * f + 6.931472028550421e-1f; p = p * f;
	const float e = 1.0f + p;
	return e * _mm_cvtss_f32(_mm_castsi128_ps(_mm_cvtsi32_si128((n + 127) << 23)));
}
static float NrDb10S(float x)
{
	const __m128 v = _mm_set_ss(x);
	const __m128i b = _mm_castps_si128(v);
	const float e = (float)((_mm_cvtsi128_si32(b) >> 23) - 127);
	const float m = _mm_cvtss_f32(_mm_castsi128_ps(_mm_cvtsi32_si128((_mm_cvtsi128_si32(b) & 0x007FFFFF) | 0x3F800000)));
	const float t = (m - 1.0f) / (m + 1.0f), t2 = t * t;
	float pl = 0.4121985831111324f + t2 * 0.3205989f;
	pl = 0.5770780163555854f + t2 * pl; pl = 0.9617966939259756f + t2 * pl; pl = 2.8853900817779268f + t2 * pl;
	return (e + t * pl) * 3.010299956639812f;
}
void NrExp10(const float* x, float* p, int n)
{
	const __m256 k = _mm256_set1_ps(0.33219280948873623f), lo = _mm256_set1_ps(-126.0f), hi = _mm256_set1_ps(126.0f), one = _mm256_set1_ps(1.0f);
	int i = 0;
	for (; i + 8 <= n; i += 8)
	{
		__m256 y = _mm256_mul_ps(_mm256_loadu_ps(x + i), k);
		y = _mm256_min_ps(_mm256_max_ps(y, lo), hi);
		const __m256i ni = _mm256_cvtps_epi32(y);
		const __m256 f = _mm256_sub_ps(y, _mm256_cvtepi32_ps(ni));
		__m256 q = _mm256_set1_ps(1.535336188319500e-4f);
		q = _mm256_add_ps(_mm256_mul_ps(q, f), _mm256_set1_ps(1.339887440266574e-3f));
		q = _mm256_add_ps(_mm256_mul_ps(q, f), _mm256_set1_ps(9.618437357674640e-3f));
		q = _mm256_add_ps(_mm256_mul_ps(q, f), _mm256_set1_ps(5.550332471162809e-2f));
		q = _mm256_add_ps(_mm256_mul_ps(q, f), _mm256_set1_ps(2.402264791363012e-1f));
		q = _mm256_add_ps(_mm256_mul_ps(q, f), _mm256_set1_ps(6.931472028550421e-1f));
		q = _mm256_mul_ps(q, f);
		const __m256 e = _mm256_add_ps(one, q);
		const __m256 s = _mm256_castsi256_ps(_mm256_slli_epi32(_mm256_add_epi32(ni, _mm256_set1_epi32(127)), 23));
		_mm256_storeu_ps(p + i, _mm256_mul_ps(e, s));
	}
	for (; i < n; i++) p[i] = NrExp10S(x[i]);
}
void NrSym(float* o, const float* a, const float* b, float w, int n)
{
	const __m256 W = _mm256_set1_ps(w);
	int i = 0;
	for (; i + 8 <= n; i += 8)
		_mm256_storeu_ps(o + i, _mm256_add_ps(_mm256_loadu_ps(o + i), _mm256_mul_ps(W, _mm256_add_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i)))));
	for (; i < n; i++) o[i] = o[i] + w * (a[i] + b[i]);
}
void NrRowX(const float* tp, float* o, const float* g, int r, int n)
{
	int c = 0;
	for (; c + 8 <= n; c += 8)
	{
		const float* q = tp + c + r;
		__m256 s = _mm256_mul_ps(_mm256_set1_ps(g[0]), _mm256_loadu_ps(q));
		for (int t = 1; t <= r; t++) s = _mm256_add_ps(s, _mm256_mul_ps(_mm256_set1_ps(g[t]), _mm256_add_ps(_mm256_loadu_ps(q - t), _mm256_loadu_ps(q + t))));
		_mm256_storeu_ps(o + c, s);
	}
	for (; c < n; c++)
	{
		const float* q = tp + c + r;
		float s = g[0] * q[0];
		for (int t = 1; t <= r; t++) s = s + g[t] * (q[-t] + q[t]);
		o[c] = s;
	}
}
void NrApply(float* x, const float* ps, int n, float na)
{
	const __m256 NA = _mm256_set1_ps(na), one = _mm256_set1_ps(1.0f), fl = _mm256_set1_ps(0.001f);
	int i = 0;
	for (; i + 8 <= n; i += 8)
	{
		const __m256 g = _mm256_max_ps(_mm256_sub_ps(one, _mm256_div_ps(NA, _mm256_loadu_ps(ps + i))), fl);
		_mm256_storeu_ps(x + i, _mm256_add_ps(_mm256_loadu_ps(x + i), Db10_8(g)));
	}
	for (; i < n; i++)
	{
		float g = 1.0f - na / ps[i];
		g = g > 0.001f ? g : 0.001f;
		x[i] = x[i] + NrDb10S(g);
	}
}
}
