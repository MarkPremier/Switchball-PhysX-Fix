// Ropes. HD (like the 2007 game) draws a rope as up to eight straight six-sided rods, one per rigid part, so it bends in corners and its twist
// breaks at every joint. Here each rope is drawn as one round, bent tube through the same parts. The rope in the physics is not touched.
// HD sends one pose per rod to its renderer (message 0x314) from 0xd8960. The tube is a live shape like HD's cloths (0x30a makes it, 0x315 fills it).
#include "common.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
namespace {
struct V3 { float x, y, z; };
V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } V3 operator*(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; } float len(V3 a) { return sqrtf(dot(a, a)); } V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
V3 unit(V3 a, V3 other) { float l = len(a); return l > 1e-6f ? a * (1 / l) : other; }
#pragma pack(push, 4)
struct Live { unsigned id, kind, n; V3 pos[2730]; unsigned pad0[2]; V3 nor[2730]; unsigned pad1[2]; unsigned ni; unsigned short idx[8192]; BYTE pad2[0x40]; unsigned hasUv; float uv[4096][2]; };
#pragma pack(pop)
static_assert(offsetof(Live, nor) == 0x800c && offsetof(Live, ni) == 0x1000c && offsetof(Live, idx) == 0x10010 && offsetof(Live, hasUv) == 0x14050 && sizeof(Live) == 0x1c054, "message layout");
const int SIDES = 16, CAPS = 2, MAXRODS = 64; const unsigned MAXV = 2700, MAXI = 8190;
const float ROD = .24f * 5.4f;                                 // HD's rod reaches this much of a part's length: a little over each joint and past both ends of the rope
const float RADIUS = .0375f;                                   // the six-sided rod is .04 at its corners and .035 at its flats
// The picture d_rope.dds: two strands fit once around, and the picture repeats after the same two strands along the rope.
const float U0 = .0102f, U1 = U0 + 1410 / 2048.f, V0 = 60 / 2048.f, V1 = V0 + 1437 / 2048.f, TURN = 6.2831853f * RADIUS / (U1 - U0) * (V1 - V0);      // TURN: length of one repeat, undistorted
struct Rope { unsigned id = 0; int ticks = 0, rods = 0, repeats = 0, steps = 0; float part = 0; bool bad = false, shown = false; };
std::map<unsigned, Rope> g_ropes;                              // by the number of the first rod; HD never uses a number twice
V3 Row(const float* m, int r) { return { m[r * 4], m[r * 4 + 1], m[r * 4 + 2] }; }
// how many rings a rope of this length needs, so that it fits HD's message
void Plan(Rope& r) {
    const int quads = MAXI / 6 / SIDES - CAPS * 2, rings = MAXV / (SIDES + 1) - CAPS * 2; r.repeats = std::min(rings / 2, std::max(1, (int)lroundf(r.rods * r.part / TURN)));      // a repeat has steps + 1 rings; a very long rope gets a longer twist
    r.steps = std::max(1, std::min({ quads / r.repeats, rings / r.repeats - 1, std::max(4, 4 * r.rods / r.repeats + 1) }));
}
// The line of the rope: through the middle of every rod in the rod's own direction, rounded in between. t counts rods from the start of the rope.
void Line(const std::vector<V3>& j, const std::vector<V3>& mid, float t, V3& at, V3& dir) {
    int n = (int)j.size() - 1; if (t <= .5f || n == 1) { dir = j[1] - j[0]; at = j[0] + dir * t; return; } if (t >= n - .5f) { dir = j[n] - j[n - 1]; at = j[n] + dir * (t - n); return; }
    int k = std::min(n - 1, std::max(1, (int)floorf(t + .5f))); float u = t - (k - .5f); V3 a = mid[k - 1], b = j[k], c = mid[k];
    at = a * ((1 - u) * (1 - u)) + b * (2 * u * (1 - u)) + c * (u * u); dir = (b - a) * (1 - u) + (c - b) * u;
}
bool Shape(const Rope& r, const float* rods, Live& m) {        // rods: the 4x4 matrices HD is about to draw its rods with
    int n = r.rods; std::vector<V3> mid(n), half(n), j(n + 1); float sense = 0;
    for (int k = 0; k < n; k++) { mid[k] = Row(rods + k * 16, 3); half[k] = Row(rods + k * 16, 2) * (.5f / 5.4f); if (k) sense += dot(half[k - 1] + half[k], mid[k] - mid[k - 1]); float s = len(mid[k]) + len(half[k]); if (!(s < 1e5f) || !(len(half[k]) > 1e-4f)) return false; }
    if (sense < 0) for (auto& h : half) h = h * -1; j[0] = mid[0] - half[0]; j[n] = mid[n - 1] + half[n - 1]; for (int k = 1; k < n; k++) j[k] = (mid[k - 1] + half[k - 1] + mid[k] - half[k]) * .5f;
    const float over = (ROD - 1) / 2, body = over * .2f, tip = (over - body) * r.part; V3 dir, at, t0; Line(j, mid, 0, at, dir); t0 = unit(dir, { 0, 1, 0 });
    V3 x = Row(rods, 0); x = unit(x - t0 * dot(x, t0), fabsf(t0.y) < .9f ? V3{ 0, 1, 0 } : V3{ 1, 0, 0 }); m.n = m.ni = 0; unsigned last = 0; bool joined = false;
    auto Ring = [&](float t, float past, float width, float v, float lean, bool join) {      // past: units beyond the end, for the rounded tips; lean: how much the surface faces along the rope
        Line(j, mid, t, at, dir); V3 d = unit(dir, t0); V3 axis = cross(t0, d); float c = dot(t0, d), s = dot(axis, axis); if (s > 1e-12f) x = x * c + cross(axis, x) + axis * (dot(axis, x) / (1 + std::max(c, -.99f)));       // carried along without turning about the rope
        x = unit(x - d * dot(x, d), x); t0 = d; V3 y = cross(d, x); at = at + d * past; unsigned first = m.n;
        for (int k = 0; k <= SIDES; k++) { float a = 6.2831853f * k / SIDES; V3 o = x * cosf(a) + y * sinf(a); m.pos[m.n] = at + o * (RADIUS * width); m.nor[m.n] = unit(o * (1 - fabsf(lean)) + d * lean, o) * -1; m.uv[m.n][0] = U0 + (U1 - U0) * k / SIDES; m.uv[m.n][1] = v; m.n++; }      // HD turns the normals of live shapes round
        if (join && joined) for (int k = 0; k < SIDES; k++) { unsigned short a = (unsigned short)(last + k), b = (unsigned short)(first + k), q[6] = { a, b, (unsigned short)(a + 1), (unsigned short)(a + 1), b, (unsigned short)(b + 1) }; memcpy(m.idx + m.ni, q, 12); m.ni += 6; }
        last = first; joined = true;
    };
    float a = -body, e = n + body; Ring(a, -tip, .02f, V0, -.95f, false); Ring(a, -tip * .6f, .72f, V0, -.6f, true); Ring(a, 0, 1, V0, 0, true);
    for (int i = 0; i < r.repeats; i++) { if (i) Ring(a + (e - a) * i / r.repeats, 0, 1, V0, 0, false); for (int s = 1; s <= r.steps; s++) { float f = (float)s / r.steps; Ring(a + (e - a) * (i + f) / r.repeats, 0, 1, V0 + (V1 - V0) * f, 0, true); } }
    Ring(e, tip * .6f, .72f, V1, .6f, true); Ring(e, tip, .02f, V1, .95f, true); m.hasUv = m.n; return true;
}
typedef void (*MoveF)(void*, BYTE*); typedef void (*TellF)(void*, unsigned, void*, unsigned); MoveF o_move; TellF o_tell; unsigned* g_next; BYTE* g_now; std::vector<float> g_rods; std::mutex g_ropeLock;
const char* Name(BYTE* s, const char* other) { size_t n = *(size_t*)(s + 16), room = *(size_t*)(s + 24); if (!n || n > 60 || room < n) return other; return room > 15 ? *(const char**)s : (const char*)s; }      // HD's text: 16 bytes or a pointer, length, room
void Make(void* to, Rope& r, BYTE* def) {
    BYTE m[0x280] = {}; unsigned* d = (unsigned*)m; r.id = (*g_next)++; const char *pic = "d_rope", *bumps = "n_rope"; BYTE **b = *(BYTE***)(def + 0x158), **e = *(BYTE***)(def + 0x160); if (b != e && b && *b) { pic = Name(*b + 0x28, pic); bumps = Name(*b + 0x48, bumps); }
    Plan(r); unsigned rings = r.repeats * (r.steps + 1) + 4, quads = r.repeats * r.steps + 4;
    d[0] = r.id; sprintf((char*)m + 4, "rope_%u", r.id); d[0x44 / 4] = 1; d[0x48 / 4] = 0x1010000; d[0x50 / 4] = d[0x54 / 4] = 1; d[0x58 / 4] = 0x40; d[0x5c / 4] = rings * (SIDES + 1); d[0x64 / 4] = 1; d[0x68 / 4] = quads * SIDES * 6; d[0x6c / 4] = 1;      // as HD asks for a cloth (0xf1103)
    strcpy((char*)m + 0x70, "render_texture"); strcpy((char*)m + 0xb0, pic); strcpy((char*)m + 0xf0, bumps); d[0x194 / 4] = 1; *(float*)(m + 0x224) = 500; for (int i = 0; i < 4; i++) ((float*)(m + 0x240))[i * 5] = 1;
    o_tell(to, 0x30a, m, sizeof m);
}
void H_Move(void* self, BYTE* client) { g_now = client; o_move(self, client); g_now = nullptr; }
void H_Pose(void* to, unsigned id, BYTE* p, unsigned size) {   // one rod is about to be drawn
    BYTE *obj = g_now ? *(BYTE**)(g_now + 8) : nullptr, *def = obj ? *(BYTE**)(obj + 0x28) : nullptr; int n = obj ? *(int*)(obj + 0x60) : 0; unsigned* ids = obj ? *(unsigned**)(obj + 0x70) : nullptr; int k = -1;
    if (id == 0x314 && size == 0xcc && def && ids && n > 0 && n <= MAXRODS) for (int i = 0; i < n; i++) if (ids[i] == *(unsigned*)p) { k = i; break; }
    if (k < 0) { o_tell(to, id, p, size); return; }
    std::lock_guard<std::mutex> g(g_ropeLock); while (g_ropes.size() > 256) g_ropes.erase(g_ropes.begin()); Rope& r = g_ropes[ids[0]]; bool on = g_set.rope > 0 && !r.bad; r.rods = n; g_rods.resize(MAXRODS * 16); memcpy(&g_rods[k * 16], p + 4, 64);
    if (on && r.shown) p[0x44] = 0;                            // the tube is there: hide the rod
    o_tell(to, id, p, size); if (k != n - 1) return;
    if (!on) { if (r.shown) { BYTE q[0xcc] = {}; *(unsigned*)q = r.id; for (int i = 0; i < 4; i++) ((float*)(q + 4))[i * 5] = 1; o_tell(to, 0x314, q, sizeof q); r.shown = false; } return; }
    if (++r.ticks < 3) return;                                 // the first poses are HD's placeholders, without the rods' length
    static Live m; float part = len(Row(g_rods.data(), 2)) / 5.4f; if (!r.id) r.part = part; if (!r.id && !(part > .01f && part < 20)) { r.bad = true; Log("rope %u: unexpected rod length %.3f, HD's own drawing stays", ids[0], part); return; }
    if (!r.id) { Make(to, r, def); Log("rope %u: %d parts of %.3f drawn as one round rope, %d rings", ids[0], n, part, r.repeats * r.steps); }
    if (!Shape(r, g_rods.data(), m)) return; m.id = r.id; m.kind = 1;
    if (!r.shown) { BYTE q[0xcc] = {}; *(unsigned*)q = r.id; for (int i = 0; i < 4; i++) ((float*)(q + 4))[i * 5] = 1; q[0x44] = 1; o_tell(to, 0x314, q, sizeof q); r.shown = true; }
    o_tell(to, 0x315, &m, sizeof m);
}
}
void HookRope(BYTE* exe, BYTE* page) {
    auto callTo = [&](unsigned site, unsigned target) { return exe[site] == 0xE8 && exe + site + 5 + *(int*)(exe + site + 1) == exe + target; };
    static const BYTE pose[] = { 0x41, 0xB9, 0xCC, 0, 0, 0, 0x4C, 0x8D, 0x45, 0x50, 0xBA, 0x14, 0x03, 0, 0 }, kind[] = { 0x41, 0x83, 0xFE, 0x02 }, next[] = { 0x8B, 0x0D, 0x9F, 0xA7, 0x33, 0x00 }, show[] = { 0x88, 0x91, 0xFD, 0, 0, 0, 0xC3 };
    if (!page || !callTo(0xd7d28, 0xd8960) || !callTo(0xd8bfc, 0x2689c0) || memcmp(exe + 0xd8bea, pose, sizeof pose) || memcmp(exe + 0xd89ca, kind, sizeof kind) || memcmp(exe + 0xf1133, next, sizeof next) || memcmp(exe + 0x29af60, show, sizeof show)) { Log("rope drawing patch skipped"); return; }
    o_move = (MoveF)(exe + 0xd8960); o_tell = (TellF)(exe + 0x2689c0); g_next = (unsigned*)(exe + 0x42b8d8); BYTE* second = page + 16;
    if (PatchCall(exe + 0xd7d28, (void*)H_Move, page) && PatchCall(exe + 0xd8bfc, (void*)H_Pose, second)) Log("rope drawing patch in place");
}
