// Draws the water in Switchball HD's own frame, right before its HDR scene image goes to the final composite pass.
#include "common.h"
#include <d3d12.h>
#include <unordered_map>
#include <map>
#include <algorithm>
#include <set>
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
typedef ID3D12GraphicsCommandList CL;
struct View { ID3D12Resource* res; DXGI_FORMAT fmt; UINT w, h, samples; bool ms; };
static std::mutex g_mx; static std::unordered_map<SIZE_T, View> g_rtv, g_dsv; static std::unordered_map<void*, int> g_rsB0;  // root signature -> index of its b0 root CBV
static ID3D12Device* g_dev; static D3D12_GPU_VIRTUAL_ADDRESS g_bigCbv; static bool g_broken;
struct Arg { int kind = 0; UINT64 v = 0; std::vector<UINT> c; };          // 1 table, 2 CBV, 3 SRV, 4 UAV, 5 constants
struct State {
    ID3D12RootSignature* rs = nullptr; ID3D12PipelineState* pso = nullptr; std::vector<Arg> args; ID3D12DescriptorHeap* heaps[2] = {}; UINT nHeaps = 0;
    D3D12_PRIMITIVE_TOPOLOGY topo = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED; D3D12_VERTEX_BUFFER_VIEW vb[8] = {}; UINT vbSet = 0; D3D12_INDEX_BUFFER_VIEW ib = {}; bool hasIb = false;
    D3D12_VIEWPORT vp[8] = {}; UINT nVp = 0; D3D12_RECT sc[8] = {}; UINT nSc = 0; float blend[4] = { 1, 1, 1, 1 }; bool hasBlend = false; UINT sref = 0;
    D3D12_CPU_DESCRIPTOR_HANDLE rt[8] = {}; UINT nRt = 0; D3D12_CPU_DESCRIPTOR_HANDLE ds = {}; bool hasDs = false;
    ID3D12Resource* scene = nullptr; D3D12_CPU_DESCRIPTOR_HANDLE sceneRt = {}, sceneDs = {}; UINT draws = 0; D3D12_GPU_VIRTUAL_ADDRESS frame = 0;
};
static std::unordered_map<void*, State> g_state; static thread_local bool t_in; static bool g_reversed; static unsigned g_logged;
static State& St(void* c) { static thread_local void* lc; static thread_local State* ls; if (lc == c) return *ls; std::lock_guard<std::mutex> l(g_mx); lc = c; ls = &g_state[c]; return *ls; }

// ---- drawing
struct Target { ID3D12Resource *field = nullptr, *copy = nullptr, *z[3] = {};          // z: nearest drop, then two for smoothing back and forth
    UINT w = 0, h = 0, samples = 0; DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN, dfmt = DXGI_FORMAT_UNKNOWN; };
static Target g_t; static ID3D12Resource* g_fieldMs; static ID3D12DescriptorHeap *g_srvHeap, *g_rtvHeap; static ID3D12RootSignature* g_rs; static ID3D12PipelineState *g_psoDrop, *g_psoFull, *g_psoSmooth, *g_psoSmooth1;
static ID3D12PipelineState *g_psoGlobe; static ID3D12Resource* g_up[16]; static Drop* g_upPtr[16];      // the second eight hold the glass bowls
static UINT g_upAt; static const UINT MAXD = 16384, GLASS = 65536, SKY = 6144;      // places in each buffer: the sky picture for the fog (water.hlsl has the same number), then room for MAXD drops (first eight) or GLASS corners
 static LARGE_INTEGER g_freq;
