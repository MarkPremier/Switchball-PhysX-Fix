// The 2007 ball: HD's Marble and Powerball are a little lighter, have half the grip or less, and the Marble stops turning much sooner.
// 2007 had density 10, friction 0.4 and angular damping 0.1 everywhere (physic.vnp and actor.vna of all worlds). HD's own numbers are read from
// the live ball and put back when the player switches back, so nothing here depends on the world. Airball and Metalball are the same in both games.
#pragma once
struct BallWas { float mass = 0, set = 0, spin = 0; NxVec3 inertia; bool heavy = false, turns = false; };
struct GripWas { float s, d; NxCombineMode mode; };
static std::map<NxActor*, BallWas> g_ballWas; static std::map<NxMaterial*, GripWas> g_gripWas; static NxScene* g_ballScene;
bool OldBallUsed() { return g_oldBall; }
static bool OwnLevel(const std::string& s) {      // single player only: races and co-op can be online, where both sides need the same ball
    for (const char* w : { "skyworld", "iceworld", "caveworld", "cloudworld", "lavaworld" }) if (!s.compare(0, strlen(w), w)) return s.size() == strlen(w) + 1; return false;
}
static bool Same(float a, float b) { return fabsf(a - b) <= 1e-3f * (fabsf(b) + 1e-3f); }
static void Balls(NxScene* s, bool old) {
    if (s != g_ballScene) { g_ballScene = s; g_ballWas.clear(); g_gripWas.clear(); }
    if (!old) {
        for (auto& b : g_ballWas) { if (b.second.heavy && Same(b.first->getMass(), b.second.set)) { b.first->setMass(b.second.mass); b.first->setMassSpaceInertiaTensor(b.second.inertia); } if (b.second.turns && Same(b.first->getAngularDamping(), .1f)) b.first->setAngularDamping(b.second.spin); }
        for (auto& g : g_gripWas) { g.first->setStaticFriction(g.second.s); g.first->setDynamicFriction(g.second.d); g.first->setFrictionCombineMode(g.second.mode); }
        if (!g_ballWas.empty()) Log("HD ball"); g_ballWas.clear(); g_gripWas.clear(); return;
    }
    NxActor** a = s->getActors(); NxU32 n = s->getNbActors();
    for (NxU32 i = 0; i < n; i++) {
        if (!a[i]->isDynamic() || !a[i]->getNbShapes()) continue; NxShape* h = a[i]->getShapes()[0]; if (h->getGroup() != 7 || !h->isSphere()) continue;
        float r = h->isSphere()->getRadius(), size = 4.18879f * r * r * r, m = a[i]->getMass(); auto it = g_ballWas.find(a[i]); bool mine = it != g_ballWas.end() && Same(m, it->second.set);
        if (!mine) {                               // a ball that is new, or that the game has just given a mass
            float d = m / size; if (d < 8.5f || d > 10.5f) { if (it != g_ballWas.end()) g_ballWas.erase(it); continue; }      // Airball 0.5, Metalball 72
            BallWas w; w.mass = m; w.set = m; w.inertia = a[i]->getMassSpaceInertiaTensor();
            if (d < 9.5f) { float k = 10 * size / m; a[i]->setMass(m * k); a[i]->setMassSpaceInertiaTensor(w.inertia * k); w.set = a[i]->getMass(); w.heavy = true; }
            it = g_ballWas.insert_or_assign(a[i], w).first; Log("2007 ball: mass %.3f, was %.3f, spin damping %.2f", w.set, m, a[i]->getAngularDamping());
        }
        float spin = a[i]->getAngularDamping(); if (spin > .5f) { it->second.spin = spin; it->second.turns = true; a[i]->setAngularDamping(.1f); }
        NxMaterial* g = s->getMaterialFromIndex(h->getMaterial()); if (!g || g_gripWas.count(g) || Same(g->getDynamicFriction(), .4f)) continue;
        bool shared = false; for (NxU32 k = 0; k < n && !shared; k++) for (NxU32 q = 0; q < a[k]->getNbShapes() && !shared; q++) { NxShape* o = a[k]->getShapes()[q]; shared = o->getGroup() != 7 && o->getMaterial() == h->getMaterial(); }
        g_gripWas[g] = { g->getStaticFriction(), g->getDynamicFriction(), g->getFrictionCombineMode() }; Log("2007 ball: grip 0.40, was %.2f%s", g->getDynamicFriction(), shared ? " (left alone: other objects use it too)" : "");
        if (!shared) { g->setStaticFriction(.4f); g->setDynamicFriction(.4f); g->setFrictionCombineMode(NX_CM_AVERAGE); }
    }
    if (!g_ballWas.empty()) g_oldBall = true;
}
