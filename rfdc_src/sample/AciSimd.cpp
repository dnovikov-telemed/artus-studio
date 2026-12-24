// AciSimd.cpp - see AciSimd.h (TASK_artus_studio_speed2.md, 24.12.2026): AVX2 check of the CPU, built WITHOUT /arch:AVX2
#include "AciSimd.h"
#include <intrin.h>

static int AciSimdDetect()
{
	int r[4];
	__cpuid(r, 0);
	if (r[0] < 7) return 0;
	__cpuid(r, 1);
	const bool osxsave = (r[2] & (1 << 27)) != 0, avx = (r[2] & (1 << 28)) != 0;
	if (!osxsave || !avx) return 0;
	if ((_xgetbv(0) & 6) != 6) return 0;      // XMM and YMM state saved by the OS
	__cpuidex(r, 7, 0);
	return (r[1] & (1 << 5)) ? 1 : 0;          // AVX2
}
static const int g_aciCpuAvx2 = AciSimdDetect();
int g_aciAvx2 = g_aciCpuAvx2;

bool AciSimdCpuAvx2() { return g_aciCpuAvx2 != 0; }
void AciSimdForce(int level) { g_aciAvx2 = level < 0 ? g_aciCpuAvx2 : (level > 0 && g_aciCpuAvx2 ? 1 : 0); }
const wchar_t* AciSimdName() { return g_aciAvx2 ? L"AVX2" : L"SSE2"; }
