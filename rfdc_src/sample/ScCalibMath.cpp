// ScCalibMath.cpp - see ScCalibMath.h (18.12.2026).
#include "ScCalibMath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <map>
#include <set>
#include <windows.h>

namespace ScCal
{
	static double MedianV(std::vector<double>& v)
	{
		if (v.empty()) return 0;
		const size_t h = v.size() / 2;
		std::nth_element(v.begin(), v.begin() + h, v.end());
		double m = v[h];
		if ((v.size() & 1) == 0) { m = 0.5 * (m + *std::max_element(v.begin(), v.begin() + h)); }
		return m;
	}
	static float MedianF(std::vector<float>& v)
	{
		if (v.empty()) return 0;
		const size_t h = v.size() / 2;
		std::nth_element(v.begin(), v.begin() + h, v.end());
		float m = v[h];
		if ((v.size() & 1) == 0) { m = 0.5f * (m + *std::max_element(v.begin(), v.begin() + h)); }
		return m;
	}
	// moving average, window n, reflect edges (as scipy uniform_filter1d)
	static void Box1(const std::vector<double>& p, int n, std::vector<double>& out)
	{
		const long long L = (long long)p.size();
		out.assign(p.size(), 0);
		if (L == 0) return;
		n = (std::max)(1, n);
		auto refl = [&](long long j) { while (j < 0 || j >= L) { if (j < 0) j = -j - 1; if (j >= L) j = 2 * L - j - 1; } return p[(size_t)j]; };
		for (long long i = 0; i < L; i++)
		{
			double s = 0;
			for (long long j = i - n / 2; j <= i + n - n / 2 - 1; j++) s += refl(j);
			out[(size_t)i] = s / n;
		}
	}
	static inline double Env(const AciInput& in, int l, int c)
	{
		const double a = in.I[c * in.beamStride + l * in.sampleStride], b = in.Q[c * in.beamStride + l * in.sampleStride];
		return std::sqrt(a * a + b * b);
	}

	double Interp(const std::vector<double>& x, const std::vector<double>& y, double xi)
	{
		if (x.empty() || x.size() != y.size()) return 0;
		if (xi <= x.front()) return y.front();
		if (xi >= x.back()) return y.back();
		const size_t k = std::upper_bound(x.begin(), x.end(), xi) - x.begin();
		const double t = (xi - x[k - 1]) / (x[k] - x[k - 1]);
		return y[k - 1] + t * (y[k] - y[k - 1]);
	}

