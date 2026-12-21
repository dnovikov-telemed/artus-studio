// compound_test.cpp - offline checks of AciCompound (C:\rx\TASK_artus_studio_compound.md, section 3, items 1, 2 and timing).
// compound_test.exe <out dir>
//  1) C++ vs reference vectors C:\rx\aci_chain\test_vectors_compound (compound.py on the first 3 frames of COMP1 a10):
//     n equal everywhere, max |dL| <= 0.01 dB where n > 0; corrected and naive. Also the rolling buffer (Add) on frames 0..5.
//  2) synthetic point (x 1.0, z 25.0 mm), subframes 0 / +-10 deg from the forward model x = x_beam + r sin(th) - d(th), z = r cos(th):
//     corrected - peak at (1.0, 25.0) +- 0.01 mm; naive - peak and twin where the model predicts.
//  timing: mean / max of one output on 2595 x 384 (threads 4).
//  3) 22.12b (TASK_artus_studio_compound_rules.md): rules mean / sdk_pyramid / pyramid_db, gate_target center / newest vs compound_rules.py
//     (|dL| <= 0.05 dB where the reference gray at Gain 52 / DR 68 is 1..254) and the time of compound + rule (<= 10 ms per subframe).
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include "AciCompound.h"

static FILE* g_rep = nullptr;
static int g_fail = 0;
static void P(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); if (g_rep) { va_start(a, f); vfprintf(g_rep, f, a); va_end(a); fflush(g_rep); } }
static void Check(bool ok, const char* what) { P("   -> %s: %s\n", what, ok ? "OK" : "FAILED"); if (!ok) g_fail++; }

struct Rf5Frame { int L = 0, R = 0; std::vector<int> pos; std::vector<int16_t> iq; std::vector<double> bx; };
static bool ReadRf5(const wchar_t* fn, std::vector<Rf5Frame>& out, int maxFrames)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn, L"rb") || !f) return false;
	char tag[6]; if (fread(tag, 1, 6, f) != 6 || memcmp(tag, "RF0005", 6)) { fclose(f); return false; }
	while ((int)out.size() < maxFrames)
	{
		int A[13]; if (fread(A, 4, 13, f) != 13) break;
		const int L = A[7], R = A[8], bits = A[10], src = A[4], Pp = (std::max)(1, A[12]);
		if (bits != 16 && bits != 32) break;
		Rf5Frame fr; fr.L = L; fr.R = R; fr.pos.resize(3 * R);
		if (fread(fr.pos.data(), 4, 3 * R, f) != (size_t)(3 * R)) break;
		std::vector<uint32_t> ts((size_t)R * Pp); if (fread(ts.data(), 4, ts.size(), f) != ts.size()) break;
		const size_t npl = (size_t)L * Pp * R, n = npl * (src == 4 ? 2 : 1);
		std::vector<int16_t> x(n); if (fread(x.data(), 2, n, f) != n) break;
		if (src != 4 || Pp != 1) { fclose(f); return false; }
		fr.iq.swap(x);
		fr.bx.resize(R);
		for (int j = 0; j < R; j++) fr.bx[j] = fr.pos[3 * j] / 10.0 / 100.0;     // as rf5.py + compound.py: beam_x_um / 100
		out.push_back(std::move(fr));
	}
	fclose(f);
	return !out.empty();
}
static AciCompSub SubOf(const Rf5Frame& fr, double dz)
{
	AciCompSub s;
	const size_t npl = (size_t)fr.L * fr.R;
	s.I = fr.iq.data(); s.Q = fr.iq.data() + npl; s.beamStride = fr.L; s.sampleStride = 1; s.S = fr.L; s.B = fr.R; s.dzMm = dz;
	s.x0Mm = fr.pos[0] / 1000.0; s.xStepMm = (fr.pos[3 * (fr.R - 1)] - fr.pos[0]) / 1000.0 / (fr.R - 1); s.z0Mm = 0;
	s.angleRad = fr.pos[2] / 1e6;
	s.beamX = fr.bx.data();
	return s;
}
template <class T> static bool ReadAll(const std::wstring& fn, std::vector<T>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"rb") || !f) return false;
	fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
	v.resize(n / sizeof(T)); const bool ok = fread(v.data(), sizeof(T), v.size(), f) == v.size(); fclose(f); return ok;
}
template <class T> static void WriteAll(const std::wstring& fn, const std::vector<T>& v)
{
	FILE* f = nullptr; if (_wfopen_s(&f, fn.c_str(), L"wb") || !f) return; fwrite(v.data(), sizeof(T), v.size(), f); fclose(f);
}
static double NowMs() { LARGE_INTEGER t, q; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&q); return t.QuadPart * 1000.0 / q.QuadPart; }

