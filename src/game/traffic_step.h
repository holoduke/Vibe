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
    glm::vec2 danger{0};    // direction to the approaching vehicle
    float prepare=0, urgency=0;

    static TrafficPose blend(const TrafficPose& a,const TrafficPose& b,float mix) {
        if (b.weight<=0) {
            auto out=a;
            out.weight*=1.f-mix;
            return out;
        }
        auto out=b;
        if (a.weight>0 && a.struck==b.struck && a.style==b.style && b.time>=a.time) {
            out.time=glm::mix(a.time,b.time,mix);
            out.weight=glm::mix(a.weight,b.weight,mix);
        } else {
            out.time*=mix;
            out.weight*=mix;
        }
        return out;
    }
};

// A short interruption of an existing walk, with a passive push followed
// by footwork. Keep the two separate so a push cannot become a sprint.
struct TrafficStep {
    glm::vec2 outward{0}, exit{0};
    float push=0, pace=0, distance=0, time=0, duration=0;
    float side=1;
    uint8_t style=0;
    bool struck=false;
    float prepare=0, urgency=0, alternate_distance=0;
    glm::vec2 alternate{0};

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
        return {load,side,style,struck,time,outward*push,-outward,prepare,urgency};
    }
    // Check both landings with the same constraints as the actual feet.
    // Once committed, don't flip sides on consecutive simulation ticks.
    template<class CanStep>
    void choose_exit(glm::vec3 at,CanStep& allowed) {
        auto clearance=[&](glm::vec2 dir,float length) {
            auto from=at;
            float traveled=0;
            while (traveled<length) {
                const float end=std::min(traveled+.18f,length);
                auto next=at+glm::vec3(dir.x,0,dir.y)*end;
                next.y=from.y;
                if (!allowed(from,next)) break;
                traveled=end;
                from=next;
            }
            return traveled;
        };
        const float reach=clearance(exit,distance);
        if (reach>=distance-.01f) return;
        const float other=clearance(alternate,alternate_distance);
        if (alternate_distance-other+.12f<distance-reach) {
            exit=alternate;
            side=-side;
            distance=alternate_distance;
            duration=std::max(duration,prepare+distance/pace+.36f);
        }
    }
    template<class CanStep>
    void advance(float dt, glm::vec3& at, float& yaw, float& speed, float limit, CanStep allowed) {
        if (pace==0.f && push==0.f) { speed=0; time+=dt; return; }
        if (time==0 && alternate_distance>0 && dt>0) choose_exit(at,allowed);
        const auto start=at;
        // A delayed AI tick still checks each foothold on the way out.
        for (float left=std::min(dt,duration-time);left>.00001f;) {
            const float h=std::min(left,1.f/60.f);
            const float t=time+.5f*h;
            const float drive=std::clamp(std::min((t-prepare)/.12f,(duration-t-.08f)/.22f),0.f,1.f);
            const float run=std::min(limit>0 ? limit:pace,pace)*drive;
            // Brake over the last foothold, including short sidesteps where
            // the walker needs to stay out of the lane until the car passes.
            const float gait=prepare>0 ? std::min(run,std::sqrt(std::max(0.f,36.f*distance))) : run;
            const float step=std::min(distance,h*gait);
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
