#pragma once
// THE DJ AT WORK (2026-12-22, the owner: "the DJ actually controls the knobs on the table"). Plain logic, tests/test_party_floor.cpp [party][dj]:
// which control each hand is on, where the hand is, and where every knob, fader and platter stands because of it. The desk is
// tools/party/party_dj.py (the same numbers); people/party_play.h puts his hands there, levels/city/code/party_centre.cpp turns the parts.
//
// HIS FRAME: the feet at 0, x to his right, y up, z behind him (the desk is at -z). In front of him a mixer of four channels - each
// three knobs and a fader, and the cross-fader nearest him -, a TURNTABLE to each side of it (0 left, 1 right) and a media player
// beyond each (2, 3). Every eight beats each hand takes another job; a control keeps the value it was left at.
// (2026-12-23, the owner: "fingers and real use of the turn table".) `grip` is where the FINGERTIPS are (Grasp): two fingertips lie on
// the record and it goes with them - a scratch, a drag, let go with a push -, a knob or a fader is between thumb and index finger, a
// button under the index finger, and at rest the fingers drum the beat on the desk's edge.
// (2026-12-24, the owner: "animations of hands and fingers at the dj in the club is bad".) A control is WORKED on the beat instead of
// creeping: a knob is twisted there, half back and there again, the hand turning about it with the fingers from above; a fader is
// pushed in two goes, the cross-fader cut to and fro. The hand opens before it takes a thing and as it lets go (Hand::open).
#include "engine/party_centre.h"

