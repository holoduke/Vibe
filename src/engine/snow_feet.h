#pragma once
// LEGS IN DEEP SNOW (2026-12-30, the owner: "make snow super nice"): what the feet and shins of somebody who walks press out of the snow.
// Not a print a stride but the legs themselves, as they are drawn: where the boot stands there is a hole down to the ground, where the leg
// is dragged through between two steps a shallower furrow, and nothing where he lifts it clear. The marks go to the tracks' picture
// (track_stamp.comp), which the drawn ground is pressed down by.
// Pure functions: tests/test_snow_depth.cpp. The engine's part: vk_engine/terrain/snow_feet.cpp.
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vibe::snow_feet {

struct Legs {
    uint32_t  who = 0;             // the same person from frame to frame
    glm::vec3 j[2][3]{};           // left, right: knee, ankle, ball of the foot (world)
};

struct Snow { float top = 0.0f, deep = 0.0f; };      // where its surface lies, and how much of it there is

constexpr float kStill = 0.004f;       // m: a joint that moved less presses nothing new (somebody who stands costs nothing)
constexpr float kJump  = 1.2f;         // m a frame: put somewhere else, not walked there
constexpr float kLeg   = 0.10f;        // half as wide as what a leg clears
constexpr float kBank  = 0.30f;        // ... and how much wider a hole is at its top, a metre of its depth (snow breaks off at some 70 degrees)

// The width at the top of a hole `deep` m deep made by something `r` m to each side.
inline float mouth(float r, float deep) { return r + kBank * deep; }

// What the legs press between `was` and `now` into the snow snow(x, z): two rows a mark (place, way back; radius, depth, 0, 0), as
// grass_trail.cpp's stamps. Returns whether anything moved (then `was` is to be set to `now`).
template <class F>
bool press(const Legs& now, const Legs& was, bool known, const F& snow, std::vector<glm::vec4>& out) {
    bool moved = false;
    const auto mark = [&](glm::vec3 p, glm::vec2 back, float r) {
        const Snow s = snow(p.x, p.z);
        const float d = std::min(s.top - p.y, s.deep);
        if (d < 0.012f) return;
        out.push_back({ p.x, p.z, back.x, back.y });
        out.push_back({ mouth(r, d), d, 0.0f, 0.0f });
    };
    for (int l = 0; l < 2; ++l) {
        const glm::vec3 knee = now.j[l][0], ankle = now.j[l][1], ball = now.j[l][2];
        const float step = known ? glm::distance(ankle, was.j[l][1]) : 1e9f;
        if (known && step < kStill && glm::distance(ball, was.j[l][2]) < kStill && glm::distance(knee, was.j[l][0]) < 2.0f * kStill) continue;
        moved = true;
        // the sole: from under the heel to the toes' tip
        glm::vec2 fw(ball.x - ankle.x, ball.z - ankle.z);
        const float fl = glm::length(fw);
        fw = fl > 1e-3f ? fw / fl : glm::vec2(0.0f, -1.0f);
        const float sole = std::min(ankle.y - 0.085f, ball.y - 0.03f);
        const glm::vec2 toe = glm::vec2(ball.x, ball.z) + fw * 0.05f, heel = glm::vec2(ankle.x, ankle.z) - fw * 0.03f;
        mark({ toe.x, sole, toe.y }, toe - heel, 0.8f * kLeg);
        // the shin on its way since the last frame, from the ankle to the knee
        if (!known || step > kJump) continue;
        for (int k = 0; k < 3; ++k) {
            const float u = 0.42f * float(k);
            const glm::vec3 p = glm::mix(ankle, knee, u) - glm::vec3(0.0f, 0.04f, 0.0f), q = glm::mix(was.j[l][1], was.j[l][0], u);
            mark(p, glm::vec2(p.x - q.x, p.z - q.z), kLeg);
        }
    }
    return moved;
}

// A foot that has come to stand (its print goes where it stands, not where a stride would have it): `last` is the foot's last print.
inline bool planted(const Legs& now, const Legs& was, int l, float dt, float ground, glm::vec2 last) {
    if (dt < 1e-4f) return false;
    const glm::vec3 a = now.j[l][1], v = (a - was.j[l][1]) / dt;
    return glm::length(glm::vec2(v.x, v.z)) < 0.45f && a.y - ground < 0.17f && glm::distance(glm::vec2(a.x, a.z), last) > 0.22f;
}

}  // namespace vibe::snow_feet
