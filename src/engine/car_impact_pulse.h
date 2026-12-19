#pragma once

#include <algorithm>
#include <glm/glm.hpp>

namespace vibe::cage_car {

// A pair can stay in contact for seconds. Integrate the impulse of a
// blow on the physics clock, excluding the sustained force of a push.
struct ImpactPulse {
    struct Result {
        float closing=0,delta_v=0;
        bool bang=false,debris=false,caution=false,severe=false;
    };

    void advance(float dt) {
        if (!loaded) return;
        gap+=dt;
        if (gap>.10f) *this={};
    }

    Result load(float closing,glm::vec3 impulse,float mass_a,float mass_b) {
        const float inv_a=1.f/std::max(mass_a,1.f),inv_b=1.f/std::max(mass_b,1.f);
        // A second strike can follow a quiet rub without the panels
        // separating. Require a fresh approach after the load subsides.
        if (quiet>=.05f && closing>1.f && closing>previous+.6f) *this={};
        const float kick=glm::length(impulse)*(inv_a+inv_b);
        quiet=kick<.08f && closing<.65f ? quiet+gap:0.f;
        previous=closing;
        age+=gap;
        gap=0;
        loaded=true;
        if (age<=.18f) {
            transfer+=impulse;
            peak=std::max(peak,closing);
        }
        const float magnitude=glm::length(transfer);
        const float relative=magnitude*(inv_a+inv_b);
        Result hit;
        hit.closing=peak;
        hit.delta_v=magnitude*std::max(inv_a,inv_b);
        // A fast-moving corner may only brush the other car. Require
        // actual momentum exchange before playing a crash or shedding debris.
        if (!bang && peak>1.f && relative>.50f) hit.bang=bang=true;
        if (!debris && peak>4.f && relative>2.f) hit.debris=debris=true;
        if (!caution && hit.delta_v>5.f) hit.caution=caution=true;
        if (!severe && hit.delta_v>11.f) hit.severe=severe=true;
        return hit;
    }
private:
    glm::vec3 transfer{};
    float age=0,gap=0,quiet=0,previous=0,peak=0;
    bool loaded=false,bang=false,debris=false,caution=false,severe=false;
};
} // namespace vibe::cage_car
