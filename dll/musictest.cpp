// musictest <wavebank_music.xwb> : runs the music patch against a stand-in sound system holding the real bank's table
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
static std::string got; static unsigned Start(void*, unsigned, unsigned, const char* cue, bool) { got += cue; return 7; }
int main(int c, char** v) {
    BYTE h[400]; FILE* f = fopen(v[1], "rb"); fread(h, 1, 400, f); fclose(f); unsigned e[36], keep[36]; memcpy(e, h + *(unsigned*)(h + 20), 144); for (int i = 0; i < 6; i++) e[i * 6 + 2] += *(unsigned*)(h + 44); memcpy(keep, e, 144);
    BYTE bank[0x100] = {}; *(unsigned short*)(bank + 0x30) = 6; *(void**)(bank + 0x38) = e; void* holder = bank; const unsigned BANK = 0x5a11; std::map<unsigned, void**> m; for (int i = 0; i < 9; i++) m[i * 999983u] = nullptr; m[BANK] = &holder;
    BYTE self[0x200] = {}; memcpy(self + 0x118, &m, 16); HMODULE L = LoadLibraryA("PhysXLoader64.dll"); auto t = (unsigned (*)(void*, void*, unsigned, unsigned, const char*))GetProcAddress(L, "Water_TestMusic"); auto level = (int (*)(const char*))GetProcAddress(L, "Water_TestBonus"); if (!t || !level) return 1;
    int bad = 0; auto go = [&](const char* cue, const char* bonus, bool trimmed) {
        level(bonus); got.clear(); unsigned id = t((void*)Start, self, 1, BANK, cue); bool now = memcmp(e, keep, 144) != 0; bool ok = id == 7 && got == cue && now == trimmed; bad += !ok;
        printf("%s %-22s in %s%s\n", ok ? "ok " : "BAD", cue, bonus ? bonus : "HD's own level", now ? " (trimmed)" : ""); if (now) printf("TRIM %u %u %u %u\n", e[8], e[9], e[6] >> 4, e[11]); };
    go("SQ_MUSIC_SKYWORLD", nullptr, false); go("SQ_MUSIC_CAVEWORLD", "caveworld5", false); go("SQ_MUSIC_CLOUDWORLD", "cloudworld5", false); go("SQ_MUSIC_ICEWORLD", "iceworld6", false); go("SQ_MUSIC_LAVAWORLD", nullptr, false);
    go("SQ_MUSIC_LAVAWORLD", "lavaworld4", true); go("SQ_AMBIENT_LAVAWORLD", "lavaworld4", true); go("SQ_MUSIC_LAVAWORLD", "lavaworld4", true); go("SQ_ROLL_STONE", "lavaworld4", true); go("SQ_MUSIC_MENU", nullptr, false); go("SQ_MUSIC_LAVAWORLD", "lavaworld4", true); go("SQ_MUSIC_LAVAWORLD", nullptr, false);
    *(unsigned short*)(bank + 0x30) = 5; go("SQ_MUSIC_LAVAWORLD", "lavaworld4", false); printf("%d bad\n", bad); return bad;
}
