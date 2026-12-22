#pragma once
// THE INTERCHANGE'S FLYOVERS AND WALLS AS BUILT THINGS (2026-12-22; the owner: "upgrade big highway intersection. the
// crossovers, the beams, the concrete, the railing"). bridges.cpp drew a flyover as one trapezoid box on square posts
// with a thin railing. Here is what stands there now: precast I-beams under a slab, cross beams, a sloped concrete barrier with
// a tube rail on it, round piers with a hammerhead and a bearing under each beam, a drain pipe, expansion joints.
// Meshes only (no engine state). The finish is shaders/bridge_finish.glsl, which reads the uv made here:
// (metres along, class * 100 + metres below the edge the rain runs off).
#include "game/level.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace vibe::flyover_kit {

constexpr int   kTexConcreteCast = -71, kTexGalvanised = -72;
enum Class { kWall = 0, kEdge = 1, kPier = 2, kBeam = 3, kRoadFace = 4 };
inline float cls(Class c) { return 100.0f * float(c); }

// The structure under the crown (m). kBeamFoot is the old box girder's depth: the clearance over a road is unchanged.
constexpr float kSoffit = 0.42f, kBeamFoot = 1.35f, kEdgeFoot = 0.56f;
// The barrier: its height over the walkway, the rail's middle over it, and where the collider's thin box stands in it.
constexpr float kBarrier = 0.84f, kRail = 1.13f, kSolidIn = 0.21f, kSolidHalf = 0.17f;
constexpr float kColumn = 0.62f, kCapDeep = 1.15f, kCapEnd = 0.60f, kCapHalfT = 0.74f, kBearing = 0.16f;

struct Kit { game::LevelMesh cast, steel, dark, amber; };
struct Station { glm::vec3 p, t, r; float u; float w; };      // (u: metres along; w: the deck's end taper, 0 .. 1)

inline void tri(game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 out, glm::vec2 ta, glm::vec2 tb, glm::vec2 tc) {
    glm::vec3 n = glm::cross(b - a, c - a);
    if (glm::dot(n, n) < 1e-10f) return;
    n = glm::normalize(n);
    if (glm::dot(n, out) < 0.0f) { std::swap(b, c); std::swap(tb, tc); n = -n; }
    const uint32_t i0 = uint32_t(m.verts.size());
    m.verts.push_back({ a, n, ta.x, ta.y }); m.verts.push_back({ b, n, tb.x, tb.y }); m.verts.push_back({ c, n, tc.x, tc.y });
    m.idx.insert(m.idx.end(), { i0, i0 + 1, i0 + 2 });
}
inline void quad(game::LevelMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 out, glm::vec2 ta, glm::vec2 tb, glm::vec2 tc, glm::vec2 td) {
    tri(m, a, b, c, out, ta, tb, tc); tri(m, a, c, d, out, ta, tc, td);
}
// A box: its centre and half axes; uv by the metre in class c, v from its top.
inline void box(game::LevelMesh& m, glm::vec3 c, glm::vec3 x, glm::vec3 y, glm::vec3 z, Class k = kBeam) {
    const float ly = glm::length(y);
    auto face = [&](glm::vec3 n, glm::vec3 e, glm::vec3 f) {      // (f: the axis that is "down" the face)
        const float le = glm::length(e), lf = glm::length(f), v = cls(k);
        quad(m, c + n - e - f, c + n + e - f, c + n + e + f, c + n - e + f, n, { 0.0f, v }, { 2 * le, v }, { 2 * le, v + 2 * lf }, { 0.0f, v + 2 * lf });
    };
    if (ly <= 0.0f) return;
    face(x, z, -y); face(-x, z, -y); face(z, x, -y); face(-z, x, -y); face(y, x, z); face(-y, x, z);
}
// A round bar or column from a to b, smooth.
inline void tube(game::LevelMesh& m, glm::vec3 a, glm::vec3 b, float r, int sides, float v0 = 0.0f, bool lengthwise = false) {
    const glm::vec3 ax = b - a;
    const float len = glm::length(ax);
    if (len < 1e-4f) return;
    const glm::vec3 d = ax / len, e = glm::normalize(glm::cross(std::abs(d.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), d)), f = glm::cross(d, e);
    const uint32_t i0 = uint32_t(m.verts.size());
    for (int i = 0; i <= sides; ++i) {
        const float an = 6.2831853f * float(i) / float(sides);
        const glm::vec3 n = e * std::cos(an) + f * std::sin(an);
        const float round = an * r;
        m.verts.push_back({ a + n * r, n, lengthwise ? 0.0f : round, v0 });
        m.verts.push_back({ b + n * r, n, lengthwise ? len : round, lengthwise ? v0 : v0 + len });
    }
    for (int i = 0; i < sides; ++i) {
        const uint32_t k = i0 + uint32_t(2 * i);
        m.idx.insert(m.idx.end(), { k, k + 2, k + 1, k + 2, k + 3, k + 1 });
    }
}

