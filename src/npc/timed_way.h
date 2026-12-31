#pragma once
// A WAY WALKED BY THE CLOCK (2026-12-28; no engine types; tests/test_taxi.cpp)
//
// Somebody whose place follows from the time alone (a passenger of a timetable: npc/regional.h) walks a line of points, each
// leg at a pace of its own: slowly up a stair, briskly over the apron. Read straight off the line that is a puppet: it turns
// on the spot in one frame at every point, stops dead and starts at full speed. Here the place at a moment is the MEAN of
// the line over kBlend seconds before and after it. That rounds every corner - in the plan and in the height, at the foot of
// a stair as well - eases the pace from one leg into the next, and starts and ends the walk from a standstill; and the way
// and the speed belong to each other, so the feet have a real walk to follow.
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::npc {

struct TimedWay {
    static constexpr int kMax = 24;
    static constexpr float kBlend = .35f;        // s either side
    struct Step { glm::vec3 pos; glm::vec2 velocity; };

    glm::vec3 at[kMax]{};
    float when[kMax]{};
    int n = 0;

    void begin(glm::vec3 p) { at[0] = p; when[0] = kBlend; n = 1; }
    // On to `p` at `pace` m/s over the ground (a stair is measured along the floor).
    void to(glm::vec3 p, float pace) {
        const glm::vec2 d(p.x - at[n-1].x, p.z - at[n-1].z);
        const float len = glm::length(d);
        if (n >= kMax || len < 1e-3f) return;
        at[n] = p;
        when[n] = when[n-1] + len / pace;
        ++n;
    }
    // ... and to `p` in that many seconds (two who walk abreast: the second one's corners when the first one has them).
    void by(glm::vec3 p, float seconds) {
        if (n >= kMax || seconds <= 0.f) return;
        at[n] = p;
        when[n] = when[n-1] + seconds;
        ++n;
    }
    float total() const { return n ? when[n-1] + kBlend : 0.f; }

    glm::vec3 line(float t, glm::vec3 from = glm::vec3(0)) const {
        if (t <= when[0]) return at[0] - from;
        for (int k = 1; k < n; ++k)
            if (t < when[k]) return glm::mix(at[k-1] - from, at[k] - from, (t - when[k-1]) / (when[k] - when[k-1]));
        return at[n-1] - from;
    }
    Step step(float t) const {
        const float a = t - kBlend, b = t + kBlend;
        // (measured from where it begins: 24 km out the difference of two places is steps of 2 mm - the first of a walk faced every
        //  way there is. And the mean from where he is now: the seconds' own rounding times a kilometre walked shook him by 10 cm)
        const glm::vec3 o = at[0], now = line(t, o);
        glm::vec3 sum = (at[n-1] - o - now) * std::max(0.f, b - std::max(a, when[n-1])) - now * std::max(0.f, std::min(b, when[0]) - a);
        for (int k = 1; k < n; ++k) {
            const float lo = std::max(a, when[k-1]), hi = std::min(b, when[k]);
            if (hi > lo) sum += (hi - lo) * (glm::mix(at[k-1] - o, at[k] - o, (.5f * (lo + hi) - when[k-1]) / (when[k] - when[k-1])) - now);
        }
        const glm::vec3 d = (line(b, o) - line(a, o)) / (2.f * kBlend);
        return {o + now + sum / (2.f * kBlend), {d.x, d.z}};
    }
    // The way somebody faces who walks it forward (0 looks toward -z, as npc::View::yaw).
    float facing(float t) const {
        glm::vec2 d = step(t).velocity;
        if (glm::dot(d, d) < 1e-4f) {
            const int k = t < .5f * total() ? 1 : n - 1;
            d = {at[k].x - at[k-1].x, at[k].z - at[k-1].z};
        }
        return std::atan2(d.x, -d.y);
    }
};

}  // namespace vibe::npc
