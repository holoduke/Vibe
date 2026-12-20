#pragma once

#include "engine/forest_stand.h"
#include "engine/globe.h"
#include "engine/volcano.h"

namespace vibe::volcano::snags {

// The live forest ends before the ash fields do. Retain the same jittered
// candidates on both sides of the treeline, including in the far stream.
constexpr float top_altitude = 1430.f;
constexpr float max_density = .22f;
inline bool intersects(float x0, float z0, float side) {
    const float dx = std::clamp(x,x0,x0+side)-x;
    const float dz = std::clamp(z,z0,z0+side)-z;
    return dx*dx+dz*dz < 3900.f*3900.f;
}

struct Stand {
    float density = 0.f;
    float pine = 0.f;
    float size = 1.f;
};

inline Stand at(float east, float south, float altitude, float normal_y, Sample ground) {
    using stand::smoothstep;
    if (ground.weight<=.02f || ground.road<12.f || altitude<=20.f ||
        altitude>=top_altitude || normal_y<=.62f) return {};
    // Old stands break into clumps on sheltered benches. Two independent
    // scales of noise stagger the retreat and leave exposed gaps.
    const float grove=stand::vnoise(east/128.f+23.f,south/128.f-11.f);
    const float group=stand::vnoise(east/32.f-64.f,south/32.f+5.f);
    const float patch=smoothstep(.32f,.78f,.62f*grove+.38f*group);
    const float foothill=smoothstep(20.f,83.f,altitude)*smoothstep(.02f,.42f,ground.weight);
    const float wind=smoothstep(145.f,top_altitude,altitude);
    const float ledge=smoothstep(.62f,.9f,normal_y);
    const float verge=.46f+.54f*smoothstep(12.f,23.f,ground.road);
    const float density=max_density*foothill*(1.f-wind)*ledge*verge*(.045f+.955f*patch*patch);
    return {density,.48f+.27f*wind+.2f*grove,1.f-.34f*wind};
}

// A driver on a high switchback still needs the nearby trunks. Use the
// surveyed land under the eye in the stream, the draw and the shadow pass.
inline float eye_height(glm::vec3 eye, float water) {
    const auto& chart=globe::current();
    glm::dvec2 p(eye.x,eye.z);
    if (!chart.home && globe::ring_now().on)
        p=globe::home_az(globe::to_planet(chart,eye.x,eye.z));
    const float base=water+60.f;
    const auto s=(chart.home || globe::ring_now().on) ? sample(float(p.x),float(p.y)) : Sample{};
    const float land=std::clamp(s.ground(base),base,water+top_altitude);
    return std::max(eye.y-land,0.f);
}
} // namespace vibe::volcano::snags
