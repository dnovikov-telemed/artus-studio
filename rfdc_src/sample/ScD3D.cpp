// ScD3D.cpp - see ScD3D.h (TASK_artus_studio_speed2.md, item 2.3)
#include "stdafx.h"
#include "ScD3D.h"
#include "ScInterp.h"
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

using Microsoft::WRL::ComPtr;

// The same per pixel arithmetic as ScInterpCallback::RenderK (float, the same order, 'precise': no fused multiply-add)
static const char kHlsl[] =
"Texture2D<uint> In : register(t0);\n"
"Buffer<float> U : register(t1);\n"
"Buffer<float> V : register(t2);\n"
"Buffer<int> KI : register(t3);\n"
"Buffer<float> KW : register(t4);\n"
"Buffer<int> AO : register(t5);\n"
"Buffer<int> AC : register(t6);\n"
"Buffer<int> AI : register(t7);\n"
"Buffer<float> AW : register(t8);\n"
"Buffer<float4> Pal : register(t9);\n"
"cbuffer C : register(b0) { int W; int H; int K; int beams; int points; int flipY; int aa; int pad; };\n"
"float4 VS(uint id : SV_VertexID) : SV_Position\n"
"{ float2 p = float2((id << 1) & 2, id & 2); return float4(p * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
"float4 PS(float4 pos : SV_Position) : SV_Target\n"
"{\n"
"  int sx = (int)pos.x; int sy = (int)pos.y;\n"
"  if (sx >= W || sy >= H) return Pal[0];\n"
"  int y = flipY ? (H - 1 - sy) : sy;\n"
"  float vv = V[y]; float uu = U[sx];\n"
"  if (vv < 0 || uu < 0) return Pal[0];\n"
"  bool rowAA = aa != 0 && AC[y] > 0;\n"
"  int n = rowAA ? AC[y] : 0; int off = rowAA ? AO[y] : 0;\n"
"  int i0 = min((int)vv, points - 2);\n"
"  precise float t = vv - (float)i0;\n"
"  precise float acc = 0;\n"
"  for (int k = 0; k < K; k++)\n"
"  {\n"
"    int j = KI[sx * K + k];\n"
"    precise float col = 0;\n"
"    if (rowAA) { for (int i = 0; i < n; i++) col += AW[off + i] * (float)In.Load(int3(AI[off + i], j, 0)); }\n"
"    else { float a = (float)In.Load(int3(i0, j, 0)); float b = (float)In.Load(int3(i0 + 1, j, 0)); col = a + t * (b - a); }\n"
"    acc += KW[sx * K + k] * col;\n"
"  }\n"
"  int q = clamp((int)floor(acc + 0.5), 0, 255);\n"
"  return Pal[q];\n"
"}\n";

struct ScD3DOut::Impl
{
	HWND hwnd = NULL;
	ComPtr<ID3D11Device> dev;
	ComPtr<ID3D11DeviceContext> ctx;
	ComPtr<IDXGISwapChain> sc;
	ComPtr<ID3D11RenderTargetView> rtv;
	ComPtr<ID3D11VertexShader> vs;
	ComPtr<ID3D11PixelShader> ps;
	ComPtr<ID3D11Buffer> cb;
	ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11ShaderResourceView> texSrv; int texW = 0, texH = 0;
	ComPtr<ID3D11ShaderResourceView> srv[9];      // U V KI KW AO AC AI AW Pal (t1..t9)
	ComPtr<ID3D11Texture2D> stage; int stW = 0, stH = 0;
	std::shared_ptr<ScMap> map; int kern = -1;
	RGBQUAD pal[256] = {}; bool palOk = false;
	int bw = 0, bh = 0;                       // back buffer = client area
	int W = 0, H = 0;                         // picture (map) size
	bool have = false;                        // a picture was drawn (Redraw)
	std::wstring adapter;