// A profile's points (across, height from the crown) swept from A to B. The solid lies to the LEFT of the way the
// points are given in, looking along the road with +across to the right.
template <size_t N>
inline void sweep(game::LevelMesh& m, const Station& A, const Station& B, const glm::vec2 (&pa)[N], const glm::vec2 (&pb)[N], Class k, bool flip) {
    const glm::vec3 up(0, 1, 0);
    float v = cls(k);
    for (size_t i = 0; i + 1 < N; ++i) {
        const glm::vec2 e = pa[i + 1] - pa[i];
        const float l = glm::length(e);
        const glm::vec2 n = flip ? glm::vec2(e.y, -e.x) : glm::vec2(-e.y, e.x);
        auto at = [&](const Station& S, glm::vec2 q) { return S.p + S.r * q.x + up * q.y; };
        quad(m, at(A, pa[i]), at(B, pb[i]), at(B, pb[i + 1]), at(A, pa[i + 1]), A.r * n.x + up * n.y,
             { A.u, v }, { B.u, v }, { B.u, v + l }, { A.u, v + l });
        v += l;
    }
}

// Where the beams run, metres from the crown.
inline float beam_at(int i, float half) { return half * (-0.75f + 0.5f * float(i)); }

// One bay of the superstructure, station to station: slab, edge, beams, barrier, rail.
inline void deck_bay(Kit& K, const Station& A, const Station& B, float pave, float half, float cf, int i) {
    const glm::vec3 up(0, 1, 0);
    for (float sd : { -1.0f, 1.0f }) {
        // (over the deck's overrun onto the land the barrier sinks and narrows with the walkway: bridge_deck::end_taper)
        auto P = [&](const Station& S, float in, float y) {
            const float hw = pave + (half - pave) * S.w, ky = -cf + 0.15f * S.w;
            return glm::vec2(sd * (hw - in * S.w), y >= 0.0f ? ky + y * S.w : -cf + y);
        };
        auto inner = [&](const Station& S, glm::vec2 (&q)[6]) {
            q[0] = P(S, 0.13f, kBarrier); q[1] = P(S, 0.21f, kBarrier); q[2] = P(S, 0.235f, kBarrier - 0.025f);
            q[3] = P(S, 0.30f, 0.26f); q[4] = P(S, 0.46f, 0.07f); q[5] = P(S, 0.46f, 0.0f);
        };
        auto outer = [&](const Station& S, glm::vec2 (&q)[8]) {
            q[0] = P(S, 0.13f, kBarrier); q[1] = P(S, 0.055f, kBarrier); q[2] = P(S, 0.03f, kBarrier - 0.025f); q[3] = P(S, 0.03f, 0.05f);
            q[4] = P(S, -0.03f, 0.0f); q[5] = P(S, -0.03f, cf - kEdgeFoot); q[6] = P(S, 0.06f, cf - kEdgeFoot); q[7] = P(S, 0.10f, cf - kSoffit);
        };
        glm::vec2 a6[6], b6[6], a8[8], b8[8];
        inner(A, a6); inner(B, b6); outer(A, a8); outer(B, b8);
        sweep(K.cast, A, B, a6, b6, kRoadFace, sd > 0.0f);
        sweep(K.cast, A, B, a8, b8, kEdge, sd < 0.0f);
        // the slab's underside, from the edge to the middle
        const glm::vec2 sa[2] = { a8[7], { 0.0f, -kSoffit } }, sb[2] = { b8[7], { 0.0f, -kSoffit } };
        sweep(K.cast, A, B, sa, sb, kBeam, sd < 0.0f);
        // the rail: a post on a foot plate at each station, a tube along the top, a thinner one under it
        if (std::min(A.w, B.w) > 0.6f) {
            auto foot = [&](const Station& S) { const glm::vec2 q = P(S, 0.13f, kBarrier); return S.p + S.r * q.x + up * q.y; };
            const glm::vec3 a = foot(A), b = foot(B);
            const float hi = kRail - kBarrier, lo = 0.5f * hi;
            box(K.steel, a + up * 0.008f, A.r * 0.065f, up * 0.008f, A.t * 0.09f);
            box(K.steel, a + up * (0.5f * hi), A.r * 0.030f, up * (0.5f * hi), A.t * 0.010f);
            box(K.steel, a + up * (0.5f * hi), A.r * 0.006f, up * (0.5f * hi), A.t * 0.032f);
            for (float x : { -0.043f, 0.043f }) for (float z : { -0.062f, 0.062f }) box(K.steel, a + up * 0.026f + A.r * x + A.t * z, A.r * 0.010f, up * 0.012f, A.t * 0.010f);
            tube(K.steel, a + up * hi, b + up * hi, 0.045f, 10, 0.0f, true);
            tube(K.steel, a + up * lo, b + up * lo, 0.022f, 8, 0.0f, true);
            // amber lenses on the road face, so a bend reads at night (a flyover has no lamps)
            if (i % 4 == 0) {
                const glm::vec2 q = P(A, 0.275f, 0.60f);
                const glm::vec3 c = A.p + A.r * q.x + up * q.y;
                box(K.steel, c + A.r * (sd * 0.012f), A.r * 0.034f, up * 0.066f, A.t * 0.030f);
                box(K.amber, c - A.r * (sd * 0.008f), A.r * 0.032f, up * 0.052f, A.t * 0.036f);
            }
        }
    }
    // the beams: I-sections, a wide top flange, a bulb at the foot
    const float h = kBeamFoot - kSoffit;
    for (int g = 0; g < 4; ++g) {
        const float o = beam_at(g, half);
        for (float sd : { -1.0f, 1.0f }) {
            const glm::vec2 q[8] = { { o + sd * 0.27f, -kSoffit }, { o + sd * 0.27f, -kSoffit - 0.10f * h }, { o + sd * 0.09f, -kSoffit - 0.20f * h }, { o + sd * 0.09f, -kSoffit - 0.68f * h },
                                     { o + sd * 0.25f, -kSoffit - 0.83f * h }, { o + sd * 0.25f, -kBeamFoot + 0.02f }, { o + sd * 0.23f, -kBeamFoot }, { o, -kBeamFoot } };
            sweep(K.cast, A, B, q, q, kBeam, sd < 0.0f);
        }
    }
}

