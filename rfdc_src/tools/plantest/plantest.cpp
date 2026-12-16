// Офлайн-проверка разбора плана (TASK_rfdc_plan_mode.md, «Проверка без прибора»): тот же ScPlan.cpp, что в программе.
// Допустимые значения — как будто прочитаны у контролов (на приборе берутся из get_Values).
#include "stdafx.h"
#include "ScPlan.h"
#include <cstdio>
#include <io.h>
#include <fcntl.h>

int wmain(int argc, wchar_t** argv)
{
	_setmode(_fileno(stdout), _O_U8TEXT);
	ScPlanLimits lim;
	for (long v : { 8L, 14L, 16L, 22L, 24L, 32L }) lim.densities.push_back({ ScPlanDensityName(v), v });
	lim.depths = { 20, 30, 40, 50, 60, 70, 80 };
	wprintf(L"Допустимые (для проверки): плотности Low(8) Medium S(14) Medium(16) Standard S(22) Standard(24) High(32); глубины 20..80 мм шаг 10\n\n");
	for (int a = 1; a < argc; a++)
	{
		FILE* f = NULL; std::string text;
		if (_wfopen_s(&f, argv[a], L"rb") == 0 && f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); text.resize(n); fread(&text[0], 1, n, f); fclose(f); }
		ScPlan p; std::wstring err;
		bool ok = ScParsePlan(text, lim, p, err);
		const wchar_t* nm = wcsrchr(argv[a], L'\\'); nm = nm ? nm + 1 : argv[a];
		if (!ok) { wprintf(L"%s: ОТКЛОНЁН — %s\n\n", nm, err.c_str()); continue; }
		wprintf(L"%s: ПРИНЯТ — plan_id=%s, experiment=%s, кадров в серии %d, стабилизация %d, шагов %zu\n", nm, p.planId.c_str(), p.experiment.c_str(),
			p.framesPerSeries, p.settleFrames, p.steps.size());
		for (auto& s : p.steps) wprintf(L"   шаг %d: %s%s\n", s.index, s.Describe().c_str(),
			s.hasDensity ? (L" [density_value=" + std::to_wstring(s.densityValue) + L"]").c_str() : L"");
		wprintf(L"\n");
	}
	return 0;
}