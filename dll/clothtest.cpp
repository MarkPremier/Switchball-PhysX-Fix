// clothtest <cloths.txt> : builds HD's own cloths in HD's own PhysX, with the settings found in switchball.exe (0xf0540), and drops each ball on them.
// line: name behaviour 12 corner numbers. Ball values are HD's (physic.vnp / actor.vna).
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include "NxPhysics.h"
#include "NxStream.h"
#include "NxCooking.h"
#include "cloth/NxClothMeshDesc.h"
#include "PhysXLoader.h"
struct Mem : NxStream { std::vector<NxU8> d; mutable size_t p = 0; NxU8 readByte() const override { NxU8 v; readBuffer(&v, 1); return v; } NxU16 readWord() const override { NxU16 v; readBuffer(&v, 2); return v; } NxU32 readDword() const override { NxU32 v; readBuffer(&v, 4); return v; } float readFloat() const override { float v; readBuffer(&v, 4); return v; } double readDouble() const override { double v; readBuffer(&v, 8); return v; }
    void readBuffer(void* b, NxU32 n) const override { memcpy(b, &d[p], n); p += n; } NxStream& storeByte(NxU8 v) override { return storeBuffer(&v, 1); } NxStream& storeWord(NxU16 v) override { return storeBuffer(&v, 2); } NxStream& storeDword(NxU32 v) override { return storeBuffer(&v, 4); } NxStream& storeFloat(NxReal v) override { return storeBuffer(&v, 4); } NxStream& storeDouble(NxF64 v) override { return storeBuffer(&v, 8); } NxStream& storeBuffer(const void* b, NxU32 n) override { d.insert(d.end(), (NxU8*)b, (NxU8*)b + n); return *this; } };