namespace vibe::party::dj {
constexpr float kBack = 0.62f, kTop = 1.15f;            // the gear's middle ahead of his feet, its top over them
constexpr float kCloser = 0.11f;                         // (his body stands this much nearer the desk than its frame's 0: the far knobs were past his arms)
constexpr float kDeckX = 0.415f, kOuterX = 0.825f, kJogR = 0.105f, kRecordR = 0.150f, kHandR = 0.112f;      // (party_dj.py DECK_X, OUTER_X, RECORD_R; how far out his fingers lie on a record)
constexpr int kKnobs = 12, kFaders = 5, kDecks = 4;     // (knob = channel * 3 + row; faders 0-3 the channels', 4 the cross-fader)
inline glm::vec3 deck_at(int k) {                       // the middle of what turns
    constexpr float x[4] = { -kDeckX - 0.040f, kDeckX - 0.040f, -kOuterX, kOuterX }; k &= 3;
    return { x[k], kTop, k < 2 ? -kBack - 0.005f : -kBack - 0.02f };
}
inline glm::vec3 pitch_at(int k) { return { (k ? kDeckX : -kDeckX) + 0.192f, kTop - 0.008f, -kBack + (k ? 0.074f : 0.102f) }; }      // the slider of turntable k
inline glm::vec3 start_at(int k) { return { (k ? kDeckX : -kDeckX) - 0.192f, kTop - 0.014f, -kBack + 0.142f }; }                      // ... and its start button
inline glm::vec3 knob_at(int k) { return { -0.105f + 0.07f * float(k / 3), kTop, -kBack - 0.115f + 0.055f * float(k % 3) }; }
inline glm::vec3 fader_at(int k, float v) { return k < 4 ? glm::vec3(-0.105f + 0.07f * float(k), kTop, -kBack + 0.125f - 0.070f * v) : glm::vec3(-0.045f + 0.09f * v, kTop, -kBack + 0.168f); }
inline float knob_turn(float v) { return (0.5f - v) * 4.7f; }      // (radians about up: 270 degrees from end to end)

enum class Job : uint8_t { Record, Knob, Fader, Cross, Start, Phones, Edge, Up, Pitch };
enum Grasp : uint8_t { kPalm = 0, kPinch = 1, kTips = 2, kPress = 3 };      // (anim/character_animator.h hold_grasp; kPress: hold_point)
struct Hand { glm::vec3 grip{ 0.0f }, fingers{ 0.0f, -0.35f, -1.0f }, palm{ 0.0f, -1.0f, 0.0f }; float curl = 0.35f; uint8_t grasp = kPalm; float tap[4]{}; float open = 0.0f; };
struct Desk {
    float knob[kKnobs], fader[kFaders], turn[kDecks]{}, speed[kDecks]{ -3.49f, -3.49f, 0.0f, 0.0f };
    Desk() { for (int i = 0; i < kKnobs; ++i) knob[i] = 0.35f + 0.3f * hash01(uint32_t(i), 131u); for (int i = 0; i < kFaders; ++i) fader[i] = i < 2 ? 0.8f : 0.2f; fader[4] = 0.5f; }
};
struct Task { Job job = Job::Edge; int n = 0; float to = 0.5f; };
constexpr double kJob = 8.0;
// hand 0 left, 1 right. `up`: the drop: the right hand is in the air.
inline Task task(int hand, long slot, bool up) {
    const uint32_t k = uint32_t(slot & 0xFFFF) * 2u + uint32_t(hand); const float h = hash01(k, 132u), v = hash01(k, 133u), u = hash01(k, 134u);
    const int ch = (hand ? 2 : 0) + (v < 0.5f ? 0 : 1);
    if (up && hand == 1) return { Job::Up, 0, 0.0f };
    if (h < 0.38f) return { Job::Record, hand, 0.0f };
    if (h < 0.62f) return { Job::Knob /* the two rows near him: the far one is past his reach */, ch * 3 + 1 + int(u * 1.99f), 0.08f + 0.84f * hash01(k, 135u) };
    if (h < 0.74f) return { Job::Fader, ch, u < 0.5f ? 0.1f + 0.3f * v : 0.65f + 0.3f * v };
    if (h < 0.83f) return hand ? Task{ Job::Cross, 4, v < 0.5f ? 0.12f : 0.88f } : Task{ Job::Phones, 0, 0.0f };
    if (h < 0.89f) return { Job::Pitch, hand, 0.0f };
    if (h < 0.93f) return { Job::Start, hand, 0.0f };
    return { Job::Edge, 0, 0.0f };
}
// THE HAND ON THE RECORD, `in` beats into its slot: `at` radians round the platter from the side nearest him (+ to his right), `on` whether the
// fingers lie on it (0 lifted .. 1). Quick to-and-fro in twos and a long pull, then a push forwards and off.
struct Scratch { float at = 0.0f, on = 0.0f; };
inline Scratch scratch(float in) {
    const float tau = 6.2831853f; Scratch s;
    s.on = ease(1.15f, 1.40f, in) * (1.0f - ease(6.55f, 6.75f, in));
    const float quick = ease(1.5f, 1.8f, in) * (1.0f - ease(3.3f, 3.6f, in)) + ease(4.0f, 4.2f, in) * (1.0f - ease(5.3f, 5.5f, in));
    s.at = 0.12f + 0.30f * quick * std::sin(tau * in) + 0.36f * (ease(3.5f, 3.95f, in) - ease(3.95f, 4.4f, in)) - 0.55f * ease(6.0f, 6.75f, in);
    return s;
}
// WHERE A CONTROL IS BEING TAKEN, `in` beats into the slot (< 0: left as it is): each go starts on a beat
inline float worked(const Task& t, float in) {
    if (in < 1.5f || in > 7.0f) return -1.0f;
    if (t.job == Job::Knob) return in < 3.0f ? t.to : in < 5.0f ? glm::mix(t.to, 0.5f, 0.62f) : t.to;
    if (t.job == Job::Fader) return in < 4.0f ? glm::mix(t.to, 0.5f, 0.45f) : t.to;
    if (t.job == Job::Cross) { const int k = int(in); return in >= 6.0f || k % 2 ? t.to : 1.0f - t.to; }      // (cut over on every beat, then left)
    return -1.0f;
}
inline glm::vec3 about_up(glm::vec3 v, float a) { const float c = std::cos(a), s = std::sin(a); return { c * v.x + s * v.z, v.y, c * v.z - s * v.x }; }
inline glm::vec3 on_record(int k, float at) { return deck_at(k) + glm::vec3(kHandR * std::sin(at), 0.007f, kHandR * std::cos(at)); }
inline Hand hand_on(const Task& t, int hand, double beats, const Desk& d) {
    const float s = hand ? 1.0f : -1.0f, ph = float(beats - std::floor(beats)); Hand h;
    const double c = beats + (hand ? 4.0 : 0.0) + 800.0; const float in = float(c - kJob * std::floor(c / kJob));
    const auto over = [&](glm::vec3 at, uint8_t grasp) { h.grip = at; h.grasp = grasp; h.fingers = glm::normalize(glm::vec3(-0.22f * s, grasp == kPinch ? -0.66f : -0.42f, -1.0f)); h.palm = glm::normalize(glm::vec3(-0.12f * s, -1.0f, grasp == kPinch ? 0.60f : 0.36f)); };
    switch (t.job) {
    case Job::Record: {
        const Scratch q = scratch(in); over(on_record(t.n, q.at) + glm::vec3(0.0f, 0.022f * (1.0f - q.on), 0.0f), kTips);
        h.fingers = glm::normalize(glm::vec3(-0.30f * s + 0.35f * q.at, -0.26f, -1.0f)); h.tap[2] = -0.10f; h.tap[3] = -0.16f; break;
    }
    case Job::Knob: { over(knob_at(t.n) + glm::vec3(0.0f, 0.017f, 0.0f), kPinch); const float a = 1.45f * (0.5f - d.knob[t.n]); h.fingers = about_up(h.fingers, a); h.palm = about_up(h.palm, a); h.tap[0] = 0.16f * a * s; h.tap[2] = -0.10f - 0.08f * std::sin(3.1415927f * float(beats)); h.tap[3] = -0.22f; break; }      // (the hand turns with the knob, about the knob; the fingers roll it the rest of the way)
    case Job::Fader: case Job::Cross: over(fader_at(t.n, d.fader[t.n]) + glm::vec3(0.0f, 0.014f, 0.0f), kPinch); h.tap[2] = -0.12f; h.tap[3] = -0.24f + 0.08f * std::sin(3.1415927f * float(beats)); break;
    case Job::Pitch: over(pitch_at(t.n) + glm::vec3(0.0f, 0.004f, 0.003f * std::sin(1.6f * float(beats))), kPinch); h.tap[3] = -0.25f; break;
    case Job::Start: over(start_at(t.n) + glm::vec3(0.0f, 0.004f + 0.028f * (1.0f - ease(3.6f, 3.95f, in) + ease(4.15f, 4.5f, in)), 0.0f), kPress); break;      // (once, on the beat)
    case Job::Phones: h.grip = glm::vec3(0.135f * s, 1.655f, -0.045f); h.fingers = glm::normalize(glm::vec3(-0.15f * s, 1.0f, 0.10f)); h.palm = glm::vec3(-s, 0.0f, 0.0f); h.curl = 0.25f; break;
    case Job::Up: { const float k = std::exp(-4.0f * ph); h.grip = glm::vec3(0.30f, 1.96f - 0.17f * k, -0.24f - 0.05f * k); h.fingers = glm::normalize(glm::vec3(0.05f, 1.0f, -0.25f)); h.palm = glm::vec3(0.0f, -0.15f, -1.0f); h.curl = 0.10f + 0.30f * k; for (int f = 0; f < 4; ++f) h.tap[f] = 0.10f * std::sin(3.1415927f * float(beats) - 0.6f * float(3 - f)); break; }
    default: {      // (the fingertips on the desk's edge, drumming)
        over(glm::vec3(0.255f * s, kTop - 0.094f, -kBack + 0.225f), kTips); h.fingers = glm::normalize(glm::vec3(-0.10f * s, -0.22f, -1.0f));
        for (int f = 0; f < 4; ++f) { const float x = 2.0f * float(beats) + 0.18f * float(3 - f), q = x - std::floor(x); h.tap[f] = -0.42f * std::exp(-7.0f * (1.0f - q)) * (f == 1 ? 0.4f : 1.0f); }
        break; }
    }
    return h;
}
struct Now { Hand hand[2]; glm::vec3 look{ 0.0f, 1.5f, -9.0f }; int job[2]{}; float nod = 0.0f, tilt = 0.0f; int gaze = 0; };      // nod, tilt: radians the head dips and leans (to his left +)
// THE HEAD (2026-12-23, the owner: "DJ much better head movements"). It drops on the kick and comes up slower than it fell; how deep is
// by the phrase of eight beats, now and then only every other beat, and at the end of some phrases twice as quick. It leans from side to
// side over four beats, and to the ear while a hand holds the phones there.
inline float head_nod(double beats, bool up) {
    const long ph = long(std::floor(beats / 8.0)); const float h = hash01(uint32_t(ph & 0xFFFF), 151u), in8 = float(beats - 8.0 * double(ph));
    const double rate = h < 0.22f && !up ? 0.5 : h > 0.80f && in8 > 6.0f ? 2.0 : 1.0; const double x = beats * rate; const float p = float(x - std::floor(x));
    const float deep = (up ? 0.36f : 0.17f + 0.19f * hash01(uint32_t(ph & 0xFFFF), 152u)) * (h > 0.80f ? 1.0f - 0.58f * ease(5.4f, 6.0f, in8) : 1.0f) * ease(0.0f, 0.4f, in8) * (1.0f - ease(7.4f, 8.0f, in8));
    const float dip = p < 0.30f ? 1.0f - ease(0.0f, 0.30f, p) * 0.35f : p < 0.72f ? 0.65f * (1.0f - ease(0.30f, 0.72f, p)) : ease(rate > 1.0 ? 0.72f : 0.78f, 1.0f, p);
    return deep * (dip - 0.25f);
}
// (the hands change over half a slot apart)
inline double hand_clock(int hand, double beats) { return beats + (hand ? 4.0 : 0.0) + 800.0; }
inline Now now(double beats, bool up, const Desk& d) {
    Now n; float fresh = 1e9f;
    for (int h = 0; h < 2; ++h) {
        const double c = hand_clock(h, beats); const long slot = long(std::floor(c / kJob)); const float in = float(c - kJob * double(slot)), k = ease(0.0f, 1.1f, in);
        const Task t = task(h, slot, up), was = task(h, slot - 1, up); const Hand b = hand_on(t, h, beats, d);
        // (what he comes from is held where its slot ended: a record's hand would begin its next scratch while leaving)
        Hand a = hand_on(was, h, beats, d); if (was.job == Job::Record) a.grip = on_record(was.n, scratch(7.99f).at) + glm::vec3(0.0f, 0.022f, 0.0f);
        Hand& H = n.hand[h]; const float lift = 0.07f * std::sin(3.14159265f * k) * (glm::distance(a.grip, b.grip) > 0.03f ? 1.0f : 0.0f);
        H.grip = glm::mix(a.grip, b.grip, k) + glm::vec3(0.0f, lift, 0.0f); H.fingers = glm::normalize(glm::mix(a.fingers, b.fingers, k)); H.palm = glm::normalize(glm::mix(a.palm, b.palm, k) + glm::vec3(0.0f, -1e-3f, 0.0f)); H.curl = glm::mix(a.curl, b.curl, k);
        H.grasp = k < 0.5f ? a.grasp : b.grasp; for (int f = 0; f < 4; ++f) H.tap[f] = glm::mix(a.tap[f], b.tap[f], k);
        H.open = std::clamp(1.0f - ease(0.80f, 1.30f, in) + ease(7.55f, 8.0f, in), 0.0f, 1.0f);      // (open on the way, closed on the thing)
        n.job[h] = int(t.job);
        if (t.job != Job::Up && t.job != Job::Phones && t.job != Job::Edge && in < fresh && in < 2.9f) { fresh = in; n.look = b.grip + glm::vec3(0.0f, -0.05f, -0.08f); }      // (his eyes on what he has just taken; else over the crowd)
        if (t.job == Job::Phones) n.tilt += (h ? -1.0f : 1.0f) * 0.30f * k * (1.0f - ease(7.0f, 8.0f, in));
    }
    if (fresh > 1e8f) {      // (up from the desk: somebody on the floor to the left, to the right, his screen, straight down with the eyes shut to the beat, the booth beside him)
        const long s = long(std::floor(beats / 3.0)); const float g = hash01(uint32_t(s & 0xFFFF), 153u), q = hash01(uint32_t(s & 0xFFFF), 154u); n.gaze = 1 + int(s & 0xFF);
        n.look = up || g < 0.62f ? glm::vec3(-5.0f + 10.0f * q, 0.9f + 0.5f * g, -6.5f) : g < 0.76f ? glm::vec3(q < 0.5f ? -0.45f : 0.45f, 1.12f, -0.62f) : g < 0.90f ? glm::vec3(0.12f, 0.75f, -0.95f) : glm::vec3(q < 0.5f ? -2.2f : 2.2f, 1.45f, -0.6f);
    }
    n.nod = head_nod(beats, up); n.tilt = std::clamp(n.tilt + 0.07f * float(std::sin(beats * 1.5707963)) + (up ? 0.05f * float(std::sin(beats * 3.1415927)) : 0.0f), -0.34f, 0.34f);
    return n;
}
// The controls follow the hands; the records go round 33 times a minute, except where fingers lie on one: then it goes with them.
// `per_beat`: the seconds of a beat (what the hand's way is told in).
inline void step(Desk& d, double beats, float dt, bool up, float per_beat = 60.0f / 126.0f) {
    float held[kDecks]{}, by[kDecks]{};
    for (int h = 0; h < 2; ++h) {
        const double c = hand_clock(h, beats); const long slot = long(std::floor(c / kJob)); const float in = float(c - kJob * double(slot)); const Task t = task(h, slot, up);
        if (t.job == Job::Record) { held[t.n] = scratch(in).on; by[t.n] = (scratch(in + 0.02f).at - scratch(in - 0.02f).at) / (0.04f * per_beat); }
        const float to = worked(t, in); if (to < 0.0f) continue;
        if (t.job == Job::Knob) d.knob[t.n] += (to - d.knob[t.n]) * (1.0f - std::exp(-5.0f * dt));
        if (t.job == Job::Fader || t.job == Job::Cross) d.fader[t.n] += (to - d.fader[t.n]) * (1.0f - std::exp(-(t.job == Job::Cross ? 13.0f : 5.0f) * dt));
    }
    for (int i = 0; i < kDecks; ++i) {
        const float run = i < 2 ? -3.49f : 0.0f;
        d.speed[i] = held[i] > 0.5f ? by[i] : d.speed[i] + (run - d.speed[i]) * (1.0f - std::exp(-9.0f * dt));      // (let go: the motor has it again within a fifth of a second)
        d.turn[i] = std::fmod(d.turn[i] + dt * d.speed[i], 6.2831853f);
    }
}
}  // namespace vibe::party::dj
