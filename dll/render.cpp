// Draws the water in Switchball HD's own frame, right before its HDR scene image goes to the final composite pass.
#include "common.h"
#include <d3d12.h>
#include <unordered_map>
#include <map>
#include <algorithm>
#include <set>
#include <memory>
#include <cstring>
#include <cmath>
#include "out/vs_drop.h"
#include "out/ps_drop.h"
#include "out/vs_full.h"
#include "out/ps_smooth.h"
#include "out/ps_smooth_ms.h"
#include "out/ps_full.h"
#include "out/vs_globe.h"
#include "out/ps_globe.h"
#include "out/vs_drop07.h"
#include "out/ps_drop07.h"
#include "out/ps_full07.h"
typedef ID3D12GraphicsCommandList CL;
struct View { ID3D12Resource* res; DXGI_FORMAT fmt; UINT w, h, samples; bool ms; };
static std::mutex g_mx; static std::unordered_map<SIZE_T, View> g_rtv, g_dsv; static std::unordered_map<void*, int> g_rsB0;  // root signature -> index of its b0 root CBV
static ID3D12Device* g_dev; static D3D12_GPU_VIRTUAL_ADDRESS g_bigCbv; static bool g_broken;
struct Arg { int kind = 0; UINT64 v = 0; std::vector<UINT> c; };          // 1 table, 2 CBV, 3 SRV, 4 UAV, 5 constants
struct Late;
struct State {
    ID3D12RootSignature* rs = nullptr; ID3D12PipelineState* pso = nullptr; std::vector<Arg> args; ID3D12DescriptorHeap* heaps[2] = {}; UINT nHeaps = 0;
    D3D12_PRIMITIVE_TOPOLOGY topo = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED; D3D12_VERTEX_BUFFER_VIEW vb[8] = {}; UINT vbSet = 0; D3D12_INDEX_BUFFER_VIEW ib = {}; bool hasIb = false;
    D3D12_VIEWPORT vp[8] = {}; UINT nVp = 0; D3D12_RECT sc[8] = {}; UINT nSc = 0; float blend[4] = { 1, 1, 1, 1 }; bool hasBlend = false; UINT sref = 0;
    D3D12_CPU_DESCRIPTOR_HANDLE rt[8] = {}; UINT nRt = 0; D3D12_CPU_DESCRIPTOR_HANDLE ds = {}; bool hasDs = false;
    ID3D12Resource* scene = nullptr; D3D12_CPU_DESCRIPTOR_HANDLE sceneRt = {}, sceneDs = {}; UINT draws = 0; D3D12_GPU_VIRTUAL_ADDRESS frame = 0; std::vector<std::shared_ptr<Late>> late;
};
static std::unordered_map<void*, State> g_state; static thread_local bool t_in; static bool g_reversed; static unsigned g_logged;
static State& St(void* c) { static thread_local void* lc; static thread_local State* ls; if (lc == c) return *ls; std::lock_guard<std::mutex> l(g_mx); lc = c; ls = &g_state[c]; return *ls; }

// ---- drawing
struct Target { ID3D12Resource *field = nullptr, *copy = nullptr, *z[3] = {};          // z: nearest drop, then two for smoothing back and forth
    UINT w = 0, h = 0, samples = 0; DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN, dfmt = DXGI_FORMAT_UNKNOWN; };
static Target g_t; static ID3D12Resource *g_fieldMs, *g_zBuf; static UINT g_zRow; /* how far the water is at each pixel, for the holograms */ static ID3D12DescriptorHeap *g_srvHeap, *g_rtvHeap; static ID3D12RootSignature* g_rs; static ID3D12PipelineState *g_psoDrop, *g_psoFull, *g_psoSmooth, *g_psoSmooth1;
static ID3D12PipelineState *g_psoGlobe, *g_psoDrop07, *g_psoFull07; static ID3D12Resource *g_pic[2], *g_picUp; static bool g_picSent; static ID3D12Resource* g_up[16]; static Drop* g_upPtr[16];      // the second eight hold the glass bowls
static UINT g_upAt; static const UINT MAXD = 16384, GLASS = 65536, SKY = 6144;      // places in each buffer: the sky picture for the fog (water.hlsl has the same number), then room for MAXD drops (first eight) or GLASS corners
 static LARGE_INTEGER g_freq;
