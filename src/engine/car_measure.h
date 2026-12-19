#pragma once
#include "engine/car_structure.h"
#include "engine/wheel_history.h"
#include <array>
#include <span>

namespace vibe::car_measure {
// Compare lengths between material points. Translation, yaw and roll
// cannot register as crush. The cabin reading includes the longitudinal
// rails, the width at each station and the heights of both pillars.
struct Crush {
    float front=0,cabin=0,rear=0;
};
inline Crush measure(std::span<const glm::vec3> rest,std::span<const glm::vec3> x,
                     const car_structure::Layout& layout) {
    if (rest.size()!=32 || x.size()!=32) return {};
    const int first=4*std::clamp(int(layout.bulkhead*7+.5f),1,5);
    const int last=4*std::clamp(int(layout.back*7+.5f),first/4+1,6);
    Crush m;
    auto shorter=[&](float& length,int i,int j) {
        length=std::max(length,glm::distance(rest[i],rest[j])-glm::distance(x[i],x[j]));
    };
    for (int rail=0;rail<4;++rail) {
        shorter(m.front,rail,first+rail);
        shorter(m.cabin,first+rail,last+rail);
        shorter(m.rear,last+rail,28+rail);
    }
    for (int row=first;row<=last;row+=4) {
        shorter(m.cabin,row,row+1); shorter(m.cabin,row+2,row+3);
        shorter(m.cabin,row,row+2); shorter(m.cabin,row+1,row+3);
    }
    return m;
}

// Store the axle heading, independent of wheel spin and body rotation.
// Use the damage present at this sample. A wheel lost later in the
// crash must still appear in the earlier frames.
struct Hub {
    glm::vec2 centre{0};
    float angle=0,travel=0,psi=30,bend=0;
    enum Fault { None,Flat,Joint,Rack,Strut,Brake,Shaft,Bent,Missing } fault=None;
    bool contact=false;
    void read(const glm::mat4& body,const glm::mat4& wheel,float compression,bool down,
              const WheelHistory& history,float damage,bool puncture,bool lost) {
        const auto inverse=glm::transpose(glm::mat3(body));
        const auto local=inverse*glm::vec3(wheel[3]-body[3]);
        const auto axle=inverse*glm::vec3(wheel[0]);
        centre={local.z,local.x};
        angle=std::atan2(-axle.z,axle.x);
        travel=compression;
        psi=history.pressure*30.f;
        bend=std::clamp(damage,0.f,1.f);
        contact=down && !lost;
        fault=lost ? Missing :
            (puncture || (history.failures&WheelHistory::burst)) ? Flat :
            std::max(history.lower,history.upper)>=.98f ? Joint :
            (history.failures&WheelHistory::hose) ? Brake :
            (history.failures&WheelHistory::shaft) ? Shaft :
            history.rod>=.95f ? Rack : history.strut>.25f ? Strut :
            bend>.05f ? Bent : None;
    }
};

// Keep the two lower rails, four hubs and three gauges for paused replay.
// The nodes come from the physics tick, which can run ahead of mesh uploads.
struct Snapshot {
    std::array<glm::vec2,16> floor{};
    std::array<Hub,4> hubs{};
    Crush crush;
    bool available=false;
    void read(std::span<const glm::vec3> rest,std::span<const glm::vec3> x,
              const car_structure::Layout& layout,const glm::mat4& body) {
        available=rest.size()==32 && x.size()==32;
        if (!available) return;
        crush=measure(rest,x,layout);
        const auto inverse=glm::transpose(glm::mat3(body));
        for (int j=0;j<16;++j) {
            const auto v=inverse*(x[4*(j/2)+j%2]-glm::vec3(body[3]));
            floor[j]={v.z,v.x};
        }
    }
};
}
