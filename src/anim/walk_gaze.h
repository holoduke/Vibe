#pragma once
// WHERE SOMEBODY LOOKS AS HE WALKS (2026-12-24, the owner: "when people walk their head is too often pointed forwards. make it better, part of
// some system, more variations"). Six looks in ten went straight ahead, for four to ten seconds, and everybody shared the same chances. Now each
// has a HABIT - the one who minds the ground, the one who looks about, the one who goes by the windows on one side, the dreamer, the one who
// goes for where he is going - and a next look is drawn from it: ahead for a moment, the ground some metres on, to a side, well round, up, or a slow
// sweep across. The head's place in rest differs too: a little down, a little up, a little to a side.
// Pure; CharacterAnimator::look_layer (life_layers.cpp) draws from it. Tests: tests/anim/test_look_split.cpp [gaze].
#include <algorithm>
#include <cstdint>

namespace vibe::anim::walkgaze {

enum class To : uint8_t { Ahead, Ground, Side, Round, Up, Sweep, kN };
struct Habit {
    float share[int(To::kN)];      // how much of his looks go there (they need not add up)
    float side;                    // which side he favours: -1 left .. 1 right
    float yaw, pitch;              // where his head is in rest (rad)
    float pace;                    // how long a look lasts, x
};
struct Look { To to = To::Ahead; float yaw = 0.0f, pitch = 0.0f, secs = 2.0f, half = 0.3f; };      // (half: the head's time to get half way, s)

inline float unit(uint32_t seed, uint32_t n) {
    uint32_t h = seed * 2654435761u ^ (n + 0x9E3779B9u) * 2246822519u;
    h ^= h >> 15; h *= 3266489917u; h ^= h >> 13; h *= 668265263u; h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777216.0f;
}
inline Habit habit(uint32_t who) {
    constexpr float kKinds[5][int(To::kN)] = {
        // ahead ground side  round  up   sweep
        { 0.34f, 0.22f, 0.20f, 0.06f, 0.04f, 0.14f },      // goes where he is going
        { 0.16f, 0.50f, 0.16f, 0.04f, 0.02f, 0.12f },      // minds the ground, in thought
        { 0.12f, 0.10f, 0.32f, 0.18f, 0.08f, 0.20f },      // looks about
        { 0.16f, 0.12f, 0.44f, 0.14f, 0.04f, 0.10f },      // goes by one side: the windows, the sea
        { 0.18f, 0.12f, 0.20f, 0.08f, 0.24f, 0.18f },      // the dreamer
    };
    Habit h{};
    const int kind = std::min(int(5.0f * unit(who, 1)), 4);
    for (int i = 0; i < int(To::kN); ++i) h.share[i] = kKinds[kind][i] * (0.75f + 0.5f * unit(who, 10u + uint32_t(i)));
    h.side = (unit(who, 2) < 0.5f ? -1.0f : 1.0f) * (kind == 3 ? 0.75f : 0.25f * unit(who, 3));
    h.yaw = 0.05f * (2.0f * unit(who, 4) - 1.0f);
    h.pitch = kind == 1 ? -0.10f - 0.06f * unit(who, 5) : kind == 4 ? 0.02f + 0.05f * unit(who, 5) : 0.04f - 0.10f * unit(who, 5);
    h.pace = 0.8f + 0.5f * unit(who, 6);
    return h;
}
// The next look. r: five random numbers 0..1; before: where the last one went (never straight ahead twice running).
inline Look next(const Habit& h, To before, const float (&r)[5]) {
    float share[int(To::kN)], sum = 0.0f;
    for (int i = 0; i < int(To::kN); ++i) { share[i] = To(i) == before ? h.share[i] * (To(i) == To::Ahead ? 0.0f : 0.5f) : h.share[i]; sum += share[i]; }
    float x = r[0] * sum; int k = 0;
    while (k + 1 < int(To::kN) && x >= share[k]) x -= share[k++];
    const float s = 2.0f * r[1] - 1.0f < h.side ? 1.0f : -1.0f;
    Look l; l.to = To(k); l.yaw = h.yaw; l.pitch = h.pitch;
    switch (l.to) {
    case To::Ahead:  l.pitch += 0.05f * (r[3] - 0.5f); l.secs = 1.2f + 2.0f * r[2]; l.half = 0.26f + 0.16f * r[4]; break;
    case To::Ground: l.yaw += 0.16f * (r[3] - 0.5f); l.pitch = std::min(h.pitch, 0.0f) - 0.16f - 0.16f * r[4]; l.secs = 1.6f + 2.8f * r[2]; l.half = 0.34f + 0.2f * r[4]; break;
    case To::Side:   l.yaw = s * (0.28f + 0.34f * r[3]); l.pitch += 0.16f * (r[4] - 0.6f); l.secs = 1.1f + 2.2f * r[2]; l.half = 0.22f + 0.2f * r[4]; break;
    case To::Round:  l.yaw = s * (0.68f + 0.34f * r[3]); l.pitch += 0.08f * (r[4] - 0.5f); l.secs = 0.8f + 1.1f * r[2]; l.half = 0.19f + 0.08f * r[4]; break;
    case To::Up:     l.yaw = s * 0.45f * r[3]; l.pitch = 0.12f + 0.20f * r[4]; l.secs = 1.2f + 2.0f * r[2]; l.half = 0.32f + 0.2f * r[2]; break;
    default:         l.yaw = s * (0.40f + 0.35f * r[3]); l.pitch += 0.08f * (r[4] - 0.5f); l.secs = 0.6f + 0.8f * r[2]; l.half = 0.30f; break;      // (a sweep to there; secs: at its end)
    }
    l.secs *= h.pace;
    return l;
}
}  // namespace vibe::anim::walkgaze
