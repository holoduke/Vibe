#pragma once
#include "game/showcase.h"
#include <glm/glm.hpp>
#include <vector>

namespace vibe::showcase {
// Road points are spaced differently on the dirt circuit and on the highway.
// Plan in metres once at each cut. The backwards pass starts braking before a bend.
inline void planDrive(std::vector<glm::vec4>& route, const DriveLeg& leg) {
    if (route.size() < 4) return;
    const float lateral = leg.slide ? 7.6f : 7.f;
    for (size_t i=0; i<route.size(); ++i) {
        auto& p = route[i];
        if (std::string_view(leg.route) == "hill") p.w *= 1.55f;
        if (i<3 || i+3>=route.size()) continue;
        const auto a = glm::vec2(p.x-route[i-3].x,p.z-route[i-3].z);
        const auto b = glm::vec2(route[i+3].x-p.x,route[i+3].z-p.z);
        const float span = .5f*(glm::length(a)+glm::length(b));
        const float turn = std::atan2(std::abs(a.x*b.y-a.y*b.x),glm::dot(a,b));
        if (turn>.01f) p.w = std::min(p.w, std::sqrt(lateral*span/turn));
    }
    route.back().w = 0.f;
    for (size_t i=route.size()-1; i>0; --i) {
        const float ds=glm::distance(glm::vec3(route[i]),glm::vec3(route[i-1]));
        route[i-1].w=std::min(route[i-1].w,std::sqrt(route[i].w*route[i].w+8.f*ds));
    }
}

// A brief rear brake tap on turn-in. Release as soon as the tail starts to step out.
struct Drift {
    float remaining=0, cooldown=0;
    float brake(float dt, float steer, float speed, float slip, float off) {
        cooldown=std::max(0.f,cooldown-dt);
        if (off>1.8f || speed<12.f || std::abs(slip)>.19f) remaining=0;
        else if (cooldown<=0 && std::abs(steer)>.27f) {
            remaining=.22f;
            cooldown=2.6f;
        }
        float tap=std::min(1.f,remaining/.08f);
        remaining=std::max(0.f,remaining-dt);
        return tap;
    }
};
} // namespace vibe::showcase