// peak near (x, z): max of L in a window, then parabolic sub-sample / sub-beam interpolation on L (dB)
static bool Peak(const std::vector<float>& L, int S, int B, double dz, double x0, double xs, double xg, double zg, double rx, double rz, double& xp, double& zp, double& lp)
{
	const int ic = (int)lround(zg / dz), jc = (int)lround((xg - x0) / xs);
	const int di = (int)(rz / dz), dj = (int)(rx / fabs(xs));
	int bi = -1, bj = -1; float bv = -1e30f;
	for (int i = (std::max)(1, ic - di); i <= (std::min)(S - 2, ic + di); i++)
		for (int j = (std::max)(1, jc - dj); j <= (std::min)(B - 2, jc + dj); j++)
		{
			const float v = L[(size_t)i * B + j];
			if (v > bv) { bv = v; bi = i; bj = j; }
		}
	if (bi < 0) return false;
	auto par = [](double a, double b, double c) { const double d = a - 2 * b + c; return d == 0 ? 0.0 : 0.5 * (a - c) / d; };
	const double oi = par(L[(size_t)(bi - 1) * B + bj], bv, L[(size_t)(bi + 1) * B + bj]);
	const double oj = par(L[(size_t)bi * B + bj - 1], bv, L[(size_t)bi * B + bj + 1]);
	zp = (bi + oi) * dz; xp = x0 + (bj + oj) * xs; lp = bv;
	// the window must hold a real local maximum (not its edge)
	return bi > ic - di && bi < ic + di && bj > jc - dj && bj < jc + dj;
}

