// The 2007 PhysX levels as a seventh tile in HD's Ice, Cave, Cloud and Lava menus.
// A bonus level runs under HD's own number for custom levels (998). HD then keeps it out of best times, medals, unlocking, saved
// checkpoints, awards and leaderboards, and shows its short "level completed" page. Only opening the level file, the music and the loading
// screen are told the number of the level the PhysX version was made from; the file itself is read from physx_water\levels.
#include "common.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <cstring>
static const int CUSTOM = 998, MENU = 999, SPARE = 63;                       // the profile has 64 places per table and HD uses 38
struct Bonus { int number; const char* file; unsigned press, handler; };
static const Bonus g_all[] = { { 16, "caveworld5", 0x364c30, 0x588e0 }, { 22, "cloudworld5", 0x364cd0, 0x58d30 }, { 11, "iceworld6", 0x364ec0, 0x5a510 }, { 27, "lavaworld4", 0x364f60, 0x5a960 } };
static BYTE* g_exe; static const Bonus *g_want, *g_now; static bool g_path;   // g_want: picked in the menu; g_now: the level being played; g_path: its hidden path was found
static bool Is(const char* path, const char* name) {
    const char* b = path; for (const char* p = path; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
    size_t n = strlen(name); return !_strnicmp(b, name, n) && !_stricmp(b + n, ".vnl");
}
// start.txt, one line per level, "cloudworld5 5": the level starts at its savegate 5 instead of at the beginning, by way of a copy of the level file in which
// the first start point has the place and the ball of that gate's. The ball then touches the gate at once and the game goes on from there as usual.
static std::string g_from;
static std::string Value(const std::string& s, const char* key, size_t* at = nullptr, size_t* len = nullptr) {
    size_t i = s.find(key); if (i == std::string::npos) return ""; i = s.find("value=\"", i); if (i == std::string::npos) return ""; i += 7; size_t e = s.find('"', i); if (e == std::string::npos) return ""; if (at) { *at = i; *len = e - i; } return s.substr(i, e - i);
}
static std::string FromGate(const std::string& name) {
    int gate = 0; { std::ifstream f(g_dir + "start.txt"); std::string n; int k; while (f >> n >> k) if (n == name) gate = k; } if (gate <= 0) return "";
    std::ifstream f(g_dir + "levels\\" + name + ".vnl", std::ios::binary); std::string s((std::istreambuf_iterator<char>(f)), {}); size_t first = 0, fe = 0, other = 0, oe = 0; const char* tag = "<object type=\"PLAYER_SPAWNPOINT\"";
    for (size_t i = s.find(tag); i != std::string::npos; i = s.find(tag, i + 1)) {
        size_t e = s.find("</object>", i); if (e == std::string::npos) break; std::string o = s.substr(i, e - i); if (Value(o, "\"first_spawnpoint\"") == "true") { first = i; fe = e; } if (atoi(Value(o, "\"order_number\"").c_str()) == gate) { other = i; oe = e; }
    }
    if (!first || !other || first == other) { Log("start.txt: %s has no savegate %d", name.c_str(), gate); return ""; }
    std::string a = s.substr(first, fe - first), b = s.substr(other, oe - other); size_t ap = a.find("right_x="), ae = a.find('>'), bp = b.find("right_x="), be = b.find('>'); if (ap > ae || bp > be) return ""; a.replace(ap, ae - ap, b, bp, be - bp);
    for (const char* k : { "\"default_ball\"", "\"airball_can_spawn\"", "\"marbleball_can_spawn\"", "\"powerball_can_spawn\"", "\"steelball_can_spawn\"" }) { size_t at, len; std::string v = Value(b, k); if (!v.empty() && !Value(a, k, &at, &len).empty()) a.replace(at, len, v); }
    s.replace(first, fe - first, a); CreateDirectoryA((g_dir + "start").c_str(), nullptr); std::string to = g_dir + "start\\" + name + ".vnl"; std::ofstream w(to, std::ios::binary); w << s; w.close(); if (!w) return ""; Log("start.txt: %s starts at savegate %d", name.c_str(), gate); return to;
}
const char* BonusFile(const char* path) {     // the PhysX version while a bonus level is on, else null
    if (!g_now || !path || !Is(path, g_now->file)) return nullptr; if (!g_from.empty()) return g_from.c_str();
    static thread_local std::string s; s = g_dir + "levels\\" + g_now->file + ".vnl"; return s.c_str();
}
int BonusLevel() { return g_now ? g_now->number : -1; }

typedef void (*PressF)(void*, const char*); typedef void (*SendF)(int, const void*, unsigned); typedef void (*LevelF)(void*, int); typedef bool (*GetF)(int, void*); typedef BYTE* (*FindF)(int); typedef bool (*InsideF)(void*, void*); typedef void (*AwardF)(void*, int); typedef void (*ShowF)(void*); typedef void (*OpenF)(const char*);
static PressF o_press[4], o_world; static ShowF o_loading;
static void Start(const Bonus& b) {
    std::string f = g_dir + "levels\\" + b.file + ".vnl"; if (GetFileAttributesA(f.c_str()) == INVALID_FILE_ATTRIBUTES) { Log("bonus level: %s is missing", f.c_str()); return; }
    Log("bonus level %s picked", b.file); g_want = &b; int n = CUSTOM; ((SendF)(g_exe + 0x263810))(0x708, &n, 4);
}
template <int I> static void H_Press(void* self, const char* id) { if (id && !strcmp(id, "Btn7")) Start(g_all[I]); else o_press[I](self, id); }
// unlock.txt says "all": opens all 30 single player levels in the player's profile, which the game then saves as usual. "mine": closes again
// what the player has not earned. The profile has a "locked" byte per level at 0x4d0, best times at 0xc and "world announced" bytes at 0x514.
static void Locks() {
    BYTE* p = *(BYTE**)(g_exe + 0x438508); FILE* f = p && *(int*)p == 9 ? fopen((g_dir + "unlock.txt").c_str(), "rb") : nullptr; if (!f) return; char how[8] = {}; fread(how, 1, 7, f); fclose(f);
    BYTE* lock = p + 0x4d0; std::string kept = g_dir + "my_unlocks.txt"; char mine[31] = {}; int n = 0; bool all = !strncmp(how, "all", 3); if (!all && strncmp(how, "mine", 4)) return;
    if (all) {
        for (int i = 0; i < 30; i++) { n += lock[i] != 0; mine[i] = lock[i] ? '1' : '0'; } if (!n) return;
        if (GetFileAttributesA(kept.c_str()) == INVALID_FILE_ATTRIBUTES) { f = fopen(kept.c_str(), "wb"); if (!f || fwrite(mine, 1, 30, f) != 30) { if (f) fclose(f); Log("levels stay locked: could not note which ones were"); return; } fclose(f); }
        memset(lock, 0, 30); Log("unlocked %d levels", n); return;
    }
    if ((f = fopen(kept.c_str(), "rb"))) { fread(mine, 1, 30, f); fclose(f); }
    for (int i = 1; i < 30; i++) { const int* best = (const int*)(p + 0xc); bool open = mine[i] == '0' || best[i] || best[i - 1] || (i % 6 == 0 && p[0x514 + i / 6 - 1]); n += !open && !lock[i]; lock[i] = !open; }
    lock[0] = 0; DeleteFileA(kept.c_str()); DeleteFileA((g_dir + "unlock.txt").c_str()); Log("locked %d levels again", n);
}
static ShowF o_worlds; static void H_Worlds(void* self) { Locks(); o_worlds(self); }      // the page with the five worlds is about to be shown
// HD opens a world only once one of its levels is unlocked. The bonus tiles are open from the start, so the four worlds that have one open too;
// their own levels stay locked in there.
static void H_World(void* self, const char* id) {
    o_world(self, id); if (!id || strncmp(id, "Btn", 3) || id[3] < '2' || id[3] > '5' || id[4]) return;
    int w = id[3] - '1'; BYTE* profile = *(BYTE**)(g_exe + 0x438508); for (int i = 0; i < 6; i++) if (!profile[0x4d0 + w * 6 + i]) return;      // HD has opened it
    ((OpenF)(g_exe + 0x24eb0))(((const char**)(g_exe + 0x365060))[w]);
}
static void H_Level(void* self, int n) {      // starts a level: opens its file and builds the scene
    bool was = g_now != nullptr; g_now = n == CUSTOM ? g_want : nullptr; if (!g_now) g_want = nullptr; g_path = false;
    if (was && n == MENU) g_exe[0x4384d4] = 0;                               // HD would go to its "My Levels" page, which this version hides
    g_from = g_now ? FromGate(g_now->file) : ""; if (g_now) Log("bonus level %s starts, not counted by the game", g_now->file); else if (was) Log("bonus level over");
    ((LevelF)(g_exe + 0x97e90))(self, g_now ? g_now->number : n);
}
static void H_Music(void* self, int n) { ((LevelF)(g_exe + 0xac1e0))(self, g_now ? g_now->number : n); }
static bool H_Hud(int what, int* out) {       // the in-game display looks up times by level number and would read far past its table
    bool ok = ((GetF)(g_exe + 0x263300))(what, out); if (ok && *out == CUSTOM) *out = SPARE; return ok;
}
static int* Number() {                        // where the game keeps "current level" (value 0x73c)
    BYTE* m = ((FindF)(g_exe + 0x2638f0))(0x73c); if (!m) return nullptr; unsigned k = *(unsigned*)(m + 0x30) + 0x73c; BYTE *head = *(BYTE**)(m + 0x38), *n = *(BYTE**)(head + 8), *best = head;
    while (!n[0x19]) { if (*(unsigned*)(n + 0x20) >= k) { best = n; n = *(BYTE**)n; } else n = *(BYTE**)(n + 0x10); }
    if (best == head || *(unsigned*)(best + 0x20) != k) return nullptr; BYTE* v = **(BYTE***)(best + 0x28); return *(unsigned*)(v + 8) == 4 ? *(int**)v : nullptr;
}
static bool g_mark;                           // the game's "set a class on a page" function is where it should be
static void H_Loading(void* self) {           // show the world's own loading screen, marked "physx" so that its style sheet can pick another picture
    int* n = Number(); bool mine = n && *n == CUSTOM && g_want; if (mine) *n = g_want->number; o_loading(self); if (mine) *n = CUSTOM;
    if (g_mark) ((void (*)(const char*, const char*, bool))(g_exe + 0x149b0))("loadscreen", "physx", mine);
}
// The 25th help window, "Water Cannon", was only used by the PhysX levels. HD still counts to 25 but its page has no text for it.
static ShowF o_help;
static void H_Help(void* self) { o_help(self); if (g_mark) ((void (*)(const char*, const char*, bool))(g_exe + 0x149b0))("slevel_tutorial", "physx", *(int*)(g_exe + 0x42b8c4) == 24); }
// Finding a hidden path would mark place 998 of a 64-place table, which lands in the saved checkpoints of Sky World 1.
static bool H_Inside(void* a, void* b) { return !(g_now && g_path) && ((InsideF)(g_exe + 0x77b40))(a, b); }
static void H_Award(void* profile, int n) {
    if (n != CUSTOM) { ((AwardF)(g_exe + 0xbb770))(profile, n); return; }
    ((BYTE*)profile)[0x490 + CUSTOM] = 0; g_path = true; Log("hidden path found, not counted by the game");
}
void HookBonus(BYTE* exe, BYTE* cave) {
    g_exe = exe; auto callTo = [&](unsigned site, unsigned to) { return exe[site] == 0xE8 && exe + site + 5 + *(int*)(exe + site + 1) == exe + to; };
    static const BYTE cmp[] = { 0x81, 0xFE, 0xE6, 0x03, 0, 0 }, send[] = { 0x40, 0x53, 0x55, 0x56, 0x57 }; void **loading = (void**)(exe + 0x362d50), **world = (void**)(exe + 0x3650b0), **worlds = (void**)(exe + 0x365098);
    struct { unsigned site, to; void* fn; } calls[] = { { 0x9676d, 0x97e90, (void*)H_Level }, { 0x9677b, 0xac1e0, (void*)H_Music }, { 0x5902e, 0x263300, (void*)H_Hud }, { 0x949c0, 0x77b40, (void*)H_Inside }, { 0x94b0c, 0xbb770, (void*)H_Award } };
    bool ok = !memcmp(exe + 0x95e9e, cmp, 6) && !memcmp(exe + 0x263810, send, 5) && *loading == exe + 0x4c6b0 && *world == exe + 0x5b290 && *worlds == exe + 0x5b080; for (auto& c : calls) ok = ok && callTo(c.site, c.to); for (auto& b : g_all) ok = ok && *(void**)(exe + b.press) == exe + b.handler;
    if (!ok) { Log("bonus levels skipped: this switchball.exe is different"); return; }
    for (auto& c : calls) { cave += 16; if (!PatchCall(exe + c.site, c.fn, cave)) { Log("bonus levels skipped: no room"); return; } }
    // HD starts a custom level at once, without a loading screen. Sending the number through the normal steps shows one.
    DWORD o; BYTE* imm = exe + 0x95ea0; VirtualProtect(imm, 4, PAGE_EXECUTE_READWRITE, &o); *(int*)imm = 0x7fffffff; VirtualProtect(imm, 4, o, &o); FlushInstructionCache(GetCurrentProcess(), imm, 4);
    static const BYTE mark[] = { 0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec, 0x50, 0x48 }; g_mark = !memcmp(exe + 0x149b0, mark, 16); if (!g_mark) Log("bonus levels keep the world's loading picture");
    static const BYTE count[] = { 0x8b, 0x0d, 0x10, 0xf8, 0x3c, 0 }; void** help = (void**)(exe + 0x365440); if (*help == exe + 0x5c3f0 && !memcmp(exe + 0x5c0ae, count, 6)) o_help = (ShowF)PatchSlot(help, (void*)H_Help); else Log("water cannon help skipped");
    o_loading = (ShowF)PatchSlot(loading, (void*)H_Loading); o_world = (PressF)(exe + 0x5b290); PatchSlot(world, (void*)H_World); o_worlds = (ShowF)PatchSlot(worlds, (void*)H_Worlds); void* mine[] = { (void*)H_Press<0>, (void*)H_Press<1>, (void*)H_Press<2>, (void*)H_Press<3> };
    for (int i = 0; i < 4; i++) { o_press[i] = (PressF)(exe + g_all[i].handler); PatchSlot((void**)(exe + g_all[i].press), mine[i]); } Log("bonus levels ready");
}
extern "C" __declspec(dllexport) int Water_TestBonus(const char* file) { g_now = nullptr; for (auto& b : g_all) if (file && !strcmp(file, b.file)) g_now = &b; return BonusLevel(); }
