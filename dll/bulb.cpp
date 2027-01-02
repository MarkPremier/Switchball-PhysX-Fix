// The water cannon's glass bowl, the dome on every water tank, and the glass tubes. HD draws all glass as a faint tint plus a pale edge and a sun glint on every skin, so the bowl shows as two thin rings.
// In 2007 only the nearest skin was drawn: it bent the picture behind it and turned it a deep blue. HD's glass shaders cannot see what is behind, so the
// bowl is drawn with the water instead (render.cpp, ps_globe). Here HD's own version is taken out, and only at the places where the PhysX levels have a
// water cannon, a water tank or a tube: HD keeps its shaders as text in the EXE and compiles them at start, so the text gets a test for that.
#include "common.h"
#include <fstream>
#include <sstream>
#include <map>
#include <cmath>
#include <cstring>
#include <string_view>
char g_holoSum[16]; bool g_holoKnown; std::string g_holoCode[2];      // the last: vertex and pixel shader of the version that knows where the water is
typedef HRESULT (WINAPI *CompileF)(const void*, SIZE_T, const char*, const void*, void*, const char*, const char*, UINT, UINT, void**, void**); static CompileF o_compile[2];
static std::string g_spots; static bool g_angular;      // globe = 2: the models' own triangles instead of rounder ones
 static GlobeShape g_shape[5];
