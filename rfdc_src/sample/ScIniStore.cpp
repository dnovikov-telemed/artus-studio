// ScIniStore.cpp - see ScIniStore.h
#include "stdafx.h"
#include "ScIniStore.h"
#include "ScInterp.h"      // ScLog
#include <map>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <chrono>

namespace
{
	struct Item { std::wstring val; bool del = false, def = false; };
	typedef std::pair<std::wstring, std::wstring> Key;     // section, key

	std::mutex g_m;
	std::condition_variable g_cv, g_done;
	std::thread g_th;
	std::wstring g_file;
	bool g_run = false, g_stop = false, g_flushReq = false;
	long long g_reqGen = 0, g_doneGen = 0;
	std::chrono::steady_clock::time_point g_lastPut;
	std::map<Key, Item> g_pending;
	std::map<Key, std::wstring> g_known;        // value known to be in the file (after a write or a read by the worker); L"\x01" - missing
	ScIni::Stats g_st;
	const wchar_t* kMissing = L"\x01";

	void Worker()
	{
		std::unique_lock<std::mutex> lk(g_m);
		for (;;)
		{
			if (!g_stop && !g_flushReq)
			{
				if (g_pending.empty()) g_cv.wait(lk, [] { return g_stop || g_flushReq || !g_pending.empty(); });
				else g_cv.wait_until(lk, g_lastPut + std::chrono::milliseconds(1000), [] { return g_stop || g_flushReq; });
			}
			if (!g_stop && !g_flushReq && !g_pending.empty() && std::chrono::steady_clock::now() - g_lastPut < std::chrono::milliseconds(1000)) continue;
			if (g_stop && g_pending.empty()) { g_doneGen = g_reqGen; g_done.notify_all(); break; }
			std::map<Key, Item> snap; snap.swap(g_pending);
			const long long gen = g_reqGen;
			g_flushReq = false;
			const std::wstring file = g_file;
			lk.unlock();
			const auto t0 = std::chrono::steady_clock::now();
			std::wstring list;
			long long wr = 0, same = 0;
			std::map<Key, std::wstring> now;
			for (auto& kv : snap)
			{
				const wchar_t* s = kv.first.first.c_str(); const wchar_t* k = kv.first.second.c_str();
				wchar_t cur[1024] = L"";
				GetPrivateProfileStringW(s, k, kMissing, cur, 1024, file.c_str());
				const bool missing = wcscmp(cur, kMissing) == 0;
				const Item& it = kv.second;
				bool write = false;
				if (it.del) write = !missing;
				else if (it.def) write = missing;
				else write = missing || it.val != cur;
				if (write)
				{
					WritePrivateProfileStringW(s, k, it.del ? nullptr : it.val.c_str(), file.c_str());
					wr++;
					if (list.size() < 600) list += (list.empty() ? L"" : L", ") + std::wstring(L"[") + s + L"] " + k + L"=" + (it.del ? L"(deleted)" : it.val);
					now[kv.first] = it.del ? kMissing : it.val;
				}
				else { same++; now[kv.first] = missing ? std::wstring(kMissing) : std::wstring(cur); }
			}
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			lk.lock();
			for (auto& kv : now) g_known[kv.first] = kv.second;
			if (!snap.empty())
			{
				g_st.flushes++; g_st.keysWritten += wr; g_st.keysSame += same; g_st.lastFlushMs = ms;
				if (ms > g_st.maxFlushMs) g_st.maxFlushMs = ms;
			}
			const ScIni::Stats st = g_st;
			g_doneGen = gen;
			g_done.notify_all();
			if (!snap.empty())
			{
				lk.unlock();
				ScLog(L"[INI] written %lld key(s), %lld unchanged, %.1f ms (worker thread)%s%s; total: flushes %lld, keys written %lld", wr, same, ms,
					list.empty() ? L"" : L": ", list.c_str(), st.flushes, st.keysWritten);
				lk.lock();
			}
		}
	}

	void PutItem(const wchar_t* sec, const wchar_t* key, const Item& it)
	{
		std::lock_guard<std::mutex> g(g_m);
		g_st.puts++;
		const Key k(sec, key);
		auto p = g_pending.find(k);
		if (p == g_pending.end())
		{
			auto kn = g_known.find(k);
			if (kn != g_known.end())
			{
				if (it.def && kn->second != kMissing) return;                           // present: constant not written
				if (!it.def && !it.del && kn->second == it.val) return;                 // the file already has this value
				if (it.del && kn->second == kMissing) return;
			}
		}
		else if (it.def && !p->second.def) return;                                      // a real value is queued already
		g_pending[k] = it;
		g_st.queued++;
		g_lastPut = std::chrono::steady_clock::now();
		g_cv.notify_all();
	}
}

namespace ScIni
{
	void Start(const std::wstring& file)
	{
		std::lock_guard<std::mutex> g(g_m);
		g_file = file;
		if (g_run) return;
		g_run = true; g_stop = false;
		g_th = std::thread(Worker);
	}

	void Stop()
	{
		{
			std::lock_guard<std::mutex> g(g_m);
			if (!g_run) return;
			g_stop = true; g_reqGen++;
			g_cv.notify_all();
		}
		if (g_th.joinable()) g_th.join();
		std::lock_guard<std::mutex> g(g_m);
		g_run = false;
	}

	void Put(const wchar_t* sec, const wchar_t* key, const wchar_t* val)
	{
		Item it; if (val) it.val = val; else it.del = true;
		PutItem(sec, key, it);
	}

	void PutD(const wchar_t* sec, const wchar_t* key, double v, const wchar_t* fmt)
	{
		wchar_t b[64]; swprintf_s(b, fmt, v);
		Put(sec, key, b);
	}

	void PutDefault(const wchar_t* sec, const wchar_t* key, const wchar_t* val)
	{
		Item it; it.val = val; it.def = true;
		PutItem(sec, key, it);
	}

	void PutDefaultD(const wchar_t* sec, const wchar_t* key, double v)
	{
		wchar_t b[64]; swprintf_s(b, L"%.10g", v);
		PutDefault(sec, key, b);
	}

	void FlushSoon()
	{
		std::lock_guard<std::mutex> g(g_m);
		if (g_pending.empty()) return;
		g_flushReq = true; g_reqGen++;
		g_cv.notify_all();
	}

	bool FlushSync(DWORD timeoutMs)
	{
		std::unique_lock<std::mutex> lk(g_m);
		if (!g_run)
		{
			// no worker (not started / stopped): write here
			if (g_pending.empty()) return true;
			std::map<Key, Item> snap; snap.swap(g_pending);
			const std::wstring file = g_file;
			lk.unlock();
			for (auto& kv : snap) WritePrivateProfileStringW(kv.first.first.c_str(), kv.first.second.c_str(), kv.second.del ? nullptr : kv.second.val.c_str(), file.c_str());
			return true;
		}
		g_flushReq = true;
		const long long target = ++g_reqGen;
		g_cv.notify_all();
		return g_done.wait_for(lk, std::chrono::milliseconds(timeoutMs), [&] { return g_doneGen >= target; });
	}

	bool Pending()
	{
		std::lock_guard<std::mutex> g(g_m);
		return !g_pending.empty();
	}

	Stats GetStats()
	{
		std::lock_guard<std::mutex> g(g_m);
		return g_st;
	}
}
