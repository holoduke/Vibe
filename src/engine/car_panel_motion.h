#pragma once
#include "engine/car_damage.h"
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace vibe::car_damage {

// Sweep the detached part's centre in the moving target's body frame.
// A part already overlapping the box has no new entry impulse.
struct PanelContact {
    float time=1.001f;
    glm::vec3 normal{0};
    bool test(glm::vec3 start,glm::vec3 end,glm::vec3 centre,glm::vec3 half,float pad) {
        const auto p=start-centre,v=end-start;
        half+=glm::vec3(pad);
        float lo=0,hi=std::min(time,1.f);
        glm::vec3 n(0);
        for (int i=0;i<3;++i) {
            if (std::abs(v[i])<1e-6f) {
                if (std::abs(p[i])>half[i]) return false;
                continue;
            }
            const float edge=std::copysign(half[i],v[i]);
            const float entry=(-edge-p[i])/v[i];
            if (entry>lo) {
                lo=entry;
                n=glm::vec3(0); n[i]=v[i]>0 ? -1.f:1.f;
            }
            hi=std::min(hi,(edge-p[i])/v[i]);
            if (hi<lo) return false;
        }
        if (lo<=0 || lo>=time) return false;
        time=lo; normal=n;
        return true;
    }
};

inline float panel_blow(float mass,float closing) {
    // Limit structural damage by the energy of the loose part.
    return std::clamp(closing*std::sqrt(std::max(.1f,mass)/650.f),0.f,14.f);
}

struct PanelMotion {
    float mass;
    glm::vec3 velocity, spin, clearance;
};

// Last attached pose in vehicle coordinates. Keep the hinge motion
// separate from chassis rotation so release only transfers each once.
struct PanelAttachment {
    glm::mat4 pose{1.f};
    glm::vec3 velocity{0}, spin{0};
    bool valid=false;

    void follow(const glm::mat4& next,glm::vec3 centre,float dt) {
        velocity=spin=glm::vec3(0);
        if (valid && dt>=.001f && dt<=.1f) {
            glm::quat delta=glm::normalize(glm::quat_cast(glm::mat3(next)*glm::transpose(glm::mat3(pose))));
            if (delta.w<0) delta=-delta;
            const glm::vec3 axis(delta.x,delta.y,delta.z);
            const float length=glm::length(axis);
            if (length>1e-6f) {
                // A mount can switch sides in one frame. Do not convert
                // this discontinuity into arbitrary launch energy.
                spin=axis*(std::min(6.f,2.f*std::atan2(length,delta.w)/dt)/length);
                velocity=glm::vec3((next-pose)*glm::vec4(centre,1))/dt;
                velocity*=std::min(1.f,4.f/std::max(.01f,glm::length(velocity)));
            }
        }
        pose=next;
        valid=true;
    }
};

inline glm::vec3 remaining_clearance(glm::vec3 clearance,glm::vec3 opening) {
    const float d2=glm::dot(clearance,clearance);
    if (d2<1e-8f) return glm::vec3(0);
    return clearance*(1.f-std::clamp(glm::dot(clearance,opening)/d2,0.f,1.f));
}

// Estimate mass from the main face of a hollow assembly. A curved panel's
// depth affects inertia, but the air inside its bounds contributes no mass.
inline float panel_mass(int piece,glm::vec3 h) {
    const float area=4.f*std::max({h.x*h.y,h.x*h.z,h.y*h.z});
    switch (piece) {
    case kDoorL: case kDoorR: return std::clamp(area*19.f,12.f,62.f);
    case kMirrorL: case kMirrorR: return std::clamp(area*11.f,.55f,4.f);
    case kGrille: return std::clamp(area*5.2f,.65f,3.8f);
    case kBumperF: case kBumperR: return std::clamp(area*12.f,4.f,42.f);
    case kBonnet: case kBoot: return std::clamp(area*8.f,5.f,48.f);
    default: return std::clamp(area*6.f,2.f,24.f);
    }
}

inline PanelMotion release_panel(int piece,glm::vec3 centre,glm::vec3 half,
        const glm::mat3& rotation,glm::vec3 com,glm::vec3 velocity,glm::vec3 omega,
        float closing,const std::vector<Mark>& marks) {
    const bool lid=piece==kBonnet || (piece==kBoot && half.y<half.z);
    const bool end=piece==kBumperF || piece==kBumperR || piece==kBoot || piece==kGrille;
    const auto normal=lid ? glm::vec3(0,1,0) : end ? glm::vec3(0,0,centre.z<0?-1:1)
        : glm::vec3(centre.x<0?-1:1,0,0);
    const float mass=panel_mass(piece,half);
    glm::vec3 arm(0),glance(0);
    float strength=0;
    for (const auto& hit:marks) {
        const auto r=glm::clamp(hit.p-centre,-half,half);
        const float reach=1.f-glm::smoothstep(0.f,std::max(.05f,hit.r),glm::distance(hit.p,centre+r));
        const float local=reach*glm::smoothstep(.01f,.22f,std::max(hit.dent,hit.shortening));
        if (local<=strength) continue;
        strength=local;
        arm=r;
        glance=hit.dir-normal*glm::dot(hit.dir,normal);
        glance/=std::max(1.f,glm::length(glance));
    }
    // Include the point velocity of a spinning chassis. The impulse
    // releases the panel away from the car, with a tangential component
    // from the strike. A soft latch failure has no artificial upward kick.
    const float speed=std::clamp(closing,0.f,50.f);
    const float kick=std::min(5.f,(.035f+.075f*strength)*speed*std::sqrt(14.f/mass));
    const auto dv=kick*(normal+.45f*glance);
    const auto h2=half*half;
    const auto inertia=glm::max(glm::vec3(.004f),(glm::vec3(h2.x+h2.y+h2.z)-h2)/3.f);
    auto tumble=glm::cross(arm,dv)/inertia;
    // Translational and rotational release share the same energy budget.
    const float spin2=glm::dot(tumble*inertia,tumble);
    const float scale=kick/std::sqrt(std::max(.0001f,glm::dot(dv,dv)+spin2));
    tumble*=scale;
    tumble*=std::min(1.f,18.f/std::max(.01f,glm::length(tumble)));
    return {mass,velocity+glm::cross(omega,rotation*(centre-com))+rotation*(dv*scale),
            omega+rotation*tumble,rotation*normal*(lid?.10f:.15f)};
}
}
