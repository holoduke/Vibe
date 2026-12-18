#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/vec3.hpp>

namespace vibe::npc::gallery {
constexpr uint8_t style = 21;
constexpr bool open(float hour) { return hour >= 9.f && hour < 18.f; }

// Package coordinates. Include the gap between the benches and the walls,
// but leave the booths, clubhouse and aircraft overhead clear.
inline bool downrange(glm::vec3 p) {
    return p.x>=-26.3f && p.x<=2.3f && p.z>=1.9f && p.z<=106.5f && p.y>=-2.f && p.y<=6.f;
}
inline bool at_bays(glm::vec3 p) {
    return p.x>=-26.f && p.x<=2.f && std::abs(p.z-1.f)<.8f && std::abs(p.y)<.8f;
}

struct Beat { bool raised; uint32_t sequence; float lift; float glance; float rest; };
inline float ease(double x) {
    const double u=std::clamp(x,0.,1.);
    return float(u*u*(3.-2.*u));
}

// Each visitor fires two, three and four shots in a different order. Even
// the slowest four-shot set ends before the shared quiet part of the minute.
constexpr double set_seconds=60.;
inline Beat beat(double seconds, uint32_t id) {
    const auto set=uint32_t(seconds/set_seconds);
    const auto count=[id](uint32_t n) { return 2u+(id%3+n)%3; };
    uint32_t shots=(set/3)*9;
    for (uint32_t i=0;i<set%3;++i) shots+=count(i);
    const double local=seconds-set*set_seconds;
    const double delay=1.73*(id%3)+.19*((id/3+set)%5);
    const double period=6.2+.47*((id+set)%5);
    const double t=local-delay;
    const uint32_t n=count(set);
    const double phase=std::fmod(std::max(t,0.),period);
    float lift=0.f;
    if (t>=0.) {
        shots+=std::min(n,uint32_t((t+period-3.35)/period));
        if (t<n*period) lift=ease((phase-.85)/1.15)*ease((5.38-phase)/1.05);
    }
    const float rest=ease((t-(n-1)*period-5.38)/1.4)*ease((set_seconds-local)/1.8);
    return {lift>.015f,shots,lift,float(std::sin(seconds*1.03+id%7))*(1.f-lift),rest};
}

// Audio and the animator sample one clock. Hold it through a ceasefire so
// neither the shot counter nor the sound can catch up on missed rounds.
struct Session {
    double previous=0., time=0.;
    float hold=0.f, ready=1.f;

    void step(float dt, bool active, bool obstructed) {
        if (!active) { *this={}; return; }
        previous=time;
        if (obstructed) hold=5.f;
        if (!(dt>0.f && dt<.25f)) return;
        if (hold>0.f) {
            if (!obstructed) hold=std::max(0.f,hold-dt);
            ready=std::max(0.f,ready-dt*1.6f);
            return;
        }
        // Only start shouldering the rifle once the field has stayed clear.
        if (ready<1.f) {
            ready=std::min(1.f,ready+dt/1.25f);
            return;
        }
        time+=dt;
    }

    bool fired(uint32_t id) const {
        return time>previous && beat(previous,id).sequence!=beat(time,id).sequence;
    }
    Beat pose(uint32_t id) const {
        Beat b=beat(time,id);
        const float k=ease(ready);
        b.lift*=k;
        b.raised=b.lift>.015f;
        b.rest=1.f-(1.f-b.rest)*k;
        return b;
    }
};
} // namespace vibe::npc::gallery
