// faref.cpp - check 2 of C:\rx\TASK_artus_studio_fa_order.md: frame averaging "after gray" (FA on float gray of the output raster)
// must stay bitwise as in the build of 15.12 (sources in .\ref). Built twice: faref_old.exe (ref sources) and faref_new.exe
// (current sources, /DFA_ORDER_NEW: order = after_gray). Each writes every output frame of every mode to <out>; then compare the files.
// faref.exe <out file>
#include "EdanChain.h"
#include "recio.h"
#include <cstdio>

int wmain(int argc, wchar_t** argv)
{
	if (argc < 2) { wprintf(L"faref.exe <out file>\n"); return 2; }
	const int L = 2075, R = 384;
	std::vector<std::vector<int16_t>> fr; int pitch = 0;
	if (!RioLoad(kRioRec, L, R, fr, pitch) || fr.size() < 20) { wprintf(L"ERROR: recording\n"); return 2; }
	EdanProfile cal, tgt; std::wstring err;
	if (!cal.Load(kRioCal, &err) || !tgt.Load(kRioTgt, &err)) { wprintf(L"ERROR: profiles %s\n", err.c_str()); return 2; }
	FILE* fo = nullptr; _wfopen_s(&fo, argv[1], L"wb");
	if (!fo) return 2;
	long long bytes = 0;
	for (int lcc = 0; lcc < 2; lcc++)
	for (int dr : { 60, 90 })
	for (int m = 0; m < EDAN_FA_MODES; m++)
	{
		EdanFaParams fp; fp.mode = m;
#ifdef FA_ORDER_NEW
		fp.order = EDAN_FA_AFTER_GRAY; fp.tauAdS = 0.2; fp.thrAdDb = 2.34; fp.winAdMm = 1.0;
#else
		fp.ad.mode = 0; fp.ad.tauS = 0.2; fp.ad.winMm = 1.0; fp.ad.thrLevels = 2.34 * 256.0 / dr;
#endif
		EdanFa fa; fa.SetParams(fp);
		EdanChain ch; ch.SetProfiles(cal, tgt); ch.SetThreads(4);
		EdanParams p; p.dr = dr; p.lcc.on = lcc != 0; p.lcc.kneeMode = LCC_KNEE_RETURN_BRIGHT; p.lcc.k = 0.66;
		for (int i = 0; i < 40; i++)
		{
			const std::vector<int16_t>& d = fr[i % fr.size()];
			EdanInput in; in.I = d.data() + 2; in.Q = d.data() + 3; in.beamStride = pitch; in.sampleStride = 2; in.L = L; in.R = R; in.dzMm = 0.01925; in.dxMm = 0.1;
			std::vector<uint8_t> o, oT; int nz, nx;
			ch.Render(in, p, o, nz, nx, &oT, nullptr, &fa, 1000000 + 30200LL * i);
			fwrite(o.data(), 1, o.size(), fo); fwrite(oT.data(), 1, oT.size(), fo); bytes += o.size() + oT.size();
		}
	}
	fclose(fo);
	wprintf(L"faref: 2 LCC x 2 DR x %d modes x 40 frames, %lld bytes -> %s\n", EDAN_FA_MODES, bytes, argv[1]);
	return 0;
}
