// fa_order.cpp - checks 3, 4, 5, 6, 8 of C:\rx\TASK_artus_studio_fa_order.md (frame averaging before LCC, dB, native I+Q grid).
// Same EdanChain.cpp / FrameAvg.cpp as ArtUs Studio. Recording 10.12 (20 I+Q frames 2075 x 384, cycled), 33 frames/s time stamps.
//   3) Traditional, order before_lcc: step of L 40 -> 60 dB on the native grid, frame intervals +-10 %, 33 and 60 frames/s; tau from the response.
//   4) Adaptive, still scene: 60 frames -> dump of the FA input (L) and output (averaged L) -> fa_offline --float (EFA2) compares bitwise.
//   5) Adaptive with motion (synthetic, from the same frames), 5 segments x 20 frames: rest, across 1 line/frame, across 3 lines/frame,
//      depth 5 samples/frame, rest. Per segment: share of samples with motion, mean / min / max weight of the new frame. Dump for fa_offline.
//   6) The same sequence at DR 60 and DR 90: averaged L bitwise the same (FA state does not depend on DR).
//   8) before_lcc vs after_gray (Adaptive, LCC return_bright): sigma dB, asymmetry, share of dips (< -10 dB from the local mean),
//      zone 30-38 mm, segments "rest" and "across 1 line".
// fa_order.exe <out dir>
#include "EdanChain.h"
#include "recio.h"
#include <cstdio>
#include <cmath>
#include <chrono>
#include <windows.h>

static int g_fails = 0;

#pragma pack(push, 1)
struct EfaHdr { char magic[4]; int32_t frames, nx, nz; double tauS, thr, thrLevels, winMm; int32_t sigmaPct, mode; double dxMm, dzMm; };
#pragma pack(pop)

static const int L = 2075, R = 384;
static const double DZ = 0.01925, DX = 0.1;

// shifted copy of a device frame: content moves by sx beams and sz samples (edge samples repeated)
static void Shift(const std::vector<int16_t>& src, int pitch, int sx, int sz, std::vector<int16_t>& dst)
{
	dst.assign(src.size(), 0);
	for (int c = 0; c < R; c++)
	{
		const int cs = (std::min)((std::max)(c - sx, 0), R - 1);
		for (int l = 0; l < L; l++)
		{
			const int ls = (std::min)((std::max)(l - sz, 0), L - 1);
			dst[(size_t)c * pitch + 2 + 2 * l] = src[(size_t)cs * pitch + 2 + 2 * ls];
			dst[(size_t)c * pitch + 3 + 2 * l] = src[(size_t)cs * pitch + 3 + 2 * ls];
		}
	}
}

static EdanInput DevIn(const std::vector<int16_t>& d, int pitch)
{
	EdanInput in; in.I = d.data() + 2; in.Q = d.data() + 3; in.beamStride = pitch; in.sampleStride = 2; in.L = L; in.R = R; in.dzMm = DZ; in.dxMm = DX;
	return in;
}

static unsigned long long Fnv(const void* p, size_t n)
{
	const unsigned char* b = (const unsigned char*)p; unsigned long long h = 1469598103934665603ULL;
	for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ULL; }
	return h;
}

// motion sequence: 5 segments x 20 frames
static const char* kSeg[5] = { "rest", "across 1 line/frame (0.1 mm, 3.3 mm/s)", "across 3 lines/frame (0.3 mm, 10 mm/s)", "depth 5 samples/frame (0.096 mm)", "rest again" };
static void SeqShift(int i, int& sx, int& sz)
{
	const int s = i / 20, j = i % 20;
	sx = 0; sz = 0;
	if (s == 1) sx = j + 1;
	else if (s == 2) sx = 20 + 3 * (j + 1);
	else if (s == 3) { sx = 80; sz = 5 * (j + 1); }
	else if (s == 4) { sx = 80; sz = 100; }
}

