// presets_e.cpp - 22.12e (TASK_artus_studio_pc_hilbert.md, section 4 and check "presets"): from a spoiled state every built-in preset
// button (CScCompPage::PresetApply, the same function the program calls) gives exactly its set; PresetMatches ("changed since" off)
// right after it and on for a change of any of the parameters; the tooltip text (PresetDescr) names the whole set.
#include "stdafx.h"
#include "ScCompPage.h"
#include <cstdio>
#include <cstdarg>
#include <string>

static FILE* g_rep = nullptr;
static int g_fail = 0;
static void P(const wchar_t* f, ...) { va_list a; va_start(a, f); vwprintf(f, a); va_end(a); if (g_rep) { va_start(a, f); vfwprintf(g_rep, f, a); va_end(a); fflush(g_rep); } }
static void Check(bool ok, const std::wstring& what) { P(L"   -> %s: %s\n", what.c_str(), ok ? L"OK" : L"FAILED"); if (!ok) g_fail++; }

int wmain(int argc, wchar_t** argv)
{
	const std::wstring out = argc > 1 ? argv[1] : L"C:\\rx\\results\\pc_hilbert";
	_wfopen_s(&g_rep, (out + L"\\presets_check.txt").c_str(), L"w, ccs=UTF-8");
	struct Want { int rule, geom; bool mc; double gmax; };
	const Want want[5] = {
		{ ACI_RULE_PYRAMID_DB, ACI_COMP_CORRECTED, false, 1.0 },    // Sharp
		{ ACI_RULE_PYRAMID_DB, ACI_COMP_CORRECTED, false, 0.6 },    // Smooth
		{ ACI_RULE_PYRAMID_DB, ACI_COMP_CORRECTED, true, 1.0 },     // Tracking
		{ ACI_RULE_SDK_PYRAMID, ACI_COMP_CORRECTED, false, 1.0 },   // SDK pyramid
		{ ACI_RULE_SDK_PYRAMID, ACI_COMP_NAIVE, false, 1.0 } };     // SDK original
	for (int k = 0; k < 5; k++)
	{
		AciCompParams p;     // spoiled state: every setting of the tab away from the presets
		p.enabled = true; p.rule = ACI_RULE_MEAN; p.geom = (k == 4) ? ACI_COMP_CORRECTED : ACI_COMP_NAIVE; p.motionComp = !want[k].mc; p.gateMax = 0.13;
		p.gateSens = 7; p.gateReleaseCycles = 8; p.pyrSpeckle = 0.93; p.pyrEdge = 0.11; p.pyrSelect = 0.37; p.pyrDetail = 1.42; p.showMotion = true; p.gateTarget = ACI_GT_NEWEST;
		const AciCompParams before = p;
		std::wstring err;
		const bool ok = CScCompPage::PresetApply(k, L"", p, &err);
		P(L"%s: %s\n   result: %s\n", CScCompPage::PresetTitle(k), ok ? L"applied" : err.c_str(), CScCompPage::TuningStr(p).c_str());
		const bool exact = ok && p.rule == want[k].rule && p.geom == want[k].geom && p.motionComp == want[k].mc && p.gateMax == want[k].gmax
			&& p.gateSens == 50 && p.gateReleaseCycles == 3 && p.pyrSpeckle == 0.20 && p.pyrEdge == 1.0 && p.pyrSelect == 1.0 && p.pyrDetail == 1.0
			&& !p.showMotion && p.gateTarget == ACI_GT_CENTER && p.enabled == before.enabled;
		Check(exact, std::wstring(CScCompPage::PresetTitle(k)) + L": exactly its set (Sensitivity 50, Release 3, Smoothing 20, Edges 100, Reflectors 100, Detail 100, Show motion off, Motion target Center + own rule / geometry / motion comp / Motion)");
		Check(CScCompPage::PresetMatches(k, L"", p), std::wstring(CScCompPage::PresetTitle(k)) + L": no \"changed since\" right after the button");
		// any one setting changed -> "changed since"
		int flagged = 0, total = 0;
		std::wstring missed;
		for (int c = 0; c < 12; c++)
		{
			AciCompParams q = p; const wchar_t* nm = L"";
			switch (c)
			{
			case 0: q.gateSens = 51; nm = L"Sensitivity"; break;
			case 1: q.gateReleaseCycles = 4; nm = L"Release"; break;
			case 2: q.pyrSpeckle = 0.21; nm = L"Smoothing"; break;
			case 3: q.pyrEdge = 0.99; nm = L"Edges"; break;
			case 4: q.pyrSelect = 0.99; nm = L"Reflectors"; break;
			case 5: q.pyrDetail = 1.01; nm = L"Detail"; break;
			case 6: q.showMotion = true; nm = L"Show motion"; break;
			case 7: q.gateTarget = ACI_GT_NEWEST; nm = L"Motion target"; break;
			case 8: q.rule = ACI_RULE_MEAN; nm = L"Rule"; break;
			case 9: q.geom = q.geom == ACI_COMP_NAIVE ? ACI_COMP_CORRECTED : ACI_COMP_NAIVE; nm = L"Geometry"; break;
			case 10: q.motionComp = !q.motionComp; nm = L"Motion compensation"; break;
			case 11: q.gateMax = 0.99; nm = L"Motion"; break;
			}
			total++;
			if (!CScCompPage::PresetMatches(k, L"", q)) flagged++; else missed += std::wstring(nm) + L" ";
		}
		Check(flagged == total, std::wstring(CScCompPage::PresetTitle(k)) + L": \"changed since\" for each of the 12 settings (" + std::to_wstring(flagged) + L" of " + std::to_wstring(total) + (missed.empty() ? L")" : L"; missed: " + missed + L")"));
		const std::wstring d = CScCompPage::PresetDescr(k);
		const bool tipAll = d.find(L"Sensitivity 50") != std::wstring::npos && d.find(L"Release 3") != std::wstring::npos && d.find(L"Smoothing 20") != std::wstring::npos
			&& d.find(L"Edges 100") != std::wstring::npos && d.find(L"Reflectors 100") != std::wstring::npos && d.find(L"Detail 100") != std::wstring::npos
			&& d.find(L"Show motion off") != std::wstring::npos && d.find(L"Motion target Center") != std::wstring::npos && d.find(L"Motion ") != std::wstring::npos;
		P(L"   tooltip: %s\n", d.c_str());
		Check(tipAll, std::wstring(CScCompPage::PresetTitle(k)) + L": tooltip names the whole set");
	}
	P(L"\nRESULT: %s (failures %d)\n", g_fail ? L"FAILED" : L"ALL CHECKS PASSED", g_fail);
	if (g_rep) fclose(g_rep);
	return g_fail ? 1 : 0;
}
