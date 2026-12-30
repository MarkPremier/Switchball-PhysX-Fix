// balltest : HD's four balls in HD's own PhysX, seen through the mod DLL, with the "2007 ball" row off, on, and off again in the middle of a level.
// Ball values are those of physic.vnp / actor.vna of both games. The last part lets a changed ball run a course next to a ball made with 2007's numbers.
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "NxPhysics.h"
struct Kind { const char* n; float density, grip; NxCombineMode mode; float lin, ang; };
struct World { const char *level, *n; Kind marble, power; };
static int bad, all; static NxPhysicsSDK* k; static void (*Row)(int); static int (*Used)();
static void Ok(bool ok, const std::string& what) { all++; bad += !ok; printf("%s %s\n", ok ? "ok " : "BAD", what.c_str()); }
static void Open(const char* level) { std::string f = std::string("a/") + level + ".vnl"; FILE* h = fopen(f.c_str(), "rb"); if (h) fclose(h); else printf("BAD no %s\n", f.c_str()), bad++; }
static NxScene* Scene(const char* level) { Open(level); NxSceneDesc d; d.gravity = NxVec3(0, -9.81f, 0); NxScene* s = k->createScene(d); s->setTiming(1.f / 60, 8, NX_TIMESTEP_VARIABLE); NxPlaneShapeDesc p; NxActorDesc a; a.shapes.push_back(&p); s->getMaterialFromIndex(0)->setDynamicFriction(.7f); s->getMaterialFromIndex(0)->setStaticFriction(.8f); s->createActor(a); return s; }
static NxActor* Ball(NxScene* s, const Kind& b, NxVec3 at) {
    NxMaterialDesc m; m.staticFriction = m.dynamicFriction = b.grip; m.restitution = .1f; m.frictionCombineMode = b.mode; NxSphereShapeDesc h; h.radius = .3f; h.group = 7; h.materialIndex = s->createMaterial(m)->getMaterialIndex();
    NxBodyDesc y; y.linearDamping = b.lin; y.angularDamping = b.ang; y.maxAngularVelocity = 100; NxActorDesc a; a.shapes.push_back(&h); a.body = &y; a.density = b.density; a.globalPose.t = at; return s->createActor(a);
}
static void Go(NxScene* s, int n = 1) { while (n--) { s->simulate(1.f / 120); s->flushStream(); s->fetchResults(NX_ALL_FINISHED, true); } }
struct All { float mass, sg, dg, lin, ang; NxVec3 in; int mode; bool operator==(const All& o) const { return !memcmp(this, &o, sizeof o); } };
static All Get(NxScene* s, NxActor* a) { NxMaterial* m = s->getMaterialFromIndex(a->getShapes()[0]->getMaterial()); All x; memset(&x, 0, sizeof x); x = { a->getMass(), m->getStaticFriction(), m->getDynamicFriction(), a->getLinearDamping(), a->getAngularDamping(), a->getMassSpaceInertiaTensor(), (int)m->getFrictionCombineMode() }; return x; }
static bool Near(float a, float b) { return fabsf(a - b) < 1e-3f * fabsf(b) + 1e-6f; }
static bool Is07(const All& x, bool marble) { float m = 10 * 4.18879f * .027f; return Near(x.mass, m) && Near(x.in.x, .4f * m * .09f) && Near(x.in.y, x.in.x) && Near(x.in.z, x.in.x) && x.sg == .4f && x.dg == .4f && x.mode == NX_CM_AVERAGE && x.lin == .7f && x.ang == (marble ? .1f : .01f); }
int main() {
    setvbuf(stdout, 0, _IONBF, 0); HMODULE L = LoadLibraryA("PhysXLoader64.dll"); if (!L) return 1; typedef NxPhysicsSDK* (*CF)(NxU32, NxUserAllocator*, NxUserOutputStream*, const NxPhysicsSDKDesc&, NxSDKCreateError*, const char*);
    NxPhysicsSDKDesc sd; sd.flags = 3; NxSDKCreateError er; k = ((CF)GetProcAddress(L, "NxCreatePhysicsSDK"))(0x02080400, 0, 0, sd, &er, PHYSX_284_CORE_GUID); Row = (void (*)(int))GetProcAddress(L, "Water_TestBall"); Used = (int (*)())GetProcAddress(L, "Water_TestBallUsed"); if (!k || !Row || !Used) return 1; k->setParameter(NX_SKIN_WIDTH, .01f);
    const NxCombineMode A = NX_CM_AVERAGE, M = NX_CM_MIN; const Kind air = { "Airball", .5f, 1, NX_CM_MAX, .9f, .1f }, metal = { "Metalball", 72, .3f, A, .7f, .01f }, crate = { "crate", 9, .2f, A, .7f, .7f };
    const World w[] = { { "skyworld2", "Sky", { "Marble", 9, .2f, A, .7f, .7f }, { "Powerball", 10, .4f, A, .7f, .01f } }, { "iceworld3", "Ice", { "Marble", 9, .08f, M, .7f, .7f }, { "Powerball", 9, .4f, A, .7f, .01f } }, { "caveworld5", "Cave", { "Marble", 9, .2f, A, .7f, .1f }, { "Powerball", 9, .2f, M, .7f, .01f } }, { "cloudworld1", "Cloud", { "Marble", 9, .2f, A, .7f, .7f }, { "Powerball", 9, .2f, A, .7f, .01f } }, { "lavaworld6", "Lava", { "Marble", 10, .4f, A, .7f, .1f }, { "Powerball", 10, .4f, A, .7f, .01f } } };
    for (auto& x : w) {
        printf("-- %s\n", x.n); Row(0); NxScene* s = Scene(x.level); NxActor* b[5]; const Kind* kinds[] = { &x.marble, &x.power, &air, &metal, &crate }; for (int i = 0; i < 5; i++) b[i] = Ball(s, *kinds[i], NxVec3(i * 2.f, 1, 0)); b[4]->getShapes()[0]->setGroup(13);
        All hd[5]; for (int i = 0; i < 5; i++) hd[i] = Get(s, b[i]); auto same = [&](int a, int e) { bool r = true; for (int i = a; i < e; i++) r &= Get(s, b[i]) == hd[i]; return r; };
        Go(s, 30); Ok(same(0, 5) && !Used(), "HD ball: nothing is touched"); Row(1); Go(s); Ok(Is07(Get(s, b[0]), true), "Marble has 2007's numbers"); Ok(Is07(Get(s, b[1]), false), "Powerball has 2007's numbers"); Ok(same(2, 5), "Airball, Metalball and a crate are untouched"); Ok(Used() != 0, "the level counts as played with the 2007 ball");
        Go(s, 300); Ok(Is07(Get(s, b[0]), true) && Is07(Get(s, b[1]), false), "still so after 300 steps"); b[0]->updateMassFromShapes(x.marble.density, 0); b[0]->setAngularDamping(x.marble.ang); Go(s); Ok(Is07(Get(s, b[0]), true), "and when the game sets the mass again");
        s->releaseActor(*b[1]); b[1] = Ball(s, x.power, NxVec3(2, 1, 0)); Go(s); Ok(Is07(Get(s, b[1]), false), "a new ball in the same level gets them too"); Row(0); Go(s); Ok(same(0, 5), "back to HD: every number exactly as before"); Ok(Used() != 0, "the level still counts as played with it"); Row(1); Go(s, 5); Row(0); Go(s, 5); Ok(same(0, 5), "and again"); k->releaseScene(*s);
        Row(0); s = Scene(x.level); b[0] = Ball(s, x.marble, NxVec3(0, 1, 0)); Go(s, 3); Ok(!Used(), "a fresh start is clean"); k->releaseScene(*s);
    }
    printf("-- races and co-op\n"); for (const char* l : { "race1", "coop3", "menu", "skyworld22" }) { FILE* f = fopen("physx_water/menu.txt", "w"); fputs("water=1\nball=1\n", f); fclose(f); NxScene* s = Scene(l); NxActor* b = Ball(s, w[0].marble, NxVec3(0, 1, 0)); All a = Get(s, b); Row(1); Go(s, 60); Ok(Get(s, b) == a && !Used(), std::string(l) + " keeps HD's ball"); k->releaseScene(*s); }
    { NxScene* s = Scene("skyworld2"); NxActor* b = Ball(s, w[0].marble, NxVec3(0, 1, 0)); Go(s, 3); Ok(Is07(Get(s, b), true), "the saved choice is used when a level starts"); k->releaseScene(*s); }
    printf("-- the same course\n"); for (int v = 0; v < 10; v++) { const World& x = w[v % 5]; bool marble = v < 5; const Kind& h = marble ? x.marble : x.power; Kind o = { "2007", 10, .4f, A, .7f, marble ? .1f : .01f }; std::vector<NxVec3> path[3];
        for (int r = 0; r < 3; r++) { Row(0); NxScene* s = Scene(r == 1 ? x.level : "race1"); NxActor* b = Ball(s, r ? (r == 1 ? h : o) : h, NxVec3(0, .5f, 0)); Row(r == 1); { FILE* f = fopen("physx_water/menu.txt", "w"); fprintf(f, "ball=%d\n", r == 1); fclose(f); }
            for (int i = 0; i < 1200; i++) { NxVec3 f(0, 0, 0); if (i > 60 && i < 900) f = NxVec3(cosf(i * .01f), 0, sinf(i * .013f)) * 6; b->addForce(f); Go(s); path[r].push_back(b->getGlobalPosition()); } k->releaseScene(*s); }
        float off = 0, hdOff = 0; for (size_t i = 0; i < path[1].size(); i++) { off = fmaxf(off, (path[1][i] - path[2][i]).magnitude()); hdOff = fmaxf(hdOff, (path[0][i] - path[2][i]).magnitude()); } char t[160]; sprintf(t, "%s %s runs like the real 2007 ball: at most %.4f apart (HD's own ball: %.2f)", x.n, marble ? "Marble" : "Powerball", off, hdOff); Ok(off < .02f, t); }
    printf("%d checks, %d bad\n", all, bad); return bad != 0;
}
