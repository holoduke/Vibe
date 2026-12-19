#pragma once
#include "engine/car_damage.h"
#include <algorithm>
#include <glm/geometric.hpp>

namespace vibe::car_damage {

// Use the most serious fault for both the driver's readout and the
// repair estimate. Tyre wear and punctures have a separate service.
struct WheelFault {
    float severity=0;
    const char* part="";
};
inline WheelFault wheel_fault(const State& s,int w) {
    const auto& h=s.history[w];
    if (s.lost & (1u<<(kWheelBit+w))) return {1,"OFF"};
    if (h.failures & WheelHistory::hose) return {1,"HOSE"};
    if (h.failures & WheelHistory::shaft) return {1,"SHAFT"};
    WheelFault fault;
    auto consider=[&](float loss,const char* part) {
        if (loss>fault.severity) fault={std::min(1.f,loss),part};
    };
    consider(std::max({h.lower,h.upper,s.arm_peak[w]}),"ARM");
    consider(h.rod,"ROD");
    consider(h.strut,"STRUT");
    consider(glm::length(s.hub_bend[w]),"HUB");
    consider(1.f-s.wheel_hp[w]/kWheelHp,"WHEEL");
    return fault;
}

inline float driving_damage(const State& s) {
    float worst=0;
    for (int w=0;w<4;++w) {
        const auto& h=s.history[w];
        const bool punctured=(s.flat&(1u<<w)) || (h.failures&WheelHistory::burst);
        worst=std::max({worst,wheel_fault(s,w).severity,1.f-s.axle_grip(w),
                        punctured ? .85f:0.f});
    }
    return worst;
}

// Rebuilding the suspension restores the links, hoses and shafts.
// The discs stay hot. A repair without new tyres keeps every tread
// sector and any puncture, including one caused by the tyre itself.
inline WheelHistory repaired_wheel(const WheelHistory& old,bool new_tyre,float psi) {
    WheelHistory h=old;
    h.lower=h.upper=h.rod=h.strut=h.track_shift=0;
    h.fluid=1.f;
    h.failures&=WheelHistory::burst;
    if (new_tyre) h.replace_tyre(psi/30.f);
    return h;
}
} // namespace vibe::car_damage
