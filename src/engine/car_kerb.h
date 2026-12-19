#pragma once

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace vibe::cage_car {
// A discontinuity in the road under a rolling tyre. Keep the low plane
// for the ordinary suspension and the lateral trip solver. Within the
// physics tick, follow the tyre's circle around the upper edge.
struct Kerb {
    glm::vec3 edge{0},toward{0};
    float height=0;
    struct Patch {
        float lift=0,slope=0,reach=0;
    };

    Patch at(glm::vec3 foot,float radius) const {
        if (height<=0 || radius<=0) return {};
        const float gap=glm::dot(edge-foot,toward);
        if (gap<=0) return {height,0,0};
        if (gap>=radius) return {};
        const float leg=std::sqrt(radius*radius-gap*gap);
        const float lift=height+leg-radius;
        if (lift<=0) return {};
        // The slope is the change in suspension compression per metre
        // of travel and also the leverage opposing the climb.
        return {lift,gap/std::max(.35f*radius,leg),gap};
    }

    // Integrate the climb through the substep. The same change of
    // height then loads the spring and resists forward travel, even
    // when the first contact falls between two force evaluations.
    Patch roll(glm::vec3 foot,float radius,float advance) const {
        if (height<=0) return {};
        const auto a=at(foot,radius);
        if (std::abs(advance)<.00025f) return a;
        const auto b=at(foot+toward*advance,radius);
        const float slope=std::clamp((b.lift-a.lift)/advance,0.f,2.85f);
        return {.5f*(a.lift+b.lift),slope,radius*slope/std::sqrt(1.f+slope*slope)};
    }

    // The tread can wrap over a low obstacle. A tall, sharp lip
    // squeezes the sidewall against the rim, especially at low pressure.
    float pinch(float radius,float pressure,float closing) const {
        if (height<=0 || closing<=6.f) return 0;
        const float depth=height/std::max(.1f,radius);
        const float support=std::clamp(pressure,.55f,1.15f);
        return .50f*glm::smoothstep(.22f*support,.51f*support,depth)*
               glm::smoothstep(6.f,22.f,closing);
    }

    // One extra ground query on a flat road. Subdivide only a candidate
    // ledge. The last two samples distinguish a step from a ramp or crown.
    template<class Ray>
    static Kerb find(glm::vec3 ground,glm::vec3 normal,glm::vec3 direction,
                     float radius,float travel,Ray&& ray) {
        const float probe=radius+.08f;
        auto sample=[&](float x,float& y) {
            float t=0;
            glm::vec3 n(0);
            if (!ray(ground+direction*x+normal*probe,-normal,probe+.04f,t,n) ||
                glm::dot(n,normal)<.86f) return false;
            y=probe-t;
            return true;
        };
        float lo=0,hi=.95f*radius+travel,ylo=0,yhi=0;
        if (!sample(hi,yhi) || yhi<.024f || yhi>.80f*radius) return {};
        const float mid=.5f*yhi;
        for (int i=0;i<7;++i) {
            const float x=.5f*(lo+hi);
            float y=0;
            if (!sample(x,y)) return {};
            if (y>mid) { hi=x; yhi=y; }
            else { lo=x; ylo=y; }
        }
        if (yhi-ylo<.020f || yhi>.80f*radius || std::abs(ylo)>.02f) return {};
        return {ground+direction*hi,direction,yhi};
    }
};
}
