#include "engine/rock_plants.h"

#include "engine/flora_community.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::rock_plants {

using flora::h21;
using flora::vn;
using flora::smoothstep;

bool edge_at(const Land& L, glm::vec2 p, Edge& e) {
    const int i0 = L.at(p);
    if (i0 < 0 || L.under[size_t(i0)] == kBare) return false;
    const float h = L.h[size_t(i0)];
    const auto H = [&](glm::vec2 q) { const int i = L.at(q); return i < 0 ? h : L.h[size_t(i)]; };
    // which way it falls: the drops round it
    glm::vec2 g(0.0f);
    static constexpr float kC[12] = { 1.0f, 0.8660254f, 0.5f, 0.0f, -0.5f, -0.8660254f, -1.0f, -0.8660254f, -0.5f, 0.0f, 0.5f, 0.8660254f };
    for (int k = 0; k < 12; ++k) {
        const glm::vec2 d(kC[k], kC[(k + 9) % 12]);
        g += d * (std::clamp(h - H(p + d * 0.25f), 0.0f, 0.8f) + std::clamp(h - H(p + d * 0.42f), 0.0f, 0.8f));
    }
    const float gl = glm::length(g);
    if (gl < 0.9f) return false;
    const glm::vec2 o = g / gl;
    // the profile in front: where it has fallen by so much
    constexpr float kStep = 0.0625f;
    constexpr int   kN = 18;                // (1.1 m out)
    float prof[kN];
    float low = h;
    for (int k = 0; k < kN; ++k) { low = std::min(low, H(p + o * (kStep * float(k + 1)))); prof[k] = h - low; }
    const auto out_at = [&](float d) { for (int k = 0; k < kN; ++k) if (prof[k] >= d) return kStep * float(k + 1); return 1e9f; };
    const float lip = std::max(out_at(0.14f) - kStep, 0.02f);
    if (lip > kLipMax) return false;
    const float drop = prof[kN - 1];
    if (drop < 0.55f) return false;
    float lean = 0.0f;
    for (float d = 0.30f; d <= std::min(drop, 1.30f); d += 0.25f) lean = std::max(lean, (out_at(d) - lip) / d);
    if (lean > kLeanMax) return false;
    const bool steep = lean < 0.75f;
    const int f = L.at(p + o * (lip + 0.12f));
    if (f < 0 || L.under[size_t(f)] == kSoil) return false;            // (a bank of earth: the ground's own grass is on it)
    // what it roots in: the ground over the rock, a level part of the rock, a narrow ledge under the next wall
    const float b1 = H(p - o * 0.25f) - h, b2 = H(p - o * 0.5f) - h;
    const int b = L.at(p - o * 0.25f);
    const bool soil = L.under[size_t(i0)] == kSoil || (b >= 0 && L.under[size_t(b)] == kSoil);
    if (soil) {
        if (std::abs(b1) > 0.40f || b2 > 0.85f || b2 < -0.35f) return false;
        e.rich = 1.0f;
    } else {
        if (!steep || std::abs(b1) > 0.17f || b2 < -0.22f) return false;      // (a round boulder's shoulder holds no soil)
        e.rich = b2 < 0.34f ? 0.75f : 0.45f;
    }
    e.out = o; e.lip = lip; e.lean = lean; e.drop = drop;
    return true;
}

void find(const Land& L, glm::vec2 lo, glm::vec2 hi, float grows, std::vector<Plant>& out) {
    if (grows <= 0.01f) return;
    constexpr float kCell = 0.25f;          // one try a cell
    const int x0 = int(std::floor(lo.x / kCell + 0.5f)), x1 = int(std::floor(hi.x / kCell + 0.5f));
    const int z0 = int(std::floor(lo.y / kCell + 0.5f)), z1 = int(std::floor(hi.y / kCell + 0.5f));
    for (int z = z0; z < z1; ++z)
        for (int x = x0; x < x1; ++x) {
            constexpr int kRound = int(kRepeat / kCell);
            const float fx = float(((x % kRound) + kRound) % kRound), fz = float(((z % kRound) + kRound) % kRound);
            const glm::vec2 in(h21(fx * 0.731f, fz * 0.917f), h21(fx * 1.137f + 5.3f, fz * 0.677f));
            const glm::vec2 p((float(x) + in.x) * kCell, (float(z) + in.y) * kCell), at((fx + in.x) * kCell, (fz + in.y) * kCell);
            Edge e;
            if (!edge_at(L, p, e)) continue;
            // In patches: a wall is lush over some metres and bare over the next.
            const float lush = 0.62f * vn(at.x / 5.5f + 31.0f, at.y / 5.5f) + 0.38f * vn(at.x / 1.6f, at.y / 1.6f + 17.0f);
            const float chance = smoothstep(0.24f, 0.48f, lush) * e.rich * grows;
            const float u = h21(fx * 0.517f + 2.7f, fz * 1.373f + 9.1f), v = h21(fx * 1.913f, fz * 0.437f + 3.9f), w = h21(fx * 0.853f + 7.7f, fz * 1.611f);
            if (u >= chance) continue;
            const float room = e.lip + 0.94f * e.drop * std::sqrt(1.0f + e.lean * e.lean);      // what there is to lie along
            Plant q;
            const int i = L.at(p);
            // (sunk a little: the drawn rock is a few centimetres from the picture's)
            q.root = glm::vec3(p.x, L.h[size_t(i)] - 0.03f, p.y);
            q.yaw = std::atan2(-e.out.x, e.out.y) + 0.5f * (w - 0.5f);
            q.lip = e.lip; q.lean = e.lean; q.seed = v;
            // (a drop over the picture's metre may be much higher: a creeper asks for a real wall - all of its own first metre upright)
            const bool tall = e.drop > 1.6f && e.lean < 0.45f;
            const float vine = vn(at.x / 13.0f + 71.0f, at.y / 13.0f + 5.0f);
            if (tall && w < 0.55f * smoothstep(0.50f, 0.64f, vine)) {
                q.kind = 1;
                q.size = std::min(0.60f + 0.80f * v, room / kLength[1]);
            } else if (w > 0.91f || (e.rich < 0.5f && w > 0.60f)) {
                q.kind = 2;
                q.size = std::clamp(0.65f + 0.75f * v, 0.4f, std::max(0.4f, room / kLength[2]));
            } else {
                q.kind = 0;
                q.size = std::clamp((0.65f + 0.85f * v * v + 0.15f * lush) * (e.rich < 0.99f ? 0.82f : 1.0f), 0.35f, std::max(0.35f, room / kLength[0]));
            }
            out.push_back(q);
        }
}

} // namespace vibe::rock_plants
