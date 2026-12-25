// 25.12 (TASK_artus_studio_noise.md, item 5): time of the Intake stages of AciCompound in Tracking (motion compensation) for 384 / 96 / 64 beams
// and the variants of thinning at a subframe rate of 90/s, on COMP1 20.01.41 (18 subframes, 3 angles), timestamps 11.1 ms apart:
//   all   - every subframe taken (as now);
//   sets  - every second set of angles taken whole (3 subframes), the other set not given to the compound (dt of the estimate = 2 cycles);
// For each: Intake mean / 95 %, stages P / motion grid / search, estimates accepted, mean |speed| of the estimates.
// trk_rate.exe -> trk_rate_out.txt
#include <cstdio>
#include <cmath>
#include <vector>
#include <memory>
#include <algorithm>
#include <string>
#include <chrono>
#include "AciChain.h"
#include "AciCompound.h"
#include "AciSimd.h"

struct Fr { std::vector<int16_t> buf; int pitch = 0; int L = 0, R = 0; double z0 = 0, ang = 0; std::vector<double> bx; };

int main()
{
	const char* rec = "C:\\rx\\recordings\\COMP1\\20.01.41_21-12-2026_L15-7H40-A5.bin";
	FILE* fp = nullptr; fopen_s(&fp, rec, "rb"); if (!fp) { printf("cannot open %s\n", rec); return 2; }
	fseek(fp, 0, SEEK_END); const long fsz = ftell(fp); fseek(fp, 0, SEEK_SET);
	std::vector<char> rd(fsz); fread(rd.data(), 1, fsz, fp); fclose(fp);
	std::vector<Fr> fr;
	size_t off = 6;
	while (off + 52 <= rd.size() && fr.size() < 18)
	{
		const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
		const int L = A[7], R = A[8];
		if (A[10] != 32 || A[4] != 4) break;
		const int32_t* pos = (const int32_t*)(rd.data() + off); off += 16 * (size_t)R;
		const int16_t* x = (const int16_t*)(rd.data() + off); off += 4 * (size_t)L * R;
		if (off > rd.size()) break;
		Fr f; f.L = L; f.R = R; f.pitch = 2 * (L + 2); f.buf.assign((size_t)f.pitch * R, 0); f.z0 = A[11]; f.ang = pos[2] / 1e6;
		for (int c = 0; c < R; c++) for (int l = 0; l < L; l++) { f.buf[(size_t)c * f.pitch + 2 + 2 * l] = x[(size_t)c * L + l]; f.buf[(size_t)c * f.pitch + 3 + 2 * l] = x[(size_t)L * R + (size_t)c * L + l]; }
		f.bx.resize(R); for (int c = 0; c < R; c++) f.bx[c] = pos[3 * c] / 10.0 / 100.0;
		fr.push_back(std::move(f));
	}
	if (fr.size() < 18) { printf("record too short\n"); return 2; }
	AciProfile np; std::wstring err;
	np.Load(L"C:\\rx\\calib\\L15-7H40-A5\\9X-015\\20261221_192213\\noise_L15-7H40-A5_10MHz_High.csv", &err);
	FILE* o = nullptr; fopen_s(&o, "C:\\rx\\rfdc_src\\tools\\trk_rate\\trk_rate_out.txt", "w");
	auto P = [&](const char* fmt, auto... a) { printf(fmt, a...); if (o) { fprintf(o, fmt, a...); fflush(o); } };
	P("trk_rate (TASK_artus_studio_noise.md, item 5): AciCompound Tracking (mc_axial_avg 3, axial_avg 2, 8 threads), COMP1 20.01.41 looped 600 subframes, 11.1 ms apart, %ls\n", AciSimdName());
	P("modes: all - every subframe, shift estimated on every one; sets - every second set of angles taken whole; est - every subframe taken, shift estimated on every second set\n");
	P("%-5s %-5s | %6s %6s %6s %6s %6s %7s | %7s %7s | %8s %9s | %6s %8s\n", "beams", "mode", "taken", "in avg", "in 95", "P", "grid", "search", "est", "acc %", "|v| mm/s", "out avg ms", "outs", "comp. %");
	for (int nb : { 384, 96, 64 })
	{
		const int st = 384 / nb;
		for (int mode = 0; mode < 3; mode++)
		{
			AciCompound c; c.SetThreads(8);
			if (mode == 2) c.SetMcEstEvery(2);     // "est": every subframe taken, shift estimated on every second set
			AciCompParams cp; cp.gate = true; cp.rule = ACI_RULE_PYRAMID_DB; cp.gateTarget = ACI_GT_CENTER; cp.gateMax = 1.0; cp.motionComp = true; cp.geom = ACI_COMP_CORRECTED;
			cp.mcAxialAvg = 3;
#ifdef ACI_HAS_AXIAL_AVG
			cp.axialAvg = 2;
#endif
			c.Configure(cp, 10e6, 1.0f, 0.5f);
			if (np.Valid()) c.SetNoise(np.z, np.v);
			std::vector<double> in, sP, sG, sS, outs; int est = 0, acc = 0; double vsum = 0; int vn = 0, nOut = 0, nMc = 0;
			std::vector<float> xo;
			for (int k = 0; k < 600; k++)
			{
				const int set = k / 3;
				if (mode == 1 && (set & 1)) continue;          // every second set of angles, whole
				const Fr& f = fr[k % 18];
				std::vector<int16_t> b((size_t)f.pitch * (f.R / st));
				std::vector<double> bx(f.R / st);
				for (int cc = 0; cc < f.R / st; cc++) { memcpy(b.data() + (size_t)cc * f.pitch, f.buf.data() + (size_t)(cc * st) * f.pitch, 2 * (size_t)f.pitch); bx[cc] = f.bx[(size_t)cc * st]; }
				AciCompSub s; s.I = b.data() + 2; s.Q = b.data() + 3; s.beamStride = f.pitch; s.sampleStride = 2; s.S = f.L; s.B = f.R / st;
				s.dzMm = 25e-9 * 1540.0 / 2.0 * 1000.0; s.z0Mm = f.z0; s.x0Mm = bx[0]; s.xStepMm = (bx.back() - bx[0]) / (bx.size() - 1); s.angleRad = f.ang; s.beamX = bx.data();
				const long long tUs = (long long)(k * 11100.0);
				std::wstring why;
				if (c.Intake(s, tUs, &why) < 0) continue;
				if (k >= 60) { in.push_back(c.IntakeMs()); sP.push_back((std::max)(0.0, c.StageMs(AciCompound::ST_P))); sG.push_back((std::max)(0.0, c.StageMs(AciCompound::ST_MC_GRID))); sS.push_back((std::max)(0.0, c.StageMs(AciCompound::ST_MC_SEARCH))); }
				if (c.StageMs(AciCompound::ST_MC_SEARCH) >= 0 && k >= 60) { est++; if (c.McCorr() >= 0 && c.McAccepted()) { acc++; vsum += c.McSpeedMmS(); vn++; } }
				if (c.OutputReady(&why) == 1 && c.Output(xo, nullptr, &why) == 1 && k >= 60) { outs.push_back(c.OutputMs()); nOut++; if (c.McActive()) nMc++; }
			}
			auto mean = [](const std::vector<double>& v) { double t = 0; for (double x : v) t += x; return v.empty() ? 0.0 : t / v.size(); };
			auto p95 = [](std::vector<double> v) { if (v.empty()) return 0.0; std::sort(v.begin(), v.end()); return v[(size_t)std::floor(0.95 * (v.size() - 1) + 0.5)]; };
			P("%-5d %-5s | %6zu %6.2f %6.2f %6.2f %6.2f %7.2f | %7d %7.1f | %8.1f %9.2f | %6d %8.1f\n", nb, mode == 1 ? "sets" : mode == 2 ? "est" : "all", in.size(), mean(in), p95(in), mean(sP), mean(sG),
				mean(sS), est, est ? 100.0 * acc / est : 0.0, vn ? vsum / vn : 0.0, mean(outs), nOut, nOut ? 100.0 * nMc / nOut : 0.0);
		}
	}
	// Synthetic continuous motion (the loop of 6 cycles above jumps at every wrap, so tracking engages rarely): the first subframe of every
	// angle, its samples shifted along the beam by z(t) / dz (integer), z(t) a triangle +-A mm at speed V; window of L - 2 A / dz - 8 samples.
	// Truth: |vz| = V. Reported: estimates, accepted %, compensated outputs %, mean | |v_est| - V | of the accepted estimates.
	P("\nsynthetic axial motion (triangle), 11.1 ms per subframe, 1800 subframes (20 s), first 90 not counted\n");
	P("%-5s %-6s %-5s | %6s %6s | %7s %7s %8s | %10s %10s\n", "beams", "V mm/s", "mode", "in avg", "in 95", "est", "acc %", "comp. %", "|v| mean", "|v|-V mean");
	const double dz = 25e-9 * 1540.0 / 2.0 * 1000.0;
	for (int nb : { 96, 64 })
		for (double V : { 10.0, 30.0 })
			for (int mode = 0; mode < 3; mode++)
			{
				const int st = 384 / nb, B = 384 / st;
				const double Amp = 2.0;
				const int sMax = (int)std::ceil(Amp / dz) + 2, Lw = fr[0].L - 2 * sMax - 4;
				AciCompound c; c.SetThreads(8);
				if (mode == 2) c.SetMcEstEvery(2);
				AciCompParams cp; cp.gate = true; cp.rule = ACI_RULE_PYRAMID_DB; cp.gateTarget = ACI_GT_CENTER; cp.gateMax = 1.0; cp.motionComp = true; cp.geom = ACI_COMP_CORRECTED;
				cp.mcAxialAvg = 3;
#ifdef ACI_HAS_AXIAL_AVG
				cp.axialAvg = 2;
#endif
				c.Configure(cp, 10e6, 1.0f, 0.5f);
				if (np.Valid()) c.SetNoise(np.z, np.v);
				std::vector<double> in; int est = 0, acc = 0, nOut = 0, nMc = 0; double vs = 0, ve = 0; int vn = 0;
				std::vector<float> xo;
				const int pitch = 2 * (Lw + 2);
				for (int k = 0; k < 1800; k++)
				{
					if (mode == 1 && ((k / 3) & 1)) continue;
					const Fr& f = fr[k % 3];
					const double t = k * 0.0111, per = 4.0 * Amp / V;
					const double ph = std::fmod(t, per) / per;
					const double z = ph < 0.5 ? -Amp + 4.0 * Amp * ph : 3.0 * Amp - 4.0 * Amp * ph;
					const int sh = sMax + (int)std::lround(z / dz);
					std::vector<int16_t> b((size_t)pitch * B);
					std::vector<double> bx(B);
					for (int cc = 0; cc < B; cc++)
					{
						const int16_t* src = f.buf.data() + (size_t)(cc * st) * f.pitch;
						for (int l = 0; l < Lw; l++) { b[(size_t)cc * pitch + 2 + 2 * l] = src[2 + 2 * (l + sh)]; b[(size_t)cc * pitch + 3 + 2 * l] = src[3 + 2 * (l + sh)]; }
						bx[cc] = f.bx[(size_t)cc * st];
					}
					AciCompSub s; s.I = b.data() + 2; s.Q = b.data() + 3; s.beamStride = pitch; s.sampleStride = 2; s.S = Lw; s.B = B;
					s.dzMm = dz; s.z0Mm = f.z0; s.x0Mm = bx[0]; s.xStepMm = (bx.back() - bx[0]) / (B - 1); s.angleRad = f.ang; s.beamX = bx.data();
					std::wstring why;
					if (c.Intake(s, (long long)(k * 11100.0), &why) < 0) continue;
					const bool cnt = k >= 90;
					if (cnt) in.push_back(c.IntakeMs());
					if (cnt && c.StageMs(AciCompound::ST_MC_SEARCH) >= 0) { est++; if (c.McAccepted()) { acc++; vs += c.McSpeedMmS(); ve += std::fabs(c.McSpeedMmS() - V); vn++; } }
					if (c.OutputReady(&why) == 1 && c.Output(xo, nullptr, &why) == 1 && cnt) { nOut++; if (c.McActive()) nMc++; }
				}
				auto mean = [](const std::vector<double>& v) { double tt = 0; for (double x : v) tt += x; return v.empty() ? 0.0 : tt / v.size(); };
				auto p95 = [](std::vector<double> v) { if (v.empty()) return 0.0; std::sort(v.begin(), v.end()); return v[(size_t)std::floor(0.95 * (v.size() - 1) + 0.5)]; };
				P("%-5d %-6.0f %-5s | %6.2f %6.2f | %7d %7.1f %8.1f | %10.2f %10.2f\n", nb, V, mode == 1 ? "sets" : mode == 2 ? "est" : "all", mean(in), p95(in), est,
					est ? 100.0 * acc / est : 0.0, nOut ? 100.0 * nMc / nOut : 0.0, vn ? vs / vn : 0.0, vn ? ve / vn : 0.0);
			}
	if (o) fclose(o);
	return 0;
}
