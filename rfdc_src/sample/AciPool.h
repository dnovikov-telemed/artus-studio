// AciPool.h - persistent worker threads for the ACI chain (TASK_artus_studio_speed.md, 22.12f).
// Run(n, nt, f): f(i0, i1) on nt equal parts of [0, n); part 0 runs in the calling thread, the others in the pool.
// Same split as the former "std::thread per part per frame" code -> the same results, without creating threads every frame.
#pragma once
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <memory>

class AciPool
{
public:
	AciPool() {}
	AciPool(const AciPool&) = delete;
	AciPool& operator=(const AciPool&) = delete;
	~AciPool() { Stop(); }
	void Stop()
	{
		{ std::lock_guard<std::mutex> l(m_m); m_stop = true; }
		m_cv.notify_all();
		for (auto& t : m_th) if (t.joinable()) t.join();
		m_th.clear();
		std::lock_guard<std::mutex> l(m_m); m_stop = false;
	}
	void Run(int n, int nt, const std::function<void(int, int)>& f)
	{
		if (nt > n) nt = n;
		if (nt <= 1) { if (n > 0) f(0, n); return; }
		{
			std::unique_lock<std::mutex> lk(m_m);
			while ((int)m_th.size() < nt - 1)
			{
				const int id = (int)m_th.size() + 1;
				m_th.emplace_back([this, id]
				{
					long long seen = 0;
					for (;;)
					{
						const std::function<void(int, int)>* job; int jn, parts;
						{
							std::unique_lock<std::mutex> l(m_m);
							m_cv.wait(l, [&] { return m_stop || m_gen != seen; });
							if (m_stop) return;
							seen = m_gen; job = m_job; jn = m_n; parts = m_parts;
						}
						if (id < parts) (*job)((int)((long long)jn * id / parts), (int)((long long)jn * (id + 1) / parts));
						{
							std::lock_guard<std::mutex> l(m_m);
							if (--m_left == 0) m_done.notify_one();
						}
					}
				});
			}
			m_job = &f; m_n = n; m_parts = nt; m_left = (int)m_th.size(); m_gen++;
		}
		m_cv.notify_all();
		f(0, (int)((long long)n / nt));
		std::unique_lock<std::mutex> lk(m_m);
		m_done.wait(lk, [&] { return m_left == 0; });
		m_job = nullptr;
	}
	// parts 0..nt-1 (the former "work(part)" form)
	void Parts(int nt, const std::function<void(int)>& f)
	{
		Run(nt, nt, [&](int p0, int p1) { for (int p = p0; p < p1; p++) f(p); });
	}
	// a member of a copyable class: a copy gets its own (empty) pool
	struct Ref
	{
		Ref() : p(new AciPool) {}
		Ref(const Ref&) : p(new AciPool) {}
		Ref& operator=(const Ref&) { return *this; }
		AciPool* operator->() const { return p.get(); }
		AciPool* get() const { return p.get(); }
		std::unique_ptr<AciPool> p;
	};
private:
	std::vector<std::thread> m_th;
	std::mutex m_m;
	std::condition_variable m_cv, m_done;
	const std::function<void(int, int)>* m_job = nullptr;
	int m_n = 0, m_parts = 0, m_left = 0;
	long long m_gen = 0;
	bool m_stop = false;
};
