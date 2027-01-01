#pragma once
// THE ARREST AS IT IS SEEN (2027-01-01; the owner: "continue with animations and behavior"). Before, the word BUSTED stood over a player who
// stood there with his arms down while the officer went on pointing at him. Now, before the caption: his hands go up, he turns his back to the
// officer, who puts his pistol away and steps up behind him while the others keep theirs on him; he brings one hand after the other down behind
// his back, the officer's hands on his wrists, a click each; then the caption. The order is the one police are taught (hands seen, turned away,
// control first, then the cuffs, a second officer covering). The numbers and the places of the hands, without an engine
// (tests/test_custody.cpp); who does what in the world: vk_engine/people/arrest_world.cpp; what follows: game/custody.h.
//
// Places are in the body's own space: x to his right, y up from his feet, z behind him, for a body 1.80 m tall.
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace vibe::game::arrest {

constexpr float kUpS = 0.80f;             // his hands up
constexpr float kTurnAt = 0.80f;          // ... then he turns his back to the officer
constexpr float kTurnS = 1.25f;
constexpr float kHolsterAt = 0.9f;        // the officer's pistol goes back
constexpr float kComeAt = 1.25f;          // ... and he comes
constexpr float kBehind = 0.50f;          // m between the two, their middles, with the cuffs on
constexpr float kThere = 0.72f;           // m from which on he is there
constexpr float kHandAt[2] = { 1.20f, 0.05f };      // s after he is there that the left / the right hand begins to come down (the right first)
constexpr float kHandS = 0.90f;
constexpr float kClick[2] = { 2.20f, 1.05f };       // ... and each cuff closes
constexpr float kCuffedS = 2.50f;         // ... and it is done
constexpr float kWaitS = 7.0f;            // nobody came that near (a fence between, he stands on a roof): the caption all the same

inline float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

struct Scene {
    bool  on = false, done = false;
    float t = 0.0f;              // s since the arrest
    float there = -1.0f;         // ... at which the officer stood behind him
    void begin() { *this = Scene(); on = true; }
    void clear() { *this = Scene(); }
    // `dist`: the officer to him, flat (< 0: nobody comes). True once: cuffed, or waited for long enough.
    bool tick(float dt, float dist) {
        if (!on) return false;
        t += std::clamp(dt, 0.0f, 0.1f);
        if (there < 0.0f && dist >= 0.0f && dist <= kThere && t >= kTurnAt + kTurnS - 0.15f) there = t;
        const bool now = !done && (there >= 0.0f ? t - there >= kCuffedS : t >= (dist < 0.0f ? 0.45f * kWaitS : kWaitS));
        done = done || now;
        return now;
    }
    float since() const { return there >= 0.0f ? t - there : -1.0f; }
    float up() const { return ease(t / kUpS); }                              // his arms: from where they hang to beside his head
    float turned() const { return ease((t - kTurnAt) / kTurnS); }
    float down(int hand) const { return there < 0.0f ? 0.0f : ease((since() - kHandAt[hand]) / kHandS); }      // 0 beside his head .. 1 behind his back
    bool  cuffed(int hand) const { return there >= 0.0f && since() >= kClick[hand]; }
    bool  holsters() const { return t >= kHolsterAt; }
    bool  comes() const { return t >= kComeAt; }
};

// Where a hand is (the palm's middle), the way the fingers point, the way the palm faces, the way the elbow points.
struct Hand { glm::vec3 grip{0.0f}, fingers{0.0f, 1.0f, 0.0f}, palm{0.0f, 0.0f, -1.0f}, elbow{0.0f}; float curl = 0.1f; };

// HIS hands (0 the left, 1 the right): beside his head, `down` 0, round the side, to the small of his back, 1. Cuffed they stand back to back.
inline Hand held(int hand, float down) {
    const float s = hand ? 1.0f : -1.0f, u = std::clamp(down, 0.0f, 1.0f);
    const glm::vec3 a(0.42f * s, 1.76f, -0.13f), b(0.47f * s, 1.02f, -0.02f), c(0.058f * s, 0.98f, 0.20f);
    Hand h;
    // (through the place beside his hip, not through his ribs: a curve that touches it half way)
    const glm::vec3 m = 2.0f * b - 0.5f * (a + c);
    h.grip = glm::mix(glm::mix(a, m, u), glm::mix(m, c, u), u);
    // (fingers up and the palm to the front, over forward and the palm to the ground, to fingers down and the palm behind him: one turn of
    //  the hand, as the forearm sinks. Straight from the one to the other they passed through nothing and the hand flipped over in a frame.)
    const float v = ease(u * 1.25f), way = v * (1.0f - v);
    h.fingers = glm::normalize(glm::mix(glm::vec3(-0.10f * s, 1.0f, -0.05f), glm::vec3(-0.14f * s, -1.0f, 0.12f), v) + glm::vec3(1.9f * s, 0.0f, -2.2f) * way);
    h.palm = glm::normalize(glm::mix(glm::vec3(-0.05f * s, 0.0f, -1.0f), glm::vec3(0.60f * s, 0.0f, 0.75f), v) + glm::vec3(0.0f, -3.0f, 0.0f) * way);
    h.palm = glm::normalize(h.palm - h.fingers * glm::dot(h.palm, h.fingers));
    h.elbow = glm::mix(glm::vec3(0.75f * s, -1.0f, 0.15f), glm::vec3(0.75f * s, -0.15f, 0.85f), ease(u * 1.3f));
    h.curl = glm::mix(0.10f, 0.42f, v);
    return h;
}
// His wrist, where the officer takes it and the cuff lies (a hand's length back along the fingers).
inline glm::vec3 wrist(const Hand& h) { return h.grip - h.fingers * 0.105f; }

// THE OFFICER'S hand, in the same space - that of the man he arrests, `dist` behind whom he stands, looking the same way: open before his chest until the other's hand
// comes down past his shoulder, then on that wrist; at the end the right one on the cuffs, the left one on his arm above the elbow.
inline Hand officer(int hand, const Scene& sc, float dist) {
    const float s = hand ? 1.0f : -1.0f;
    Hand h;
    h.grip = glm::vec3(0.20f * s, 1.16f, dist - 0.34f);
    h.fingers = glm::normalize(glm::vec3(-0.25f * s, 0.25f, -1.0f));
    h.palm = glm::normalize(glm::vec3(-0.8f * s, -0.6f, 0.0f));
    h.elbow = glm::vec3(0.7f * s, -1.0f, 0.4f);
    h.curl = 0.35f;
    const float d = sc.down(hand), take = ease((d - 0.38f) / 0.38f);
    if (take > 0.0f) {
        const Hand his = held(hand, d);
        const glm::vec3 w = wrist(his);
        h.grip = glm::mix(h.grip, w + glm::vec3(0.02f * s, 0.0f, 0.045f), take);
        h.fingers = glm::normalize(glm::mix(h.fingers, glm::vec3(-0.75f * s, -0.15f, -0.65f), take));
        h.palm = glm::normalize(glm::mix(h.palm, glm::vec3(-0.35f * s, -0.1f, -0.95f), take));
        h.curl = glm::mix(h.curl, 0.85f, take);
    }
    if (!hand && sc.there >= 0.0f) {      // (both on: the left hand up to his arm)
        const float k = ease((sc.since() - kClick[0] - 0.15f) / 0.5f);
        h.grip = glm::mix(h.grip, glm::vec3(-0.315f, 1.20f, 0.11f), k);
        h.fingers = glm::normalize(glm::mix(h.fingers, glm::vec3(-0.2f, 0.2f, -1.0f), k));
        h.palm = glm::normalize(glm::mix(h.palm, glm::vec3(1.0f, 0.0f, -0.15f), k));
    }
    return h;
}

// THE CAMERA: where it stands from him, turned with his back (degrees round from straight before him), and it goes slowly round.
struct Camera { float turn, dist, up; };
inline Camera camera(int which, float t) {
    constexpr Camera k[6] = { { 52.0f, 2.9f, 1.50f }, { -52.0f, 2.9f, 1.50f }, { 96.0f, 3.1f, 1.45f }, { -96.0f, 3.1f, 1.45f }, { 30.0f, 3.2f, 1.9f }, { 140.0f, 3.0f, 1.9f } };
    Camera c = k[std::clamp(which, 0, 5)];
    c.turn += (c.turn > 0.0f ? 1.0f : -1.0f) * 2.6f * std::min(t, 12.0f);
    c.dist -= 0.05f * std::min(t, 10.0f);
    return c;
}

}  // namespace vibe::game::arrest