static void WriteEfa2(const std::wstring& f, int frames, const EdanFaParams& fp, std::FILE** fi)
{
	EfaHdr h{}; memcpy(h.magic, "EFA2", 4); h.frames = frames; h.nx = L; h.nz = R;
	const FaParams a = fp.AdParams(0);
	h.tauS = a.tauS; h.thr = a.thr; h.thrLevels = a.thrLevels; h.winMm = a.winMm; h.sigmaPct = a.sigmaPct; h.mode = a.mode; h.dxMm = DZ; h.dzMm = DX;
	_wfopen_s(fi, f.c_str(), L"wb");
	if (*fi) fwrite(&h, sizeof(h), 1, *fi);
}

// statistics of an 8-bit raster [nz][nx] in dB (g * DR / 256) in the zone z0..z1 mm, central 80 % of the width:
// d = v - local mean (box 2 x 2 mm); sigma, skewness, share of d < -10 dB; clipped (0 or 255) samples counted and left out
struct ZoneSt { double sigma = 0, skew = 0, dips = 0, clip = 0; long long n = 0; };
static ZoneSt Zone(const std::vector<uint8_t>& rm, int nz, int nx, double dzO, double dxO, double dr, double z0, double z1)
{
	ZoneSt s;
	const int k0 = (int)std::lround(z0 / dzO), k1 = (std::min)(nz, (int)std::lround(z1 / dzO));
	const int j0 = nx / 10, j1 = nx - nx / 10;
	const int hz = (std::max)(1, (int)std::lround(1.0 / dzO)), hx = (std::max)(1, (int)std::lround(1.0 / dxO));
	double s1 = 0, s2 = 0, s3 = 0; long long n = 0, dip = 0, cl = 0;
	for (int k = k0; k < k1; k++)
		for (int j = j0; j < j1; j++)
		{
			const int g = rm[(size_t)k * nx + j];
			if (g == 0 || g == 255) { cl++; continue; }
			double m = 0; int c = 0;
			for (int a = (std::max)(0, k - hz); a <= (std::min)(nz - 1, k + hz); a++)
				for (int b = (std::max)(0, j - hx); b <= (std::min)(nx - 1, j + hx); b++) { m += rm[(size_t)a * nx + b]; c++; }
			const double d = (g - m / c) * dr / 256.0;
			s1 += d; s2 += d * d; s3 += d * d * d; n++; if (d < -10.0) dip++;
		}
	if (n > 2)
	{
		const double mu = s1 / n, var = s2 / n - mu * mu, sd = std::sqrt((std::max)(var, 1e-12));
		s.sigma = sd; s.skew = (s3 / n - 3 * mu * var - mu * mu * mu) / (sd * sd * sd); s.dips = 100.0 * dip / n;
	}
	s.clip = 100.0 * cl / (double)((std::max)(1LL, (long long)(k1 - k0) * (j1 - j0))); s.n = n;
	return s;
}

