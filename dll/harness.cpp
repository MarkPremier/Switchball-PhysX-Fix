// Runs a level's collision shapes and the water DLL without the game. harness <level> <seconds> [push] [drops every n s]
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include "NxPhysics.h"
#include "NxCooking.h"
#include "NxStream.h"
class Mem : public NxStream {
public:
    std::vector<NxU8> d; mutable size_t at = 0;
    NxU8 readByte() const override { NxU8 v; readBuffer(&v, 1); return v; } NxU16 readWord() const override { NxU16 v; readBuffer(&v, 2); return v; } NxU32 readDword() const override { NxU32 v; readBuffer(&v, 4); return v; }
    float readFloat() const override { float v; readBuffer(&v, 4); return v; } double readDouble() const override { double v; readBuffer(&v, 8); return v; }
    void readBuffer(void* b, NxU32 n) const override { memcpy(b, d.data() + at, n); at += n; }
    NxStream& storeByte(NxU8 v) override { return storeBuffer(&v, 1); } NxStream& storeWord(NxU16 v) override { return storeBuffer(&v, 2); } NxStream& storeDword(NxU32 v) override { return storeBuffer(&v, 4); }
    NxStream& storeFloat(NxReal v) override { return storeBuffer(&v, 4); } NxStream& storeDouble(NxF64 v) override { return storeBuffer(&v, 8); }
    NxStream& storeBuffer(const void* b, NxU32 n) override { d.insert(d.end(), (NxU8*)b, (NxU8*)b + n); return *this; }
};
#pragma pack(push, 1)
struct Inst { int mesh, kind, group, moving; float density, sf, df, m[12]; };
#pragma pack(pop)
int main(int c, char** v) {
    std::string lv = v[1]; float secs = (float)atof(v[2]); bool push = c > 3 && atoi(v[3]);
    HMODULE L = LoadLibraryA("PhysXLoader64.dll"); if (!L) { printf("no dll %lu\n", GetLastError()); return 1; }
    typedef NxPhysicsSDK* (*CF)(NxU32, NxUserAllocator*, NxUserOutputStream*, const NxPhysicsSDKDesc&, NxSDKCreateError*, const char*); typedef NxCookingInterface* (*KF)(NxU32, const char*);
    NxPhysicsSDKDesc sd; sd.flags = 3; NxSDKCreateError er; NxPhysicsSDK* k = ((CF)GetProcAddress(L, "NxCreatePhysicsSDK"))(0x02080400, 0, 0, sd, &er, PHYSX_284_CORE_GUID); if (!k) { printf("sdk error %d\n", er); return 1; }
    NxCookingInterface* ck = ((KF)GetProcAddress(L, "NxGetCookingLib"))(0x02080400, PHYSX_284_CORE_GUID); if (!ck || !ck->NxInitCooking()) { printf("no cooking\n"); return 1; }
    k->setParameter(NX_SKIN_WIDTH, 0.01f); NxSceneDesc cd; cd.gravity = NxVec3(0, -9.81f, 0); NxScene* s0 = k->createScene(cd); if (FILE* x = fopen("menu.vnl", "rb")) fclose(x); for (int i = 0; i < 5; i++) { s0->simulate(1.f / 60); s0->flushStream(); s0->fetchResults(NX_RIGID_BODY_FINISHED, true); }
    { std::string base = lv.substr(lv.find_last_of("/\\") + 1); ((int (*)(const char*))GetProcAddress(L, "Water_TestBonus"))(base.c_str()); }
    if (FILE* x = fopen((lv + ".vnl").c_str(), "rb")) fclose(x);          // the game opens the level, then makes a new scene for it
    NxScene* s = k->createScene(cd); s0->simulate(1.f / 60); s0->flushStream(); s0->fetchResults(NX_RIGID_BODY_FINISHED, true); k->releaseScene(*s0); float fps = getenv("FPS") ? (float)atof(getenv("FPS")) : 120; s->setTiming(1.f / 60, getenv("ITER") ? atoi(getenv("ITER")) : 8, getenv("FIXED") ? NX_TIMESTEP_FIXED : NX_TIMESTEP_VARIABLE);
    for (int i : { 0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 17, 18 }) s->setGroupCollisionFlag(10, (NxCollisionGroup)i, false);
    FILE* f = fopen((lv + ".scene").c_str(), "rb"); int nm, ni; fread(&nm, 4, 1, f); fread(&ni, 4, 1, f);
    struct Mesh { std::string n; NxTriangleMesh* t = 0; NxConvexMesh* c = 0; NxVec3 lo, hi; }; std::vector<Mesh> ms(nm);
    for (auto& m : ms) {
        char n[33] = {}; int nv, nx; fread(n, 32, 1, f); fread(&nv, 4, 1, f); fread(&nx, 4, 1, f); std::vector<NxVec3> p(nv); std::vector<NxU16> x(nx); fread(p.data(), 12, nv, f); fread(x.data(), 2, nx, f); m.n = n;
        m.lo = m.hi = p[0]; for (auto& q : p) { m.lo.min(q); m.hi.max(q); }
        NxTriangleMeshDesc d; d.numVertices = nv; d.points = p.data(); d.pointStrideBytes = 12; d.numTriangles = nx / 3; d.triangles = x.data(); d.triangleStrideBytes = 6; d.flags = NX_MF_16_BIT_INDICES; Mem o; if (ck->NxCookTriangleMesh(d, o)) m.t = k->createTriangleMesh(o);
        NxConvexMeshDesc e; e.numVertices = nv; e.points = p.data(); e.pointStrideBytes = 12; e.flags = NX_CF_COMPUTE_CONVEX | NX_CF_INFLATE_CONVEX; Mem o2; if (ck->NxCookConvexMesh(e, o2)) m.c = k->createConvexMesh(o2);
    }
    std::vector<NxActor*> dyn; std::vector<std::string> dn; int made = 0, bad = 0; NxVec3 tapPos(0, 0, 0), tapR(0, 0, 0); NxActor* foot = 0;
    struct Part { Inst q; NxActor* a; }; std::vector<Part> parts;
    auto make = [&](const Inst& q, bool again) {
        Mesh& m = ms[q.mesh]; NxMat34 g; g.M.setColumn(0, NxVec3(q.m)); g.M.setColumn(1, NxVec3(q.m + 3)); g.M.setColumn(2, NxVec3(q.m + 6)); g.t = NxVec3(q.m + 9);
        NxMaterialDesc md; md.staticFriction = q.sf; md.dynamicFriction = q.df; static std::vector<std::pair<std::pair<float, float>, int>> mats; int mi = -1; for (auto& x : mats) if (x.first.first == q.sf && x.first.second == q.df) mi = x.second; if (mi < 0) { mi = s->createMaterial(md)->getMaterialIndex(); mats.push_back({ { q.sf, q.df }, mi }); }
        NxActorDesc a; NxBodyDesc b; NxTriangleMeshShapeDesc td; NxConvexShapeDesc xd; NxBoxShapeDesc bd; NxSphereShapeDesc sp; NxShapeDesc* sh;
        if (q.kind == 1) { bd.dimensions = (m.hi - m.lo) * 0.5f; bd.localPose.t = (m.hi + m.lo) * 0.5f; sh = &bd; } else if (q.kind == 2) { sp.radius = m.hi.x; sh = &sp; } else if (q.moving) { xd.meshData = m.c; if (!m.c) { bad++; return; } sh = &xd; } else { td.meshData = m.t; if (!m.t) { bad++; return; } sh = &td; }
        NxBoxShapeDesc t3[3]; bool tap = m.n == "WATERTANK_TAP" && !getenv("MESHTAP"); if (m.n == "WATERTANK_TAP") { tapPos = g.t; tapR = -g.M.getColumn(0); } if (getenv("NOTANK") && m.n.find("WATERTANK") == 0) return; if (m.n == "WATERTANK_TAP" && !tap) { td.meshData = m.t; sh = &td; } if (tap) { t3[0].dimensions = NxVec3(0.62f, 0.28f, 0.06f); t3[0].localPose.t = NxVec3(0, 0.83f, 0); for (int z = 1; z < 3; z++) { t3[z].dimensions = NxVec3(0.08f, 0.2f, 0.2f); t3[z].localPose.t = NxVec3(z == 1 ? 1.3f : -1.3f, 0.21f, 0); } for (auto& z : t3) { z.group = 6; z.materialIndex = (NxMaterialIndex)mi; } }
        sh->group = (NxCollisionGroup)q.group; sh->materialIndex = (NxMaterialIndex)mi; if (tap) for (auto& z : t3) a.shapes.pushBack(&z); else a.shapes.pushBack(sh); if (q.moving) { a.body = &b; a.density = q.density > 0 ? q.density : 1; } a.globalPose = g; if (a.body && again) { b.mass = 0.465f; b.massSpaceInertia = NxVec3(0.05f, 0.05f, 0.05f); a.density = 0; }   // the game makes parts anew with a mass, not a density
        NxActor* n = s->createActor(a); if (!n) { bad++; return; } made++; if (m.n.find("WATER") == 0 || m.n == "CANNON_FOOT") parts.push_back({ q, n });
        if (m.n == "CANNON_FOOT") foot = n;
        if (q.moving) { dyn.push_back(n); dn.push_back(m.n); if (m.n == "CANNON_LID" || m.n == "WATERCANNON_BARREL" || m.n == "WATERCANNON_STAND" || (m.n.find("BALL") != std::string::npos && m.n.find("CANNONBALL") == std::string::npos) || m.n[0] == 'R' || m.n[0] == 'S') n->raiseBodyFlag(NX_BF_KINEMATIC); }
        if (m.n == "WATERTANK_TAP") { tapPos = g.t; tapR = -g.M.getColumn(0); }
    };
    for (int i = 0; i < ni; i++) { Inst q; fread(&q, sizeof q, 1, f); make(q, false);
    }
    fclose(f); printf("%d bodies, %d refused\n", made, bad);
    const int at0 = getenv("PUSHAT") ? (int)(atof(getenv("PUSHAT")) * 60) : 120, every = getenv("EVERY") ? atoi(getenv("EVERY")) : 30;      // PUSHAT: when the tap is pushed (seconds); EVERY: ticks between saved frames
    bool shut = getenv("SHUT") != nullptr; float way = getenv("SOFT") ? 0.4f : 1.0f;      // SHUT pushes an open tap closed, SOFT is a slow roll
    NxActor* ball = 0; FILE* o = fopen((lv + ".frames").c_str(), "wb"); typedef int (*GetD)(float*, int); GetD gd = (GetD)GetProcAddress(L, "Water_TestDrops"); std::vector<float> buf(8 * 20000); double worst = 0, sum = 0; int steps = (int)(secs * fps);
    // ROUTE="radius density accel": steers a player-like ball from the lower platform in Cave 5 up the trough to the pump
    NxActor* rb = 0; float rr = 0, rd = 0, ra = 0, rf = 0; size_t wp = 0; const NxVec3 way5[] = { { 18.43f, 0, 18.2f }, { 18.43f, 0, 19.5f }, { 18.6f, 0, 20.3f }, { 20.5f, 0, 20.35f }, { 21.5f, 0, 21.0f }, { 21.8f, 0, 22.3f }, { 21.81f, 0, 24.3f }, { 22.9f, 0, 24.65f }, { 24.38f, 0, 24.7f }, { 24.38f, 0, 27.0f }, { 23.6f, 0, 28.0f }, { 18.9f, 0, 28.0f }, { 17.85f, 0, 26.1f } };
    const size_t nway = sizeof way5 / sizeof *way5; if (const char* e = getenv("ROUTE")) sscanf(e, "%f %f %f %f", &rr, &rd, &ra, &rf);          // a fourth value is the ball's grip, lower one wins
    typedef int (*TS)(const float*, float, float*, int); TS ts = getenv("SOUND") ? (TS)GetProcAddress(L, "Water_TestSound") : 0; float snd[48] = {}; int nts = 0;
    // AIM="x y z lift": turns the water cannon towards a point, lifted by some degrees, as a player would
    auto aim = [&]() { if (const char* e = getenv("AIM")) for (size_t i = 0; i < dyn.size(); i++) if (dn[i] == "WATERCANNON_BARREL") {
        NxVec3 to; float lift = 0; sscanf(e, "%f %f %f %f", &to.x, &to.y, &to.z, &lift); NxMat34 g = dyn[i]->getGlobalPose(); NxVec3 f = g.M.getColumn(2), d = to - g.t; d.y = 0; d.normalize(); f.y = 0; f.normalize(); if (f.dot(d) < 0) f = -f;
        NxVec3 ax = f.cross(d); float an = atan2f(ax.y, f.dot(d)); NxQuat q; q.fromAngleAxis(an * 57.29578f, NxVec3(0, 1, 0)); NxMat33 Y; Y.fromQuat(q); NxVec3 side = d.cross(NxVec3(0, 1, 0)); q.fromAngleAxis(lift, side); NxMat33 P; P.fromQuat(q); g.M = P * Y * g.M; dyn[i]->setGlobalPose(g); printf("cannon turned %.0f degrees, lifted %.0f\n", an * 57.3f, lift); } };
    int was = -1; for (int step = 0; step < steps; step++) { if (step == 120) aim();          // HD steps physics by 1/120 s, unsubdivided; t counts 1/60 s
        int t = (int)(step * 60 / fps); bool nt = t != was; was = t;
        if (rr > 0 && nt && t == 300) { NxMaterialDesc md; md.staticFriction = md.dynamicFriction = 1; if (rf > 0) { md.staticFriction = md.dynamicFriction = rf; md.frictionCombineMode = NX_CM_MIN; } NxActorDesc a; NxBodyDesc b; NxSphereShapeDesc h; h.radius = rr; h.group = 7; h.materialIndex = (NxMaterialIndex)s->createMaterial(md)->getMaterialIndex(); a.shapes.pushBack(&h); b.linearDamping = rf > 0 ? 0.7f : 0.9f; b.angularDamping = rf > 0 ? 0.01f : 0.1f; a.body = &b; a.density = rd; a.globalPose.t = NxVec3(18.43f, -8.3f + rr + 0.1f, 17.6f); rb = s->createActor(a); if (rb) rb->setMaxAngularVelocity(50); }
        if (rb && wp < nway) { NxVec3 p = rb->getGlobalPosition(), d = way5[wp] - p; d.y = 0; if (d.magnitude() < 0.3f) { printf("route: point %d reached at %.1f s, ball (%.2f %.2f %.2f)\n", (int)wp, (t - 300) / 60.f, p.x, p.y, p.z); wp++; } else { d.normalize(); rb->addForce(d * ra * rb->getMass()); } if (nt && t % 120 == 0) printf("route: %.1f s at (%.2f %.2f %.2f) heading for %d\n", (t - 300) / 60.f, p.x, p.y, p.z, (int)wp); }
        if (push && nt && t == at0) { NxActorDesc a; NxBodyDesc b; NxSphereShapeDesc h; h.radius = 0.2f; h.group = 7; a.shapes.pushBack(&h); a.body = &b; a.density = 8; a.globalPose.t = tapPos + tapR * (shut ? 2.66f : -2.2f) + NxVec3(0, 0.2f, 0); ball = s->createActor(a); if (ball) { b.flags = 0; ball->raiseBodyFlag(NX_BF_DISABLE_GRAVITY); ball->setLinearVelocity(tapR * (shut ? -way : way) * 3); dyn.push_back(ball); dn.push_back("TESTBALL"); } }
        if (getenv("RESPAWN") && nt && t == (int)(atof(getenv("RESPAWN")) * 60)) {      // like a lost ball: the game releases the water parts and makes them anew where the level puts them
            std::vector<Part> old; old.swap(parts); for (auto& q : old) { for (size_t i = 0; i < dyn.size(); i++) if (dyn[i] == q.a) { dyn.erase(dyn.begin() + i); dn.erase(dn.begin() + i); break; } s->releaseActor(*q.a); } for (auto& q : old) if (!getenv("DRY") || ms[q.q.mesh].n.find("WATERTANK") && ms[q.q.mesh].n.find("WATERCANNON")) make(q.q, true); if (getenv("DRY")) ((void (*)(int))GetProcAddress(L, "Water_TestDry"))(1); printf("respawn: %d parts made anew\n", (int)old.size());
        }
        // HOLD="up ahead": the player's ball as the game holds it in a manned cannon, fixed to the barrel; SWEEP="lift from to seconds": turns the barrel from one side to the other, in degrees
        if (const char* e = getenv("HOLD")) { static NxActor* held = 0; float up = 0, ahead = 0; sscanf(e, "%f %f", &up, &ahead); for (size_t i = 0; i < dyn.size(); i++) if (dn[i] == "WATERCANNON_BARREL") { NxMat34 g = dyn[i]->getGlobalPose(); NxVec3 p = g * NxVec3(0, up, -ahead);
            if (!held) { NxActorDesc a; NxBodyDesc b; NxSphereShapeDesc h; h.radius = 0.2f; h.group = 7; a.shapes.pushBack(&h); b.flags |= NX_BF_KINEMATIC; a.body = &b; a.density = 9; a.globalPose.t = p; held = s->createActor(a); printf("ball held at %.2f up, %.2f ahead\n", up, ahead); } else held->setGlobalPosition(p); break; } }
        if (getenv("MAN")) { static BYTE obj[0x400]; *(int*)(obj + 0x108) = 990; float now = step / fps; int st = now < 0.7f ? 1 : now > secs - 1 ? 7 : 4; ((void (*)(void*, int, int))GetProcAddress(L, "Water_TestMan"))(obj, st, st == 4);
            if (nt && (t == 120 || t == (int)(secs * 60) - 5)) { NxActor* h = 0; for (NxU32 i = 0; i < s->getNbActors(); i++) if (s->getActors()[i]->isDynamic() && s->getActors()[i]->readBodyFlag(NX_BF_KINEMATIC) && s->getActors()[i]->getShapes()[0]->getGroup() == 7 && foot && (s->getActors()[i]->getGlobalPosition() - foot->getGlobalPosition()).magnitude() < 2) h = s->getActors()[i];
                int off = 0, all = 0; if (h) for (NxU32 i = 0; i < s->getNbActors(); i++) { NxActor* q = s->getActors()[i]; int g = q->getShapes()[0]->getGroup(); if (q != h && (g == 2 || g == 3 || g == 17 || g == 18) && (q->getGlobalPosition() - foot->getGlobalPosition()).magnitude() < 2) { all++; off += (s->getActorPairFlags(*h, *q) & NX_IGNORE_PAIR) != 0; } } printf("%s: ball ignores %d of %d cannon parts\n", t == 120 ? "manned" : "left", off, all); } }
        if (const char* e = step / fps > 0.9f ? getenv("SWEEP") : nullptr) { /* once the mod has seen the cannon at rest */ static NxMat34 rest; static bool got; float lift = 0, from = 0, to = 0, sec = 1; sscanf(e, "%f %f %f %f", &lift, &from, &to, &sec); float k = (step / fps - 1) / sec; k = k < 0 ? 0 : k > 1 ? 1 : k;
            for (size_t i = 0; i < dyn.size(); i++) if (dn[i] == "WATERCANNON_BARREL") { if (!got) { rest = dyn[i]->getGlobalPose(); got = true; } NxQuat q; NxMat33 Y, P; q.fromAngleAxis(from + (to - from) * k, NxVec3(0, 1, 0)); Y.fromQuat(q); q.fromAngleAxis(lift, NxVec3(1, 0, 0)); P.fromQuat(q); NxMat34 g = rest; g.M = Y * P * rest.M; dyn[i]->setGlobalPose(g); } 
            if (nt && t % 30 == 0) { int left = 0; std::string l; for (size_t i = 0; i < dyn.size(); i++) if (dn[i].find("WOODCRATE") == 0) { NxVec3 p = dyn[i]->getGlobalPosition(); if (fabsf(p.z - 11.24f) < 1.2f && fabsf(p.x - 50.8f) < 1.6f && p.y > 9.9f) { left++; char c[40]; sprintf(c, " %.2f/%.2f", p.x, p.y); l += c; } } printf("crates: %.1f s %d on the rails%s\n", t / 60.f, left, l.c_str()); } }
        if (getenv("WAKE")) for (auto* d : dyn) if (d->getShapes()[0]->getGroup() == 12) d->wakeUp();
        if (ball && t < at0 + 120) ball->addForce(tapR * (shut ? -way : way) * 1.5f * ball->getMass() * 9.81f * 0.5f);
        if (ball && t == at0 + 120) { s->releaseActor(*ball); ball = 0; dyn.pop_back(); dn.pop_back(); }
        LARGE_INTEGER a, b, q; QueryPerformanceFrequency(&q); QueryPerformanceCounter(&a); s->simulate(1.f / fps); s->flushStream(); s->fetchResults(NX_RIGID_BODY_FINISHED, true); QueryPerformanceCounter(&b); double ms = (b.QuadPart - a.QuadPart) * 1000. / q.QuadPart; sum += ms; if (ms > worst) worst = ms;
        if (push && nt && t % 30 == 0 && t >= 90 && t <= 240) for (size_t i = 0; i < dyn.size(); i++) if (dn[i] == "WATERTANK_TAP" || dn[i] == "TESTBALL") { NxVec3 p = dyn[i]->getGlobalPosition() - tapPos; printf("t%d %s along %.2f up %.2f\n", t, dn[i].c_str(), p.dot(tapR), p.y); }
        if (ts && nt) { NxVec3 e = (getenv("ATCANNON") && foot ? foot->getGlobalPosition() : tapPos) + NxVec3(0, 1, 0); float ear[9] = { 0, 0, 1, 0, 1, 0, e.x, e.y, e.z }; nts = ts(ear, (float)atof(getenv("SOUND")), snd, 16); }
        if (gd && nt && t % every == every - 1) { int n = gd(buf.data(), 20000); int hd[2] = { t, n }; fwrite(hd, 8, 1, o); fwrite(buf.data(), 32, n, o); }
    }
    if (nts) for (int i = 0; i < nts; i++) printf("sound %d: loudness %.6f, %s, %.0f samples played\n", i, snd[i * 3], snd[i * 3 + 1] > 0 ? "on" : "off", snd[i * 3 + 2]);
    { float g[13 * 64]; int n = ((int (*)(float*, int))GetProcAddress(L, "Water_TestBowls"))(g, 64); for (int i = 0; i < n; i++) { float* m = g + 13 * i; printf("glass %d at %.2f %.2f %.2f, right %.2f %.2f %.2f, up %.2f %.2f %.2f, forward %.2f %.2f %.2f\n", *(int*)(m + 12), m[9], m[10], m[11], m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8]); } }
    fclose(o); printf("%d steps, %.2f ms average, %.2f ms worst\n", steps, sum / steps, worst);
    FILE* p = fopen((lv + ".poses").c_str(), "wb"); for (size_t i = 0; i < dyn.size(); i++) { NxMat34 g = dyn[i]->getGlobalPose(); NxF32 m[12]; g.M.getColumnMajor(m); g.t.get(m + 9); fprintf(p, "%s", dn[i].c_str()); for (float x : m) fprintf(p, " %g", x); fprintf(p, "\n"); } fclose(p);
    if (foot) { s->releaseActor(*foot); s->simulate(1.f / 60); s->flushStream(); s->fetchResults(NX_RIGID_BODY_FINISHED, true); }   // bodies going away must not crash
    if (FILE* x = fopen("menu.vnl", "rb")) fclose(x); s->simulate(1.f / 60); s->flushStream(); s->fetchResults(NX_RIGID_BODY_FINISHED, true); NxScene* s2 = k->createScene(cd); k->releaseScene(*s); for (int i = 0; i < 200; i++) { s2->simulate(1.f / 60); s2->flushStream(); s2->fetchResults(NX_RIGID_BODY_FINISHED, true); } k->releaseScene(*s2); printf("clean end\n"); return 0;
}