	// ---------------- phantom: level ----------------
	bool Level(const std::vector<AciInput>& frames, LevelResult& r, double exclDb, double levelFloor, std::vector<uint8_t>* mask0)
	{
		r = LevelResult();
		if (frames.empty()) { r.qc = L"no frames"; return false; }
		const AciInput& f0 = frames[0];
		const int L = f0.L, R = f0.R;
		if (L < 8 || R < 4 || f0.dzMm <= 0 || f0.dxMm <= 0) { r.qc = L"frame too small"; return false; }
		for (auto& f : frames) if (f.L != L || f.R != R) { r.qc = L"frames of different size"; return false; }
		const int nz = (std::max)(1, (int)std::lround(1.0 / f0.dzMm)), nx = (std::max)(1, (int)std::lround(1.0 / f0.dxMm));
		const int l2 = (std::min)(L, (std::max)(0, (int)std::ceil((2.0 - f0.z0Mm) / f0.dzMm)));     // QC counts cells from 2 mm
		std::vector<std::vector<float>> prof(frames.size());
		std::vector<float> Lv((size_t)L * R), row(R);
		std::vector<double> integ((size_t)(L + 1) * (R + 1));
		double exclSum = 0;
		for (size_t k = 0; k < frames.size(); k++)
		{
			const AciInput& in = frames[k];
			for (int l = 0; l < L; l++)
				for (int c = 0; c < R; c++)
				{
					const double e = Env(in, l, c);
					Lv[(size_t)l * R + c] = (float)(20.0 * std::log10(e + levelFloor));
					if (e / kFullScale > r.maxEnvFrac) r.maxEnvFrac = e / kFullScale;
				}
			std::vector<double> m(L);
			for (int l = 0; l < L; l++) { for (int c = 0; c < R; c++) row[c] = Lv[(size_t)l * R + c]; m[l] = MedianF(row); }
			prof[k].assign(L, 0.0f);
			if (exclDb <= 0) { for (int l = 0; l < L; l++) prof[k][l] = (float)m[l]; continue; }
			// 18.12: the box is averaged in intensity |Z|^2 (then dB): its spread is nearly symmetric, so dark and bright speckle cells
			// are excluded about equally often (smoothing in dB is skewed to the dark side and lifted the median by ~0.5 dB on PH2).
			// Reference per depth: median over beams of the smoothed level, moving average 1 mm.
			for (int l = 0; l <= L; l++) integ[(size_t)l * (R + 1)] = 0;
			for (int c = 0; c <= R; c++) integ[c] = 0;
			for (int l = 0; l < L; l++)
			{
				double rs = 0;
				for (int c = 0; c < R; c++) { const double e = Env(in, l, c); rs += e * e; integ[(size_t)(l + 1) * (R + 1) + c + 1] = integ[(size_t)l * (R + 1) + c + 1] + rs; }
			}
			std::vector<float> Sv((size_t)L * R);
			std::vector<double> sm(L);
			for (int l = 0; l < L; l++)
			{
				const int a0 = (std::max)(0, l - nz / 2), a1 = (std::min)(L, l - nz / 2 + nz);
				for (int c = 0; c < R; c++)
				{
					const int b0 = (std::max)(0, c - nx / 2), b1 = (std::min)(R, c - nx / 2 + nx);
					const double s = integ[(size_t)a1 * (R + 1) + b1] - integ[(size_t)a0 * (R + 1) + b1] - integ[(size_t)a1 * (R + 1) + b0] + integ[(size_t)a0 * (R + 1) + b0];
					Sv[(size_t)l * R + c] = row[c] = (float)(10.0 * std::log10(s / ((double)(a1 - a0) * (b1 - b0)) + 1e-3));
				}
				sm[l] = MedianF(row);
			}
			std::vector<double> ms; Box1(sm, nz, ms);
			long long excl = 0, cells = 0;
			std::vector<float> keep; keep.reserve(R);
			if (mask0 && k == 0) mask0->assign((size_t)L * R, 0);
			for (int l = 0; l < L; l++)
			{
				keep.clear();
				for (int c = 0; c < R; c++)
				{
					const bool out = std::fabs(Sv[(size_t)l * R + c] - ms[l]) > exclDb;
					if (l >= l2) { cells++; if (out) excl++; }
					if (!out) keep.push_back(Lv[(size_t)l * R + c]);
					if (mask0 && k == 0) (*mask0)[(size_t)l * R + c] = out ? 1 : 0;
				}
				prof[k][l] = (keep.size() >= (size_t)(std::max)(3, R / 10)) ? MedianF(keep) : (float)m[l];
			}
			exclSum += cells ? (double)excl / cells : 0;
		}
		r.exclFrac = exclSum / frames.size();
		// correlation of the envelopes of neighbouring frames (every 2nd sample)
		for (size_t k = 0; k + 1 < frames.size(); k++)
		{
			double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0; long long n = 0;
			for (int l = 0; l < L; l += 2)
				for (int c = 0; c < R; c++)
				{
					const double a = Env(frames[k], l, c), b = Env(frames[k + 1], l, c);
					sa += a; sb += b; saa += a * a; sbb += b * b; sab += a * b; n++;
				}
			const double cov = sab / n - (sa / n) * (sb / n), va = saa / n - (sa / n) * (sa / n), vb = sbb / n - (sb / n) * (sb / n);
			const double cr = (va > 0 && vb > 0) ? cov / std::sqrt(va * vb) : 0;
			if (cr < r.corrMin) r.corrMin = cr;
		}
		if (frames.size() < 2) r.corrMin = 1;
		if (!AciChain::CalibFinish(prof, f0.dzMm, f0.z0Mm, r.z, r.p)) { r.qc = L"profile not computed"; return false; }
		r.frames = (int)frames.size();
		wchar_t b[200]; r.qc.clear();
		if (r.corrMin <= 0.99) { swprintf_s(b, L"frame correlation %.4f <= 0.99 (probe or phantom moved); ", r.corrMin); r.qc += b; }
		if (r.exclFrac >= 0.10) { swprintf_s(b, L"excluded %.1f %% >= 10 %% (many targets in view); ", 100 * r.exclFrac); r.qc += b; }
		if (r.maxEnvFrac >= 0.5) { swprintf_s(b, L"envelope max %.0f %% of full scale >= 50 %%; ", 100 * r.maxEnvFrac); r.qc += b; }
		if (r.qc.size() >= 2) r.qc.resize(r.qc.size() - 2);
		r.qcOk = r.qc.empty();
		return true;
	}

