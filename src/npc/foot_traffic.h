#pragma once
#include "npc/vehicle_space.h"
#include <algorithm>
#include <cmath>
#include <span>

namespace vibe::npc::foot_traffic {

// A local steering decision is independent of route ownership. Probe in
// the vehicle's frame without asking the traffic guard to move anything.
struct Outline {
    glm::vec2 c, right, forward, half;
    glm::vec2 velocity;
    uint32_t key;
    explicit Outline(const VBox& box)
        : c(box.c),right(box.right()),forward(right.y,-right.x),
          half(box.hw,box.hl),velocity(box.vel),key(box.key) {}
    glm::vec2 local(glm::vec2 v) const {return {glm::dot(v,right),glm::dot(v,forward)};}
    // Fraction of a stride before contact. Inside a margin a person
    // can still step away from the nearest face or parallel to it.
    float sweep(glm::vec2 p,glm::vec2 delta,float margin) const {
        const auto start=local(p-c), step=local(delta), limit=half+glm::vec2(margin);
        const auto gap=glm::abs(start)-limit;
        if (std::max(gap.x,gap.y)<=.0001f) {
            const int axis=gap.x>gap.y ? 0 : 1;
            return start[axis]*step[axis]<-.00001f ? 0.f : 1.f;
        }
        float enter=0, leave=1;
        for (int i=0;i<2;++i) {
            if (std::abs(step[i])<.00001f) {
                if (gap[i]>=0) return 1;
                continue;
            }
            const float a=(-limit[i]-start[i])/step[i], b=(limit[i]-start[i])/step[i];
            enter=std::max(enter,std::min(a,b));
            leave=std::min(leave,std::max(a,b));
            if (enter>=leave) return 1;
        }
        return enter;
    }
};

struct Choice { uint32_t key=0; glm::vec2 towards{0}; };

// Reuse a single broad-phase shortlist for all four corners and the
// final stride. Test the approach to a corner, then bias towards the
// exit that sees the goal. The previous direction breaks near ties.
template<class Land>
glm::vec2 steer(std::span<const Outline> boxes,glm::vec2 p,glm::vec2 goal,
                glm::vec2 wish,float speed,Choice& prior,Land land) {
    const float reach=std::min(glm::distance(p,goal),std::clamp(speed*1.35f,3.2f,7.f));
    const float horizon=reach/std::max(speed,1.3f);
    const Outline* first=nullptr;
    float entry=1;
    for (const auto& b:boxes) {
        const float u=b.sweep(p,wish*reach-b.velocity*horizon,.53f);
        if (u<entry) {entry=u; first=&b;}
    }
    if (!first) {prior={}; return wish;}
    float best=1.e9f;
    glm::vec2 direction(0);
    for (float x:{-1.f,1.f}) for (float y:{-1.f,1.f}) {
        const auto corner=first->c+first->right*(x*(first->half.x+.88f))+
                          first->forward*(y*(first->half.y+.88f));
        const auto delta=corner-p;
        const float d=glm::length(delta);
        if (d<.15f || first->sweep(p,delta,.38f)<1) continue;
        const auto dir=delta/d;
        const auto step=dir*std::min(d,reach);
        if (!land(p+step)) continue;
        bool clear=true;
        for (const auto& b:boxes) {
            if (&b==first) continue;
            if (b.sweep(p,step-b.velocity*std::min(d,reach)/std::max(speed,1.3f),.36f)<1) {
                clear=false; break;
            }
        }
        if (!clear) continue;
        const float cost=d+glm::distance(corner,goal)+(first->sweep(corner,goal-corner,.46f)<1 ? 2.f : 0.f)
            -.85f*glm::dot(dir,wish)-(prior.key==first->key ? 1.4f*glm::dot(dir,prior.towards) : 0.f);
        if (cost<best) {best=cost; direction=dir;}
    }
    prior={first->key,direction};
    return direction;
}

inline float stride(std::span<const Outline> boxes,glm::vec2 p,glm::vec2 facing,float distance,float dt) {
    float fraction=1;
    for (const auto& b:boxes)
        fraction=std::min(fraction,b.sweep(p,facing*distance-b.velocity*dt,.34f));
    return distance*fraction;
}
} // namespace vibe::npc::foot_traffic
