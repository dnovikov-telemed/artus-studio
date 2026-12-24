// ScSysInfo.cpp - see ScSysInfo.h (TASK_artus_studio_fa_single.md, item 8)
#include "stdafx.h"
#include "ScSysInfo.h"
#include <windows.h>
#include <dxgi.h>
#include <intrin.h>
#include <vector>
#include <algorithm>
#include <mutex>
#include <thread>
#pragma comment(lib, "dxgi.lib")

namespace
{
	struct Info
	{
		int phys = 1, logical = 1;
		std::wstring cpu, gpu;
	};
	const Info& Get()
	{
		static Info inf;
		static std::once_flag once;
		std::call_once(once, []
		{
			DWORD len = 0;
			// the project's _WIN32_WINNT hides the declaration (Windows 7+ function): taken from kernel32 at run time
			typedef BOOL(WINAPI* GlpiEx)(LOGICAL_PROCESSOR_RELATIONSHIP, PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX, PDWORD);
			const GlpiEx glpi = (GlpiEx)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetLogicalProcessorInformationEx");
			if (glpi) glpi(RelationProcessorCore, nullptr, &len);
			if (glpi && len > 0)
			{
				std::vector<BYTE> buf(len);
				if (glpi(RelationProcessorCore, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)buf.data(), &len))
				{
					int n = 0, l = 0;
					for (DWORD off = 0; off < len; )
					{
						auto* p = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(buf.data() + off);
						if (p->Size == 0) break;
						if (p->Relationship == RelationProcessorCore)
						{
							n++;
							for (WORD g = 0; g < p->Processor.GroupCount; g++) l += (int)__popcnt64((unsigned long long)p->Processor.GroupMask[g].Mask);
						}
						off += p->Size;
					}
					if (n > 0) inf.phys = n;
					if (l > 0) inf.logical = l;
				}
			}
			if (inf.logical <= 1) inf.logical = (std::max)(1, (int)std::thread::hardware_concurrency());
			int r[4] = {};
			__cpuid(r, 0x80000000);
			if ((unsigned)r[0] >= 0x80000004u)
			{
				char s[49] = {};
				for (int i = 0; i < 3; i++) { __cpuid(r, 0x80000002 + i); memcpy(s + 16 * i, r, 16); }
				std::string t(s);
				while (!t.empty() && (t.back() == ' ' || t.back() == 0)) t.pop_back();
				size_t b = t.find_first_not_of(' ');
				if (b != std::string::npos) t = t.substr(b);
				for (char c : t) inf.cpu += (wchar_t)(unsigned char)c;
			}
			IDXGIFactory1* f = nullptr;
			if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f)) && f)
			{
				IDXGIAdapter1* a = nullptr;
				for (UINT i = 0; f->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; i++)
				{
					DXGI_ADAPTER_DESC1 d{};
					const bool ok = SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
					if (ok)
					{
						inf.gpu = d.Description;
						LARGE_INTEGER v{};
						if (SUCCEEDED(a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v)))
						{
							wchar_t b[64]; swprintf_s(b, L", driver %u.%u.%u.%u", HIWORD(v.HighPart), LOWORD(v.HighPart), HIWORD(v.LowPart), LOWORD(v.LowPart));
							inf.gpu += b;
						}
						a->Release();
						break;
					}
					a->Release();
				}
				f->Release();
			}
			if (inf.gpu.empty()) inf.gpu = L"(no hardware adapter)";
		});
		return inf;
	}
}

int ScSysInfo::PhysicalCores() { return Get().phys; }
int ScSysInfo::LogicalCores() { return Get().logical; }
std::wstring ScSysInfo::CpuModel() { return Get().cpu; }
std::wstring ScSysInfo::Gpu() { return Get().gpu; }

std::string ScSysInfo::JsonEscape(const std::wstring& s)
{
	std::string u;
	if (!s.empty())
	{
		const int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
		u.resize((size_t)(std::max)(n, 0));
		if (n > 0) WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &u[0], n, nullptr, nullptr);
	}
	std::string o;
	for (char c : u)
	{
		if (c == '"' || c == '\\') { o += '\\'; o += c; }
		else if ((unsigned char)c < 0x20) { char b[8]; sprintf_s(b, "\\u%04x", (unsigned char)c); o += b; }
		else o += c;
	}
	return o;
}