extern LARGE_INTEGER g_dropTime;
static bool Fail(const char* w, HRESULT hr) { Log("drawing stopped: %s failed (%08lx)", w, hr); g_broken = true; return false; }
static ID3D12Resource* Tex(UINT w, UINT h, DXGI_FORMAT f, UINT samples, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st) {
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = samples; d.Flags = fl;
    D3D12_CLEAR_VALUE cv = {}; cv.Format = f; if (f == DXGI_FORMAT_R32_FLOAT) cv.Color[0] = 1e6f; ID3D12Resource* r = nullptr; HRESULT hr = g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, fl & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET ? &cv : nullptr, IID_PPV_ARGS(&r)); if (FAILED(hr)) Fail("texture", hr); return r;
}
// The two pictures behind the 2007 look: the crinkled drop and the glow it mirrors. They come from the player's own 2007 data (the installer puts them in physx_water); without them, something alike is worked out.
static std::vector<BYTE> Picture07(const char* name, int size) {      // blue, green, red, alpha
    std::vector<BYTE> b(size * size * 4); BYTE h[128] = {}; FILE* f = _fsopen((g_dir + name).c_str(), "rb", _SH_DENYNO); bool ok = f && fread(h, 1, 128, f) == 128 && !memcmp(h, "DDS ", 4) && *(int*)(h + 12) == size && *(int*)(h + 16) == size && *(int*)(h + 88) == 32 && *(UINT*)(h + 92) == 0xff0000 && fread(b.data(), 1, b.size(), f) == b.size(); if (f) fclose(f);
    if (ok) return b; Log("%s is missing or unknown; the 2007 water look uses a stand-in", name); const bool drop = size == 64; std::vector<float> n(size * size); unsigned r = 7; for (float& v : n) { r = r * 1103515245 + 12345; v = ((r >> 16) & 1023) / 511.5f - 1; }
    auto at = [&](int x, int y) { float t = 0, w = 0; for (int j = -5; j <= 5; j++) for (int i = -5; i <= 5; i++) { float g = exp(-(i * i + j * j) / 4.0f); t += g * n[((y + j) & 63) * size + ((x + i) & 63)]; w += g * g; } return t / sqrtf(w); };
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) { float u = (x + .5f) / size - .5f, v = (y + .5f) / size - .5f; BYTE* q = &b[(y * size + x) * 4]; auto put = [](float k) { return (BYTE)(std::min(1.f, std::max(0.f, k)) * 255 + .5f); };
        if (drop) { float k = std::min(1.f, std::max(0.f, (0.47f - sqrtf(u * u + v * v)) * 12)) * 0.2f; q[3] = put(.5f + k * (at(x + 1, y) - at(x - 1, y))); q[1] = put(.5f + k * (at(x, y + 1) - at(x, y - 1))); continue; }
        float g = exp(-(u * u + v * v) * 16), s = exp(-((u - .15f) * (u - .15f) + (v + .25f) * (v + .25f)) * 700) * .7f; q[2] = put(.22f + .08f * g + s); q[1] = put(.16f + .34f * g + s); q[0] = put(.41f + .59f * g + s); }
    return b;
}
static bool Pictures07() {
    std::vector<BYTE> all; const int size[2] = { 64, 256 }; const char* name[2] = { "waterdrop.dds", "waterglow.dds" }; HRESULT hr;
    for (int k = 0; k < 2; k++) {
        D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = d.Height = size[k]; d.DepthOrArraySize = 1; d.MipLevels = k ? 1 : 7; d.Format = k ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_R16G16_UNORM; d.SampleDesc.Count = 1;
        if (FAILED(hr = g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&g_pic[k])))) return Fail("2007 picture", hr);
        auto b = Picture07(name[k], size[k]); if (k) { all.insert(all.end(), b.begin(), b.end()); continue; }
        std::vector<float> m(64 * 64 * 2); for (int i = 0; i < 64 * 64; i++) { m[i * 2] = b[i * 4 + 3] / 255.f; m[i * 2 + 1] = b[i * 4 + 1] / 255.f; }      // across is in the alpha, down in the green
        for (int z = 64; z; z /= 2) { all.resize((all.size() + 511) / 512 * 512); size_t at = all.size(); all.resize(at + 256 * z); for (int y = 0; y < z; y++) for (int x = 0; x < z * 2; x++) ((USHORT*)&all[at + 256 * y])[x] = (USHORT)(m[y * z * 2 + x] * 65535 + .5f);
            std::vector<float> h(std::max(1, z / 2 * z / 2) * 2); for (int y = 0; y < z / 2; y++) for (int x = 0; x < z / 2; x++) for (int q = 0; q < 2; q++) h[(y * (z / 2) + x) * 2 + q] = (m[(y * 2 * z + x * 2) * 2 + q] + m[(y * 2 * z + x * 2 + 1) * 2 + q] + m[((y * 2 + 1) * z + x * 2) * 2 + q] + m[((y * 2 + 1) * z + x * 2 + 1) * 2 + q]) / 4; m = h; }
        all.resize((all.size() + 511) / 512 * 512);
    }
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_UPLOAD; D3D12_RESOURCE_DESC r = {}; r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; r.Width = all.size(); r.Height = 1; r.DepthOrArraySize = 1; r.MipLevels = 1; r.SampleDesc.Count = 1; r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; void* to;
    if (FAILED(hr = g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_picUp)))) return Fail("2007 picture buffer", hr); if (FAILED(hr = g_picUp->Map(0, nullptr, &to))) return Fail("2007 picture map", hr); memcpy(to, all.data(), all.size()); g_picUp->Unmap(0, nullptr); return true;
}
static DXGI_FORMAT DepthFormat(DXGI_FORMAT f) { switch (f) { case DXGI_FORMAT_R32_TYPELESS: return DXGI_FORMAT_D32_FLOAT; case DXGI_FORMAT_R24G8_TYPELESS: return DXGI_FORMAT_D24_UNORM_S8_UINT; case DXGI_FORMAT_R32G8X24_TYPELESS: return DXGI_FORMAT_D32_FLOAT_S8X24_UINT; case DXGI_FORMAT_R16_TYPELESS: return DXGI_FORMAT_D16_UNORM; default: return f; } }
static bool Prepare(const View& rt, const View& ds) {
    const DXGI_FORMAT FF = DXGI_FORMAT_R16G16B16A16_FLOAT; DXGI_FORMAT df = DepthFormat(ds.fmt); HRESULT hr;
    if (!g_rs) {
        QueryPerformanceFrequency(&g_freq);
        D3D12_DESCRIPTOR_RANGE rg = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 1, 0, 0 }, rz = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 3, 0, 0 }, rp = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 4, 0, 0 }; D3D12_ROOT_PARAMETER p[6] = {};
        p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[1].Constants.ShaderRegister = 1; p[1].Constants.Num32BitValues = 20;
        p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; p[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[3].DescriptorTable.NumDescriptorRanges = 1; p[3].DescriptorTable.pDescriptorRanges = &rg; p[4] = p[3]; p[4].DescriptorTable.pDescriptorRanges = &rz; p[5] = p[3]; p[5].DescriptorTable.pDescriptorRanges = &rp;
        D3D12_STATIC_SAMPLER_DESC ss[2] = {}; auto& s = ss[0]; s.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT; s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; s.MaxLOD = 1; s.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        ss[1] = s; ss[1].ShaderRegister = 1; ss[1].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; ss[1].AddressU = ss[1].AddressV = ss[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP; ss[1].MaxLOD = 16;
        D3D12_ROOT_SIGNATURE_DESC d = { 6, p, 2, ss, D3D12_ROOT_SIGNATURE_FLAG_NONE }; ID3DBlob *b = nullptr, *e = nullptr;
        auto ser = (PFN_D3D12_SERIALIZE_ROOT_SIGNATURE)GetProcAddress(GetModuleHandleA("d3d12.dll"), "D3D12SerializeRootSignature"); if (!ser || FAILED(hr = ser(&d, D3D_ROOT_SIGNATURE_VERSION_1, &b, &e))) return Fail("root signature", E_FAIL);
        hr = g_dev->CreateRootSignature(0, b->GetBufferPointer(), b->GetBufferSize(), IID_PPV_ARGS(&g_rs)); b->Release(); if (FAILED(hr)) return Fail("root signature", hr);
        D3D12_DESCRIPTOR_HEAP_DESC h = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 32 * 7, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 }; if (FAILED(hr = g_dev->CreateDescriptorHeap(&h, IID_PPV_ARGS(&g_srvHeap)))) return Fail("heap", hr);
        h = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 4, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0 }; if (FAILED(hr = g_dev->CreateDescriptorHeap(&h, IID_PPV_ARGS(&g_rtvHeap)))) return Fail("heap", hr);
        for (int i = 0; i < 16; i++) { D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_UPLOAD; D3D12_RESOURCE_DESC r = {}; r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; r.Width = ((i < 8 ? MAXD : GLASS) + SKY) * sizeof(Drop); r.Height = 1; r.DepthOrArraySize = 1; r.MipLevels = 1; r.SampleDesc.Count = 1; r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            if (FAILED(hr = g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_up[i])))) return Fail("upload buffer", hr); D3D12_RANGE none = { 0, 0 }; if (FAILED(hr = g_up[i]->Map(0, &none, (void**)&g_upPtr[i]))) return Fail("map", hr); }
        if (!Pictures07()) return false;
    }
    if (g_t.w == rt.w && g_t.h == rt.h && g_t.samples == rt.samples && g_t.fmt == rt.fmt && g_t.dfmt == df) return true;
    // Old size: the GPU may still use these, so they are let go of but not freed (a handful of times per session at most).
    g_t = Target(); g_t.w = rt.w; g_t.h = rt.h; g_t.samples = rt.samples; g_t.fmt = rt.fmt; g_t.dfmt = df; g_fieldMs = nullptr;
    g_t.field = Tex(rt.w, rt.h, FF, 1, rt.samples > 1 ? D3D12_RESOURCE_FLAG_NONE : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); g_t.copy = Tex(rt.w, rt.h, rt.fmt, 1, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); if (!g_t.field || !g_t.copy) return false;
    if (rt.samples > 1 && !(g_fieldMs = Tex(rt.w, rt.h, FF, rt.samples, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET))) return false;
    for (int i = 0; i < 3; i++) if (!(g_t.z[i] = Tex(rt.w, rt.h, DXGI_FORMAT_R32_FLOAT, i ? 1 : rt.samples, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE))) return false;
    { g_zRow = (rt.w * 4 + 255) / 256 * 64; D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC r = {}; r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; r.Width = (UINT64)g_zRow * 4 * rt.h; r.Height = 1; r.DepthOrArraySize = 1; r.MipLevels = 1; r.SampleDesc.Count = 1; r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; if (FAILED(hr = g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&g_zBuf)))) return Fail("depth buffer", hr); }
    static UINT slot; slot = (slot + 1) % 32; UINT inc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); D3D12_CPU_DESCRIPTOR_HANDLE c = g_srvHeap->GetCPUDescriptorHandleForHeapStart(); c.ptr += (SIZE_T)slot * 7 * inc;
    g_dev->CreateShaderResourceView(g_t.field, nullptr, c); c.ptr += inc; g_dev->CreateShaderResourceView(g_t.copy, nullptr, c); for (auto* z : g_t.z) { c.ptr += inc; g_dev->CreateShaderResourceView(z, nullptr, c); } for (auto* z : g_pic) { c.ptr += inc; g_dev->CreateShaderResourceView(z, nullptr, c); } g_upAt = slot << 8 | (g_upAt & 7);
    g_dev->CreateRenderTargetView(g_fieldMs ? g_fieldMs : g_t.field, nullptr, g_rtvHeap->GetCPUDescriptorHandleForHeapStart());
    { D3D12_CPU_DESCRIPTOR_HANDLE r = g_rtvHeap->GetCPUDescriptorHandleForHeapStart(); for (auto* z : g_t.z) { r.ptr += g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); g_dev->CreateRenderTargetView(z, nullptr, r); } }   // t_in is already set by the caller
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {}; d.pRootSignature = g_rs; d.SampleMask = ~0u; d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.RasterizerState.DepthClipEnable = TRUE; d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.NumRenderTargets = 1; d.SampleDesc.Count = rt.samples;
    auto& bl = d.BlendState.RenderTarget[0]; bl.BlendEnable = TRUE; bl.BlendOp = bl.BlendOpAlpha = D3D12_BLEND_OP_ADD; bl.SrcBlend = bl.DestBlend = bl.SrcBlendAlpha = bl.DestBlendAlpha = D3D12_BLEND_ONE; bl.RenderTargetWriteMask = 15;
    d.VS = { g_vs_drop, sizeof g_vs_drop }; d.PS = { g_ps_drop, sizeof g_ps_drop }; d.NumRenderTargets = 2; d.RTVFormats[0] = DXGI_FORMAT_R32_FLOAT; d.RTVFormats[1] = FF; d.BlendState.IndependentBlendEnable = TRUE; d.BlendState.RenderTarget[1] = bl; bl.BlendOp = bl.BlendOpAlpha = D3D12_BLEND_OP_MIN; d.DSVFormat = df; d.DepthStencilState.DepthEnable = TRUE; d.DepthStencilState.DepthFunc = g_reversed ? D3D12_COMPARISON_FUNC_GREATER_EQUAL : D3D12_COMPARISON_FUNC_LESS_EQUAL;
    g_psoDrop = g_psoFull = g_psoSmooth = g_psoSmooth1 = nullptr; if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoDrop)))) return Fail("drop pipeline", hr);
    d.VS = { g_vs_drop07, sizeof g_vs_drop07 }; d.PS = { g_ps_drop07, sizeof g_ps_drop07 }; if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoDrop07)))) return Fail("2007 drop pipeline", hr);
    d.VS = { g_vs_full, sizeof g_vs_full }; d.PS = { g_ps_smooth, sizeof g_ps_smooth }; d.NumRenderTargets = 1; d.RTVFormats[1] = DXGI_FORMAT_UNKNOWN; d.DSVFormat = DXGI_FORMAT_UNKNOWN; d.DepthStencilState.DepthEnable = FALSE; d.SampleDesc.Count = 1; d.BlendState = {}; bl.RenderTargetWriteMask = 15;
    if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoSmooth)))) return Fail("smoothing pipeline", hr);
    if (rt.samples > 1) { d.PS = { g_ps_smooth_ms, sizeof g_ps_smooth_ms }; if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoSmooth1)))) return Fail("smoothing pipeline", hr); } else g_psoSmooth1 = g_psoSmooth;
    bl.BlendEnable = TRUE; bl.BlendOp = bl.BlendOpAlpha = D3D12_BLEND_OP_ADD; bl.SrcBlendAlpha = bl.DestBlendAlpha = D3D12_BLEND_ONE; d.SampleDesc.Count = rt.samples; d.PS = { g_ps_full, sizeof g_ps_full }; d.RTVFormats[0] = rt.fmt; d.DSVFormat = DXGI_FORMAT_UNKNOWN; d.DepthStencilState.DepthEnable = FALSE; bl.SrcBlend = D3D12_BLEND_SRC_ALPHA; bl.DestBlend = D3D12_BLEND_INV_SRC_ALPHA; bl.RenderTargetWriteMask = 7;
    if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoFull)))) return Fail("water pipeline", hr);
    d.PS = { g_ps_full07, sizeof g_ps_full07 }; if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoFull07)))) return Fail("2007 water pipeline", hr);
    d.VS = { g_vs_globe, sizeof g_vs_globe }; d.DSVFormat = df; d.DepthStencilState.DepthEnable = TRUE; d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO; bl.BlendEnable = FALSE; bl.RenderTargetWriteMask = 7;
    d.PS = { g_ps_globe, sizeof g_ps_globe }; bl.BlendEnable = TRUE; bl.SrcBlend = bl.SrcBlendAlpha = D3D12_BLEND_SRC1_ALPHA; bl.DestBlend = bl.DestBlendAlpha = D3D12_BLEND_INV_SRC1_ALPHA; bl.RenderTargetWriteMask = 15; d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;      // the scene's alpha is how far HD blurs; depth, so that the nearer of two glasses wins
    if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoGlobe)))) return Fail("bowl pipeline", hr);
    Log("drawing ready: %ux%u, %u sample(s), colour format %d, depth format %d, %s depth", rt.w, rt.h, rt.samples, rt.fmt, df, g_reversed ? "reversed" : "normal"); return true;
}
static void Bar(CL* c, ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) { D3D12_RESOURCE_BARRIER x = {}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition = { r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, a, b }; c->ResourceBarrier(1, &x); }
static void Restore(CL* c, State& s) {
    if (s.nHeaps) c->SetDescriptorHeaps(s.nHeaps, s.heaps); if (s.rs) c->SetGraphicsRootSignature(s.rs);
    for (UINT i = 0; i < s.args.size(); i++) { Arg& a = s.args[i]; switch (a.kind) { case 1: c->SetGraphicsRootDescriptorTable(i, { a.v }); break; case 2: c->SetGraphicsRootConstantBufferView(i, a.v); break; case 3: c->SetGraphicsRootShaderResourceView(i, a.v); break; case 4: c->SetGraphicsRootUnorderedAccessView(i, a.v); break; case 5: c->SetGraphicsRoot32BitConstants(i, (UINT)a.c.size(), a.c.data(), 0); break; } }
    if (s.pso) c->SetPipelineState(s.pso); if (s.topo) c->IASetPrimitiveTopology(s.topo); for (UINT i = 0; i < 8; i++) if (s.vbSet >> i & 1) c->IASetVertexBuffers(i, 1, &s.vb[i]); if (s.hasIb) c->IASetIndexBuffer(&s.ib);
    if (s.nVp) c->RSSetViewports(s.nVp, s.vp); if (s.nSc) c->RSSetScissorRects(s.nSc, s.sc); if (s.hasBlend) c->OMSetBlendFactor(s.blend); c->OMSetStencilRef(s.sref);
    if (s.nRt || s.hasDs) c->OMSetRenderTargets(s.nRt, s.nRt ? s.rt : nullptr, FALSE, s.hasDs ? &s.ds : nullptr);
}
// Setting "puddle": a thin sheet of cannon water on a floor is only a layer of single drops, which shows as blobs. Here each drop learns whether it is part of such a sheet: its neighbours
// lie at one height and it neither rises nor falls. Tank water has bigger drops and joins by itself. The shader draws those as wide flat discs that run into each other. life carries it: 2 x (share of 31 + 32 x width).
static void Puddles(std::vector<Drop>& d, double now) {
    struct Cell { int key = -1, low = 0, high = 0; float lo = 0; }; static std::vector<float> ground; static std::vector<Cell> grid; static std::unordered_map<int, std::pair<float, unsigned>> was; static double last; static unsigned turn; grid.assign(16384, Cell()); turn++;
    const float size = 0.2f, ease = last > 0 ? 1 - expf(-(float)std::min(0.1, std::max(0.0, now - last)) * 12) : 1; last = now; auto fl = [&](float v) { return (int)floorf(v / size); };
    auto find = [&](int x, int y, int z, bool make) -> Cell* { int key = ((x * 73856093) ^ (y * 19349663) ^ (z * 83492791)) & 0x7fffffff; for (int k = 0; k < 8; k++) { Cell& c = grid[(key + k) & 16383]; if (c.key == key) return &c; if (c.key < 0) { if (!make) return nullptr; c.key = key; c.lo = 1e9f; return &c; } } return nullptr; };
    auto gun = [](const Drop& p) { return ((long long)p.density & 1) != 0; }; for (const Drop& p : d) if (gun(p)) if (Cell* c = find(fl(p.x), fl(p.y), fl(p.z), true)) c->lo = std::min(c->lo, p.y);
    ground.resize(d.size()); for (size_t k = 0; k < d.size(); k++) { const Drop& p = d[k]; if (!gun(p)) continue; float lo = p.y; int x = fl(p.x), y = fl(p.y), z = fl(p.z); for (int i = 0; i < 18; i++) if (Cell* c = find(x + i % 3 - 1, y - i / 9, z + i / 3 % 3 - 1, false)) lo = std::min(lo, c->lo); ground[k] = lo; if (Cell* c = find(x, y, z, false)) (p.y < lo + 0.11f ? c->low : c->high)++; }
    auto step = [](float a, float b, float v) { v = std::min(1.f, std::max(0.f, (v - a) / (b - a))); return v * v * (3 - 2 * v); };
    for (size_t k = 0; k < d.size(); k++) {
        Drop& p = d[k]; if (!gun(p)) { p.life = std::min(p.life, 1.f); continue; } int n = 0, above = 0, x = fl(p.x), y = fl(p.y), z = fl(p.z); for (int i = 0; i < 27; i++) if (Cell* c = find(x + i % 3 - 1, y + i / 3 % 3 - 1, z + i / 9 - 1, false)) { n += c->low; above += c->high; }
        float flat = (1 - step(0.07f, 0.13f, p.y - ground[k])) * (1 - step(0.25f, 0.7f, above / (float)std::max(n, 1))) * (1 - step(6.0f, 8.5f, sqrtf(p.vx * p.vx + p.vz * p.vz))) * (1 - step(0.5f, 1.2f, fabsf(p.vy))) * step(1, 4, (float)n), wide = std::min(0.28f, std::max(0.16f, 2.0f * sqrtf(0.36f / std::max(n, 1))));
        auto& w = was[(int)p.density]; if (w.second) flat = w.first + (flat - w.first) * ease; w = { flat, turn }; p.life = std::min(1.f, std::max(0.f, p.life)) + 2.f * ((int)(flat * 31 + 0.5f) + 32 * (int)((wide - 0.08f) / 0.01f + 0.5f));
    }
    if (turn % 64 == 0) for (auto i = was.begin(); i != was.end();) i = i->second.second + 8 < turn ? was.erase(i) : std::next(i);
}
static void Holograms(CL* c, State& s, UINT part, bool water, const std::vector<Globe>& gl);
static void Paint(CL* c, State& s) {
    static thread_local std::vector<Drop> d; static thread_local std::vector<Globe> gl; std::string world; double age = 0;
    { std::lock_guard<std::mutex> l(g_dropLock); gl = g_globes; if (!g_set.draw) d.clear(); else d = g_drops; if (d.empty() && gl.empty()) return; world = g_worldName; LARGE_INTEGER n; QueryPerformanceCounter(&n); if (g_freq.QuadPart) age = double(n.QuadPart - g_dropTime.QuadPart) / g_freq.QuadPart; }
    View rt, ds; { std::lock_guard<std::mutex> l(g_mx); auto a = g_rtv.find(s.sceneRt.ptr), b = g_dsv.find(s.sceneDs.ptr); if (a == g_rtv.end() || b == g_dsv.end()) return; rt = a->second; ds = b->second; }
    D3D12_GPU_VIRTUAL_ADDRESS fr = s.frame ? s.frame : g_bigCbv; if (!fr) { if (g_logged < 40) { g_logged = 40; Log("no camera block found; water not drawn"); } return; }
    if (rt.w != ds.w || rt.h != ds.h || rt.samples != ds.samples || !Prepare(rt, ds)) return;
    if (g_set.puddle > 0 && !d.empty()) { LARGE_INTEGER a, b; QueryPerformanceCounter(&a); Puddles(d, g_freq.QuadPart ? double(a.QuadPart) / g_freq.QuadPart : 0); QueryPerformanceCounter(&b); static double most; static int seen; most = std::max(most, 1000.0 * (b.QuadPart - a.QuadPart) / std::max<LONGLONG>(1, g_freq.QuadPart)); if (++seen == 300) Log("puddles: %d drops, at most %.2f ms", (int)d.size(), most); } else for (Drop& p : d) p.life = std::min(p.life, 1.f);      // the shader only needs the last bit of a drop's life, and reads more into numbers over 2
    UINT n = (UINT)std::min<size_t>(d.size(), MAXD), u = ((g_upAt & 7) + 1) & 7, slot = g_upAt >> 8; g_upAt = slot << 8 | u; memcpy(g_upPtr[u] + SKY, d.data(), n * sizeof(Drop));
    static std::string skyIn[8]; if (skyIn[u] != world) { skyIn[u] = world; auto& sky = FogSky(world); for (UINT b : { u, 8 + u }) for (UINT i = 0; i < SKY; i++) g_upPtr[b][i] = sky.size() == SKY * 3 ? Drop{ sky[i * 3], sky[i * 3 + 1], sky[i * 3 + 2], 1 } : Drop{}; }
    static const float look[4][8] = { /* hues of the 2007 cave, ice and lava drop pictures; cloud had none */ { 4.4f, 1.6f, 0.9f, 0.9f, 0.04f, 0.20f, 0.55f, 0.9f }, { 4.2f, 2.8f, 0.5f, 0.9f, 0.02f, 0.27f, 0.85f, 0.9f }, { 5.0f, 1.0f, 0.9f, 0.9f, 0.02f, 0.36f, 0.42f, 0.9f }, { 4.4f, 1.4f, 0.7f, 0.7f, 0.03f, 0.27f, 0.70f, 0.8f } };
    int k = world == "ice" ? 1 : world == "lava" ? 2 : world == "cloud" ? 3 : 0; const bool old = g_set.real < 0.5f; float con[20] = { old ? g_set.size07 : g_set.dropSize, (float)std::min(age, 0.0167), (float)rt.w, (float)rt.h }; memcpy(con + 4, look[k], 32); static LARGE_INTEGER t0; LARGE_INTEGER tn; QueryPerformanceCounter(&tn); if (!t0.QuadPart) t0 = tn; con[12] = (float)fmod(double(tn.QuadPart - t0.QuadPart) / g_freq.QuadPart, 1000.0); con[15] = g_set.ripple; con[16] = g_set.bend07; con[17] = g_set.blue07; con[18] = g_set.real; con[19] = (float)n;
   
    UINT inc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); D3D12_GPU_DESCRIPTOR_HANDLE tab = g_srvHeap->GetGPUDescriptorHandleForHeapStart(); tab.ptr += (UINT64)slot * 7 * inc; auto zTab = [&](int i) { D3D12_GPU_DESCRIPTOR_HANDLE h = tab; h.ptr += (UINT64)(2 + i) * inc; return h; };
    const auto RT = D3D12_RESOURCE_STATE_RENDER_TARGET, SR = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; ID3D12Resource* scene = rt.res;
    auto copyScene = [&] { if (rt.samples > 1) { Bar(c, scene, RT, D3D12_RESOURCE_STATE_RESOLVE_SOURCE); Bar(c, g_t.copy, SR, D3D12_RESOURCE_STATE_RESOLVE_DEST); c->ResolveSubresource(g_t.copy, 0, scene, 0, rt.fmt); Bar(c, scene, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, RT); Bar(c, g_t.copy, D3D12_RESOURCE_STATE_RESOLVE_DEST, SR); }
    else { Bar(c, scene, RT, D3D12_RESOURCE_STATE_COPY_SOURCE); Bar(c, g_t.copy, SR, D3D12_RESOURCE_STATE_COPY_DEST); D3D12_TEXTURE_COPY_LOCATION a = {}, b = {}; a.pResource = g_t.copy; b.pResource = scene; a.Type = b.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; c->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr); Bar(c, scene, D3D12_RESOURCE_STATE_COPY_SOURCE, RT); Bar(c, g_t.copy, D3D12_RESOURCE_STATE_COPY_DEST, SR); } };
    D3D12_VIEWPORT vp = { 0, 0, (float)rt.w, (float)rt.h, 0, 1 }; D3D12_RECT sc = { 0, 0, (LONG)rt.w, (LONG)rt.h }; D3D12_CPU_DESCRIPTOR_HANDLE fh = g_rtvHeap->GetCPUDescriptorHandleForHeapStart(); const float zero[4] = {};
    auto mine = [&] { c->SetDescriptorHeaps(1, &g_srvHeap); c->SetGraphicsRootSignature(g_rs); c->SetGraphicsRootConstantBufferView(0, fr); c->SetGraphicsRoot32BitConstants(1, 20, con, 0); c->SetGraphicsRootShaderResourceView(2, g_up[u]->GetGPUVirtualAddress()); c->SetGraphicsRootDescriptorTable(3, tab); c->SetGraphicsRootDescriptorTable(4, zTab(2)); c->SetGraphicsRootDescriptorTable(5, zTab(3)); c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); }; mine();
    if (!g_picSent) {                             // once: the two 2007 pictures go to the card
        g_picSent = true; for (int k = 0; k < 2; k++) { UINT64 at = 0; for (UINT m = 0; m < (k ? 1u : 7u); m++) { const UINT z = k ? 256 : 64 >> m; D3D12_TEXTURE_COPY_LOCATION a = {}, b = {}; a.pResource = g_pic[k]; a.SubresourceIndex = m; b.pResource = g_picUp; b.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; b.PlacedFootprint.Footprint = { k ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_R16G16_UNORM, z, z, 1, k ? 1024u : 256u };
            if (k) for (UINT i = 0; i < 7; i++) at = (at + 256 * (64 >> i) + 511) / 512 * 512; b.PlacedFootprint.Offset = at; c->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr); at = (at + 256 * z + 511) / 512 * 512; } Bar(c, g_pic[k], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); }
    }
    const bool holo = !s.late.empty();
    if (n) { if (!g_fieldMs) Bar(c, g_t.field, SR, RT);
    D3D12_CPU_DESCRIPTOR_HANDLE zh[3]; for (int i = 0; i < 3; i++) { zh[i] = fh; zh[i].ptr += (SIZE_T)(i + 1) * g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); } const float far1[4] = { 1e6f, 0, 0, 0 }; Bar(c, g_t.z[0], SR, RT);
    c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); D3D12_CPU_DESCRIPTOR_HANDLE two[2] = { zh[0], fh }; c->OMSetRenderTargets(2, two, FALSE, &s.sceneDs); c->ClearRenderTargetView(fh, zero, 0, nullptr); c->ClearRenderTargetView(zh[0], far1, 0, nullptr); c->SetPipelineState(old ? g_psoDrop07 : g_psoDrop); c->DrawInstanced(4, !old && g_set.spray > 0 ? n * 4 : n, 0, 0);
    if (g_fieldMs) { Bar(c, g_fieldMs, RT, D3D12_RESOURCE_STATE_RESOLVE_SOURCE); Bar(c, g_t.field, SR, D3D12_RESOURCE_STATE_RESOLVE_DEST); c->ResolveSubresource(g_t.field, 0, g_fieldMs, 0, DXGI_FORMAT_R16G16B16A16_FLOAT); Bar(c, g_t.field, D3D12_RESOURCE_STATE_RESOLVE_DEST, SR); Bar(c, g_fieldMs, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, RT); } else Bar(c, g_t.field, RT, SR);
    Bar(c, g_t.z[0], RT, SR); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (int i = 0; i < 4; i++) {                 // across, down, then both again at full detail
        int to = i & 1 ? 2 : 1, from = i ? 3 - to : 0; const float k = i > 1 ? 2.f : 1.f, way[2] = { i & 1 ? 0.f : k, i & 1 ? k : 0.f }; Bar(c, g_t.z[to], SR, RT); c->OMSetRenderTargets(1, &zh[to], FALSE, nullptr); c->ClearRenderTargetView(zh[to], far1, 0, nullptr);
        c->SetPipelineState(i ? g_psoSmooth : g_psoSmooth1); c->SetGraphicsRootDescriptorTable(4, zTab(from)); c->SetGraphicsRoot32BitConstants(1, 2, way, 13); c->DrawInstanced(3, 1, 0, 0); Bar(c, g_t.z[to], RT, SR);
    }
    if (holo) {                                   // what lies behind the water has to be in the picture that the water is drawn over
        Bar(c, g_t.z[2], SR, D3D12_RESOURCE_STATE_COPY_SOURCE); D3D12_TEXTURE_COPY_LOCATION a = {}, b = {}; a.pResource = g_zBuf; a.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; a.PlacedFootprint.Footprint = { DXGI_FORMAT_R32_FLOAT, rt.w, rt.h, 1, g_zRow * 4 }; b.pResource = g_t.z[2];
        c->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr); Bar(c, g_t.z[2], D3D12_RESOURCE_STATE_COPY_SOURCE, SR); Bar(c, g_zBuf, D3D12_RESOURCE_STATE_COPY_DEST, SR); Holograms(c, s, 0, true, gl); mine();
    }
    copyScene(); c->SetGraphicsRootDescriptorTable(4, zTab(2)); c->OMSetRenderTargets(1, &s.sceneRt, FALSE, nullptr); c->SetPipelineState(old ? g_psoFull07 : g_psoFull); c->DrawInstanced(3, 1, 0, 0);
    }
    if (holo) { Holograms(c, s, 1, n > 0, gl); mine(); }
    // The blue glasses (tubes, domes on water tanks, the cannon's bowl). Their buffer holds one line for each glass (its middle), then all corners.
    std::vector<const GlobeShape*> shape; UINT many = 0, total = 0; for (auto& b : gl) { auto& q = GlobeMesh(b.kind); if (q.mesh.empty() || many + 1 + total + q.mesh.size() > GLASS) { shape.push_back(nullptr); continue; } shape.push_back(&q); many++; total += (UINT)q.mesh.size(); }
    if (many) {                                   // over a fresh copy of the picture, so that water behind it shows too
        Drop* o = g_upPtr[8 + u] + SKY; auto turn = [](const float* m, float x, float y, float z, int r) { return m[r] * x + m[3 + r] * y + m[6 + r] * z; };
        auto place = [&](std::vector<Drop>& to, const Globe& b, const GlobeShape& q, float at) { const float* m = b.m; for (size_t i = 0; i < q.mesh.size(); i++) { const Drop& p = q.mesh[i]; to.push_back({ turn(m, p.x, p.y, p.z, 0) + m[9], turn(m, p.x, p.y, p.z, 1) + m[10], turn(m, p.x, p.y, p.z, 2) + m[11], p.life, turn(m, p.vx, p.vy, p.vz, 0), turn(m, p.vx, p.vy, p.vz, 1), turn(m, p.vx, p.vy, p.vz, 2), at }); } };
        static thread_local std::vector<Drop> tube, t; static thread_local std::vector<Globe> tubeOf; size_t still = 0; while (still < gl.size() && gl[still].kind > 1 && shape[still]) still++;      // tubes come first and never move: worked out once a level
        if (tubeOf.size() != still || (still && memcmp(tubeOf.data(), gl.data(), still * sizeof(Globe)))) { tubeOf.assign(gl.begin(), gl.begin() + still); tube.clear(); for (size_t k = 0; k < still; k++) place(tube, gl[k], *shape[k], (float)k); }
        for (size_t k = 0; k < gl.size(); k++) if (auto* q = shape[k]) { const float* m = gl[k].m; const float* p = q->mid; *o++ = { turn(m, p[0], p[1], p[2], 0) + m[9], turn(m, p[0], p[1], p[2], 1) + m[10], turn(m, p[0], p[1], p[2], 2) + m[11] }; }
        memcpy(o, tube.data(), tube.size() * sizeof(Drop)); o += tube.size(); t.clear(); float at = 0; for (size_t k = 0; k < gl.size(); k++) if (auto* q = shape[k]) { if (k >= still) place(t, gl[k], *q, at); at++; } memcpy(o, t.data(), t.size() * sizeof(Drop));
// Glass and sun colour of each world (cave, ice, lava, cloud), measured in 2007 recordings; Lava World has none, so it takes the cloud's.
        static const float room[4][6] = { { 0.21f, 0.68f, 1.09f, 0.12f, 0.27f, 0.55f }, { 0.01f, 0.36f, 1.0f, 0.14f, 0.14f, 0.14f }, { 0.21f, 0.68f, 1.09f, 0.2f, 0.4f, 0.6f }, { 0.21f, 0.68f, 1.09f, 0.9f, 0.85f, 0.8f } };
        float g[8] = { room[k][0], room[k][1], room[k][2], 0, room[k][3], room[k][4], room[k][5], g_set.globe > 1.5f ? 1.f : 0.f }, from = (float)many;
        c->SetGraphicsRoot32BitConstants(1, 8, g, 4); c->SetGraphicsRoot32BitConstants(1, 1, &from, 1); c->SetGraphicsRootShaderResourceView(2, g_up[8 + u]->GetGPUVirtualAddress()); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->OMSetRenderTargets(1, &s.sceneRt, FALSE, &s.sceneDs);
        copyScene(); c->SetPipelineState(g_psoGlobe); c->DrawInstanced(total, 1, 0, 0);
    }
    if (holo) { Holograms(c, s, 2, n > 0, gl); if (n) Bar(c, g_zBuf, SR, D3D12_RESOURCE_STATE_COPY_DEST); s.late.clear(); }
    Restore(c, s);
}

