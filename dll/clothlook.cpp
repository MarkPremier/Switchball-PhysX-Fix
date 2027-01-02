// How HD draws its cloths. The game sends each cloth's points to its renderer once a frame (message 0x315) and the renderer makes the texture position
// from the world position, so the pattern slides over a moving cloth. The message has room for fixed texture positions (HD's ropes use it): fill it in.
// Torn edges get finer detail for the eye only: a ragged line that fits the other side, and loose threads. The cloth in the physics is not touched.
#include "common.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
bool PatchCall(BYTE* site, void* fn, BYTE*& cave);
namespace {
const unsigned MAXV = 2700, MAXI = 8190;                       // the message holds 2730 points and 8192 indices
struct V3 { float x, y, z; }; struct V2 { float u, v; };
V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } V3 operator*(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; } float len(V3 a) { return sqrtf(dot(a, a)); }
#pragma pack(push, 4)
struct Msg { unsigned id, kind, n; V3 pos[2730]; unsigned pad0[2]; V3 nor[2730]; unsigned pad1[2]; unsigned ni; unsigned short idx[8192]; BYTE pad2[0x40]; unsigned hasUv; V2 uv[4096]; };
#pragma pack(pop)
static_assert(offsetof(Msg, nor) == 0x800c && offsetof(Msg, ni) == 0x1000c && offsetof(Msg, idx) == 0x10010 && offsetof(Msg, hasUv) == 0x14050 && sizeof(Msg) == 0x1c054, "message layout");
struct Edge { unsigned a[2], b[2]; };                          // the index places of an inner edge's two ends, in each of its two triangles
struct Look { unsigned n0 = 0, ni = 0; std::vector<unsigned short> idx; std::vector<V3> pos; std::vector<Edge> edges; int torn = 0; };
std::map<unsigned, Look> g_looks; std::map<unsigned, bool> g_room; std::mutex g_lookLock;
float Rnd(unsigned a, unsigned b) { unsigned h = a * 0x9E3779B1u ^ b * 0x85EBCA77u; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15; return (h & 0xffffff) / 16777216.f; }
void First(Look& l, const Msg& m) {
    l.n0 = m.n; l.ni = m.ni; l.idx.assign(m.idx, m.idx + m.ni); l.pos.assign(m.pos, m.pos + m.n); std::map<std::pair<unsigned, unsigned>, std::pair<unsigned, unsigned>> open;
    for (unsigned t = 0; t + 2 < m.ni; t += 3) for (int k = 0; k < 3; k++) {
        unsigned s = t + k, e = t + (k + 1) % 3, a = m.idx[s], b = m.idx[e]; if (a > b) { std::swap(a, b); std::swap(s, e); }
        auto i = open.find({ a, b }); if (i == open.end()) open[{ a, b }] = { s, e }; else { l.edges.push_back({ { i->second.first, s }, { i->second.second, e } }); open.erase(i); }
    }
}
struct Side { unsigned s, e, seed; float sign, reach, open; };        // one side of a torn edge: index places of its two ends, which way the ragged line goes, how far it may
void Fray(Msg& m, const Look& l) {
    unsigned n = m.n, ni = m.ni; std::vector<Side> sides; std::vector<unsigned char> count(l.ni / 3); std::vector<const Edge*> torn;
    for (auto& e : l.edges) if (m.idx[e.a[0]] != m.idx[e.a[1]] || m.idx[e.b[0]] != m.idx[e.b[1]]) { torn.push_back(&e); count[e.a[0] / 3]++; count[e.a[1] / 3]++; }
    if (torn.empty()) return;
    for (auto* e : torn) { float reach = count[e->a[0] / 3] > 1 || count[e->a[1] / 3] > 1 ? .017f : .04f, open = std::min(1.f, std::max(0.f, std::max(len(m.pos[m.idx[e->a[0]]] - m.pos[m.idx[e->a[1]]]), len(m.pos[m.idx[e->b[0]]] - m.pos[m.idx[e->b[1]]])) - .02f) / .12f); reach *= .25f + .75f * open; for (int k = 0; k < 2; k++) sides.push_back({ e->a[k], e->b[k], (unsigned)(e - l.edges.data()), k ? -1.f : 1.f, reach, open }); }      // a narrow slit stays clean and frays as it opens
    std::stable_sort(sides.begin(), sides.end(), [](const Side& a, const Side& b) { return a.s / 3 < b.s / 3; });
    static const int CUTS = 5; const unsigned end = ni;
    auto Point = [&](const unsigned v[3], const float w[3]) {
        V3 p = {}, q = {}; V2 u = {}; for (int k = 0; k < 3; k++) { p = p + m.pos[v[k]] * w[k]; q = q + m.nor[v[k]] * w[k]; u.u += m.uv[v[k]].u * w[k]; u.v += m.uv[v[k]].v * w[k]; }
        float s = len(q); m.pos[n] = p; m.nor[n] = s > 1e-6f ? q * (1 / s) : m.nor[v[0]]; m.uv[n] = u; return n++;
    };
    for (size_t i = 0; i < sides.size();) {
        size_t j = i; unsigned t = sides[i].s / 3 * 3; while (j < sides.size() && sides[j].s / 3 * 3 == t) j++;
        unsigned many = (unsigned)(j - i); if (n + 1 + many * (CUTS + 6) > MAXV || ni + 9 + many * (CUTS * 3 + 6) > MAXI) break;
        unsigned v[3] = { m.idx[t], m.idx[t + 1], m.idx[t + 2] }; V3 r[3] = { l.pos[l.idx[t]], l.pos[l.idx[t + 1]], l.pos[l.idx[t + 2]] };
        std::vector<unsigned short> ring; int from = 0; if (many == 1) from = ((std::min(sides[i].s, sides[i].e) == t && std::max(sides[i].s, sides[i].e) == t + 2) ? 2 : (int)(std::min(sides[i].s, sides[i].e) - t)); struct Thread { unsigned short a, b, c; }; std::vector<Thread> threads;
        for (int h = 0; h < 3; h++) {                          // around the triangle: its corners, and a ragged line along every torn edge
            int a = (from + h) % 3, b = (a + 1) % 3, c = (a + 2) % 3; ring.push_back((unsigned short)v[a]); const Side* s = nullptr;
            for (size_t q = i; q < j; q++) if ((sides[q].s == t + a && sides[q].e == t + b) || (sides[q].s == t + b && sides[q].e == t + a)) s = &sides[q]; if (!s) continue;
            bool back = s->s != t + a; V3 ab = r[b] - r[a], ac = r[c] - r[a]; float L2 = dot(ab, ab), tc = dot(ac, ab) / L2, H = len(ac - ab * tc);
            auto At = [&](float x, float out, float w[3]) { float k = -out / H; w[c] = k; w[b] = x - k * tc; w[a] = 1 - w[b] - k; };
            for (int k = 1; k <= CUTS; k++) { int g = back ? CUTS + 1 - k : k; float x = (g + .7f * (Rnd(s->seed, g) - .5f)) / (CUTS + 1), out = (Rnd(s->seed, 40 + g) * 2 - 1) * s->reach * std::min(1.f, 4 * std::min(x, 1 - x)) * s->sign, w[3]; At(back ? 1 - x : x, out, w); ring.push_back((unsigned short)Point(v, w)); }
            for (int k = 0; k < 2; k++) {                      // loose threads
                unsigned z = s->seed * 4 + k * 2 + (s->sign > 0); if (Rnd(z, 90) > .45f * s->open) continue; float x = .15f + .7f * Rnd(z, 91), w[3], half = .0045f / sqrtf(L2), size = .03f + .07f * Rnd(z, 92) * Rnd(z, 93);
                At(x - half, -.03f, w); unsigned p0 = Point(v, w); At(x + half, -.03f, w); unsigned p1 = Point(v, w); At(x + (Rnd(z, 94) - .5f) * .5f, size, w); unsigned p2 = Point(v, w); V3 d = m.pos[p2] - m.pos[p0]; d.y -= .5f * size; float f = len(d); m.pos[p2] = m.pos[p0] + d * (f > 1e-6f ? (size + .03f) / f : 0);
                threads.push_back({ (unsigned short)p0, (unsigned short)p1, (unsigned short)p2 });
            }
        }
        unsigned hub; size_t first = 0, last = ring.size();   // a fan: from the far corner if one edge is torn, else from the middle
        if (many == 1) { hub = v[(from + 2) % 3]; last = ring.size() - 2; } else { float w[3] = { 1 / 3.f, 1 / 3.f, 1 / 3.f }; hub = Point(v, w); }
        bool one = true; auto Tri = [&](unsigned a, unsigned b, unsigned c) { unsigned short* o = one ? m.idx + t : m.idx + ni; if (!one) ni += 3; one = false; o[0] = (unsigned short)a; o[1] = (unsigned short)b; o[2] = (unsigned short)c; };
        for (size_t k = first; k < last; k++) Tri(ring[k], ring[(k + 1) % ring.size()], hub);
        for (auto& x : threads) Tri(x.a, x.b, x.c); i = j;
    }
    (void)end; m.n = n; m.ni = ni;
}
void Dress(Msg& m) {
    if (m.n < 4 || m.n > MAXV || m.ni < 3 || m.ni > MAXI || m.hasUv || g_set.pin <= 0) return; std::lock_guard<std::mutex> g(g_lookLock);
    while (g_looks.size() > 64) { g_room.erase(g_looks.begin()->first); g_looks.erase(g_looks.begin()); }      // numbers only go up: the oldest go first
    Look& l = g_looks[m.id]; if (l.ni != m.ni || m.n < l.n0) { l = Look(); First(l, m); } bool room = g_room.count(m.id) != 0;
    for (unsigned i = 0; i < m.n; i++) { V3 p = i < l.n0 ? l.pos[i] : m.pos[i]; m.uv[i] = { p.x * 2, p.z * 2 }; }
    for (unsigned i = 0; i < m.ni; i++) if (m.idx[i] >= l.n0 && m.idx[i] < m.n) { V3 p = l.pos[l.idx[i]]; m.uv[m.idx[i]] = { p.x * 2, p.z * 2 }; }      // a new point keeps the texture of the point it was torn from
    if (g_set.cloth <= 0) for (unsigned t = 0; t + 2 < m.ni; t += 3) if (m.idx[t] >= l.n0 || m.idx[t + 1] >= l.n0 || m.idx[t + 2] >= l.n0) m.idx[t + 1] = m.idx[t + 2] = m.idx[t];      // the 2007 style: triangles at a tear are not drawn, which leaves the straight-edged gaps of its videos
    m.hasUv = m.n; if (!room) return; unsigned n0 = m.n, ni0 = m.ni; if (g_set.fray > 0 && g_set.cloth > 0 && m.n > l.n0) Fray(m, l); m.hasUv = m.n;
    if (m.ni != ni0 && !l.torn) { l.torn = 1; Log("cloth picture %u: torn edges drawn finer, %u points and %u triangles for %u and %u", m.id, m.n, m.ni / 3, n0, ni0 / 3); }
    memset(m.idx + m.ni, 0, (8192 - m.ni) * 2); m.ni = MAXI;   // the renderer always draws its whole list: the rest must be empty triangles
}
typedef void (*SendF)(unsigned, void*, unsigned); typedef void (*TellF)(void*, unsigned, void*, unsigned); SendF o_send; TellF o_tell;
void H_Send(unsigned id, void* p, unsigned size) { if (id == 0x315 && size == sizeof(Msg)) Dress(*(Msg*)p); o_send(id, p, size); }
void H_Tell(void* to, unsigned id, void* p, unsigned size) {   // the renderer is told to make a cloth: ask for room for the finer edges
    unsigned* d = (unsigned*)p; if (id == 0x30a && size == 0x280 && d[0x58 / 4] == 0x40 && d[0x5c / 4] <= MAXV && d[0x68 / 4] <= MAXI && g_set.pin > 0) { d[0x5c / 4] = MAXV; d[0x68 / 4] = MAXI; std::lock_guard<std::mutex> g(g_lookLock); g_room[d[0]] = true; } o_tell(to, id, p, size);
}
}
void HookCloth(BYTE* exe, BYTE* cave) {
    auto callTo = [&](unsigned site, unsigned target) { return exe[site] == 0xE8 && exe + site + 5 + *(int*)(exe + site + 1) == exe + target; };
    static const BYTE uv[] = { 0x8B, 0xAF, 0x50, 0x40, 0x01, 0x00 }, tell[] = { 0xBA, 0x0A, 0x03, 0x00, 0x00 }, size[] = { 0xBA + 0, 0x15, 0x03, 0x00, 0x00 };
    if (!cave || !callTo(0xd9987, 0x263810) || !callTo(0xf12ef, 0x2689c0) || memcmp(exe + 0x2737ad, uv, 6) || memcmp(exe + 0xf12e7, tell, 5) || memcmp(exe + 0xd9983, size + 1, 4)) { Log("cloth drawing patch skipped"); return; }
    o_send = (SendF)(exe + 0x263810); o_tell = (TellF)(exe + 0x2689c0); BYTE* second = cave + 16;
    if (PatchCall(exe + 0xd9987, (void*)H_Send, cave) && PatchCall(exe + 0xf12ef, (void*)H_Tell, second)) Log("cloth drawing patch in place");
}
extern "C" __declspec(dllexport) void Water_TestCloth(void* msg, int room) { if (room) { std::lock_guard<std::mutex> g(g_lookLock); g_room[*(unsigned*)msg] = true; } Dress(*(Msg*)msg); }
