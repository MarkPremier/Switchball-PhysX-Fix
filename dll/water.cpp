#include <unordered_map>
#include <unordered_set>
#include <array>
// PhysXLoader64.dll stand-in for Switchball HD: passes everything on to the real loader and adds the 2007 water.
#include "common.h"
#include "NxPhysics.h"
#include "NxStream.h"
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <map>
#include <sstream>
#include <fstream>

Settings g_set; std::mutex g_dropLock; std::vector<Drop> g_drops; std::vector<Globe> g_globes; std::string g_worldName, g_dir; HMODULE g_self;
LARGE_INTEGER g_dropTime; static FILE* g_log; static std::mutex g_logLock;
void Log(const char* f, ...) {
    std::lock_guard<std::mutex> l(g_logLock);
    if (!g_log) { g_log = _fsopen((g_dir + "log.txt").c_str(), "w", _SH_DENYWR); if (!g_log) return; }
    va_list a; va_start(a, f); fprintf(g_log, "[%9.3f] ", GetTickCount64() / 1000.0); vfprintf(g_log, f, a); fputc('\n', g_log); fflush(g_log); va_end(a);
}
void* PatchSlot(void** slot, void* fn) {
    DWORD o; if (!VirtualProtect(slot, 8, PAGE_READWRITE, &o)) return nullptr;
    void* was = *slot; *slot = fn; VirtualProtect(slot, 8, o, &o); return was;
}

// ---------------------------------------------------------------- level data
struct Box { NxVec3 c, r, u, f; NxVec3 lo, hi; };
struct Source {                                   // a tank or a water cannon with its emitter, drains and fluid
    bool cannon = false, open = false, locked = false; int id = 0, emitterId = 0;
    NxVec3 pos, tapPos, right, up, fwd, barrelPos, glassPos, ePos, eDir, eUp; float life = 10, floor = -1e9f; unsigned tick = 0; NxVec3 zlo, zhi; std::vector<Box> drains;
    NxActor *body = nullptr, *tap = nullptr, *barrel = nullptr, *glass = nullptr; NxJoint *slider = nullptr, *weld = nullptr; NxActor* held = nullptr;      // held: the player's ball in a manned cannon
    NxFluid* fluid = nullptr; NxFluidEmitter* em = nullptr; NxMat34 eLocal, aim, rest; /* aim: how the barrel is kept, rest: how the level points it */ float jet = 0; /* how fast its water leaves, if not cannonSpeed */ bool strayed = false, flowing = false, failed = false;
    std::vector<Drop> buf; std::vector<NxU32> ids, hit; std::vector<NxVec3> normal; std::map<NxU32, NxVec3> before; NxU32 n = 0; bool here = false, handOpen = false; NxBounds3 land; std::vector<NxBounds3> wood; int landAsk = 0; int saved = 0, leak6 = 0; bool rampCells = false; std::unordered_map<NxU32, NxVec3> was, safe; /* safe: last place on the right side of the walls */ std::vector<std::pair<unsigned long long, float>> floors; /* height of flat ground per 5 cm cube, 1e9: ask PhysX */ std::map<std::array<int, 3>, int> cells; /* was: where each drop was a step ago; cells: how many drops went through something solid there, -1 once that is beyond doubt */      /* land: planks that the water falls on */
};
struct Gear { NxVec3 pos, axis; float sign; NxActor* a = nullptr; NxMat34 rest; };
struct Wheel { int id = 0, target = 0; NxVec3 pos, axis, contact; NxActor* a = nullptr; NxMat34 rest; float speed = 0, angle = 0, sign = 0; bool on = false; int calm = 0, tell = 0; std::vector<Gear> gears; };
struct Fric { std::string name; float s, d, r, ns, nd; };
// A piece of wooden ramp that a cannon fills: its frame, and its floor along its own z axis as (z, y) points, read off the game's models.
struct Chute { NxVec3 p, r, u, f; int kind = 0; bool solid = false; };
static const std::vector<std::pair<float, float>> g_chuteFloor[3] = { { { -0.5f, 0.074f }, { 0.5f, 0.074f } }, { { -0.626f, 0.078f }, { -0.121f, 0.166f }, { 0.366f, 0.377f }, { 0.719f, 0.641f } }, { { -0.395f, 0.053f }, { -0.132f, 0.264f }, { 0.266f, 0.437f }, { 0.684f, 0.505f } } };
struct Thing { NxShape* q; NxBounds3 b; bool moves, on, stays; int wet; };      // something the mod makes solid for water, while there is water close to it
struct Level { std::vector<Chute> chutes; std::string name, world; std::vector<Source> src; std::vector<Wheel> wheels; std::vector<Fric> fric; std::vector<Globe> tubes; unsigned steps = 0; bool fricDone = false; std::vector<NxVec3> hard; /* where the level has fixed things that stop water */ std::vector<NxVec3> wood; /* fixed wood near a cannon that the level leaves open to water */ int woodDone = 0; std::vector<std::pair<NxVec3, int>> bulk; /* the things the level leaves open to water, 2: loose ones */ std::unordered_map<NxShape*, int> solid; std::vector<Thing> things; bool boxes = false, loose = false; /* the same once found; loose: some of them can move */ std::vector<NxVec3> crate; /* where wooden crates start */ std::vector<NxShape*> sunk; /* and their shapes */ };
static Level* g_level; static std::string g_pending; static std::mutex g_pendingLock; static bool g_havePending; static std::atomic<bool> g_wetLevel; bool WetLevel() { return g_wetLevel; }
static NxScene *g_scene, *g_next; static std::string g_slot; struct Watch { std::string what; NxVec3 p; }; static std::vector<Watch> g_watch;      // HD makes a new scene for every level
static NxPhysicsSDK* g_sdk; static std::atomic<bool> g_oldBall;      // g_oldBall: the 2007 ball was in this level, even if only for a moment