// ---- command list hooks: remember what the game set, so it can be put back
static std::set<void**> g_vtCl; static std::mutex g_vtLock;
static void* o_[128];
static HRESULT STDMETHODCALLTYPE cReset(CL* c, ID3D12CommandAllocator* a, ID3D12PipelineState* p) { if (!t_in) { State& s = St(c); s = State(); s.pso = p; } return ((HRESULT(STDMETHODCALLTYPE*)(CL*, ID3D12CommandAllocator*, ID3D12PipelineState*))o_[10])(c, a, p); }
typedef void (STDMETHODCALLTYPE* DrawF)(CL*, UINT, UINT, UINT, UINT); typedef void (STDMETHODCALLTYPE* DrawIF)(CL*, UINT, UINT, UINT, INT, UINT); typedef void (STDMETHODCALLTYPE* ExecF)(CL*, ID3D12CommandSignature*, UINT, ID3D12Resource*, UINT64, ID3D12Resource*, UINT64);
static void Count(CL* c) { if (t_in) return; State& s = St(c); if (!s.scene || !s.hasDs || !s.nRt || s.rt[0].ptr != s.sceneRt.ptr) return; s.draws++; if (s.rs) { std::lock_guard<std::mutex> l(g_mx); auto i = g_rsB0.find(s.rs); if (i != g_rsB0.end() && i->second >= 0 && (size_t)i->second < s.args.size() && s.args[i->second].kind == 2) s.frame = s.args[i->second].v; } }
// The see-through balls over a transformer. HD draws them with the scene, so the water, which comes last, covered them. While there is water they are held back until it is known where the water is:
// first the parts behind it, then the water, then the parts in front.
extern char g_holoSum[16]; extern bool g_holoKnown; extern std::string g_holoCode[2]; struct HoloPso { ID3D12PipelineState* pso; ID3D12RootSignature* rs; UINT extra; }; static std::map<ID3D12PipelineState*, HoloPso> g_holo;      // HD's pipeline -> ours, whose root signature has two more places from `extra` on
struct Late { State s; int kind; UINT a[5]; ID3D12CommandSignature* sig; ID3D12Resource *args, *count; UINT64 at, countAt; };
static void Again(CL* c, const Late& l) { if (l.kind == 0) ((DrawF)o_[12])(c, l.a[0], l.a[1], l.a[2], l.a[3]); else if (l.kind == 1) ((DrawIF)o_[13])(c, l.a[0], l.a[1], l.a[2], (INT)l.a[3], l.a[4]); else ((ExecF)o_[59])(c, l.sig, l.a[0], l.args, l.at, l.count, l.countAt); }
static void Holograms(CL* c, State& s, UINT part, bool water, const std::vector<Globe>& gl) {      // t_in is set by the caller, who puts the state back
    struct { UINT row, part, any, bowls; float bowl[4][4]; } k = { g_zRow, part, water, 0 };
    for (auto& b : gl) if (b.kind < 2 && k.bowls < 4) { auto& q = GlobeMesh(b.kind); if (q.mesh.empty()) continue; float* o = k.bowl[k.bowls++]; const float *m = b.m, *p = q.mid; float r = 0; for (auto& v : q.mesh) r = std::max(r, (v.x - p[0]) * (v.x - p[0]) + (v.y - p[1]) * (v.y - p[1]) + (v.z - p[2]) * (v.z - p[2])); for (int i = 0; i < 3; i++) o[i] = m[i] * p[0] + m[3 + i] * p[1] + m[6 + i] * p[2] + m[9 + i]; o[3] = sqrtf(r); }
    for (auto& p : s.late) { HoloPso h; { std::lock_guard<std::mutex> l(g_mx); auto i = g_holo.find(p->s.pso); if (i == g_holo.end()) continue; h = i->second; }
        State v = p->s; v.pso = h.pso; v.rs = h.rs; Restore(c, v); c->SetGraphicsRootShaderResourceView(h.extra, g_zBuf->GetGPUVirtualAddress()); c->SetGraphicsRoot32BitConstants(h.extra + 1, 20, &k, 0); Again(c, *p); }
}
static void Flush(CL* c, State& s) {      // as HD draws them, when the water did not take care of them
    if (s.late.empty()) return; auto L = std::move(s.late); s.late.clear(); const bool was = t_in; t_in = true;
    for (auto& p : L) { Restore(c, p->s); Again(c, *p); }
    Restore(c, s); t_in = was;
}
static bool Later(CL* c, Late l) {
    if (t_in || g_broken || g_holo.empty()) return false; State& s = St(c); if (!s.scene || !s.hasDs || !s.nRt || s.rt[0].ptr != s.sceneRt.ptr || s.late.size() > 63) return false;
    { std::lock_guard<std::mutex> k(g_mx); if (!g_holo.count(s.pso)) return false; } { std::lock_guard<std::mutex> k(g_dropLock); if ((!g_set.draw || g_drops.empty()) && g_globes.empty()) return false; }
    l.s = s; l.s.late.clear(); s.late.push_back(std::make_shared<Late>(std::move(l))); static bool said; if (!said) { said = true; Log("holograms are drawn together with the water"); } return true;
}
// Something a held-back draw reads is about to change: draw it now, as HD would have.
static bool Touches(State& s, UINT n, const D3D12_RESOURCE_BARRIER* b) {
    ID3D12Resource* depth = nullptr; { std::lock_guard<std::mutex> l(g_mx); auto i = g_dsv.find(s.sceneDs.ptr); if (i != g_dsv.end()) depth = i->second.res; }
    for (UINT i = 0; i < n; i++) if (b[i].Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION) { ID3D12Resource* r = b[i].Transition.pResource; if (!r) continue; if (r == depth || r == s.scene) return true; D3D12_RESOURCE_DESC d = r->GetDesc(); if (d.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER) continue; const UINT64 a = r->GetGPUVirtualAddress();
        for (auto& l : s.late) { if (r == l->args || r == l->count || (l->s.hasIb && l->s.ib.BufferLocation - a < d.Width)) return true; for (int k = 0; k < 8; k++) if (l->s.vbSet >> k & 1 && l->s.vb[k].BufferLocation - a < d.Width) return true; for (auto& g : l->s.args) if (g.kind >= 2 && g.kind <= 4 && g.v - a < d.Width) return true; } }
    return false;
}
static HRESULT STDMETHODCALLTYPE cClose(CL* c) { if (!t_in) Flush(c, St(c)); return ((HRESULT(STDMETHODCALLTYPE*)(CL*))o_[9])(c); }
static void STDMETHODCALLTYPE cDraw(CL* c, UINT a, UINT b, UINT d, UINT e) { Count(c); if (Later(c, { {}, 0, { a, b, d, e } })) return; ((DrawF)o_[12])(c, a, b, d, e); }
static void STDMETHODCALLTYPE cDrawI(CL* c, UINT a, UINT b, UINT d, INT e, UINT f) { Count(c); if (Later(c, { {}, 1, { a, b, d, (UINT)e, f } })) return; ((DrawIF)o_[13])(c, a, b, d, e, f); }
static void STDMETHODCALLTYPE cExec(CL* c, ID3D12CommandSignature* a, UINT n, ID3D12Resource* b, UINT64 o, ID3D12Resource* q, UINT64 qo) { Count(c); if (Later(c, { {}, 2, { n }, a, b, q, o, qo })) return; ((ExecF)o_[59])(c, a, n, b, o, q, qo); }
#define HOOK(NAME, N, SIG, CALL, BODY) typedef void (STDMETHODCALLTYPE* F##NAME) SIG; static void STDMETHODCALLTYPE NAME SIG { if (!t_in) { State& s = St(c); BODY } ((F##NAME)o_[N]) CALL; }
HOOK(cTopo, 20, (CL* c, D3D12_PRIMITIVE_TOPOLOGY t), (c, t), s.topo = t;)
HOOK(cVp, 21, (CL* c, UINT n, const D3D12_VIEWPORT* v), (c, n, v), s.nVp = std::min(n, 8u); memcpy(s.vp, v, s.nVp * sizeof *v);)
HOOK(cSc, 22, (CL* c, UINT n, const D3D12_RECT* v), (c, n, v), s.nSc = std::min(n, 8u); memcpy(s.sc, v, s.nSc * sizeof *v);)
HOOK(cBf, 23, (CL* c, const FLOAT* v), (c, v), s.hasBlend = v != nullptr; if (v) memcpy(s.blend, v, 16);)
HOOK(cSr, 24, (CL* c, UINT v), (c, v), s.sref = v;)
HOOK(cPso, 25, (CL* c, ID3D12PipelineState* p), (c, p), s.pso = p;)
HOOK(cHeap, 28, (CL* c, UINT n, ID3D12DescriptorHeap* const* h), (c, n, h), s.nHeaps = std::min(n, 2u); for (UINT i = 0; i < s.nHeaps; i++) s.heaps[i] = h[i];)
HOOK(cRs, 30, (CL* c, ID3D12RootSignature* r), (c, r), if (r != s.rs) { s.rs = r; s.args.clear(); })
static Arg& ArgAt(State& s, UINT i) { if (s.args.size() <= i) s.args.resize(i + 1); return s.args[i]; }
HOOK(cTab, 32, (CL* c, UINT i, D3D12_GPU_DESCRIPTOR_HANDLE h), (c, i, h), Arg& a = ArgAt(s, i); a.kind = 1; a.v = h.ptr;)
HOOK(cC1, 34, (CL* c, UINT i, UINT v, UINT o), (c, i, v, o), Arg& a = ArgAt(s, i); a.kind = 5; if (a.c.size() <= o) a.c.resize(o + 1); a.c[o] = v;)
HOOK(cCn, 36, (CL* c, UINT i, UINT n, const void* v, UINT o), (c, i, n, v, o), Arg& a = ArgAt(s, i); a.kind = 5; if (a.c.size() < o + n) a.c.resize(o + n); memcpy(&a.c[o], v, n * 4);)
HOOK(cCbv, 38, (CL* c, UINT i, D3D12_GPU_VIRTUAL_ADDRESS v), (c, i, v), Arg& a = ArgAt(s, i); a.kind = 2; a.v = v;)
HOOK(cSrv, 40, (CL* c, UINT i, D3D12_GPU_VIRTUAL_ADDRESS v), (c, i, v), Arg& a = ArgAt(s, i); a.kind = 3; a.v = v;)
HOOK(cUav, 42, (CL* c, UINT i, D3D12_GPU_VIRTUAL_ADDRESS v), (c, i, v), Arg& a = ArgAt(s, i); a.kind = 4; a.v = v;)
HOOK(cIb, 43, (CL* c, const D3D12_INDEX_BUFFER_VIEW* v), (c, v), s.hasIb = v != nullptr; if (v) s.ib = *v;)
HOOK(cVb, 44, (CL* c, UINT f, UINT n, const D3D12_VERTEX_BUFFER_VIEW* v), (c, f, n, v), for (UINT i = 0; i < n && f + i < 8; i++) { if (v) { s.vb[f + i] = v[i]; s.vbSet |= 1u << (f + i); } else s.vbSet &= ~(1u << (f + i)); })
static bool Hdr(DXGI_FORMAT f) { return f == DXGI_FORMAT_R16G16B16A16_FLOAT || f == DXGI_FORMAT_R11G11B10_FLOAT || f == DXGI_FORMAT_R32G32B32A32_FLOAT; }
HOOK(cRt, 46, (CL* c, UINT n, const D3D12_CPU_DESCRIPTOR_HANDLE* r, BOOL one, const D3D12_CPU_DESCRIPTOR_HANDLE* d), (c, n, r, one, d),
    s.nRt = std::min(n, 8u); for (UINT i = 0; i < s.nRt && r; i++) { if (one) s.rt[i].ptr = r[0].ptr + (SIZE_T)i * g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); else s.rt[i] = r[i]; } s.hasDs = d != nullptr; if (d) s.ds = *d;
    if (n == 1 && r && d) { std::lock_guard<std::mutex> l(g_mx); auto i = g_rtv.find(r[0].ptr); auto j = g_dsv.find(d->ptr); if (i != g_rtv.end() && j != g_dsv.end() && Hdr(i->second.fmt) && i->second.w >= 640 && i->second.w == j->second.w) { if (s.scene != i->second.res) { s.scene = i->second.res; s.draws = 0; } s.sceneRt = r[0]; s.sceneDs = *d; } })