static bool Put(std::string& s, const char* at, const std::string& what, bool after) { size_t k = s.find(at); if (k == std::string::npos || s.find(at, k + 1) != std::string::npos) return false; s.insert(after ? k + strlen(at) : k, what); return true; }
bool GlobeShader(std::string& s) {      // false leaves the text as it was
    if (g_spots.empty()) return false; std::string t = s; bool post = t.find("get_shadow_factor") != std::string::npos;
    bool ok = Put(t, "struct VSOut {", "// 1 for the glass of a PhysX level's water cannon or tank\nfloat globe_here(float3 p) { float r = 0;" + g_spots + " return r; }\n", false)
        && Put(t, post ? "float4 shadow : TEXCOORD1;" : "float fog_d : TEXCOORD1;", " nointerpolation float globe : TEXCOORD2;", true) && Put(t, "VSOut o;", "\n    o.globe = globe_here(mul(float4(0, 0, 0, 1), world_mtx).xyz);", true)
        && Put(t, "float4 ps_main(VSOut i) : SV_TARGET {", post ? "\n    if (i.globe > 0.5) return float4(0, 0, 0, 0);" : "\n    if (i.globe > 0.5) return float4(1, 1, 1, 1);", true);
    if (ok) s = t; return ok;
}
// HD's shader for the see-through balls over a transformer, made to draw only the part that is asked for: 0 behind the water, 1 behind a cannon's bowl or a tank's dome, 2 in front of both.
static bool HoloShader(std::string& s) {
    std::string t = s; bool ok = Put(t, "struct VSOut {", "StructuredBuffer<float> water_z : register(t0, space77);\ncbuffer water_k : register(b0, space77) { uint water_row, water_part, water_any, water_bowls; float4 water_bowl[4]; };\n"
        "uint water_side(float2 at, float deep, float3 place) {\n    if (water_any && deep > water_z[uint(at.y) * water_row + uint(at.x)]) return 0;\n    float3 d = place - eye_pos.xyz; float far = length(d); d /= far;\n"
        "    for (uint k = 0; k < water_bowls; k++) { float3 m = water_bowl[k].xyz - eye_pos.xyz; float t = dot(m, d); if (t > 0 && t < far && dot(m, m) - t * t < water_bowl[k].w * water_bowl[k].w) return 1; }\n    return 2;\n}\n", false)
        && Put(t, "nointerpolation uint texidx : INSTTEXIDX;", " float3 place : WATERAT; float deep : WATERZ;", true) && Put(t, "return o;", "o.place = wp.xyz; o.deep = o.pos.w; ", false)
        && Put(t, "float4 ps_main(VSOut i) : SV_TARGET {", "\n    if (water_side(i.pos.xy, i.deep, i.place) != water_part) discard;", true);
    if (ok) s = t; return ok;
}
template <int N> static HRESULT WINAPI H_Compile(const void* src, SIZE_T n, const char* name, const void* defs, void* inc, const char* entry, const char* target, UINT f1, UINT f2, void** code, void** err) {
    if (src && name && (!strcmp(name, "glass_pre") || !strcmp(name, "glass_post"))) {
        std::string s((const char*)src, n); size_t z = s.find('\0'); if (z != std::string::npos) s.resize(z);
        if (!GlobeShader(s)) Log("bowl: %s is not the text this was made for, left alone", name);
        else if (SUCCEEDED(o_compile[N](s.data(), s.size(), name, defs, inc, entry, target, f1, f2, code, nullptr))) { Log("bowl: %s %s ready", name, entry); return S_OK; }
        else Log("bowl: %s %s did not compile, HD's own is used", name, entry);
    }
    HRESULT h = o_compile[N](src, n, name, defs, inc, entry, target, f1, f2, code, err);
    // The see-through balls over a transformer: render.cpp draws them after the water, and knows them by the checksum in the compiled shader.
    if (SUCCEEDED(h) && code && *code && src && target && std::string_view((const char*)src, n).find("return faded * 0.3;") != std::string_view::npos) {
        const bool pixel = !strncmp(target, "ps_", 3); std::string t((const char*)src, n); size_t z = t.find('\0'); if (z != std::string::npos) t.resize(z); void* mine = nullptr;
        if (HoloShader(t) && SUCCEEDED(o_compile[N](t.data(), t.size(), name, defs, inc, entry, target, f1, f2, &mine, nullptr)) && mine) { void** w = *(void***)mine; const char* q = (const char*)((void* (STDMETHODCALLTYPE*)(void*))w[3])(mine); g_holoCode[pixel].assign(q, ((SIZE_T (STDMETHODCALLTYPE*)(void*))w[4])(mine)); ((ULONG (STDMETHODCALLTYPE*)(void*))w[2])(mine); }
        else Log("hologram: %s is not the text this was made for, it is drawn as HD does", entry ? entry : "?");
        if (!pixel) return h;
        void** v = *(void***)*code; const char* p = (const char*)((void* (STDMETHODCALLTYPE*)(void*))v[3])(*code); if (p && ((SIZE_T (STDMETHODCALLTYPE*)(void*))v[4])(*code) > 20 && !memcmp(p, "DXBC", 4)) { memcpy(g_holoSum, p + 4, 16); g_holoKnown = true; Log("hologram shader found"); } }
    return h;
}
// HD's own model of the tank. Its outer skin has only 120 triangles, so the outline dips 3.8% inside a circle; each is cut in four twice and pushed out to a true sphere (0.4%).
static const float C[3] = { 0.0019f, 0.3538f, -0.0007f };      // the middle of the bowl, in the tank's own axes
static void Round(const float* a, const float* b, const float* c, int cuts) {
    float q[6][3]; for (int i = 0; i < 3; i++) { q[0][i] = a[i]; q[1][i] = b[i]; q[2][i] = c[i]; } for (int k = 0; k < 3; k++) { float* p = q[k]; float l = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]); for (int i = 0; i < 3; i++) p[i] /= l; }
    if (!cuts) { for (int k = 0; k < 3; k++) { float* p = q[k]; g_shape[0].mesh.push_back({ C[0] + p[0] * 0.3415f, C[1] + p[1] * 0.3415f, C[2] + p[2] * 0.3415f, 0, p[0], p[1], p[2], 0 }); } return; }
    for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) q[3 + k][i] = q[k][i] + q[(k + 1) % 3][i];
    Round(q[0], q[3], q[5], cuts - 1); Round(q[3], q[1], q[4], cuts - 1); Round(q[5], q[4], q[2], cuts - 1); Round(q[3], q[4], q[5], cuts - 1);
}
static bool ReadModel(const char* name, std::string& b, unsigned* h) {
    std::string dir = g_dir + "..\\data\\bod\\common\\render\\model\\" + name; std::ifstream f(dir + "_hd.aem", std::ios::binary); if (!f) f.open(dir + ".aem", std::ios::binary);
    b.assign((std::istreambuf_iterator<char>(f)), {}); if (b.size() < 0x54) return false; memcpy(h, &b[0x34], 32);
    if (h[1] != 64 || (size_t)h[2] + (size_t)h[0] * 64 > b.size() || (size_t)h[5] + h[4] > b.size() || (size_t)h[7] + (size_t)h[6] * 20 > b.size()) { Log("bowl: unexpected model %s", name); return false; } return true;
}
static void Corner(const std::string& b, const unsigned* h, unsigned i, float* v) { unsigned short k; memcpy(&k, &b[h[5] + i * 2], 2); if (k >= h[0]) k = 0; memcpy(v, &b[h[2] + (size_t)k * 64], 64); }
// The dome on a water tank: HD's model has nine rings of 16 corners. The same outline is turned into a smooth one, 48 corners round.
static void ReadDome() {
    std::string b; unsigned h[8]; GlobeShape& g = g_shape[1]; if (!ReadModel("rm_watertank", b, h) || h[6] < 2) return; unsigned part[4]; memcpy(part, &b[h[7] + 20], 16); if ((part[0] + part[1]) * 3 > h[4] / 2) return;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, v[16]; for (unsigned i = part[0] * 3; i < (part[0] + part[1]) * 3; i++) { Corner(b, h, i, v); for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], v[k]); hi[k] = std::max(hi[k], v[k]); } }
    float X = (lo[0] + hi[0]) / 2, Z = (lo[2] + hi[2]) / 2; std::map<int, float> ring;      // height in millimetres -> the widest corner there, which is the outer skin's
    for (unsigned i = part[0] * 3; i < (part[0] + part[1]) * 3; i++) { Corner(b, h, i, v); float x = v[0] - X, z = v[2] - Z; if (x * v[6] + z * v[8] + (v[1] - lo[1]) * v[7] <= 0) continue; float r = sqrtf(x * x + z * z); int y = (int)lroundf(v[1] * 1000); auto q = ring.lower_bound(y - 2); if (q != ring.end() && q->first <= y + 2) q->second = std::max(q->second, r); else ring[y] = r; }
    std::vector<float> R, Y; for (auto& q : ring) { R.push_back(q.second); Y.push_back(q.first / 1000.f); } int n = (int)R.size(); if (n < 5 || n > 20 || R[0] < 0.3f || R[n - 1] > 0.5f * R[0]) { Log("bowl: unexpected dome, %d rings", n); return; }
    R.push_back(0); Y.push_back(Y[n - 1] + 0.013f); R.push_back(-R[n - 1]); Y.push_back(Y[n - 1]);      // the top, and the far side's first ring so that the top comes out round
    std::vector<float> T(n + 2, 0.f); for (int i = 1; i < n + 2; i++) T[i] = T[i - 1] + hypotf(R[i] - R[i - 1], Y[i] - Y[i - 1]);
    auto slope = [&](const std::vector<float>& p, int i) { int a = std::max(i - 1, 0), c = std::min(i + 1, n + 1); return (p[c] - p[a]) / (T[c] - T[a]); };
    std::vector<Drop> line; for (int i = 0; i < n; i++) for (int k = 0; k < 3 + (i == n - 1); k++) {      // x, y: the outline; vx, vy: which way it faces
        float t = k / 3.f, d = T[i + 1] - T[i], t2 = t * t, t3 = t2 * t, c[4] = { 2 * t3 - 3 * t2 + 1, (t3 - 2 * t2 + t) * d, 3 * t2 - 2 * t3, (t3 - t2) * d }, e[4] = { (6 * t2 - 6 * t) / d, 3 * t2 - 4 * t + 1, (6 * t - 6 * t2) / d, 3 * t2 - 2 * t };
        float r = 0, y = 0, dr = 0, dy = 0; const float pr[4] = { R[i], slope(R, i), R[i + 1], slope(R, i + 1) }, py[4] = { Y[i], slope(Y, i), Y[i + 1], slope(Y, i + 1) }; for (int q = 0; q < 4; q++) { r += c[q] * pr[q]; y += c[q] * py[q]; dr += e[q] * pr[q]; dy += e[q] * py[q]; }
        float l = hypotf(dr, dy); line.push_back({ std::max(r, 0.f), y, 0, 0, dy / l, -dr / l, 0, 0 }); }
    g.mid[0] = X; g.mid[2] = Z; g.mid[1] = Y[0];
    if (g_angular) { for (unsigned i = part[0] * 3; i < (part[0] + part[1]) * 3; i += 3) { float q[3][16]; bool out = true; for (int k = 0; k < 3; k++) { float* p = q[k]; Corner(b, h, i + k, p); out &= (p[0] - X) * p[6] + (p[2] - Z) * p[8] + (p[1] - lo[1]) * p[7] > 0; } if (out) for (auto& p : q) g.mesh.push_back({ p[0], p[1], p[2], 0, p[6], p[7], p[8], 0 }); } return; }
    for (size_t i = 0; i + 1 < line.size(); i++) for (int s = 0; s < 48; s++) for (int k = 0; k < 6; k++) { static const int up[6] = { 0, 1, 0, 0, 1, 1 }, on[6] = { 0, 0, 1, 1, 0, 1 }; const Drop& p = line[i + up[k]]; float a = (s + on[k]) * 0.1308997f, x = cosf(a), z = sinf(a); g.mesh.push_back({ X + p.x * x, p.y, Z + p.x * z, 0, p.vx * x, p.vy, p.vx * z, 0 }); }
}
// A piece of glass tube: two parts, the brass rings and the glass. The glass is the narrower one.
static void ReadTube(int kind, const char* name) {
    std::string b; unsigned h[8]; GlobeShape& g = g_shape[kind]; if (!ReadModel(name, b, h)) return; if (h[6] != 2) { Log("bowl: %s has %u parts", name, h[6]); return; }
    std::vector<Drop> m[2]; float wide[2] = {}; for (int p = 0; p < 2; p++) { unsigned part[2]; memcpy(part, &b[h[7] + 20 * p], 8); if ((size_t)part[0] + part[1] > h[4] / 6) return; for (unsigned i = part[0] * 3; i < (part[0] + part[1]) * 3; i++) { float v[16]; Corner(b, h, i, v); m[p].push_back({ v[0], v[1], v[2], 0, v[6], v[7], v[8], 0 }); wide[p] = std::max(wide[p], fabsf(v[0])); } }
    memset(g.mid, 0, sizeof g.mid); g.mesh = m[wide[1] < wide[0]];
}
static void ReadMesh() {
    std::string b; unsigned h[8]; if (!ReadModel("rm_watercannon_tank", b, h)) return; auto& g_mesh = g_shape[0].mesh; memcpy(g_shape[0].mid, C, 12);
    auto at = [&](unsigned i, float* v) { Corner(b, h, i, v); }; 
    for (unsigned i = 0; i + 2 < h[4] / 2; i += 3) {
        float v[3][16]; bool skin = true; for (int k = 0; k < 3; k++) { at(i + k, v[k]); float* p = v[k]; float x = p[0] - C[0], y = p[1] - C[1], z = p[2] - C[2]; if (sqrtf(x * x + y * y + z * z) < 0.33f || x * p[6] + y * p[7] + z * p[8] < 0) skin = false; }
        if (skin && g_angular) { unsigned glass[2] = { 0, h[4] / 6 }; if (h[6] > 1) memcpy(glass, &b[h[7] + 20], 8); if (i / 3 < glass[0] || i / 3 >= glass[0] + glass[1]) continue; for (auto& p : v) g_mesh.push_back({ p[0], p[1], p[2], 0, p[6], p[7], p[8], 0 }); continue; }
        if (skin) {
            float q[3][3]; for (int k = 0; k < 3; k++) for (int c = 0; c < 3; c++) q[k][c] = v[k][c] - C[c];
            Round(q[0], q[1], q[2], 2);
        }
    }
}
const GlobeShape& GlobeMesh(int kind) { return g_shape[kind < 0 || kind > 4 ? 0 : kind]; }
// HD fades far things into its picture of the sky, at a 32 x 32 size of each side. The same picture, for what the mod draws.
const std::vector<float>& FogSky(const std::string& world) {
    static std::string have; static std::vector<float> c; if (have == world) return c; have = world; c.clear(); std::ifstream f(g_dir + "..\\data\\bod\\" + world + "_world\\render\\texture\\d_refl.dds", std::ios::binary); std::string b((std::istreambuf_iterator<char>(f)), {});
    unsigned h[32] = {}; if (b.size() >= 128) memcpy(h, &b[0], 128); const size_t side = 349524, skip = (65536 + 16384 + 4096) * 4;      // nine sizes, 256 down to 1, four bytes a dot
    if (b.size() != 128 + 6 * side || h[3] != 256 || h[4] != 256 || h[22] != 32 || (h[23] != 0xff0000 && h[23] != 0xff)) { Log("fog: no sky picture for %s, the mod's water and glass stay clear of fog", world.c_str()); return c; }
    for (int s = 0; s < 6; s++) for (int i = 0; i < 1024; i++) { const BYTE* p = (const BYTE*)&b[128 + s * side + skip + i * 4]; int r = h[23] == 0xff ? 0 : 2; c.push_back(p[r] / 255.f); c.push_back(p[1] / 255.f); c.push_back(p[2 - r] / 255.f); } Log("fog: sky picture for %s ready", world.c_str()); return c;
}
void HookGlobe(void** slot) {      // at process start, before any level or shader
    g_angular = true; for (auto& g : g_shape) g = GlobeShape(); g_spots.clear();
    std::ifstream f(g_dir + "settings.ini"); std::string line; while (std::getline(f, line)) { size_t e = line.find('='), k = line.find_last_not_of(" \t", e - 1); if (e != std::string::npos && line.substr(0, k + 1) == "globe") g_angular = atof(line.c_str() + e + 1) > 1.5; if (e != std::string::npos && line.substr(0, k + 1) == "globe" && atof(line.c_str() + e + 1) == 0) { Log("bowl: HD's own glass, as set"); return; } }
    ReadMesh(); ReadDome(); ReadTube(2, "rm_pipe_glass"); ReadTube(3, "rm_pipe_glass_start"); ReadTube(4, "rm_pipe_glass_bend_short"); bool dome = !g_shape[1].mesh.empty(); WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA((g_dir + "*.txt").c_str(), &d); int spots = 0, tanks = 0, tubes = 0;
    if (h != INVALID_HANDLE_VALUE) { do { std::ifstream l(g_dir + d.cFileName); while (std::getline(l, line)) { bool tank = !line.compare(0, 5, "tank "), tube = !line.compare(0, 5, "tube "); if (tube && !(line.size() > 5 && line[5] >= '2' && line[5] <= '4' && !g_shape[line[5] - '0'].mesh.empty())) continue; if (tank ? dome : tube || !line.compare(0, 7, "cannon ")) { std::istringstream s(line); std::string w; float v[3] = {}; int i = 0, from = tank || tube ? 2 : 15; for (; i < from + 3 && s >> w; i++) if (i >= from) v[i - from] = (float)atof(w.c_str()); if (i == from + 3) { char c[160]; snprintf(c, sizeof c, " if (distance(p, float3(%.4f, %.4f, %.4f)) < %s) r = 1;", v[0], v[1], v[2], tube ? "0.0025" : "0.5"); g_spots += c; (tank ? tanks : tube ? tubes : spots)++;      /* tubes: the PhysX levels have theirs 0.005 beside the regular Cloud 5's (swport.py) */ } } } } while (FindNextFileA(h, &d)); FindClose(h); }
    if (g_shape[0].mesh.empty()) { Log("bowl: no tank model, HD's own glass stays"); g_spots.clear(); return; }
    Log("bowl: %d corners, %d water cannons; dome: %d corners, %d water tanks; tubes: %d, %d and %d corners, %d pieces", (int)g_shape[0].mesh.size(), spots, (int)g_shape[1].mesh.size(), tanks, (int)g_shape[2].mesh.size(), (int)g_shape[3].mesh.size(), (int)g_shape[4].mesh.size(), tubes); o_compile[0] = (CompileF)PatchSlot(slot, (void*)H_Compile<0>);
}
void* GlobeCompiler(const char*, void* real) { if (!o_compile[0] || !real || real == (void*)H_Compile<1>) return real; o_compile[1] = (CompileF)real; return (void*)H_Compile<1>; }
extern "C" __declspec(dllexport) int Water_TestGlobe(const char* in, char* out, int room) { std::string s = in; if (!GlobeShader(s) || (int)s.size() >= room) return 0; memcpy(out, s.c_str(), s.size() + 1); return (int)s.size(); }
extern "C" __declspec(dllexport) void Water_TestGlobeSlot(void** slot) { HookGlobe(slot); }
extern "C" __declspec(dllexport) void* Water_TestGlobeProc(void* real) { return GlobeCompiler("D3DCompile", real); }
