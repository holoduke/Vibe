#pragma once
// WHAT PEOPLE DO WITH BOTH HANDS (2026-12-24, the owner: "add more hand animations. make it also relevant and realistic"). Things the
// motion clips cannot give, for they have no fingers and miss by a hand's breadth: who speaks counts his points off on his fingers, or
// lays his fingertips together and opens the hands again; who waits or listens pulls his cuff straight, rubs his hands (when it is cold
// far more often), rolls his thumbs, looks at his nails, rubs his forearm. Before the belly, small and unhurried - no arm in the air.
// Which and when follows from who he is and the clock: nothing is remembered. The hands are told in the CHEST's frame (x right, y up,
// -z forward, metres; an arm of 0.52 m), the animator's hold layer takes them there and back. Used by vk_engine/npc_world.cpp.
// Tests: tests/test_hand_life.cpp. VIBE_TEST_HABIT=<kind>: everybody does that one, over and over (0: each in turn).
#include "anim/live_hands.h"
#include "npc/stand_life.h"

#include <glm/glm.hpp>

namespace vibe::npc::habits {
enum Kind : uint8_t { None, Count, Steeple, Cuff, Rub, Thumbs, Nails, Forearm, kKinds };
constexpr float kTakes[kKinds] = { 0.0f, 4.6f, 3.4f, 3.0f, 3.2f, 5.5f, 3.6f, 3.2f };
enum class Who : uint8_t { Waits, Listens, Speaks };
struct Now { Kind kind = None; float t = 0.0f; };

inline Now from_slot(uint32_t who, uint32_t slot, float in, float often, const float (&share)[kKinds]) {
    if (standlife::chance(who, slot ^ 0x51A7u) >= often) return {};
    float all = 0.0f; for (float s : share) all += s;
    float r = standlife::chance(who, slot + 7001u) * all; int k = 1;
    for (; k < kKinds - 1; ++k) if ((r -= share[k]) < 0.0f) break;
    const float t = in - (1.0f + 1.5f * standlife::chance(who, slot + 7002u));
    return t >= 0.0f && t < kTakes[k] ? Now{ Kind(k), t } : Now{};
}
// who waits or listens: a chance every 13 - 21 s. `cold`: night or snow
inline Now idle(uint32_t who, double clock, bool listens, bool cold) {
    const double period = 13.0 + 8.0 * double(standlife::chance(who, 7003u)), x = clock / period + double(standlife::chance(who, 7004u));
    const float wait[kKinds] = { 0, 0, 0, 0.24f, cold ? 0.60f : 0.10f, 0.24f, 0.16f, 0.22f }, hear[kKinds] = { 0, 0, 0, 0.26f, cold ? 0.40f : 0.05f, 0.40f, 0.0f, 0.25f };
    return from_slot(who, uint32_t(int64_t(std::floor(x))), float((x - std::floor(x)) * period), listens ? 0.30f : 0.42f, listens ? hear : wait);
}
// who has the word: in the turn, once it is under way
inline Now speaks(uint32_t who, uint32_t turn, float t) {
    const float share[kKinds] = { 0, 0.55f, 0.45f, 0, 0, 0, 0, 0 };
    return from_slot(who, turn * 2u + 1u, t, 0.45f, share);
}

// The frame the hands are told in: the way the chest faces, up along the trunk - of somebody who leans back in a chair the belly is out in
// front of the chest, and hands placed level before the chest were inside it. `chest`: its turn (rest: facing -z), `trunk`: from the hips to it
inline glm::mat3 chest_frame(const glm::mat3& chest, glm::vec3 trunk) {
    const glm::vec3 f = chest * glm::vec3(0.0f, 0.0f, -1.0f), up = glm::length(trunk) > 0.05f ? glm::normalize(trunk) : glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 x = glm::cross(glm::vec3(f.x, 0.0f, f.z), glm::vec3(0.0f, 1.0f, 0.0f)); x = glm::length(x) > 1e-3f ? glm::normalize(x) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 y = glm::normalize(up - x * glm::dot(up, x)); return glm::mat3(x, y, glm::cross(x, y));
}
struct Hands {
    bool on = false;
    glm::vec3 grip[2]{}, fingers[2]{}, palm[2]{};      // the palm's middle (tip[s]: the first finger's end), the way the fingers point, the way the palm faces
    bool tip[2]{ false, false };
    float on_finger = -1.0f;                           // the right first finger on that finger's end of the left hand (0 .. 3, between two on its way): grip[1] is then how far off it
    anim::HandPose pose[2]{};
    glm::vec3 look{ 0.0f }; float looks = 0.0f;        // where the eyes go, and whether
};
inline float ease(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

inline Hands hands(Kind kind, float t, uint32_t who) {
    using namespace anim; using namespace anim::shapes;
    Hands h; if (kind == None || t < 0.0f || t >= kTakes[kind] - 0.35f) return h;      // (the last third of a second: the arms go back)
    h.on = true; const float own = standlife::chance(who, 7010u) - 0.5f; const bool up = kind == Steeple || kind == Rub || kind == Nails;      // (fingers that point up: before the chest, the forearms level; in the lap the wrists had to bend 90 degrees for it)
    const glm::vec3 mid(0.02f * own, (up ? -0.030f : kind == Count ? -0.090f : -0.130f) + 0.03f * own, up ? -0.420f : kind == Count ? -0.320f : -0.290f);
    const auto each = [&](HandPose p, float phase) { for (int f = 0; f < 4; ++f) p.curl[f][0] += 0.03f * std::sin(t * 2.0f + 1.3f * float(f) + phase); return p; };
    switch (kind) {
    case Count: {      // the left hand open before him, palm up; the right first finger goes to its thumb side, then along the fingers, one with each point
        h.grip[0] = mid + glm::vec3(-0.035f, 0.0f, 0.0f); h.fingers[0] = glm::normalize(glm::vec3(0.55f, 0.18f, -0.80f)); h.palm[0] = glm::normalize(glm::vec3(0.25f, 0.95f, 0.30f));
        const int points = 2 + int(standlife::chance(who, 7011u) * 1.99f); const float step = 1.15f, x = std::clamp((t - 0.55f) / step, 0.0f, float(points) - 0.001f); const int f = int(x); const float in = x - float(f);
        HandPose p = mix(kShape[kLoose], kShape[kHalf], 0.55f); for (int g = 0; g <= f; ++g) { const float k = g < f ? 1.0f : ease(0.0f, 0.30f, in); for (int j = 0; j < 3; ++j) p.curl[g][j] += (kShape[kOpen].curl[g][j] - p.curl[g][j]) * k; }
        h.pose[0] = each(p, 0.0f);
        const float go = f + 1 < points ? ease(0.62f, 1.0f, in) : 0.0f; h.on_finger = float(f) + go; glm::vec3 at(0.004f, 0.013f, 0.0f);
        at.y += 0.030f * std::sin(go * 3.14159265f) + 0.030f * (1.0f - ease(0.0f, 0.55f, t)) + 0.010f * std::exp(-20.0f * (in - 0.38f) * (in - 0.38f));
        h.grip[1] = at; h.tip[1] = true; h.fingers[1] = glm::normalize(glm::vec3(-0.76f, -0.24f, -0.60f)); h.palm[1] = glm::normalize(glm::vec3(-0.35f, -0.35f, 0.85f)); h.pose[1] = kShape[kFist];
        h.look = h.grip[0]; h.looks = in < 0.5f && f == 0 ? 1.0f : 0.0f;
        break; }
    case Steeple: {    // the fingertips of both hands together, then opened to the listener and laid together again
        const float open = ease(1.0f, 1.45f, t) * (1.0f - ease(2.1f, 2.6f, t));
        for (int s = 0; s < 2; ++s) {
            const float sx = s ? 1.0f : -1.0f;
            h.grip[s] = mid + glm::vec3(sx * (0.070f + 0.065f * open), 0.02f - 0.02f * open, 0.0f);
            h.fingers[s] = glm::normalize(glm::mix(glm::vec3(-sx * 0.42f, 0.50f, -0.80f), glm::vec3(sx * 0.10f, 0.12f, -1.0f), open)); h.palm[s] = glm::normalize(glm::mix(glm::vec3(-sx, 0.10f, -0.20f), glm::vec3(-sx * 0.65f, 0.75f, 0.0f), open));
            HandPose p = mix(kShape[kFlat], kShape[kOpen], 0.55f + 0.35f * open); for (int f = 0; f < 4; ++f) p.curl[f][1] += 0.10f * (1.0f - open); h.pose[s] = each(p, float(s));
        }
        break; }
    case Cuff: {       // the left forearm before him, the right thumb and fingers at its cuff: two small tugs, a turn of the wrist
        h.grip[0] = mid + glm::vec3(0.045f, 0.0f, 0.02f); h.fingers[0] = glm::normalize(glm::vec3(0.86f, -0.05f, -0.50f)); h.palm[0] = glm::normalize(glm::vec3(-0.35f, -0.75f, 0.50f));
        h.pose[0] = each(mix(kShape[kLoose], kShape[kHalf], 0.45f), 0.0f);
        const float tug = 0.5f + 0.5f * std::sin((t - 0.5f) * 5.2f), on = ease(0.35f, 0.6f, t);
        h.grip[1] = h.grip[0] - h.fingers[0] * (0.115f - 0.022f * tug * on) + glm::vec3(0.030f, 0.108f, -0.015f); h.fingers[1] = glm::normalize(glm::vec3(-0.80f, -0.42f, -0.30f)); h.palm[1] = glm::normalize(glm::vec3(-0.35f, -0.85f, 0.30f));
        HandPose p = mix(kShape[kRing], kShape[kHalf], 0.35f); h.pose[1] = each(p, 1.0f); h.look = h.grip[0]; h.looks = t > 0.4f && t < 2.2f ? 1.0f : 0.0f;
        break; }
    case Rub: {        // palm on palm, the one going up as the other goes down
        const float x = std::sin(t * 9.5f) * ease(0.3f, 0.6f, t) * (1.0f - ease(2.2f, 2.7f, t));
        for (int s = 0; s < 2; ++s) {
            const float sx = s ? 1.0f : -1.0f; h.fingers[s] = glm::normalize(glm::vec3(0.0f, 0.30f, -0.95f)); h.palm[s] = glm::vec3(-sx, 0.0f, 0.0f);
            h.grip[s] = mid + glm::vec3(sx * 0.013f, 0.0f, 0.0f) + h.fingers[s] * (sx * 0.024f * x); HandPose p = kShape[kFlat]; for (auto& c : p.curl) for (float& j : c) j *= 0.4f; p.touch[3] = 0.6f; h.pose[s] = each(p, float(s));
        }
        break; }
    case Thumbs: {     // one hand laid into the other, the thumbs going round one another
        for (int s = 0; s < 2; ++s) {
            const float sx = s ? 1.0f : -1.0f; h.fingers[s] = glm::normalize(glm::vec3(-sx * 0.86f, -0.02f, -0.50f)); h.palm[s] = glm::normalize(glm::vec3(-sx * 0.45f, 0.12f, 0.88f));
            h.grip[s] = mid + glm::vec3(sx * 0.032f, -0.045f + (s ? 0.006f : -0.004f), s ? -0.031f : 0.025f);
            HandPose p = kShape[kHalf]; for (int f = 0; f < 4; ++f) for (int j = 0; j < 3; ++j) p.curl[f][j] *= s ? 0.30f : 0.60f; for (float& k : p.touch) k = 0.0f;
            const float a = t * 4.4f + (s ? 3.14159265f : 0.0f), on = ease(0.5f, 0.9f, t); p.thumb[0] = 0.12f + 0.20f * on * std::sin(a); p.thumb[1] = 0.10f + 0.16f * on * std::cos(a); p.thumb[2] = 0.30f; h.pose[s] = p;
        }
        break; }
    case Nails: {      // the right hand up before him, the fingers bent, then stretched, and turned
        const float turn = ease(1.5f, 2.0f, t);
        h.grip[1] = mid + glm::vec3(0.075f, 0.055f, 0.01f); h.fingers[1] = glm::normalize(glm::vec3(-0.42f, 0.58f, -0.66f)); h.palm[1] = glm::normalize(glm::mix(glm::vec3(-0.10f, 0.45f, 0.85f), glm::vec3(-0.55f, -0.30f, -0.60f), turn));
        h.pose[1] = each(mix(mix(kShape[kLoose], kShape[kHalf], 0.95f), kShape[kOpen], turn), 0.0f);
        h.grip[0] = mid + glm::vec3(-0.035f, -0.075f, 0.055f); h.fingers[0] = glm::normalize(glm::vec3(0.88f, 0.10f, -0.42f)); h.palm[0] = glm::vec3(0.1f, 0.25f, 0.95f); h.pose[0] = each(kShape[kHalf], 1.0f);
        h.look = h.grip[1] + 0.05f * h.fingers[1]; h.looks = t > 0.3f && t < 2.8f ? 1.0f : 0.0f;
        break; }
    case Forearm: {    // the left arm across the belly, the right hand's fingertips up and down on it
        h.grip[0] = mid + glm::vec3(0.090f, -0.015f, 0.045f); h.fingers[0] = glm::normalize(glm::vec3(0.90f, 0.02f, -0.35f)); h.palm[0] = glm::normalize(glm::vec3(0.20f, -0.55f, 0.80f)); h.pose[0] = each(kShape[kLoose], 0.0f);
        const float x = std::sin(t * 6.5f) * ease(0.4f, 0.7f, t) * (1.0f - ease(2.1f, 2.6f, t));
        h.grip[1] = h.grip[0] - h.fingers[0] * (0.140f + 0.022f * x) + glm::vec3(0.030f, 0.125f + 0.014f * x, 0.012f); h.fingers[1] = glm::normalize(glm::vec3(-0.85f, 0.05f, -0.10f)); h.palm[1] = glm::normalize(glm::vec3(-0.05f, -0.75f, 0.60f));
        HandPose p = mix(kShape[kLoose], kShape[kHalf], 0.35f); for (int f = 0; f < 4; ++f) p.curl[f][1] += 0.12f * x; h.pose[1] = p;
        break; }
    default: h.on = false;
    }
    return h;
}
}  // namespace vibe::npc::habits
