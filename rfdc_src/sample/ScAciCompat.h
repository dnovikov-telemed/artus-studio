// ScAciCompat.h - compatibility with names used before 17.12.2026 (TASK_artus_studio_aci_rename.md).
// The display chain was renamed to ArtUs Calibrated Imaging (ACI). The old names below appear here on purpose:
// they are read from old sc_interp.ini files and old targets; nothing new is written under them.
//   ini sections  [edan] -> [aci], [edan_fa] -> [aci_fa]   (only if the new section is absent)
//   ini key       [aci] edan_raster -> reference_raster       (only if the new key is absent)
//   target file   ...\target_edan_L12-5HQ_F8-11.csv: used as given if it exists; if it is missing,
//                 target_reference_F8-11.csv in the same folder, then in C:\rx\aci_chain.
// The ini is changed on the first start that finds old names; a copy is kept first: sc_interp.ini.before_aci_<YYYYMMDD_HHMMSS>.
#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace ScAciCompat
{
	inline std::string Lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); return s; }
	inline std::string Trim(const std::string& s)
	{
		size_t a = 0, b = s.size();
		while (a < b && (s[a] == ' ' || s[a] == '\t' || (unsigned char)s[a] == 0xEF || (unsigned char)s[a] == 0xBB || (unsigned char)s[a] == 0xBF)) a++;
		while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
		return s.substr(a, b - a);
	}
	// section name of a "[name]" line, lower case; "" if the line is not a section header
	inline std::string SectionOf(const std::string& line)
	{
		const std::string t = Trim(line);
		if (t.size() < 2 || t[0] != '[') return "";
		const size_t e = t.find(']');
		return e == std::string::npos ? "" : Lower(Trim(t.substr(1, e - 1)));
	}
	inline std::string KeyOf(const std::string& line)
	{
		const std::string t = Trim(line);
		if (t.empty() || t[0] == ';' || t[0] == '#' || t[0] == '[') return "";
		const size_t e = t.find('=');
		return e == std::string::npos ? "" : Lower(Trim(t.substr(0, e)));
	}

	// Renames old sections / keys in the text of an ini file. Line endings and all other lines are kept byte for byte.
	// note: what was done (empty - nothing to do). Returns true if the text changed.
	inline bool MigrateText(std::string& text, std::wstring& note)
	{
		std::vector<std::string> L;     // lines with their own line ends
		for (size_t a = 0; a < text.size();)
		{
			size_t e = text.find('\n', a); e = (e == std::string::npos) ? text.size() : e + 1;
			L.push_back(text.substr(a, e - a)); a = e;
		}
		auto has = [&](const char* sec) { for (auto& l : L) if (SectionOf(l) == sec) return true; return false; };
		auto ending = [](const std::string& l) { return l.size() >= 2 && l.compare(l.size() - 2, 2, "\r\n") == 0 ? std::string("\r\n") : (!l.empty() && l.back() == '\n' ? std::string("\n") : std::string()); };
		bool changed = false;
		const char* pairs[][2] = { { "edan", "aci" }, { "edan_fa", "aci_fa" } };
		for (auto& p : pairs)
		{
			if (!has(p[0])) continue;
			const std::wstring o(p[0], p[0] + strlen(p[0])), n(p[1], p[1] + strlen(p[1]));
			if (has(p[1])) { note += (note.empty() ? L"" : L"; ") + (L"[" + o + L"] ignored: [" + n + L"] is present"); continue; }
			for (auto& l : L) if (SectionOf(l) == p[0]) { l = std::string("[") + p[1] + "]" + ending(l); break; }
			note += (note.empty() ? L"" : L"; ") + (L"[" + o + L"] -> [" + n + L"]");
			changed = true;
		}
		// key edan_raster -> reference_raster inside [aci]
		{
			std::string sec; int iOld = -1; bool hasNew = false;
			for (int i = 0; i < (int)L.size(); i++)
			{
				const std::string s = SectionOf(L[i]); if (!s.empty()) { sec = s; continue; }
				if (sec != "aci") continue;
				const std::string k = KeyOf(L[i]);
				if (k == "edan_raster" && iOld < 0) iOld = i;
				if (k == "reference_raster") hasNew = true;
			}
			if (iOld >= 0 && !hasNew)
			{
				std::string& l = L[iOld];
				const size_t e = l.find('=');
				l = "reference_raster" + l.substr(e);
				note += (note.empty() ? L"" : L"; ") + std::wstring(L"[aci] edan_raster -> reference_raster");
				changed = true;
			}
			else if (iOld >= 0) note += (note.empty() ? L"" : L"; ") + std::wstring(L"[aci] edan_raster ignored: reference_raster is present");
		}
		if (changed) { std::string t; for (auto& l : L) t += l; text.swap(t); }
		return changed;
	}

	// Whole file: read, migrate, copy the old file, write. note: result for the log and the title ("" - nothing found).
	inline bool MigrateIni(const std::wstring& ini, std::wstring& note)
	{
		note.clear();
		HANDLE h = CreateFileW(ini.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
		if (h == INVALID_HANDLE_VALUE) return false;
		std::string text; { LARGE_INTEGER sz{}; GetFileSizeEx(h, &sz); text.resize((size_t)sz.QuadPart); DWORD rd = 0; if (!text.empty()) ReadFile(h, &text[0], (DWORD)text.size(), &rd, NULL); text.resize(rd); }
		CloseHandle(h);
		std::wstring what;
		if (!MigrateText(text, what)) { note = what; return false; }
		SYSTEMTIME st; GetLocalTime(&st);
		wchar_t sfx[48]; swprintf_s(sfx, L".before_aci_%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
		const std::wstring copy = ini + sfx;
		if (!CopyFileW(ini.c_str(), copy.c_str(), TRUE)) { note = L"ERROR: old names found (" + what + L"), but the copy " + copy + L" could not be made - ini not changed"; return false; }
		h = CreateFileW(ini.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
		DWORD wr = 0;
		const bool ok = h != INVALID_HANDLE_VALUE && WriteFile(h, text.data(), (DWORD)text.size(), &wr, NULL) && wr == text.size();
		if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
		note = ok ? L"old names renamed: " + what + L" (copy of the old ini: " + copy + L")"
		          : L"ERROR: writing " + ini + L" failed (old names: " + what + L"); the old ini is in " + copy;
		return ok;
	}

	// Target profile: old file name accepted. Returns the path to use; note - "" or what was substituted.
	inline std::wstring Target(const std::wstring& path, std::wstring& note)
	{
		note.clear();
		if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return path;
		const std::wstring oldName = L"target_edan_L12-5HQ_F8-11.csv", newName = L"target_reference_F8-11.csv";
		const size_t s = path.find_last_of(L"\\/");
		const std::wstring dir = s == std::wstring::npos ? L"" : path.substr(0, s + 1), name = s == std::wstring::npos ? path : path.substr(s + 1);
		if (_wcsicmp(name.c_str(), oldName.c_str()) != 0) return path;
		for (const std::wstring& c : { dir + newName, std::wstring(L"C:\\rx\\aci_chain\\") + newName })
			if (GetFileAttributesW(c.c_str()) != INVALID_FILE_ATTRIBUTES) { note = L"target " + path + L" not found - old name, " + c + L" used"; return c; }
		return path;
	}
}
