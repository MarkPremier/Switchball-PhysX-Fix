// Import hooks in switchball.exe: fopen tells which level is read, D3D12CreateDevice lets render.cpp in.
#include "common.h"
void NoteFile(const char* path); extern "C" void* Render_WrapDeviceCreate(void* original);
typedef FILE* (*FopenF)(const char*, const char*); typedef errno_t (*FopenSF)(FILE**, const char*, const char*);
static FopenF o_fopen; static FopenSF o_fopen_s;
static FILE* H_fopen(const char* p, const char* m) { NoteFile(p); const char* b = BonusFile(p); return o_fopen(b ? b : p, m); }
static errno_t H_fopen_s(FILE** f, const char* p, const char* m) { NoteFile(p); const char* b = BonusFile(p); return o_fopen_s(f, b ? b : p, m); }
typedef FARPROC (WINAPI *ProcF)(HMODULE, LPCSTR); static ProcF o_proc;
static FARPROC WINAPI H_Proc(HMODULE m, LPCSTR n) { FARPROC f = o_proc(m, n); return f && (ULONG_PTR)n > 0xffff && !strcmp(n, "D3DCompile") ? (FARPROC)GlobeCompiler(n, (void*)f) : f; }      // HD fetches a second shader compiler by name
void HookImports() {
    BYTE* b = (BYTE*)GetModuleHandleW(nullptr); auto* nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); DWORD r = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress; if (!r) return;
    for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)(b + r); d->Name; d++) {
        const char* dll = (const char*)(b + d->Name); bool d3d = !_stricmp(dll, "d3d12.dll"); if (!d->OriginalFirstThunk) continue;
        auto* n = (IMAGE_THUNK_DATA*)(b + d->OriginalFirstThunk); auto* a = (IMAGE_THUNK_DATA*)(b + d->FirstThunk);
        for (; n->u1.AddressOfData; n++, a++) {
            void** slot = (void**)&a->u1.Function; bool ord = IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal); const char* s = ord ? "" : ((IMAGE_IMPORT_BY_NAME*)(b + n->u1.AddressOfData))->Name; int o = ord ? (int)IMAGE_ORDINAL(n->u1.Ordinal) : 0;
            if (!strcmp(s, "fopen")) o_fopen = (FopenF)PatchSlot(slot, (void*)H_fopen);
            else if (!strcmp(s, "fopen_s")) o_fopen_s = (FopenSF)PatchSlot(slot, (void*)H_fopen_s);
            else if (!strcmp(s, "D3DCompile")) HookGlobe(slot);
            else if (!strcmp(s, "GetProcAddress")) o_proc = (ProcF)PatchSlot(slot, (void*)H_Proc);
            else if (d3d && (!strcmp(s, "D3D12CreateDevice") || o == 101)) { void* w = Render_WrapDeviceCreate(*slot); if (w) PatchSlot(slot, w); }
        }
    }
}

// Same names and ordinals as the real loader; only SDK creation is ours.
#pragma comment(linker, "/export:NxCreateModule=PhysXLoader64_original.NxCreateModule,@1")
#pragma comment(linker, "/export:NxCreatePhysicsSDK=Water_CreatePhysicsSDK,@2")
#pragma comment(linker, "/export:NxCreatePhysicsSDKWithID=PhysXLoader64_original.NxCreatePhysicsSDKWithID,@3")
#pragma comment(linker, "/export:NxGetCookingLib=PhysXLoader64_original.NxGetCookingLib,@4")
#pragma comment(linker, "/export:NxGetCookingLibWithID=PhysXLoader64_original.NxGetCookingLibWithID,@5")
#pragma comment(linker, "/export:NxGetFoundationSDK=PhysXLoader64_original.NxGetFoundationSDK,@6")
#pragma comment(linker, "/export:NxGetPhysicsSDK=PhysXLoader64_original.NxGetPhysicsSDK,@7")
#pragma comment(linker, "/export:NxGetPhysicsSDKAllocator=PhysXLoader64_original.NxGetPhysicsSDKAllocator,@8")
#pragma comment(linker, "/export:NxGetUtilLib=PhysXLoader64_original.NxGetUtilLib,@9")
#pragma comment(linker, "/export:NxReleasePhysicsSDK=PhysXLoader64_original.NxReleasePhysicsSDK,@10")