int wmain(int argc, wchar_t** argv)
{
	const std::wstring od = argc > 1 ? argv[1] : L"C:\\rx\\results\\fa_order";
	const std::wstring dd = argc > 2 ? argv[2] : L"C:\\rx\\rfdc_src\\tools\\fa_order\\dumps";
	CreateDirectoryW(od.c_str(), NULL); CreateDirectoryW(dd.c_str(), NULL);
	std::vector<std::vector<int16_t>> fr; int pitch = 0;
	if (!RioLoad(kRioRec, L, R, fr, pitch)) { printf("ERROR: recording\n"); return 2; }
	EdanProfile cal, tgt; std::wstring err;
	if (!cal.Load(kRioCal, &err) || !tgt.Load(kRioTgt, &err)) { printf("ERROR: profiles\n"); return 2; }
	printf("recording 10.12: %zu I+Q frames %dx%d (cycled), dz %.5f mm, dx %.3f mm; FA input L = 20*lg(|I+jQ|+0.5) dB\n", fr.size(), L, R, DZ, DX);

	// ---- 3) traditional, before_lcc: step of L 40 -> 60 dB ----
	{
		printf("\n3) Traditional, order before_lcc: step of L 40 -> 60 dB on a native grid 64 x 32, intervals +-10 %%; tau = -t / ln(1 - r), r = 0.1..0.95 (float averaged L)\n");
		printf("| mode | tau set, ms | frames/s | points | tau measured, ms | deviation, %% | result |\n|---|---|---|---|---|---|---|\n");
		const int sl = 64, sr = 32; const size_t n = (size_t)sl * sr;
		for (int fps : { 33, 60 })
		for (int m = EDAN_FA_TRAD1; m <= EDAN_FA_TRAD3; m++)
		{
			EdanFaParams fp; fp.mode = m; fp.order = EDAN_FA_BEFORE_LCC; EdanFa fa; fa.SetParams(fp);
			std::vector<float> x(n);
			const double dt = 1e6 / fps; long long t = 1000000, tStep0 = 0;
			double sum = 0; int cnt = 0;
			for (int i = 0; i < 60; i++)
			{
				if (i > 0) t += (long long)(dt * (1.0 + 0.1 * (((i * 7) % 5) - 2) / 2.0));
				const float v = i < 10 ? 40.f : 60.f;
				if (i == 9) tStep0 = t;
				std::fill(x.begin(), x.end(), v);
				fa.ProcessL(x.data(), sl, sr, DZ, DX, t);
				if (i >= 10) { const double r = (x[0] - 40.0) / 20.0; if (r >= 0.1 && r <= 0.95) { sum += -(t - tStep0) / 1000.0 / std::log(1.0 - r); cnt++; } }
			}
			const double tauSet = fp.tauMs[m - EDAN_FA_TRAD1], tauM = cnt ? sum / cnt : 0, dev = 100.0 * (tauM - tauSet) / tauSet;
			const bool ok = cnt > 0 && std::fabs(dev) <= 5.0;
			if (!ok) g_fails++;
			printf("| trad%d | %g | %d | %d | %.2f | %+.2f | %s |\n", m, tauSet, fps, cnt, tauM, dev, ok ? "OK" : "FAILED");
		}
	}

	EdanParams pBase; pBase.lcc.on = true; pBase.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; pBase.lcc.kneeDb = 13; pBase.lcc.windowMm = 2.5; pBase.lcc.detailDr = 94;
	pBase.lcc.k = pBase.lcc.c.KFor(60, 94);
	EdanFaParams fpA; fpA.mode = EDAN_FA_ADAPTIVE; fpA.order = EDAN_FA_BEFORE_LCC;     // defaults: tau 0.20 s, 2.34 dB, 1.00 mm
	const FaParams ap = fpA.AdParams(0);
	printf("\nAdaptive before_lcc: tau %.2f s, threshold %.2f dB = %.4f levels (1 level = %.6f dB, x256 = round((L + %.2f) * %.2f)), window %.2f mm -> %d samples x %d beams\n",
		fpA.tauAdS, fpA.thrAdDb, ap.thrLevels, 1.0 / FA_DB_LEVELS, (double)FA_DB_OFFSET, (double)FA_DB_X256, fpA.winAdMm, (int)std::lround(1.0 / DZ), (int)std::lround(1.0 / DX));

	// ---- 4) adaptive, still scene, 60 frames: dump for fa_offline ----
	{
		EdanFa fa; fa.SetParams(fpA);
		EdanChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(4);
		std::vector<float> lv; ch.KeepLevel(&lv);
		std::FILE* fi = nullptr; std::FILE* fo = nullptr;
		WriteEfa2(dd + L"\\still60.efa", 60, fpA, &fi);
		_wfopen_s(&fo, (dd + L"\\still60.efo2").c_str(), L"wb");
		double mot = 0, km = 0;
		for (int i = 0; i < 60; i++)
		{
			const long long t = 1000000 + 30200LL * i;
			std::vector<uint8_t> o, oT; int nz, nx;
			ch.Render(DevIn(fr[i % fr.size()], pitch), pBase, o, nz, nx, &oT, nullptr, &fa, t);
			if (fi) { fwrite(&t, 8, 1, fi); fwrite(lv.data(), sizeof(float), lv.size(), fi); }
			if (fo) fwrite(fa.AvgL().data(), sizeof(float), fa.AvgL().size(), fo);
			if (i >= 1) { const FaStats s = fa.AdStats(); mot += s.motionPct; km += s.kMean; }
		}
		if (fi) fclose(fi); if (fo) fclose(fo);
		const FaStats s = fa.AdStats();
		printf("\n4) Adaptive, still scene: 60 frames, dump %s\\still60.efa (FA input L) / still60.efo2 (averaged L); frames 2-60: motion %.2f %%, mean weight %.4f; last frame kmin (rest) %.4f\n",
			std::string(dd.begin(), dd.end()).c_str(), mot / 59, km / 59, s.kmin);
	}

	// ---- 5) + 6) + 8): motion sequence ----
	struct Run { std::vector<unsigned long long> h; std::vector<FaStats> st; std::vector<std::vector<uint8_t>> rm; int nz = 0, nx = 0; double dzO = 0, dxO = 0; double faMs = 0; };
	auto runSeq = [&](int order, double dr, bool dump, int mode) -> Run
	{
		Run r;
		EdanFaParams fp = fpA; fp.order = order; fp.mode = mode;
		EdanFa fa; fa.SetParams(fp);
		EdanChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(4);
		std::vector<float> lv; if (dump) ch.KeepLevel(&lv);
		EdanParams p = pBase; p.dr = dr; p.lcc.k = p.lcc.c.KFor(dr, p.lcc.detailDr);
		std::FILE* fi = nullptr; std::FILE* fo = nullptr;
		if (dump) { WriteEfa2(dd + L"\\motion100.efa", 100, fp, &fi); _wfopen_s(&fo, (dd + L"\\motion100.efo2").c_str(), L"wb"); }
		std::vector<int16_t> sh;
		for (int i = 0; i < 100; i++)
		{
			int sx, sz; SeqShift(i, sx, sz);
			Shift(fr[i % fr.size()], pitch, sx, sz, sh);
			const long long t = 1000000 + 30200LL * i;
			std::vector<uint8_t> o, oT; int nz, nx;
			ch.Render(DevIn(sh, pitch), p, o, nz, nx, &oT, nullptr, mode == EDAN_FA_OFF ? nullptr : &fa, t);
			r.faMs += ch.LastFaMs();
			if (order == EDAN_FA_BEFORE_LCC && mode != EDAN_FA_OFF) r.h.push_back(Fnv(fa.AvgL().data(), fa.AvgL().size() * sizeof(float)));
			r.st.push_back(fa.AdStats());
			r.rm.push_back(o); r.nz = nz; r.nx = nx; r.dzO = ch.OutDzMm(); r.dxO = ch.OutDxMm();
			if (fi) { fwrite(&t, 8, 1, fi); fwrite(lv.data(), sizeof(float), lv.size(), fi); }
			if (fo) fwrite(fa.AvgL().data(), sizeof(float), fa.AvgL().size(), fo);
		}
		if (fi) fclose(fi); if (fo) fclose(fo);
		return r;
	};
	const Run b60 = runSeq(EDAN_FA_BEFORE_LCC, 60, true, EDAN_FA_ADAPTIVE);
	printf("\n5) Adaptive before_lcc with motion (synthetic: frames of 10.12 shifted; content moves by sx beams, sz samples, edges repeated), DR 60, LCC return_bright\n");
	printf("   dump %s\\motion100.efa / motion100.efo2 for fa_offline --float\n", std::string(dd.begin(), dd.end()).c_str());
	printf("| segment | frames | motion, %% of samples (mean / max) | mean weight k (mean over frames) | k min | k max | kmin at rest |\n|---|---|---|---|---|---|---|\n");
	for (int s = 0; s < 5; s++)
	{
		double mm = 0, mx = 0, km = 0, klo = 1, khi = 0, kr = 0; int n = 0;
		for (int i = s * 20; i < s * 20 + 20; i++)
		{
			if (i == 0) continue;      // first frame: taken as is
			const FaStats& t = b60.st[i];
			mm += t.motionPct; mx = (std::max)(mx, t.motionPct); km += t.kMean; klo = (std::min)(klo, t.kLo); khi = (std::max)(khi, t.kHi); kr += t.kmin; n++;
		}
		printf("| %s | %d-%d | %.2f / %.2f | %.4f | %.4f | %.4f | %.4f |\n", kSeg[s], s * 20 + 1, s * 20 + 20, mm / n, mx, km / n, klo, khi, kr / n);
	}
	{
		FILE* f = nullptr; _wfopen_s(&f, (od + L"\\motion_frames_before_lcc.csv").c_str(), L"wb");
		if (f)
		{
			fprintf(f, "frame,segment,shift_beams,shift_samples,motion_pct,k_mean,k_min,k_max,kmin_rest\n");
			for (int i = 0; i < 100; i++) { int sx, sz; SeqShift(i, sx, sz); const FaStats& t = b60.st[i]; fprintf(f, "%d,%d,%d,%d,%.4f,%.5f,%.5f,%.5f,%.5f\n", i + 1, i / 20 + 1, sx, sz, t.motionPct, t.kMean, t.kLo, t.kHi, t.kmin); }
			fclose(f);
		}
	}

	// 6) DR independence
	{
		const Run b90 = runSeq(EDAN_FA_BEFORE_LCC, 90, false, EDAN_FA_ADAPTIVE);
		int same = 0;
		for (int i = 0; i < 100; i++) same += b60.h[i] == b90.h[i];
		const bool ok = same == 100;
		if (!ok) g_fails++;
		printf("\n6) DR independence: the same 100 frames at DR 60 and DR 90 (k = DR / Detail DR: 0.64 and 0.96): averaged L (FA state) bitwise the same in %d of 100 frames -> %s\n", same, ok ? "OK" : "FAILED");
	}

	// 8) order comparison
	{
		const Run a60 = runSeq(EDAN_FA_AFTER_GRAY, 60, false, EDAN_FA_ADAPTIVE);
		const Run o60 = runSeq(EDAN_FA_BEFORE_LCC, 60, false, EDAN_FA_OFF);
		printf("\n8) Order comparison, Adaptive, LCC return_bright (k %.2f, knee 13 dB, window 2.5 mm), G 46, DR 60; zone 30-38 mm, central 80 %% of the width;\n", pBase.lcc.k);
		printf("   d = gray in dB minus local mean (box 2 x 2 mm); mean over the last 10 frames of the segment (frames 11-20 and 31-40); 0 / 255 left out\n");
		printf("| segment | chain | sigma, dB | asymmetry (skewness) | dips < -10 dB, %% | clipped, %% |\n|---|---|---|---|---|---|\n");
		const Run* rs[3] = { &o60, &b60, &a60 }; const char* rn[3] = { "no FA (one frame)", "before_lcc", "after_gray" };
		for (int s : { 0, 1 })
			for (int q = 0; q < 3; q++)
			{
				ZoneSt m;
				for (int i = s * 20 + 10; i < s * 20 + 20; i++)
				{
					const ZoneSt z = Zone(rs[q]->rm[i], rs[q]->nz, rs[q]->nx, rs[q]->dzO, rs[q]->dxO, 60, 30, 38);
					m.sigma += z.sigma / 10; m.skew += z.skew / 10; m.dips += z.dips / 10; m.clip += z.clip / 10;
				}
				printf("| %s | %s | %.2f | %+.3f | %.3f | %.2f |\n", s == 0 ? "rest" : "across 1 line/frame", rn[q], m.sigma, m.skew, m.dips, m.clip);
			}
		printf("   FA part of the frame time over 100 frames: before_lcc %.2f ms, after_gray %.2f ms (average)\n", b60.faMs / 100, a60.faMs / 100);
	}
	printf("\nfa_order: %s (errors %d)\n", g_fails ? "ERRORS" : "ALL CHECKS PASSED", g_fails);
	return g_fails ? 1 : 0;
}
