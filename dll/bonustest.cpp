// bonustest <switchball.exe> : maps the game file without running it, installs the bonus level hooks on it and drives them.
// The game's own functions behind the hooks are replaced by recorders; its value lookup and message sender run for real.
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
static BYTE* x; static std::string seen; static int g_store = 0; static BYTE profile[0x5000]; static int bad;
static void Put(unsigned rva, void* fn) { DWORD o; VirtualProtect(x + rva, 16, PAGE_EXECUTE_READWRITE, &o); BYTE j[12] = { 0x48, 0xB8 }; memcpy(j + 2, &fn, 8); j[10] = 0xFF; j[11] = 0xE0; memcpy(x + rva, j, 12); }
template <class T> static void Set(unsigned rva, T v) { DWORD o; VirtualProtect(x + rva, sizeof v, PAGE_EXECUTE_READWRITE, &o); memcpy(x + rva, &v, sizeof v); }
static void* At(unsigned site) { return x + site + 5 + *(int*)(x + site + 1); }
static void Ok(bool ok, const char* what) { printf("%s %s\n", ok ? "ok " : "BAD", what); bad += !ok; }
static void Is(const std::string& want, const char* what) { bool ok = seen == want; printf("%s %s: %s\n", ok ? "ok " : "BAD", what, seen.empty() ? "nothing" : seen.c_str()); bad += !ok; seen.clear(); }
static void Send(void*, unsigned id, const void* p, unsigned n) { char t[80]; sprintf(t, "message %x level %d size %u;", id, *(const int*)p, n); seen += t; }
static void Level(void*, int n) { seen += "level " + std::to_string(n) + ";"; } static void Music(void*, int n) { seen += "music " + std::to_string(n) + ";"; } static void Award(void*, int n) { seen += "award " + std::to_string(n) + ";"; }
static void Open(const char* n) { seen += std::string("page ") + n + ";"; }
static void Class(const char* page, const char* name, bool on) { seen += std::string(page) + " " + name + (on ? " on;" : " off;"); }
static void Tutor(void*) { seen += "help " + std::to_string(*(int*)(x + 0x42b8c4)) + ";"; }
static bool Inside(void*, void*) { return true; } static void Loading(void*) { seen += "loading " + std::to_string(g_store) + ";"; } static void Press(void*, const char* id) { seen += std::string("own ") + (id ? id : "none") + ";"; }
static void Shown(void*) { int n = 0; for (int i = 0; i < 64; i++) n += profile[0x4d0 + i] != 0; seen += "worlds shown, " + std::to_string(n) + " locked;"; }
static void Write(const char* p, const char* t) { FILE* f = fopen(p, "wb"); fputs(t, f); fclose(f); }
static std::string Read(const char* p) { FILE* f = fopen(p, "rb"); if (!f) return "none"; char t[64] = {}; fread(t, 1, 63, f); fclose(f); return t; }
static void Relocate() {      // Windows maps an EXE this way without moving its addresses, so do that here
    auto* nt = (IMAGE_NT_HEADERS*)(x + ((IMAGE_DOS_HEADER*)x)->e_lfanew); auto d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC]; if (*(BYTE**)(x + 0x362d50) == x + 0x4c6b0) return;
    long long by = *(BYTE**)(x + 0x362d50) - (BYTE*)0; by = (long long)(x + 0x4c6b0) - by; DWORD o; int n = 0;
    for (BYTE* p = x + d.VirtualAddress, *e = p + d.Size; p < e;) { auto* b = (IMAGE_BASE_RELOCATION*)p; if (!b->SizeOfBlock) break; WORD* w = (WORD*)(b + 1); VirtualProtect(x + b->VirtualAddress, 4096, PAGE_EXECUTE_READWRITE, &o);
        for (unsigned i = 0; i < (b->SizeOfBlock - 8) / 2; i++) if (w[i] >> 12 == IMAGE_REL_BASED_DIR64) { *(long long*)(x + b->VirtualAddress + (w[i] & 4095)) += by; n++; } p += b->SizeOfBlock; }
    printf("moved %d addresses\n", n);
}
static void Page(void*) { seen += "settings;"; } static void Other(void*, const char* id, int dir) { seen += std::string(id ? id : "none") + " dir " + std::to_string(dir) + ";"; } static void Pick(const char* id, int n) { seen += std::string(id) + "=" + std::to_string(n) + ";"; } static int Count(void*) { return 2; }
static void* Upload(void*, int table, void*) { seen += "upload " + std::to_string(table) + ";"; return (void*)(long long)table; } static void Tell(int id, const void*, unsigned n) { char t[40]; sprintf(t, "tell %x %u;", id, n); seen += t; }
static unsigned char got[0x1c054]; static unsigned made[0xa0], gotId, gotSize;
static void GotSend(unsigned id, void* q, unsigned n) { gotId = id; gotSize = n; memcpy(got, q, n); } static void GotTell(void*, unsigned id, const void* q, unsigned n) { gotId = id; gotSize = n; memcpy(made, q, n); }
int main(int c, char** v) { setvbuf(stdout, 0, _IONBF, 0);
    HMODULE L = LoadLibraryA("PhysXLoader64.dll"); x = (BYTE*)LoadLibraryExA(v[1], 0, DONT_RESOLVE_DLL_REFERENCES); if (!L || !x) { printf("not loaded %lu\n", GetLastError()); return 1; }
   Relocate(); auto hook = (void (*)(BYTE*))GetProcAddress(L, "Water_TestHook"); hook(x);
    static const struct { const char* file; int n; unsigned press, handler; } all[] = { { "caveworld5", 16, 0x364c30, 0x588e0 }, { "cloudworld5", 22, 0x364cd0, 0x58d30 }, { "iceworld6", 11, 0x364ec0, 0x5a510 }, { "lavaworld4", 27, 0x364f60, 0x5a960 } };
    Put(0x33be30, (void*)(void* (*)(void*, const void*, size_t))memcpy); Put(0x2689c0, (void*)Send); Put(0x97e90, (void*)Level); Put(0xac1e0, (void*)Music); Put(0xbb770, (void*)Award); Put(0x77b40, (void*)Inside); Put(0x4c6b0, (void*)Loading); Put(0x149b0, (void*)Class); Put(0x5c3f0, (void*)Tutor); for (auto& a : all) Put(a.handler, (void*)Press); Put(0x5b080, (void*)Shown);
    // one listener for 0x708, as a std::map node with the object at +0x28
    static int ids[] = { 0x700, 0x708 }; static BYTE obj[0x200]; *(int**)(obj + 0xd0) = ids; *(int**)(obj + 0xd8) = ids + 2; static std::map<unsigned long long, void*> ls; ls[1] = obj; Set(0x439138, *(void**)&ls);
    // the value store: record with a base at +0x30 and a std::map<unsigned, value**> at +0x38
    struct Value { void* data; unsigned size; }; static Value val = { &g_store, 4 }; static Value* pv = &val; static std::map<unsigned, Value**> vm; static BYTE rec[0x80]; *(unsigned*)(rec + 0x30) = 1000; vm[1000 + 0x73c] = &pv; vm[1000 + 0x73b] = nullptr; vm[1000 + 0x73d] = nullptr; memcpy(rec + 0x38, &vm, 16);
    Set(0x438728, (void*)rec); Set(0x438508, (void*)profile);
    auto level = (void (*)(void*, int))At(0x9676d); auto music = (void (*)(void*, int))At(0x9677b); auto hud = (bool (*)(int, int*))At(0x5902e); auto inside = (bool (*)(void*, void*))At(0x949c0); auto award = (void (*)(void*, int))At(0x94b0c); auto loading = *(void (**)(void*))(x + 0x362d50); int h = 0;
    Ok(*(int*)(x + 0x95ea0) == 0x7fffffff && x[0x95e9e] == 0x81, "custom levels go through the loading screen");
    level(0, 16); Is("level 16;", "HD's own Cave 5"); Ok(Read("a/caveworld5.vnl") == "HD", "its own file is read");
    for (auto& a : all) {
        auto press = *(void (**)(void*, const char*))(x + a.press); std::string f = std::string("a/") + a.file + ".vnl"; printf("-- %s\n", a.file);
        press(0, "Btn5"); Is("own Btn5;", "a normal button"); press(0, nullptr); seen.clear();
        press(0, "Btn7"); Is("message 708 level 998 size 4;", "the bonus button"); Ok(Read(f.c_str()) == "HD", "file untouched until the level starts");
        g_store = 998; loading(0); Is("loading " + std::to_string(a.n) + ";loadscreen physx on;", "loading screen"); Ok(g_store == 998, "number put back");
        level(0, 998); Is("level " + std::to_string(a.n) + ";", "level start"); music(0, 998); Is("music " + std::to_string(a.n) + ";", "music"); Ok(Read(f.c_str()) == std::string("PhysX ") + a.file, "PhysX file is read"); Ok(Read("a/menu.vnl") == "HD", "other files are not redirected");
        hud(0x73c, &h); Ok(h == 63, "display uses the spare place"); Ok(inside(0, 0), "hidden path can be found"); profile[0x490 + 998] = 1; award(profile, 998); Is("", "no award"); Ok(!profile[0x490 + 998] && !inside(0, 0), "found once, save data clean");
        x[0x4384d4] = 1; g_store = 999; level(0, 999); Is("level 999;", "back to the menu"); Ok(!x[0x4384d4], "goes to the main menu"); Ok(Read(f.c_str()) == "HD", "HD's file again"); loading(0); Is("loading 999;loadscreen physx off;", "menu loading screen"); g_store = a.n; loading(0); Is("loading " + std::to_string(a.n) + ";loadscreen physx off;", "HD's own level keeps its picture"); g_store = 999; hud(0x73c, &h); Ok(h == 999, "display untouched elsewhere"); Ok(inside(0, 0), "hidden paths work again"); award(profile, 5); Is("award 5;", "awards work"); music(0, 999); Is("music 999;", "menu music");
        level(0, a.n); Is("level " + std::to_string(a.n) + ";", "HD's own version"); Ok(Read(f.c_str()) == "HD", "and its own file");
    }
    { auto help = *(void (**)(void*))(x + 0x365440); for (int i : { 0, 3, 23, 24, 999, -1 }) { *(int*)(x + 0x42b8c4) = i; help(0); Is("help " + std::to_string(i) + ";slevel_tutorial physx " + (i == 24 ? "on;" : "off;"), i == 24 ? "the water cannon help window gets its text" : "another help window stays as it is"); } }
    Put(0x24eb0, (void*)Open); Put(0x33c06f, (void*)(int (*)(const char*, const char*))strcmp); static BYTE menu[0x80]; static const char* btn[] = { "Btn1", "Btn2", "Btn3", "Btn4", "Btn5" }; for (int i = 0; i < 5; i++) *(const char**)(menu + 8 + i * 0x18) = btn[i];
    auto world = *(void (**)(void*, const char*))(x + 0x3650b0); static const char* page[] = { "sky", "ice", "cave", "cloud", "lava" }; memset(profile + 0x4d0, 1, 30); profile[0x4d0] = 0; printf("-- worlds\n");
    for (int i = 0; i < 5; i++) { world(menu, btn[i]); Is(std::string("page single_level_") + page[i] + ";", i ? "a locked world opens once" : "Sky World opens once"); profile[0x4d0 + i * 6 + 2] = 0; world(menu, btn[i]); Is(std::string("page single_level_") + page[i] + ";", "an unlocked world opens once"); }
    world(menu, "NavButton_Ring"); Is("", "the back button opens nothing"); world(menu, nullptr); Is("", "no button"); memset(profile + 0x4d0, 1, 30); world(menu, "Btn1"); Is("", "Sky World is left to HD");
    auto press = *(void (**)(void*, const char*))(x + all[0].press); press(0, "Btn7"); seen.clear(); level(0, 3); seen.clear(); level(0, 998); Is("level 998;", "an old pick is forgotten"); Ok(Read("a/caveworld5.vnl") == "HD", "and not redirected");
    DeleteFileA("physx_water\\levels\\caveworld5.vnl"); press(0, "Btn7"); Is("", "missing PhysX file: button does nothing");
    { printf("-- cloth picture\n"); Put(0x263810, (void*)GotSend);
        Put(0x2689c0, (void*)GotTell);
        auto send = (void (*)(unsigned, void*, unsigned))At(0xd9987); auto tell = (void (*)(void*, unsigned, void*, unsigned))At(0xf12ef); Ok((unsigned char*)send != x + 0x263810 && (unsigned char*)tell != x + 0x2689c0, "both hooks are in the game code");
        static unsigned d[0xa0]; d[0] = 77; d[0x58 / 4] = 0x40; d[0x5c / 4] = 18; d[0x68 / 4] = 24; tell(0, 0x30a, d, 0x280); Ok(gotId == 0x30a && gotSize == 0x280 && made[0] == 77 && made[0x5c / 4] == 2700 && made[0x68 / 4] == 8190, "a new cloth gets room for fine edges"); tell(0, 0x30a, d, 0x280); Ok(made[0x5c / 4] == 2700, "a second listener gets the same");
        static unsigned char m[0x1c054]; auto fill = [&](float swing, bool torn) { memset(m, 0, sizeof m); *(unsigned*)m = 77; *(unsigned*)(m + 8) = torn ? 10 : 9; float* q = (float*)(m + 0xc); for (int i = 0; i < 9; i++) { q[i * 3] = 5 + (i % 3) * .1f + swing; q[i * 3 + 1] = -swing; q[i * 3 + 2] = 7 + (i / 3) * .1f + swing * i; } if (torn) { q[27] = q[12] + .02f; q[28] = q[13]; q[29] = q[14]; }
            for (int i = 0; i < 10; i++) ((float*)(m + 0x800c))[i * 3 + 1] = 1; *(unsigned*)(m + 0x1000c) = 24; unsigned short* t = (unsigned short*)(m + 0x10010); int k = 0; for (int y = 0; y < 2; y++) for (int c = 0; c < 2; c++) { int i = y * 3 + c; for (int v : { i, i + 3, i + 1, i + 1, i + 3, i + 4 }) t[k++] = (unsigned short)v; } if (torn) for (int j = 12; j < 24; j++) if (t[j] == 4) t[j] = 9; };
        float* uv = (float*)(got + 0x14054); float first[18]; fill(0, false); send(0x315, m, sizeof m); memcpy(first, uv, sizeof first); bool ok = true; for (int i = 0; i < 9; i++) ok &= fabsf(uv[i * 2] - 2 * (5 + (i % 3) * .1f)) < 1e-4f && fabsf(uv[i * 2 + 1] - 2 * (7 + (i / 3) * .1f)) < 1e-4f; Ok(gotId == 0x315 && gotSize == 0x1c054 && *(unsigned*)(got + 0x14050) && ok, "whole cloth looks as in HD");
        fill(.8f, false); send(0x315, m, sizeof m); Ok(!memcmp(first, uv, sizeof first), "texture stays put when the cloth swings"); fill(.8f, true); send(0x315, m, sizeof m); unsigned n = *(unsigned*)(got + 8); Ok(!memcmp(first, uv, sizeof first) && uv[18] == first[8] && uv[19] == first[9], "and when it tears; the new point keeps its texture"); Ok(n > 10 && n <= 2700 && *(unsigned*)(got + 0x1000c) == 8190, "torn edges drawn finer");
        fill(.8f, true); *(unsigned*)m = 78; send(0x315, m, sizeof m); Ok(*(unsigned*)(got + 8) == 10 && *(unsigned*)(got + 0x1000c) == 24, "a cloth without room keeps its triangles"); fill(0, true); ((unsigned*)m)[0] = 77; *(unsigned*)(m + 0x14050) = 5; float mark = 3.5f; memcpy(m + 0x14054, &mark, 4); send(0x315, m, sizeof m); Ok(uv[0] == 3.5f && *(unsigned*)(got + 0x1000c) == 24, "ropes are left alone"); int other = 5; send(0x700, &other, 4); Ok(gotId == 0x700 && gotSize == 4, "other messages pass through"); Put(0x2689c0, (void*)Send); seen.clear(); }
    printf("-- unlocking\n"); { auto show = *(void (**)(void*))(x + 0x365098); auto lock = profile + 0x4d0; int* best = (int*)(profile + 0xc); const char *U = "physx_water\\unlock.txt", *M = "physx_water\\my_unlocks.txt"; memset(profile, 0, sizeof profile); memset(lock, 1, 64); lock[0] = 0; *(int*)profile = 9; DeleteFileA(U); DeleteFileA(M);
        BYTE before[0x4878]; memcpy(before, profile, sizeof before); auto others = [&]() { return !memcmp(before, profile, 0x4d0) && !memcmp(before + 0x4ee, profile + 0x4ee, sizeof before - 0x4ee); };
        show(0); Is("worlds shown, 63 locked;", "nothing asked: nothing changes"); Write(U, "all\r\n"); *(int*)profile = 8; show(0); Is("worlds shown, 63 locked;", "another save version is left alone"); *(int*)profile = 9; show(0); Is("worlds shown, 34 locked;", "30 levels open"); Ok(others(), "nothing else in the save changed"); Ok(Read(M) == "011111111111111111111111111111", "own unlocks noted");
        show(0); Is("worlds shown, 34 locked;", "again: no change"); Ok(Read(M) == "011111111111111111111111111111", "note not overwritten"); for (int i = 0; i < 5; i++) { world(menu, btn[i]); Is(std::string("page single_level_") + page[i] + ";", "world opens once"); }
        best[0] = 5000; best[8] = 5000; profile[0x514] = 1; memcpy(before, profile, sizeof before); Write(U, "mine"); show(0); Is("worlds shown, 59 locked;", "locked again except what was earned"); Ok(!lock[0] && !lock[1] && !lock[6] && !lock[8] && !lock[9] && lock[2] && lock[7] && lock[10], "the right ones"); Ok(others(), "times kept"); Ok(Read(U) == "none" && Read(M) == "none", "files gone"); show(0); Is("worlds shown, 59 locked;", "stays that way");
        Set(0x438508, (void*)nullptr); Write(U, "all"); show(0); seen.clear(); Ok(true, "no profile: no crash"); Set(0x438508, (void*)profile); DeleteFileA(U); }
    printf("-- settings page\n"); { Put(0x4b710, (void*)Page); Put(0x4b8c0, (void*)Other); Put(0x15280, (void*)Pick); Put(0x24b20, (void*)Count); Put(0x26b220, (void*)Upload); Put(0x263810, (void*)Tell); const char* F = "physx_water\\menu.txt"; DeleteFileA(F);
        auto show = *(void (**)(void*))(x + 0x362460); auto change = *(void (**)(void*, const char*, int))(x + 0x362498); auto write = *(void* (**)(void*, int, void*))(x + 0x3a3bf8); auto row = (void (*)(int))GetProcAddress(L, "Water_TestBall");
        show(0); Is("settings;Chooser7=1;Chooser8=0;", "first time: realistic water, HD ball"); change(0, "Chooser3", 3); Is("Chooser3 dir 3;", "the game's own rows stay the game's"); change(0, nullptr, 3); Is("none dir 3;", "no row"); Ok(Read(F) == "none", "nothing saved yet");
        change(0, "Chooser8", 3); Is("Chooser8=1;", "ball to 2007"); Ok(Read(F) == "water=1\nball=1\n" || Read(F) == "water=1\r\nball=1\r\n", "saved"); std::string kept = Read(F); change(0, "Chooser8", 3); Is("Chooser8=1;", "already at the last one"); Ok(Read(F) == kept, "same"); change(0, "Chooser7", 2); Is("Chooser7=0;", "water to 2007"); show(0); Is("settings;Chooser7=0;Chooser8=1;", "both remembered");
        change(0, "Chooser8", 2); Is("Chooser8=0;", "ball back to HD"); change(0, "Chooser7", 1); Is("Chooser7=1;", "water forward"); Write(F, "water=0\nball=1\n"); show(0); Is("settings;Chooser7=0;Chooser8=1;", "read from the file"); Write(F, "junk"); show(0); Is("settings;Chooser7=0;Chooser8=1;", "a broken file changes nothing"); DeleteFileA(F);
        Ok(write(0, 5, 0) == (void*)5, "HD ball: the time goes to the online table"); Is("upload 5;", "as in HD"); auto used = (void (*)(int))GetProcAddress(L, "Water_TestMark"); used(1); Ok(!write(0, 5, 0), "2007 ball: no upload"); Is("tell 72a 0;", "and the game is told it is over"); Ok(!write(0, 30, 0), "last level too"); seen.clear(); Ok(write(0, 32, 0) == (void*)32, "race tables are left alone"); seen.clear(); used(0); Ok(write(0, 30, 0) == (void*)30, "next level counts again"); seen.clear(); row(0); }
    Ok(*(void**)(x + 0x3cbef8 + 0x108) != x + 0x3127c0, "music patch accepted by the real game file");
    printf("%d bad\n", bad); return bad;
}
