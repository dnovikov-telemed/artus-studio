# lcc_edantest_patch.py - 2026-12-15: edantest: calib from json "calib", LCC vectors, timing with/without LCC
p = r'C:\rx\rfdc_src\tools\edantest\edantest.cpp'
t = open(p, encoding='utf-8').read()
reps = [
(r'''struct Case { std::string file; double g, dr; double tgc[EDAN_TGC_MAX] = {}; int mode = 0; int raster = 1; EdanConsts c; };''',
r'''struct Case { std::string file; double g, dr; double tgc[EDAN_TGC_MAX] = {}; int mode = 0; int raster = 1; EdanConsts c; LccParams lcc; int grp = 0; };

// top-level string value (before "outputs"): "key": "value"
static std::string TopStr(const std::string& js, const char* key)
{
	size_t p = js.find("\"outputs\"");
	size_t m = js.find(std::string("\"") + key + "\"");
	if (m == std::string::npos || (p != std::string::npos && m > p)) return "";
	size_t q = js.find('"', js.find(':', m) + 1); if (q == std::string::npos) return "";
	size_t e = js.find('"', q + 1); return js.substr(q + 1, e - q - 1);
}
static std::wstring JoinPath(const std::wstring& dir, const std::string& rel)
{
	std::wstring r(rel.begin(), rel.end());
	for (auto& ch : r) if (ch == L'/') ch = L'\\';
	return (r.size() > 1 && r[1] == L':') ? r : dir + L"\\" + r;
}'''),
(r'''		if (n != k.tgcCount) printf(''', r'''		// LCC (test_vectors_lcc.json): k, knee_db, window_mm, bias
		if (o.find("\"window_mm\"") != std::string::npos)
		{
			c.lcc.on = true; c.lcc.k = num("\"k\"", 0.68); c.lcc.kneeDb = num("\"knee_db\"", 12); c.lcc.windowMm = num("\"window_mm\"", 1.5);
			c.lcc.iqBias = num("\"bias\"", 0) != 0;
		}
		if (n != k.tgcCount) printf('''),
(r'''	EdanProfile cal, tgt;
	if (!cal.Load(dir + L"\\calib_L15-7H40-A5_10MHz_P0_F13.csv", &err) || !tgt.Load(dir + L"\\target_edan_L12-5HQ_F8-11.csv", &err))
	{ wprintf(L"ОШИБКА профилей: %s\n", err.c_str()); return 2; }''',
r'''	EdanProfile cal, tgt;
	// 15.12: P_cal path from the "calib" field of test_vectors.json (relative to the json folder), not a fixed file name
	auto js = ReadAll(dir + L"\\test_vectors.json");
	const std::string jss(js.begin(), js.end());
	const std::string calRel = TopStr(jss, "calib"), tgtRel = TopStr(jss, "target");
	if (calRel.empty()) { printf("ОШИБКА: в test_vectors.json нет поля calib\n"); return 2; }
	const std::wstring calPath = JoinPath(dir, calRel), tgtPath = JoinPath(dir, tgtRel.empty() ? std::string("target_edan_L12-5HQ_F8-11.csv") : tgtRel);
	if (!cal.Load(calPath, &err) || !tgt.Load(tgtPath, &err))
	{ wprintf(L"ОШИБКА профилей: %s\n", err.c_str()); return 2; }
	wprintf(L"P_cal: %s (поле calib в test_vectors.json); T: %s\n", calPath.c_str(), tgtPath.c_str());'''),
(r'''	auto js = ReadAll(dir + L"\\test_vectors.json");
	std::vector<Case> cases = ParseCases(std::string(js.begin(), js.end()));''', r'''	std::vector<Case> cases = ParseCases(jss);
	// LCC vectors (test_vectors_lcc.json, own "calib" field)
	EdanProfile calL = cal, tgtL = tgt;
	{
		auto jl = ReadAll(dir + L"\\test_vectors_lcc.json");
		if (!jl.empty())
		{
			const std::string jls(jl.begin(), jl.end());
			const std::wstring cp = JoinPath(dir, TopStr(jls, "calib")), tp = JoinPath(dir, TopStr(jls, "target"));
			if (!calL.Load(cp, &err) || !tgtL.Load(tp, &err)) { wprintf(L"ОШИБКА профилей LCC: %s\n", err.c_str()); fails++; }
			else wprintf(L"LCC: test_vectors_lcc.json, P_cal %s\n", cp.c_str());
			auto cl = ParseCases(jls);
			for (auto& c : cl) { c.grp = 1; cases.push_back(c); }
		}
		else { printf("ОШИБКА: нет test_vectors_lcc.json\n"); fails++; }
	}'''),
(r'''	EdanChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(2);''', r'''	EdanChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(2);
	EdanChain chL; chL.SetProfiles(calL, tgtL); chL.SetThreads(2);'''),
(r'''	printf("\n| набор | G | DR | TGC | режим | растр | размер | пикселей | совпали точно | |разн.|=1 | |разн.|>1 | макс. |разн.| | раскладка прибора = | итог |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n");''',
r'''	printf("\n| набор | G | DR | TGC | режим | растр | LCC | размер | пикселей | совпали точно | |разн.|=1 | |разн.|>1 | макс. |разн.| | раскладка прибора = | итог |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n");'''),
(r'''		EdanParams p; p.gain = c.g; p.dr = c.dr; for (int i = 0; i < EDAN_TGC_MAX; i++) p.tgc[i] = c.tgc[i]; p.tgcMode = c.mode; p.raster = c.raster != 0; p.c = c.c;
		std::vector<uint8_t> o, o2, oT; int nz, nx;
		std::wstring why;
		if (!ch.Render(inRM, p, o, nz, nx, &oT, &why)) { wprintf(L"ОШИБКА Render: %s\n", why.c_str()); fails++; continue; }
		int nz2, nx2; ch.Render(inDev, p, o2, nz2, nx2, nullptr, nullptr);''', r'''		EdanParams p; p.gain = c.g; p.dr = c.dr; for (int i = 0; i < EDAN_TGC_MAX; i++) p.tgc[i] = c.tgc[i]; p.tgcMode = c.mode; p.raster = c.raster != 0; p.c = c.c; p.lcc = c.lcc;
		EdanChain& cc = c.grp ? chL : ch;
		std::vector<uint8_t> o, o2, oT; int nz, nx;
		std::wstring why;
		if (!cc.Render(inRM, p, o, nz, nx, &oT, &why)) { wprintf(L"ОШИБКА Render: %s\n", why.c_str()); fails++; continue; }
		const int bwz = cc.LccWz(), bwx = cc.LccWx();
		int nz2, nx2; cc.Render(inDev, p, o2, nz2, nx2, nullptr, nullptr);'''),
(r'''		printf("| %s | %g | %g | %s | %s | %s | %d×%d | %zu | %lld (%.3f %%) | %lld | %lld | %d | %s | %s |\n", c.file.c_str(), c.g, c.dr, tg, c.mode ? "pou" : "bump", c.raster ? "Edan" : "полный",
			nz, nx,''', r'''		char lc[160] = "выкл";
		if (c.lcc.on) sprintf_s(lc, "k %.2f, knee %g, w %.1f мм, bias %d, box %d×%d", c.lcc.k, c.lcc.kneeDb, c.lcc.windowMm, (int)c.lcc.iqBias, bwz, bwx);
		printf("| %s | %g | %g | %s | %s | %s | %s | %d×%d | %zu | %lld (%.3f %%) | %lld | %lld | %d | %s | %s |\n", c.file.c_str(), c.g, c.dr, tg, c.mode ? "pou" : "bump", c.raster ? "Edan" : "полный", lc,
			nz, nx,'''),
(r'''		EdanParams p;
		printf("\n| потоков | кадров | среднее, мс | макс., мс | мин., мс |\n|---|---|---|---|---|\n");
		for (int th : { 1, 2, 4 })
		{
			EdanChain c2; c2.SetProfiles(cal, tgt); c2.SetThreads(th);''', r'''		printf("\n| LCC | потоков | кадров | среднее, мс | макс., мс | мин., мс | из них LCC: среднее / макс., мс |\n|---|---|---|---|---|---|---|\n");
		for (int withLcc : { 0, 1 })
		for (int th : { 1, 2, 4 })
		{
			EdanParams p; p.lcc.on = withLcc != 0;     // LCC defaults: k 0.68, knee 12, window 1.5 mm
			EdanChain c2; c2.SetProfiles(cal, tgt); c2.SetThreads(th);
			double ls = 0, lm = 0;'''),
(r'''				const double t = NowMs() - t0; s += t; mx = (std::max)(mx, t); mn = (std::min)(mn, t);
			}
			printf("| %d | 200 | %.2f | %.2f | %.2f |\n", th, s / 200, mx, mn);''', r'''				const double t = NowMs() - t0; s += t; mx = (std::max)(mx, t); mn = (std::min)(mn, t);
				ls += c2.LastLccMs(); lm = (std::max)(lm, c2.LastLccMs());
			}
			if (withLcc) printf("| вкл (box %d×%d) | %d | 200 | %.2f | %.2f | %.2f | %.2f / %.2f |\n", c2.LccWz(), c2.LccWx(), th, s / 200, mx, mn, ls / 200, lm);
			else printf("| выкл | %d | 200 | %.2f | %.2f | %.2f | — |\n", th, s / 200, mx, mn);'''),
]
bad = [o[:80] for o, n in reps if t.count(o) != 1]
if bad:
    print('NOT FOUND:', bad); raise SystemExit(1)
for o, n in reps: t = t.replace(o, n)
open(p, 'w', encoding='utf-8').write(t)
print('ok', len(reps))