// 2007 marked hardly anything but floors and troughs as solid for water, so it ran straight through walls, kerbs, lamps, fences, crates and barrels. Here every object
// stops it (setting "objects"), but for the parts the mod's own water code works with. 0: leave open, 1: solid, 2: solid, and loose enough for water to push, 3: solid, thin and plain enough for a box.
static int Solid(const std::string& line) {
    size_t i = line.find("type=\""); if (i == std::string::npos) return 0; i += 6; std::string t = line.substr(i, line.find('"', i) - i);
    for (const char* k : { "TRENCH", "WATERTANK", "WATERCANNON_BARREL", "WATERWHEEL" }) if (t.rfind(k, 0) == 0 && t != "WATERWHEEL_STAND" && t != "WATERWHEEL_GENERATOR" && t != "WATERWHEEL_GEARWHEEL") return 0;
    for (const char* k : { "BAR_", "POLE", "NAIL_", "WIRE", "ENGINE_" }) if (t.rfind(k, 0) == 0) return 3;
    for (const char* k : { "BARREL_", "WOODCRATE_", "METALCRATE_", "STONEBALL_", "CANNONBALL_", "MAGNET_IN_ROPE", "PLANK_", "BOARD_" }) if (t.rfind(k, 0) == 0) return 2; return 1;
}
static bool LoadLevel(const std::string& slot, Level& L) {
    std::ifstream f(g_dir + slot + ".txt"); if (!f) return false;
    std::string line; auto V = [](std::istream& s) { NxVec3 v; s >> v.x >> v.y >> v.z; return v; };
    while (std::getline(f, line)) {
        std::istringstream s(line); std::string k; s >> k;
        if (k == "level") s >> L.name; else if (k == "world") s >> L.world;
        else if (k == "tank") { Source x; int o; s >> x.id; x.pos = V(s); s >> o; x.open = o != 0; x.tapPos = V(s); x.right = V(s); x.up = V(s); L.src.push_back(x); }
        else if (k == "tube") { int kind; s >> kind; NxVec3 p = V(s), r = V(s), u = V(s), f = r.cross(u); if (s && kind >= 2 && kind <= 4) L.tubes.push_back({ { r.x, r.y, r.z, u.x, u.y, u.z, f.x, f.y, f.z, p.x, p.y, p.z }, kind }); }
        else if (k == "cannon") { Source x; std::string b; x.cannon = true; s >> x.id; x.pos = V(s); s >> b; x.locked = b == "locked"; x.barrelPos = V(s); x.fwd = V(s); x.up = V(s); x.glassPos = V(s); L.src.push_back(x); }
        else if (k == "emitter" && !L.src.empty()) { Source& x = L.src.back(); s >> x.emitterId; x.ePos = V(s); x.eDir = V(s); x.eUp = V(s); s >> x.life; }
        else if (k == "drain" && !L.src.empty()) {
            Box b; b.c = V(s); b.r = V(s); b.u = V(s); b.f = V(s); NxVec3 h;
            for (int i = 0; i < 3; i++) h[i] = fabsf(b.r[i]) + fabsf(b.u[i]) + fabsf(b.f[i]);
            b.lo = b.c - h; b.hi = b.c + h; L.src.back().drains.push_back(b);
        }
        else if (k == "wheel") { Wheel w; s >> w.id; w.pos = V(s); w.axis = V(s); w.contact = V(s); s >> w.target; L.wheels.push_back(w); }
        else if (k == "gear" && !L.wheels.empty()) { Gear g; g.pos = V(s); g.axis = V(s); s >> g.sign; L.wheels.back().gears.push_back(g); }
        else if (k == "friction") { Fric r; s >> r.name >> r.s >> r.d >> r.r >> r.ns >> r.nd; L.fric.push_back(r); }
        if (!s && !s.eof()) Log("bad line in %s: %s", slot.c_str(), line.c_str());
    }
    if (std::ifstream v(g_dir + "levels\\" + L.name + ".vnl"); v) { NxVec3 at(0, 0, 0); bool still = false, plank = false; std::vector<NxVec3> trough, open; std::vector<std::pair<NxVec3, int>> bulk; std::vector<Chute> bits; while (std::getline(v, line)) {      // the level's own word on what stops water
        size_t i = line.find("pos_x=\""); if (i != std::string::npos) { size_t j = line.find("pos_y=\""), k = line.find("pos_z=\""); if (j == std::string::npos || k == std::string::npos) continue; at = NxVec3((float)atof(&line[i + 7]), (float)atof(&line[j + 7]), (float)atof(&line[k + 7])); still = false; plank = line.find("type=\"PLANK_") != std::string::npos || line.find("type=\"BOARD_") != std::string::npos; if (int k = Solid(line)) bulk.push_back({ at, k }); if (line.find("type=\"WOODCRATE_") != std::string::npos) L.crate.push_back(at); if (line.find("type=\"TRENCH") != std::string::npos) { trough.push_back(at); Chute c; c.p = at; auto w = [&](const char* k) { size_t m = line.find(k); return m == std::string::npos ? 0.f : (float)atof(&line[m + strlen(k)]); };
                c.r = NxVec3(w("right_x=\""), w("right_y=\""), w("right_z=\"")); c.u = NxVec3(w("up_x=\""), w("up_y=\""), w("up_z=\"")); c.f = NxVec3(w("forward_x=\""), w("forward_y=\""), w("forward_z=\"")); c.kind = line.find("TRENCH_SLOPE_UP") != std::string::npos ? 1 : line.find("TRENCH_SLOPE_DOWN") != std::string::npos ? 2 : line.find("TRENCH_BEND") != std::string::npos ? -1 : 0; bits.push_back(c); } }
        else if (!bits.empty() && bits.back().p == at && line.find("\"fluid_collision\" value=\"true\"") != std::string::npos) { bits.back().solid = true; if (still) L.hard.push_back(at); }
        else if (line.find("\"dynamic\" value=\"false\"") != std::string::npos) still = true; else if (still && line.find("\"fluid_collision\" value=\"true\"") != std::string::npos) L.hard.push_back(at); else if (still && plank && line.find("\"fluid_collision\" value=\"false\"") != std::string::npos) open.push_back(at);
    }
    // 2007 let water pass through most of the wood, also the posts under the ramp that Lava World 4's cannon fills, and whoever aims there sees it. So the wood within reach of a
    // cannon that turns stops water here. Not the planks that line a trough: those would change how its water runs.
    if (g_set.cannonWood > 0) for (const NxVec3& p : open) {
        bool in = false, lining = false; for (const Source& x : L.src) { NxVec3 d = p - x.pos; d.y = 0; in |= x.cannon && !x.locked && d.magnitude() < 16; }
        for (const NxVec3& t : trough) lining |= fabsf(p.x - t.x) < 0.75f && fabsf(p.z - t.z) < 0.75f && p.y > t.y - 0.1f && p.y < t.y + 1; if (in && !lining) L.wood.push_back(p);
    }
    // Not the posts right under a trough: some poke a little through its floor and would dam up the water.
    if (g_set.objects > 0) for (auto& p : bulk) { bool post = false; if (p.second == 3) for (const NxVec3& t : trough) post |= fabsf(p.first.x - t.x) < 0.6f && fabsf(p.first.z - t.z) < 0.6f && p.first.y > t.y - 0.7f && p.first.y < t.y + 0.5f; if (!post) L.bulk.push_back(p); }
    // (Only at the cannon's own height, and never under a tank: the first slope of Lava World 4's tank trough lies 8.6 below the cannon, was taken for a piece of the ramp, and let the tank's water through.)
    // The ramp that a cannon fills. 2007 took the water away right behind its wheel, where the pieces stop being solid for water; here it runs on to the end and off the level, so those pieces hold it too.
    if (g_set.cannonRamp > 0) {
        std::vector<Chute> run; for (const Chute& c : bits) { bool in = false; for (const Source& x : L.src) { NxVec3 d = c.p - x.pos; const bool level = fabsf(d.y) < 3; d.y = 0; if (x.cannon) in |= !x.locked && level && d.magnitude() < 12; } for (const Source& x : L.src) if (!x.cannon && (c.p - x.ePos).magnitude() < 2.5f) in = false; if (in && c.solid && c.kind >= 0) run.push_back(c); }
        for (size_t i = 0; i < run.size(); i++) for (const Chute& c : bits) { bool have = c.kind < 0 || c.solid || (c.p - run[i].p).magnitude() > 1.45f; for (const Chute& o : run) have |= o.p == c.p; if (!have) { run.push_back(c); L.wood.push_back(c.p); } }
        L.chutes = run; if (!run.empty()) Log("ramp for the cannon: %d pieces, water is kept in it", (int)run.size());
    }
    Log("%d fixed things in %s stop water", (int)L.hard.size(), L.name.c_str()); }
    // 2007 removed tank water in a box right under the end of the trough, and a spill box under the trough pokes through its floor there. No removal in that end zone: the water falls off the level.
    // Water cannons stood in a cage of such boxes, four units to each side, which made the jet vanish in mid-air. They get no removal at all down to the same depth.
    if (g_set.fall > 0) for (Source& x : L.src) if (x.cannon) { x.drains.clear(); x.floor = x.pos.y - g_set.fall; x.life = g_set.cannonLife; Log("cannon %d: water falls to %.1f", x.id, x.floor); }
    if (g_set.fall > 0) for (Source& x : L.src) if (!x.cannon && !x.drains.empty()) {
        Box low = x.drains[0]; for (const Box& b : x.drains) if (b.c.y < low.c.y) low = b;
        x.zlo = low.lo - NxVec3(1.7f, 0, 1.7f); x.zhi = low.hi + NxVec3(1.7f, 0, 1.7f); x.floor = low.c.y - g_set.fall; x.life += g_set.fallTime; Log("tank %d: water leaves the trough at (%.1f %.1f %.1f) and falls to %.1f", x.id, low.c.x, low.c.y, low.c.z, x.floor);
    }
    return !L.src.empty();
}
void LoadSettings() {
    g_set = Settings(); std::ifstream f(g_dir + "settings.ini"); std::string line;
    std::map<std::string, float*> m = {
#define S(x) {#x, &g_set.x}
        S(spacing), S(density), S(kernel), S(motionLimit), S(collDist), S(stiffness), S(viscosity), S(damping), S(staticRest), S(staticFric), S(dynRest), S(dynFric), S(push),
        S(tankRate), S(tankSpeed), S(tankRadius), S(cannonRate), S(cannonSpeed), S(cannonRadius), S(jetLow), S(tankLimit), S(forceCannon), S(tankDamping), S(tankSpacing), S(fall), S(fallTime), S(maxDrops), S(tapDamping), S(wheelSpeed), S(wheelDrops), S(contactRadius), S(draw), S(dropSize), S(enabled), S(packet), S(solid), S(sound), S(ripple), S(size07), S(bend07), S(blue07), S(cloth), S(rip), S(ripHold), S(ripMid), S(ripLate), S(ripEdge), S(ripSlow), S(ripWait), S(pin), S(fray), S(rope), S(real), S(spray), S(oldBall), S(shadows), S(cannonView), S(cannonHatch), S(cannonMouse), S(cannonPush), S(cannonLife), S(cannonRest), S(cannonBounce), S(cannonSplash), S(cannonWall), S(cannonWood), S(objects), S(puddle), S(cannonRamp), S(rampSpeed), S(cannonDrag), S(cannonSeep), S(cannonFric), S(plankSplash), S(plankHold), S(globe), S(cannonUp), S(cannonBack)
#undef S
    };
    while (std::getline(f, line)) { size_t e = line.find('='); if (e == std::string::npos || line[0] == ';') continue; std::string k = line.substr(0, e); while (!k.empty() && k.back() == ' ') k.pop_back(); auto i = m.find(k); if (i != m.end()) *i->second = (float)atof(line.c_str() + e + 1); }
    ReadMenu();
}
// Called from the fopen hook: remember which level the game is reading.
void NoteFile(const char* path) {
    if (!path) return; const char* b = path; for (const char* p = path; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
    size_t n = strlen(b); if (n < 5 || _stricmp(b + n - 4, ".vnl")) return;
    std::string s(b, n - 4); for (char& c : s) c = (char)tolower(c);
    std::lock_guard<std::mutex> l(g_pendingLock); g_pending = g_slot = s; g_havePending = true; g_watch.clear();
    { std::ifstream w(g_dir + s + ".txt"); std::string line, k; while (std::getline(w, line)) { std::istringstream t(line); t >> k; int id, o; NxVec3 v; if (k == "tank" && t >> id >> v.x >> v.y >> v.z) { g_watch.push_back({ "tank", v }); if (t >> o >> v.x >> v.y >> v.z) g_watch.push_back({ "tap", v }); } else if (k == "wheel" && t >> id >> v.x >> v.y >> v.z) g_watch.push_back({ "wheel", v }); else if (k == "gear" && t >> v.x >> v.y >> v.z) g_watch.push_back({ "gear", v }); } }
    g_wetLevel = BonusFile(path) && GetFileAttributesA((g_dir + s + ".txt").c_str()) != INVALID_FILE_ATTRIBUTES;      // HD's own version of the level stays as it is
}

// ---------------------------------------------------------------- game code (switchball.exe)
static BYTE* g_exe; static bool g_exeOk;
typedef unsigned (*FindPart)(void*, unsigned); typedef bool (*CannonUpdate)(void*, unsigned, float); typedef bool (*InputIs)(unsigned, unsigned);
typedef void* (*GetQueue)(); typedef void (*Post)(void*, unsigned, unsigned, void*, char);
static FindPart o_find; static CannonUpdate o_update; static InputIs o_input;
static unsigned g_hBarrel, g_hWaterBarrel, g_hStand, g_hWaterStand; static thread_local void* t_cannon;
struct WaterCannon { void* obj; bool held, down; unsigned seen; int state; }; static std::vector<WaterCannon> g_cannons; static std::mutex g_cannonLock;
static unsigned Crc(const char* s) { unsigned c = ~0u; for (; *s; s++) { c ^= (BYTE)*s; for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xEDB88320 & (0u - (c & 1))); } return ~c; }
static unsigned H_Find(void* self, unsigned hash) {
    unsigned r = o_find(self, hash);
    if (r == 0x10003 && hash == g_hStand && (r = o_find(self, g_hWaterStand)) != 0x10003) Log("water cannon stand is part %u", r);      // the part that turns left and right; the barrel on it only tips up and down
    if (r != 0x10003 && hash == g_hBarrel) { std::lock_guard<std::mutex> l(g_cannonLock); g_cannons.erase(std::remove_if(g_cannons.begin(), g_cannons.end(), [&](const WaterCannon& c) { return c.obj == self; }), g_cannons.end()); }   // a normal cannon now lives at this address
    if (r == 0x10003 && hash == g_hBarrel && (r = o_find(self, g_hWaterBarrel)) != 0x10003) {
        std::lock_guard<std::mutex> l(g_cannonLock); bool have = false; for (auto& c : g_cannons) if (c.obj == self) { have = true; c.held = false; c.state = -1; }
        if (!have) g_cannons.push_back({ self, false, false, 0, -1 });
        Log("water cannon object %p found, game id %d, barrel is part %u", self, *(int*)((BYTE*)self + 0x108), r);
    }
    return r;
}
static WaterCannon* CannonOf(void* o) { for (auto& c : g_cannons) if (c.obj == o) return &c; return nullptr; }
static unsigned g_stepNo;
static bool H_Update(void* self, unsigned a, float dt) {
    { std::lock_guard<std::mutex> l(g_cannonLock); WaterCannon* w = CannonOf(self); t_cannon = w ? self : nullptr;
      if (w) { w->seen = g_stepNo; int st = *(int*)((BYTE*)self + 0x1ac); if (st != w->state) { Log("water cannon %d state %d -> %d", *(int*)((BYTE*)self + 0x108), w->state, st); w->state = st; } if (st != 4) w->held = false; } }
    bool r = o_update(self, a, dt); t_cannon = nullptr; return r;
}
// HD looks along the barrel from 0.8 above and 1.5 behind it, so the globe hides the target. 2007 looked down from about 3.7 above and 4 behind
// with a narrower lens; the distance here shows the cannon as large as it was. Only while a water cannon is manned.
typedef void (*LookF)(void*, const float*, const float*); static LookF o_look;
static void H_Look(void* cam, const float* eye, const float* at) {
    if (!t_cannon || g_set.cannonView == 0) return o_look(cam, eye, at);
    float d[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] }, flat = sqrtf(d[0] * d[0] + d[2] * d[2]); if (flat < 0.01f) return o_look(cam, eye, at);
    float tilt = atan2f(d[1], flat) + atan2f(0.3f, 2.5f), c = cosf(tilt), s = sinf(tilt), hx = d[0] / flat, hz = d[2] / flat;      // the line from 0.8 up, 1.5 back to 0.5 up, 1 ahead
    auto point = [&](float up, float ahead, float* o, const float* from, float sign) { float h = ahead * c - up * s, v = ahead * s + up * c; o[0] = from[0] + sign * h * hx; o[1] = from[1] + sign * v; o[2] = from[2] + sign * h * hz; };
    float barrel[3], e[3], a[3]; point(0.8f, -1.5f, barrel, eye, -1); point(g_set.cannonUp, -g_set.cannonBack, e, barrel, 1); point(0.57f, 0, a, barrel, 1); o_look(cam, e, a);
}
// While a cannon is manned HD holds the ball 1.2 ahead of the barrel's middle, ready to be shot. A water cannon's water starts 0.65 ahead, so it
// burst on the ball and never reached anything. In 2007 the ball stays in the open hatch behind; the place is read off footage (6Zg90sw3wAw).
static const NxVec3 HATCH(0, -0.05f, 0.42f);      // in the barrel's own space, where +z is towards the player
typedef bool (*PlaceF)(void*, const float*, float, float); static PlaceF o_place;
static bool H_Place(void* body, const float* at, float a, float b) {
    BYTE* inst = t_cannon && g_set.cannonHatch ? *(BYTE**)((BYTE*)t_cannon + 8) : nullptr; unsigned part = inst ? *(unsigned*)((BYTE*)t_cannon + 0x1ec) : 0;
    if (!inst || part >= *(unsigned*)(inst + 0x60)) return o_place(body, at, a, b);
    void* parts = *(void**)(inst + 8); float p[3] = { at[0], at[1], at[2] }; ((void (*)(void*, float*, const float*, unsigned))(*(void***)parts)[0x90 / 8])(parts, p, &HATCH.x, part); return o_place(body, p, a, b);      // the game's own local to world
}
// HD turns the barrel by 0.001 per count of the mouse and stops at 0.25, so a modern mouse crosses the whole range in a few millimetres.
typedef bool (*AimF)(void*); static AimF o_aim;
static bool H_Aim(void* self) {
    float* turn = (float*)((BYTE*)self + 0x200); float was[2] = { turn[0], turn[1] }; bool r = o_aim(self);
    if (t_cannon) for (int i = 0; i < 2; i++) turn[i] = was[i] + (turn[i] - was[i]) * g_set.cannonMouse; return r;
}
// Replaces the cannon's two "fire pressed?" checks, button or key first and mouse second. A water cannon sprays while either is down and keeps the ball.
// The game calls a button 2 in the frame it goes down and 8 in every later frame until it is let go.
static bool H_Fire(unsigned action, unsigned state) {
    if (!t_cannon) return o_input(action, state);
    std::lock_guard<std::mutex> l(g_cannonLock); WaterCannon* w = CannonOf(t_cannon); if (!w) return o_input(action, state);
    bool now = o_input(action, 2) || (w->held && o_input(action, 8)); if (action == 0x295) { w->down = now; return false; }
    now |= w->down; if (now != w->held) { w->held = now; Log("water cannon: spray %s", now ? "on" : "off"); }
    return false;
}
static void SendGame(int id, bool on) {
    if (!g_exeOk) return;
    Post post = (Post)(g_exe + 0x3ad70); void* q = ((GetQueue)(g_exe + 0x25cb0))();
    post(q, (unsigned)id, on ? 0 : 1, nullptr, 0);
}
// HD keeps the water cannon's glass tank fixed, because stock levels use it as scenery. In 2007 it was a moving part made of GLASS.
// This sits on the name hash right before HD looks up an object's setup, and lends it the moving version in PhysX levels only.
typedef unsigned (*HashF)(const char*); static HashF o_hash; struct Body2007 { BYTE fixed, b; unsigned c, mat; float density; };
static BYTE* Resource(unsigned key) {             // the game's std::map of loaded setups: head at +0x10; left 0, right 0x10, nil 0x19, key 0x20, value 0x28
    BYTE* m = ((BYTE*(*)())(g_exe + 0x2c240))(); if (!m) return nullptr; BYTE *head = *(BYTE**)(m + 0x10), *n = *(BYTE**)(head + 8), *best = head;
    while (!n[0x19]) { if (*(unsigned*)(n + 0x20) >= key) { best = n; n = *(BYTE**)n; } else n = *(BYTE**)(n + 0x10); }
    return best != head && *(unsigned*)(best + 0x20) == key ? *(BYTE**)(best + 0x28) : nullptr;
}
struct Loan { const char* type; bool glass; BYTE* p; int shape; Body2007 body; };
static Loan g_loans[] = { { "ACTOR_SETUP_WATERCANNON_TANK", true }, { "ACTOR_SETUP_WATERTANK_TAP", false }, { "ACTOR_SETUP_WATERWHEEL_GEARWHEEL", false } };
static unsigned H_Hash(const char* name) {
    unsigned h = o_hash(name); if (strncmp(name, "ACTOR_SETUP_WATER", 17)) return h;
    for (auto& q : g_loans) {
        if (strcmp(name, q.type)) continue;
        BYTE* a = Resource(h); BYTE* p = a ? *(BYTE**)(a + 0x190) : nullptr; if (!p) { Log("%s not found", q.type); break; }
        int& shape = *(int*)(p + 0x44);
        auto put = [&](const Body2007& v) { p[0x4e] = v.fixed; p[0x4f] = v.b; *(unsigned*)(p + 0x54) = v.c; *(unsigned*)(p + 0x6c) = v.mat; *(float*)(p + 0x70) = v.density; };
        if (g_wetLevel && !q.glass && shape == 7) { q.p = p; q.shape = shape; shape = 5; Log("%s: HD has no shape for it, using its mesh in this level", q.type + 12); }      // 7 custom, 5 mesh
        else if (g_wetLevel && q.glass && p[0x4e]) {
            unsigned k = o_hash("PHYSIC_MATERIAL_GLASS"); BYTE* g = Resource(k); if (!g || *(float*)(g + 0x20) <= 0 || g[0x24]) { Log("GLASS surface not found, glass tank stays fixed"); break; }
            q.body = { p[0x4e], p[0x4f], *(unsigned*)(p + 0x54), *(unsigned*)(p + 0x6c), *(float*)(p + 0x70) }; q.p = p; put({ g[0x24], g[0x25], *(unsigned*)(g + 0x28), k, *(float*)(g + 0x20) }); Log("glass tank made movable for this level");
        } else if (!g_wetLevel && q.p == p) { if (q.glass) { if (!p[0x4e]) put(q.body); } else if (shape == 5) shape = q.shape; q.p = nullptr; Log("%s back to normal for a stock level", q.type + 12); }
        break;
    }
    return h;
}
// HD only brings object types to life that are on a list in its EXE. The 2007 water parts are not, so it draws them but makes no
// object and no body. In PhysX levels answer that one lookup with a plain scenery type; everything else still uses the real name.
static unsigned H_Kind(const char* name) {
    static const char* lost[] = { "WATERTANK", "WATERTANK_TAP", "WATERWHEEL", "WATERWHEEL_STAND", "WATERWHEEL_GENERATOR", "WATERWHEEL_GEARWHEEL" };
    if (g_wetLevel) for (auto n : lost) if (!strcmp(name, n)) { Log("%s: HD has no such object type, made as plain scenery", n); return o_hash("TRENCH"); }
    return o_hash(name);
}
// HD's sound system, once per frame. Its listener is at +0x1ac, the effects volume (0 to 100) at +8 of the game's settings.
typedef void (*AudioF)(void*); static AudioF o_audio;
static void H_Audio(void* self) {
    o_audio(self); BYTE* set = *(BYTE**)(g_exe + 0x438508); if (!set) return; float v = *(int*)(set + 8) / 100.f; const float* ear = (float*)((BYTE*)self + 0x1ac);
    static bool said; if (!said && g_level) { said = true; Log("game sound: effects volume %.2f, listener at (%.2f %.2f %.2f) facing (%.2f %.2f %.2f)", v, ear[6], ear[7], ear[8], ear[0], ear[1], ear[2]); }
    SoundFrame(ear, v < 0 ? 0 : v > 1 ? 1 : v);
}
// The stand-in may be more than 2 GB away, so go through a small jump next to the EXE.
static BYTE* Room() {
    BYTE* c = nullptr; for (BYTE* p = g_exe - 0x10000; p > g_exe - 0x70000000 && !c; p -= 0x10000) c = (BYTE*)VirtualAlloc(p, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    return c;
}
bool PatchCall(BYTE* site, void* fn, BYTE*& cave) {
    if (!cave) cave = Room();
    if (!cave) return false;
    cave[0] = 0x48; cave[1] = 0xB8; memcpy(cave + 2, &fn, 8); cave[10] = 0xFF; cave[11] = 0xE0;
    int rel = (int)(cave - (site + 5)); DWORD o; VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &o); memcpy(site + 1, &rel, 4); VirtualProtect(site + 1, 4, o, &o);
    FlushInstructionCache(GetCurrentProcess(), site, 5); return true;
}
static void PatchAll() {
    auto* nt = (IMAGE_NT_HEADERS*)(g_exe + ((IMAGE_DOS_HEADER*)g_exe)->e_lfanew); if (nt->OptionalHeader.SizeOfImage < 0x480000) { Log("unexpected switchball.exe size"); return; }
    auto callTo = [&](unsigned site, unsigned target) { return g_exe[site] == 0xE8 && g_exe + site + 5 + *(int*)(g_exe + site + 1) == g_exe + target; };
    void** vt = (void**)(g_exe + 0x35e1d0); static const BYTE post0[] = { 0 };
    bool ok = vt[3] == g_exe + 0x26a90 && vt[7] == g_exe + 0xd19d0 && callTo(0x27e3e, 0x263380) && callTo(0x27e51, 0x263380) && callTo(0x27e11, 0x25cb0); (void)post0;
    if (!ok) { Log("switchball.exe is a different version: water cannons and wheel switches are off"); return; }
    g_hBarrel = Crc("CANNON_BARREL"); g_hWaterBarrel = Crc("WATERCANNON_BARREL"); g_hStand = Crc("CANNON_STAND"); g_hWaterStand = Crc("WATERCANNON_STAND");
    o_find = (FindPart)vt[7]; o_update = (CannonUpdate)vt[3]; o_input = (InputIs)(g_exe + 0x263380);
    BYTE* cave = nullptr; if (!PatchCall(g_exe + 0x27e3e, (void*)H_Fire, cave) || !PatchCall(g_exe + 0x27e51, (void*)H_Fire, cave)) { Log("no room for the cannon patch"); return; }
    BYTE* cave2 = cave + 16; o_hash = (HashF)(g_exe + 0x3ca50); if (!callTo(0x881b2, 0x3ca50) || !callTo(0x88150 - 5, 0x2c240) || !PatchCall(g_exe + 0x881b2, (void*)H_Hash, cave2)) Log("glass tank patch skipped");
    BYTE *cave3 = cave + 32, *cave4 = cave + 32; if (!callTo(0x7b81e, 0x3ca50) || !callTo(0x7c98d, 0x3ca50) || !PatchCall(g_exe + 0x7b81e, (void*)H_Kind, cave3) || !PatchCall(g_exe + 0x7c98d, (void*)H_Kind, cave4)) Log("object type patch skipped");
    o_place = (PlaceF)(g_exe + 0xd4070); o_aim = (AimF)(g_exe + 0x28c30); BYTE* hold = nullptr;
    if (!callTo(0x28783, 0xd4070) || !callTo(0x28998, 0x28c30) || !PatchCall(g_exe + 0x28783, (void*)H_Place, hold) || !PatchCall(g_exe + 0x28998, (void*)H_Aim, hold += 16)) Log("cannon hatch and mouse patch skipped");
    void** look = (void**)(g_exe + 0x389e40 + 0xa8); static const BYTE lk[] = { 0xF2, 0x0F, 0x10, 0x02, 0xF2, 0x0F, 0x11, 0x81, 0x20, 0x01, 0, 0 };
    if (*look == g_exe + 0x727e0 && !memcmp(*look, lk, 12)) o_look = (LookF)PatchSlot(look, (void*)H_Look); else Log("cannon view patch skipped");
    PatchSlot(vt + 7, (void*)H_Find); PatchSlot(vt + 3, (void*)H_Update); g_exeOk = true; Log("game patches in place");
    void** av = (void**)(g_exe + 0x3cbef8 + 0xb0); static const BYTE load[] = { 0x48, 0x8B, 0x05, 0x23, 0x72, 0x12, 0x00 };      // the frame function reads the settings pointer used above
    if (*av == g_exe + 0x3112c0 && !memcmp(g_exe + 0x3112de, load, 7)) { o_audio = (AudioF)*av; PatchSlot(av, (void*)H_Audio); HookMusic((void**)(g_exe + 0x3cbef8 + 0x108), g_exe + 0x3127c0); } else Log("sound patch skipped");
    HookBonus(g_exe, cave + 48); HookCloth(g_exe, Room()); HookRope(g_exe, Room()); HookMenu(g_exe); HookShadow(g_exe, Room());
}

