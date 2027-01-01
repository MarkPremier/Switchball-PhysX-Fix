// Shadows that appear and vanish with the ball's distance. HD draws one shadow map around the ball. Its shadow camera starts only
// 20 units from the ball towards the sun and sees from 1 to 100, so with the low suns of every world an object further out than that
// is dropped as a whole, although its shadow still falls in plain view. Wide levels show it most, and the PhysX ones are the widest.
// Here the camera starts further back and sees as much further. Where shadows fall, how sharp they are and how they fade at the edge stays as it is.
#include "common.h"
static const float STOCK = 20, BACK = 100, REACH = 80, LIMIT = 4900;      // units towards the sun; units behind the ball that the map still covers, as in HD
struct Mem { BYTE jump[48]; float back[4], z[4], w[4], limit[4]; };   // next to the EXE, read by the game's own code; z and w are rows 3 and 4 of the projection, limit is a distance squared
static Mem* g_mem; typedef void (*GatherF)(BYTE*, void*); static GatherF o_gather;
static void Use(float back) { float n = 1, f = back + REACH; g_mem->back[0] = back; float z[4] = { 0, 0, 1 / (f - n), 0 }, w[4] = { 0, 0, -n / (f - n), 1 }; memcpy(g_mem->z, z, 16); memcpy(g_mem->w, w, 16); }
// The three calls that collect what casts shadows, once per frame each, right after the matrices are made. The same function collects
// what the player sees, also only within 70 units; that stays as it is.
static void Gather(BYTE* cam, void* list) { if (g_mem->back[0] != STOCK) g_mem->limit[0] = 1e9f; o_gather(cam, list); g_mem->limit[0] = LIMIT; }
static void H_Gather(BYTE* cam, void* list) {
    float back = g_mem->back[0];
    if (back != STOCK) {      // the game notes each object's distance from this point: keep it where HD has it
        BYTE* layer = *(BYTE**)(cam + 0xd0); const float* sun = (float*)(layer + 0x9c); float* eye = (float*)(cam + 0xe4); for (int i = 0; i < 3; i++) eye[i] += (back - STOCK) * sun[i];
        *(float*)(cam + 0xb4) = g_mem->z[2]; *(float*)(cam + 0xc4) = g_mem->w[2];      // its own copy of the projection
    }
    Gather(cam, list);
}
static void H_Last(BYTE* cam, void* list) {
    Gather(cam, list); float back = g_mem->back[0];
    float want = g_set.shadows >= 2 || (g_set.shadows >= 1 && WetLevel()) ? BACK : STOCK; if (want != back) { Use(want); Log("shadow camera %.0f units from the ball", want); }      // from the next frame on
}
void HookShadow(BYTE* exe, BYTE* page) {
    static const BYTE a[] = { 0xf3, 0x0f, 0x10, 0x1d, 0xbd, 0xc8, 0x11, 0x00 }, b[] = { 0x66, 0x44, 0x0f, 0x6f, 0x05, 0xe6, 0xcb, 0x11, 0x00 }, c[] = { 0x66, 0x44, 0x0f, 0x6f, 0x0d, 0x38, 0xce, 0x11, 0x00 }, l[] = { 0xf3, 0x44, 0x0f, 0x10, 0x0d, 0x68, 0x40, 0x15, 0x00 };
    auto calls = [&](unsigned at) { return exe[at] == 0xe8 && exe + at + 5 + *(int*)(exe + at + 1) == exe + 0x279fc0; };
    if (!page || memcmp(exe + 0x2b16ab, a, sizeof a) || memcmp(exe + 0x2b1751, b, sizeof b) || memcmp(exe + 0x2b175f, c, sizeof c) || memcmp(exe + 0x27a003, l, sizeof l) || !calls(0x2b19d0) || !calls(0x2b19e6) || !calls(0x2b19fc)) { Log("shadow patch skipped"); return; }
    g_mem = (Mem*)page; g_mem->limit[0] = LIMIT; Use(STOCK); o_gather = (GatherF)(exe + 0x279fc0); BYTE *j1 = g_mem->jump, *j2 = j1 + 16, *j3 = j1 + 32;
    auto aim = [&](unsigned at, unsigned len, const void* to) { BYTE* p = exe + at + len - 4; int rel = (int)((BYTE*)to - (p + 4)); DWORD o; VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &o); memcpy(p, &rel, 4); VirtualProtect(p, 4, o, &o); FlushInstructionCache(GetCurrentProcess(), p, 4); };
    PatchCall(exe + 0x2b19d0, (void*)H_Gather, j1); PatchCall(exe + 0x2b19e6, (void*)Gather, j2); PatchCall(exe + 0x2b19fc, (void*)H_Last, j3); aim(0x27a003, 9, g_mem->limit); aim(0x2b16ab, 8, g_mem->back); aim(0x2b1751, 9, g_mem->z); aim(0x2b175f, 9, g_mem->w); Log("shadow patch in place");
}
