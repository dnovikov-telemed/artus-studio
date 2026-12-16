// ScPlan.h — «режим плана» RFDC-mod (C:\rx, TASK_rfdc_plan_mode.md, 25.11.2026).
// Разбор и проверка файла плана C:\rx\plans\inbox\PLAN-<ГГГГММДД>-<ТЕМА>.json (UTF-8).
// Здесь нет вызовов SDK: допустимые значения плотности и глубины передаются снаружи (ScPlanLimits),
// их главное окно читает у контролов (IUsgLineDensity / IUsgDepth, get_Values) перед стартом плана.
//
// БЕЛЫЙ СПИСОК (жёстко в коде): план может менять только
//   density   — Lines Density (IUsgLineDensity, SCAN_MODE_B): имя Low | Medium S | Medium | Standard S | Standard | High или число;
//   depth_mm  — Depth (IUsgDepth, SCAN_MODE_B), целые мм из списка контрола;
//   kernel    — режим/ядро ScInterp: native (F5) | bilinear (F6) | catrom | lanczos2 | lanczos3 (F7 с этим ядром);
//   frames_per_series / frames (в record) — число кадров в серии;
//   display_own (0/1), native (full | tiny) — только параметры НАШЕГО вывода в главном окне (TASK_rfdc_own_display.md п.2.2).
// Операции: set, record, operator, wait, measure (seconds 5..60 — замер производительности в result.json).
// Любой другой ключ (gain, power, frequency, focus, tgc, ...) — ошибка разбора, план не запускается.
#pragma once

#include <windows.h>
#include <string>
#include <vector>

struct ScPlanDensity { std::wstring name; long value; };   // name — как в окне программы (Low, Medium S, ...)

struct ScPlanLimits
{
	std::vector<ScPlanDensity> densities;   // допустимые у контрола (get_Values); пусто — контрол недоступен
	std::vector<long> depths;               // допустимые глубины, мм; пусто — контрол недоступен
};

enum ScPlanOp { SCP_SET = 0, SCP_RECORD = 1, SCP_OPERATOR = 2, SCP_WAIT = 3, SCP_MEASURE = 4, SCP_RECORD_INPUT = 5 };
// record_input (ArtUs Studio, шаг 1): {"op":"record_input","label":"...","script":[["текст",сек],...]}, сумма секунд 0 < S <= 60
// kernel: -1 не задано; 0 native (F5), 1 bilinear (F6), 2 catrom, 3 lanczos2, 4 lanczos3 (F7)
enum ScPlanKernel { SCPK_NONE = -1, SCPK_NATIVE = 0, SCPK_BILINEAR = 1, SCPK_CATROM = 2, SCPK_LANCZOS2 = 3, SCPK_LANCZOS3 = 4 };

struct ScPlanStep
{
	ScPlanOp op = SCP_SET;
	int index = 0;                      // номер шага с 1 (как в отчёте и в строке «шаг k из N»)
	// set
	bool hasDensity = false; std::wstring densityName; long densityValue = 0;
	bool hasDepth = false;   long depthMm = 0;
	int kernel = SCPK_NONE;
	int displayOwn = -1;                // -1 не задано, 0/1
	int native = -1;                    // -1 не задано, 0 full, 1 tiny
	// ArtUs Studio шаг 2: параметры обработки FA (не прибора)
	int faOn = -1; double faTau = -1, faThr = -1, faWin = -1; int faPreset = -1;   // -1 — не задано; preset 0..2 = A..C
	// record
	std::wstring label; int frames = 0; // frames — из шага или frames_per_series
	// operator
	std::wstring message;
	// wait, measure; record_input — сумма секунд сценария
	double seconds = 0;
	// record_input: сценарий [текст, секунды]
	std::vector<std::pair<std::wstring, double>> script;
	std::wstring Describe() const;      // «плотность Low, глубина 20 мм», «запись серии «phantom» (20 кадров)», ...
};

struct ScPlan
{
	std::wstring planId, experiment, description;
	int framesPerSeries = 20;
	int settleFrames = 30;
	std::vector<ScPlanStep> steps;
};

// Разбор текста плана (UTF-8, допускается BOM). false — ошибка, err — причина по-русски (с номером шага и ключом).
bool ScParsePlan(const std::string& utf8, const ScPlanLimits& lim, ScPlan& out, std::wstring& err);

const wchar_t* ScPlanKernelId(int k);        // native | bilinear | catrom | lanczos2 | lanczos3 | "" (не задано)
std::wstring ScPlanDensityName(long value);  // 8 -> Low, 14 -> Medium S, ... ; >=1000 -> число; иначе число

// утилиты для файлов результата
std::string ScUtf8(const std::wstring& s);
std::wstring ScFromUtf8(const std::string& s);
std::string ScJsonStr(const std::wstring& s);   // "..." с экранированием, UTF-8
