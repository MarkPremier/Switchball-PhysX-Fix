// HD plays the 2007 music, but its lava track has a new opening (154 s) in front. While the PhysX Lava level starts, the track begins where
// the 2007 one did. In memory only; HD's own levels keep the longer version.
#include "common.h"
typedef unsigned (*StartF)(void*, unsigned, unsigned, const char*, bool);
static StartF o_start;
struct Entry { unsigned flags, format, offset, length, loopStart, loopLength; };
static const unsigned BLOCK = 524, PER = 512, SKIP = 13289, KEEP = 30453, STOCK = 23018272, WAVES = 6, LAVA = 1;          // sizes in ADPCM blocks; measured with test/music_edit.py
// The game keeps its wave banks in a std::map<name hash, X**> at +0x118 of the sound system; a bank has its entry count at +0x30 and the entries at +0x38.
static Entry* LavaTrack(void* self, unsigned bank) {
    __try {
        BYTE* head = *(BYTE**)((BYTE*)self + 0x118); BYTE* n = *(BYTE**)(head + 8);
        for (int i = 0; i < 64 && !n[0x19]; i++) { unsigned k = *(unsigned*)(n + 0x20); if (k == bank) break; n = *(BYTE**)(n + (k < bank ? 0x10 : 0)); }
        if (n[0x19]) return nullptr; BYTE* wb = **(BYTE***)(n + 0x28); if (!wb || *(unsigned short*)(wb + 0x30) != WAVES) return nullptr;
        return *(Entry**)(wb + 0x38) + LAVA;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
static bool Trim(Entry* e, bool on) {
    static Entry stock; static Entry* where;
    __try {
        if (!on) { if (where == e && where) { *e = stock; where = nullptr; return true; } return false; }
        if (where == e) return true;
        if (e->length != STOCK || (e->format & 3) != 2 || e->loopStart || (e->loopLength && e->loopLength != e->flags >> 4)) return false;
        stock = *e; Entry t = stock; t.offset += SKIP * BLOCK; t.length = KEEP * BLOCK; t.flags = (stock.flags & 15) | (KEEP * PER) << 4; if (stock.loopLength) t.loopLength = KEEP * PER; DWORD o; if (!VirtualProtect(e, sizeof *e, PAGE_READWRITE, &o)) return false; *e = t; where = e; return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static unsigned Start(void* self, unsigned sounds, unsigned waves, const char* cue, bool named) {
    if (cue && !strncmp(cue, "SQ_MUSIC_", 9)) { bool lava = BonusLevel() == 27 && !strcmp(cue, "SQ_MUSIC_LAVAWORLD"); Entry* e = LavaTrack(self, waves); bool ok = e && Trim(e, lava); if (lava) Log(ok ? "lava music starts where the 2007 track did" : "lava music left as HD has it: its music bank is not the expected one"); else if (ok) Log("lava music back to HD's own"); }
    return o_start(self, sounds, waves, cue, named);
}
void HookMusic(void** slot, void* expected) {
    static const BYTE head[] = { 0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 };
    if (*slot != expected || memcmp(*slot, head, sizeof head)) { Log("music patch skipped"); return; }
    o_start = (StartF)*slot; PatchSlot(slot, (void*)Start); Log("music patch in place");
}
extern "C" __declspec(dllexport) unsigned Water_TestMusic(void* start, void* self, unsigned sounds, unsigned waves, const char* cue) { o_start = (StartF)start; return Start(self, sounds, waves, cue, true); }