	template <class T> bool MakeBuf(int slot, const std::vector<T>& v, DXGI_FORMAT fmt, int stride)
	{
		std::vector<T> data(v);
		if (data.empty()) data.resize(1);
		D3D11_BUFFER_DESC bd{}; bd.ByteWidth = (UINT)(data.size() * stride); bd.Usage = D3D11_USAGE_IMMUTABLE; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA sd{}; sd.pSysMem = data.data();
		ComPtr<ID3D11Buffer> b;
		if (FAILED(dev->CreateBuffer(&bd, &sd, &b))) return false;
		D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; vd.Format = fmt; vd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; vd.Buffer.FirstElement = 0; vd.Buffer.NumElements = (UINT)data.size();
		srv[slot].Reset();
		return SUCCEEDED(dev->CreateShaderResourceView(b.Get(), &vd, &srv[slot]));
	}
	bool Back(std::wstring* err)
	{
		RECT rc{}; ::GetClientRect(hwnd, &rc);
		const int w = (std::max)(1L, rc.right - rc.left), h = (std::max)(1L, rc.bottom - rc.top);
		if (rtv && w == bw && h == bh) return true;
		rtv.Reset();
		ctx->OMSetRenderTargets(0, nullptr, nullptr);
		if (bw != 0 && FAILED(sc->ResizeBuffers(1, w, h, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE))) { if (err) *err = L"ResizeBuffers failed"; return false; }
		ComPtr<ID3D11Texture2D> bb;
		if (FAILED(sc->GetBuffer(0, IID_PPV_ARGS(&bb))) || FAILED(dev->CreateRenderTargetView(bb.Get(), nullptr, &rtv))) { if (err) *err = L"back buffer view failed"; return false; }
		bw = w; bh = h;
		return true;
	}
	bool Gdi(const std::function<void(HDC, int, int)>& gdi, std::wstring* err)
	{
		if (!gdi) return true;
		ctx->OMSetRenderTargets(0, nullptr, nullptr);
		ComPtr<IDXGISurface1> s;
		if (FAILED(sc->GetBuffer(0, IID_PPV_ARGS(&s)))) { if (err) *err = L"IDXGISurface1 failed"; return false; }
		HDC dc = NULL;
		if (FAILED(s->GetDC(FALSE, &dc)) || !dc) { if (err) *err = L"GetDC of the back buffer failed"; return false; }
		gdi(dc, W, H);
		s->ReleaseDC(nullptr);
		return true;
	}
	bool Pass(std::vector<uint32_t>* rb, const std::function<void(HDC, int, int)>& gdi, std::wstring* err)
	{
		if (!Back(err)) return false;
		const float black[4] = { 0, 0, 0, 1 };
		ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);
		ctx->ClearRenderTargetView(rtv.Get(), black);
		D3D11_VIEWPORT vp{ 0, 0, (float)W, (float)H, 0, 1 };
		ctx->RSSetViewports(1, &vp);
		ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		ctx->IASetInputLayout(nullptr);
		ctx->VSSetShader(vs.Get(), nullptr, 0);
		ctx->PSSetShader(ps.Get(), nullptr, 0);
		ctx->PSSetConstantBuffers(0, 1, cb.GetAddressOf());
		ID3D11ShaderResourceView* v[10] = { texSrv.Get() };
		for (int i = 0; i < 9; i++) v[i + 1] = srv[i].Get();
		ctx->PSSetShaderResources(0, 10, v);
		ctx->Draw(3, 0);
		ID3D11ShaderResourceView* nul[10] = {};
		ctx->PSSetShaderResources(0, 10, nul);
		if (rb)
		{
			ComPtr<ID3D11Texture2D> bb;
			if (SUCCEEDED(sc->GetBuffer(0, IID_PPV_ARGS(&bb))))
			{
				if (!stage || stW != bw || stH != bh)
				{
					D3D11_TEXTURE2D_DESC td{}; bb->GetDesc(&td);
					td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
					stage.Reset(); dev->CreateTexture2D(&td, nullptr, &stage); stW = bw; stH = bh;
				}
				if (stage)
				{
					ctx->CopyResource(stage.Get(), bb.Get());
					D3D11_MAPPED_SUBRESOURCE ms{};
					if (SUCCEEDED(ctx->Map(stage.Get(), 0, D3D11_MAP_READ, 0, &ms)))
					{
						const int w = (std::min)(W, bw), h = (std::min)(H, bh);
						rb->assign((size_t)W * H, 0);
						for (int y = 0; y < h; y++) memcpy(rb->data() + (size_t)y * W, (const BYTE*)ms.pData + (size_t)y * ms.RowPitch, (size_t)w * 4);
						ctx->Unmap(stage.Get(), 0);
					}
				}
			}
		}
		if (!Gdi(gdi, err)) return false;
		HRESULT hr = sc->Present(0, 0);
		presents++;
		if (s_loseAfter > 0 && presents == s_loseAfter) hr = DXGI_ERROR_DEVICE_REMOVED;      // test: simulated device loss
		if (FAILED(hr))
		{
			wchar_t b[160];
			if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
			{
				const HRESULT why = dev->GetDeviceRemovedReason();
				swprintf_s(b, L"graphics device lost: %s, reason 0x%08X%s", hr == DXGI_ERROR_DEVICE_RESET ? L"DXGI_ERROR_DEVICE_RESET" : L"DXGI_ERROR_DEVICE_REMOVED",
					(unsigned)why, s_loseAfter > 0 && presents == s_loseAfter ? L" (simulated, ini [test] d3d_lose_after)" : L"");
			}
			else swprintf_s(b, L"Present failed (0x%08X)", (unsigned)hr);
			if (err) *err = b;
			return false;
		}
		return true;
	}
	long long presents = 0;
	static bool s_warp;
	static int s_loseAfter;
};
bool ScD3DOut::Impl::s_warp = false;
int ScD3DOut::Impl::s_loseAfter = 0;
void ScD3DOut::TestSet(bool warp, int loseAfter) { Impl::s_warp = warp; Impl::s_loseAfter = loseAfter; }