// A cross beam between the girders.
inline void cross_beam(Kit& K, const Station& S, float half, float thick) {
    const float o = beam_at(3, half);
    box(K.cast, S.p - glm::vec3(0, 1, 0) * (0.5f * (kSoffit + kBeamFoot) - 0.06f), S.r * o, glm::vec3(0, 1, 0) * (0.5f * (kBeamFoot - kSoffit) - 0.06f), S.t * thick);
}

// An expansion joint in the paving: two steel edges and the dark gap between them.
inline void road_joint(Kit& K, const Station& S, float pave, float cf) {
    const glm::vec3 up(0, 1, 0);
    for (float sd : { -1.0f, 1.0f }) {
        auto strip = [&](game::LevelMesh& m, float t0, float t1, float y) {
            const glm::vec3 a = S.p + up * y, b = S.p + S.r * (sd * pave) + up * (y - cf);
            quad(m, a + S.t * t0, a + S.t * t1, b + S.t * t1, b + S.t * t0, up, { t0, 0 }, { t1, 0 }, { t1, pave }, { t0, pave });
        };
        strip(K.dark, -0.035f, 0.035f, 0.010f);
        strip(K.steel, -0.115f, -0.035f, 0.014f); strip(K.steel, 0.035f, 0.115f, 0.014f);
    }
}

// The head where there is no room for a hammerhead: it still carries the two middle beams.
inline float narrow_cap(float half) { return beam_at(2, half) + 0.36f; }