	// ---------------- air: noise and lens echo ----------------
	bool Noise(const std::vector<AciInput>& frames, NoiseResult& r)
	{
		r = NoiseResult();
		if (frames.size() < 2) return false;
		const AciInput& f0 = frames[0];
		const int L = f0.L, R = f0.R;
		for (auto& f : frames) if (f.L != L || f.R != R) return false;
		std::vector<double> P(L, 0.0);
		for (size_t k = 0; k + 1 < frames.size(); k++)
			for (int c = 0; c < R; c++)
				for (int l = 0; l < L; l++)
				{
					const AciInput& a = frames[k]; const AciInput& b = frames[k + 1];
					const double di = (double)b.I[c * b.beamStride + l * b.sampleStride] - a.I[c * a.beamStride + l * a.sampleStride];
					const double dq = (double)b.Q[c * b.beamStride + l * b.sampleStride] - a.Q[c * a.beamStride + l * a.sampleStride];
					P[l] += (di * di + dq * dq) * 0.5;
				}
		const double n = (double)(frames.size() - 1) * R;
		for (auto& v : P) v /= n;
		const double dz = f0.dzMm;
		// 1 mm layers from z0 (as noise_air.py: mean of sqrt(P/2) per layer, 10*lg(mean P))
		for (int j = 0; ; j++)
		{
			const int l0 = (int)std::ceil(j / dz - 1e-9), l1 = (std::min)(L, (int)std::ceil((j + 1) / dz - 1e-9));
			if (l0 >= L) break;
			double sc = 0, sp = 0; int m = 0;
			for (int l = l0; l < l1; l++) { sc += std::sqrt(P[l] / 2); sp += P[l]; m++; }
			if (!m) break;
			r.layerZ0.push_back(f0.z0Mm + j); r.layerComp.push_back(sc / m); r.layerDb.push_back(10 * std::log10(sp / m + 1e-12));
		}
		for (int l = 0; l < L; l++)
			if (std::sqrt(P[l] / 2) < 1.0) { const double z = f0.z0Mm + l * dz; if (r.lowFrom < 0) r.lowFrom = z; r.lowTo = z; }
		std::vector<double> ps; Box1(P, (std::max)(1, (int)std::lround(1.0 / dz)), ps);
		for (int q = 0; q * 0.25 < (L - 1) * dz; q++)
		{
			const double zz = q * 0.25, fl = zz / dz; size_t i = (size_t)std::floor(fl);
			const double v = i >= (size_t)L - 1 ? ps[L - 1] : ps[i] + (fl - i) * (ps[i + 1] - ps[i]);
			r.z.push_back(zz + f0.z0Mm); r.nDb.push_back(10 * std::log10(v + 1e-12));
		}
		r.frames = (int)frames.size();
		return true;
	}

	bool Lens(const std::vector<AciInput>& frames, LensResult& r, double firstMm)
	{
		r = LensResult();
		if (frames.empty()) return false;
		const AciInput& f0 = frames[0];
		const int L = f0.L, R = f0.R;
		const int l1 = (std::min)(L, (std::max)(1, (int)std::lround((firstMm - f0.z0Mm) / f0.dzMm)));
		std::vector<double> col(frames.size());
		r.beamDb.assign(R, 0);
		for (int c = 0; c < R; c++)
		{
			for (size_t k = 0; k < frames.size(); k++)
			{
				double mx = 0;
				for (int l = 0; l < l1; l++) mx = (std::max)(mx, Env(frames[k], l, c));
				col[k] = mx;
			}
			r.beamDb[c] = 20 * std::log10(MedianV(col) + 0.5);
		}
		std::vector<double> t = r.beamDb; r.medianDb = MedianV(t);
		return true;
	}

	bool CombinePositions(const std::vector<std::vector<double>>& pos, const std::vector<double>& z, std::vector<double>& med,
	                      double& rmsDb, double& maxAbsDb, double z1, double z2)
	{
		med.clear(); rmsDb = 0; maxAbsDb = 0;
		if (pos.empty()) return false;
		for (auto& p : pos) if (p.size() != z.size()) return false;
		std::vector<double> col(pos.size());
		med.resize(z.size());
		for (size_t i = 0; i < z.size(); i++) { for (size_t k = 0; k < pos.size(); k++) col[k] = pos[k][i]; med[i] = MedianV(col); }
		double s = 0; long long n = 0;
		for (size_t i = 0; i < z.size(); i++)
		{
			if (z[i] < z1 || z[i] > z2) continue;
			for (auto& p : pos) { const double d = p[i] - med[i]; s += d * d; n++; maxAbsDb = (std::max)(maxAbsDb, std::fabs(d)); }
		}
		rmsDb = n ? std::sqrt(s / n) : 0;
		return true;
	}

	void SubtractNoise(const std::vector<double>& z, const std::vector<double>& p, const std::vector<double>& nZ, const std::vector<double>& nDb,
	                   std::vector<double>& out, int& limited)
	{
		out.resize(p.size()); limited = 0;
		for (size_t i = 0; i < p.size(); i++)
		{
			const double N = Interp(nZ, nDb, z[i]);
			if (p[i] - N < 0.05) { out[i] = N - 20; limited++; continue; }
			out[i] = 10 * std::log10(std::pow(10.0, p[i] / 10) - std::pow(10.0, N / 10));
		}
	}