ScD3DOut::ScD3DOut() : d(new Impl) {}
ScD3DOut::~ScD3DOut() {}
bool ScD3DOut::Ok() const { return d->sc != nullptr; }
std::wstring ScD3DOut::Adapter() const { return d->adapter; }

bool ScD3DOut::Init(HWND hwnd, std::wstring* err)
{
	d.reset(new Impl);
	d->hwnd = hwnd;
	if (!hwnd) { if (err) *err = L"no window"; return false; }
	const D3D_FEATURE_LEVEL lv[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
	D3D_FEATURE_LEVEL got{};
	const bool warp = Impl::s_warp;
	HRESULT hr = D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, lv, 3, D3D11_SDK_VERSION, &d->dev, &got, &d->ctx);
	if (FAILED(hr)) { wchar_t b[96]; swprintf_s(b, L"D3D11CreateDevice failed (0x%08X)", (unsigned)hr); if (err) *err = b; d.reset(new Impl); return false; }
	ComPtr<IDXGIDevice1> xd; ComPtr<IDXGIAdapter> ad; ComPtr<IDXGIFactory> f;
	if (FAILED(d->dev.As(&xd)) || FAILED(xd->GetAdapter(&ad)) || FAILED(ad->GetParent(IID_PPV_ARGS(&f)))) { if (err) *err = L"DXGI factory not found"; d.reset(new Impl); return false; }
	xd->SetMaximumFrameLatency(1);
	{
		DXGI_ADAPTER_DESC a{}; if (SUCCEEDED(ad->GetDesc(&a))) d->adapter = a.Description;
		LARGE_INTEGER v{}; wchar_t b[128];
		const wchar_t* fl = got >= D3D_FEATURE_LEVEL_11_0 ? L"11_0" : got >= D3D_FEATURE_LEVEL_10_1 ? L"10_1" : L"10_0";
		if (SUCCEEDED(ad->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v)))
			swprintf_s(b, L", feature level %s, driver %u.%u.%u.%u", fl, HIWORD(v.HighPart), LOWORD(v.HighPart), HIWORD(v.LowPart), LOWORD(v.LowPart));
		else swprintf_s(b, L", feature level %s", fl);
		d->adapter += b;
		if (warp) d->adapter += L", WARP (ini [test] d3d_warp=1)";
	}
	RECT rc{}; ::GetClientRect(hwnd, &rc);
	DXGI_SWAP_CHAIN_DESC s{};
	s.BufferDesc.Width = (std::max)(1L, rc.right - rc.left); s.BufferDesc.Height = (std::max)(1L, rc.bottom - rc.top);
	s.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	s.SampleDesc.Count = 1;
	s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	s.BufferCount = 1;
	s.OutputWindow = hwnd;
	s.Windowed = TRUE;
	s.SwapEffect = DXGI_SWAP_EFFECT_SEQUENTIAL;      // the back buffer is kept: Redraw / banner on the same picture
	s.Flags = DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE;
	hr = f->CreateSwapChain(d->dev.Get(), &s, &d->sc);
	if (FAILED(hr)) { wchar_t b[96]; swprintf_s(b, L"CreateSwapChain failed (0x%08X)", (unsigned)hr); if (err) *err = b; d.reset(new Impl); return false; }
	f->MakeWindowAssociation(hwnd, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
	d->bw = (int)s.BufferDesc.Width; d->bh = (int)s.BufferDesc.Height;
	{
		ComPtr<ID3D11Texture2D> bb;
		if (FAILED(d->sc->GetBuffer(0, IID_PPV_ARGS(&bb))) || FAILED(d->dev->CreateRenderTargetView(bb.Get(), nullptr, &d->rtv))) { if (err) *err = L"back buffer view failed"; d.reset(new Impl); return false; }
	}
	const char* prof[2][2] = { { "vs_4_0", "ps_4_0" }, { "vs_5_0", "ps_5_0" } };
	const int pi = got >= D3D_FEATURE_LEVEL_11_0 ? 1 : 0;
	ComPtr<ID3DBlob> bv, bp, be;
	const UINT fl = D3DCOMPILE_IEEE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;
	if (FAILED(D3DCompile(kHlsl, sizeof(kHlsl) - 1, "ScD3D", nullptr, nullptr, "VS", prof[pi][0], fl, 0, &bv, &be)) ||
		FAILED(D3DCompile(kHlsl, sizeof(kHlsl) - 1, "ScD3D", nullptr, nullptr, "PS", prof[pi][1], fl, 0, &bp, &be)))
	{
		std::wstring m = L"shader compile failed";
		if (be) { const char* t = (const char*)be->GetBufferPointer(); m += L": "; for (size_t i = 0; i < be->GetBufferSize() && i < 300 && t[i]; i++) m += (wchar_t)(unsigned char)t[i]; }
		if (err) *err = m; d.reset(new Impl); return false;
	}
	if (FAILED(d->dev->CreateVertexShader(bv->GetBufferPointer(), bv->GetBufferSize(), nullptr, &d->vs)) ||
		FAILED(d->dev->CreatePixelShader(bp->GetBufferPointer(), bp->GetBufferSize(), nullptr, &d->ps))) { if (err) *err = L"shader create failed"; d.reset(new Impl); return false; }
	D3D11_BUFFER_DESC cbd{}; cbd.ByteWidth = 32; cbd.Usage = D3D11_USAGE_DEFAULT; cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	if (FAILED(d->dev->CreateBuffer(&cbd, nullptr, &d->cb))) { if (err) *err = L"constant buffer failed"; d.reset(new Impl); return false; }
	return true;
}