// The hammerhead's underside, metres under its top, `o` from its middle.
inline float cap_deep(float o, float half_cap) {
    const float t = std::clamp((std::abs(o) - kColumn) / std::max(half_cap - kColumn, 0.01f), 0.0f, 1.0f);
    return glm::mix(kCapDeep, kCapEnd, t);
}

// A pier: bearings, hammerhead, round column, a drain pipe down its side, a footing. `solid` takes the triangles a car or
// a bolt meets. half_cap: how far the head reaches (narrow where another road needs the air under it).
inline void pier(Kit& K, const Station& S, float half, float half_cap, float ground, float bottom, std::vector<glm::vec3>& solid) {
    const glm::vec3 up(0, 1, 0);
    const float top = -kBeamFoot - kBearing;
    const size_t i_from = K.cast.idx.size();
    for (int g = 0; g < 4; ++g) {
        const float o = beam_at(g, half);
        if (std::abs(o) + 0.30f > half_cap + 1e-3f) continue;
        box(K.cast, S.p + S.r * o + up * (top + 0.05f), S.r * 0.30f, up * 0.05f, S.t * 0.30f);
        box(K.dark, S.p + S.r * o + up * (top + 0.13f), S.r * 0.21f, up * 0.03f, S.t * 0.21f);
    }
    // the head: a polygon across the road, as thick as the column is wide
    const glm::vec2 q[7] = { { -half_cap, top }, { half_cap, top }, { half_cap, top - kCapEnd }, { kColumn, top - kCapDeep }, { -kColumn, top - kCapDeep }, { -half_cap, top - kCapEnd }, { -half_cap, top } };
    const Station A{ S.p - S.t * kCapHalfT, S.t, S.r, 0.0f, 1.0f }, B{ S.p + S.t * kCapHalfT, S.t, S.r, 2.0f * kCapHalfT, 1.0f };
    auto at = [&](const Station& P, glm::vec2 c) { return P.p + P.r * c.x + up * c.y; };
    for (int i = 0; i < 6; ++i) {
        const glm::vec2 e = q[i + 1] - q[i], n(-e.y, e.x);
        const float v = cls(kPier) + (top - q[i].y), v1 = cls(kPier) + (top - q[i + 1].y);
        quad(K.cast, at(A, q[i]), at(B, q[i]), at(B, q[i + 1]), at(A, q[i + 1]), S.r * n.x + up * n.y, { 0, v }, { B.u, v }, { B.u, v1 }, { 0, v1 });
    }
    for (const Station* E : { &A, &B }) {
        const glm::vec3 out = E == &A ? -S.t : S.t;
        for (int i = 1; i < 5; ++i)
            tri(K.cast, at(*E, q[0]), at(*E, q[i]), at(*E, q[i + 1]), out, { q[0].x, cls(kPier) }, { q[i].x, cls(kPier) + top - q[i].y }, { q[i + 1].x, cls(kPier) + top - q[i + 1].y });
    }
    const glm::vec3 head = S.p + up * (top - kCapDeep + 0.02f), foot(S.p.x, bottom, S.p.z);
    if (head.y > foot.y + 0.1f) tube(K.cast, head, foot, kColumn, 28, cls(kPier) + kCapDeep);
    if (head.y > ground + 0.3f) box(K.cast, glm::vec3(S.p.x, ground - 0.55f, S.p.z), S.r * 1.05f, up * 0.70f, S.t * 1.05f, kWall);
    for (size_t i = i_from; i < K.cast.idx.size(); ++i) solid.push_back(K.cast.verts[K.cast.idx[i]].p);
    // the drain: from the slab down past the head, clamped to the column
    const glm::vec3 d = S.p + S.t * (kCapHalfT + 0.09f) + S.r * 0.28f;
    tube(K.steel, d - up * kSoffit, glm::vec3(d.x, ground + 0.12f, d.z), 0.065f, 12);
    for (float y = head.y - 0.6f; y > ground + 0.6f; y -= 2.2f) {
        box(K.steel, glm::vec3(d.x, y, d.z), S.r * 0.085f, up * 0.03f, S.t * 0.085f);
        box(K.steel, glm::vec3(d.x, y, d.z) - S.t * 0.15f, S.r * 0.02f, up * 0.025f, S.t * 0.13f);
    }
}

}  // namespace vibe::flyover_kit
