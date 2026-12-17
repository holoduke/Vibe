#pragma once
#include "engine/road_clear.h"
#include "npc/npc.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace vibe::street_cats {
// Ambient wildlife. Nearby walkers supply reachable starting points; cats
// keep their own path, gait and rest timer even when that person departs.
struct Cat {
    glm::vec3 home{}, at{}, goal{};
    float yaw=0, step=0, speed=0, rest=0, clock=0, scan=0;
    uint32_t seed=0, coat=0;
    float sit=0, idle=0, turn_rate=0, phase=0, pivot_step=0, stride=0;
    glm::vec2 slope{};
    bool active=false;
    float random() { seed=1664525u*seed+1013904223u; return float(seed>>8)/16777216.f; }
};
struct Colony {
    Cat cats[2]{};
    float wait=0;
    uint32_t serial=0;
    void tick(float dt, glm::vec3 eye, const auto& views, float water, const auto& height, const auto& clear) {
        dt=std::clamp(dt,0.f,.1f);
        wait-=dt;
        for (auto& c:cats) {
            if (c.active && glm::distance(eye,c.at)>47.f) c.active=false;
            if (!c.active && wait<=0.f) {
                wait=2.7f;
                ++serial;
                for (size_t j=0;j<views.size();++j) {
                    const auto& v=views[(j+serial*37u)%views.size()];
                    if (v.hidden || v.kind!=npc::Kind::Person || v.pose!=npc::Pose::Walk || v.car!=npc::kNoCar) continue;
                    float dist=glm::distance(v.pos,eye);
                    if (dist<10.f || dist>31.f || v.pos.y<water+.3f || road_clear::on_road(v.pos.x,v.pos.z,.12f)) continue;
                    if (&c!=cats && cats[0].active && glm::distance(v.pos,cats[0].at)<12.f) continue;
                    auto p=v.pos;
                    p.y=height(p.x,p.z);
                    if (std::abs(v.pos.y-p.y)>.25f) continue;
                    c=Cat{};
                    c.seed=serial*277u+v.id*811u;
                    c.coat=c.seed%3u;
                    c.active=true;
                    c.home=c.at=c.goal=p;
                    c.phase=c.random()*17.f;
                    c.yaw=c.random()*6.283185f;
                    c.rest=.48f;
                    break;
                }
            }
            if (!c.active) continue;
            c.clock+=dt;
            c.rest-=dt;
            // Sit only on longer stops. Stand back up before choosing a heading.
            c.idle=c.speed<.01f ? c.idle+dt : 0.f;
            const bool settle=c.idle>.37f && c.rest>(c.sit>0.f?.58f:1.75f);
            c.sit=glm::clamp(c.sit+(settle?1.82f:-2.2f)*dt,0.f,1.f);
            if (glm::distance(c.at,eye)<9.f && (c.speed>0.f || c.clock<=dt)) {
                const auto rise=[&](float x,float z) {
                    const float h=height(c.at.x+x,c.at.z+z)-height(c.at.x-x,c.at.z-z);
                    return std::abs(h)<.117f ? h/.32f : 0.f;
                };
                const glm::vec2 gradient(rise(.16f,0),rise(0,.16f));
                c.slope=glm::mix(c.slope,gradient,c.clock<=dt ? 1.f : std::min(1.f,dt*22.f));
            }
            c.scan-=dt;
            glm::vec3 delta=c.goal-c.at;
            delta.y=0.f;
            float d=glm::length(delta);
            if (d<.1f && c.rest<=0) {
                c.rest=.6f+c.random()*3.f;
                for(int trial=0;trial<5;++trial) {
                    float a=6.283185f*c.random();
                    auto p=c.home+glm::vec3(std::sin(a),0,std::cos(a))*(1.3f+4.7f*c.random());
                    p.y=height(p.x,p.z);
                    if (std::abs(p.y-c.at.y)>.48f || road_clear::on_road(p.x,p.z,.12f) ||
                        !clear(c.at+glm::vec3(0,.17f,0),p+glm::vec3(0,.17f,0))) continue;
                    c.goal=p;
                    break;
                }
            }
            float target=0;
            const float old_yaw=c.yaw;
            if (d>=.1f && c.rest<=0 && c.sit<=0) {
                const float turn=std::remainder(std::atan2(-delta.x,-delta.z)-c.yaw,6.283185f);
                c.yaw+=std::clamp(turn,-dt*4.2f,dt*4.2f);
                if (std::abs(turn)<.45f) target=std::min(.82f,d*2.9f);
            }
            c.turn_rate=glm::mix(c.turn_rate,(c.yaw-old_yaw)/std::max(dt,.001f),std::min(dt*15.f,1.f));
            c.speed+=std::clamp(target-c.speed,-dt*3.1f,dt*2.f);
            // Blend into a planted rest. When changing direction in place,
            // pick up alternating pairs of feet instead of spinning on them.
            c.pivot_step=glm::fract(c.pivot_step+std::abs(c.yaw-old_yaw)/1.26f);
            c.stride=std::max(0.f,c.stride-dt*4.8f);
            if (c.speed<.001f || d<=.09f) {c.speed=0;continue;}
            glm::vec3 p=c.at+delta*(c.speed*dt/d);
            p.y=height(p.x,p.z);
            if (std::abs(p.y-c.at.y)>.085f || p.y<=water+.1f ||
                (c.scan<0 && road_clear::on_road(p.x,p.z,.1f))) {
                c.goal=c.at; c.speed=0; c.rest=.34f;
            } else {
                if (c.scan<0) c.scan=.15f;
                c.step=std::fmod(c.step+c.speed*dt/.432f,1.f);
                c.stride=std::max(c.stride,glm::smoothstep(0.f,.44f,c.speed));
                c.at=p;
            }
        }
    }
};
} // namespace vibe::street_cats