extern LARGE_INTEGER g_dropTime;
static bool Fail(const char* w, HRESULT hr) { Log("drawing stopped: %s failed (%08lx)", w, hr); g_broken = true; return false; }
static ID3D12Resource* Tex(UINT w, UINT h, DXGI_FORMAT f, UINT samples, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st) {
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = samples; d.Flags = fl;
    D3D12_CLEAR_VALUE cv = {}; cv.Format = f; if (f == DXGI_FORMAT_R32_FLOAT) cv.Color[0] = 1e6f; ID3D12Resource* r = nullptr; HRESULT hr = g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, fl & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET ? &cv : nullptr, IID_PPV_ARGS(&r)); if (FAILED(hr)) Fail("texture", hr); return r;
}
static DXGI_FORMAT DepthFormat(DXGI_FORMAT f) { switch (f) { case DXGI_FORMAT_R32_TYPELESS: return DXGI_FORMAT_D32_FLOAT; case DXGI_FORMAT_R24G8_TYPELESS: return DXGI_FORMAT_D24_UNORM_S8_UINT; case DXGI_FORMAT_R32G8X24_TYPELESS: return DXGI_FORMAT_D32_FLOAT_S8X24_UINT; case DXGI_FORMAT_R16_TYPELESS: return DXGI_FORMAT_D16_UNORM; default: return f; } }
static bool Prepare(const View& rt, const View& ds) {
    const DXGI_FORMAT FF = DXGI_FORMAT_R16G16B16A16_FLOAT; DXGI_FORMAT df = DepthFormat(ds.fmt); HRESULT hr;
    if (!g_rs) {
        QueryPerformanceFrequency(&g_freq);
        D3D12_DESCRIPTOR_RANGE rg = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 1, 0, 0 }, rz = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 3, 0, 0 }; D3D12_ROOT_PARAMETER p[5] = {};
        p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[1].Constants.ShaderRegister = 1; p[1].Constants.Num32BitValues = 20;
        p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; p[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[3].DescriptorTable.NumDescriptorRanges = 1; p[3].DescriptorTable.pDescriptorRanges = &rg; p[4] = p[3]; p[4].DescriptorTable.pDescriptorRanges = &rz;
        D3D12_STATIC_SAMPLER_DESC s = {}; s.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT; s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; s.MaxLOD = 1; s.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC d = { 5, p, 1, &s, D3D12_ROOT_SIGNATURE_FLAG_NONE }; ID3DBlob *b = nullptr, *e = nullptr;
        auto ser = (PFN_D3D12_SERIALIZE_ROOT_SIGNATURE)GetProcAddress(GetModuleHandleA("d3d12.dll"), "D3D12SerializeRootSignature"); if (!ser || FAILED(hr = ser(&d, D3D_ROOT_SIGNATURE_VERSION_1, &b, &e))) return Fail("root signature", E_FAIL);
        hr = g_dev->CreateRootSignature(0, b->GetBufferPointer(), b->GetBufferSize(), IID_PPV_ARGS(&g_rs)); b->Release(); if (FAILED(hr)) return Fail("root signature", hr);
        D3D12_DESCRIPTOR_HEAP_DESC h = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 160, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 }; if (FAILED(hr = g_dev->CreateDescriptorHeap(&h, IID_PPV_ARGS(&g_srvHeap)))) return Fail("heap", hr);
        h = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 4, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0 }; if (FAILED(hr = g_dev->CreateDescriptorHeap(&h, IID_PPV_ARGS(&g_rtvHeap)))) return Fail("heap", hr);
        for (int i = 0; i < 16; i++) { D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_UPLOAD; D3D12_RESOURCE_DESC r = {}; r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; r.Width = ((i < 8 ? MAXD : GLASS) + SKY) * sizeof(Drop); r.Height = 1; r.DepthOrArraySize = 1; r.MipLevels = 1; r.SampleDesc.Count = 1; r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            if (FAILED(hr = g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_up[i])))) return Fail("upload buffer", hr); D3D12_RANGE none = { 0, 0 }; if (FAILED(hr = g_up[i]->Map(0, &none, (void**)&g_upPtr[i]))) return Fail("map", hr); }
    }
    if (g_t.w == rt.w && g_t.h == rt.h && g_t.samples == rt.samples && g_t.fmt == rt.fmt && g_t.dfmt == df) return true;
    // Old size: the GPU may still use these, so they are let go of but not freed (a handful of times per session at most).
    g_t = Target(); g_t.w = rt.w; g_t.h = rt.h; g_t.samples = rt.samples; g_t.fmt = rt.fmt; g_t.dfmt = df; g_fieldMs = nullptr;
    g_t.field = Tex(rt.w, rt.h, FF, 1, rt.samples > 1 ? D3D12_RESOURCE_FLAG_NONE : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); g_t.copy = Tex(rt.w, rt.h, rt.fmt, 1, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); if (!g_t.field || !g_t.copy) return false;
    if (rt.samples > 1 && !(g_fieldMs = Tex(rt.w, rt.h, FF, rt.samples, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET))) return false;
    for (int i = 0; i < 3; i++) if (!(g_t.z[i] = Tex(rt.w, rt.h, DXGI_FORMAT_R32_FLOAT, i ? 1 : rt.samples, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE))) return false;
    static UINT slot; slot = (slot + 1) % 32; UINT inc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); D3D12_CPU_DESCRIPTOR_HANDLE c = g_srvHeap->GetCPUDescriptorHandleForHeapStart(); c.ptr += (SIZE_T)slot * 5 * inc;
    g_dev->CreateShaderResourceView(g_t.field, nullptr, c); c.ptr += inc; g_dev->CreateShaderResourceView(g_t.copy, nullptr, c); for (auto* z : g_t.z) { c.ptr += inc; g_dev->CreateShaderResourceView(z, nullptr, c); } g_upAt = slot << 8 | (g_upAt & 7);
    g_dev->CreateRenderTargetView(g_fieldMs ? g_fieldMs : g_t.field, nullptr, g_rtvHeap->GetCPUDescriptorHandleForHeapStart());
    { D3D12_CPU_DESCRIPTOR_HANDLE r = g_rtvHeap->GetCPUDescriptorHandleForHeapStart(); for (auto* z : g_t.z) { r.ptr += g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); g_dev->CreateRenderTargetView(z, nullptr, r); } }   // t_in is already set by the caller
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {}; d.pRootSignature = g_rs; d.SampleMask = ~0u; d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.RasterizerState.DepthClipEnable = TRUE; d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.NumRenderTargets = 1; d.SampleDesc.Count = rt.samples;
    auto& bl = d.BlendState.RenderTarget[0]; bl.BlendEnable = TRUE; bl.BlendOp = bl.BlendOpAlpha = D3D12_BLEND_OP_ADD; bl.SrcBlend = bl.DestBlend = bl.SrcBlendAlpha = bl.DestBlendAlpha = D3D12_BLEND_ONE; bl.RenderTargetWriteMask = 15;
    d.VS = { g_vs_drop, sizeof g_vs_drop }; d.PS = { g_ps_drop, sizeof g_ps_drop }; d.NumRenderTargets = 2; d.RTVFormats[0] = DXGI_FORMAT_R32_FLOAT; d.RTVFormats[1] = FF; d.BlendState.IndependentBlendEnable = TRUE; d.BlendState.RenderTarget[1] = bl; bl.BlendOp = bl.BlendOpAlpha = D3D12_BLEND_OP_MIN; d.DSVFormat = df; d.DepthStencilState.DepthEnable = TRUE; d.DepthStencilState.DepthFunc = g_reversed ? D3D12_COMPARISON_FUNC_GREATER_EQUAL : D3D12_COMPARISON_FUNC_LESS_EQUAL;
    g_psoDrop = g_psoFull = g_psoSmooth = g_psoSmooth1 = nullptr; if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoDrop)))) return Fail("drop pipeline", hr);
    d.VS = { g_vs_full, sizeof g_vs_full }; d.PS = { g_ps_smooth, sizeof g_ps_smooth }; d.NumRenderTargets = 1; d.RTVFormats[1] = DXGI_FORMAT_UNKNOWN; d.DSVFormat = DXGI_FORMAT_UNKNOWN; d.DepthStencilState.DepthEnable = FALSE; d.SampleDesc.Count = 1; d.BlendState = {}; bl.RenderTargetWriteMask = 15;
    if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoSmooth)))) return Fail("smoothing pipeline", hr);
    if (rt.samples > 1) { d.PS = { g_ps_smooth_ms, sizeof g_ps_smooth_ms }; if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoSmooth1)))) return Fail("smoothing pipeline", hr); } else g_psoSmooth1 = g_psoSmooth;
    bl.BlendEnable = TRUE; bl.BlendOp = bl.BlendOpAlpha = D3D12_BLEND_OP_ADD; bl.SrcBlendAlpha = bl.DestBlendAlpha = D3D12_BLEND_ONE; d.SampleDesc.Count = rt.samples; d.PS = { g_ps_full, sizeof g_ps_full }; d.RTVFormats[0] = rt.fmt; d.DSVFormat = DXGI_FORMAT_UNKNOWN; d.DepthStencilState.DepthEnable = FALSE; bl.SrcBlend = D3D12_BLEND_SRC_ALPHA; bl.DestBlend = D3D12_BLEND_INV_SRC_ALPHA; bl.RenderTargetWriteMask = 7;
    if (FAILED(hr = g_dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&g_psoFull)))) return Fail("water pipeline", hr);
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
static void Paint(CL* c, State& s) {
    static thread_local std::vector<Drop> d; static thread_local std::vector<Globe> gl; std::string world; double age = 0;
    { std::lock_guard<std::mutex> l(g_dropLock); gl = g_globes; if (!g_set.draw) d.clear(); else d = g_drops; if (d.empty() && gl.empty()) return; world = g_worldName; LARGE_INTEGER n; QueryPerformanceCounter(&n); if (g_freq.QuadPart) age = double(n.QuadPart - g_dropTime.QuadPart) / g_freq.QuadPart; }
    View rt, ds; { std::lock_guard<std::mutex> l(g_mx); auto a = g_rtv.find(s.sceneRt.ptr), b = g_dsv.find(s.sceneDs.ptr); if (a == g_rtv.end() || b == g_dsv.end()) return; rt = a->second; ds = b->second; }
    D3D12_GPU_VIRTUAL_ADDRESS fr = s.frame ? s.frame : g_bigCbv; if (!fr) { if (g_logged < 40) { g_logged = 40; Log("no camera block found; water not drawn"); } return; }
    if (rt.w != ds.w || rt.h != ds.h || rt.samples != ds.samples || !Prepare(rt, ds)) return;
    UINT n = (UINT)std::min<size_t>(d.size(), MAXD), u = ((g_upAt & 7) + 1) & 7, slot = g_upAt >> 8; g_upAt = slot << 8 | u; memcpy(g_upPtr[u] + SKY, d.data(), n * sizeof(Drop));
    static std::string skyIn[8]; if (skyIn[u] != world) { skyIn[u] = world; auto& sky = FogSky(world); for (UINT b : { u, 8 + u }) for (UINT i = 0; i < SKY; i++) g_upPtr[b][i] = sky.size() == SKY * 3 ? Drop{ sky[i * 3], sky[i * 3 + 1], sky[i * 3 + 2], 1 } : Drop{}; }
    static const float look[4][8] = { /* hues of the 2007 cave, ice and lava drop pictures; cloud had none */ { 4.4f, 1.6f, 0.9f, 0.9f, 0.04f, 0.20f, 0.55f, 0.9f }, { 4.2f, 2.8f, 0.5f, 0.9f, 0.02f, 0.27f, 0.85f, 0.9f }, { 5.0f, 1.0f, 0.9f, 0.9f, 0.02f, 0.36f, 0.42f, 0.9f }, { 4.4f, 1.4f, 0.7f, 0.7f, 0.03f, 0.27f, 0.70f, 0.8f } };
    int k = world == "ice" ? 1 : world == "lava" ? 2 : world == "cloud" ? 3 : 0; float con[20] = { g_set.dropSize, (float)std::min(age, 0.0167), (float)rt.w, (float)rt.h }; memcpy(con + 4, look[k], 32); static LARGE_INTEGER t0; LARGE_INTEGER tn; QueryPerformanceCounter(&tn); if (!t0.QuadPart) t0 = tn; con[12] = (float)fmod(double(tn.QuadPart - t0.QuadPart) / g_freq.QuadPart, 1000.0); con[15] = g_set.ripple; con[16] = g_set.clear; con[17] = k ? 1.f : 0.f; con[18] = g_set.real; con[19] = (float)n;          // the 2007 cave water had hardly any colour: its drops did not pile up
   
    UINT inc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); D3D12_GPU_DESCRIPTOR_HANDLE tab = g_srvHeap->GetGPUDescriptorHandleForHeapStart(); tab.ptr += (UINT64)slot * 5 * inc; auto zTab = [&](int i) { D3D12_GPU_DESCRIPTOR_HANDLE h = tab; h.ptr += (UINT64)(2 + i) * inc; return h; };
    const auto RT = D3D12_RESOURCE_STATE_RENDER_TARGET, SR = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; ID3D12Resource* scene = rt.res;
    auto copyScene = [&] { if (rt.samples > 1) { Bar(c, scene, RT, D3D12_RESOURCE_STATE_RESOLVE_SOURCE); Bar(c, g_t.copy, SR, D3D12_RESOURCE_STATE_RESOLVE_DEST); c->ResolveSubresource(g_t.copy, 0, scene, 0, rt.fmt); Bar(c, scene, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, RT); Bar(c, g_t.copy, D3D12_RESOURCE_STATE_RESOLVE_DEST, SR); }
    else { Bar(c, scene, RT, D3D12_RESOURCE_STATE_COPY_SOURCE); Bar(c, g_t.copy, SR, D3D12_RESOURCE_STATE_COPY_DEST); D3D12_TEXTURE_COPY_LOCATION a = {}, b = {}; a.pResource = g_t.copy; b.pResource = scene; a.Type = b.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; c->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr); Bar(c, scene, D3D12_RESOURCE_STATE_COPY_SOURCE, RT); Bar(c, g_t.copy, D3D12_RESOURCE_STATE_COPY_DEST, SR); } };
    D3D12_VIEWPORT vp = { 0, 0, (float)rt.w, (float)rt.h, 0, 1 }; D3D12_RECT sc = { 0, 0, (LONG)rt.w, (LONG)rt.h }; D3D12_CPU_DESCRIPTOR_HANDLE fh = g_rtvHeap->GetCPUDescriptorHandleForHeapStart(); const float zero[4] = {};
    c->SetDescriptorHeaps(1, &g_srvHeap); c->SetGraphicsRootSignature(g_rs); c->SetGraphicsRootConstantBufferView(0, fr); c->SetGraphicsRoot32BitConstants(1, 20, con, 0); c->SetGraphicsRootShaderResourceView(2, g_up[u]->GetGPUVirtualAddress()); c->SetGraphicsRootDescriptorTable(3, tab); c->SetGraphicsRootDescriptorTable(4, zTab(2)); c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &sc);
    if (n) { copyScene(); if (!g_fieldMs) Bar(c, g_t.field, SR, RT);
    D3D12_CPU_DESCRIPTOR_HANDLE zh[3]; for (int i = 0; i < 3; i++) { zh[i] = fh; zh[i].ptr += (SIZE_T)(i + 1) * g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); } const float far1[4] = { 1e6f, 0, 0, 0 }; Bar(c, g_t.z[0], SR, RT);
    c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); D3D12_CPU_DESCRIPTOR_HANDLE two[2] = { zh[0], fh }; c->OMSetRenderTargets(2, two, FALSE, &s.sceneDs); c->ClearRenderTargetView(fh, zero, 0, nullptr); c->ClearRenderTargetView(zh[0], far1, 0, nullptr); c->SetPipelineState(g_psoDrop); c->DrawInstanced(4, g_set.real > 0 && g_set.spray > 0 ? n * 4 : n, 0, 0);
    if (g_fieldMs) { Bar(c, g_fieldMs, RT, D3D12_RESOURCE_STATE_RESOLVE_SOURCE); Bar(c, g_t.field, SR, D3D12_RESOURCE_STATE_RESOLVE_DEST); c->ResolveSubresource(g_t.field, 0, g_fieldMs, 0, DXGI_FORMAT_R16G16B16A16_FLOAT); Bar(c, g_t.field, D3D12_RESOURCE_STATE_RESOLVE_DEST, SR); Bar(c, g_fieldMs, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, RT); } else Bar(c, g_t.field, RT, SR);
    Bar(c, g_t.z[0], RT, SR); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (int i = 0; i < 4; i++) {                 // across, down, then both again at full detail
        int to = i & 1 ? 2 : 1, from = i ? 3 - to : 0; const float k = i > 1 ? 2.f : 1.f, way[2] = { i & 1 ? 0.f : k, i & 1 ? k : 0.f }; Bar(c, g_t.z[to], SR, RT); c->OMSetRenderTargets(1, &zh[to], FALSE, nullptr); c->ClearRenderTargetView(zh[to], far1, 0, nullptr);
        c->SetPipelineState(i ? g_psoSmooth : g_psoSmooth1); c->SetGraphicsRootDescriptorTable(4, zTab(from)); c->SetGraphicsRoot32BitConstants(1, 2, way, 13); c->DrawInstanced(3, 1, 0, 0); Bar(c, g_t.z[to], RT, SR);
    }
    c->SetGraphicsRootDescriptorTable(4, zTab(2)); c->OMSetRenderTargets(1, &s.sceneRt, FALSE, nullptr); c->SetPipelineState(g_psoFull); c->DrawInstanced(3, 1, 0, 0);
    }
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
    Restore(c, s);
}

