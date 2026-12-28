#pragma once

#include "engine/volcano.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace vibe::volcano::fall {

// A local fall uses one debris-only heightfield. All points here are in
// the fully surveyed part of the cone, well outside the home heightfield.
constexpr int grid = 104;
constexpr float cell = spacing * .5f, half = .5f * (grid - 1) * cell;
constexpr int capacity = 5, kinds = 4;
struct Stone {
    glm::vec3 centre{}, velocity{}, spin{};
    glm::quat rotation{1,0,0,0};
    float delay{}, radius{};
    int kind{};
    float mass() const { return 3300.f * radius * radius * radius; }
};

// The walker is a kinematic capsule outside the rigid-body simulation.
// Redirect a closing stone and let a walking boot nudge loose scree.
inline glm::vec3 deflect(glm::vec3 offset, glm::vec3 relativeVelocity, float radius) {
    offset.y -= std::clamp(offset.y,-.6f,.6f);
    const float d2 = glm::dot(offset,offset);
    if (d2 >= (.3f+radius)*(.3f+radius) || d2 < .000001f) return {};
    const glm::vec3 n = offset / std::sqrt(d2);
    return n * (1.18f * std::max(0.f,-glm::dot(relativeVelocity,n)));
}

struct Fall {
    glm::vec2 middle{};
    std::array<Stone,capacity> stones{};
    int count{};
    bool inside(glm::vec3 p) const {
        const auto d = glm::abs(glm::vec2(p.x,p.z) - middle);
        return std::max(d.x,d.y) < half - 2.f;
    }
};

inline bool nearby(glm::vec3 p) {
    if (p.y < 480.f || p.y > 2090.f || std::abs(p.x-x) > 2400.f || std::abs(p.z-z) > 2400.f) return false;
    const Sample s = sample(p.x,p.z);
    return s.weight >= .999f && std::abs(p.y - s.height) < 55.f;
}

inline Sample land(glm::vec2 p) { return sample(p.x,p.y); }
inline glm::vec2 descent(glm::vec2 p) {
    const glm::vec2 a(1.5f,0), b(0,1.5f);
    return glm::vec2(land(p-a).height-land(p+a).height, land(p-b).height-land(p+b).height) / 3.f;
}

struct Sequence {
    uint32_t seed = 0x67a8b195u;
    float wait = 7.f;
    float random() {
        seed = 1664525u*seed + 1013904223u;
        return float(seed >> 8) / 16777216.f;
    }
    // Sample a fan of exposed faces. Prefer a long, clear drop, including
    // off the road on foot. Gravity and the actual surface decide the runout.
    Fall choose(glm::vec3 eye, glm::vec2 forward, float speed) {
        Fall f;
        if (!nearby(eye)) return f;
        glm::vec2 source{}, down{};
        float best = 0;
        const float reach = std::clamp(speed * 2.4f, 0.f, 46.f);
        for (int i=0; i<36; ++i) {
            const float a = (random()-.5f) * 1.50f;
            const auto p = glm::vec2(eye.x,eye.z) + forward*reach +
                (22.f + 24.f*random()) * (forward*std::cos(a) + glm::vec2(-forward.y,forward.x)*std::sin(a));
            const auto s = land(p);
            if (s.weight < 1.f || s.road < 12.f || s.height < 500.f ||
                glm::distance(p,glm::vec2(x-56.f,z-28.f)) < 110.f) continue;
            const auto g = descent(p);
            if (glm::dot(g,g) < .16f) continue;
            const auto d = glm::normalize(g);
            const float lip = s.height - land(p+4.f*d).height;
            const float drop = s.height - land(p+19.f*d).height;
            if (lip < 1.15f || drop < 5.f) continue;
            const float bank = speed > 5.f && land(p+14.f*d).road < 9.f ? 2.f : 1.f;
            const float score = (lip + .36f*std::min(drop,24.f)) * (.68f + .32f*random()) *
                                (1.f - .6f*std::abs(a)) * bank;
            if (score > best) { best=score; source=p; down=d; }
        }
        if (!best) return f;
        // Align samples with the 3 m survey, including the edge of the road cut.
        f.middle = glm::round((source + 28.f*down - half) / cell) * cell + half;
        const int n = 3 + int(3.f*random());
        const glm::vec2 across(-down.y,down.x);
        float delay = 0;
        for (int i=0; i<n; ++i) {
            const auto p = source + across*((i%2 ? -1.f : 1.f)*(.9f*i + .35f*random())) - down*(.35f*i);
            const auto s = land(p);
            if (s.road < 9.f || s.weight < 1.f) continue;
            Stone& r = f.stones[f.count++];
            r.delay = delay;
            delay += .22f + .38f*random();
            r.radius = i==0 ? .31f + .09f*random() : .145f + .16f*random();
            r.kind = int(random()*float(kinds));
            const auto g = descent(p);
            const auto normal = glm::normalize(glm::vec3(g.x,1,g.y));
            r.centre = glm::vec3(p.x,s.height,p.y) + normal*(1.38f*r.radius + .08f);
            const auto v = down*(2.3f + 2.6f*random()) + across*(2.2f*random()-1.1f);
            r.velocity = {v.x,.3f+1.1f*random(),v.y};
            r.spin = glm::vec3(v.y,random()-.5f,-v.x)*(.22f+.34f*random())/r.radius;
            r.rotation = glm::quat(glm::vec3(6.28f*random(),6.28f*random(),6.28f*random()));
        }
        return f;
    }
};

// The terrain is bilinear between survey points. Keep the patch independent
// of the car's own ground so a rockfall can't give its wheels a second road.
inline bool heights(glm::vec2 middle, float* out) {
    for (int j=0; j<grid; ++j) for (int i=0; i<grid; ++i) {
        const auto s = land(middle - half + cell*glm::vec2(i,j));
        if (s.weight < 1.f) return false;
        *out++ = s.height;
    }
    return true;
}

} // namespace vibe::volcano::fall
