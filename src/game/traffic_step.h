#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

namespace vibe::game {

// Handed to the animator only. Replicas already receive normal position,
// heading and locomotion through the pedestrian stream.
struct TrafficPose {
    float weight=0, side=0;
    uint8_t style=0;
    bool struck=false;
    float time=0;
    glm::vec2 impulse{0};   // initial push in world XZ, before the recovery steps turn the walker
};

// A short interruption of an existing walk, with a passive push followed
// by footwork. Keep the two separate so a push cannot become a sprint.
struct TrafficStep {
    glm::vec2 outward{0}, exit{0};
    float push=0, pace=0, distance=0, time=0, duration=0;
    float side=1;
    uint8_t style=0;
    bool struck=false;

    static TrafficStep stand_up(float duration) {
        TrafficStep step;
        step.duration=duration;
        step.struck=true;
        return step;
    }
    bool active() const { return time<duration; }
    TrafficPose pose() const {
        if (!active() || pace==0.f) return {};
        const float load=std::min({1.f,time/.085f,(duration-time)/.24f});
        return {load,side,style,struck,time,outward*push};
    }
    template<class CanStep>
    void advance(float dt, glm::vec3& at, float& yaw, float& speed, float limit, CanStep allowed) {
        if (pace==0.f && push==0.f) { speed=0; time+=dt; return; }
        const auto start=at;
        // A delayed AI tick still checks each foothold on the way out.
        for (float left=std::min(dt,duration-time);left>.00001f;) {
            const float h=std::min(left,1.f/60.f);
            const float t=time+.5f*h;
            const float drive=std::min({1.f,t/.12f,std::max(0.f,(duration-t-.08f)/.22f)});
            const float run=std::min(limit>0 ? limit:pace,pace)*drive;
            const float step=std::min(distance,h*run);
            const auto carry=outward*(push*h*std::exp(-t/.16f));
            const auto stride=exit*step;
            auto try_step=[&](glm::vec2 v) {
                if (glm::dot(v,v)<1.e-12f) return false;
                glm::vec3 next=at+glm::vec3(v.x,0,v.y);
                if (!allowed(at,next)) return false;
                at=next;
                return true;
            };
            if (try_step(carry+stride) || try_step(stride)) distance-=step;
            else try_step(carry);
            time+=h; left-=h;
        }
        const auto delta=glm::vec2(at.x-start.x,at.z-start.z);
        speed=dt>0 ? glm::length(delta)/dt : 0;
        if (speed>.05f) {
            const float turn=std::remainder(std::atan2(delta.x,-delta.y)-yaw,6.2831853f);
            const float rate=struck ? 6.f:10.f;
            yaw+=std::clamp(turn,-dt*rate,dt*rate);
        }
        if (duration-time<.0001f) time=duration;
    }
};
} // namespace vibe::game