// ---- command list hooks: remember what the game set, so it can be put back
static std::set<void**> g_vtCl; static std::mutex g_vtLock;
static void* o_[128];
static HRESULT STDMETHODCALLTYPE cReset(CL* c, ID3D12CommandAllocator* a, ID3D12PipelineState* p) { if (!t_in) { State& s = St(c); s = State(); s.pso = p; } return ((HRESULT(STDMETHODCALLTYPE*)(CL*, ID3D12CommandAllocator*, ID3D12PipelineState*))o_[10])(c, a, p); }
typedef void (STDMETHODCALLTYPE* DrawF)(CL*, UINT, UINT, UINT, UINT); typedef void (STDMETHODCALLTYPE* DrawIF)(CL*, UINT, UINT, UINT, INT, UINT); typedef void (STDMETHODCALLTYPE* ExecF)(CL*, ID3D12CommandSignature*, UINT, ID3D12Resource*, UINT64, ID3D12Resource*, UINT64);
static void Count(CL* c) { if (t_in) return; State& s = St(c); if (!s.scene || !s.hasDs || !s.nRt || s.rt[0].ptr != s.sceneRt.ptr) return; s.draws++; if (s.rs) { std::lock_guard<std::mutex> l(g_mx); auto i = g_rsB0.find(s.rs); if (i != g_rsB0.end() && i->second >= 0 && (size_t)i->second < s.args.size() && s.args[i->second].kind == 2) s.frame = s.args[i->second].v; } }
static void STDMETHODCALLTYPE cDraw(CL* c, UINT a, UINT b, UINT d, UINT e) { Count(c); ((DrawF)o_[12])(c, a, b, d, e); }
static void STDMETHODCALLTYPE cDrawI(CL* c, UINT a, UINT b, UINT d, INT e, UINT f) { Count(c); ((DrawIF)o_[13])(c, a, b, d, e, f); }
static void STDMETHODCALLTYPE cExec(CL* c, ID3D12CommandSignature* a, UINT n, ID3D12Resource* b, UINT64 o, ID3D12Resource* q, UINT64 qo) { Count(c); ((ExecF)o_[59])(c, a, n, b, o, q, qo); }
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
        t_in = true; Paint(c, s); t_in = false; s.draws = 0; break; } }
    ((BarF)o_[26])(c, n, b);
}
static void STDMETHODCALLTYPE cClearD(CL* c, D3D12_CPU_DESCRIPTOR_HANDLE h, D3D12_CLEAR_FLAGS f, FLOAT d, UINT8 st, UINT n, const D3D12_RECT* r) { if (!t_in && f & D3D12_CLEAR_FLAG_DEPTH && St(c).sceneDs.ptr == h.ptr) g_reversed = d < 0.5f; ((ClrF)o_[47])(c, h, f, d, st, n, r); }
static void PatchList(IUnknown* u) {
    CL* c = nullptr; if (!u || FAILED(u->QueryInterface(IID_PPV_ARGS(&c)))) return; std::lock_guard<std::mutex> l(g_vtLock); void** v = *(void***)c;
    if (c->GetType() == D3D12_COMMAND_LIST_TYPE_DIRECT && !g_vtCl.count(v)) {
        if (!g_vtCl.empty()) { if (o_[12] != v[12] && v[12] != (void*)cDraw) Log("a second kind of command list appeared; it is left alone"); c->Release(); return; }
        g_vtCl.insert(v); struct { int n; void* f; } h[] = { { 10, (void*)cReset }, { 12, (void*)cDraw }, { 13, (void*)cDrawI }, { 20, (void*)cTopo }, { 21, (void*)cVp }, { 22, (void*)cSc }, { 23, (void*)cBf }, { 24, (void*)cSr }, { 25, (void*)cPso }, { 26, (void*)cBar }, { 28, (void*)cHeap }, { 30, (void*)cRs }, { 32, (void*)cTab }, { 34, (void*)cC1 }, { 36, (void*)cCn }, { 38, (void*)cCbv }, { 40, (void*)cSrv }, { 42, (void*)cUav }, { 43, (void*)cIb }, { 44, (void*)cVb }, { 46, (void*)cRt }, { 47, (void*)cClearD }, { 59, (void*)cExec } };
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
static HRESULT STDMETHODCALLTYPE dRs(ID3D12Device* d, UINT n, const void* b, SIZE_T len, REFIID r, void** o) {
    HRESULT h = o_mkRs(d, n, b, len, r, o); if (FAILED(h) || !o) return h; int at = -1; auto mk = (PFN_D3D12_CREATE_VERSIONED_ROOT_SIGNATURE_DESERIALIZER)GetProcAddress(GetModuleHandleA("d3d12.dll"), "D3D12CreateVersionedRootSignatureDeserializer"); ID3D12VersionedRootSignatureDeserializer* z = nullptr; const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* q = nullptr;
    if (mk && SUCCEEDED(mk(b, len, IID_PPV_ARGS(&z)))) { if (SUCCEEDED(z->GetRootSignatureDescAtVersion(D3D_ROOT_SIGNATURE_VERSION_1_1, &q))) for (UINT i = 0; i < q->Desc_1_1.NumParameters; i++) { auto& p = q->Desc_1_1.pParameters[i]; if (p.ParameterType == D3D12_ROOT_PARAMETER_TYPE_CBV && p.Descriptor.ShaderRegister == 0 && p.Descriptor.RegisterSpace == 0) at = (int)i; } z->Release(); }
    std::lock_guard<std::mutex> l(g_mx); g_rsB0[*o] = at; return h;
}
static void STDMETHODCALLTYPE dCbv(ID3D12Device* d, const D3D12_CONSTANT_BUFFER_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) { if (v && v->SizeInBytes == 1024) { static std::set<UINT64> seen; std::lock_guard<std::mutex> l(g_mx); if (seen.size() < 8 && seen.insert(v->BufferLocation).second) Log("camera block candidate %llx", (unsigned long long)v->BufferLocation); g_bigCbv = v->BufferLocation; } o_mkCbv(d, v, h); }
static void Remember(std::unordered_map<SIZE_T, View>& m, ID3D12Resource* r, DXGI_FORMAT f, SIZE_T h) { std::lock_guard<std::mutex> l(g_mx); if (!r) { m.erase(h); return; } D3D12_RESOURCE_DESC x = r->GetDesc(); m[h] = { r, f != DXGI_FORMAT_UNKNOWN ? f : x.Format, (UINT)x.Width, x.Height, x.SampleDesc.Count, x.SampleDesc.Count > 1 }; }
static void STDMETHODCALLTYPE dRtv(ID3D12Device* d, ID3D12Resource* r, const D3D12_RENDER_TARGET_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) { o_mkRtv(d, r, v, h); if (!t_in) Remember(g_rtv, r, v ? v->Format : DXGI_FORMAT_UNKNOWN, h.ptr); }
static void STDMETHODCALLTYPE dDsv(ID3D12Device* d, ID3D12Resource* r, const D3D12_DEPTH_STENCIL_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) { o_mkDsv(d, r, v, h); if (!t_in) Remember(g_dsv, r, v ? v->Format : DXGI_FORMAT_UNKNOWN, h.ptr); }
static PFN_D3D12_CREATE_DEVICE o_create;
extern "C" __declspec(dllexport) HRESULT WINAPI Water_D3D12CreateDevice(IUnknown* a, D3D_FEATURE_LEVEL f, REFIID r, void** o) {
    if (!o_create) o_create = (PFN_D3D12_CREATE_DEVICE)GetProcAddress(LoadLibraryA("d3d12.dll"), "D3D12CreateDevice"); HRESULT h = o_create(a, f, r, o); if (FAILED(h) || !o || !*o || g_dev) return h; ID3D12Device* d = nullptr; if (FAILED(((IUnknown*)*o)->QueryInterface(IID_PPV_ARGS(&d)))) return h;
    g_dev = d; void** v = *(void***)d; o_mkList = (MkList)PatchSlot(v + 12, (void*)dList); o_mkRs = (MkRs)PatchSlot(v + 16, (void*)dRs); o_mkCbv = (MkCbv)PatchSlot(v + 17, (void*)dCbv); o_mkRtv = (MkRtv)PatchSlot(v + 20, (void*)dRtv); o_mkDsv = (MkDsv)PatchSlot(v + 21, (void*)dDsv);
    ID3D12Device4* d4 = nullptr; if (SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&d4)))) { void** w = *(void***)d4; o_mkList1 = (MkList1)PatchSlot(w + 51, (void*)dList1); d4->Release(); }
    Log("Direct3D 12 device hooked"); d->Release(); return h;                          // the vtable belongs to d3d12.dll and outlives the device
}
extern "C" void* Render_WrapDeviceCreate(void* original) { o_create = (PFN_D3D12_CREATE_DEVICE)original; return (void*)Water_D3D12CreateDevice; }