	double Penetration(const std::vector<double>& z, const std::vector<double>& p, const std::vector<double>& nZ, const std::vector<double>& nDb,
	                   std::vector<double>* snr, double minZ, double snrDb)
	{
		double pen = -1;
		if (snr) snr->resize(p.size());
		for (size_t i = 0; i < p.size(); i++)
		{
			const double s = p[i] - Interp(nZ, nDb, z[i]);
			if (snr) (*snr)[i] = s;
			if (pen < 0 && z[i] >= minZ && s < snrDb) pen = z[i];
		}
		return pen;
	}

	bool VerifyGray(const AciInput& in, const AciProfile& calib, const AciProfile& target, double gain, double dr,
	                double& gray, double& expected, double& errDb, std::wstring* why, double z1, double z2)
	{
		AciChain ch; ch.SetProfiles(calib, target); ch.SetThreads(1);
		AciParams p; p.gain = gain; p.dr = dr; p.raster = false; p.lcc.on = false;
		for (double& t : p.tgc) t = 0;
		std::vector<uint8_t> out; int nz = 0, nx = 0;
		if (!ch.Render(in, p, out, nz, nx, nullptr, why)) return false;
		const double dz = ch.OutDzMm();
		std::vector<double> g, e;
		for (int r = 0; r < nz; r++)
		{
			const double zz = in.z0Mm + r * dz;
			if (zz < z1 || zz > z2) continue;
			const double ex = p.c.pivotGray + 256.0 / dr * (target.At(zz) + (gain - p.c.gainRef));
			for (int c = 0; c < nx; c++) { g.push_back(out[(size_t)r * nx + c]); e.push_back(ex); }
		}
		if (g.empty()) { if (why) *why = L"no rows in 12..20 mm"; return false; }
		gray = MedianV(g); expected = MedianV(e);
		errDb = (gray - expected) * dr / 256.0;
		return true;
	}

	double PowerInterpCheck(const std::vector<double>& z, const std::vector<double>& pA, double powA, const std::vector<double>& pB, double powB,
	                        const std::vector<double>& pM, double powM, double z1, double z2)
	{
		if (powB == powA) return -1;
		const double t = (powM - powA) / (powB - powA);
		double mx = 0;
		for (size_t i = 0; i < z.size() && i < pA.size() && i < pB.size() && i < pM.size(); i++)
		{
			if (z[i] < z1 || z[i] > z2) continue;
			mx = (std::max)(mx, std::fabs(pA[i] + t * (pB[i] - pA[i]) - pM[i]));
		}
		return mx;
	}

