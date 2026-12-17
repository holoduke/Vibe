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

// The road movie is a camera shoot. Evaluate a continuous path in metres on
// the authored road surface, even on the first frame after crossing the island.
// The crash reel and actual driving still use the live physics vehicle.
struct RoadMovie {
    int legIndex = -1;
    std::vector<glm::vec4> points;
    std::vector<float> metres;
    float distance=0, speed=0, slide=0, bank=0, steer=0, rearTravel=0;
    bool sliding=false;

    bool start(int index, std::vector<glm::vec4> path, const DriveLeg& leg) {
        if (path.size()<4) return false;
        *this = {};
        points.reserve(path.size());
        metres.reserve(path.size());
        for (auto p : path) {
            const float ds=points.empty()?0.f:glm::distance(glm::vec3(p),glm::vec3(points.back()));
            if (!points.empty() && ds<.01f) continue;
            metres.push_back(metres.empty()?0.f:metres.back()+ds);
            points.push_back(p);
        }
        if (points.size()<4) return false;
        planDrive(points,leg);
        legIndex=index;
        speed=std::min(leg.entrySpeed,points.front().w);
        sliding=leg.slide;
        return true;
    }

    // Cubic Hermite with distance-weighted tangents, also at joins between
    // different road samplings. Speed limits interpolate without overshoot.
    glm::vec4 at(float s) const {
        s=std::clamp(s,0.f,metres.back());
        const size_t j=std::clamp<size_t>(std::upper_bound(metres.begin(),metres.end(),s)-metres.begin(),1,metres.size()-1);
        const size_t i=j-1, a=i?i-1:i, b=std::min(j+1,points.size()-1);
        const float h=metres[j]-metres[i], t=(s-metres[i])/h;
        const glm::vec3 m=glm::vec3(points[j]-points[a])*(h/(metres[j]-metres[a]));
        const glm::vec3 n=glm::vec3(points[b]-points[i])*(h/(metres[b]-metres[i]));
        const auto p=glm::mix(glm::vec3(points[i]),glm::vec3(points[j]),t*t*(3-2*t))
                    + t*(1-t)*((1-t)*m-t*n);
        return {p,std::lerp(points[i].w,points[j].w,t)};
    }

    struct Frame {
        glm::vec3 position, velocity;
        float heading, pitch, yawRate, throttle;
    };
    Frame advance(float dt) {
        const float target=at(distance).w;
        const float dv=std::clamp(target-speed,-5.f*dt,3.8f*dt);
        distance=std::min(metres.back(),distance+(speed+.5f*dv)*dt);
        speed+=dv;
        const auto pos=glm::vec3(at(distance));
        const auto tangent=[&](float s) {
            const auto v=glm::vec3(at(s+2.f)-at(s-2.f));
            return glm::length(v)>.001f?glm::normalize(v):glm::vec3(0,0,-1);
        };
        const auto dir=tangent(distance);
        const auto ahead=tangent(std::min(metres.back()-1.f,distance+6.f));
        const float turn=std::atan2(glm::cross(dir,ahead).y,glm::dot(dir,ahead))/6.f;
        const float g=std::clamp(turn*speed*speed/9.81f,-1.f,1.f);
        // Commit to the bend, countersteer into the slide, then unwind as
        // lateral load falls. The rear wheels spin faster on the loose surface.
        const float slip=sliding ? .34f*std::copysign(glm::smoothstep(.18f,.69f,std::abs(g)),g)
                                     *glm::smoothstep(8.f,14.f,speed) : 0.f;
        slide+=(slip-slide)*(1-std::exp(-dt*4.f));
        bank+=(-.047f*g-bank)*(1-std::exp(-dt*6.f));
        steer+=(std::clamp(2.6f*turn-slide*.8f,-.5f,.5f)-steer)*(1-std::exp(-dt*9.f));
        rearTravel+=speed*dt*(1+.68f*std::abs(slide));
        return {pos,dir*speed,std::atan2(-dir.x,-dir.z)+slide,
                std::asin(std::clamp(dir.y,-1.f,1.f)),turn*speed,
                dv<0.f ? 0.f : dv>.001f ? 1.f : .53f};
    }
};
} // namespace vibe::showcase
