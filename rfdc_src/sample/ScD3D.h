// ScD3D.h - TASK_artus_studio_speed2.md (24.12.2026), item 2.3: Direct3D 11 output of the ScInterp window (ini [display] renderer=d3d11).
// The 8 bit input [beams][pitch] (the ACI reference raster or the Usgfw2 lines) goes to a texture; a pixel shader stretches it to the
// window with the same tables and the same float operations as ScInterpCallback::RenderK (across the lines: the kernel of ScMap
// kidx / kw - Catmull-Rom by default; along a line: linear, or the triangle of axial_aa), rounds as lround, takes the palette
// (grey / cool tint) and writes the back buffer of a GDI compatible swap chain; the banner and the strip lines are drawn by GDI on the
// back buffer (IDXGISurface1::GetDC), then Present(0) - no wait for the vertical blank. Used only by the output thread of ScOwnDisplay.
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <cstdint>

struct ScMap;

class ScD3DOut
{
public:
	ScD3DOut();
	~ScD3DOut();
	bool Init(HWND hwnd, std::wstring* err);          // device, swap chain on hwnd, shaders; false - err says why
	bool Ok() const;
	std::wstring Adapter() const;                     // adapter name, feature level, driver version (log)
	// 24.12c (TASK_artus_studio_fa_single.md, item 8): test hooks, set before Init (ini [test] / tests only):
	// warp - the Microsoft software rasterizer instead of the hardware adapter; loseAfter > 0 - Present number loseAfter
	// returns DXGI_ERROR_DEVICE_REMOVED (simulated device loss)
	static void TestSet(bool warp, int loseAfter);
	// in: 8 bit, beam j at in[j * m.pitch], point i; map, kernel (ScKernel), palette (256 RGBQUAD);
	// gdi: drawn on the back buffer after the picture (banner, strip), may be empty; rb: if not null - the picture (BGRA, map width x
	// height) read back before the GDI part (tests)
	bool Draw(const std::vector<BYTE>& in, const std::shared_ptr<ScMap>& m, int kern, const RGBQUAD* pal,
		const std::function<void(HDC, int, int)>& gdi, std::vector<uint32_t>* rb, std::wstring* err);
	bool Redraw(const std::function<void(HDC, int, int)>& gdi, std::wstring* err);   // the last picture again (WM_PAINT, banner)
private:
	struct Impl;
	std::unique_ptr<Impl> d;
};
