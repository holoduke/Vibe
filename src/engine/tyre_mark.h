#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::tyre_mark {

// Signed tread and road speed along the wheel's forward axis, in m/s.
// A fast rolling tyre can slip a few m/s within grip. A locked one still
// deposits rubber right down to walking speed.
inline float deposit(float angle, float lateral, float forward, float tread) {
    const float slip = std::abs(tread - forward);
    const float ratio = slip / std::max(std::abs(forward), 3.f);
    const float spin = glm::smoothstep(1.35f, 5.5f, slip) * glm::smoothstep(.085f, .28f, ratio);
    const float slide = glm::smoothstep(.155f, .365f, angle) * glm::smoothstep(1.15f, 3.2f, lateral);
    return slide + (1.f - slide) * spin;
}

// Each end extends by this much beyond its sample. See gd_tyre in gpu_decal_apply.comp.
constexpr float kOverlap = .085f;
constexpr float kMaxStep = 3.f;

struct Segment {
    glm::vec3 centre{}, along{}, normal{}, side{};
    float start = 0, end = 0, station = 0, sideways = 0;
    bool spot = false;
};

struct Stroke {
    glm::vec3 anchor{}, tip{};
    float level = 0, distance = 0;
    bool hard = false, stamped = false;

    // At most one decal per update. Keep the last slipping point so that a
    // short lock can taper there even if the next contact is in the air.
    bool advance(glm::vec3 at, glm::vec3 halfAxle, glm::vec3 up, float k, bool paved, Segment& out) {
        const bool active = k >= (paved ? .055f : .18f);
        if (!active && (level == 0.f || hard != paved)) {
            level = 0;
            return false;
        }
        if (active && (level == 0.f || hard != paved || glm::distance(anchor, at) > kMaxStep)) {
            anchor = tip = at;
            level = k * .5f;
            hard = paved;
            distance = 0;
            stamped = false;
            return false;
        }
        if (active) tip = at;
        const glm::vec3 d = tip - anchor;
        const float len = glm::length(d);
        const bool spot = active && distance == 0.f && !stamped && len < .035f && k > .45f;
        if (!spot && len < (active ? .4f : .09f)) {
            if (!active) level = 0;
            return false;
        }
        const float width = std::max(glm::length(halfAxle), .06f);
        const glm::vec3 dir = spot ? glm::cross(up, halfAxle) : d;
        const glm::vec3 right = glm::cross(up, dir);
        if (glm::dot(right, right) < 1.e-6f) {
            level = 0;
            return false;
        }
        const glm::vec3 along = glm::normalize(dir);
        const glm::vec3 across = glm::normalize(right);
        out.centre = spot ? anchor : .5f * (anchor + tip);
        out.along = along * (kOverlap + (spot ? .055f : .5f * len));
        out.normal = glm::cross(along, across);
        out.side = across * width;
        out.sideways = std::min(1.f, std::abs(glm::dot(halfAxle, along)) / width);
        out.station = distance + (spot ? 0.f : .5f * len);
        out.start = spot ? k : level;
        out.end = active ? k : 0.f;
        out.spot = spot;
        stamped = spot;
        if (!spot) {
            anchor = tip;
            distance += len;
        }
        level = out.end;
        return true;
    }
};

} // namespace vibe::tyre_mark
