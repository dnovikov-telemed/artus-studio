// rfwin_test.cpp - 16.12 (rfwin_ui3, item 1): ScRfWinFull / ScRfWinFrameWarning with different depths and ranges (no device)
#include <cstdio>
#include <cwchar>
#include <io.h>
#include <fcntl.h>
#include "ScRfWin.h"

int wmain()
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	int fails = 0;
	struct C { const wchar_t* name; long lmin, lmax, dmin, dmax, cur; ScRfWin want; };
	const C cs[] = {
		{ L"High 384 lines, depth 40 mm, range 0..100", 0, 383, 0, 100, 40, { 0, 383, 0, 40 } },
		{ L"High, depth 30 mm", 0, 383, 0, 100, 30, { 0, 383, 0, 30 } },
		{ L"High, depth 20 mm", 0, 383, 0, 100, 20, { 0, 383, 0, 20 } },
		{ L"narrowed DepthsRange 0..20, depth 40 (fact 16.12)", 0, 383, 0, 20, 40, { 0, 383, 0, 40 } },
		{ L"Low 64 lines, depth 50", 0, 63, 0, 100, 50, { 0, 63, 0, 50 } },
		{ L"WideView 0..511, depth 60", 0, 511, 0, 120, 60, { 0, 511, 0, 60 } },
		{ L"no depth control: range max", 0, 383, 0, 80, 0, { 0, 383, 0, 80 } },
		{ L"depth min 2 mm, depth 40", 0, 383, 2, 100, 40, { 0, 383, 2, 40 } },
		{ L"empty LinesRange", 10, 5, 0, 100, 40, ScRfWin() },
	};
	wprintf(L"| case | LinesRange | DepthsRange | depth | full window | expected | result |\n|---|---|---|---|---|---|---|\n");
	for (const C& c : cs)
	{
		const ScRfWin w = ScRfWinFull(c.lmin, c.lmax, c.dmin, c.dmax, c.cur);
		const bool ok = c.want.Valid() ? w == c.want : !w.Valid();
		if (!ok) fails++;
		wprintf(L"| %s | %ld..%ld | %ld..%ld | %ld | %s | %s | %s |\n", c.name, c.lmin, c.lmax, c.dmin, c.dmax, c.cur, w.Valid() ? w.Str().c_str() : L"(invalid)", c.want.Valid() ? c.want.Str().c_str() : L"(invalid)", ok ? L"OK" : L"FAILED");
	}
	// I+Q frame checks (dz 0.0193 mm: 25 ns, 1540 m/s)
	const double dz = 25e-9 * 1540.0 / 2.0 * 1000.0;
	struct F { const wchar_t* name; int beams, samples; long depth; bool warn; };
	const ScRfWin full = { 0, 383, 0, 40 };
	const F fs[] = {
		{ L"2075 x 384 at 40 mm", 384, 2075, 40, false },
		{ L"1036 x 384 at 40 mm (fact 16.12: window 0..20 mm)", 384, 1036, 40, true },
		{ L"1036 x 384 at 30 mm", 384, 1036, 30, true },
		{ L"1036 x 384 at 20 mm", 384, 1036, 20, false },
		{ L"2075 x 64 at 40 mm (lines cut)", 64, 2075, 40, true },
	};
	wprintf(L"\n| I+Q frame | depth | warning | expected | result |\n|---|---|---|---|---|\n");
	for (const F& f : fs)
	{
		const std::wstring w = ScRfWinFrameWarning(f.beams, f.samples, dz, 0.0, full, f.depth);
		const bool ok = w.empty() != f.warn;
		if (!ok) fails++;
		wprintf(L"| %s | %ld mm | %s | %s | %s |\n", f.name, f.depth, w.empty() ? L"-" : w.c_str(), f.warn ? L"warning" : L"none", ok ? L"OK" : L"FAILED");
	}
	wprintf(L"\nRESULT: %s (failures %d)\n", fails ? L"FAILED" : L"ALL OK", fails);
	return fails ? 1 : 0;
}
