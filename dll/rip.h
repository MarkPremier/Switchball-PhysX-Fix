// The Metalball rips a hanging cloth open in the middle, like the PhysX version of the game. Left alone, HD's cloth only lets go of a corner.
// Works on cloths held at exactly four corners (HD builds them as a grid, row by row); stretched cloths already rip in the middle by themselves.
#pragma once
struct RipCloth { int w = 0, h = 0; NxU32 seen = 0; float tear = 0, on = 0; int off = 0; float pass = 0; bool done = false, strong = false; std::vector<std::pair<int, NxVec3>> cuts; size_t next = 0; };
static std::map<NxCloth*, RipCloth> g_rips; static NxScene* g_ripScene;
static bool RipGrid(NxCloth* c, NxU32 n, RipCloth& r) {
    std::vector<NxU32> at; for (NxU32 i = 0; i < n; i++) if (c->getVertexAttachmentStatus(i) != NX_CLOTH_VERTEX_ATTACHMENT_NONE) { at.push_back(i); if (at.size() > 4) return false; }
    if (at.size() != 4 || at[0] != 0 || at[3] != n - 1) return false; int w = (int)at[1] + 1; if (w < 6 || n % w || at[2] != n - w) return false; r.w = w; r.h = (int)n / w; return r.h >= 6;
}
// A jagged cross through grid point (cx, cy): one long cut along the longer side of the cloth, two short ones across it, from the ball outwards.
static void RipPlan(RipCloth& r, const std::vector<NxVec3>& p, int cx, int cy) {
    auto P = [&](int x, int y) { return p[std::clamp(y, 0, r.h - 1) * r.w + std::clamp(x, 0, r.w - 1)]; };
    bool tall = r.h >= r.w; int longN = tall ? r.h : r.w, reach = std::clamp((int)(longN * 0.3f), 5, 9), side = 4; static const int zig[] = { 0, 0, 1, 1, 0, -1, -1, 0, 1, 1 };
    auto Cut = [&](int x, int y, int px, int py) { if (x < 1 || y < 1 || x > r.w - 2 || y > r.h - 2) return; NxVec3 n = P(x + px, y + py) - P(x - px, y - py); if (n.normalize() > 1e-4f) r.cuts.push_back({ y * r.w + x, n }); };
    r.cuts.clear(); r.next = 0;
    for (int k = 0; k <= reach; k++) for (int s = -1; s <= (k ? 1 : -1); s += 2) {
        int d = k * s, j = zig[k % 10] * s, was = k ? zig[(k - 1) % 10] * s : 0;
        if (tall) { Cut(cx + j, cy + d, 1, j == was ? 0 : (j - was) * -s); if (k && k <= side) Cut(cx + d, cy + (k > 2 ? s : 0), 0, 1); }
        else { Cut(cx + d, cy + j, j == was ? 0 : (j - was) * -s, 1); if (k && k <= side) Cut(cx + (k > 2 ? s : 0), cy + d, 1, 0); }
    }
}
// The 2007 way (setting "cloth" 0), read off the original's video (GUYUvSi4rWE, 1:23.7 to 1:26.6, Cave World 2): the ball drops straight through, its top still above the cloth while its
// foot is already below; the cloth springs back, stays on all four corners and keeps two short straight rips, one square of its pattern long and one square apart, without frayed edges.
static void RipPlan07(RipCloth& r, const std::vector<NxVec3>& p, int cx, int cy) {
    auto P = [&](int x, int y) { return p[std::clamp(y, 0, r.h - 1) * r.w + std::clamp(x, 0, r.w - 1)]; }; bool tall = r.h >= r.w; r.cuts.clear(); r.next = 0;
    cx = std::clamp(cx, 4, r.w - 5); cy = std::clamp(cy, 4, r.h - 5);
    auto Cut = [&](int x, int y, bool along) { if (x < 1 || y < 1 || x > r.w - 2 || y > r.h - 2) return; int px = along == tall, py = !px; NxVec3 n = P(x + px, y + py) - P(x - px, y - py); if (n.normalize() > 1e-4f) r.cuts.push_back({ y * r.w + x, n }); };      // along: the rip runs along the longer side
    auto At = [&](int side, int way, bool along) { Cut(tall ? cx + side : cx + way, tall ? cy + way : cy + side, along); };
    At(-1, 1, true); At(-1, 2, true); At(2, -1, true);      // two points and one: with the triangles at a tear left out (clothlook.cpp) these are the two gaps of the video
}
static void Rip(NxScene* s, float dt, bool allowed) {
    if (s != g_ripScene) { g_ripScene = s; g_rips.clear(); } NxU32 nc = s->getNbCloths(); if (!nc) { g_rips.clear(); return; } const bool old = g_set.cloth <= 0; bool pass = false; if (!allowed) { NxCloth** c = s->getCloths(); for (NxU32 i = 0; i < nc; i++) { auto r = g_rips.find(c[i]); if (r != g_rips.end() && r->second.strong) c[i]->setTearFactor(r->second.tear); } g_rips.clear(); return; }      // tearing just switched off, maybe with a ball on the cloth
    std::vector<NxVec3> balls; std::vector<float> speeds; std::vector<NxShape*> shapes; NxActor** a = s->getActors(); NxU32 na = s->getNbActors();
    for (NxU32 i = 0; i < na; i++) if (a[i]->isDynamic() && a[i]->getNbShapes() && a[i]->getShapes()[0]->getGroup() == 7 && a[i]->getShapes()[0]->isSphere() && a[i]->getMass() > 4) { shapes.push_back(a[i]->getShapes()[0]); balls.push_back(a[i]->getGlobalPosition()); NxVec3 v = a[i]->getLinearVelocity(); v.y = 0; speeds.push_back(v.magnitude()); }      // the Metalball weighs about 8, the others 1 or less
    NxCloth** cs = s->getCloths(); static std::vector<NxVec3> p;
    for (NxU32 i = 0; i < nc; i++) {
        NxCloth* c = cs[i]; NxU32 n = c->getNumberOfParticles(); auto it = g_rips.find(c);
        if (it == g_rips.end() || n < it->second.seen) { RipCloth r; if (!RipGrid(c, n, r)) r.w = 0; r.tear = c->getTearFactor(); it = g_rips.insert_or_assign(c, r).first; } RipCloth& r = it->second; r.seen = n; if (!r.w) continue;
        if (r.pass > 0) r.pass -= dt; if (r.done && r.next >= r.cuts.size() && !r.strong && r.pass <= 0) continue;
        bool on = false; int best = -1; NxVec3 ball; float speed = 0; if (!balls.empty()) { NxBounds3 b; c->getWorldBounds(b); for (auto& q : balls) if (q.x > b.min.x - .5f && q.x < b.max.x + .5f && q.y > b.min.y - .5f && q.y < b.max.y + .6f && q.z > b.min.z - .5f && q.z < b.max.z + .5f) {
            p.resize(n); c->getPositions(p.data(), 12); float d = .55f; for (int k = 0; k < r.w * r.h; k++) { float e = (p[k] - q).magnitude(); if (e < d) { d = e; best = k; } } if (best >= 0) { on = true; ball = q; speed = speeds[&q - balls.data()]; break; } } }
        if (on) { r.on += dt; r.off = 0; if (!r.strong) { r.strong = true; c->setTearFactor(r.tear * g_set.ripHold); } }
        else if (r.strong && ++r.off > (old && r.done ? 600 : 60)) { r.strong = false; r.on = 0; c->setTearFactor(r.tear); }
        if (on && !r.done) {
            int x = best % r.w, y = best / r.w; float u = x / (r.w - 1.f), v = y / (r.h - 1.f); bool mid = fabsf((r.h >= r.w ? v : u) - .5f) < g_set.ripMid && fabsf((r.h >= r.w ? u : v) - .5f) < .25f, late = r.on > (speed < g_set.ripSlow ? g_set.ripLate : g_set.ripWait) && u > g_set.ripEdge && u < 1 - g_set.ripEdge && v > g_set.ripEdge && v < 1 - g_set.ripEdge;
            if ((ball.y > p[best].y - .1f && mid) || (ball.y > p[best].y - .25f && late)) { r.done = true; if (old) { RipPlan07(r, p, x, y); r.pass = .6f; } else RipPlan(r, p, x, y); Log("Metalball %s cloth %p at %d,%d of %d x %d after %.2f s, speed %.1f", old ? "drops through" : "rips open", c, x, y, r.w, r.h, r.on, speed); }
        }
        if (r.pass > 0) {      // on its way through: the cloth lets go of the ball until all of it is below
            bool above = false; p.resize(n); c->getPositions(p.data(), 12); for (auto& q : balls) for (int k = 0; k < r.w * r.h; k++) { float dx = p[k].x - q.x, dz = p[k].z - q.z; if (dx * dx + dz * dz < .12f && p[k].y < q.y + .36f && p[k].y > q.y - .6f) above = true; }
            if (above || r.pass > .5f) pass = true; else r.pass = 0;
        }
        for (int k = 0; k < 4 && r.next < r.cuts.size(); k++, r.next++) c->tearVertex(r.cuts[r.next].first, r.cuts[r.next].second);
    }
    for (auto* q : shapes) if (pass != !!q->getFlag(NX_SF_CLOTH_DISABLE_COLLISION)) q->setFlag(NX_SF_CLOTH_DISABLE_COLLISION, pass);
}
