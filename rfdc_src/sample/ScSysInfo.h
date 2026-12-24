// ScSysInfo.h - TASK_artus_studio_fa_single.md (24.12.2026), item 8: the computer the program runs on
// (CPU model, physical / logical cores, GPU and its driver) - for the log at startup, header.json and the Settings tab.
// Vendor neutral: CPUID, GetLogicalProcessorInformationEx, DXGI only (no CUDA, no NVAPI, no vendor libraries).
#pragma once
#include <string>

namespace ScSysInfo
{
	int PhysicalCores();               // physical cores (at least 1); computed once
	int LogicalCores();                // logical processors (at least 1)
	std::wstring CpuModel();           // CPUID brand string, e.g. "Intel(R) Core(TM) i7-..."; empty if not available
	std::wstring Gpu();                // the first hardware DXGI adapter: "name, driver a.b.c.d" (not the Microsoft Basic Render Driver)
	std::string JsonEscape(const std::wstring& s);   // UTF-8 with " \ and control characters escaped (header.json)
}