	// ---------------- files ----------------
	static std::string U8(const std::wstring& w)
	{
		if (w.empty()) return std::string();
		const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
		std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL); return s;
	}
	static std::wstring W(const std::string& s)
	{
		if (s.empty()) return std::wstring();
		const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
		std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w;
	}
	static bool ReadText(const std::wstring& f, std::string& t)
	{
		FILE* fp = nullptr; if (_wfopen_s(&fp, f.c_str(), L"rb") || !fp) return false;
		char b[4096]; size_t n; t.clear(); while ((n = fread(b, 1, sizeof b, fp)) > 0) t.append(b, n); fclose(fp);
		if (t.size() >= 3 && (unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) t.erase(0, 3);
		return true;
	}
	static bool WriteText(const std::wstring& f, const std::string& t, std::wstring* err)
	{
		FILE* fp = nullptr;
		if (_wfopen_s(&fp, f.c_str(), L"wb") || !fp) { if (err) *err = L"cannot write " + f; return false; }
		const bool ok = fwrite(t.data(), 1, t.size(), fp) == t.size(); fclose(fp);
		if (!ok && err) *err = L"write error " + f;
		return ok;
	}

	bool WriteCsv(const std::wstring& file, const std::vector<std::wstring>& comments, const wchar_t* header,
	              const std::vector<std::vector<double>>& cols, std::wstring* err)
	{
		std::string t;
		for (auto& c : comments) t += "# " + U8(c) + "\r\n";
		t += U8(header) + "\r\n";
		const size_t n = cols.empty() ? 0 : cols[0].size();
		char b[64];
		for (size_t i = 0; i < n; i++)
		{
			for (size_t k = 0; k < cols.size(); k++) { sprintf_s(b, k == 0 ? "%.2f" : ",%.2f", i < cols[k].size() ? cols[k][i] : 0.0); t += b; }
			t += "\r\n";
		}
		return WriteText(file, t, err);
	}

	std::wstring MHz(long hz)
	{
		wchar_t b[32]; const double m = std::round(hz / 1e5) / 10.0;
		if (std::fabs(m - std::round(m)) < 1e-9) swprintf_s(b, L"%.0f", m); else swprintf_s(b, L"%.1f", m);
		return b;
	}

	std::wstring JsonEsc(const std::wstring& s)
	{
		std::wstring o = L"\"";
		for (wchar_t c : s)
		{
			if (c == L'"' || c == L'\\') { o += L'\\'; o += c; }
			else if (c == L'\n') o += L"\\n"; else if (c == L'\r') o += L"\\r"; else if (c == L'\t') o += L"\\t";
			else if (c < 0x20) { wchar_t b[8]; swprintf_s(b, L"\\u%04x", (unsigned)c); o += b; }
			else o += c;
		}
		return o + L"\"";
	}

	// index.csv: "# key=value" lines (probe, serial, apodization_in_use, created, phantom), then
	// freq_hz,density,focus_mm,power_db,file
	// ---------- 18.12d strip ----------
	bool StripBeams(int R, double dxMm, double stripMm, double stripXmm, int& c0, int& c1)
	{
		c0 = 0; c1 = R;
		if (R < 4 || dxMm <= 0) return false;
		const double mid = (R - 1) / 2.0;
		const double a = mid + (stripXmm - stripMm / 2) / dxMm, b = mid + (stripXmm + stripMm / 2) / dxMm;   // beam centres inside [a, b]
		c0 = (std::max)(0, (int)std::ceil(a - 1e-9));
		c1 = (std::min)(R, (int)std::floor(b + 1e-9) + 1);
		return c1 - c0 >= 4;
	}

	AciInput StripView(const AciInput& in, int c0, int c1)
	{
		AciInput s = in;
		s.I = in.I + (ptrdiff_t)c0 * in.beamStride; s.Q = in.Q + (ptrdiff_t)c0 * in.beamStride;
		s.R = c1 - c0; s.Lsrc = nullptr;
		return s;
	}

	bool StripUniformity(const AciInput& in, StripStats& s, double exclDb, double levelFloor, double z1, double z2)
	{
		s = StripStats();
		const int L = in.L, R = in.R;
		if (!in.I || !in.Q || L < 8 || R < 4 || in.dzMm <= 0) return false;
		LevelResult lr; std::vector<uint8_t> mask;
		std::vector<AciInput> one{ in };
		if (!Level(one, lr, exclDb, levelFloor, &mask) || mask.size() != (size_t)L * R) return false;
		const int l1 = (std::max)(0, (int)std::ceil((z1 - in.z0Mm) / in.dzMm)), l2 = (std::min)(L, (int)std::floor((z2 - in.z0Mm) / in.dzMm) + 1);
		if (l2 - l1 < 8) return false;
		long long ex = 0, all = 0;
		std::vector<double> bm(R, 0.0);
		for (int l = l1; l < l2; l++)
			for (int c = 0; c < R; c++)
			{
				ex += mask[(size_t)l * R + c]; all++;
				bm[c] += 20.0 * std::log10(Env(in, l, c) + levelFloor);
			}
		for (auto& v : bm) v /= (l2 - l1);
		s.exclFrac = all ? (double)ex / all : 0;
		// slope: least squares of bm against x (mm)
		double sx = 0, sy = 0, sxx = 0, sxy = 0;
		for (int c = 0; c < R; c++) { const double x = c * in.dxMm; sx += x; sy += bm[c]; sxx += x * x; sxy += x * bm[c]; }
		const double den = R * sxx - sx * sx;
		s.slopeDbPerMm = den > 0 ? (R * sxy - sx * sy) / den : 0;
		std::vector<double> sorted = bm; std::sort(sorted.begin(), sorted.end());
		const double med = R % 2 ? sorted[R / 2] : 0.5 * (sorted[R / 2 - 1] + sorted[R / 2]);
		for (double v : bm) s.maxDevDb = (std::max)(s.maxDevDb, std::fabs(v - med));
		s.verdict = s.exclFrac < 0.05 ? 0 : s.exclFrac < 0.10 ? 1 : 2;
		s.beams = R; s.ok = true;
		return true;
	}

	std::wstring StripVerdictText(const StripStats& s)
	{
		if (!s.ok) return L"Strip: no frame";
		wchar_t b[200];
		swprintf_s(b, L"%s | excluded %.1f %%, slope %+.2f dB/mm, max dev %.1f dB", s.verdict == 0 ? L"Strip uniform" : L"Strip: target in view, move the probe",
			100 * s.exclFrac, s.slopeDbPerMm, s.maxDevDb);
		return b;
	}

	double StripRandomErrDb(double stripMm, int positions, double fullMm)
	{
		if (stripMm <= 0 || positions < 1) return 0;
		return 0.14 * std::sqrt(fullMm * 3.0 / ((std::min)(stripMm, fullMm) * positions));
	}

	bool LoadIndex(const std::wstring& setDir, SetInfo& s, std::wstring* err)
	{
		s = SetInfo(); s.dir = setDir;
		std::string t;
		if (!ReadText(setDir + L"\\index.csv", t)) { if (err) *err = L"no index.csv in " + setDir; return false; }
		size_t a = 0;
		while (a < t.size())
		{
			size_t e = t.find('\n', a); if (e == std::string::npos) e = t.size();
			std::string l = t.substr(a, e - a); a = e + 1;
			while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
			if (l.empty()) continue;
			if (l[0] == '#')
			{
				const size_t q = l.find('=');
				if (q == std::string::npos) continue;
				std::string k = l.substr(1, q - 1); while (!k.empty() && k[0] == ' ') k.erase(0, 1);
				const std::wstring v = W(l.substr(q + 1));
				if (k == "probe") s.probe = v; else if (k == "serial") s.serial = v; else if (k == "apodization_in_use") s.apodInUse = v;
				else if (k == "created") s.created = v; else if (k == "phantom") s.phantom = v;
				else if (k == "strip_mm") s.stripMm = _wtof(v.c_str()); else if (k == "strip_x_mm") s.stripXmm = _wtof(v.c_str());   // 18.12d
				continue;
			}
			if (l.compare(0, 8, "freq_hz,") == 0) continue;
			Entry en; char dens[64] = "", file[512] = "";
			long f = 0; double fo = 0, pw = 0;
			if (sscanf_s(l.c_str(), "%ld,%63[^,],%lf,%lf,%511[^\r\n]", &f, dens, (unsigned)sizeof dens, &fo, &pw, file, (unsigned)sizeof file) == 5)
			{ en.freqHz = f; en.density = W(dens); en.focusMm = fo; en.powerDb = pw; en.file = W(file); s.e.push_back(en); }
		}
		if (s.e.empty()) { if (err) *err = L"index.csv has no profiles: " + setDir; return false; }
		return true;
	}

	bool SaveIndex(const SetInfo& s, std::wstring* err)
	{
		std::string t = "# probe=" + U8(s.probe) + "\r\n# serial=" + U8(s.serial) + "\r\n# apodization_in_use=" + U8(s.apodInUse)
			+ "\r\n# created=" + U8(s.created) + "\r\n# phantom=" + U8(s.phantom) + "\r\n";
		char b[160];
		// 18.12d: strip of the phantom pass and the excluded fraction (in the strip) per position of each profile
		if (s.stripMm > 0) { sprintf_s(b, "# strip_mm=%g\r\n# strip_x_mm=%g\r\n", s.stripMm, s.stripXmm); t += b; }
		for (auto& e : s.e)
			if (!e.exclPos.empty())
			{
				t += "# excluded_per_position " + U8(e.file) + "=";
				for (size_t i = 0; i < e.exclPos.size(); i++) { if (std::isfinite(e.exclPos[i])) sprintf_s(b, "%s%.4f", i ? "," : "", e.exclPos[i]); else sprintf_s(b, "%s-", i ? "," : ""); t += b; }
				t += "\r\n";
			}
		t += "freq_hz,density,focus_mm,power_db,file\r\n";
		for (auto& e : s.e) { sprintf_s(b, "%ld,%s,%g,%g,", e.freqHz, U8(e.density).c_str(), e.focusMm, e.powerDb); t += b + U8(e.file) + "\r\n"; }
		return WriteText(s.dir + L"\\index.csv", t, err);
	}

	// neighbours of v among sorted distinct values: (a, b, wa, wb, edge)
	static void Bracket(const std::vector<double>& xs, double v, double& a, double& b, double& wa, double& wb, bool& edge)
	{
		edge = false;
		for (double x : xs) if (std::fabs(x - v) < 0.26) { a = b = x; wa = 1; wb = 0; return; }
		if (v <= xs.front()) { a = b = xs.front(); wa = 1; wb = 0; edge = true; return; }
		if (v >= xs.back()) { a = b = xs.back(); wa = 1; wb = 0; edge = true; return; }
		const size_t k = std::upper_bound(xs.begin(), xs.end(), v) - xs.begin();
		a = xs[k - 1]; b = xs[k]; wb = (v - a) / (b - a); wa = 1 - wb;
	}

	bool Choose(const SetInfo& s, long freqHz, const std::wstring& density, double focusMm, double powerDb, Pick& pk)
	{
		pk = Pick();
		std::vector<const Entry*> c;
		for (auto& e : s.e) if (std::labs(e.freqHz - freqHz) < 1000 && _wcsicmp(e.density.c_str(), density.c_str()) == 0) c.push_back(&e);
		if (c.empty())
		{
			pk.mode = L"fallback";
			pk.note = L"no profile for " + MHz(freqHz) + L" MHz, density " + density + L" in the set";
			return false;
		}
		std::set<double> fs; for (auto* e : c) fs.insert(e->focusMm);
		std::vector<double> F(fs.begin(), fs.end());
		double fa, fb, wfa, wfb; bool fedge;
		Bracket(F, focusMm, fa, fb, wfa, wfb, fedge);
		std::wstring notes;
		wchar_t nb[160];
		if (fedge) { swprintf_s(nb, L"focus %g mm outside %g..%g mm - edge %g used; ", focusMm, F.front(), F.back(), fa); notes += nb; }
		std::map<std::wstring, double> w;
		const double fsel[2] = { fa, fb }, wf[2] = { wfa, wfb };
		for (int i = 0; i < 2; i++)
		{
			if (wf[i] <= 0) continue;
			std::set<double> ps; for (auto* e : c) if (e->focusMm == fsel[i]) ps.insert(e->powerDb);
			std::vector<double> Pw(ps.begin(), ps.end());
			double pa, pb, wpa, wpb; bool pedge;
			Bracket(Pw, powerDb, pa, pb, wpa, wpb, pedge);
			if (pedge) { swprintf_s(nb, L"power %g dB outside %g..%g dB at focus %g - edge %g used; ", powerDb, Pw.front(), Pw.back(), fsel[i], pa); notes += nb; }
			for (auto* e : c)
				if (e->focusMm == fsel[i])
				{
					if (e->powerDb == pa && wpa > 0) w[s.dir + L"\\" + e->file] += wf[i] * wpa;
					if (e->powerDb == pb && wpb > 0) w[s.dir + L"\\" + e->file] += wf[i] * wpb;
				}
		}
		for (auto& kv : w) if (kv.second > 1e-9) pk.w.push_back(kv);
		pk.mode = (pk.w.size() == 1 && notes.empty()) ? L"exact" : L"interpolated";
		if (notes.size() >= 2) notes.resize(notes.size() - 2);
		pk.note = notes;
		return !pk.w.empty();
	}

	bool Blend(const Pick& pk, AciProfile& out, std::wstring* err)
	{
		out = AciProfile();
		if (pk.w.empty()) { if (err) *err = L"no profiles"; return false; }
		std::vector<AciProfile> pr(pk.w.size());
		for (size_t i = 0; i < pk.w.size(); i++) if (!pr[i].Load(pk.w[i].first, err)) return false;
		out.z = pr[0].z; out.v.assign(out.z.size(), 0.0);
		for (size_t i = 0; i < pr.size(); i++)
			for (size_t k = 0; k < out.z.size(); k++) out.v[k] += pk.w[i].second * pr[i].At(out.z[k]);
		out.path = pk.w.size() == 1 ? pk.w[0].first : (L"(interpolated) " + pk.w[0].first);
		return true;
	}

	std::wstring PickStr(const Pick& pk)
	{
		std::wstring s = pk.mode + L":";
		for (auto& kv : pk.w)
		{
			const size_t q = kv.first.find_last_of(L"\\/");
			wchar_t b[40]; swprintf_s(b, L" %.3f", kv.second);
			s += L" " + (q == std::wstring::npos ? kv.first : kv.first.substr(q + 1)) + b;
		}
		if (!pk.note.empty()) s += L" (" + pk.note + L")";
		return s;
	}

	// 21.12: noise profile of the set for the frequency and density (nearest frequency if not exact)
	bool FindNoise(const std::wstring& setDir, long freqHz, const std::wstring& density, std::wstring& path, std::wstring& note)
	{
		path.clear(); note.clear();
		const std::wstring tail = L"MHz_" + density + L".csv";
		WIN32_FIND_DATAW fd;
		HANDLE h = FindFirstFileW((setDir + L"\\noise_*.csv").c_str(), &fd);
		if (h == INVALID_HANDLE_VALUE) { note = L"no noise_*.csv in the set"; return false; }
		double best = 1e18, bestMHz = 0;
		do
		{
			const std::wstring n = fd.cFileName;
			if (n.size() <= tail.size() + 6 || _wcsicmp(n.c_str() + n.size() - tail.size(), tail.c_str()) != 0) continue;   // also drops *_layers_1mm.csv
			const std::wstring stem = n.substr(0, n.size() - tail.size());          // noise_<probe>_<MHz>
			const size_t u = stem.find_last_of(L'_');
			if (u == std::wstring::npos) continue;
			wchar_t* e = nullptr;
			const double mhz = wcstod(stem.c_str() + u + 1, &e);
			if (!e || *e || !(mhz > 0)) continue;
			const double d = std::fabs(mhz * 1e6 - (double)freqHz);
			if (d < best) { best = d; bestMHz = mhz; path = setDir + L"\\" + n; }
		} while (FindNextFileW(h, &fd));
		FindClose(h);
		if (path.empty()) { note = L"no noise profile for density " + density + L" in the set"; return false; }
		if (best >= 1000) { wchar_t b[120]; swprintf_s(b, L"nearest noise frequency %g MHz instead of %s MHz", bestMHz, MHz(freqHz).c_str()); note = b; }
		return true;
	}

	int NoiseFloor(AciProfile& cal, const AciProfile& noise, double marginDb, double& startMm)
	{
		startMm = -1;
		if (!(marginDb > 0) || !noise.Valid() || !cal.Valid()) return 0;
		int n = 0;
		for (size_t k = 0; k < cal.z.size(); k++)
		{
			const double fl = noise.At(cal.z[k]) + marginDb;
			if (fl > cal.v[k]) { cal.v[k] = fl; if (!n) startMm = cal.z[k]; n++; }
		}
		return n;
	}

	int NoiseBandFix(AciProfile& cal, const AciProfile& noise, const AciProfile& target, double marginDb, double& startMm)
	{
		startMm = -1;
		if (!noise.Valid() || !cal.Valid() || !target.Valid() || cal.z.size() < 2) return 0;
		const size_t n = cal.z.size();
		const double dz = cal.z[1] - cal.z[0];
		if (!(dz > 0)) return 0;
		const double sd = 4.0 / 2.354820045 / dz;
		const int r = (int)(4.0 * sd + 0.5);
		std::vector<double> k(2 * r + 1);
		double ks = 0;
		for (int i = -r; i <= r; i++) { k[i + r] = std::exp(-0.5 * i * i / (sd * sd)); ks += k[i + r]; }
		for (auto& v : k) v /= ks;
		std::vector<double> out(n);
		int cnt = 0;
		for (size_t j = 0; j < n; j++)
		{
			double ps = 0;
			for (int i = -r; i <= r; i++)
			{
				long long q = (long long)j + i;
				if (q < 0) q = 0; else if (q >= (long long)n) q = (long long)n - 1;
				ps += k[i + r] * cal.v[(size_t)q];
			}
			const double N = noise.At(cal.z[j]), T = target.At(cal.z[j]);
			double u = (15.0 - (ps - N)) / 5.0;
			u = u < 0 ? 0 : (u > 1 ? 1 : u);
			const double w = u * u * (3.0 - 2.0 * u);
			const double pp = (1.0 - w) * cal.v[j] + w * ps;
			double pu = pp;
			if (N + marginDb > pu) pu = N + marginDb;
			if (N + T + 24.0 > pu) pu = N + T + 24.0;
			out[j] = pu;
			if (pu != cal.v[j]) { if (!cnt) startMm = cal.z[j]; cnt++; }
		}
		cal.v = out;
		return cnt;
	}

	// active.json - a flat object of strings: {"probe": "dir", ...}
	static bool ParseFlat(const std::string& t, std::vector<std::pair<std::string, std::string>>& kv)
	{
		kv.clear();
		size_t i = 0;
		auto str = [&](std::string& o) -> bool
		{
			while (i < t.size() && t[i] != '"') i++;
			if (i >= t.size()) return false;
			i++; o.clear();
			while (i < t.size() && t[i] != '"') { if (t[i] == '\\' && i + 1 < t.size()) { i++; o += t[i] == 'n' ? '\n' : t[i]; } else o += t[i]; i++; }
			if (i >= t.size()) return false;
			i++; return true;
		};
		while (true)
		{
			std::string k, v;
			if (!str(k)) break;
			while (i < t.size() && t[i] != ':') i++;
			if (!str(v)) return false;
			kv.push_back({ k, v });
		}
		return true;
	}

	bool ActiveSet(const std::wstring& activeJson, const std::wstring& probe, std::wstring& setDir)
	{
		std::string t; if (!ReadText(activeJson, t)) return false;
		std::vector<std::pair<std::string, std::string>> kv; if (!ParseFlat(t, kv)) return false;
		for (auto& p : kv) if (W(p.first) == probe) { setDir = W(p.second); return true; }
		return false;
	}

	bool SetActive(const std::wstring& activeJson, const std::wstring& probe, const std::wstring& setDir, std::wstring* err)
	{
		std::string t; std::vector<std::pair<std::string, std::string>> kv;
		if (ReadText(activeJson, t) && !ParseFlat(t, kv)) { if (err) *err = L"active.json not understood - not changed"; return false; }
		bool found = false;
		for (auto& p : kv) if (W(p.first) == probe) { p.second = U8(setDir); found = true; }
		if (!found) kv.push_back({ U8(probe), U8(setDir) });
		// copy of the previous file (never overwritten)
		if (!t.empty())
		{
			SYSTEMTIME st; GetLocalTime(&st);
			wchar_t sfx[40]; swprintf_s(sfx, L".before_%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
			CopyFileW(activeJson.c_str(), (activeJson + sfx).c_str(), TRUE);
		}
		std::string o = "{\r\n";
		for (size_t i = 0; i < kv.size(); i++)
		{
			auto esc = [](const std::string& s) { std::string r; for (char c : s) { if (c == '"' || c == '\\') r += '\\'; r += c; } return r; };
			o += "  \"" + esc(kv[i].first) + "\": \"" + esc(kv[i].second) + "\"" + (i + 1 < kv.size() ? ",\r\n" : "\r\n");
		}
		o += "}\r\n";
		return WriteText(activeJson, o, err);
	}
}
