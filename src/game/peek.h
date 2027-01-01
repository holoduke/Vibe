#pragma once
// OUT PAST A CORNER, UP OVER A CAR (2027-01-01, the owner: "really focus on all kinds of animations ... aiming, shooting"). Who stands behind
// something and aims past it puts out his head, one shoulder and the gun, and no more; crouched behind a car he comes up as far as it takes
// to fire over it. Until then the player stood there with his gun against the wall, and his rounds struck his own cover.
//
// No key for it: aiming is what does it. From where he stands, NOT from where he leans, it is asked whether what he aims at is behind the thing
// before him; then the nearest place for his eye it is free from - a little to a side, or (crouched) higher. So leaning never changes the answer.
//
// Lines only, no engine: player/peek.cpp asks the world, Player::peek_side / peek_rise are where the eye goes (player.h), body_drive.h bends the
// body under it.
#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace vibe::game::peek {

constexpr float kReach   = 0.62f;       // m from the hips to the eye: what the lean turns
constexpr float kSideMax = 0.32f;       // m the eye goes aside at most (31 degrees of the trunk)
constexpr float kMargin  = 0.05f;       // ... past the first place that is free
constexpr float kNear    = 2.6f;        // seen from outside: his cover is no further than this
constexpr float kNearFp  = 1.1f;        // in his own view, where whatever he looks at is "in the way"
constexpr float kPast    = 2.5f;        // the way past it goes on at least this much further
constexpr float kStill   = 1.3f;        // m/s: on the move he does not
constexpr float kAfter   = 0.10f;       // s it is so before he moves

// How far the trunk is turned over for it (radians, + to his right), and how much lower the eye is then (m).
inline float lean_of(float side) { return std::asin(std::clamp(side / kReach, -0.9f, 0.9f)); }
inline float drop_of(float side) { const float a = std::clamp(side / kReach, -0.9f, 0.9f); return kReach * (1.0f - std::sqrt(1.0f - a * a)); }

struct Want { float side = 0.0f, rise = 0.0f; };

struct Ask {
    bool  first_person = false;
    bool  crouched = false;
    float up = 0.66f;           // m from the crouched eye to the upright one
    float dist = 100.0f;        // m from the eye to what he aims at
};
// `way(side, up)`: how far the line to what he aims at is free from the eye moved by that (m); `room(side)`: how far he can lean that way.
template<class Way, class Room> Want choose(const Ask& q, Way&& way, Room&& room) {
    const float h0 = way(0.0f, 0.0f), near_ = q.first_person ? kNearFp : kNear;
    if (h0 > near_ || h0 > q.dist - 0.5f) return {};
    const float need = std::min(h0 + kPast, std::max(q.dist - 0.4f, h0 + 0.3f));
    const auto free_from = [&](float side, float up) { return way(side, up - drop_of(side)) >= need; };
    // (in his own view the thing before him may be what he wants to hit - a bottle, a lamp: something that small is no cover)
    if (q.first_person && (free_from(0.07f, 0.0f) || free_from(-0.07f, 0.0f))) return {};
    constexpr float kSteps[4] = { 0.08f, 0.16f, 0.24f, kSideMax - kMargin };
    for (int i = 0; i < 4; ++i) {
        bool open[2];
        for (int s = 0; s < 2; ++s) open[s] = free_from(s ? kSteps[i] : -kSteps[i], 0.0f);
        if (!open[0] && !open[1]) continue;
        for (int k = 0; k < 2; ++k) {
            const int s = open[1] ? 1 - k : k;       // (to his right first: the gun is there)
            if (!open[s]) continue;
            const float d = s ? 1.0f : -1.0f;
            float lo = i ? kSteps[i - 1] : 0.0f, hi = kSteps[i];
            for (int n = 0; n < 2; ++n) { const float m = 0.5f * (lo + hi); (free_from(d * m, 0.0f) ? hi : lo) = m; }
            const float side = std::min(hi + kMargin, kSideMax);
            if (room(d * side) < side + 0.10f) continue;
            return { d * side, 0.0f };
        }
    }
    if (!q.crouched) return {};
    for (int i = 1; i <= 5; ++i) {
        if (!free_from(0.0f, q.up * float(i) / 5.0f)) continue;
        float lo = q.up * float(i - 1) / 5.0f, hi = q.up * float(i) / 5.0f;
        for (int n = 0; n < 2; ++n) { const float m = 0.5f * (lo + hi); (free_from(0.0f, m) ? hi : lo) = m; }
        return { 0.0f, std::min((hi + 0.07f) / q.up, 1.0f) };
    }
    return {};
}

// What he does of it, eased: out in a quarter of a second, back a little slower.
struct State {
    float side = 0.0f, side_v = 0.0f, rise = 0.0f, rise_v = 0.0f, held = 0.0f;
    Want  want;
    void step(const Want& now, float dt) {
        dt = std::clamp(dt, 0.0f, 0.1f);
        const bool some = now.side != 0.0f || now.rise != 0.0f, has = want.side != 0.0f || want.rise != 0.0f;
        held = some == has ? 0.0f : held + dt;
        if (some ? (has || held > kAfter) : held > kAfter) { if (some != has) held = 0.0f; want = now; }
        const auto spring = [dt](float& x, float& v, float to, float w) {
            const float d = x - to, c = v + w * d, e = std::exp(-w * dt);
            x = to + (d + c * dt) * e; v = (v - w * c * dt) * e;
            if (std::abs(x - to) < 1e-4f && std::abs(v) < 1e-3f) { x = to; v = 0.0f; }
        };
        spring(side, side_v, want.side, want.side != 0.0f ? 13.0f : 10.0f);
        spring(rise, rise_v, want.rise, want.rise != 0.0f ? 12.0f : 9.0f);
        rise = std::clamp(rise, 0.0f, 1.0f);
    }
    void clear() { *this = State{}; }
};

}  // namespace vibe::game::peek
