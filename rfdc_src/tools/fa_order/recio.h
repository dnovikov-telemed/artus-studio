// recio.h - helpers for the FA order tests (15.12c): files, 10.12 recording -> I/Q frames in the device buffer layout.
#pragma once
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

static std::vector<char> RioReadAll(const std::wstring& f)
{
	std::vector<char> d; FILE* fp = nullptr;
	if (_wfopen_s(&fp, f.c_str(), L"rb") || !fp) return d;
	fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
	d.resize(n); fread(d.data(), 1, n, fp); fclose(fp); return d;
}

// device layout: per beam pitch int16: [ts0, ts1, I0, Q0, I1, Q1, ...]; src [R][L] (I block then Q block)
static void RioToDevice(const int16_t* I, const int16_t* Q, int L, int R, std::vector<int16_t>& dev, int& pitch)
{
	pitch = 2 + 2 * L + 6;
	dev.assign((size_t)pitch * R, 0);
	for (int c = 0; c < R; c++)
		for (int l = 0; l < L; l++)
		{
			const size_t s = (size_t)c * L + l;
			dev[(size_t)c * pitch + 2 + 2 * l] = I[s];
			dev[(size_t)c * pitch + 3 + 2 * l] = Q[s];
		}
}

// RF0005 recording, Hilbert I+Q, L x R frames
static bool RioLoad(const std::wstring& rec, int L, int R, std::vector<std::vector<int16_t>>& frames, int& pitch)
{
	auto rd = RioReadAll(rec);
	if (rd.size() < 6 || memcmp(rd.data(), "RF0005", 6) != 0) return false;
	size_t off = 6;
	while (off + 52 <= rd.size())
	{
		const int32_t* A = (const int32_t*)(rd.data() + off); off += 52;
		const int fL = A[7], fR = A[8], bits = A[10], P = (std::max)(1, A[12]), src = A[4];
		if (bits != 16 && bits != 32) break;
		off += 12 * (size_t)fR + 4 * (size_t)fR * P;
		const size_t npl = (size_t)fL * P * fR, n = npl * (src == 4 ? 2 : 1);
		if (off + 2 * n > rd.size() || src != 4 || P != 1 || fL != L || fR != R) break;
		const int16_t* x = (const int16_t*)(rd.data() + off); off += 2 * n;
		std::vector<int16_t> d;
		RioToDevice(x, x + npl, L, R, d, pitch);
		frames.push_back(std::move(d));
	}
	return !frames.empty();
}

static const wchar_t* kRioRec = L"C:\\rx\\recordings\\ELEV1\\ArtUs_20261210\\16.30.17_10-12-2026_focus13_L15-7H40-A5-P0_G12_Hilbert.bin";
static const wchar_t* kRioCal = L"C:\\rx\\edan_chain\\calib_stdapod_20261211\\calib_L15-7H40-A5_10MHz_P0_F13.csv";
static const wchar_t* kRioTgt = L"C:\\rx\\edan_chain\\target_edan_L12-5HQ_F8-11.csv";
