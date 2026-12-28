#pragma once
// THE DRIVER'S NECK (2026-12-26; the owner: "onboard camera of car is very jerky"). In the seat view the eye was bolted to the car's
// body: what the springs and tyres do at 2 - 12 Hz went straight into the picture, where nobody who sits in a car sees it - the neck
// takes the bumps and the eyes hold the line of sight. Here the head
//   * goes with the car's speed and closes what is left softly (kPlace a second): a bump passes under it, braking tips it a little
//     forward, a corner a little outward, never further from its place than kGive;
//   * turns with the car's heading at once and with its nodding and rolling slowly, twice over (a filter of two poles), never more than
//     kTurn behind (2026-12-28: 8.5 a second, it was 5.5: with the shudder gone from the wheels - car_suspension.h Rolling - the slow
//     bounce of a real road is there to be seen, and what is quicker than 4 a second is still kept out). In a crash (`tumble` 1) it is thrown about with the body as before.
// Pure: tests/test_driver_head.cpp.
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace vibe::driver_head {

inline const glm::vec3 kGive{0.030f, 0.045f, 0.050f};      // sideways, up, along (m)
constexpr float kPlace = 7.0f, kYaw = 26.0f, kNod = 8.5f, kCrash = 26.0f, kTurn = 0.10f;

// The turn from a to b as an axis times an angle, the short way.
inline glm::vec3 turn_between(const glm::quat& a, const glm::quat& b) {
    glm::quat d = b * glm::conjugate(a);
    if (d.w < 0.0f) d = -d;
    const glm::vec3 v(d.x, d.y, d.z);
    const float s = glm::length(v);
    return s < 1e-7f ? 2.0f * v : v * (2.0f * std::atan2(s, d.w) / s);
}
inline glm::quat turned(const glm::quat& q, glm::vec3 r) {
    const float a = glm::length(r);
    return a < 1e-7f ? q : glm::normalize(glm::angleAxis(a, r / a) * q);
}

struct Head {
    bool      set = false;
    glm::vec3 p{0.0f}, free{0.0f}, v{0.0f};                 // the eye; where it would be without a seat's limits; the car's speed as the head has it
    glm::quat q1{1.0f, 0.0f, 0.0f, 0.0f}, q{1.0f, 0.0f, 0.0f, 0.0f};

    // eye, body: where the car puts the eye and how it is turned; vel: that point's speed; tumble: 0 on its wheels .. 1 rolling.
    void step(glm::vec3 eye, glm::quat body, glm::vec3 vel, float tumble, float dt) {
        if (!set || glm::length(eye - free) > 3.0f) { p = free = eye; v = vel; q1 = q = body; set = true; return; }
        if (dt <= 0.0f) return;
        const float k = 1.0f - std::exp(-dt * glm::mix(kPlace, kCrash, tumble));
        v += (vel - v) * k;
        free += v * dt;
        free += (eye - free) * k;
        // (never out of its seat: soft up to the give, in the car's own frame)
        glm::vec3 o = glm::conjugate(body) * (free - eye);
        for (int i = 0; i < 3; ++i) { const float g = kGive[i] * (1.0f - 0.7f * tumble); o[i] = g * std::tanh(o[i] / g); }
        p = eye + body * o;
        const float kn = 1.0f - std::exp(-dt * glm::mix(kNod, kCrash, tumble)), ky = 1.0f - std::exp(-dt * kYaw);
        auto follow = [&](glm::quat a, const glm::quat& b) {
            const glm::vec3 r = turn_between(a, b);
            a = turned(a, glm::vec3(r.x * kn, r.y * ky, r.z * kn));
            const glm::vec3 left = turn_between(b, a);
            const float l = glm::length(left);
            return l > kTurn ? turned(b, left * (kTurn / l)) : a;
        };
        q1 = follow(q1, body);
        q = follow(q, q1);
    }
};

// How much a view shakes: the root of the mean square of how fast it nods and rolls (degrees a second).
struct Shake {
    glm::quat last{1.0f, 0.0f, 0.0f, 0.0f}; bool set = false; double sum = 0.0, t = 0.0;
    void add(const glm::quat& q, float dt) {
        if (set && dt > 0.0f) { const glm::vec3 r = turn_between(last, q); sum += double(r.x * r.x + r.z * r.z) / dt; t += dt; }
        last = q; set = true;
    }
    double rate() const { return t > 0.0 ? std::sqrt(sum / t) * 57.29578 : 0.0; }
    void clear() { sum = t = 0.0; }
};

}  // namespace vibe::driver_head