typedef void (STDMETHODCALLTYPE* BarF)(CL*, UINT, const D3D12_RESOURCE_BARRIER*); typedef void (STDMETHODCALLTYPE* ClrF)(CL*, D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_CLEAR_FLAGS, FLOAT, UINT8, UINT, const D3D12_RECT*);
static void STDMETHODCALLTYPE cBar(CL* c, UINT n, const D3D12_RESOURCE_BARRIER* b) {
    if (!t_in && !g_broken) { State& s = St(c); if (s.scene && s.draws) for (UINT i = 0; i < n; i++) if (b[i].Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION && b[i].Transition.pResource == s.scene && b[i].Transition.StateBefore & D3D12_RESOURCE_STATE_RENDER_TARGET) {
        bool wet; { std::lock_guard<std::mutex> l(g_dropLock); wet = !g_worldName.empty(); }
        if (wet && g_logged < 12) { g_logged++; Log("scene image done after %u draws, next use %x, camera block %s", s.draws, b[i].Transition.StateAfter, s.frame ? "found" : g_bigCbv ? "by size" : "missing"); }
        t_in = true; Paint(c, s); t_in = false; Flush(c, s); s.draws = 0; break; }
        if (!s.late.empty() && Touches(s, n, b)) { static bool said; if (!said) { said = true; Log("a hologram could not wait for the water"); } Flush(c, s); } }
    ((BarF)o_[26])(c, n, b);
}
static void STDMETHODCALLTYPE cClearD(CL* c, D3D12_CPU_DESCRIPTOR_HANDLE h, D3D12_CLEAR_FLAGS f, FLOAT d, UINT8 st, UINT n, const D3D12_RECT* r) { if (!t_in && f & D3D12_CLEAR_FLAG_DEPTH && St(c).sceneDs.ptr == h.ptr) g_reversed = d < 0.5f; ((ClrF)o_[47])(c, h, f, d, st, n, r); }
static void PatchList(IUnknown* u) {
    CL* c = nullptr; if (!u || FAILED(u->QueryInterface(IID_PPV_ARGS(&c)))) return; std::lock_guard<std::mutex> l(g_vtLock); void** v = *(void***)c;
    if (c->GetType() == D3D12_COMMAND_LIST_TYPE_DIRECT && !g_vtCl.count(v)) {
        if (!g_vtCl.empty()) { if (o_[12] != v[12] && v[12] != (void*)cDraw) Log("a second kind of command list appeared; it is left alone"); c->Release(); return; }
        g_vtCl.insert(v); struct { int n; void* f; } h[] = { { 9, (void*)cClose }, { 10, (void*)cReset }, { 12, (void*)cDraw }, { 13, (void*)cDrawI }, { 20, (void*)cTopo }, { 21, (void*)cVp }, { 22, (void*)cSc }, { 23, (void*)cBf }, { 24, (void*)cSr }, { 25, (void*)cPso }, { 26, (void*)cBar }, { 28, (void*)cHeap }, { 30, (void*)cRs }, { 32, (void*)cTab }, { 34, (void*)cC1 }, { 36, (void*)cCn }, { 38, (void*)cCbv }, { 40, (void*)cSrv }, { 42, (void*)cUav }, { 43, (void*)cIb }, { 44, (void*)cVb }, { 46, (void*)cRt }, { 47, (void*)cClearD }, { 59, (void*)cExec } };
        for (auto& x : h) o_[x.n] = v[x.n]; for (auto& x : h) PatchSlot(v + x.n, x.f); Log("command list hooked");
    }
    c->Release();
}
// ---- device hooks
typedef HRESULT(STDMETHODCALLTYPE* MkList)(ID3D12Device*, UINT, D3D12_COMMAND_LIST_TYPE, ID3D12CommandAllocator*, ID3D12PipelineState*, REFIID, void**); typedef HRESULT(STDMETHODCALLTYPE* MkList1)(ID3D12Device*, UINT, D3D12_COMMAND_LIST_TYPE, D3D12_COMMAND_LIST_FLAGS, REFIID, void**);
typedef HRESULT(STDMETHODCALLTYPE* MkRs)(ID3D12Device*, UINT, const void*, SIZE_T, REFIID, void**); typedef void (STDMETHODCALLTYPE* MkCbv)(ID3D12Device*, const D3D12_CONSTANT_BUFFER_VIEW_DESC*, D3D12_CPU_DESCRIPTOR_HANDLE);
typedef void (STDMETHODCALLTYPE* MkRtv)(ID3D12Device*, ID3D12Resource*, const D3D12_RENDER_TARGET_VIEW_DESC*, D3D12_CPU_DESCRIPTOR_HANDLE); typedef void (STDMETHODCALLTYPE* MkDsv)(ID3D12Device*, ID3D12Resource*, const D3D12_DEPTH_STENCIL_VIEW_DESC*, D3D12_CPU_DESCRIPTOR_HANDLE);
static MkList o_mkList; static MkList1 o_mkList1; static MkRs o_mkRs; static MkCbv o_mkCbv; static MkRtv o_mkRtv; static MkDsv o_mkDsv;
static HRESULT STDMETHODCALLTYPE dList(ID3D12Device* d, UINT n, D3D12_COMMAND_LIST_TYPE t, ID3D12CommandAllocator* a, ID3D12PipelineState* p, REFIID r, void** o) { HRESULT h = o_mkList(d, n, t, a, p, r, o); if (SUCCEEDED(h) && o) PatchList((IUnknown*)*o); return h; }
static HRESULT STDMETHODCALLTYPE dList1(ID3D12Device* d, UINT n, D3D12_COMMAND_LIST_TYPE t, D3D12_COMMAND_LIST_FLAGS f, REFIID r, void** o) { HRESULT h = o_mkList1(d, n, t, f, r, o); if (SUCCEEDED(h) && o) PatchList((IUnknown*)*o); return h; }
static std::unordered_map<void*, std::string> g_rsText;
// HD's root signature with two more places at the end: how far the water is, and 20 numbers.
static ID3D12RootSignature* Wider(ID3D12RootSignature* of, UINT* extra) {
    std::string b; { std::lock_guard<std::mutex> l(g_mx); auto i = g_rsText.find(of); if (i == g_rsText.end()) return nullptr; b = i->second; } HMODULE d3d = GetModuleHandleA("d3d12.dll"); auto mk = (PFN_D3D12_CREATE_VERSIONED_ROOT_SIGNATURE_DESERIALIZER)GetProcAddress(d3d, "D3D12CreateVersionedRootSignatureDeserializer"); auto ser = (PFN_D3D12_SERIALIZE_VERSIONED_ROOT_SIGNATURE)GetProcAddress(d3d, "D3D12SerializeVersionedRootSignature");
    ID3D12VersionedRootSignatureDeserializer* z = nullptr; const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* q = nullptr; ID3D12RootSignature* r = nullptr; if (!mk || !ser || FAILED(mk(b.data(), b.size(), IID_PPV_ARGS(&z)))) return nullptr;
    if (SUCCEEDED(z->GetRootSignatureDescAtVersion(D3D_ROOT_SIGNATURE_VERSION_1_1, &q))) {
        D3D12_VERSIONED_ROOT_SIGNATURE_DESC d = *q; std::vector<D3D12_ROOT_PARAMETER1> p(d.Desc_1_1.pParameters, d.Desc_1_1.pParameters + d.Desc_1_1.NumParameters); *extra = (UINT)p.size(); D3D12_ROOT_PARAMETER1 x = {}; x.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL; x.ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; x.Descriptor = { 0, 77, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_VOLATILE }; p.push_back(x);
        x = {}; x.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL; x.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; x.Constants = { 0, 77, 20 }; p.push_back(x); d.Desc_1_1.NumParameters = (UINT)p.size(); d.Desc_1_1.pParameters = p.data(); d.Desc_1_1.Flags &= ~D3D12_ROOT_SIGNATURE_FLAG_DENY_PIXEL_SHADER_ROOT_ACCESS;
        ID3DBlob *o = nullptr, *e = nullptr; if (SUCCEEDED(ser(&d, &o, &e))) { g_dev->CreateRootSignature(0, o->GetBufferPointer(), o->GetBufferSize(), IID_PPV_ARGS(&r)); o->Release(); } else Log("hologram: no room in HD's root signature (%s)", e ? (const char*)e->GetBufferPointer() : "?"); if (e) e->Release();
    }
    z->Release(); return r;
}
static HRESULT STDMETHODCALLTYPE dRs(ID3D12Device* d, UINT n, const void* b, SIZE_T len, REFIID r, void** o) {
    HRESULT h = o_mkRs(d, n, b, len, r, o); if (FAILED(h) || !o) return h; int at = -1; auto mk = (PFN_D3D12_CREATE_VERSIONED_ROOT_SIGNATURE_DESERIALIZER)GetProcAddress(GetModuleHandleA("d3d12.dll"), "D3D12CreateVersionedRootSignatureDeserializer"); ID3D12VersionedRootSignatureDeserializer* z = nullptr; const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* q = nullptr;
    if (mk && SUCCEEDED(mk(b, len, IID_PPV_ARGS(&z)))) { if (SUCCEEDED(z->GetRootSignatureDescAtVersion(D3D_ROOT_SIGNATURE_VERSION_1_1, &q))) for (UINT i = 0; i < q->Desc_1_1.NumParameters; i++) { auto& p = q->Desc_1_1.pParameters[i]; if (p.ParameterType == D3D12_ROOT_PARAMETER_TYPE_CBV && p.Descriptor.ShaderRegister == 0 && p.Descriptor.RegisterSpace == 0) at = (int)i; } z->Release(); }
    std::lock_guard<std::mutex> l(g_mx); g_rsB0[*o] = at; if (!t_in) g_rsText[*o].assign((const char*)b, len); return h;
}
typedef HRESULT(STDMETHODCALLTYPE* MkPso)(ID3D12Device*, const D3D12_GRAPHICS_PIPELINE_STATE_DESC*, REFIID, void**); static MkPso o_mkPso;
static HRESULT STDMETHODCALLTYPE dPso(ID3D12Device* d, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* q, REFIID r, void** o) {
    HRESULT h = o_mkPso(d, q, r, o); if (t_in || FAILED(h) || !o || !*o || !q || !g_holoKnown) return h; auto& z = q->DepthStencilState; const bool holo = q->PS.BytecodeLength > 20 && !memcmp((const char*)q->PS.pShaderBytecode + 4, g_holoSum, 16) && q->BlendState.RenderTarget[0].BlendEnable && (!z.DepthEnable || z.DepthWriteMask == D3D12_DEPTH_WRITE_MASK_ZERO);
    HoloPso m = {}; if (holo && !g_holoCode[0].empty() && !g_holoCode[1].empty()) { const bool was = t_in; t_in = true; if ((m.rs = Wider(q->pRootSignature, &m.extra))) { auto w = *q; w.pRootSignature = m.rs; w.VS = { g_holoCode[0].data(), g_holoCode[0].size() }; w.PS = { g_holoCode[1].data(), g_holoCode[1].size() }; w.CachedPSO = {}; HRESULT e = o_mkPso(d, &w, IID_PPV_ARGS(&m.pso)); if (FAILED(e)) { m.pso = nullptr; Log("hologram pipeline failed (%08lx)", e); } } t_in = was; if (m.pso) Log("hologram pipeline ready"); }
    std::lock_guard<std::mutex> l(g_mx); if (m.pso) g_holo[(ID3D12PipelineState*)*o] = m; else g_holo.erase((ID3D12PipelineState*)*o); return h;
}
static void STDMETHODCALLTYPE dCbv(ID3D12Device* d, const D3D12_CONSTANT_BUFFER_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) { if (v && v->SizeInBytes == 1024) { static std::set<UINT64> seen; std::lock_guard<std::mutex> l(g_mx); if (seen.size() < 8 && seen.insert(v->BufferLocation).second) Log("camera block candidate %llx", (unsigned long long)v->BufferLocation); g_bigCbv = v->BufferLocation; } o_mkCbv(d, v, h); }
static void Remember(std::unordered_map<SIZE_T, View>& m, ID3D12Resource* r, DXGI_FORMAT f, SIZE_T h) { std::lock_guard<std::mutex> l(g_mx); if (!r) { m.erase(h); return; } D3D12_RESOURCE_DESC x = r->GetDesc(); m[h] = { r, f != DXGI_FORMAT_UNKNOWN ? f : x.Format, (UINT)x.Width, x.Height, x.SampleDesc.Count, x.SampleDesc.Count > 1 }; }
static void STDMETHODCALLTYPE dRtv(ID3D12Device* d, ID3D12Resource* r, const D3D12_RENDER_TARGET_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) { o_mkRtv(d, r, v, h); if (!t_in) Remember(g_rtv, r, v ? v->Format : DXGI_FORMAT_UNKNOWN, h.ptr); }
static void STDMETHODCALLTYPE dDsv(ID3D12Device* d, ID3D12Resource* r, const D3D12_DEPTH_STENCIL_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) { o_mkDsv(d, r, v, h); if (!t_in) Remember(g_dsv, r, v ? v->Format : DXGI_FORMAT_UNKNOWN, h.ptr); }
static PFN_D3D12_CREATE_DEVICE o_create;
extern "C" __declspec(dllexport) HRESULT WINAPI Water_D3D12CreateDevice(IUnknown* a, D3D_FEATURE_LEVEL f, REFIID r, void** o) {
    if (!o_create) o_create = (PFN_D3D12_CREATE_DEVICE)GetProcAddress(LoadLibraryA("d3d12.dll"), "D3D12CreateDevice"); HRESULT h = o_create(a, f, r, o); if (FAILED(h) || !o || !*o || g_dev) return h; ID3D12Device* d = nullptr; if (FAILED(((IUnknown*)*o)->QueryInterface(IID_PPV_ARGS(&d)))) return h;
    g_dev = d; void** v = *(void***)d; o_mkPso = (MkPso)PatchSlot(v + 10, (void*)dPso); o_mkList = (MkList)PatchSlot(v + 12, (void*)dList); o_mkRs = (MkRs)PatchSlot(v + 16, (void*)dRs); o_mkCbv = (MkCbv)PatchSlot(v + 17, (void*)dCbv); o_mkRtv = (MkRtv)PatchSlot(v + 20, (void*)dRtv); o_mkDsv = (MkDsv)PatchSlot(v + 21, (void*)dDsv);
    ID3D12Device4* d4 = nullptr; if (SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&d4)))) { void** w = *(void***)d4; o_mkList1 = (MkList1)PatchSlot(w + 51, (void*)dList1); d4->Release(); }
    Log("Direct3D 12 device hooked"); d->Release(); return h;                          // the vtable belongs to d3d12.dll and outlives the device
}
extern "C" void* Render_WrapDeviceCreate(void* original) { o_create = (PFN_D3D12_CREATE_DEVICE)original; return (void*)Water_D3D12CreateDevice; }
