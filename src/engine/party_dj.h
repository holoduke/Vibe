#pragma once
// THE DJ AT WORK (2026-12-22, the owner: "the DJ actually controls the knobs on the table"). Plain logic, tests/test_party_floor.cpp [party][dj]:
// which control each hand is on, where the hand is, and where every knob, fader and platter stands because of it. The desk is
// tools/party/party_dj.py (the same numbers); people/party_play.h puts his hands there, places/party_centre.cpp turns the parts.
//
// HIS FRAME: the feet at 0, x to his right, y up, z behind him (the desk is at -z). In front of him a mixer of four channels - each
// three knobs and a fader, and the cross-fader nearest him - a player to each side of it and one more beyond each.
// Every eight beats each hand takes another job; a control keeps the value it was left at.
#include "engine/party_centre.h"

namespace vibe::party::dj {
constexpr float kBack = 0.62f, kTop = 1.15f;            // the gear's middle ahead of his feet, its top over them
constexpr float kDeckX = 0.355f, kOuterX = 0.705f, kJogR = 0.105f;
constexpr int kKnobs = 12, kFaders = 5, kDecks = 4;     // (knob = channel * 3 + row; faders 0-3 the channels', 4 the cross-fader)
inline glm::vec3 deck_at(int k) { constexpr float x[4] = { -kDeckX, kDeckX, -kOuterX, kOuterX }; return { x[k & 3], kTop, -kBack - 0.02f }; }
inline glm::vec3 knob_at(int k) { return { -0.105f + 0.07f * float(k / 3), kTop, -kBack - 0.115f + 0.055f * float(k % 3) }; }
inline glm::vec3 fader_at(int k, float v) { return k < 4 ? glm::vec3(-0.105f + 0.07f * float(k), kTop, -kBack + 0.125f - 0.070f * v) : glm::vec3(-0.045f + 0.09f * v, kTop, -kBack + 0.168f); }
inline float knob_turn(float v) { return (0.5f - v) * 4.7f; }      // (radians about up: 270 degrees from end to end)

enum class Job : uint8_t { Jog, Knob, Fader, Cross, Play, Phones, Edge, Up };
struct Hand { glm::vec3 grip{ 0.0f }, fingers{ 0.0f, -0.35f, -1.0f }, palm{ 0.0f, -1.0f, 0.0f }; float curl = 0.35f; };
struct Desk {
    float knob[kKnobs], fader[kFaders], turn[kDecks]{};
    Desk() { for (int i = 0; i < kKnobs; ++i) knob[i] = 0.35f + 0.3f * hash01(uint32_t(i), 131u); for (int i = 0; i < kFaders; ++i) fader[i] = i < 2 ? 0.8f : 0.2f; fader[4] = 0.5f; }
};
struct Task { Job job = Job::Edge; int n = 0; float to = 0.5f; };
constexpr double kJob = 8.0;
// hand 0 left, 1 right. `up`: the drop: the right hand is in the air.
inline Task task(int hand, long slot, bool up) {
    const uint32_t k = uint32_t(slot & 0xFFFF) * 2u + uint32_t(hand); const float h = hash01(k, 132u), v = hash01(k, 133u), u = hash01(k, 134u);
    const int ch = (hand ? 2 : 0) + (v < 0.5f ? 0 : 1);
    if (up && hand == 1) return { Job::Up, 0, 0.0f };
    if (h < 0.34f) return { Job::Knob, ch * 3 + int(u * 2.99f), 0.08f + 0.84f * hash01(k, 135u) };
    if (h < 0.56f) return { Job::Jog, hand, 0.0f };
    if (h < 0.72f) return { Job::Fader, ch, u < 0.5f ? 0.1f + 0.3f * v : 0.65f + 0.3f * v };
    if (h < 0.82f) return hand ? Task{ Job::Cross, 4, v < 0.5f ? 0.12f : 0.88f } : Task{ Job::Phones, 0, 0.0f };
    if (h < 0.92f) return { Job::Play, hand, 0.0f };
    return { Job::Edge, 0, 0.0f };
}
inline Hand hand_on(const Task& t, int hand, double beats, const Desk& d) {
    const float s = hand ? 1.0f : -1.0f, ph = float(beats - std::floor(beats)); Hand h;
    // (the palm behind and over the fingertips; the fingers point down at what they hold)
    const auto over = [&](glm::vec3 at, float up, float back) { h.grip = at + glm::vec3(0.020f * s, up, back); h.fingers = glm::normalize(glm::vec3(-0.18f * s, -0.42f, -1.0f)); h.palm = glm::normalize(glm::vec3(-0.10f * s, -1.0f, 0.35f)); };
    switch (t.job) {
    case Job::Jog: { const float a = 0.55f * std::sin(6.2831853f * float(beats) * 0.5f) - 0.2f; over(deck_at(t.n) + glm::vec3(kJogR * 0.72f * std::sin(a), 0.018f, 0.065f * std::cos(a)), 0.040f, 0.060f); h.curl = 0.18f; break; }
    case Job::Knob: { over(knob_at(t.n) + glm::vec3(0.0f, 0.025f, 0.0f), 0.050f, 0.070f); const float a = 0.45f * (d.knob[t.n] - 0.5f); h.palm = glm::normalize(h.palm + glm::vec3(a, 0.0f, 0.0f)); h.curl = 0.55f; break; }
    case Job::Fader: case Job::Cross: over(fader_at(t.n, d.fader[t.n]) + glm::vec3(0.0f, 0.018f, 0.0f), 0.048f, 0.072f); h.curl = 0.45f; break;
    case Job::Play: over(deck_at(t.n) + glm::vec3(-0.115f, 0.010f + 0.018f * ph, 0.165f), 0.042f, 0.068f); h.curl = 0.30f; break;
    case Job::Phones: h.grip = glm::vec3(0.135f * s, 1.655f, -0.045f); h.fingers = glm::normalize(glm::vec3(-0.15f * s, 1.0f, 0.10f)); h.palm = glm::vec3(-s, 0.0f, 0.0f); h.curl = 0.25f; break;
    case Job::Up: { const float k = std::exp(-4.0f * ph); h.grip = glm::vec3(0.30f, 1.96f - 0.17f * k, -0.24f - 0.05f * k); h.fingers = glm::normalize(glm::vec3(0.05f, 1.0f, -0.25f)); h.palm = glm::vec3(0.0f, -0.15f, -1.0f); h.curl = 0.15f; break; }
    default: h.grip = glm::vec3(0.30f * s, kTop - 0.055f, -kBack + 0.235f); h.fingers = glm::vec3(0.0f, -0.05f, -1.0f); h.palm = glm::vec3(0.0f, -1.0f, 0.0f); h.curl = 0.12f; break;
    }
    return h;
}
struct Now { Hand hand[2]; glm::vec3 look{ 0.0f, 1.5f, -9.0f }; int job[2]{}; };
// (the hands change over half a slot apart)
inline double hand_clock(int hand, double beats) { return beats + (hand ? 4.0 : 0.0) + 800.0; }
inline Now now(double beats, bool up, const Desk& d) {
    Now n; float fresh = 1e9f;
    for (int h = 0; h < 2; ++h) {
        const double c = hand_clock(h, beats); const long slot = long(std::floor(c / kJob)); const float in = float(c - kJob * double(slot)), k = ease(0.0f, 1.1f, in);
        const Task t = task(h, slot, up), was = task(h, slot - 1, up); const Hand a = hand_on(was, h, beats, d), b = hand_on(t, h, beats, d);
        Hand& H = n.hand[h]; const float lift = 0.07f * std::sin(3.14159265f * k) * (glm::distance(a.grip, b.grip) > 0.03f ? 1.0f : 0.0f);
        H.grip = glm::mix(a.grip, b.grip, k) + glm::vec3(0.0f, lift, 0.0f); H.fingers = glm::normalize(glm::mix(a.fingers, b.fingers, k)); H.palm = glm::normalize(glm::mix(a.palm, b.palm, k) + glm::vec3(0.0f, -1e-3f, 0.0f)); H.curl = glm::mix(a.curl, b.curl, k);
        n.job[h] = int(t.job);
        if (t.job != Job::Up && t.job != Job::Phones && t.job != Job::Edge && in < fresh && in < 5.0f) { fresh = in; n.look = b.grip + glm::vec3(0.0f, -0.05f, -0.08f); }      // (his eyes on what he has just taken; else over the crowd)
    }
    if (fresh > 1e8f) n.look = glm::vec3(4.0f * float(std::sin(beats * 0.19)), 1.1f, -8.0f);
    return n;
}
// The controls follow the hands; the platters of the players that run go round 33 times a minute, pushed and held by a hand on them.
inline void step(Desk& d, double beats, float dt, bool up) {
    float held[kDecks]{};
    for (int h = 0; h < 2; ++h) {
        const double c = hand_clock(h, beats); const long slot = long(std::floor(c / kJob)); const float in = float(c - kJob * double(slot)); const Task t = task(h, slot, up);
        if (in < 1.3f || in > 7.2f) continue;
        const float k = 1.0f - std::exp(-1.7f * dt);
        if (t.job == Job::Knob) d.knob[t.n] += (t.to - d.knob[t.n]) * k;
        if (t.job == Job::Fader || t.job == Job::Cross) d.fader[t.n] += (t.to - d.fader[t.n]) * k;
        if (t.job == Job::Jog) held[t.n] = 1.0f;
    }
    for (int i = 0; i < kDecks; ++i) d.turn[i] = std::fmod(d.turn[i] - dt * (held[i] > 0.0f ? 1.4f * float(std::cos(6.2831853 * beats * 0.5)) + 1.0f : i < 2 ? 3.49f : 0.0f), 6.2831853f);
}
}  // namespace vibe::party::dj
