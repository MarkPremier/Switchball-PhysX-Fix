// shadowtest <switchball.exe> <walk file> : runs the game's own shadow camera code on the objects of a level while a ball walks through it.
// Walk file: sun x y z, then "b x y z" ball places and "o x y z r" objects. The game file is mapped, never started.
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>
static BYTE* x; static int bad; struct V { float x, y, z; };
static void Ok(bool ok, const char* what) { printf("%s %s\n", ok ? "ok " : "BAD", what); bad += !ok; }
template <class T> static void Set(unsigned rva, T v) { DWORD o; VirtualProtect(x + rva, sizeof v, PAGE_EXECUTE_READWRITE, &o); memcpy(x + rva, &v, sizeof v); }
static void Put(unsigned rva, void* fn) { DWORD o; VirtualProtect(x + rva, 16, PAGE_EXECUTE_READWRITE, &o); BYTE j[12] = { 0x48, 0xB8 }; memcpy(j + 2, &fn, 8); j[10] = 0xFF; j[11] = 0xE0; memcpy(x + rva, j, 12); }
struct Obj { void** vt; BYTE pad[0x98 - 8]; float dist; BYTE model[0x250]; float m[16]; V p; float r; int n; };
static BYTE g_yes() { return 1; } static BYTE g_no() { return 0; } static void* ModelOf(Obj* o) { return o->model; } static float* Mtx(Obj* o) { return o->m; }
static V ball, eye; static void Eye(void*, float* a, float* b, float* c) { *a = eye.x; *b = eye.y; *c = eye.z; } static void Look(void*, float* a, float* b, float* c) { *a = ball.x; *b = ball.y; *c = ball.z; }
static std::vector<Obj*> got; static void Push(void*, Obj** o) { got.push_back(*o); }
int main(int c, char** v) { setvbuf(stdout, 0, _IONBF, 0);
    HMODULE L = LoadLibraryA("PhysXLoader64.dll"); x = (BYTE*)LoadLibraryExA(v[1], 0, DONT_RESOLVE_DLL_REFERENCES); if (!L || !x) { printf("not loaded %lu\n", GetLastError()); return 1; }
    auto* nt = (IMAGE_NT_HEADERS*)(x + ((IMAGE_DOS_HEADER*)x)->e_lfanew);      // its maths and C library imports for real
    for (auto* i = (IMAGE_IMPORT_DESCRIPTOR*)(x + nt->OptionalHeader.DataDirectory[1].VirtualAddress); i->Name; i++) { const char* n = (char*)x + i->Name; if (_strnicmp(n, "d3dx9", 5) && _strnicmp(n, "api-ms-win-crt", 14) && _strnicmp(n, "vcruntime", 9)) continue; HMODULE m = LoadLibraryA(n); if (!m) { printf("no %s\n", n); return 1; }
        auto *a = (IMAGE_THUNK_DATA*)(x + i->OriginalFirstThunk), *f = (IMAGE_THUNK_DATA*)(x + i->FirstThunk); for (; a->u1.AddressOfData; a++, f++) if (!(a->u1.Ordinal >> 63)) Set((unsigned)((BYTE*)f - x), (void*)GetProcAddress(m, (char*)x + a->u1.AddressOfData + 2)); }
    V sun = {}; std::vector<V> way; static std::vector<Obj*> all; FILE* f = fopen(v[2], "r"); if (!f) return 1; (void)fscanf(f, "%f %f %f", &sun.x, &sun.y, &sun.z); char k[4]; float a, b, d, r;
    static void* vt[32]; for (auto& p : vt) p = (void*)g_no; vt[0x38 / 8] = (void*)ModelOf; vt[0x50 / 8] = (void*)Mtx; vt[0x80 / 8] = (void*)g_yes;
    while (fscanf(f, "%3s %f %f %f", k, &a, &b, &d) == 4) if (*k == 'b') way.push_back({ a, b, d }); else { (void)fscanf(f, "%f", &r); auto* o = (Obj*)calloc(1, sizeof(Obj)); o->vt = vt; o->p = { a, b, d }; o->r = r; *(float*)(o->model + 0x240) = r; for (int i = 0; i < 4; i++) o->m[i * 5] = 1; o->m[12] = a; o->m[13] = b; o->m[14] = d; o->n = (int)all.size(); all.push_back(o); }
    float l = sqrtf(sun.x * sun.x + sun.y * sun.y + sun.z * sun.z); sun = { sun.x / l, sun.y / l, sun.z / l };
    static BYTE rend[0x5000], scene[0x400], layer[0x400], cam[0x400], frustum[0x200]; static void* cv[40]; cv[0xb8 / 8] = (void*)Eye; cv[0xc0 / 8] = (void*)Look; static void* camera[2] = { cv };
    *(void**)(rend + 0x3ea8) = rend; *(unsigned*)(rend + 0x3e84) = 4096; *(float*)(rend + 0x3e88) = 50; *(void**)(scene + 0x120) = layer; *(void**)(scene + 0x228) = cam; *(void**)(layer + 0x198) = camera; memcpy(layer + 0x9c, &sun, 12);
    *(void**)cam = frustum; *(void**)(cam + 0xd0) = layer; *(Obj***)(layer + 0x1e0) = all.data(); *(Obj***)(layer + 0x1e8) = all.data() + all.size(); Set(0x4388c0, (void*)scene); Put(0xfc1e0, (void*)Push);
    auto make = (void (*)(BYTE*))(x + 0x2b14b0); auto at = [&](int i, float t) { V p = way[i], q = way[i + 1]; ball = { p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t }; eye = { ball.x + 6, ball.y + 5, ball.z + 6 }; };
    struct Run { std::vector<int> bits; std::vector<float> uv, z, dist; int casters = 0; }; const int N = 60; int steps = ((int)way.size() - 1) * N;
    auto walk = [&](Run& R) { for (int i = 0; i + 1 < (int)way.size(); i++) for (int s = 0; s < N; s++) { at(i, s / (float)N); got.clear(); make(rend); std::vector<int> in(all.size()); for (auto* o : got) in[o->n] = 1; R.casters += (int)got.size(); const float* m = (float*)(rend + 0x36e8);
        for (auto* o : all) { float q[4]; for (int j = 0; j < 4; j++) q[j] = o->p.x * m[j] + o->p.y * m[4 + j] + o->p.z * m[8 + j] + m[12 + j]; R.bits.push_back(in[o->n]); R.uv.push_back(q[0]); R.uv.push_back(q[1]); R.z.push_back(q[2]); R.dist.push_back(o->dist); } } };
    auto count = [&](Run& R, int& gone, int& pops, int& worst) { size_t n = all.size(); gone = pops = worst = 0; for (int s = 0; s < steps; s++) { int w = 0; for (size_t i = 0; i < n; i++) { size_t k = s * n + i; bool seen = fabsf(R.uv[k * 2] - .5f) < .4f && fabsf(R.uv[k * 2 + 1] - .5f) < .4f; if (!seen) continue; w += !R.bits[k]; if (s && R.bits[k] != R.bits[k - n]) pops++; } gone += w; if (w > worst) worst = w; } };
    Run hd, off, on; int g0, p0, w0, g1, p1, w1; walk(hd); count(hd, g0, p0, w0); printf("HD alone: %d objects, %.1f missing on average, %d at worst, %d pops, %d casters drawn\n", (int)all.size(), g0 / (float)steps, w0, p0, hd.casters / steps);
    BYTE before[16]; memcpy(before, x + 0x2b19d0, 16); ((void (*)(BYTE*))GetProcAddress(L, "Water_TestHook"))(x); auto mode = (void (*)(float))GetProcAddress(L, "Water_TestShadows"); Ok(memcmp(before, x + 0x2b19d0, 16) != 0, "patch accepted by the real game file");
    Run first; at(0, 0); make(rend); make(rend); walk(first);
    mode(1); make(rend); at(0, 0); make(rend); walk(off); Ok(off.bits == hd.bits && off.uv == hd.uv && off.z == hd.z && off.dist == hd.dist, "only for PhysX levels: others exactly as before");
    mode(2); make(rend); make(rend); walk(on); Ok(first.bits == on.bits && first.z == on.z, "on in every level unless told otherwise"); count(on, g1, p1, w1); printf("with the fix: %.1f missing on average, %d at worst, %d pops, %d casters drawn\n", g1 / (float)steps, w1, p1, on.casters / steps);
    Ok(g1 == 0 && p1 == 0, "no shadow in the clear part of the map is missing"); bool keep = true; for (size_t i = 0; i < hd.bits.size(); i++) keep &= !hd.bits[i] || on.bits[i]; Ok(keep, "nothing that had a shadow lost it");
    float du = 0, dz = 0, dd = 0; for (size_t i = 0; i < hd.uv.size(); i++) du = fmaxf(du, fabsf(hd.uv[i] - on.uv[i])); for (size_t i = 0; i < hd.z.size(); i++) { dz = fmaxf(dz, fabsf((hd.z[i] * 99 + 1 - 20) - (on.z[i] * 179 + 1 - 100))); dd = fmaxf(dd, fabsf(hd.dist[i] - on.dist[i]) / (1 + fabsf(hd.dist[i]))); }
    printf("largest move on the map %.6f of its width, in depth %.5f units, in measured distance %.5f\n", du, dz, dd); Ok(du < 2e-5f && dz < 2e-3f, "shadows fall where they did"); Ok(dd < 1e-3f, "distances measured as before");
    mode(0); make(rend); make(rend); Run back; walk(back); Ok(back.bits == hd.bits && back.uv == hd.uv && back.z == hd.z, "switched off again: as before"); printf("%d bad\n", bad); return bad; }
