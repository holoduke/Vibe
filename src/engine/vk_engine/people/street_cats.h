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
                    c.yaw=c.random()*6.283185f;
                    c.rest=.48f;
                    break;
                }
            }
            if (!c.active) continue;
            c.clock+=dt;
            c.rest-=dt;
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
            if (d>.09f && c.rest<=0) {
                const float turn=std::remainder(std::atan2(-delta.x,-delta.z)-c.yaw,6.283185f);
                c.yaw+=std::clamp(turn,-dt*4.2f,dt*4.2f);
                if (std::abs(turn)<.45f) target=std::min(.82f,d*2.9f);
            }
            c.speed+=std::clamp(target-c.speed,-dt*3.1f,dt*2.f);
            if (c.speed<.001f || d<=.09f) {c.speed=0;continue;}
            glm::vec3 p=c.at+delta*(c.speed*dt/d);
            p.y=height(p.x,p.z);
            if (std::abs(p.y-c.at.y)>.085f || p.y<=water+.1f ||
                (c.scan<0 && road_clear::on_road(p.x,p.z,.1f))) {
                c.goal=c.at; c.speed=0; c.rest=.34f;
            } else {
                if (c.scan<0) c.scan=.15f;
                c.step+=c.speed*dt*14.f;
                c.at=p;
            }
        }
    }
};

inline void pose(const Cat& c,const auto& ellipsoid) {
    using V=glm::vec3;
    const V coat=c.coat==0?V(.46f,.19f,.065f):c.coat==1?V(.18f,.155f,.137f):V(.041f,.038f,.04f);
    const V socks(.74f,.66f,.55f), dark=coat*.42f;
    const float walk=c.speed/.82f;
    const float h=.225f+.009f*walk*std::sin(2*c.step)+.003f*std::sin(c.clock*3.4f);
    auto ball=[&](V at,V r,V color){ellipsoid(at,r,color,V(0,1,0));};
    auto link=[&](V a,V b,float r,V color) {
        ellipsoid(.5f*(a+b),V(r,.5f*glm::distance(a,b)+r*.53f,r),color,glm::normalize(b-a));
    };
    ball(V(0,h,0),V(.084f,.092f,.211f),coat);
    ball(V(0,h,.134f),V(.093f,.104f,.105f),coat);
    link(V(0,h,-.153f),V(0,h+.075f,-.215f),.072f,socks);
    const V face(.019f*std::sin(c.clock*1.93f)*(1.f-walk),h+.112f,-.225f);
    ball(face,V(.082f,.076f,.074f),coat);
    ball(face+V(0,-.021f,-.059f),V(.046f,.031f,.034f),socks);
    ball(face+V(0,-.009f,-.091f),V(.011f,.008f,.007f),V(.19f,.078f,.066f));
    for (float side:{-1.f,1.f}) {
        link(face+V(.041f*side,.043f,0),face+V(.068f*side,.091f,.004f),.025f,dark);
        ball(face+V(.068f*side,.096f,.004f),V(.013f,.02f,.011f),dark);
        ball(face+V(.036f*side,.006f,-.063f),V(.014f,.012f,.008f),V(.49f,.56f,.13f));
        ball(face+V(.036f*side,.006f,-.069f),V(.005f,.011f,.004f),V(.008f));
        for (float end:{-1.f,1.f}) {
            const V hip(.052f*side,h-.016f,.145f*end);
            float phase=c.step+(side<0?3.14f:0.f)+(end<0?2.36f:0.f);
            const V paw(hip.x,.016f+walk*.049f*std::max(0.f,std::sin(phase)),hip.z+walk*.08f*std::cos(phase));
            V knee=.51f*(hip+paw)+V(0,.006f,-end*.032f);
            link(hip,knee,.035f,coat);link(knee,paw,.021f,coat);
            ball(paw+V(0,0,-.012f),V(.023f,.018f,.035f),socks);
        }
    }
    V base(0,h+.039f,.192f);
    for(int i=1;i<=7;++i) {
        const float u=float(i)/7.f;
        V tip(.078f*u*std::sin(c.clock*2.4f-2.f*u),h+.04f+.28f*u,.19f+.18f*std::sin(2.45f*u));
        link(base,tip,.023f-.009f*u,i%2?dark:coat);
        base=tip;
    }
}
} // namespace vibe::street_cats