struct Ball { const char* n; float density, fric, rest, lin, ang; };
static long long g_frames, g_badMsg; static unsigned g_mostV, g_mostT; static double g_most;
static void Check(BYTE* g, unsigned nv, unsigned ni) {       // what the renderer would be given: numbers sane, texture evenly spread, every triangle small
    unsigned n = *(unsigned*)(g + 8), m = *(unsigned*)(g + 0x1000c), f = *(unsigned*)(g + 0x14050); float *p = (float*)(g + 0xc), *u = (float*)(g + 0x14054); unsigned short* x = (unsigned short*)(g + 0x10010); g_frames++; unsigned real = 0; bool bad = n < nv || n > 2700 || m != 8190 || !f;
    for (unsigned i = 0; i < n * 3; i++) bad |= !(fabsf(p[i]) < 1e5f); for (unsigned i = 0; i < n * 2; i++) bad |= !(fabsf(u[i]) < 1e5f);
    for (unsigned i = 0; i < m; i += 3) { if (x[i] >= n || x[i + 1] >= n || x[i + 2] >= n) { bad = true; break; } if (x[i] == x[i + 1]) continue; real++; for (int k = 0; k < 3; k++) { unsigned a = x[i + k], b = x[i + (k + 1) % 3]; g_most = std::max(g_most, (double)hypotf(u[a * 2] - u[b * 2], u[a * 2 + 1] - u[b * 2 + 1])); } }
    g_mostV = std::max(g_mostV, n); g_mostT = std::max(g_mostT, real); g_badMsg += bad;
}
int main(int c, char** v) {
    HMODULE L = LoadLibraryA(getenv("MOD") ? "PhysXLoader64.dll" : "PhysXLoader64_original.dll"); if (!L) return 1;
    typedef NxPhysicsSDK* (*CF)(NxU32, NxUserAllocator*, NxUserOutputStream*, const NxPhysicsSDKDesc&, NxSDKCreateError*, const char*); typedef NxCookingInterface* (*KF)(NxU32, const char*);
    NxPhysicsSDKDesc sd; sd.flags = 3; NxSDKCreateError er; NxPhysicsSDK* k = ((CF)GetProcAddress(L, "NxCreatePhysicsSDK"))(0x02080400, 0, 0, sd, &er, PHYSX_284_CORE_GUID); if (!k) { printf("sdk error %d\n", er); return 1; }
    NxCookingInterface* ck = ((KF)GetProcAddress(L, "NxGetCookingLib"))(0x02080400, PHYSX_284_CORE_GUID); if (!ck || !ck->NxInitCooking()) return 1; k->setParameter(NX_SKIN_WIDTH, 0.01f);
    const Ball balls[] = { { "none", 0, 0, 0, 0, 0 }, { "Airball", .5f, 1, 1, .9f, .1f }, { "Marble", 9, .2f, .1f, .7f, .7f }, { "Powerball", 9, .2f, .1f, .7f, .01f }, { "Metalball", 72, .3f, .05f, .7f, .01f } };
    bool roll = getenv("ROLL") != nullptr; float extra = getenv("DROP") ? (float)atof(getenv("DROP")) : 0.5f, tear = getenv("TEAR") ? (float)atof(getenv("TEAR")) : 0;
    char name[64], how[64]; NxVec3 q[4]; FILE* f = fopen(v[1], "r");
    while (fscanf(f, "%63s %63s %f %f %f %f %f %f %f %f %f %f %f %f", name, how, &q[0].x, &q[0].y, &q[0].z, &q[1].x, &q[1].y, &q[1].z, &q[2].x, &q[2].y, &q[2].z, &q[3].x, &q[3].y, &q[3].z) == 14) {
        NxVec3 a = q[1] - q[0], b = q[2] - q[1]; int nx = (int)(a.magnitude() / .1f) + 1, ny = (int)(b.magnitude() / .1f) + 1; a.normalize(); b.normalize(); bool st = !strcmp(how, "stretched");
        std::vector<NxVec3> p; for (int y = 0; y <= ny; y++) for (int x = 0; x <= nx; x++) p.push_back(a * (x * .1f) + b * (y * .1f)); std::vector<NxU32> ix; int w = nx + 1;
        for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) { NxU32 i = y * w + x; if ((x + y) & 1) { NxU32 t[] = { i, i + w, i + w + 1, i, i + w + 1, i + 1 }; ix.insert(ix.end(), t, t + 6); } else { NxU32 t[] = { i, i + w, i + 1, i + 1, i + w, i + w + 1 }; ix.insert(ix.end(), t, t + 6); } }
        NxClothMeshDesc m; m.numVertices = (NxU32)p.size(); m.numTriangles = (NxU32)ix.size() / 3; m.pointStrideBytes = 12; m.triangleStrideBytes = 12; m.points = p.data(); m.triangles = ix.data(); m.flags |= NX_CLOTH_MESH_TEARABLE; Mem o; if (!ck->NxCookClothMesh(m, o)) { printf("not cooked\n"); return 1; } NxClothMesh* cm = k->createClothMesh(o);
        printf("%s, %s, %.1f x %.1f units, %zu points\n", name, how, nx * .1f, ny * .1f, p.size());
        for (int dir = 1; dir >= (roll ? -1 : 1); dir -= 2) for (auto& bl : balls) { if (roll && !bl.density) continue;
            NxSceneDesc cd; cd.gravity = NxVec3(0, -9.81f, 0); NxScene* s = k->createScene(cd); s->setTiming(1.f / 60, 8, NX_TIMESTEP_VARIABLE); std::vector<NxVec3> pos(p.size() * 2), nor(p.size() * 2); std::vector<NxU32> idx(ix.size()), par(p.size() * 2); NxU32 nv = 0, ni = 0, np = 0, fl = 0;
            NxClothDesc d; d.clothMesh = cm; d.globalPose.t = q[0]; d.thickness = .1f; d.density = 1; d.bendingStiffness = .2f; d.stretchingStiffness = 1; d.dampingCoefficient = .1f; d.friction = .5f; d.tearFactor = tear > 0 ? tear : st ? 3.f : 4.f; d.flags = 0x1360; d.collisionGroup = 10;
            NxMeshData& r = d.meshData; r.verticesPosBegin = pos.data(); r.verticesNormalBegin = nor.data(); r.verticesPosByteStride = r.verticesNormalByteStride = 12; r.maxVertices = (NxU32)pos.size(); r.numVerticesPtr = &nv; r.indicesBegin = idx.data(); r.indicesByteStride = 4; r.maxIndices = (NxU32)idx.size(); r.numIndicesPtr = &ni; r.parentIndicesBegin = par.data(); r.parentIndicesByteStride = 4; r.maxParentIndices = (NxU32)par.size(); r.numParentIndicesPtr = &np; r.dirtyBufferFlagsPtr = &fl;
            /* HDBUF=1: the very buffers switchball.exe hands over (0xdae82): 16-bit indices, room for twice the points, but parent indices only for the first count. HDBUF=2: the same with room for twice the parents */
            int hb = getenv("HDBUF") ? atoi(getenv("HDBUF")) : 0; std::vector<NxU16> i16(ix.size()), p16(p.size() * 2), first; if (hb) { r.indicesBegin = i16.data(); r.indicesByteStride = 2; r.parentIndicesBegin = p16.data(); r.parentIndicesByteStride = 2; r.maxParentIndices = (NxU32)(hb == 1 ? p.size() : p.size() * 2); r.flags |= NX_MF_16_BIT_INDICES; }
            NxCloth* cl = s->createCloth(d); if (!cl) { printf("no cloth\n"); return 1; } for (int y = 0; y <= ny; y++) for (int x = 0; x <= nx; x++) if (((x == 0 || x == nx) && (y == 0 || y == ny)) || (st && (x == 0 || x == nx))) cl->attachVertexToGlobalPosition(y * w + x, q[0] + p[y * w + x]);
            NxActor* B = nullptr; NxU32 marks = 0; float over = -1, deep = 0, torn = -1, through = -1, low = 1e9f, top = 0; NxVec3 mid = q[0] + p[(ny / 2) * w + nx / 2]; NxU32 last = 0;
            for (int i = 0; i < 1200; i++) {
                if (i == 360 && bl.density > 0) { float y = -1e9f; for (NxU32 j = 0; j < nv; j++) if (hypotf(pos[j].x - mid.x, pos[j].z - mid.z) < .3f) y = std::max(y, pos[j].y); NxMaterialDesc md; md.staticFriction = md.dynamicFriction = bl.fric; md.restitution = bl.rest; NxSphereShapeDesc h; h.radius = .3f; h.group = 7; h.materialIndex = s->createMaterial(md)->getMaterialIndex(); NxBodyDesc bd; bd.linearDamping = bl.lin; bd.angularDamping = bl.ang; NxActorDesc ad; ad.shapes.pushBack(&h); ad.body = &bd; ad.density = bl.density; top = y; ad.globalPose.t = NxVec3(mid.x, y + .4f + extra, mid.z); if (roll) { ad.globalPose.t = q[0] + a * (nx * .05f) + b * (dir > 0 ? .1f : ny * .1f - .1f) + NxVec3(0, .45f, 0); } B = s->createActor(ad); }
                if (B && roll && through < 0 && over < 0) { NxVec3 e = q[0] + a * (nx * .05f) + b * (dir > 0 ? ny * .1f + .4f : -.4f) - B->getGlobalPosition(); e.y = 0; if (e.magnitude() < .45f) over = (i - 360) / 120.f; else { NxVec3 want = e; want.normalize(); want *= getenv("SPEED") ? (float)atof(getenv("SPEED")) : 1.6f; NxVec3 g = want - B->getLinearVelocity(); g.y = 0; g *= 4; if (g.magnitude() > 6) { g.normalize(); g *= 6; } B->addForce(g * B->getMass()); } }
                if (B) { float y = 1e9f; for (NxU32 j = 0; j < nv; j++) y = std::min(y, pos[j].y); if (torn < 0 && over < 0 && through < 0) deep = std::max(deep, q[0].y - y); }
                s->simulate(1.f / 120); s->flushStream(); s->fetchResults(NX_RIGID_BODY_FINISHED, true); s->fetchResults(NX_ALL_FINISHED, true); float t = (i - 360) / 120.f; last = nv;
                static std::vector<BYTE> msg(0x1c054); static unsigned number = 0; static auto look = (void (*)(void*, int))GetProcAddress(L, "Water_TestCloth");
                if (look && hb && i % 2 == 0) { if (!i) number++; std::fill(msg.begin(), msg.end(), 0); BYTE* g = msg.data(); *(unsigned*)g = number; g[4] = 1; *(unsigned*)(g + 8) = nv; memcpy(g + 0xc, pos.data(), nv * 12); memcpy(g + 0x800c, nor.data(), nv * 12); *(unsigned*)(g + 0x1000c) = ni; memcpy(g + 0x10010, i16.data(), ni * 2); look(g, 1); Check(g, nv, ni); }
                if (hb && i == 359) first = i16; if (i == 359) { low = 1e9f; for (NxU32 j = 0; j < nv; j++) low = std::min(low, pos[j].y); }
                if (getenv("WHERE") && B && nv > (NxU32)p.size() + marks) { NxVec3 g = B->getGlobalPosition(); for (NxU32 j = (NxU32)p.size() + marks; j < nv; j++) { int nr = -1; for (NxU32 h = 0; h < j; h++) if (nr < 0 || (pos[h] - pos[j]).magnitude() < (pos[nr] - pos[j]).magnitude()) nr = h; NxU32 o = nr; printf("\n     %.2f s point %u from %s%d,%d, ball %.2f away", t, j, o < p.size() ? "" : "new ", (int)(o % w), (int)(o / w), (pos[j] - g).magnitude()); } marks = nv - (NxU32)p.size(); } if (nv > p.size() && torn < 0) torn = t;
                if (getenv("DUMP") && bl.density > 20 && dir > 0 && torn >= 0) for (int q : { 6, 18, 36, 72, 150, 400 }) if ((int)lroundf((t - torn) * 120) == q) { FILE* o = fopen((std::string(getenv("DUMP")) + "_" + std::to_string(q) + ".bin").c_str(), "wb"); NxVec3 g = B->getGlobalPosition(); NxU32 h[4] = { nv, (NxU32)idx.size(), (NxU32)w, (NxU32)hb }; if (look && hb) { BYTE* g = msg.data(); unsigned n = *(unsigned*)(g + 8), m = 8190; FILE* z = fopen((std::string(getenv("DUMP")) + "_" + std::to_string(q) + ".msg").c_str(), "wb"); NxVec3 c = B->getGlobalPosition(); fwrite(&n, 4, 1, z); fwrite(&m, 4, 1, z); fwrite(&c, 4, 3, z); fwrite(g + 0xc, 12, n, z); fwrite(g + 0x14054, 8, n, z); fwrite(g + 0x10010, 2, m, z); fclose(z); } fwrite(h, 4, 4, o); fwrite(&g, 4, 3, o); fwrite(pos.data(), 12, nv, o); for (size_t j = 0; j < idx.size(); j++) { NxU32 e = hb ? i16[j] : idx[j]; fwrite(&e, 4, 1, o); } fclose(o); }
 if (B && through < 0) { NxVec3 g = B->getGlobalPosition(); float y = 1e9f; for (NxU32 j = 0; j < nv; j++) y = std::min(y, pos[j].y); if (g.y < y - .5f) through = t; }
            }
            float end = 1e9f; for (NxU32 j = 0; j < nv; j++) end = std::min(end, pos[j].y); printf("  %-9s%s sags %.2f at rest, %.2f at the end; ", bl.n, !roll ? "" : dir > 0 ? " there" : " back", q[0].y - low, q[0].y - end); if (torn < 0) printf("no tear; "); else printf("tears after %.2f s (%u new points); ", torn, last - (NxU32)p.size()); if (roll) printf("deepest %.2f; %s", deep, over >= 0 ? "ROLLED ACROSS" : through >= 0 ? "fell" : "stuck"); else if (B) printf(through < 0 ? "ball stays on or rolls in it" : "ball is through after %.2f s", through); if (hb) { int ch = 0; for (size_t j = 0; j < i16.size(); j++) ch += i16[j] != first[j]; printf(" | drawn data: %u points (cloth has %u), %u indices, %d changed by tearing, %u parents", nv, cl->getNumberOfParticles(), ni, ch, np); } printf("\n"); k->releaseScene(*s);
        }
    }
    if (g_frames) printf("picture: %lld frames, %lld bad, at most %u points and %u triangles, longest texture step %.3f\n", g_frames, g_badMsg, g_mostV, g_mostT, g_most);
    return 0;
}
