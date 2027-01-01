// globetest <switchball.exe> <tank.aem> <d_refl.dds> <back.raw w h float rgb> <eye xyz> <at xyz> <fov> <out prefix> : draws the water
// cannon's globe with HD's own glass shaders, as they are and as changed by the mod, on the software renderer.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <DirectXMath.h>
#include <cstdio>
#include <string>
#include <vector>
using namespace DirectX;
static std::string All(const char* p) { FILE* f = fopen(p, "rb"); if (!f) { printf("BAD cannot open %s\n", p); exit(1); } std::string s; char b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); return s; }
static ID3D11Device* dev; static ID3D11DeviceContext* ctx; static int bad;
static void Hr(HRESULT h, const char* w) { if (FAILED(h)) { printf("BAD %s %08lx\n", w, h); exit(1); } }
static void Swap(std::string& s, const char* a, const char* b) { size_t k = s.find(a); if (k == std::string::npos) { printf("BAD no %s\n", a); exit(1); } s.replace(k, strlen(a), b); }
struct Stage { ID3DBlob* code; std::vector<std::vector<char>> cb; ID3D11ShaderReflection* ref; };
static Stage Build(const std::string& s, const char* e, const char* t) {
    Stage r; ID3DBlob* er = 0; HRESULT h = D3DCompile(s.data(), s.size(), e, 0, 0, e, t, 0, 0, &r.code, &er); if (FAILED(h)) { printf("BAD compile %s\n%s\n", e, er ? (char*)er->GetBufferPointer() : ""); exit(1); }
    Hr(D3DReflect(r.code->GetBufferPointer(), r.code->GetBufferSize(), IID_ID3D11ShaderReflection, (void**)&r.ref), "reflect"); r.cb.resize(3); return r;
}
static void Val(Stage& s, const char* name, const void* p, size_t n) {
    for (UINT i = 0; i < 3; i++) { auto* c = s.ref->GetConstantBufferByIndex(i); D3D11_SHADER_BUFFER_DESC d; if (FAILED(c->GetDesc(&d)) || d.Type != D3D_CT_CBUFFER) continue; D3D11_SHADER_INPUT_BIND_DESC b; if (FAILED(s.ref->GetResourceBindingDescByName(d.Name, &b))) continue;
        auto& m = s.cb[b.BindPoint]; if (m.size() < d.Size) m.resize(d.Size); auto* v = c->GetVariableByName(name); D3D11_SHADER_VARIABLE_DESC q; if (v && SUCCEEDED(v->GetDesc(&q))) memcpy(&m[q.StartOffset], p, n < q.Size ? n : q.Size); }
}
static void Bind(Stage& s, bool vs) { for (UINT i = 0; i < 3; i++) if (!s.cb[i].empty()) { D3D11_BUFFER_DESC d = { (UINT)(s.cb[i].size() + 15) / 16 * 16, D3D11_USAGE_IMMUTABLE, D3D11_BIND_CONSTANT_BUFFER }; s.cb[i].resize(d.ByteWidth); D3D11_SUBRESOURCE_DATA q = { s.cb[i].data() }; ID3D11Buffer* b; Hr(dev->CreateBuffer(&d, &q, &b), "constants"); if (vs) ctx->VSSetConstantBuffers(i, 1, &b); else ctx->PSSetConstantBuffers(i, 1, &b); } }
int main(int c, char** a) {
    if (c < 15) { printf("arguments\n"); return 1; } std::string exe = All(a[1]), aem = All(a[2]), dds = All(a[3]), back = All(a[4]); int W = ((int*)back.data())[0], H = ((int*)back.data())[1]; auto F = [&](int i) { return (float)atof(a[i]); };
    XMFLOAT4 eye(F(5), F(6), F(7), 1); XMVECTOR at = XMVectorSet(F(8), F(9), F(10), 1); float fov = F(11) / 57.29578f; const char* out = a[12]; float sunx = F(13); const char* world = a[14]; (void)sunx; (void)world;
    Hr(D3D11CreateDevice(0, D3D_DRIVER_TYPE_WARP, 0, 0, 0, 0, D3D11_SDK_VERSION, &dev, 0, &ctx), "device");
    HMODULE L = LoadLibraryA("PhysXLoader64.dll"); auto edit = (int (*)(const char*, char*, int))GetProcAddress(L, "Water_TestGlobe"); if (!edit) { printf("BAD no Water_TestGlobe\n"); return 1; }
    std::string src[2][2]; { size_t k = exe.find("// glass_pre."); size_t s = exe.rfind('\0', k) + 1; src[0][0] = exe.c_str() + s; k = exe.find("Matches glass_post.fx"); s = exe.rfind('\0', k) + 1; src[0][1] = exe.c_str() + s; }
    for (int i = 0; i < 2; i++) { std::vector<char> b(40000); if (!edit(src[0][i].c_str(), b.data(), 40000)) { printf("BAD shader %d not changed\n", i); return 1; } src[1][i] = b.data(); printf("ok  shader %d changed\n", i); }
    // the two shaders exactly as the game would compile them
    for (int i = 0; i < 2; i++) for (auto& e : { std::make_pair("vs_main", i ? "vs_5_1" : "vs_5_0"), std::make_pair("ps_main", i ? "ps_5_1" : "ps_5_0") }) { ID3DBlob *b = 0, *er = 0; bool ok = SUCCEEDED(D3DCompile(src[1][i].data(), src[1][i].size(), 0, 0, 0, e.first, e.second, i ? D3DCOMPILE_ENABLE_UNBOUNDED_DESCRIPTOR_TABLES : 0, 0, &b, &er)); printf("%s %s %s compiles as the game does it\n%s", ok ? "ok " : "BAD", i ? "glass_post" : "glass_pre", e.second, ok ? "" : (char*)er->GetBufferPointer()); bad += !ok; }
    auto hook = (void (*)(void**))GetProcAddress(L, "Water_TestGlobeSlot"); typedef FARPROC (WINAPI *Gp)(HMODULE, LPCSTR); void* real = (void*)((Gp)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetProcAddress"))(GetModuleHandleA("D3DCOMPILER_47.dll"), "D3DCompile"); void* named = (void*)GetProcAddress(GetModuleHandleA("D3DCOMPILER_47.dll"), "D3DCompile"); auto same = [&](void* fn, const char* name, int i, const char* e, const char* t) { ID3DBlob *b = 0, *d = 0, *er = 0; UINT f = i ? D3DCOMPILE_ENABLE_UNBOUNDED_DESCRIPTOR_TABLES : 0; const std::string& s = src[0][i];
        HRESULT r = ((decltype(&D3DCompile))fn)(s.data(), s.size(), name, 0, 0, e, t, f, 0, &b, &er), q = ((decltype(&D3DCompile))real)(s.data(), s.size(), name, 0, 0, e, t, f, 0, &d, 0); if (FAILED(r) || FAILED(q)) return -1; return (int)(b->GetBufferSize() == d->GetBufferSize() && !memcmp(b->GetBufferPointer(), d->GetBufferPointer(), b->GetBufferSize())); };
    auto say = [&](bool ok, const char* w) { printf("%s %s\n", ok ? "ok " : "BAD", w); bad += !ok; };
    for (int off = 0; off < 2; off++) { FILE* f = fopen("physx_water/settings.ini", "w"); if (!f) { say(false, "settings.ini"); break; } if (off) fputs("globe = 0\n", f); fclose(f); void* slot = real; hook(&slot);
        if (off) { say(slot == real, "globe = 0: the game's shader import is left alone"); continue; }
        say(slot != real, "shader import taken over"); say(named != real && same(named, "glass_post", 1, "ps_main", "ps_5_1") == 0 && same(named, "glass_post", 1, "vs_main", "vs_5_1") == 0, "a compiler fetched by name, which is how the game compiles glass_post, changes it too"); say(same(named, "water", 0, "ps_main", "ps_5_0") == 1, "and leaves other shaders alone"); say(same((void*)D3DCompile, "glass_post", 1, "ps_main", "ps_5_1") == 0, "this program's own import was taken over when the DLL loaded, as the game's will be"); for (int i = 0; i < 2; i++) for (int k = 0; k < 2; k++) say(same(slot, i ? "glass_post" : "glass_pre", i, k ? "ps_main" : "vs_main", k ? (i ? "ps_5_1" : "ps_5_0") : (i ? "vs_5_1" : "vs_5_0")) == 0, "glass shader comes out changed"); say(same(slot, "water", 0, "ps_main", "ps_5_0") == 1, "any other shader comes out as it was"); }
    for (int m = 0; m < 2; m++) { Swap(src[m][1], "TextureCube  g_texcube[] : register(t0, space2);", "TextureCube g_cube : register(t0);"); for (size_t k; (k = src[m][1].find("g_texcube[")) != std::string::npos;) { size_t z = src[m][1].find(']', k); src[m][1].replace(k, z - k + 1, "g_cube"); } Swap(src[m][1], "get_shadow_factor(i.shadow);", "1.0;"); }
    const UINT* h = (const UINT*)(aem.data() + 0x34); ID3D11Buffer *vb, *ib; { D3D11_BUFFER_DESC d = { h[0] * 64, D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER }; D3D11_SUBRESOURCE_DATA q = { aem.data() + h[2] }; Hr(dev->CreateBuffer(&d, &q, &vb), "vb"); d = { h[4], D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER }; q = { aem.data() + h[5] }; Hr(dev->CreateBuffer(&d, &q, &ib), "ib"); }
    ID3D11ShaderResourceView* cube; { D3D11_TEXTURE2D_DESC d = { 256, 256, 9, 6, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_TEXTURECUBE }; if (*(UINT*)(dds.data() + 92) == 0xff) d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; std::vector<D3D11_SUBRESOURCE_DATA> q; const char* p = dds.data() + 128; for (int f = 0; f < 6; f++) for (int m = 0; m < 9; m++) { int w = 256 >> m; q.push_back({ p, (UINT)w * 4, 0 }); p += w * w * 4; } ID3D11Texture2D* t; Hr(dev->CreateTexture2D(&d, q.data(), &t), "cube"); Hr(dev->CreateShaderResourceView(t, 0, &cube), "cube view"); }
    XMFLOAT3 shift(0, 0, 0); if (getenv("AWAY")) sscanf(getenv("AWAY"), "%f %f %f", &shift.x, &shift.y, &shift.z);
    for (int m = 0; m < 2; m++) {
        D3D11_TEXTURE2D_DESC d = { (UINT)W, (UINT)H, 1, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET }; D3D11_SUBRESOURCE_DATA q = { back.data() + 8, (UINT)W * 16 }; ID3D11Texture2D *t, *r; Hr(dev->CreateTexture2D(&d, &q, &t), "target"); ID3D11RenderTargetView* rv; Hr(dev->CreateRenderTargetView(t, 0, &rv), "rtv"); ctx->OMSetRenderTargets(1, &rv, 0);
        D3D11_VIEWPORT vp = { 0, 0, (float)W, (float)H, 0, 1 }; ctx->RSSetViewports(1, &vp); D3D11_RASTERIZER_DESC rd = { D3D11_FILL_SOLID, D3D11_CULL_NONE }; rd.DepthClipEnable = TRUE; ID3D11RasterizerState* rs; dev->CreateRasterizerState(&rd, &rs); ctx->RSSetState(rs);
        XMMATRIX V = XMMatrixLookAtLH(XMLoadFloat4(&eye), at, XMVectorSet(0, 1, 0, 0)), P = XMMatrixPerspectiveFovLH(fov, (float)W / H, 0.1f, 500), VP = V * P, M = XMMatrixRotationY(XM_PIDIV2) * XMMatrixTranslation(50.5275f + shift.x, 11.4265f + shift.y, 17.5874f + shift.z); XMFLOAT4X4 fv, fp, fvp, fm; XMStoreFloat4x4(&fv, V); XMStoreFloat4x4(&fp, P); XMStoreFloat4x4(&fvp, VP); XMStoreFloat4x4(&fm, M);
        XMFLOAT4 sun(-.55f, -.66f, -.52f, 0), spec(1.1f, .71f, 2.32f, 1), g0(.9f, .95f, 1, 1), g1(.7f, .85f, 1, 1), one(1, 1, 1, 1);
        for (int i = 0; i < 2; i++) {
            Stage vs = Build(src[m][i], "vs_main", "vs_5_0"), ps = Build(src[m][i], "ps_main", "ps_5_0"); for (Stage* s : { &vs, &ps }) { Val(*s, "view_mtx", &fv, 64); Val(*s, "proj_mtx", &fp, 64); Val(*s, "vp_mtx", &fvp, 64); Val(*s, "world_mtx", &fm, 64); Val(*s, "sun_dir", &sun, 16); Val(*s, "sun_spec_color", &spec, 16); Val(*s, "eye_pos", &eye, 16); Val(*s, "glass_color_start", &g0, 16); Val(*s, "glass_color_end", &g1, 16); Val(*s, "sky_tint", &one, 16); }
            Bind(vs, true); Bind(ps, false); ID3D11VertexShader* v; ID3D11PixelShader* p; Hr(dev->CreateVertexShader(vs.code->GetBufferPointer(), vs.code->GetBufferSize(), 0, &v), "vs"); Hr(dev->CreatePixelShader(ps.code->GetBufferPointer(), ps.code->GetBufferSize(), 0, &p), "ps");
            D3D11_INPUT_ELEMENT_DESC el[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0 }, { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24 } }; ID3D11InputLayout* il; Hr(dev->CreateInputLayout(el, 2, vs.code->GetBufferPointer(), vs.code->GetBufferSize(), &il), "layout");
            ctx->IASetInputLayout(il); UINT st = 64, of = 0; ctx->IASetVertexBuffers(0, 1, &vb, &st, &of); ctx->IASetIndexBuffer(ib, DXGI_FORMAT_R16_UINT, 0); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx->VSSetShader(v, 0, 0); ctx->PSSetShader(p, 0, 0); ctx->PSSetShaderResources(0, 1, &cube);
            D3D11_SAMPLER_DESC sd = { D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP }; sd.MaxLOD = 20; ID3D11SamplerState* sm; dev->CreateSamplerState(&sd, &sm); ctx->PSSetSamplers(0, 1, &sm); ctx->PSSetSamplers(2, 1, &sm);
            D3D11_BLEND_DESC bd = {}; auto& b = bd.RenderTarget[0]; b.BlendEnable = TRUE; b.SrcBlend = i ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO; b.DestBlend = i ? D3D11_BLEND_ONE : D3D11_BLEND_SRC_COLOR; b.BlendOp = b.BlendOpAlpha = D3D11_BLEND_OP_ADD; b.SrcBlendAlpha = D3D11_BLEND_ONE; b.DestBlendAlpha = D3D11_BLEND_ZERO; b.RenderTargetWriteMask = 15; ID3D11BlendState* bs; dev->CreateBlendState(&bd, &bs); ctx->OMSetBlendState(bs, 0, ~0u);
            ctx->DrawIndexed(204 * 3, 104 * 3, 0);      // the glass part
        }
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; Hr(dev->CreateTexture2D(&d, 0, &r), "copy"); ctx->CopyResource(r, t); D3D11_MAPPED_SUBRESOURCE mp; Hr(ctx->Map(r, 0, D3D11_MAP_READ, 0, &mp), "map"); std::string on = std::string(out) + (m ? "_mod.raw" : "_hd.raw"); FILE* f = fopen(on.c_str(), "wb"); for (int y = 0; y < H; y++) fwrite((char*)mp.pData + y * mp.RowPitch, 16, W, f); fclose(f);
    }
    printf("%d bad\n", bad); return bad;
}