// ---------------------------------------------------------------- fluid
class Out : public NxUserOutputStream {
public:
    void reportError(NxErrorCode c, const char* m, const char* f, int l) override {
        static std::mutex x; static std::map<int, int> seen; std::lock_guard<std::mutex> g(x);          // HD itself triggers hundreds of these per step
        if (seen.size() < 60 && ++seen[l] <= 1) Log("PhysX message %d (further ones like it are left out): %s (%s:%d)", (int)c, m, f, l);
    }
    NxAssertResponse reportAssertViolation(const char* m, const char* f, int l) override { Log("PhysX assert: %s (%s:%d)", m, f, l); return NX_AR_CONTINUE; }
    void print(const char* m) override { Log("PhysX: %s", m); }
};
static NxMat34 Pose(const NxVec3& p, const NxVec3& dir, const NxVec3& up) {
    NxVec3 z = dir; z.normalize(); NxVec3 x = up.cross(z); x.normalize(); NxVec3 y = z.cross(x);
    NxMat34 m; m.M.setColumn(0, x); m.M.setColumn(1, y); m.M.setColumn(2, z); m.t = p; return m;
}
static void PatchGame() {
    static bool done; if (done) return; done = true;
    g_exe = (BYTE*)GetModuleHandleW(nullptr);
    char me[MAX_PATH]; GetModuleFileNameA(nullptr, me, MAX_PATH); const char* b = strrchr(me, '\\'); if (!b || _stricmp(b + 1, "switchball.exe")) { Log("host is %s: game patches skipped", me); return; }
    PatchAll();
}
// Players stop the jet of Cloud World 5's fixed cannon with a large crate, whose top is hardly lower than the jet was there, so half the water went over it. It now leaves lower in the barrel, 1.5 degrees
// downwards and somewhat faster, which brings it to the rails, 4.55 further on, at the same height as before.
static void Lower(Level& L) {
    for (Source& s : L.src) if (s.cannon && s.locked && g_set.jetLow > 0 && fabsf(s.eDir.y) < 0.1f) {
        const float reach = 4.55f, tip = 0.0262f, t0 = reach / g_set.cannonSpeed, t2 = t0 * t0 - (g_set.jetLow + reach * tip) / 4.905f; if (t2 < 0.01f) continue;
        NxVec3 d = s.eDir - NxVec3(0, tip, 0); d.normalize(); s.ePos.y -= g_set.jetLow; s.eUp = s.eUp - d * s.eUp.dot(d); s.eUp.normalize(); s.eDir = d; s.jet = reach / (sqrtf(t2) * sqrtf(1 - d.y * d.y)); Log("cannon %d: jet lowered by %.2f, speed %.1f, so that a crate can stop it", s.id, g_set.jetLow, s.jet);
    }
}
// That lower jet left at the bottom of the mouth. The user likes its path, so the barrel tips down around it until the middle of the mouth, 1.03 in front of the pivot and 0.05 over its axis, lies on the stream.
static NxMat34 Tipped(const Source& s, const NxMat34& rest) {
    if (!s.locked || s.jet <= 0) return rest; NxVec3 d = s.eDir; d.y = 0; d.normalize(); const float fwd = 1.03f, up = 0.05f, run = (rest.t - s.ePos).dot(d) + fwd, t = run / (s.jet * sqrtf(1 - s.eDir.y * s.eDir.y)), y = s.ePos.y + s.jet * s.eDir.y * t - 4.905f * t * t - rest.t.y;
    const float l = sqrtf(fwd * fwd + up * up); if (fabsf(y) >= l) return rest; const float turn = atan2f(up, fwd) - asinf(y / l); if (turn < 0 || turn > 0.35f) return rest;
    NxQuat q; q.fromAngleAxis(turn * 57.29578f, d.cross(NxVec3(0, -1, 0))); NxMat34 m = rest; m.M.multiply(NxMat33(q), rest.M); Log("cannon %d: barrel tipped down %.1f degrees, so that the water leaves from the middle", s.id, turn * 57.29578f); return m;
}
static void StartFluid(Source& s) {
    if (s.fluid || s.failed) return;
    NxFluidDesc d; const Settings& q = g_set;
    float speed = s.cannon ? s.jet > 0 ? s.jet : q.cannonSpeed : q.tankSpeed, rate = s.cannon ? q.cannonRate : q.tankRate;
    d.maxParticles = (NxU32)std::min(q.maxDrops, rate * s.life * 1.15f + 64);
    s.buf.assign(d.maxParticles, Drop()); s.ids.assign(d.maxParticles, 0); s.hit.assign(d.maxParticles, 0); s.normal.assign(d.maxParticles, NxVec3(0, 0, 0)); s.before.clear(); s.was.clear(); s.cells.clear(); s.rampCells = false; s.floors.clear(); s.n = 0;
    d.restParticlesPerMeter = s.cannon ? q.spacing : q.tankSpacing; d.restDensity = q.density; d.kernelRadiusMultiplier = q.kernel; d.motionLimitMultiplier = s.cannon ? q.motionLimit : q.tankLimit; d.collisionDistanceMultiplier = q.collDist;
    d.packetSizeMultiplier = (NxU32)q.packet; d.stiffness = q.stiffness; d.viscosity = q.viscosity; d.damping = s.cannon ? q.damping : q.tankDamping;
    d.restitutionForStaticShapes = s.cannon ? q.cannonBounce : q.staticRest;      /* without any bounce a jet straight against a wall ends up in the line between wall and floor, where nobody sees it */ d.dynamicFrictionForStaticShapes = s.cannon ? q.cannonFric : q.staticFric; d.restitutionForDynamicShapes = q.dynRest; d.dynamicFrictionForDynamicShapes = q.dynFric;
    d.simulationMethod = NX_F_SPH; d.collisionMethod = NX_F_STATIC | NX_F_DYNAMIC; d.collisionGroup = 10;
    d.flags = NX_FF_ENABLED;
    NxParticleData& w = d.particlesWriteData; w.numParticlesPtr = &s.n;
    w.bufferPos = &s.buf[0].x; w.bufferPosByteStride = sizeof(Drop); w.bufferVel = &s.buf[0].vx; w.bufferVelByteStride = sizeof(Drop);
    w.bufferLife = &s.buf[0].life; w.bufferLifeByteStride = sizeof(Drop); w.bufferDensity = &s.buf[0].density; w.bufferDensityByteStride = sizeof(Drop);
    w.bufferId = s.ids.data(); w.bufferIdByteStride = 4; w.bufferFlag = s.hit.data(); w.bufferFlagByteStride = 4; w.bufferCollisionNormal = &s.normal[0].x; w.bufferCollisionNormalByteStride = 12;
    NxFluidEmitterDesc e; e.relPose = Pose(s.ePos, s.eDir, s.eUp); e.type = NX_FE_CONSTANT_FLOW_RATE; e.shape = NX_FE_ELLIPSE; e.dimensionX = e.dimensionY = s.cannon ? q.cannonRadius : q.tankRadius;
    e.fluidVelocityMagnitude = speed; e.rate = rate; e.particleLifetime = s.life; e.randomAngle = s.cannon ? 0.03f : 0.05f; e.randomPos = NxVec3(0.02f, 0.02f, 0.02f); e.flags = 0;
    d.emitters.pushBack(e);
    s.fluid = g_scene->createFluid(d);
    if (!s.fluid) { s.failed = true; Log("fluid for %d refused (check %u)", s.id, d.checkValid()); return; }
    s.em = s.fluid->getEmitters()[0]; s.flowing = false;
    Log("fluid for %s %d ready, up to %u drops", s.cannon ? "cannon" : "tank", s.id, d.maxParticles);
}
static void StopFluid(Source& s) { if (s.fluid) { g_scene->releaseFluid(*s.fluid); s.fluid = nullptr; s.em = nullptr; s.n = 0; Log("fluid for %d removed", s.id); } }
static void Drain(Source& s) {
    if (!s.fluid || !s.n) return; static std::vector<NxU32> dead; dead.clear(); unsigned tick = s.tick++; const float crowd = s.n > 1900 ? std::max(0.25f, 1 - (s.n - 1900) / 900.f) : 1; const unsigned seep = (unsigned)std::max(1.f, g_set.cannonSeep * crowd * 120);      /* much water costs much time, so it fades sooner while someone sprays on and on */
    for (NxU32 i = 0; i < s.n; i++) {
        const Drop& p = s.buf[i]; NxVec3 v(p.x, p.y, p.z); if (s.cannon && p.vx * p.vx + p.vy * p.vy + p.vz * p.vz < g_set.cannonRest * g_set.cannonRest && (s.ids[i] * 2654435761u >> 16) % seep == tick % seep) { dead.push_back(s.ids[i]); continue; }      // landed: seeps away within cannonSeep seconds, or a cannon floods its platform
        if (s.floor > -1e8f) { if (v.y < s.floor) { dead.push_back(s.ids[i]); continue; } if (v.x > s.zlo.x && v.x < s.zhi.x && v.z > s.zlo.z && v.z < s.zhi.z) continue; }
        for (const Box& b : s.drains) if (v.x >= b.lo.x && v.y >= b.lo.y && v.z >= b.lo.z && v.x <= b.hi.x && v.y <= b.hi.y && v.z <= b.hi.z) {
            NxVec3 r = v - b.c; auto in = [&](const NxVec3& a) { return fabsf(r.dot(a)) <= a.dot(a); };
            if (in(b.r) && in(b.u) && in(b.f)) { dead.push_back(s.ids[i]); break; }
        }
    }
    if (dead.empty()) return;
    static std::vector<NxU32> fl; fl.assign(dead.size(), NX_FP_DELETE); NxParticleUpdateData u; u.numUpdates = (NxU32)dead.size(); u.bufferId = dead.data(); u.bufferIdByteStride = 4; u.bufferFlag = fl.data(); u.bufferFlagByteStride = 4;
    s.fluid->updateParticles(u);
}
// The game's PhysX also loses the ramp's own floor (user's recording: the water ran along under it), so the ramp's round inside holds the water here as well.
static float RampWall(float x) { static const float q[][2] = { { 0, 0 }, { 0.07f, 0.006f }, { 0.2f, 0.056f }, { 0.26f, 0.1f }, { 0.3f, 0.146f }, { 0.33f, 0.196f }, { 0.36f, 0.256f }, { 0.375f, 0.32f } }; x = fabsf(x); for (int i = 0; i < 7; i++) if (x < q[i + 1][0]) return q[i][1] + (x - q[i][0]) * (q[i + 1][1] - q[i][1]) / (q[i + 1][0] - q[i][0]); return 0.32f; }
// Distance to that inside along its normal: below -0.035 a drop is in the wood nearer to the outside, or under the ramp, and came from there.
static float RampGap(float h, float x, float* lean = nullptr) { float w = RampWall(x), k = (RampWall(fabsf(x) + 0.01f) - w) / 0.01f; if (lean) *lean = x < 0 ? -k : k; return (h - w) / sqrtf(1 + k * k); }
// Where a drop is in the cannon's ramp: height over its floor, and the directions along it (downhill) and out of it. margin widens it to the outside of the wood.
static bool InRamp(const Level& L, const NxVec3& p, float margin, float& h, float& across, NxVec3& along, NxVec3& out, NxVec3& side) {
    for (const Chute& c : L.chutes) {
        NxVec3 d = p - c.p; if (d.magnitudeSquared() > 2.3f) continue; float x = d.dot(c.r), y = d.dot(c.u), z = d.dot(c.f); const auto& q = g_chuteFloor[c.kind]; if (fabsf(x) > 0.42f + margin || z < q.front().first - margin || z > q.back().first + margin) continue;
        size_t k = 0; while (k + 2 < q.size() && z > q[k + 1].first) k++; float dz = q[k + 1].first - q[k].first, dy = q[k + 1].second - q[k].second; h = y - q[k].second - (z - q[k].first) * dy / dz; if (h < -0.1f - margin || h > 0.62f + margin) continue;
        along = c.f * dz + c.u * dy; along.normalize(); if (along.y > 0) along = -along; out = c.u * dz - c.f * dy; out.normalize(); side = c.r; across = x; return true;
    }
    return false;
}
static bool NearRamp(const Level& L, const NxVec3& p) { float h, x; NxVec3 a, b, c; return !L.chutes.empty() && InRamp(L, p, 0.2f, h, x, a, b, c); }
// In the 2007 footage of Lava World 4 the jet ends in the ramp as one piece, nothing flies over its rim, and the water runs off to the wheel. Here the round ramp turned the jet
// up and out again. So inside the ramp the jet's force goes into the wood: what moves across or up is slowed, and the water is kept running downhill.
static void Guide(Source& s, float dt) {
    if (!s.fluid || !s.cannon || !s.n || g_level->chutes.empty()) return; static std::vector<NxU32> id; static std::vector<NxVec3> dv; id.clear(); dv.clear(); const float k = std::min(g_set.cannonRamp, 2.f);
    for (NxU32 i = 0; i < s.n; i++) {
        Drop& p = s.buf[i]; float h, x; NxVec3 along, out, side; if (!InRamp(*g_level, NxVec3(p.x, p.y, p.z), 0.08f, h, x, along, out, side)) continue;
        if (fabsf(x) > 0.42f || h > 0.62f || h < -0.1f) {      // on the rim: tip it in
            float in = (x > 0 ? -1.f : 1.f) * NxVec3(p.vx, p.vy, p.vz).dot(side); if (h < 0.36f || h > 0.6f || in > 0.5f) continue; NxVec3 d = side * ((x > 0 ? -1.f : 1.f) * (0.5f - in) * 0.2f); p.vx += d.x; p.vy += d.y; p.vz += d.z; id.push_back(s.ids[i]); dv.push_back(d); continue; }
        float lean, gap = RampGap(h, x, &lean); if (gap < -0.035f) continue; NxVec3 v(p.vx, p.vy, p.vz); float a = v.dot(along), o = v.dot(out), c = v.dot(side); NxVec3 d = side * (-c * 0.3f * k); if (o > 0) d -= out * (o * 0.35f * k); else if (o < -2) d -= out * (o * 0.15f * k);
        if (a < 0) d -= along * (a * 0.12f * k); if (a < g_set.rampSpeed) d += along * ((g_set.rampSpeed - a) * 0.03f * k); else if (a > g_set.rampSpeed * 1.5f) d -= along * ((a - g_set.rampSpeed * 1.5f) * 0.1f * k);
        // its own floor and sides: where the drop is going, seen along the surface's normal
        NxVec3 w = v + d; w.y -= 9.81f * dt; NxVec3 n = out - side * lean; n.normalize(); float in = -w.dot(n);
        if (h < 0.34f && gap - in * dt < 0.012f) d += n * (in + std::min(1.5f, std::max(0.f, 0.012f - gap) * 25) - std::max(0.f, gap - 0.012f) / dt);
        p.vx += d.x; p.vy += d.y; p.vz += d.z; id.push_back(s.ids[i]); dv.push_back(d);
    }
    if (id.empty()) return; NxParticleUpdateData u; u.forceMode = NX_VELOCITY_CHANGE; u.numUpdates = (NxU32)id.size(); u.bufferId = id.data(); u.bufferIdByteStride = 4; u.bufferForce = &dv[0].x; u.bufferForceByteStride = 12; s.fluid->updateParticles(u);
}
// A jet against a wall or floor throws some of its drops back up as spray.
static void Splash(Source& s) {
    if (!s.fluid || !s.cannon || g_set.cannonSplash <= 0) return; static std::vector<NxU32> id; static std::vector<NxVec3> dv; id.clear(); dv.clear();
    for (NxU32 i = 0; i < s.n; i++) {
        if (!(s.hit[i] & NX_FP_COLLISION_WITH_STATIC)) continue; auto o = s.before.find(s.ids[i]); float len = s.normal[i].magnitude(); if (o == s.before.end() || len < 0.5f) continue;
        NxVec3 n = s.normal[i] / len; float in = -o->second.dot(n); if (in < 2.5f) continue; unsigned h = (s.ids[i] * 2654435761u) ^ (s.tick * 40503u); h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 13; if (h % 100 >= 22 || NearRamp(*g_level, NxVec3(s.buf[i].x, s.buf[i].y, s.buf[i].z))) continue;
        auto r = [&](int k) { return ((h >> k) & 255) / 127.5f - 1; }; NxVec3 v = n * (0.12f * in) + NxVec3(0, 0.22f * in * (1 + 0.6f * r(8)), 0) + NxVec3(r(16), 0, r(24)) * (0.14f * in); id.push_back(s.ids[i]); dv.push_back(v * g_set.cannonSplash);
    }
    if (id.empty()) return; NxParticleUpdateData u; u.forceMode = NX_VELOCITY_CHANGE; u.numUpdates = (NxU32)id.size(); u.bufferId = id.data(); u.bufferIdByteStride = 4; u.bufferForce = &dv[0].x; u.bufferForceByteStride = 12; s.fluid->updateParticles(u);
}
// PhysX's fluid sorts its space into cells, here 2.29 wide, and in the game one of them let the jet straight through the logs in front of Cave World 5's
// cannon, from x 6.857 on, while the next cell held. So look ahead along each fast drop's path and turn it round at a wall or hold it on a floor, whatever its cell knows.
static bool Hard(Level& L, NxShape* q) { int g = q->getGroup(); if (g == 0 || g == 12 || L.solid.count(q)) return true; NxActor* a = &q->getActor(); if (g != 6 || a->isDynamic()) return false; NxVec3 p = a->getGlobalPosition(); for (const NxVec3& h : L.hard) if ((p - h).magnitudeSquared() < 0.0025f) return true; return false; }
static bool Pushed(NxShape* q) { int g = q->getGroup(); if (g == 13 || g == 12 || g == 7) return true; if (!g_level) return false; auto i = g_level->solid.find(q); return i != g_level->solid.end() && i->second == 2; }
static std::array<int, 3> CellOf(const NxVec3& p) { const float w = g_set.kernel / g_set.spacing * g_set.packet; return { (int)floorf(p.x / w), (int)floorf(p.y / w), (int)floorf(p.z / w) }; }
// The raycasts ask for the face's normal: the plain one is smoothed over a mesh's corners, leans 40 degrees on a flat deck and threw the water sideways.
static void Wall(Source& s, float dt) {
    if (!s.fluid || !s.cannon || !s.n || g_set.cannonWall <= 0) return; static std::vector<NxU32> id; static std::vector<NxVec3> dv; id.clear(); dv.clear(); const NxU32 mask = (1 << 0) | (1 << 6) | (1 << 12) | (g_level->solid.empty() ? 0 : (1 << 1) | (1 << 2) | (1 << 3) | (1 << 8) | (1 << 9) | (1 << 17) | (1 << 18) | (1 << 20)); static std::unordered_map<NxU32, NxVec3> now; now.clear();
    const bool all = g_set.cannonWall >= 2 || s.locked;      // a fixed cannon always wets the same few things, and in Cloud World 5 the game's PhysX lets its water through them: no waiting for the first leak there
    if (!all && s.tick % 2) for (NxU32 i = 0; i < s.n; i++) {      // who went through something? every second step, and only what moves
        NxVec3 p(s.buf[i].x, s.buf[i].y, s.buf[i].z); now[s.ids[i]] = p; auto o = s.was.find(s.ids[i]); if (o == s.was.end()) continue; NxVec3 d = p - o->second; float len = d.magnitude(); if (len < 0.02f || len > 0.5f || s.cells[CellOf(p)] < 0) continue;
        NxRaycastHit h; NxShape* q = g_scene->raycastClosestShape(NxRay(o->second, d / len), NX_STATIC_SHAPES, h, mask, len, NX_RAYCAST_SHAPE | NX_RAYCAST_IMPACT | NX_RAYCAST_DISTANCE); if (!q || h.distance > len - 0.003f || !Hard(*g_level, q)) continue;
        auto key = CellOf(h.worldImpact); int& c = s.cells[key]; if (c >= 0 && ++c >= 15) { c = -1; NxVec3 a = q->getActor().getGlobalPosition(); Log("cannon %d: PhysX lets water through solid things around (%.2f %.2f %.2f), cell %d %d %d, last one at (%.2f %.2f %.2f) in group %d; the mod stops it there", s.id, h.worldImpact.x, h.worldImpact.y, h.worldImpact.z, key[0], key[1], key[2], a.x, a.y, a.z, q->getGroup()); }
    }
    if (s.tick % 2) s.was.swap(now); if (s.tick % 240 == 0) for (auto& c : s.cells) if (c.second > 0) c.second = c.second / 2;      // a stray drop now and then means nothing, a steady trickle does
    if (!s.rampCells) { s.rampCells = true; for (const Chute& c : g_level->chutes) for (int k = 0; k < 27; k++) s.cells[CellOf(c.p + NxVec3((k % 3 - 1) * 0.7f, (k / 3 % 3 - 1) * 0.7f, (k / 9 - 1) * 0.7f))] = -1; }
    bool lost = all; for (auto& c : s.cells) lost |= c.second < 0; if (!lost) return;
    static std::unordered_map<NxU32, NxVec3> safe; safe.clear(); static std::map<NxActor*, std::pair<NxVec3, NxVec3>> knocks; knocks.clear();
    for (NxU32 i = 0; i < s.n; i++) {
        const Drop& p = s.buf[i]; { float h, x; NxVec3 a, b, c; if (!g_level->chutes.empty() && InRamp(*g_level, NxVec3(p.x, p.y, p.z), 0, h, x, a, b, c) && h < 0.34f && fabsf(x) < 0.37f && RampGap(h, x) > -0.035f) continue; }      // Guide holds these
        NxVec3 v(p.vx, p.vy - 9.81f * dt, p.vz); float len = v.magnitude(); if (len < 0.02f) continue; const bool slow = len < 3; const float ahead = dt * (slow ? 2.5f : 1.5f);
        if (!all) { auto in = [&](const NxVec3& q) { auto c = s.cells.find(CellOf(q)); return c != s.cells.end() && c->second < 0; }; NxVec3 a(p.x, p.y, p.z); if (!in(a) && !in(a + v * ahead)) continue; }
        NxVec3 k(0, 0, 0), at(p.x, p.y, p.z), from = at; { auto o = s.safe.find(s.ids[i]); if (o != s.safe.end() && (o->second - at).magnitudeSquared() < 0.09f) from = o->second; } bool clear = true; unsigned e = (s.ids[i] * 2654435761u) ^ (s.tick * 40503u); e ^= e >> 15; e *= 0x2C1B3C6Du; e ^= e >> 13; bool any = false; const bool ramp = NearRamp(*g_level, at);
        const bool look = !slow || (s.ids[i] + s.tick) % 2; NxVec3 u = v;
        // Slow water under a face that leans over the floor, like the foot of Cloud World 5's corner boards: pushed along that face's normal it went into the floor, which sent it back up into the wood. Push it straight away instead.
        auto flat = [&](NxVec3 n) { if (slow && n.y < -0.05f && n.y > -0.85f) { n.y = 0; n.normalize(); } return n; };
        // Already behind something? Along a curved wall the face that is hit first can have the drop in front of it while the next one does not, and a place inside the wood counted as safe.
        if (look && (at - from).magnitudeSquared() > 1e-8f) { NxVec3 way = at - from; const float far_ = way.magnitude(); NxRaycastHit h; NxShape* q = g_scene->raycastClosestShape(NxRay(from, way / far_), NX_STATIC_SHAPES, h, mask, far_, NX_RAYCAST_SHAPE | NX_RAYCAST_IMPACT | NX_RAYCAST_FACE_NORMAL);
            if (q && Hard(*g_level, q)) { NxVec3 n = h.worldNormal; if (n.dot(way) > 0) n = -n; const float gap = (at - h.worldImpact).dot(n); if (gap < 0) { clear = false; n = flat(n); NxVec3 d = n * (std::min(1.5f, -gap / dt * 0.3f) + std::max(0.f, -v.dot(n))); k += d; v += d; u = v; any = true; } } }
        if (look) for (int turn = 0; turn < 4; turn++) {      // u: where it would go; a floor it only skims must not hide the wall behind      // slow ones every second step;      // where a wall meets a floor one turn leads to the next
            const float ul = u.magnitude(); if (ul < 0.02f) break; const NxVec3 to = at + u * (ahead + 0.03f / ul), way = to - from; const float far_ = way.magnitude(); if (far_ < 1e-4f) break; NxRay r(from, way / far_); NxRaycastHit h; NxShape* q = g_scene->raycastClosestShape(r, g_level->loose ? NX_ALL_SHAPES : NX_STATIC_SHAPES, h, mask, far_, NX_RAYCAST_SHAPE | NX_RAYCAST_IMPACT | NX_RAYCAST_FACE_NORMAL | NX_RAYCAST_DISTANCE); if (!q) break;
            int g = q->getGroup(); if (!Hard(*g_level, q)) break; NxVec3 n = h.worldNormal; const float gap = (at - h.worldImpact).dot(n), in = -v.dot(n), room = gap - 0.01f; if (gap < 0) clear = false; const float back = gap < 0 ? std::min(1.5f, -gap / dt * 0.3f) : 0; /* squeezed behind the face: back out */ const float un = -u.dot(n); if (un > 0) u += n * un; else if (back <= 0) break; if (in < 0.01f - back || room > in * ahead) continue; if (g == 6) s.leak6++;      // room: how far it still is to the surface
            NxActor& body = q->getActor(); if (body.isDynamic() && (q->isBox() || q->isSphere())) break; /* Bodies has these */ NxVec3 d = n * (back + (in < 0.5f ? in - std::max(0.f, room) / dt * 0.5f : in * (ramp ? 1 : 1 + g_set.cannonBounce))); if (d.dot(n) <= 0) continue; if (const NxVec3 f = flat(n); f.y != n.y) d = f * std::max(d.magnitude(), -v.dot(f));
            if (!ramp && in >= 2.5f && e % 100 < 22) { auto f = [&](int b) { return ((e >> b) & 255) / 127.5f - 1; }; d += (n * (0.12f * in) + NxVec3(0, 0.22f * in * (1 + 0.6f * f(8)), 0) + NxVec3(f(16), 0, f(24)) * (0.14f * in)) * g_set.cannonSplash; }
            if (body.isDynamic() && Pushed(q)) { auto& j = knocks[&body]; j.first -= d; j.second += (at - body.getCMassGlobalPosition()).cross(-d); }
            k += d; v += d; u = v; len = v.magnitude(); any = true;
        }
        safe[s.ids[i]] = look && clear ? at : from;
        if (v.y < 0.5f && v.y > -3) {      // skims along a floor that its cell has lost: hold it up, or the water around it presses it through, and brake it as a floor does
            auto bit = [](float x) { return (unsigned long long)((int)floorf(x * 20) & 0xFFFFF); }; const unsigned long long place = bit(p.x) | bit(p.y) << 20 | bit(p.z) << 40; if (s.floors.empty()) s.floors.assign(65536, { ~0ull, -1e9f });
            auto& kept = s.floors[(place * 0x9E3779B97F4A7C15ull) >> 48]; if (kept.first != place) kept = { place, -1e9f }; float& top = kept.second;      // a fixed size: a growing table stopped the game for 30 ms now and then while water fell past the platform
            if (top == -1e9f) { NxRaycastHit h; NxShape* q = g_scene->raycastClosestShape(NxRay(NxVec3(p.x, p.y, p.z), NxVec3(0, -1, 0)), NX_STATIC_SHAPES, h, mask, 0.07f, NX_RAYCAST_SHAPE | NX_RAYCAST_IMPACT | NX_RAYCAST_FACE_NORMAL); top = !q || !Hard(*g_level, q) ? -1e8f : h.worldNormal.y > 0.999f ? h.worldImpact.y : 1e9f; }
            float gap = p.y - top; if (top > 1e8f || gap < -0.01f) { NxRaycastHit h; NxShape* q = g_scene->raycastClosestShape(NxRay(NxVec3(p.x, p.y, p.z), NxVec3(0, -1, 0)), NX_STATIC_SHAPES, h, mask, 0.02f, NX_RAYCAST_SHAPE | NX_RAYCAST_DISTANCE); gap = q && Hard(*g_level, q) ? h.distance : 1; }
            if (gap < 0.02f) { float want = (0.012f - gap) * 25; if (v.y < want) { k += NxVec3(-v.x * g_set.cannonDrag, want - v.y, -v.z * g_set.cannonDrag); any = true; } }
        }
        if (!any) continue;
        id.push_back(s.ids[i]); dv.push_back(k);
    }
    s.safe.swap(safe); for (auto& j : knocks) { float f = g_set.push * g_set.cannonPush, m = j.second.first.magnitude() * f, cap = j.first->getMass() * 0.8f; if (m > cap) f *= cap / m; j.first->addForce(j.second.first * f, NX_IMPULSE); j.first->addTorque(j.second.second * f, NX_IMPULSE); }
    if (id.empty()) return; s.saved += (int)id.size(); NxParticleUpdateData u; u.forceMode = NX_VELOCITY_CHANGE; u.numUpdates = (NxU32)id.size(); u.bufferId = id.data(); u.bufferIdByteStride = 4; u.bufferForce = &dv[0].x; u.bufferForceByteStride = 12; s.fluid->updateParticles(u);
}
// Where Cave World 5's trough ends the water falls on three planks, 0.06 apart. A drop has no width for PhysX, so nearly the whole stream
// went down one of those gaps. Here it lands as if it had: the fall turns into spread and some spray, and then it finds its own way through.
static void Land(Source& s) {
    if (!s.fluid || s.cannon || !s.n || s.floor < -1e8f || g_set.plankSplash <= 0) return;
    if (!s.landAsk) {
        s.landAsk = 1; s.land.setEmpty(); int planks = 0; const float top = s.floor + g_set.fall + 0.25f; NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors();
        for (NxU32 k = 0; k < n; k++) {
            if (a[k]->getNbShapes() != 1 || a[k]->getShapes()[0]->getGroup() != 12) continue; NxBounds3 b; a[k]->getShapes()[0]->getWorldBounds(b);
            if (b.max.y - b.min.y > 0.2f || b.min.y < top - 0.15f || b.max.y > top + 0.25f || b.min.x > s.zhi.x || b.max.x < s.zlo.x || b.min.z > s.zhi.z || b.max.z < s.zlo.z) continue; s.land.combine(b); s.wood.push_back(b); planks++;
        }
        if (planks) Log("tank %d: water lands on %d planks, (%.2f %.2f) to (%.2f %.2f) at %.2f", s.id, planks, s.land.min.x, s.land.min.z, s.land.max.x, s.land.max.z, s.land.max.y);
    }
    if (s.land.isEmpty()) return; static std::vector<NxU32> id; static std::vector<NxVec3> dv; id.clear(); dv.clear(); const NxBounds3& L = s.land;
    for (NxU32 i = 0; i < s.n; i++) {
        const Drop& p = s.buf[i]; if (p.y > L.max.y + 0.06f || p.y < L.max.y - 0.03f || p.x < L.min.x || p.x > L.max.x || p.z < L.min.z || p.z > L.max.z) continue;
        if (p.vy > -1.2f) {     // already landed: over a gap this narrow some of the water holds together and runs on to the next plank
            if (p.vy > 0.05f || p.y > L.max.y + 0.02f || p.vx * p.vx + p.vz * p.vz < 0.09f || ((s.ids[i] * 2246822519u >> 12) & 1023) >= g_set.plankHold * 1024) continue; bool on = false; for (const NxBounds3& b : s.wood) on |= p.x >= b.min.x && p.x <= b.max.x && p.z >= b.min.z && p.z <= b.max.z;
            if (!on) { dv.push_back(NxVec3(0, 0.12f - p.vy, 0)); id.push_back(s.ids[i]); } continue;
        }
        unsigned h = (s.ids[i] * 2654435761u) ^ (s.tick * 40503u); h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 13; auto r = [&](int k) { return ((h >> k) & 255) / 255.0f; };
        float in = -p.vy, len = sqrtf(p.vx * p.vx + p.vz * p.vz); NxVec3 on = len > 0.05f ? NxVec3(p.vx / len, 0, p.vz / len) : NxVec3(1, 0, 0), side(-on.z, 0, on.x);
        const float k = g_set.plankSplash; float up = r(0) < 0.35f ? k * (0.15f + 0.35f * r(8)) : 0.03f;      // three in ten jump, the rest run along the wood
        dv.push_back(NxVec3(0, in * (1 + up), 0) + side * (k * in * 0.45f * (2 * r(16) - 1)) + on * (k * in * 0.3f * (r(24) - 0.35f))); id.push_back(s.ids[i]);
    }
    if (id.empty()) return; NxParticleUpdateData u; u.forceMode = NX_VELOCITY_CHANGE; u.numUpdates = (NxU32)id.size(); u.bufferId = id.data(); u.bufferIdByteStride = 4; u.bufferForce = &dv[0].x; u.bufferForceByteStride = 12; s.fluid->updateParticles(u);
}
// Software fluids in 2.8.4 never push bodies back, whatever the response setting. So hand over what each drop lost.
static int g_hits, g_pushed;
// The fixed cannon of Cloud World 5 hits a large crate near its top edge. Its water neither tips nor shoves the crate that a player has put there: at most it presses on it.
static void Steady(const Source& s, NxActor* b, NxVec3& J, NxVec3& T) {
    if (!s.locked) return; NxBoxShape* q = b->getNbShapes() == 1 ? b->getShapes()[0]->isBox() : nullptr; if (!q) return; NxVec3 h = q->getDimensions(); if (std::min(h.x, std::min(h.y, h.z)) < 0.4f) return;
    float most = b->getMass() * 9.81f / 120 * 0.1f, m = J.magnitude(); if (m > most) J *= most / m; T = NxVec3(0, 0, 0);
}
static void Push(Source& s) {
    if (!s.fluid) return; const float r = g_set.spacing / g_set.tankSpacing, push = g_set.push * (s.cannon ? g_set.cannonPush : r * r * r); /* tank drops are larger, so each carries more */ static std::vector<NxU32> wet; wet.clear(); static std::map<NxU32, NxVec3> now; now.clear();
    for (NxU32 i = 0; i < s.n; i++) { now[s.ids[i]] = NxVec3(s.buf[i].vx, s.buf[i].vy, s.buf[i].vz); if (s.hit[i] & NX_FP_COLLISION_WITH_DYNAMIC) wet.push_back(i); }
    if (!wet.empty() && g_set.push > 0) {
        NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); NxBounds3 all; all.setEmpty(); g_hits += (int)wet.size();
        for (NxU32 i : wet) all.include(NxVec3(s.buf[i].x, s.buf[i].y, s.buf[i].z)); all.fatten(0.15f);
        for (NxU32 k = 0; k < n; k++) {
            NxActor* b = a[k]; if (!b->isDynamic() || b->readBodyFlag(NX_BF_KINEMATIC) || !b->getNbShapes()) continue; if (!Pushed(b->getShapes()[0])) continue;
            NxBounds3 bb; bb.setEmpty(); for (NxU32 q = 0; q < b->getNbShapes(); q++) { NxBounds3 t; b->getShapes()[q]->getWorldBounds(t); bb.combine(t); } if (!bb.intersects(all)) continue;
            NxVec3 J(0, 0, 0), T(0, 0, 0), c = b->getCMassGlobalPosition(); NxBounds3 zone = bb; zone.fatten(0.12f);
            for (NxU32& i : wet) { if (i == ~0u) continue; NxVec3 p(s.buf[i].x, s.buf[i].y, s.buf[i].z); if (!zone.contain(p)) continue;
                auto o = s.before.find(s.ids[i]); if (o == s.before.end()) continue; NxVec3 d = o->second - now[s.ids[i]]; float len = s.normal[i].magnitude(); if (len > 0.5f) { NxVec3 nn = s.normal[i] / len; float k2 = -d.dot(nn); if (k2 <= 0) continue; d = nn * -k2; }
                NxVec3 j = d * push; J += j; T += (p - c).cross(j); i = ~0u; }
            if (J.magnitudeSquared() < 1e-10f) continue; float cap = b->getMass() * 0.8f, m = J.magnitude(); if (m > cap) { J *= cap / m; T *= cap / m; } Steady(s, b, J, T); b->addForce(J, NX_IMPULSE); b->addTorque(T, NX_IMPULSE); g_pushed++;
        }
    }
    s.before.swap(now);
}
// The lost cells of Wall() let water through moving things as well: in Cloud World 5 the fixed cannon's jet went straight through the Airball on the rails and hardly
// moved it. A drop inside the ball or a crate is one that PhysX missed: turn it away and hand over its push, as Push does for the others. Runs after Push.
static int g_through;
static void Bodies(Source& s, float dt) {
    if (!s.fluid || !s.n || g_set.cannonWall <= 0 || g_set.push <= 0) return; const float rr = g_set.spacing / g_set.tankSpacing, push = g_set.push * (s.cannon ? g_set.cannonPush : rr * rr * rr), skin = 0.03f;
    static std::vector<NxU32> id; static std::vector<NxVec3> dv; id.clear(); dv.clear(); NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); NxBounds3 all; all.setEmpty(); bool have = false;
    for (NxU32 k = 0; k < n; k++) {
        NxActor* b = a[k]; if (!b->isDynamic() || b == s.held || b->readBodyFlag(NX_BF_KINEMATIC) || b->getNbShapes() != 1) continue; NxShape* q = b->getShapes()[0]; NxCollisionGroup g = q->getGroup(); if (!Pushed(q)) continue;
        const NxSphereShape* ball = q->isSphere(); const NxBoxShape* box = q->isBox(); if (!ball && !box) continue; if (!have) { have = true; for (NxU32 i = 0; i < s.n; i++) all.include(NxVec3(s.buf[i].x, s.buf[i].y, s.buf[i].z)); }
        NxBounds3 bb; q->getWorldBounds(bb); if (!bb.intersects(all)) continue; const NxMat34 m = q->getGlobalPose(); const float r = ball ? ball->getRadius() : 0; const NxVec3 h = box ? box->getDimensions() : NxVec3(0, 0, 0), c = b->getCMassGlobalPosition(), lin = b->getLinearVelocity(), ang = b->getAngularVelocity(); NxVec3 J(0, 0, 0), T(0, 0, 0); int got = 0;
        for (NxU32 i = 0; i < s.n; i++) {
            NxVec3 p(s.buf[i].x, s.buf[i].y, s.buf[i].z); if (!bb.contain(p) || (s.hit[i] & NX_FP_COLLISION_WITH_DYNAMIC)) continue; NxVec3 v(s.buf[i].vx, s.buf[i].vy, s.buf[i].vz), w = v - lin - ang.cross(p - c), nn; float deep;
            if (ball) { NxVec3 o = p - m.t; float l = o.magnitude(); deep = r - l; if (deep < skin) continue; float ww = w.magnitudeSquared(), ow = o.dot(w); if (ww > 0.01f) { float back = (ow + sqrtf(std::max(0.f, ow * ow - ww * (l * l - r * r)))) / ww; o -= w * std::min(back, 0.1f); } /* where it came in */ nn = o; if (nn.magnitude() < 1e-4f) continue; nn.normalize(); }
            else { NxVec3 o; m.M.multiplyByTranspose(p - m.t, o); NxVec3 lw; m.M.multiplyByTranspose(w, lw); float best = 1e9f; int ax = -1; deep = 1e9f; for (int d = 0; d < 3; d++) { float in = h[d] - fabsf(o[d]); deep = std::min(deep, in); if (fabsf(lw[d]) < 0.05f) continue; float t = (h[d] - o[d] * (lw[d] > 0 ? -1.f : 1.f)) / fabsf(lw[d]); if (t < best) { best = t; ax = d; } } if (deep < skin || ax < 0) continue; NxVec3 e(0, 0, 0); e[ax] = lw[ax] > 0 ? -1.f : 1.f; nn = m.M * e; }
            float in = -w.dot(nn); if (in <= 0) continue; float stop = in * (1 + g_set.dynRest); NxVec3 j = nn * (-stop * push); J += j; T += (p - c).cross(j); got++;
            NxVec3 d = nn * (stop + std::min(1.5f, deep / dt * 0.25f)); id.push_back(s.ids[i]); dv.push_back(d); s.before[s.ids[i]] = v + d; s.hit[i] |= NX_FP_COLLISION_WITH_DYNAMIC;
        }
        if (!got) continue; static unsigned told = 0; if (!g_through || g_level->steps - told > 600) { told = g_level->steps; Log("%s %d: PhysX lets water through %s at (%.2f %.2f %.2f); the mod stops it there", s.cannon ? "cannon" : "tank", s.id, g == 7 ? "the ball" : "a moving thing", c.x, c.y, c.z); } g_through += got;
        float cap = b->getMass() * 0.8f, mag = J.magnitude(); if (mag > cap) { J *= cap / mag; T *= cap / mag; } Steady(s, b, J, T); b->addForce(J, NX_IMPULSE); b->addTorque(T, NX_IMPULSE);
    }
    if (id.empty()) return; NxParticleUpdateData u; u.forceMode = NX_VELOCITY_CHANGE; u.numUpdates = (NxU32)id.size(); u.bufferId = id.data(); u.bufferIdByteStride = 4; u.bufferForce = &dv[0].x; u.bufferForceByteStride = 12; s.fluid->updateParticles(u);
}
// ---------------------------------------------------------------- finding the game's bodies
static void Describe(const char* what, int id, NxActor* a) {
    NxVec3 p = a->getGlobalPosition(); bool dyn = a->isDynamic(); NxShape* sh = a->getNbShapes() ? a->getShapes()[0] : nullptr;
    Log("found %s %d: (%.2f %.2f %.2f) %s%s mass %.3f, %u shapes, group %d, material %d", what, id, p.x, p.y, p.z, dyn ? "moving" : "fixed", dyn && a->readBodyFlag(NX_BF_KINEMATIC) ? " kinematic" : "", dyn ? a->getMass() : 0.f, a->getNbShapes(), sh ? (int)sh->getGroup() : -1, sh ? (int)sh->getMaterial() : -1);
}
// Bodies the game has made since the last step, with the pose the level gives them. After a lost ball the game makes every part anew;
// they have to be found at once and by that pose, before gravity or a saved position has moved them.
static std::map<NxActor*, NxMat34> g_born; static std::mutex g_bornLock;
static NxMat34 PoseOf(NxActor* a) { { std::lock_guard<std::mutex> l(g_bornLock); auto it = g_born.find(a); if (it != g_born.end()) return it->second; } return a->getGlobalPose(); }
static bool Near(const NxVec3& a, const NxVec3& b, float r = 0.06f) { return (a - b).magnitudeSquared() < r * r; }
static void Nearby(const char* what, int id, const NxVec3& p, float r) {
    Log("MISSING %s %d, expected at (%.2f %.2f %.2f); bodies close by:", what, id, p.x, p.y, p.z); NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); int k = 0;
    for (NxU32 i = 0; i < n && k < 12; i++) if (Near(a[i]->getGlobalPosition(), p, r) && (a[i]->isDynamic() || !a[i]->getNbShapes() || a[i]->getShapes()[0]->getGroup() != 6)) { /* fixed group 6 is small scenery */ Describe("  near", id, a[i]); k++; } Log("  %d of %u bodies in the level", k, n);
}
static void SetSliding(Source& s) {
    // The plate slides 0.23 to each side of the outlet; its hole sits over the outlet at the far end.
    NxMat34 pose = PoseOf(s.tap); bool open = s.here ? s.handOpen : s.open;       // handOpen: a tap without a body, see HandTap
    if (open) pose.t += s.right * 0.46f; if (open || s.here) s.tap->setGlobalPose(pose);
    NxPrismaticJointDesc j; j.setToDefault(); j.actor[0] = nullptr; j.actor[1] = s.tap; NxMat34 inv; s.tap->getGlobalPose().getInverse(inv); NxVec3 at = s.tap->getGlobalPosition();
    j.localAnchor[0] = at; j.localAxis[0] = s.right; j.localNormal[0] = s.up; j.localAnchor[1] = NxVec3(0, 0, 0); j.localAxis[1] = inv.M * s.right; j.localNormal[1] = inv.M * s.up;
    s.slider = g_scene->createJoint(j); if (s.body) g_scene->setActorPairFlags(*s.body, *s.tap, NX_IGNORE_PAIR);
    if (s.slider) { s.slider->setLimitPoint(at, true); s.slider->addLimitPlane(s.right, s.tapPos - s.right * 0.005f); s.slider->addLimitPlane(-s.right, s.tapPos + s.right * 0.465f); }
    Log("tap %d slider %s", s.id, s.slider ? "made" : "REFUSED");
}
static void Weld(Source& s) {
    for (NxU32 i = 0; i < s.glass->getNbShapes(); i++) s.glass->getShapes()[i]->setFlag(NX_SF_DISABLE_COLLISION, true);
    if (!s.glass->isDynamic()) { Log("cannon %d glass tank is a fixed body and will not follow the barrel", s.id); return; }
    s.glass->setMass(0.05f); s.glass->setMassSpaceInertiaTensor(NxVec3(0.005f, 0.005f, 0.005f));
    NxFixedJointDesc j; j.actor[0] = s.barrel; j.actor[1] = s.glass; 
    NxVec3 at = PoseOf(s.glass).t;
    const NxMat34 at0[2] = { s.locked ? s.rest : PoseOf(s.barrel), PoseOf(s.glass) };      // as the level has them, also if the barrel has been tipped since
    for (int i = 0; i < 2; i++) { NxMat34 inv; at0[i].getInverse(inv); j.localAnchor[i] = inv * at; j.localAxis[i] = inv.M * NxVec3(0, 1, 0); j.localNormal[i] = inv.M * NxVec3(1, 0, 0); }
    if (s.locked) { NxMat34 inv, rel, now; at0[0].getInverse(inv); rel.multiply(inv, at0[1]); now.multiply(s.aim, rel); s.glass->setGlobalPose(now); }
    s.weld = g_scene->createJoint(j); Log("cannon %d glass tank joint %s", s.id, s.weld ? "made" : "REFUSED");
}
// The held ball must not shove the cannon it sits in. HD lets balls touch barrel and lid, which is right again as soon as it leaves.
static void Hold(Source& s, bool manned) {
    if (manned == (s.held != nullptr) || !s.barrel) return; NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors();
    if (manned) { NxVec3 p = s.barrel->getGlobalPose() * HATCH; for (NxU32 i = 0; i < n && !s.held; i++) if (a[i]->isDynamic() && a[i]->readBodyFlag(NX_BF_KINEMATIC) && a[i]->getNbShapes() && a[i]->getShapes()[0]->getGroup() == 7 && Near(a[i]->getGlobalPosition(), p, 0.3f)) s.held = a[i]; if (!s.held) return; }
    int k = 0; for (NxU32 i = 0; i < n; i++) { if (a[i] == s.held || !a[i]->getNbShapes() || !Near(a[i]->getGlobalPosition(), s.pos, 2)) continue; NxCollisionGroup g = a[i]->getShapes()[0]->getGroup(); if (g == 2 || g == 3 || g == 17 || g == 18) { g_scene->setActorPairFlags(*s.held, *a[i], manned ? NX_IGNORE_PAIR : 0); k++; } }
    Log("cannon %d %s the ball, %d parts", s.id, manned ? "holds" : "lets go of", k); if (!manned) s.held = nullptr;
}
// The game puts fixed things that stop water in group 12, other loose-looking wood in 6.
// Hundreds of fence bars, collars and knobs are detailed meshes, and PhysX's water took twice as long with them. So each gets a box of its size that only water can touch (group 20).
static const int kBox = 20;
static NxShape* BoxFor(NxActor* a, NxShape* q) {
    NxTriangleMeshShape* t = q->isTriangleMesh(); if (!t) return nullptr; NxTriangleMeshDesc d; t->getTriangleMesh().saveToDesc(d); if (!d.points || !d.numVertices) return nullptr; NxBounds3 b; b.setEmpty();
    for (NxU32 i = 0; i < d.numVertices; i++) b.include(*(const NxVec3*)((const char*)d.points + i * d.pointStrideBytes)); if (b.isEmpty()) return nullptr; NxVec3 c, e; b.getCenter(c); b.getExtents(e);
    NxBoxShapeDesc x; x.dimensions = NxVec3(std::max(e.x, 0.01f), std::max(e.y, 0.01f), std::max(e.z, 0.01f)); x.localPose = q->getLocalPose(); x.localPose.t += x.localPose.M * c; x.group = (NxCollisionGroup)kBox; x.materialIndex = q->getMaterial(); x.userData = q->userData; x.name = q->getName(); return a->createShape(x);
}
// A cannon that nobody turns (Cloud World 5) has one job: its jet crosses the rails and washes light balls off. It leaves right over a guard rail, clipped it and came apart into loose drops.
// So what stands in the way of such a jet stays open to water, as it was in 2007: true if b touches the jet's own free fall.
static bool InJet(const Level& L, NxBounds3 b) {
    b.fatten(0.25f); for (const Source& s : L.src) if (s.cannon && s.locked) { NxVec3 p = s.ePos, v = s.eDir * (s.jet > 0 ? s.jet : g_set.cannonSpeed); for (int i = 0; i < 120; i++) { if (b.contain(p)) return true; v.y -= 9.81f / 60; p += v / 60.f; } } return false;
}
// These things keep their group, which HD's own rules for balls and cameras go by. Water may touch their groups instead (Contacts), and everything else in those groups is closed to it.
static void Bulk(Level& L) {
    if (L.bulk.empty()) return; if (!L.boxes) { L.boxes = true; for (int i = 0; i < 32; i++) g_scene->setGroupCollisionFlag((NxCollisionGroup)kBox, (NxCollisionGroup)i, i == 10); } NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); int got = 0; size_t had = L.solid.size();
    for (NxU32 i = 0; i < n; i++) {
        NxU32 m = a[i]->getNbShapes(); if (!m) continue; NxShape* const* h = a[i]->getShapes(); NxCollisionGroup g = h[0]->getGroup(); if (g != 1 && g != 2 && g != 3 && g != 6 && g != 8 && g != 9 && g != 17 && g != 18) continue; if (L.solid.count(h[0])) continue;
        NxVec3 p = PoseOf(a[i]).t; int in = 0; for (auto& b : L.bulk) if ((p - b.first).magnitudeSquared() < 0.0004f) { in = b.second; break; }
        if (in && !a[i]->isDynamic()) for (NxU32 k = 0; k < m && in; k++) { NxBounds3 b; h[k]->getWorldBounds(b); if (InJet(L, b)) in = 0; }
        if (a[i]->isDynamic()) for (const NxVec3& c : L.crate) if ((p - c).magnitudeSquared() < 0.0004f) { L.sunk.push_back(h[0]); break; }
        for (NxU32 k = 0; k < m; k++) if (in) { NxShape* q = h[k]; L.solid[q] = in == 2 && a[i]->isDynamic() ? 2 : 1;
                if (in == 3 && !a[i]->isDynamic()) { NxShape* x = BoxFor(a[i], q); h = a[i]->getShapes(); if (x) { L.solid[x] = 1; q->setFlag(NX_SF_FLUID_DISABLE_COLLISION, true); q = x; } }
                if (q->getFlag(NX_SF_FLUID_DISABLE_COLLISION)) continue; q->setFlag(NX_SF_FLUID_DISABLE_COLLISION, true); Thing t; t.q = q; t.moves = a[i]->isDynamic(); t.on = t.stays = false; t.wet = 0; q->getWorldBounds(t.b); { NxBounds3 near_ = t.b; near_.fatten(0.5f); for (const Source& s : L.src) t.stays |= s.cannon && (near_.contain(s.ePos) || near_.contain(s.pos)); } /* water is there from the first drop on */ L.things.push_back(t); } else if (!h[k]->getFlag(NX_SF_FLUID_DISABLE_COLLISION)) h[k]->setFlag(NX_SF_FLUID_DISABLE_COLLISION, true);
        if (in) { got++; L.loose |= a[i]->isDynamic(); }
    }
    if (L.solid.size() != had) Log("%d more things stop water now (of %d in the level)", got, (int)L.bulk.size());
}
// PhysX's water pays for every face in the neighbourhood, touched or not: with all things solid at once a step took more than twice as long. So a thing counts only while drops are
// near it or about to be, and a little early, because PhysX does not notice a new thing beside water that is already there.
static void Shores(Level& L) {
    if (L.things.empty() || L.steps % 3) return; static std::vector<NxVec3> eyes; if (L.steps % 30 == 0 || L.steps < 30) {      // and only within sight of the player: Cave World 5 runs a tank and a cannon at once, far apart
        eyes.clear(); NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); for (NxU32 i = 0; i < n; i++) if (a[i]->isDynamic() && a[i]->getNbShapes() && a[i]->getShapes()[0]->getGroup() == 7) eyes.push_back(a[i]->getGlobalPosition());
        for (const Source& s : L.src) if (s.held) eyes.push_back(s.pos); bool any = false; for (const NxVec3& e : eyes) for (const Source& s : L.src) any |= (e - s.pos).magnitude() < 24; if (!any) eyes.clear(); }
    auto seen = [&](const NxBounds3& b) { if (eyes.empty()) return true; NxVec3 c; b.getCenter(c); for (const NxVec3& e : eyes) if ((c - e).magnitudeSquared() < 24.f * 24) return true; return false; }; static std::unordered_set<unsigned long long> wet; wet.clear(); const float w = 0.4f; auto key = [](int x, int y, int z) { auto b = [](int i) { return (unsigned long long)(i & 0xFFFFF); }; return b(x) | b(y) << 20 | b(z) << 40; };
    unsigned long long last = ~0ull; NxBounds3 all; all.setEmpty(); for (const Source& s : L.src) if (s.fluid) for (NxU32 i = 0; i < s.n; i++) { const Drop& p = s.buf[i]; for (int k = 0; k < 5; k++) { float t = k * 0.03f; NxVec3 q(p.x + p.vx * t, p.y + p.vy * t, p.z + p.vz * t); auto c = key((int)floorf(q.x / w), (int)floorf(q.y / w), (int)floorf(q.z / w)); all.include(q); if (c != last) wet.insert(last = c); } }
    for (Thing& t : L.things) {
        if (t.moves) t.q->getWorldBounds(t.b); NxBounds3 b = t.b; b.fatten(0.5f); bool hit = false;
        if (!wet.empty() && b.intersects(all) && seen(t.b)) { int lo[3], hi[3]; for (int d = 0; d < 3; d++) { lo[d] = (int)floorf(b.min[d] / w); hi[d] = (int)floorf(b.max[d] / w); } for (int x = lo[0]; x <= hi[0] && !hit; x++) for (int y = lo[1]; y <= hi[1] && !hit; y++) for (int z = lo[2]; z <= hi[2] && !hit; z++) hit = wet.count(key(x, y, z)) > 0; }
        if (hit) t.wet = L.steps; bool on = (t.stays && seen(t.b)) || hit || (t.on && L.steps - t.wet < 240); if (on != t.on) { t.on = on; t.q->setFlag(NX_SF_FLUID_DISABLE_COLLISION, !on); }
    }
}
static void Wood(Level& L) {
    // The mod holds the ramp's water by itself (Guide, and Wall for its outside), the same whether PhysX has lost the place or not; PhysX checking its fine mesh as well only costs time.
    if (!L.chutes.empty()) { NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); for (NxU32 i = 0; i < n; i++) { if (a[i]->isDynamic() || a[i]->getNbShapes() != 1) continue; NxShape* h = a[i]->getShapes()[0]; if (h->getFlag(NX_SF_FLUID_DISABLE_COLLISION)) continue; NxVec3 p = a[i]->getGlobalPosition(); for (const Chute& c : L.chutes) if ((p - c.p).magnitudeSquared() < 0.0001f) { h->setFlag(NX_SF_FLUID_DISABLE_COLLISION, true); break; } } }
    if (L.wood.empty()) return; NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); int got = 0;
    for (NxU32 i = 0; i < n; i++) { if (a[i]->isDynamic() || a[i]->getNbShapes() != 1 || (a[i]->getShapes()[0]->getGroup() != 6 && a[i]->getShapes()[0]->getGroup() != 1)) continue; NxVec3 p = a[i]->getGlobalPosition(); for (const NxVec3& w : L.wood) if ((p - w).magnitudeSquared() < 0.0001f) { a[i]->getShapes()[0]->setGroup(12); got++; break; } }
    if (got) { L.woodDone += got; Log("%d pieces of wood near the cannon now stop water (of %d)", L.woodDone, (int)L.wood.size()); }
}
static void FindBodies(Level& L) {
    bool need = false; for (auto& s : L.src) need |= !s.body || (s.cannon ? !s.barrel || !s.glass : !s.tap);
    for (auto& w : L.wheels) { need |= !w.a; for (auto& g : w.gears) need |= !g.a; }
    if (!need) return;
    NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors();
    for (auto& s : L.src) {
        NxActor* onBarrel = nullptr;
        for (NxU32 i = 0; i < n; i++) {
            NxVec3 p = PoseOf(a[i]).t; bool dyn = a[i]->isDynamic();
            if (!s.cannon) {
                if (!s.body && !dyn && Near(p, s.pos)) { s.body = a[i]; Describe("tank", s.id, a[i]); }
                if (!s.tap && dyn && Near(p, s.tapPos)) { s.tap = a[i]; Describe("tap", s.id, a[i]); }
            } else {
                if (!s.body && Near(p, s.pos)) { s.body = a[i]; Describe("cannon foot", s.id, a[i]); }
                if (!s.barrel && dyn && Near(p, s.barrelPos)) onBarrel = a[i];
                if (!s.glass && Near(p, s.glassPos)) { s.glass = a[i]; Describe("cannon glass tank", s.id, a[i]); }
            }
        }
        if (s.tap && !s.slider) SetSliding(s);
        if (onBarrel) { s.barrel = onBarrel; Describe("cannon barrel", s.id, onBarrel); s.rest = PoseOf(onBarrel); s.aim = onBarrel->isDynamic() ? Tipped(s, s.rest) : s.rest; NxMat34 inv; s.aim.getInverse(inv); s.eLocal.multiply(inv, Pose(s.ePos, s.eDir, s.eUp)); s.strayed = false; if (s.locked && onBarrel->isDynamic()) { onBarrel->raiseBodyFlag(NX_BF_KINEMATIC); onBarrel->setGlobalPose(s.aim); Log("cannon %d is locked: its barrel stays where the level points it", s.id); } }
        if (s.barrel && s.glass && !s.weld) Weld(s);
        if (!s.cannon && !s.here) { s.here = s.body || s.tap; for (NxU32 i = 0; i < n && !s.here; i++) s.here = Near(a[i]->getGlobalPosition(), s.pos, 1.5f); s.handOpen = s.open; }
        if (s.cannon ? s.barrel != nullptr : s.here) StartFluid(s);         // a tank never moves, so its water needs no body
    }
    auto grip = [&](NxActor*& slot, NxMat34& rest, const NxVec3& pos, const char* what, int id) {
        if (slot) return;
        for (NxU32 i = 0; i < n; i++) if (a[i]->isDynamic() && Near(PoseOf(a[i]).t, pos)) { slot = a[i]; Describe(what, id, slot); slot->raiseBodyFlag(NX_BF_KINEMATIC); rest = PoseOf(slot); return; }
    };
    for (auto& w : L.wheels) { grip(w.a, w.rest, w.pos, "wheel", w.id); for (auto& g : w.gears) grip(g.a, g.rest, g.pos, "gear of", w.id); }
}
static void Forget(NxActor* x) {                  // the game is about to release this body
    if (!g_level) return; for (NxU32 i = 0; i < x->getNbShapes(); i++) { NxShape* q = x->getShapes()[i]; { auto& u = g_level->sunk; u.erase(std::remove(u.begin(), u.end(), q), u.end()); } if (!g_level->solid.erase(q)) continue; auto& t = g_level->things; for (size_t k = 0; k < t.size(); k++) if (t[k].q == q) { t[k] = t.back(); t.pop_back(); break; } }
    auto joint = [&](NxJoint*& j) { if (j) { g_scene->releaseJoint(*j); j = nullptr; } };
    for (auto& s : g_level->src) {
        if (s.tap == x) {         // a lost ball: the lever goes back to how the level starts, like everything else the game makes anew, and the water it had let out or kept back with it
            joint(s.slider); s.tap = nullptr; s.handOpen = s.open; if (s.fluid && s.flowing != s.open) { Log("tap %d starts over: water %s", s.id, s.open ? "on" : "off"); StopFluid(s); }
        }
        if (s.glass == x || s.barrel == x) joint(s.weld);
        if (s.glass == x) s.glass = nullptr;
        if (s.barrel == x) { s.barrel = nullptr; if (s.cannon) StopFluid(s); }
        if (s.held == x) s.held = nullptr;
        if (s.body == x) s.body = nullptr;
    }
    for (auto& w : g_level->wheels) { if (w.a == x) { w.a = nullptr; w.angle = w.speed = 0; w.tell = 60; } for (auto& g : w.gears) if (g.a == x) g.a = nullptr; }
}
static void Frictions(Level& L, bool back) {
    if (back ? !L.fricDone : L.fricDone) return;
    NxMaterial* m[256]; NxU32 it = 0, n = g_scene->getMaterialArray(m, 256, it); int hit = 0; auto eq = [](float a, float b) { return fabsf(a - b) < 1e-4f; };
    for (NxU32 i = 0; i < n; i++) for (auto& f : L.fric) {
        float s = back ? f.ns : f.s, d = back ? f.nd : f.d;
        if (eq(m[i]->getStaticFriction(), s) && eq(m[i]->getDynamicFriction(), d) && eq(m[i]->getRestitution(), f.r)) { m[i]->setStaticFriction(back ? f.s : f.ns); m[i]->setDynamicFriction(back ? f.d : f.nd); hit++; break; }
    }
    if (hit || back) { L.fricDone = !back; Log("%s surface grip on %d of %u materials", back ? "HD" : "2007 PhysX", hit, n); }
}
// HD lets fluid (group 10) touch nothing but the ball (7). 2007 also had 12 (fixed) and 13 (moving), the fluid_collision objects.
// Group 0 is the platforms and bridges: without it spilled water drops straight through the floor.
static void Contacts(bool on) { for (int i : { 1, 2, 3, 6, 8, 9, 17, 18 }) g_scene->setGroupCollisionFlag(10, (NxCollisionGroup)i, on && g_level && !g_level->bulk.empty()); for (int i : { 12, 13 }) g_scene->setGroupCollisionFlag(10, (NxCollisionGroup)i, on); if (!on || g_set.solid > 0) g_scene->setGroupCollisionFlag(10, 0, on); }
static void EndLevel() {
    if (!g_level) return; Contacts(false); SoundEnd();
    for (auto& s : g_level->src) { if (s.slider) g_scene->releaseJoint(*s.slider); if (s.weld) g_scene->releaseJoint(*s.weld); StopFluid(s); }
    Frictions(*g_level, true); Log("level %s ended", g_level->name.c_str()); delete g_level; g_level = nullptr;
    { std::lock_guard<std::mutex> l(g_dropLock); g_drops.clear(); g_globes.clear(); g_worldName.clear(); }
}
static void TurnBody(NxActor* a, const NxMat34& rest, const NxVec3& axis, float angle, const NxVec3& centre) {
    NxQuat q; q.fromAngleAxis(angle * 57.29578f, axis); NxMat33 r(q); NxMat34 m; m.M.multiply(r, rest.M); m.t = centre + r * (rest.t - centre); a->moveGlobalPose(m);
}
static void Wheels(Level& L, float dt) {
    for (auto& w : L.wheels) {
        int hits = 0; NxVec3 flow(0, 0, 0);
        for (auto& s : L.src) for (NxU32 i = 0; i < s.n; i++) { const Drop& p = s.buf[i]; if (Near(NxVec3(p.x, p.y, p.z), w.contact, g_set.contactRadius)) { hits++; flow += NxVec3(p.vx, p.vy, p.vz); } }
        bool wet = hits >= (int)g_set.wheelDrops; w.calm = wet ? 0 : w.calm + 1; bool on = wet || (w.on && w.calm < 45);
        NxVec3 centre = w.a ? w.rest.t + w.rest.M * NxVec3(0, 1.497f, 0) : w.pos + NxVec3(0, 1.497f, 0);
        if (wet && !w.sign) { float k = w.axis.cross(w.contact - centre).dot(flow); w.sign = k < 0 ? -1.f : 1.f; }
        if (on != w.on || L.steps == 30 || (w.tell && !--w.tell)) {        // at the start every magnet waits for its wheel; after a lost ball it hears again how the wheel stands
            w.on = on; Log("wheel %d %s (%d drops at the blades)", w.id, on ? "turning" : "still", hits); if (w.target) { SendGame(w.target, on); Log("  told object %d to switch %s", w.target, on ? "on" : "off"); }
        }
        float want = on ? g_set.wheelSpeed : 0; w.speed += (want - w.speed) * std::min(1.f, dt * 1.5f); if (w.speed < 0.002f) continue;
        w.angle += w.speed * dt * w.sign; if (w.angle > 6.2831853f) w.angle -= 6.2831853f; if (w.angle < -6.2831853f) w.angle += 6.2831853f;
        if (w.a) TurnBody(w.a, w.rest, w.axis, w.angle, centre);
        for (auto& g : w.gears) if (g.a) TurnBody(g.a, g.rest, g.axis, w.angle * g.sign, g.rest.t);
    }
}
// The tap has no body: watch the ball instead, and let touching the target on the tap's end switch the water.
static bool HandTap(Source& s) {
    NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); NxVec3 end = s.tapPos + s.up * 0.21f + s.right * (s.handOpen ? 1.76f : -1.3f);
    for (NxU32 i = 0; i < n; i++) if (a[i]->isDynamic() && a[i]->getNbShapes() && a[i]->getShapes()[0]->getGroup() == 7 && Near(a[i]->getGlobalPosition(), end, 0.5f)) { s.handOpen = !s.handOpen; Log("ball touched the target of tap %d (no body): water %s", s.id, s.handOpen ? "on" : "off"); break; }
    return s.handOpen;
}
// 2007 had two water sounds: pouring (heard at the wheels, here at the tank outlets too) and the water cannon.
static void Sounds(Level& L) {
    static std::vector<SoundSpot> v; v.clear(); static int was; int on = 0;
    for (auto& s : L.src) { NxVec3 p = s.cannon && s.em ? s.em->getGlobalPosition() : s.ePos; v.push_back({ s.cannon, s.flowing, { p.x, p.y, p.z }, s.cannon ? 1.f : 0.7f }); }
    for (auto& w : L.wheels) v.push_back({ false, w.on, { w.contact.x, w.contact.y, w.contact.z }, 1.f });
    for (auto& s : v) on += s.on; if (on != was) { was = on; Log("%d water sounds on", on); }
    NxU32 n = g_scene->getNbActors(); NxActor** a = g_scene->getActors(); const float* ball = nullptr; NxVec3 b;
    for (NxU32 i = 0; i < n && !ball; i++) if (a[i]->isDynamic() && a[i]->getNbShapes() && a[i]->getShapes()[0]->getGroup() == 7) { b = a[i]->getGlobalPosition(); ball = &b.x; }
    SoundScene(v, ball);
}
static std::string g_playing;                    // the level being played
static void Step(float dt) {                      // right before the game's own physics step
    g_stepNo++;
    { std::string p; bool have = false; { std::lock_guard<std::mutex> l(g_pendingLock); if (g_havePending) { p = g_pending; have = true; g_havePending = false; } }
      if (have) { EndLevel(); LoadSettings(); g_playing = p; g_oldBall = false; Level* L = new Level; if (g_set.enabled && g_wetLevel && LoadLevel(p, *L)) { g_level = L; Lower(*L); Log("fluid could touch: ball %d, fixed %d, moving %d; now all three", g_scene->getGroupCollisionFlag(10, 7), g_scene->getGroupCollisionFlag(10, 12), g_scene->getGroupCollisionFlag(10, 13)); Contacts(true); Log("level %s holds PhysX level %s: %d sources, %d wheels", p.c_str(), L->name.c_str(), (int)L->src.size(), (int)L->wheels.size()); std::lock_guard<std::mutex> l(g_dropLock); g_worldName = L->world; } else { delete L; Log("level %s has no water", p.c_str()); } } }
    if (!g_level) { std::lock_guard<std::mutex> l(g_bornLock); g_born.clear(); return; } Level& L = *g_level; L.steps++;
    bool born; { std::lock_guard<std::mutex> l(g_bornLock); born = !g_born.empty(); }
    if (born || L.steps < 1200 || L.steps % 60 == 0) FindBodies(L);
    if (born) { std::lock_guard<std::mutex> l(g_bornLock); g_born.clear(); }
    if (L.steps < 600) Frictions(L, false);
    if (L.steps < 4 || L.steps == 60 || L.steps % 600 == 0 || born) { Wood(L); Bulk(L); } Shores(L);
    if (L.steps == 120) for (auto& s : L.src) if (!s.cannon) { if (!s.body) Nearby("tank", s.id, s.pos, 1.5f); if (!s.tap) Nearby("tap", s.id, s.tapPos, 1.2f); } else if (!s.barrel) Nearby("cannon barrel", s.id, s.barrelPos, 1.2f);
    if (L.steps == 120) for (auto& w : L.wheels) { if (!w.a) Nearby("wheel", w.id, w.pos, 1.5f); for (auto& g : w.gears) if (!g.a) Nearby("gear of", w.id, g.pos, 0.6f); }
    for (auto& s : L.src) {
        if (!s.fluid) continue; Drain(s); Splash(s); Guide(s, dt); Wall(s, dt); Land(s); Push(s); Bodies(s, dt); bool flow = false;
        if (s.cannon) {
            flow = s.locked || (g_set.forceCannon && L.steps > 60);
            if (!flow) { std::lock_guard<std::mutex> l(g_cannonLock); for (auto& c : g_cannons) if (c.held && c.seen + 10 > g_stepNo && *(int*)((BYTE*)c.obj + 0x108) == s.id) flow = true; }
            bool manned = false; { std::lock_guard<std::mutex> l(g_cannonLock); for (auto& c : g_cannons) if (c.state == 4 && c.seen + 10 > g_stepNo && *(int*)((BYTE*)c.obj + 0x108) == s.id) manned = true; } Hold(s, manned);
            // Nobody turns a locked cannon, but HD leaves its barrel loose: a push by the ball or the crate was enough to send Cloud World 5's jet under the ball instead of against it.
            if (s.barrel && s.locked) { NxMat34 now = s.barrel->getGlobalPose(); float off = (now.t - s.aim.t).magnitude(); for (int i = 0; i < 3; i++) off += (now.M.getColumn(i) - s.aim.M.getColumn(i)).magnitude(); if (off > 0.002f) { if (!s.strayed) { s.strayed = true; Log("cannon %d: barrel was pushed aside, put back", s.id); } s.barrel->setGlobalPose(s.aim); } if (!s.barrel->readBodyFlag(NX_BF_KINEMATIC)) s.barrel->raiseBodyFlag(NX_BF_KINEMATIC); }
            if (s.barrel) { NxMat34 m; m.multiply(s.barrel->getGlobalPose(), s.eLocal); s.em->setGlobalPose(m); }
        } else { if (s.tap) { float v = s.tap->getLinearVelocity().dot(s.right); if (fabsf(v) > 1e-4f) s.tap->addForce(s.right * (-v * g_set.tapDamping)); }
            flow = s.tap ? (s.tap->getGlobalPosition() - s.tapPos).dot(s.right) > 0.27f : HandTap(s); }
        if (flow != s.flowing) { s.flowing = flow; s.em->setFlag(NX_FEF_ENABLED, flow); Log("%s %d water %s", s.cannon ? "cannon" : "tank", s.id, flow ? "on" : "off"); }
    }
    Wheels(L, dt); Sounds(L);
    if (L.steps % 600 == 0) for (auto& s : L.src) { Log("  %d: %u drops%s", s.id, s.n, s.flowing ? "" : " (closed)"); if (s.saved) Log("  %d: %d drops turned round at a wall, %d of them at wood that PhysX keeps apart from water", s.id, s.saved, s.leak6); s.saved = s.leak6 = 0; } if (L.steps % 600 == 0) { Log("  %d drops hit moving objects, %d pushes", g_hits, g_pushed); if (g_through) Log("  %d drops that PhysX let into the ball or a crate were turned away", g_through); g_hits = g_pushed = g_through = 0; }
}
// PhysX takes a wooden crate for a plain box, but its sides are panels that lie deeper than the frame and the slanting board across them. Water on top of one floated over the panels like a lid,
// so it is drawn down in them. Measures from HD's own model, in half widths of the crate: panel 0.69, board 0.22 (across), depth 0.152.
static void Sink(size_t at) {
    for (NxShape* q : g_level->sunk) {
        NxBoxShape* x = q->isBox(); if (!x) continue; NxBounds3 b; q->getWorldBounds(b); const NxMat34 m = q->getGlobalPose(); const NxVec3 h = x->getDimensions(); int a = 0; for (int i = 1; i < 3; i++) if (fabsf(m.M(1, i)) > fabsf(m.M(1, a))) a = i;
        if (fabsf(m.M(1, a)) < 0.7f || h[a] < 0.05f) continue; const float sign = m.M(1, a) > 0 ? 1.f : -1.f, same = (a == 1) == (sign > 0) ? 1.f : -1.f, deep = 0.152f * h[a]; const int u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2; b.max.y += 0.2f; b.min.y = b.max.y - 0.2f - 2 * h[a];
        for (size_t k = at; k < g_drops.size(); k++) {
            Drop& p = g_drops[k]; if (!b.contain(NxVec3(p.x, p.y, p.z))) continue; NxVec3 o; m.M.multiplyByTranspose(NxVec3(p.x, p.y, p.z) - m.t, o); const float over = o[a] * sign - h[a], pu = o[u] / h[u], pv = o[v] / h[v]; if (over < -deep || over > 2 * deep) continue;
            auto in = [](float e) { return std::min(1.f, std::max(0.f, e / 0.06f)); }; const float panel = in(0.69f - fabsf(pu)) * in(0.69f - fabsf(pv)) * in(fabsf(pu + same * pv) - 0.22f), down = deep * panel * (over < 0 ? 1.f : 1 - over / (2 * deep)); NxVec3 d = m.M.getColumn(a) * (-sign * down); p.x += d.x; p.y += d.y; p.z += d.z;
        }
    }
}
static void Publish() {
    if (!g_level) return; std::lock_guard<std::mutex> l(g_dropLock); QueryPerformanceCounter(&g_dropTime); g_drops.clear(); g_globes.clear(); if (g_set.globe) g_globes = g_level->tubes; for (auto& s : g_level->src) { if (!s.cannon && g_set.globe) { NxVec3 f = s.right.cross(s.up); Globe b = { { s.right.x, s.right.y, s.right.z, s.up.x, s.up.y, s.up.z, f.x, f.y, f.z, s.pos.x, s.pos.y, s.pos.z }, 1 }; g_globes.push_back(b); } if (s.cannon && s.glass && g_set.globe) { Globe b = {}; NxMat34 m = s.glass->getGlobalPose(); for (int i = 0; i < 3; i++) { NxVec3 a = m.M.getColumn(i); a.get(b.m + 3 * i); } m.t.get(b.m + 9); g_globes.push_back(b); } size_t at = g_drops.size(); g_drops.insert(g_drops.end(), s.buf.begin(), s.buf.begin() + std::min((size_t)s.n, s.buf.size())); if (s.floor > -1e8f) for (size_t k = at; k < g_drops.size(); k++) { Drop& p = g_drops[k]; p.life = std::min(p.life, std::max(0.f, (p.y - s.floor) * 0.06f)); }      /* a fall seen from far away must not end as if cut off: it thins out over its last 7 units */ for (size_t k = 0; at < g_drops.size(); at++, k++) g_drops[at].density = (s.cannon ? 1.f : 0.f) + 2.f * (s.ids[k] & 4095); }      // the drawing needs to know where a drop came from, and a number that stays with it
    Sink(0);
}

