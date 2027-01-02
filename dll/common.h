// Shared between the physics half (water.cpp) and the drawing half (render.cpp).
#pragma once
#include <windows.h>
#include <cstdio>
#include <vector>
#include <mutex>
#include <string>
struct Drop { float x, y, z, life, vx, vy, vz, density; };
struct Settings {
    float spacing = 14, density = 1000, kernel = 2.0f, motionLimit = 3.0f, collDist = 0.085f, stiffness = 3, viscosity = 25, damping = 0.05f;
    float staticRest = 0, staticFric = 0.002f, dynRest = 0.1f, dynFric = 0.1f, push = 0.0011f;
    float tankRate = 160, tankSpeed = 2.6f, tankRadius = 0.17f, cannonRate = 900, cannonSpeed = 11, cannonRadius = 0.12f, tankLimit = 2, forceCannon = 0, tankDamping = 0.35f, tankSpacing = 12, fall = 30, fallTime = 5;   // fall: how far tank water drops past the end of its trough
    float maxDrops = 6000, tapDamping = 2.0f, wheelSpeed = 0.15f, wheelDrops = 10, contactRadius = 0.55f, draw = 1, dropSize = 0.12f, enabled = 1, packet = 16, solid = 1, sound = 1, ripple = 0.55f, size07 = 0.13f, bend07 = 0.03f, blue07 = 0.55f, rope = 1, cloth = 1, rip = 1, ripHold = 3, ripMid = 0.25f, ripLate = 0.25f, ripEdge = 0.05f, ripSlow = 1.0f, ripWait = 0.6f, pin = 1, fray = 1, real = 1, spray = 1, oldBall = 0, shadows = 2, cannonView = 1, cannonHatch = 1, cannonMouse = 0.3f, cannonPush = 0.7f, cannonLife = 10.0f, cannonRest = 1.5f, cannonBounce = 0.25f, cannonSplash = 1.4f, cannonWall = 1, cannonWood = 1, objects = 1, cannonRamp = 1, rampSpeed = 2.2f, cannonDrag = 0.006f, cannonSeep = 6, cannonFric = 0.005f, plankSplash = 1.6f, plankHold = 0.45f, globe = 2, puddle = 0, jetLow = 0.15f, cannonUp = 2.9f, cannonBack = 3.0f;          // cloth 1 = the Metalball tears cloth open in the middle, with frayed edges, 0 = as in 2007 footage: the ball drops through, the cloth stays up and keeps small rips with straight edges; real 1 = the realistic look, 0 = the 2007 look (size07, bend07, blue07: how big its drops are, how far they bend what is behind them, how blue they make it); spray: how much fine spray it has
};
extern Settings g_set;
extern std::mutex g_dropLock;            // guards g_drops and g_worldName
extern std::vector<Drop> g_drops;        // latest particles of every running fluid
extern std::string g_worldName;
struct Globe { float m[12]; int kind; }; // a blue glass in the world: its three axes, then its place; kind 0 = a water cannon's bowl, 1 = the dome on a water tank, 2 to 4 = pieces of glass tube (straight, mouth, short bend)
extern std::vector<Globe> g_globes;      // also behind g_dropLock
void* GlobeCompiler(const char* name, void* real); struct GlobeShape { float mid[3]; std::vector<Drop> mesh; };
const GlobeShape& GlobeMesh(int kind); const std::vector<float>& FogSky(const std::string& world);      // bulb.cpp; the second: 6 x 32 x 32 colours of a world's sky, which HD's fog fades to
extern HMODULE g_self;
extern std::string g_dir;                // <game>\physx_water\ .
void Log(const char* f, ...);
struct SoundSpot { bool cannon, on; float pos[3], gain; };
void SoundScene(const std::vector<SoundSpot>& s, const float* ball);   // physics thread, after every step
void SoundFrame(const float* listener, float volume); void SoundEnd();
void HookMusic(void** slot, void* expected);
void HookBonus(BYTE* exe, BYTE* cave); const char* BonusFile(const char* path); int BonusLevel();
void HookMenu(BYTE* exe); void ReadMenu(); void LoadSettings(); bool OldBallUsed();      // the settings page
bool PatchCall(BYTE* site, void* fn, BYTE*& cave);
void HookRope(BYTE* exe, BYTE* page);      // round, bent ropes
void HookCloth(BYTE* exe, BYTE* cave);     // cloth texture and torn edges
void HookShadow(BYTE* exe, BYTE* page); bool WetLevel();      // shadows of far objects; is a PhysX level loaded
void HookGlobe(void** slot);               // the water cannon's glass globe
void HookImports();                      // fopen + D3D12, called from DllMain
void* PatchSlot(void** slot, void* fn);