bool ScD3DOut::Draw(const std::vector<BYTE>& in, const std::shared_ptr<ScMap>& m, int kern, const RGBQUAD* pal,
	const std::function<void(HDC, int, int)>& gdi, std::vector<uint32_t>* rb, std::wstring* err)
{
	Impl& D = *d;
	if (!D.sc) { if (err) *err = L"Direct3D not initialised"; return false; }
	if (!m || !m->Valid()) { if (err) *err = L"output map not built"; return false; }
	if (kern < 0 || kern >= SC_K_COUNT) kern = SC_K_BILINEAR;
	const int K = ScMap::KN[kern];
	if ((int)m->u.size() != m->width || (int)m->v.size() != m->height || (int)m->kidx[kern].size() < m->width * K) { if (err) *err = L"output map tables incomplete"; return false; }
	if ((long long)in.size() < (long long)m->pitch * (m->beams - 1) + m->points) { if (err) *err = L"input shorter than beams * pitch"; return false; }
	// input texture: width = pitch (points of a line), height = beams
	const int tw = m->pitch, th = m->beams;
	if (!D.tex || D.texW != tw || D.texH != th)
	{
		D.tex.Reset(); D.texSrv.Reset();
		D3D11_TEXTURE2D_DESC td{}; td.Width = tw; td.Height = th; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8_UINT; td.SampleDesc.Count = 1;
		td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		if (FAILED(D.dev->CreateTexture2D(&td, nullptr, &D.tex)) || FAILED(D.dev->CreateShaderResourceView(D.tex.Get(), nullptr, &D.texSrv))) { if (err) *err = L"input texture failed"; return false; }
		D.texW = tw; D.texH = th;
	}
	if ((long long)in.size() >= (long long)tw * th) D.ctx->UpdateSubresource(D.tex.Get(), 0, nullptr, in.data(), tw, 0);
	else
	{	// the last line shorter than pitch: copy into a full block
		std::vector<BYTE> t((size_t)tw * th, 0); memcpy(t.data(), in.data(), in.size());
		D.ctx->UpdateSubresource(D.tex.Get(), 0, nullptr, t.data(), tw, 0);
	}
	// map tables (new map or kernel)
	if (D.map != m || D.kern != kern)
	{
		const bool aa = m->axialAA && (int)m->aCnt.size() == m->height;
		bool ok = D.MakeBuf(0, m->u, DXGI_FORMAT_R32_FLOAT, 4) && D.MakeBuf(1, m->v, DXGI_FORMAT_R32_FLOAT, 4)
			&& D.MakeBuf(2, m->kidx[kern], DXGI_FORMAT_R32_SINT, 4) && D.MakeBuf(3, m->kw[kern], DXGI_FORMAT_R32_FLOAT, 4)
			&& D.MakeBuf(4, aa ? m->aOff : std::vector<int>(), DXGI_FORMAT_R32_SINT, 4) && D.MakeBuf(5, aa ? m->aCnt : std::vector<int>(), DXGI_FORMAT_R32_SINT, 4)
			&& D.MakeBuf(6, aa ? m->aIdx : std::vector<int>(), DXGI_FORMAT_R32_SINT, 4) && D.MakeBuf(7, aa ? m->aW : std::vector<float>(), DXGI_FORMAT_R32_FLOAT, 4);
		if (!ok) { D.map.reset(); if (err) *err = L"map buffers failed"; return false; }
		const int c[8] = { m->width, m->height, K, m->beams, m->points, m->flipY ? 1 : 0, aa ? 1 : 0, 0 };
		D.ctx->UpdateSubresource(D.cb.Get(), 0, nullptr, c, 0, 0);
		D.map = m; D.kern = kern; D.W = m->width; D.H = m->height;
	}
	if (!D.palOk || memcmp(D.pal, pal, sizeof(D.pal)) != 0)
	{
		memcpy(D.pal, pal, sizeof(D.pal));
		std::vector<float> p(256 * 4);
		for (int i = 0; i < 256; i++) { p[4 * i] = pal[i].rgbRed / 255.0f; p[4 * i + 1] = pal[i].rgbGreen / 255.0f; p[4 * i + 2] = pal[i].rgbBlue / 255.0f; p[4 * i + 3] = 1.0f; }
		D3D11_BUFFER_DESC bd{}; bd.ByteWidth = (UINT)(p.size() * 4); bd.Usage = D3D11_USAGE_IMMUTABLE; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA sd{}; sd.pSysMem = p.data();
		ComPtr<ID3D11Buffer> b;
		D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; vd.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; vd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; vd.Buffer.NumElements = 256;
		D.srv[8].Reset();
		if (FAILED(D.dev->CreateBuffer(&bd, &sd, &b)) || FAILED(D.dev->CreateShaderResourceView(b.Get(), &vd, &D.srv[8]))) { D.palOk = false; if (err) *err = L"palette buffer failed"; return false; }
		D.palOk = true;
	}
	if (!D.Pass(rb, gdi, err)) return false;
	D.have = true;
	return true;
}

bool ScD3DOut::Redraw(const std::function<void(HDC, int, int)>& gdi, std::wstring* err)
{
	Impl& D = *d;
	if (!D.sc || !D.have) return true;
	return D.Pass(nullptr, gdi, err);
}