// ---------------------------------------------------------------- SDK hooks (byte offsets checked against the EXE)
#include "rip.h"
#include "ball.h"
typedef void (*SimF)(NxScene*, NxReal); typedef bool (*FetchF)(NxScene*, NxSimulationStatus, bool, NxU32*); typedef void (*RelF)(NxScene*, NxActor&); typedef NxScene* (*MakeF)(NxPhysicsSDK*, const NxSceneDesc&);
static SimF o_sim; static FetchF o_fetch; static RelF o_rel; static MakeF o_make;
typedef void (*DropF)(NxPhysicsSDK*, NxScene&); typedef NxActor* (*ActF)(NxScene*, const NxActorDescBase&); static DropF o_drop; static ActF o_act;
static void H_Sim(NxScene* s, NxReal dt) {
    if (s == g_next && s != g_scene) { EndLevel(); g_scene = s; { std::lock_guard<std::mutex> l(g_bornLock); g_born.clear(); } LoadSettings(); std::lock_guard<std::mutex> l(g_pendingLock); if (!g_slot.empty()) { g_pending = g_slot; g_havePending = true; } Log("now following scene %p", s); }
    if (s == g_scene) { Step(dt); Balls(s, g_set.oldBall > 0 && OwnLevel(g_playing)); Rip(s, dt, g_set.rip > 0 && g_playing.compare(0, 4, "coop") != 0); }
    o_sim(s, dt);
}
static void H_Drop(NxPhysicsSDK* k, NxScene& s) {
    if (&s == g_scene) { EndLevel(); g_scene = nullptr; std::lock_guard<std::mutex> l(g_bornLock); g_born.clear(); } if (&s == g_next) g_next = nullptr; if (&s == g_ballScene) { g_ballScene = nullptr; g_ballWas.clear(); g_gripWas.clear(); } Log("scene %p released", &s); o_drop(k, s);
}
static NxActor* H_Act(NxScene* s, const NxActorDescBase& d) {
    NxActor* a = o_act(s, d); if (a && s == g_scene && g_wetLevel) { std::lock_guard<std::mutex> l(g_bornLock); g_born[a] = d.globalPose; }
    if (g_wetLevel) { std::lock_guard<std::mutex> l(g_pendingLock); for (auto& w : g_watch) if (Near(d.globalPose.t, w.p)) Log("game makes %s at (%.2f %.2f %.2f) in scene %p: %u shapes, %s, density %.3f, valid %d -> %s", w.what.c_str(), d.globalPose.t.x, d.globalPose.t.y, d.globalPose.t.z, s, ((const NxActorDesc&)d).shapes.size(), d.body ? "moving" : "fixed", d.density, (int)((const NxActorDesc&)d).isValid(), a ? "ok" : "REFUSED"); }
    return a;
}
// Log only: which cloths the level has, and when a ball rips one. The cloths themselves are the game's own.
static void Cloths(NxScene* s) {
    static NxScene* was; static std::map<NxCloth*, NxU32> seen; if (s != was) { was = s; seen.clear(); }
    NxU32 n = s->getNbCloths(); if (!n) { seen.clear(); return; } NxCloth** c = s->getCloths(); int k = 0;
    for (NxU32 i = 0; i < n; i++) { NxU32 now = c[i]->getNumberOfParticles(); auto it = seen.find(c[i]); if (it == seen.end()) { seen[c[i]] = now; Log("cloth %p: %u points, tears at %.1f, flags %x", c[i], now, c[i]->getTearFactor(), c[i]->getFlags()); } else if (now != it->second) { if (k++ < 1) Log("cloth %p is ripping: %u points, was %u", c[i], now, it->second); it->second = now; } }
}
static bool H_Fetch(NxScene* s, NxSimulationStatus st, bool b, NxU32* e) { bool r = o_fetch(s, st, b, e); if (r && s == g_scene) { Publish(); Cloths(s); } return r; }
static void H_Rel(NxScene* s, NxActor& a) { { std::lock_guard<std::mutex> l(g_bornLock); g_born.erase(&a); } if (s == g_scene) Forget(&a); g_ballWas.erase(&a); o_rel(s, a); }
static NxScene* H_Make(NxPhysicsSDK* k, const NxSceneDesc& d) {
    NxScene* s = o_make(k, d); Log("scene %p made, flags %x, simulation type %d", s, d.flags, (int)d.simType); if (!s) return s; g_next = s; if (o_sim) return s;               // all scenes share one function table
    g_scene = s; void** v = *(void***)s; PatchGame(); o_act = (ActF)PatchSlot(v + 0x38 / 8, (void*)H_Act);
    o_sim = (SimF)PatchSlot(v + 0x468 / 8, (void*)H_Sim); o_fetch = (FetchF)PatchSlot(v + 0x478 / 8, (void*)H_Fetch); o_rel = (RelF)PatchSlot(v + 0x40 / 8, (void*)H_Rel); return s;
}
typedef NxPhysicsSDK* (*CreateF)(NxU32, NxUserAllocator*, NxUserOutputStream*, const NxPhysicsSDKDesc&, NxSDKCreateError*, const char*);
extern "C" NxPhysicsSDK* Water_CreatePhysicsSDK(NxU32 ver, NxUserAllocator* al, NxUserOutputStream* out, const NxPhysicsSDKDesc& d, NxSDKCreateError* err, const char* guid) {
    HMODULE real = LoadLibraryA("PhysXLoader64_original.dll"); CreateF f = real ? (CreateF)GetProcAddress(real, "NxCreatePhysicsSDK") : nullptr;
    if (!f) { Log("PhysXLoader64_original.dll is missing"); return nullptr; }
    static Out o; NxPhysicsSDK* k = f(ver, al, out ? out : &o, d, err, guid); Log("PhysX SDK %p, version %x, flags %x, own error stream %d", k, ver, d.flags, out != nullptr);
    if (k && !g_sdk) { g_sdk = k; o_make = (MakeF)PatchSlot(*(void***)k + 0x20 / 8, (void*)H_Make); o_drop = (DropF)PatchSlot(*(void***)k + 0x28 / 8, (void*)H_Drop); }
    return k;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) { g_self = h; DisableThreadLibraryCalls(h); char p[MAX_PATH]; GetModuleFileNameA(h, p, MAX_PATH); g_dir = p; g_dir.resize(g_dir.find_last_of('\\') + 1); g_dir += "physx_water\\"; HookImports(); }
    return TRUE;
}
// Only for test/harness.
extern "C" __declspec(dllexport) int Water_TestDrops(float* out, int max) { std::lock_guard<std::mutex> l(g_dropLock); int n = (int)std::min((size_t)max, g_drops.size()); memcpy(out, g_drops.data(), n * sizeof(Drop)); return n; }
// For test/harness: all taps shut and no drops left.
extern "C" __declspec(dllexport) void Water_TestDry(int on) { if (g_level && on) for (auto& s : g_level->src) { s.handOpen = s.open = s.locked = false; StopFluid(s); } }
// For test/rtest: put drops in place and get the wrapped device creation without a game.
extern "C" __declspec(dllexport) int Water_TestBowls(float* m, int room) { std::lock_guard<std::mutex> l(g_dropLock); int n = std::min((int)g_globes.size(), room); memcpy(m, g_globes.data(), n * sizeof(Globe)); return n; }
extern "C" __declspec(dllexport) void Water_TestBowl(const float* m, int n) { std::lock_guard<std::mutex> l(g_dropLock); g_globes.assign((const Globe*)m, (const Globe*)m + (g_set.globe ? n : 0)); }
extern "C" __declspec(dllexport) void Water_TestSet(const float* d, int n, const char* world) { std::lock_guard<std::mutex> l(g_dropLock); g_drops.assign((const Drop*)d, (const Drop*)d + n); g_worldName = world; LoadSettings(); QueryPerformanceCounter(&g_dropTime); }
extern "C" __declspec(dllexport) void Water_TestMark(int on) { g_oldBall = on != 0; }
// For test/bonustest: the bonus level patches on a mapped but not running switchball.exe.
extern "C" __declspec(dllexport) void Water_TestHook(BYTE* exe) { g_exe = exe; HookMusic((void**)(exe + 0x3cbef8 + 0x108), exe + 0x3127c0); HookBonus(exe, Room()); HookCloth(exe, Room()); HookRope(exe, Room()); HookMenu(exe); HookShadow(exe, Room()); }
extern "C" __declspec(dllexport) void Water_TestGame(BYTE* exe) { g_exe = exe; PatchAll(); }      // every patch, on a mapped copy
extern "C" __declspec(dllexport) void Water_TestMan(void* cannon, int state, int fire) { std::lock_guard<std::mutex> l(g_cannonLock); WaterCannon* w = CannonOf(cannon); if (!w) { g_cannons.push_back({ cannon, false, false, 0, -1 }); w = &g_cannons.back(); } w->seen = g_stepNo; w->state = state; w->held = fire != 0; }      // stands in for the game's own cannon object
extern "C" __declspec(dllexport) void Water_TestView(float on) { g_set.cannonView = on; }
extern "C" __declspec(dllexport) int Water_TestHeld(void* cannon) { WaterCannon* w = CannonOf(cannon); return w ? w->held : -1; }
extern "C" __declspec(dllexport) void Water_TestRope(float on) { g_set.rope = on; }
extern "C" __declspec(dllexport) void Water_TestShadows(float mode) { g_set.shadows = mode; }
