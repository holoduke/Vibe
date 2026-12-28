#pragma once
// ONE BAY OF A TUNNEL, 3 m of it (sector_tunnel_tube.cpp its lining and its fittings, sector_tunnel_fine.cpp the small things): what stands
// at every so many of them, and how a thing is put on its wall, on its vault or along it.
#include "engine/sector_tunnel_kit.h"

namespace vibe::sector_roads::kit {
constexpr int   kRing = 4, kNiches = 50, kDoors = 100, kFans = 32, kSignals = 64, kSigns = 8, kEyes = 4;      // every so many bays
constexpr float kPanel0 = 0.46f, kPanel1 = 1.70f, kPanel2 = 2.94f, kFace = 0.972f, kBehind = 1.005f;      // the panels: their rows, their face, the wall behind them
struct Bay {
    Text& T; const Line& l; At a[2], b[2], m[2];      // (its two ends and its middle; [0] the left edge, [1] the right)
    float u0, u1; int k; bool whole;                   // k: its number on the road; whole: 3 m long
    float s0, s1; float to_mouth;
    // on the wall of side `e`: x to the right of who looks at the wall, its middle 0; y over the road; z out of the wall, from `out` metres outside the road's edge
    Frame wall(int e, float out) const {
        const At& q = m[e]; Frame F = facing(put(q, out, 0.0f), glm::vec3(-q.out.x, 0.0f, -q.out.y));
        F.x.y = q.rise * (F.x.x * q.on.x + F.x.z * q.on.y); return F;      // (what hangs on the wall follows the road's slope, its uprights stay upright)
    }
    // across the road, over its middle: looked at by who drives along the road (f 1) or against it (-1)
    Frame over(float f) const { const glm::vec3 c = 0.5f * (m[0].edge + m[1].edge); return facing(c, glm::vec3(-f * m[1].on.x, 0.0f, -f * m[1].on.y)); }
};

// A strip along the bay, between two spots (out, up) of its section; their normals; how far along the section they lie.
inline void strip(const Bay& B, int e, const char* name, glm::vec2 p, glm::vec2 np, glm::vec2 q, glm::vec2 nq, float v0, float v1, float from = 0.0f, float to = 0.0f) {
    const At &a = B.a[e], &b = B.b[e];
    B.T.curved(name, { put(a, p.x, p.y, from), dir(a, np), { B.s0 + from, v0 } }, { put(b, p.x, p.y, -to), dir(b, np), { B.s1 - to, v0 } }, { put(b, q.x, q.y, -to), dir(b, nq), { B.s1 - to, v1 } }, { put(a, q.x, q.y, from), dir(a, nq), { B.s0 + from, v1 } });
}

// A place on the vault: `t` its angle (0 where it springs from the wall, a quarter turn the crown), `off` from it, `on` along the road.
inline glm::vec3 on_vault(const At& q, float t, float off, float on = 0.0f) {
    const float X = q.w + kWallOut; const glm::vec2 n = -glm::normalize(glm::vec2(std::cos(t) / X, std::sin(t) / kVault));
    return put(q, X * std::cos(t) - q.w + n.x * off, kWallTop + kVault * std::sin(t) + n.y * off, on);
}
// ... as a frame: z out of the vault, x along the road
inline Frame vault_frame(const At& q, float t, float on = 0.0f) {
    const float X = q.w + kWallOut; const glm::vec3 z = dir(q, -glm::normalize(glm::vec2(std::cos(t) / X, std::sin(t) / kVault))), x = glm::normalize(glm::vec3(q.on.x, q.rise, q.on.y));
    return { on_vault(q, t, 0.0f, on), x, glm::normalize(glm::cross(z, x)), z };
}

void fine(const Bay& B, int e, float from_mouth);      // (sector_tunnel_fine.cpp)
}  // namespace vibe::sector_roads::kit
