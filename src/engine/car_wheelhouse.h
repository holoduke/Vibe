#pragma once
#include "engine/car_corner.h"
#include <array>
#include <span>

namespace vibe::cage_car {
// Material points on the front and back edges of one wheel opening.
// Each lip lies between two pillars, at the height of the hub. Work on
// their relative separation so a whole bay can translate or rotate.
struct Wheelhouse {
    struct Weight { int index; float value; };
    std::array<Weight,8> weights{};
    int count=0;
    float width=0,radius=0;

    glm::vec3 span(std::span<const glm::vec3> x) const {
        glm::vec3 delta(0);
        for (int i=0;i<count;++i) delta+=x[weights[i].index]*weights[i].value;
        return delta;
    }

    void bind(std::span<const glm::vec3> rest,int stations,glm::vec3 hub,float r) {
        *this={};
        if (stations<2 || rest.size()<4*size_t(stations) || r<.1f) return;
        auto add=[&](int index,float value) {
            for (int i=0;i<count;++i) if (weights[i].index==index) {
                weights[i].value+=value;
                return;
            }
            weights[count++]={index,value};
        };
        for (float end:{-1.f,1.f}) {
            const auto p=pickup(rest.data(),stations,hub+glm::vec3(0,0,1.15f*r*end));
            const float bottom=glm::mix(rest[p.a].y,rest[p.b].y,p.t);
            const float top=glm::mix(rest[p.a+2].y,rest[p.b+2].y,p.t);
            const float above=std::clamp((hub.y-bottom)/std::max(.01f,top-bottom),0.f,1.f);
            add(p.a,end*(1.f-p.t)*(1.f-above));
            add(p.b,end*p.t*(1.f-above));
            add(p.a+2,end*(1.f-p.t)*above);
            add(p.b+2,end*p.t*above);
        }
        width=glm::length(span(rest));
        if (width>=1.5f*r) radius=r;
    }

    float closure(std::span<const glm::vec3> x) const {
        return radius>0 ? std::max(0.f,width-glm::length(span(x)))/radius:0.f;
    }

    // Load the air and rubber first, then the rim. Distribute the
    // reaction over the two lips with the same weights that measured
    // their approach. Equal and opposite, along the line between them,
    // so this internal contact cannot translate or spin the whole car.
    // Only resist new compression. Never push a parked dent back out.
    float solve(std::span<const glm::vec3> before,std::span<glm::vec3> x,
                std::span<const float> inverse,float alpha,const WheelHistory& tyre) const {
        if (radius<=0) return 0;
        const auto d=span(x);
        const float sq=glm::dot(d,d);
        const float gap=width-.28f*radius;
        if (sq>=gap*gap || sq<1.e-10f) return 0;
        const float length=std::sqrt(sq);
        const float fold=std::max(tyre.lower,tyre.upper);
        const float limit=gap-radius*(.45f*tyre.deflation()+.28f*fold);
        const float crush=std::min(limit,glm::length(span(before)))-length;
        if (crush<=0) return 0;
        const float rim=glm::smoothstep(.15f,.48f,(limit-length)/radius);
        // The rim bears more load than the tyre. As an arm folds
        // away the wheel can turn out of the narrowing opening.
        float inv=alpha*(glm::mix(2.4f,.55f,rim)+fold*fold);
        for (int i=0;i<count;++i) {
            const auto [id,w]=weights[i];
            inv+=w*w*inverse[id];
        }
        if (inv<=0) return 0;
        const auto shift=d*(crush/(length*inv));
        for (int i=0;i<count;++i) {
            const auto [id,w]=weights[i];
            x[id]+=shift*(w*inverse[id]);
        }
        return crush;
    }

    // The crumple zone drives the wheel towards the cabin. A later
    // squeeze can increase a bend but cannot reverse an earlier hit.
    static void trap(Corner& hub,float closing,bool front) {
        const float severity=glm::smoothstep(.44f,1.52f,closing);
        if (severity<=hub.severity) return;
        const glm::vec3 push(0,0,front ? 1.f:-1.f);
        auto bend=hub.bend;
        if (glm::dot(bend,push)>=0) bend+=push*(severity-hub.severity);
        hub.restore(glm::normalize(bend)*severity);
    }
};
}
