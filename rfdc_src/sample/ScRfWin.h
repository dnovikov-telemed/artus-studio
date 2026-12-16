// ScRfWin.h - 16.12 (TASK_artus_studio_rfwin_ui3.md, item 1): full-frame RF window (IUsgWindowRF) while the ACI chain (F2) is on.
// Pure functions (no SDK calls) so that they can be checked by a test without the device: tools\rfwin_test.
// Units as IUsgWindowRF: lines = RF beam numbers (0..383 for 384 beams), depth = mm.
#pragma once
#include <string>
#include <cstdio>

struct ScRfWin
{
	long l1 = 0, l2 = -1, d1 = 0, d2 = -1;
	bool Valid() const { return l2 >= l1 && d2 > d1; }
	bool operator==(const ScRfWin& o) const { return l1 == o.l1 && l2 == o.l2 && d1 == o.d1 && d2 == o.d2; }
	bool operator!=(const ScRfWin& o) const { return !(*this == o); }
	long Lines() const { return l2 - l1 + 1; }
	std::wstring Str() const { wchar_t b[96]; swprintf_s(b, L"lines %ld..%ld, depth %ld..%ld mm", l1, l2, d1, d2); return b; }
};

// Full frame: all lines of LinesRange; depth from the minimum of DepthsRange to the current depth (IUsgDepth).
// curDepth <= 0 (depth control missing): up to the maximum of DepthsRange.
// The current depth is used even when it is above DepthsRange.maximum (the range may itself be the narrowed one);
// whether the SDK accepted it is seen by reading the window back.
inline ScRfWin ScRfWinFull(long linesMin, long linesMax, long depthMin, long depthMax, long curDepth)
{
	ScRfWin w;
	if (linesMax < linesMin) return w;
	w.l1 = linesMin; w.l2 = linesMax;
	w.d1 = depthMin;
	w.d2 = curDepth > 0 ? curDepth : depthMax;
	if (w.d2 <= w.d1) w.d2 = w.d1 > depthMax ? w.d1 + 1 : depthMax;
	return w;
}

// I+Q frame against the window and depth: empty = fine, else a warning text (Edan / ACI status line)
inline std::wstring ScRfWinFrameWarning(int beams, int samples, double dzMm, double z0Mm, const ScRfWin& full, long curDepth)
{
	std::wstring w;
	wchar_t b[200];
	if (beams > 0 && full.Valid() && beams < full.Lines())
	{
		swprintf_s(b, L"I+Q frame has %d lines, fewer than the %ld lines of the full frame", beams, full.Lines());
		w += b;
	}
	const double zEnd = z0Mm + (samples > 0 ? (samples - 1) * dzMm : 0.0);
	if (samples > 0 && dzMm > 0 && curDepth > 0 && zEnd < curDepth - 1.0)
	{
		swprintf_s(b, L"%sI+Q frame reaches %.1f mm, less than the depth %ld mm", w.empty() ? L"" : L"; ", zEnd, curDepth);
		w += b;
	}
	return w;
}
