// Three rows of the mod's own on HD's settings page: "PhysX Water", "PhysX Cloth" and "Ball Physics". The installer adds the rows to help_settings.rml; the game
// itself moves the selection, plays the arrows and shows the help line of any row called ChooserN, so only what a row stands for is done here.
#include "common.h"
#include <cstring>
struct Row { const char* id; int index, count; bool dom; };      // laid out like the game's own rows
static Row g_rows[] = { { "Chooser7", 0, 2, true }, { "Chooser8", 0, 2, true }, { "Chooser9", 0, 2, true } };
static float* const g_value[] = { &g_set.real, &g_set.cloth, &g_set.oldBall }; static BYTE* g_exe;
typedef void (*ShowF)(void*); typedef void (*ChangeF)(void*, const char*, int); typedef void* (*WriteF)(void*, int, void*);
static ShowF o_show; static ChangeF o_change; static WriteF o_write;
void ReadMenu() {                                // after settings.ini: what the player picked in the game wins
    FILE* f = _fsopen((g_dir + "menu.txt").c_str(), "r", _SH_DENYNO); if (!f) return; char k[32]; int v;
    while (fscanf_s(f, " %31[^=]=%d", k, (unsigned)sizeof k, &v) == 2) { if (!strcmp(k, "water")) g_set.real = v ? 1.f : 0.f; else if (!strcmp(k, "cloth")) g_set.cloth = v ? 1.f : 0.f; else if (!strcmp(k, "ball")) g_set.oldBall = v ? 1.f : 0.f; } fclose(f);
}
static void SaveMenu() {
    std::string p = g_dir + "menu.txt"; FILE* f = _fsopen(p.c_str(), "w", _SH_DENYWR); if (!f) { Log("menu.txt could not be written"); return; }
    fprintf(f, "water=%d\ncloth=%d\nball=%d\n", g_set.real > 0, g_set.cloth > 0, g_set.oldBall > 0); fclose(f);
}
static void H_Show(void* self) { o_show(self); ReadMenu(); for (int i = 0; i < 3; i++) { g_rows[i].index = *g_value[i] > 0; ((void (*)(const char*, int))(g_exe + 0x15280))(g_rows[i].id, g_rows[i].index); } }
static void H_Change(void* self, const char* id, int dir) {
    for (int i = 0; i < 3; i++) if (id && !strcmp(id, g_rows[i].id)) {
        int was = g_rows[i].index; ((void (*)(Row*, int))(g_exe + 0x24c90))(&g_rows[i], dir); if (g_rows[i].index == was) return;
        *g_value[i] = (float)g_rows[i].index; SaveMenu(); Log("menu: %s %d", i == 2 ? "2007 ball" : i ? "realistic cloth" : "realistic water", g_rows[i].index); return;
    }
    o_change(self, id, dir);
}
// A best time made with the 2007 ball stays on this computer: the online tables are for HD's ball. Answers like the game does when it is offline.
static void* H_Write(void* self, int table, void* time) {
    if (table < 1 || table > 30 || !OldBallUsed()) return o_write(self, table, time);
    Log("time not sent to online table %d: 2007 ball", table); ((void (*)(int, const void*, unsigned))(g_exe + 0x263810))(0x72a, nullptr, 0); return nullptr;
}
void HookMenu(BYTE* exe) {
    g_exe = exe; void **show = (void**)(exe + 0x362460), **change = (void**)(exe + 0x362498), **write = (void**)(exe + 0x3a3bf8);
    static const BYTE pick[] = { 0x48, 0x89, 0x5c, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55 }, step[] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x20, 0x8b, 0xfa }, send[] = { 0x40, 0x53, 0x55, 0x56, 0x57 };
    if (*show != exe + 0x4b710 || *change != exe + 0x4b8c0 || *write != exe + 0x26b220 || memcmp(exe + 0x15280, pick, sizeof pick) || memcmp(exe + 0x24c90, step, sizeof step) || memcmp(exe + 0x263810, send, sizeof send)) { Log("settings page skipped: this switchball.exe is different"); return; }
    o_write = (WriteF)PatchSlot(write, (void*)H_Write); o_show = (ShowF)PatchSlot(show, (void*)H_Show); o_change = (ChangeF)PatchSlot(change, (void*)H_Change); Log("settings page ready");
}
// For test/ball_test.sh: the row in the menu without the menu.
extern "C" __declspec(dllexport) void Water_TestBall(int on) { g_set.oldBall = (float)on; }
extern "C" __declspec(dllexport) int Water_TestBallUsed() { return OldBallUsed(); }
