// The 2007 water sounds, played with Windows' own XAudio2 at the volume, distance and direction Switchball HD uses for its effects.
#include "common.h"
#include <xaudio2.h>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
static std::mutex g_mx; static std::vector<SoundSpot> g_spots; static float g_ball[3]; static bool g_haveBall; static ULONGLONG g_fed;
static IXAudio2* g_xa; static IXAudio2MasteringVoice* g_out; static bool g_dead; static UINT32 g_ch = 2;
struct Wave { const char* file; float volume; WAVEFORMATEX f; std::vector<BYTE> d; bool ok = false; };
// file, volume from the 2007 sound.vns
static Wave g_wave[2] = { { "water_pour.wav", 1.0f }, { "water_cannon.wav", 0.25f } };
struct Voice { IXAudio2SourceVoice* v = nullptr; int wave = 0; float gain = 0; bool on = false; };
static std::vector<Voice> g_voices;

static bool LoadWave(Wave& w) {
    std::ifstream f(g_dir + w.file, std::ios::binary); std::vector<BYTE> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (b.size() < 44 || memcmp(&b[0], "RIFF", 4) || memcmp(&b[8], "WAVE", 4)) { Log("sound %s is missing", w.file); return false; }
    bool fmt = false; for (size_t p = 12; p + 8 <= b.size();) { UINT32 n; memcpy(&n, &b[p + 4], 4); if (n > b.size() - p - 8) break;
        if (!memcmp(&b[p], "fmt ", 4) && n >= 16) { memcpy(&w.f, &b[p + 8], 16); w.f.cbSize = 0; fmt = true; } else if (!memcmp(&b[p], "data", 4)) w.d.assign(b.begin() + p + 8, b.begin() + p + 8 + n); p += 8 + n + (n & 1); }
    if (!fmt || w.f.wFormatTag != 1 || w.f.nChannels != 1 || w.f.wBitsPerSample != 16 || w.d.size() < 4) { Log("sound %s has an unexpected format", w.file); w.d.clear(); return false; }
    return w.ok = true;
}
static bool Start() {
    if (g_xa) return true; if (g_dead) return false; g_dead = true;
    HMODULE m = LoadLibraryExA("xaudio2_9.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); typedef HRESULT(WINAPI* Make)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR); Make f = m ? (Make)GetProcAddress(m, "XAudio2Create") : nullptr;
    if (!f) { Log("water sounds off: no XAudio2"); return false; }
    typedef HRESULT(WINAPI* Mta)(void**); static void* cookie; HMODULE o = GetModuleHandleA("combase.dll"); if (!o) o = LoadLibraryExA("combase.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (Mta q = o ? (Mta)GetProcAddress(o, "CoIncrementMTAUsage") : nullptr) if (!cookie) q(&cookie);                    // XAudio2 needs COM; this starts it without changing the game's thread
    IXAudio2* x = nullptr; HRESULT h = f(&x, 0, XAUDIO2_DEFAULT_PROCESSOR); if (FAILED(h)) { Log("water sounds off: XAudio2 error %08lx", h); return false; }
    h = x->CreateMasteringVoice(&g_out); if (FAILED(h)) { Log("water sounds off: no sound device (%08lx)", h); x->Release(); g_out = nullptr; return false; }
    XAUDIO2_VOICE_DETAILS d; g_out->GetVoiceDetails(&d); g_ch = d.InputChannels; int n = 0; for (auto& w : g_wave) n += LoadWave(w); if (!n) { g_out->DestroyVoice(); x->Release(); g_out = nullptr; return false; }
    g_xa = x; g_dead = false; Log("water sounds ready: %d of 2 loaded, %u speakers", n, g_ch); return true;
}
static void Clear() { for (auto& v : g_voices) if (v.v) v.v->DestroyVoice(); g_voices.clear(); }
void SoundScene(const std::vector<SoundSpot>& s, const float* ball) {
    std::lock_guard<std::mutex> l(g_mx); g_spots = s; g_haveBall = ball != nullptr; if (ball) memcpy(g_ball, ball, 12); g_fed = GetTickCount64();
}
void SoundEnd() { std::lock_guard<std::mutex> l(g_mx); g_spots.clear(); Clear(); }
// Once per frame. listener is an X3DAUDIO_LISTENER: front, top, position. volume is the game's effects volume, 0 to 1.
void SoundFrame(const float* listener, float volume) {
    std::lock_guard<std::mutex> l(g_mx); static LARGE_INTEGER was, hz; LARGE_INTEGER now; QueryPerformanceCounter(&now); if (!hz.QuadPart) QueryPerformanceFrequency(&hz);
    float dt = std::min(0.1f, (float)(now.QuadPart - was.QuadPart) / hz.QuadPart); was = now;
    if (g_spots.empty() || g_set.sound <= 0 || !Start()) return;
    bool paused = GetTickCount64() - g_fed > 250; if (g_voices.size() != g_spots.size()) { Clear(); g_voices.resize(g_spots.size()); }        // no physics steps: menu or pause
    for (size_t i = 0; i < g_spots.size(); i++) {
        const SoundSpot& s = g_spots[i]; Voice& v = g_voices[i]; Wave& w = g_wave[s.cannon]; if (!w.ok) continue;
        const float *f = listener, *t = listener + 3, *p = listener + 6, *from = g_haveBall ? g_ball : p; float d[3], e[3], far2 = 0, near2 = 0;
        for (int k = 0; k < 3; k++) { d[k] = s.pos[k] - p[k]; e[k] = s.pos[k] - from[k]; far2 += d[k] * d[k]; near2 += e[k] * e[k]; }
        float dist = sqrtf(near2), fall = dist <= 2 ? 1.f : dist >= 10 ? 0.f : (10 - dist) / 8; fall *= fall;                              // 2007 muted every 3D sound at 10 units
        float want = s.on && !paused ? w.volume * 0.9f * s.gain * fall * volume * g_set.sound : 0; if (want > 1) want = 1;                         // 0.9: sfx_master_volume
        v.gain += (want - v.gain) * std::min(1.f, dt * 8); if (want == 0 && v.gain < 0.0005f) v.gain = 0;
        if (v.gain <= 0) { if (v.on) { v.v->Stop(); v.on = false; } continue; }
        if (!v.v) {
            if (FAILED(g_xa->CreateSourceVoice(&v.v, &w.f))) { v.v = nullptr; g_dead = true; Log("water sound refused"); return; }
            XAUDIO2_BUFFER b = {}; b.AudioBytes = (UINT32)w.d.size(); b.pAudioData = w.d.data(); b.LoopCount = XAUDIO2_LOOP_INFINITE; b.PlayBegin = (UINT32)(w.d.size() / 2 * i / (g_spots.size() + 1)); v.v->SubmitSourceBuffer(&b);
        }
        float right[3] = { t[1] * f[2] - t[2] * f[1], t[2] * f[0] - t[0] * f[2], t[0] * f[1] - t[1] * f[0] }, len = sqrtf(far2), pan = len > 0.01f ? (right[0] * d[0] + right[1] * d[1] + right[2] * d[2]) / len * 0.8f : 0;
        pan = pan < -0.8f ? -0.8f : pan > 0.8f ? 0.8f : pan; float a = (pan + 1) * 0.785398f, m[XAUDIO2_MAX_AUDIO_CHANNELS] = {}; if (g_ch == 1) m[0] = v.gain; else { m[0] = v.gain * cosf(a); m[1] = v.gain * sinf(a); }
        v.v->SetOutputMatrix(nullptr, 1, g_ch, m); if (!v.on) { v.v->Start(); v.on = true; }
    }
}
// Only for test/harness: spots heard, their loudness and how much has really been played.
extern "C" __declspec(dllexport) int Water_TestSound(const float* listener, float volume, float* out, int max) {
    SoundFrame(listener, volume); std::lock_guard<std::mutex> l(g_mx); int n = 0; for (auto& v : g_voices) if (n < max) { XAUDIO2_VOICE_STATE st = {}; if (v.v) v.v->GetState(&st); out[n * 3] = v.gain; out[n * 3 + 1] = v.on; out[n * 3 + 2] = (float)st.SamplesPlayed; n++; } return n;
}