int wmain(int argc, wchar_t** argv)
{
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\compound";
	CreateDirectoryW(out.c_str(), NULL);
	_wfopen_s(&g_rep, (out + L"\\compound_test.txt").c_str(), L"w");
	P("compound_test - offline checks of AciCompound (TASK_artus_studio_compound.md, section 3)\n\n");
	const wchar_t* src = L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin";
	const std::wstring vec = L"C:\\rx\\aci_chain\\test_vectors_compound\\";
	const double dz = 0.01925;
	std::vector<Rf5Frame> fr;
	if (!ReadRf5(src, fr, 6) || fr.size() < 6) { P("ERROR: cannot read 6 frames of %ls\n", src); return 2; }
	const int S = fr[0].L, B = fr[0].R;
	P("1) C++ vs reference vectors (compound.py), COMP1 a10, frames 0, 1, 2: %d x %d, angles %+.3f / %+.3f / %+.3f deg, x0 %.3f mm, step %.4f mm\n",
		S, B, fr[0].pos[2] / 1e6 * 57.29577951, fr[1].pos[2] / 1e6 * 57.29577951, fr[2].pos[2] / 1e6 * 57.29577951, fr[0].pos[0] / 1000.0, (fr[0].pos[3 * (B - 1)] - fr[0].pos[0]) / 1000.0 / (B - 1));
	{
		// beam positions uniform? (the C++ chain uses x0 + j * step)
		double mx = 0; const double x0 = fr[0].pos[0] / 1000.0, st = (fr[0].pos[3 * (B - 1)] - fr[0].pos[0]) / 1000.0 / (B - 1);
		for (int j = 0; j < B; j++) mx = (std::max)(mx, fabs(fr[0].pos[3 * j] / 1000.0 - (x0 + j * st)));
		P("   beam x positions vs x0 + j * step: max deviation %.6f mm\n", mx);
	}
	AciCompParams cp;     // ini defaults = the parameters of the vectors (offsets -10:+0.234, +10:-0.206, level 0.417 + 0.05657 z, 10 MHz)
	cp.gate = false;      // 21.12: the compound itself (motion gate - tools\compound_motion_test)
	for (int g = 0; g < 2; g++)
	{
		cp.geom = g;
		AciCompound c; c.SetThreads(4); c.Configure(cp, 10e6, 0.5f, 0.0f);
		std::vector<float> L; std::vector<uint8_t> n; std::wstring why;
		std::vector<AciCompSub> subs = { SubOf(fr[0], dz), SubOf(fr[1], dz), SubOf(fr[2], dz) };
		const bool ok = c.Compute(subs, L, &n, &why);
		std::vector<float> Lr; std::vector<uint8_t> nr;
		const std::wstring gn = AciCompGeomName(g);
		const bool rd = ReadAll(vec + L"L_" + gn + L".f32", Lr) && ReadAll(vec + L"n_" + gn + L".u8", nr);
		if (!ok || !rd || Lr.size() != L.size() || nr.size() != n.size()) { P("   %ls: ERROR (%ls; vectors %s)\n", gn.c_str(), why.c_str(), rd ? "read" : "not read"); g_fail++; continue; }
		long long nDiff = 0, cnt[4] = { 0, 0, 0, 0 }; double mx = 0; size_t at = 0;
		for (size_t k = 0; k < L.size(); k++)
		{
			if (n[k] != nr[k]) nDiff++;
			if (n[k] < 4) cnt[n[k]]++;
			if (nr[k] > 0) { const double d = fabs((double)L[k] - Lr[k]); if (d > mx) { mx = d; at = k; } }
		}
		P("   %ls: n differs at %lld points; n counts 0/1/2/3: %lld / %lld / %lld / %lld; max |C++ - reference| %.6f dB (row %zu, beam %zu); level %s, offsets %s%ls%ls\n",
			gn.c_str(), nDiff, cnt[0], cnt[1], cnt[2], cnt[3], mx, at / B, at % B, c.LevelOn() ? "on" : "off", c.OffsetsOn() ? "on" : "off",
			c.CalibNote().empty() ? L"" : L"; ", c.CalibNote().c_str());
		Check(nDiff == 0 && mx <= 0.01, g == 0 ? "corrected: n equal, max |dL| <= 0.01 dB" : "naive: n equal, max |dL| <= 0.01 dB");
		WriteAll(out + L"\\L_" + gn + L"_cpp.f32", L); WriteAll(out + L"\\n_" + gn + L"_cpp.u8", n);
	}
	{
		// rolling buffer: frames 0..5 one by one (0, -10, +10, 0, -10, +10): no output until an angle repeats (frame 3),
		// then one output per subframe; the output of frame 3 = Compute(frames 3, 1, 2)
		cp.geom = ACI_COMP_CORRECTED;
		AciCompound c; c.SetThreads(4); c.Configure(cp, 10e6, 0.5f, 0.0f);
		std::vector<float> L, L3; std::vector<uint8_t> n; std::wstring why;
		int res[6];
		for (int k = 0; k < 6; k++) { res[k] = c.Add(SubOf(fr[k], dz), 36000LL * k, L, &n, &why); if (k == 3) L3 = L; }
		AciCompound c2; c2.SetThreads(4); c2.Configure(cp, 10e6, 0.5f, 0.0f);
		std::vector<float> Lx; c2.Compute({ SubOf(fr[3], dz), SubOf(fr[1], dz), SubOf(fr[2], dz) }, Lx, nullptr, &why);
		const bool same = L3.size() == Lx.size() && memcmp(L3.data(), Lx.data(), L3.size() * 4) == 0;
		auto ang = c.AnglesDeg();
		P("   rolling buffer (Add, frames 0..5, 36 ms apart): results %d %d %d %d %d %d (0 - set not complete, 1 - output); set %d angles (%+g %+g %+g); "
			"outputs %lld, waiting %lld; output of frame 3 = Compute(3, 1, 2) bitwise: %s\n", res[0], res[1], res[2], res[3], res[4], res[5],
			(int)ang.size(), ang.size() > 0 ? ang[0] : 0, ang.size() > 1 ? ang[1] : 0, ang.size() > 2 ? ang[2] : 0, c.Outputs(), c.Waiting(), same ? "yes" : "NO");
		Check(res[0] == 0 && res[1] == 0 && res[2] == 0 && res[3] == 1 && res[4] == 1 && res[5] == 1 && same && ang.size() == 3, "rolling: output from the 4th subframe on, equal to the one-shot result");
		// gap > cycle_timeout_s -> reset; unknown angle -> reset
		int r = c.Add(SubOf(fr[0], dz), 36000LL * 5 + 600000, L, &n, &why);
		P("   subframe 600 ms after the last one: result %d, resets %lld (\"%ls\")\n", r, c.Resets(), c.LastReset().c_str());
		Check(r == 0 && c.Resets() >= 1, "gap > cycle_timeout_s resets the buffer");
		// frequency other than offsets_freq_hz -> d = 0, no level correction, note
		AciCompound c3; c3.Configure(cp, 13.3e6, 0.5f, 0.0f);
		std::vector<float> L13; c3.Compute({ SubOf(fr[0], dz), SubOf(fr[1], dz), SubOf(fr[2], dz) }, L13, nullptr, &why);
		P("   at 13.3 MHz: level %s, offsets %s, note \"%ls\"\n", c3.LevelOn() ? "on" : "off", c3.OffsetsOn() ? "on" : "off", c3.CalibNote().c_str());
		Check(!c3.LevelOn() && !c3.OffsetsOn() && c3.CalibNote().find(L"not calibrated for 13.3 MHz") != std::wstring::npos, "other frequency: d = 0, no level correction, note shown");
	}
	{
		// timing: one output (P of the new subframe + warp + mean + L) on 2595 x 384, 4 threads, as in the program
		AciCompound c; c.SetThreads(4); c.Configure(cp, 10e6, 0.5f, 0.0f);
		std::vector<float> L; std::vector<uint8_t> n; std::wstring why;
		for (int k = 0; k < 4; k++) c.Add(SubOf(fr[k], dz), 36000LL * k, L, nullptr, &why);
		double sum = 0, mx = 0; const int N = 200;
		for (int k = 0; k < N; k++)
		{
			const double t0 = NowMs();
			c.Add(SubOf(fr[(k + 1) % 3 + 0], dz), 36000LL * (k + 4), L, nullptr, &why);
			const double t = NowMs() - t0; sum += t; mx = (std::max)(mx, t);
		}
		P("   time of one output, %d x %d, 4 threads, %d outputs: mean %.2f ms, max %.2f ms (last: P of the new subframe %.2f ms, warp + mean + L %.2f ms)\n", S, B, N, sum / N, mx, c.LastPMs(), c.LastWarpMs());
		Check(sum / N <= 3.0, "compound <= 3 ms mean");
		for (int th : { 1, 2, 8 })
		{
			c.SetThreads(th); sum = 0; mx = 0;
			for (int k = 0; k < 50; k++) { const double t0 = NowMs(); c.Add(SubOf(fr[(k + 1) % 3], dz), 36000LL * (k + 300), L, nullptr, &why); const double t = NowMs() - t0; sum += t; mx = (std::max)(mx, t); }
			P("   (information) %d thread(s): mean %.2f ms, max %.2f ms\n", th, sum / 50, mx);
		}
	}

	// 2) synthetic point
	P("\n2) synthetic point at (x 1.000, z 25.000 mm): Gaussian amplitude sigma_z 0.10 mm, sigma_x 0.30 mm (corrected) and 0.15 mm (naive: the two twins apart); subframes 0 / -10 / +10 deg,\n"
		"   forward model: steered sample (r = i dz, beam x_b) lies at x = x_b + r sin(th) - d(th), z = r cos(th); d(-10) = +0.234, d(+10) = -0.206 mm\n");
	{
		const int Ss = 2595, Bs = 384; const double x0 = -19.2, xs = 0.1, xp = 1.0, zp = 25.0, sz = 0.10;
		for (int g = 0; g < 2; g++)
		{
		const double sx = g == ACI_COMP_CORRECTED ? 0.30 : 0.15;
		const double ths[3] = { 0.0, -10.0 * 3.14159265358979323846 / 180, 10.0 * 3.14159265358979323846 / 180 }, ds[3] = { 0.0, 0.234, -0.206 };
		std::vector<std::vector<int16_t>> iq(3);
		for (int k = 0; k < 3; k++)
		{
			iq[k].assign((size_t)Ss * Bs * 2, 0);
			for (int j = 0; j < Bs; j++)
				for (int i = 0; i < Ss; i++)
				{
					const double r = i * dz, xb = x0 + j * xs;
					const double x = xb + r * sin(ths[k]) - ds[k], z = r * cos(ths[k]);
					const double a = 20000.0 * exp(-0.5 * ((x - xp) * (x - xp) / (sx * sx) + (z - zp) * (z - zp) / (sz * sz)));
					iq[k][(size_t)j * Ss + i] = (int16_t)lround(a);             // I (beam-major, as the recording)
				}
		}
		auto sub = [&](int k) { AciCompSub s; s.I = iq[k].data(); s.Q = iq[k].data() + (size_t)Ss * Bs; s.beamStride = Ss; s.sampleStride = 1; s.S = Ss; s.B = Bs; s.dzMm = dz; s.x0Mm = x0; s.xStepMm = xs; s.angleRad = ths[k]; return s; };
		// I only, Q = 0: Q points to zeros (second half)
		AciCompParams sp; sp.offsets = { { -10.0, 0.234 }, { 10.0, -0.206 } };
		{
			sp.geom = g;
			AciCompound c; c.SetThreads(4); c.Configure(sp, 10e6, 0.5f, 0.0f);
			std::vector<float> L; std::vector<uint8_t> n; std::wstring why;
			c.Compute({ sub(0), sub(1), sub(2) }, L, &n, &why);
			double x1, z1, l1;
			const bool ok1 = Peak(L, Ss, Bs, dz, x0, xs, xp, zp, 0.6, 0.2, x1, z1, l1);
			if (g == ACI_COMP_CORRECTED)
			{
				P("   corrected: peak at x %.4f, z %.4f mm (%.1f dB); error %+.4f / %+.4f mm\n", x1, z1, l1, x1 - xp, z1 - zp);
				Check(ok1 && fabs(x1 - xp) <= 0.01 && fabs(z1 - zp) <= 0.01, "corrected: peak at (1.0, 25.0) +- 0.01 mm");
				// no twin: nothing above -20 dB of the peak at the naive twin depth
				double x2, z2, l2; Peak(L, Ss, Bs, dz, x0, xs, 1.014, zp / cos(ths[2]), 0.6, 0.08, x2, z2, l2);
				P("   corrected: highest value near the naive twin position (z %.3f mm): %.1f dB below the peak\n", zp / cos(ths[2]), l1 - l2);
				Check(l1 - l2 > 20, "corrected: no twin (> 20 dB below the peak)");
			}
			else
			{
				// model of the naive image: 0 deg Gaussian + the two steered Gaussians drawn at x + d, z / cos (see the report); maxima on a 0.001 mm grid
				auto model = [&](double x, double z)
				{
					double v = 0;
					for (int k = 0; k < 3; k++)
					{
						const double xx = (k == 0 ? x : x - ds[k]), zz = (k == 0 ? z : z * cos(ths[k]));
						const double a = exp(-0.5 * ((xx - xp) * (xx - xp) / (sx * sx) + (zz - zp) * (zz - zp) / (sz * sz)));
						v += a * a;
					}
					return v / 3;
				};
				auto maxNear = [&](double xg, double zg, double& xm, double& zm)
				{
					double bv = -1; for (double z = zg - 0.05; z <= zg + 0.05; z += 0.0005) for (double x = xg - 0.1; x <= xg + 0.1; x += 0.0005) { const double v = model(x, z); if (v > bv) { bv = v; xm = x; zm = z; } }
				};
				// twins: steered point drawn at x = xp + d(th), z = zp / cos(th): -10 deg (1.234, 25.386), +10 deg (0.794, 25.386)
				double mx1, mz1, mxa, mza, mxb, mzb; maxNear(xp, zp, mx1, mz1); maxNear(xp + ds[1], zp / cos(ths[1]), mxa, mza); maxNear(xp + ds[2], zp / cos(ths[2]), mxb, mzb);
				double xa, za, la, xb2, zb2, lb;
				const bool oka = Peak(L, Ss, Bs, dz, x0, xs, mxa, mza, 0.15, 0.08, xa, za, la), okb = Peak(L, Ss, Bs, dz, x0, xs, mxb, mzb, 0.15, 0.08, xb2, zb2, lb);
				P("   naive: model maxima (x, z): peak (%.3f, %.3f), twin -10 deg (%.3f, %.3f), twin +10 deg (%.3f, %.3f) mm\n", mx1, mz1, mxa, mza, mxb, mzb);
				P("   naive: C++ peak (%.4f, %.4f), twin -10 (%.4f, %.4f), twin +10 (%.4f, %.4f) mm; twins %.1f / %.1f dB below the peak\n", x1, z1, xa, za, xb2, zb2, l1 - la, l1 - lb);
				P("   naive: errors vs model (x / z, mm): peak %+.4f / %+.4f, twin -10 %+.4f / %+.4f, twin +10 %+.4f / %+.4f\n", x1 - mx1, z1 - mz1, xa - mxa, za - mza, xb2 - mxb, zb2 - mzb);
				Check(ok1 && oka && okb && fabs(x1 - mx1) <= 0.01 && fabs(z1 - mz1) <= 0.01 && fabs(xa - mxa) <= 0.02 && fabs(za - mza) <= 0.01 && fabs(xb2 - mxb) <= 0.02 && fabs(zb2 - mzb) <= 0.01,
					"naive: peak and both twins where the model puts them (peak +- 0.01, twins x +- 0.02, z +- 0.01 mm)");
			}
		}
		}
	}
	// 3) 22.12b compound rules (TASK_artus_studio_compound_rules.md): C++ vs compound_rules.py, time
	{
		P("\n3) compound rules (TASK_artus_studio_compound_rules.md): C++ vs Python (C:\\rx\\aci_chain\\compound_rules.py, vectors test_vectors_compound_rules),\n"
			"   rolling buffer from subframe 0 (36 ms apart), outputs after subframes 5, 8, 11, 19; |dL| <= 0.05 dB where the gray of the reference (Gain 52, DR 68) is 1..254\n");
		const wchar_t* noiseFile = L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\noise_L15-7H40-A5_10MHz_High.csv";
		std::vector<double> nz, nv;
		{
			FILE* f = nullptr;
			if (!_wfopen_s(&f, noiseFile, L"r") && f)
			{
				char ln[512];
				while (fgets(ln, sizeof ln, f)) { if (ln[0] == '#' || ln[0] == 'z') continue; double a, b; if (sscanf_s(ln, "%lf,%lf", &a, &b) == 2) { nz.push_back(a); nv.push_back(b); } }
				fclose(f);
			}
		}
		const std::wstring rv = L"C:\\rx\\aci_chain\\test_vectors_compound_rules\\";
		struct Cfg { const char* tag; int rule, target; double gmax; } cfgs[5] = {
			{ "newest", ACI_RULE_MEAN, ACI_GT_NEWEST, 1.0 }, { "sdk", ACI_RULE_SDK_PYRAMID, ACI_GT_NEWEST, 1.0 }, { "pdb_center", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 1.0 },
			{ "mean_center", ACI_RULE_MEAN, ACI_GT_CENTER, 1.0 }, { "pdb_newest", ACI_RULE_PYRAMID_DB, ACI_GT_NEWEST, 1.0 } };
		struct Rec { const char* name; const wchar_t* path; } recs[2] = {
			{ "leeds", L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin" },
			{ "vivo", L"C:\\rx\\recordings\\COMP1\\20.01.41_21-12-2026_L15-7H40-A5.bin" } };
		const int idx[4] = { 5, 8, 11, 19 };
		const double GAIN = 52, DRv = 68;
		std::vector<Rf5Frame> vivoFr; std::vector<double> vivoOx, vivoOg;
		for (const Rec& r : recs)
		{
			std::vector<Rf5Frame> fr2;
			if (!ReadRf5(r.path, fr2, 20) || fr2.size() < 20) { P("   ERROR: cannot read 20 frames of %ls\n", r.path); g_fail++; continue; }
			const int S2 = fr2[0].L, B2 = fr2[0].R;
			std::vector<double> ox, og;
			const std::wstring wn(r.name, r.name + strlen(r.name));
			if (!ReadAll(rv + L"offx_" + wn + L".f64", ox) || !ReadAll(rv + L"offg_" + wn + L".f64", og) || (int)ox.size() != S2 || (int)og.size() != S2)
			{ P("   ERROR: row offsets of %s not read\n", r.name); g_fail++; continue; }
			const std::vector<double>& fx = ox; const std::vector<double>& fg = og;
			for (const Cfg& c : cfgs)
			{
				AciCompParams pr; pr.rule = c.rule; pr.gateTarget = c.target; pr.gateMax = c.gmax;     // other values: struct defaults = ini defaults
				AciCompound cc; cc.SetThreads(4); cc.Configure(pr, 10e6, 0.5f, 0.0f); cc.SetNoise(nz, nv); cc.SetRowOffsets(fx, fg, DRv);
				std::vector<float> L; std::wstring why;
				int q = 0; double worst = 0; long long over = 0, cnt = 0; bool okAll = true;
				for (int k = 0; k < 20 && q < 4; k++)
				{
					const int res = cc.Add(SubOf(fr2[k], dz), 36000LL * k, L, nullptr, &why);
					if (k != idx[q]) continue;
					q++;
					char base[64]; sprintf_s(base, "%s_%s_%02d", c.tag, r.name, k);
					std::vector<float> Lr;
					if (res != 1 || !ReadAll(rv + L"Lout_" + std::wstring(base, base + strlen(base)) + L".f32", Lr) || Lr.size() != L.size())
					{ P("   %s: ERROR (result %d, vector %s, %ls)\n", base, res, Lr.empty() ? "not read" : "size", why.c_str()); okAll = false; continue; }
					double mx = 0; size_t at = 0; long long ov = 0, n1 = 0;
					for (size_t t = 0; t < L.size(); t++)
					{
						const double gr = floor(68.5 + 256.0 / DRv * (Lr[t] + ox[t / B2] + GAIN - 46.0) + 0.5);
						if (gr < 1 || gr > 254) continue;
						n1++;
						const double d = fabs((double)L[t] - Lr[t]);
						if (d > mx) { mx = d; at = t; }
						if (d > 0.05) ov++;
					}
					worst = (std::max)(worst, mx); over += ov; cnt += n1;
					P("   %-28s max |dL| %.5f dB (row %zu, beam %zu), > 0.05 dB: %lld of %lld px; rule part %.2f ms%s%ls\n", base, mx, at / B2, at % B2, ov, n1, cc.RuleMs(),
						cc.RuleNote().empty() ? "" : "; ", cc.RuleNote().c_str());
				}
				char what[200]; sprintf_s(what, "%s %s: C++ = Python, |dL| <= 0.05 dB (gray 1..254), max %.4f dB, %lld px over of %lld", c.tag, r.name, worst, over, cnt);
				Check(okAll && worst <= 0.05, what);
			}
			if (!strcmp(r.name, "vivo")) { vivoFr.swap(fr2); vivoOx = fx; vivoOg = fg; }
			(void)S2;
		}
		// time: one output (P of the new subframe + gate + warp + rule) on the in vivo subframes, 4 threads, 300 outputs (cyclic 3..19)
		if (vivoFr.size() >= 20)
		{
			P("   time of one output (compound + rule), %d x %d, 4 threads, in vivo subframes 3..19 cyclic, 300 outputs (subframe every 36 ms):\n", vivoFr[0].L, vivoFr[0].R);
			for (const Cfg& c : cfgs)
			{
				AciCompParams pr; pr.rule = c.rule; pr.gateTarget = c.target; pr.gateMax = c.gmax;
				AciCompound cc; cc.SetThreads(4); cc.Configure(pr, 10e6, 0.5f, 0.0f); cc.SetNoise(nz, nv); cc.SetRowOffsets(vivoOx, vivoOg, DRv);
				std::vector<float> L; std::wstring why;
				for (int k = 0; k < 6; k++) cc.Add(SubOf(vivoFr[k], dz), 36000LL * k, L, nullptr, &why);
				double sum = 0, mx = 0, rs = 0, parts[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }; const int N = 300;
				for (int k = 0; k < N; k++)
				{
					const double t0 = NowMs();
					cc.Add(SubOf(vivoFr[3 + (k % 17)], dz), 36000LL * (k + 6), L, nullptr, &why);
					const double t = NowMs() - t0; sum += t; mx = (std::max)(mx, t); rs += cc.RuleMs();
					for (int q = 0; q < 10; q++) parts[q] += cc.RuleParts()[q];
				}
				P("   %-11s mean %.2f ms, max %.2f ms (rule part mean %.2f ms: rows - warp, m, u / gray, base, 0.08 mm across %.2f; 0.08 mm along %.2f; SDK detector %.2f; "
					"pyramid %.2f = fill %.2f + subframe pyramids %.2f + reconstruction %.2f; output %.2f)\n",
					c.tag, sum / N, mx, rs / N, parts[0] / N, parts[1] / N, parts[3] / N, parts[4] / N, parts[6] / N, parts[7] / N, parts[8] / N, parts[5] / N);
				if (c.rule == ACI_RULE_PYRAMID_DB && c.target == ACI_GT_CENTER)
					for (int th : { 1, 8 })
					{
						cc.SetThreads(th); double s2 = 0;
						for (int k = 0; k < 40; k++) { const double t0 = NowMs(); cc.Add(SubOf(vivoFr[3 + (k % 17)], dz), 36000LL * (k + 400), L, nullptr, &why); s2 += NowMs() - t0; }
						P("   (information) %s with %d thread(s): mean %.2f ms\n", c.tag, th, s2 / 40);
					}
				if (c.rule != ACI_RULE_MEAN || c.target == ACI_GT_CENTER)
				{
					char what[160]; sprintf_s(what, "%s: compound + rule <= 10 ms mean per subframe (%.2f ms)", c.tag, sum / N);
					Check(sum / N <= 10.0, what);
				}
			}
		}
	}
	// 4) 22.12d motion compensation (TASK_artus_studio_compound_panel.md): C++ vs compound_mc.py (test_vectors_compound_mc), time
	{
		P("\n4) motion compensation (TASK_artus_studio_compound_panel.md): C++ vs Python (C:\\rx\\aci_chain\\compound_mc.py, vectors test_vectors_compound_mc),\n"
			"   motion_comp = 1, mc_search_mm 10, mc_min_corr 0.35, mc_refine 1; outputs after subframes 5, 8, 11, 19; |dL| <= 0.1 dB in >= 99 %% of the points with gray 1..254\n");
		const wchar_t* noiseFile = L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\noise_L15-7H40-A5_10MHz_High.csv";
		std::vector<double> nz, nv;
		{
			FILE* f = nullptr;
			if (!_wfopen_s(&f, noiseFile, L"r") && f)
			{
				char ln[512];
				while (fgets(ln, sizeof ln, f)) { if (ln[0] == '#' || ln[0] == 'z') continue; double a, b; if (sscanf_s(ln, "%lf,%lf", &a, &b) == 2) { nz.push_back(a); nv.push_back(b); } }
				fclose(f);
			}
		}
		const std::wstring rv = L"C:\\rx\\aci_chain\\test_vectors_compound_mc\\";
		struct Cfg { const char* tag; int rule, target; double gmax; } cfgs[3] = {
			{ "tracking", ACI_RULE_PYRAMID_DB, ACI_GT_CENTER, 1.0 }, { "mean_mc", ACI_RULE_MEAN, ACI_GT_CENTER, 1.0 }, { "sdk_mc", ACI_RULE_SDK_PYRAMID, ACI_GT_CENTER, 1.0 } };
		struct Rec { const char* name; const wchar_t* path; int ncfg; } recs[2] = {
			{ "vivo", L"C:\\rx\\recordings\\COMP1\\20.01.41_21-12-2026_L15-7H40-A5.bin", 3 },
			{ "leeds", L"C:\\rx\\recordings\\COMP1\\ArtUs_20261217\\17.50.11_17-12-2026_L15-7H40-A5-a10.bin", 1 } };
		const int idx[4] = { 5, 8, 11, 19 };
		const double GAIN = 52, DRv = 68;
		std::vector<Rf5Frame> vivoFr; std::vector<double> vivoOx, vivoOg;
		for (const Rec& r : recs)
		{
			std::vector<Rf5Frame> fr2;
			if (!ReadRf5(r.path, fr2, 20) || fr2.size() < 20) { P("   ERROR: cannot read 20 frames of %ls\n", r.path); g_fail++; continue; }
			const int B2 = fr2[0].R;
			std::vector<double> ox, og;
			const std::wstring wn(r.name, r.name + strlen(r.name));
			if (!ReadAll(rv + L"offx_" + wn + L".f64", ox) || !ReadAll(rv + L"offg_" + wn + L".f64", og) || (int)ox.size() != fr2[0].L || (int)og.size() != fr2[0].L)
			{ P("   ERROR: row offsets of %s not read\n", r.name); g_fail++; continue; }
			for (int ci = 0; ci < r.ncfg; ci++)
			{
				const Cfg& c = cfgs[ci];
				AciCompParams pr; pr.rule = c.rule; pr.gateTarget = c.target; pr.gateMax = c.gmax; pr.motionComp = true;
				AciCompound cc; cc.SetThreads(4); cc.Configure(pr, 10e6, 0.5f, 0.0f); cc.SetNoise(nz, nv); cc.SetRowOffsets(ox, og, DRv);
				std::vector<float> L; std::wstring why;
				int q = 0; double worst = 0, share = 1; long long over = 0, cnt = 0; bool okAll = true;
				for (int k = 0; k < 20 && q < 4; k++)
				{
					const int res = cc.Add(SubOf(fr2[k], dz), 36000LL * k, L, nullptr, &why);
					if (k != idx[q]) continue;
					q++;
					char base[64]; sprintf_s(base, "%s_%s_%02d", c.tag, r.name, k);
					std::vector<float> Lr;
					if (res != 1 || !ReadAll(rv + L"Lout_" + std::wstring(base, base + strlen(base)) + L".f32", Lr) || Lr.size() != L.size())
					{ P("   %s: ERROR (result %d, vector %s, %ls)\n", base, res, Lr.empty() ? "not read" : "size", why.c_str()); okAll = false; continue; }
					double mx = 0; size_t at = 0; long long ov = 0, n1 = 0;
					for (size_t t = 0; t < L.size(); t++)
					{
						const double gr = floor(68.5 + 256.0 / DRv * (Lr[t] + ox[t / B2] + GAIN - 46.0) + 0.5);
						if (gr < 1 || gr > 254) continue;
						n1++;
						const double d = fabs((double)L[t] - Lr[t]);
						if (d > mx) { mx = d; at = t; }
						if (d > 0.1) ov++;
					}
					worst = (std::max)(worst, mx); over += ov; cnt += n1;
					P("   %-22s compensated %s, corr %.3f, shift %+.3f / %+.3f mm; max |dL| %.4f dB (row %zu, beam %zu), > 0.1 dB: %lld of %lld px (%.3f %%)\n",
						base, cc.McActive() ? "yes" : "NO", cc.McCorr(), cc.McDxMm(), cc.McDzMm(), mx, at / B2, at % B2, ov, n1, n1 ? 100.0 * ov / n1 : 0.0);
				}
				share = cnt ? 1.0 - (double)over / cnt : 0.0;
				char what[220]; sprintf_s(what, "%s %s: C++ = Python, |dL| <= 0.1 dB in >= 99 %% (gray 1..254): %.4f %% (max %.4f dB)", c.tag, r.name, 100.0 * share, worst);
				Check(okAll && share >= 0.99, what);
			}
			if (!strcmp(r.name, "vivo")) { vivoFr.swap(fr2); vivoOx = ox; vivoOg = og; }
		}
		if (vivoFr.size() >= 20)
		{
			P("   time of one output with motion compensation (Tracking: pyramid_db, center, motion_comp 1), %d x %d, 4 threads, in vivo subframes 3..19 cyclic, 300 outputs:\n", vivoFr[0].L, vivoFr[0].R);
			AciCompParams pr; pr.rule = ACI_RULE_PYRAMID_DB; pr.gateTarget = ACI_GT_CENTER; pr.motionComp = true;
			AciCompound cc; cc.SetThreads(4); cc.Configure(pr, 10e6, 0.5f, 0.0f); cc.SetNoise(nz, nv); cc.SetRowOffsets(vivoOx, vivoOg, DRv);
			std::vector<float> L; std::wstring why;
			for (int k = 0; k < 6; k++) cc.Add(SubOf(vivoFr[k], dz), 36000LL * k, L, nullptr, &why);
			double sum = 0, mx = 0, mcs = 0, r0 = 0, r1 = 0, ro = 0; int nmc = 0; const int N = 300;
			for (int k = 0; k < N; k++)
			{
				const double t0 = NowMs();
				cc.Add(SubOf(vivoFr[3 + (k % 17)], dz), 36000LL * (k + 6), L, nullptr, &why);
				const double t = NowMs() - t0; sum += t; mx = (std::max)(mx, t); mcs += cc.McMs(); nmc += cc.McActive() ? 1 : 0;
				if (cc.McActive()) { r0 += cc.RuleParts()[0]; r1 += cc.RuleParts()[1]; ro += cc.RuleMs() - cc.RuleParts()[0] - cc.RuleParts()[1]; }
			}
			P("   tracking   mean %.2f ms, max %.2f ms per subframe (motion part mean %.2f ms); compensated outputs %d of %d\n", sum / N, mx, mcs / N, nmc, N);
			if (nmc)
				P("   compensated output parts, mean ms: per subframe refinement + misregistration maps %.2f, row pass (source sampling, weights, lo sums) %.2f, "
					"lo images + pyramid + output %.2f; the rest (P, gate after the shift, motion grid images, estimate) %.2f\n",
					r0 / nmc, r1 / nmc, ro / nmc, sum / N - (r0 + r1 + ro) / nmc);
			char what[160]; sprintf_s(what, "motion compensation: total <= 28 ms mean per subframe (%.2f ms)", sum / N);
			Check(sum / N <= 28.0, what);
			for (int th : { 1, 8 })
			{
				cc.SetThreads(th); double s2 = 0;
				for (int k = 0; k < 40; k++) { const double t0 = NowMs(); cc.Add(SubOf(vivoFr[3 + (k % 17)], dz), 36000LL * (k + 400), L, nullptr, &why); s2 += NowMs() - t0; }
				P("   (information) tracking with %d thread(s): mean %.2f ms\n", th, s2 / 40);
			}
		}
	}
	P("\nRESULT: %s (failures %d)\n", g_fail ? "FAILED" : "ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
