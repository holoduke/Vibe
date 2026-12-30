#pragma once
#include "engine/volcano.h"
#include "../../shaders/bruna_activity.glsl"
#include <glm/vec4.hpp>
#include <glm/geometric.hpp>
#include <array>
#include <cmath>

namespace vibe::volcano::activity {
// The low point is west of the centre of the wider caldera.
inline glm::vec3 source() {
    static const glm::vec3 p{x-56.f, sample(x-56.f,z-28.f).height+.4f, z-28.f};
    return p;
}

inline constexpr int fragments = 64;
struct Fragment {
    glm::vec3 velocity;
    float delay, radius;
    glm::vec3 offset(float age) const {
        return age*velocity-glm::vec3(0,4.905f*age*age,0);
    }
};
inline Fragment fragment(const BrunaBurst& b, int i) {
    const float k = float(i)+.37f*b.number;
    const float a = 2.4f*k, spread = 2.1f+8.5f*glm::fract(.75488f*k);
    const float speed = 26.f+23.f*b.pressure*glm::fract(.618034f*k);
    return {{spread*std::sin(a),speed,spread*std::cos(a)},
            .026f*i,.12f+.31f*glm::fract(.41421f*k)};
}

struct Spatter {
    glm::vec3 position,velocity;
    float age,flight,radius;
};
// Ballistic fragments in metres relative to the lake surface. Seed from
// the eruption and birth time so launch points stay fixed during flight.
inline Spatter spatter(float seconds,int index) {
    const auto burst=brunaBurst(seconds);
    const auto f=fragment(burst,index);
    const float age=burst.age-f.delay;
    const float birth=seconds-age;
    const glm::vec3 launch(-1.9f*std::sin(.47f*birth),0.f,-1.5f*std::sin(.62f*birth));
    const auto dir=glm::normalize(glm::vec3(f.velocity.x,0.f,f.velocity.z));
    const glm::vec3 gravity(0,-9.81f,0);
    return {launch+dir*1.25f+f.offset(age),f.velocity+gravity*age,
            age,2.f*f.velocity.y/9.81f,f.radius};
}

// The plume entrains the wind gradually above the shelter of the crater.
// Integrate a steady wind over the rise instead of multiplying the whole
// column by the instantaneous gust on the flags.
inline glm::vec3 plume_offset(float u, const glm::vec4& wind) {
    const float drift = 42.f*glm::clamp(wind.z,0.f,22.f)*u*u;
    return {wind.x*drift,610.f*u*(.68f+.32f*u),wind.y*drift};
}

// The ash column's puffs at this moment (fx.cpp draws them; compose.frag asks what they hide of the far haze).
struct Puff { glm::vec3 p; float r, u, seed, dens, fade; };
constexpr int kPuffs = 17;
// i + .5: the one between two, that fills the foot of the column (2026-12-30: it hung in the air 45 m over the lava).
inline Puff puff(float i, float seconds, const glm::vec4& wind) {
    const float phase = seconds/72.f+i/float(kPuffs);
    const float u = glm::fract(phase);
    const float seed = 12.3f*i+4.1f*std::fmod(std::floor(phase),50.f);
    // Dense plugs keep their identity as the plume rises.
    const float ash = brunaBurst(seconds-72.f*u).pulse;
    return { source()+plume_offset(u,wind)+glm::vec3(19.f*u*std::sin(seed),0,17.f*u*std::cos(seed)),
             (12.f+126.f*u)*(.97f+.11f*std::sin(seed)+.12f*ash), u, seed, (.76f+.62f*ash)*(1.f-.61f*u),
             glm::smoothstep(0.f,.014f,u)*(.26f+.74f*glm::smoothstep(.012f,.105f,u))*(1.f-glm::smoothstep(.62f,1.f,u)) };      // (thin over the lava, whose light comes through)
}

// Steam at the sulphur beds and the uphill bank of selected bends. The
// survey distance includes the parking apron and neighbouring switchbacks.
struct Fumarole {
    glm::vec3 base;
    float scale;
};
struct Springs {
    std::array<Fumarole,8> vents{};
    int count=0;
};
inline const Springs& springs() {
    static const Springs sites=[] {
        Springs result;
        const auto place=[&](glm::vec3 p,float scale) {
            const auto s=sample(p.x,p.z);
            if (s.weight<.95f || s.road<16.f) return;
            result.vents[result.count++]={{p.x,s.height,p.z},scale};
        };
        const auto origin=source();
        place(origin+glm::vec3(-36,0,18),.86f);
        place(origin+glm::vec3(34,0,-21),1.1f);
        place(origin+glm::vec3(21,0,36),.71f);
        const auto& road=route();
        for (size_t back:{9,36,82,154,224}) {
            if (road.size()<back+2) continue;
            const size_t i=road.size()-1-back;
            const auto delta=road[i+1]-road[i-1];
            glm::vec3 side(-delta.z,0,delta.x);
            if (glm::dot(side,side)<1.f) continue;
            if (glm::dot(side,glm::vec3(x,0,z)-road[i])<0.f) side=-side;
            place(road[i]+18.f*glm::normalize(side),.82f+.06f*float(back%7));
        }
        return result;
    }();
    return sites;
}

inline glm::vec3 steam_drift(float u,const glm::vec4& wind) {
    // Even in a storm the column rises above the bank before bending.
    return glm::vec3(wind.x,0.f,wind.y)*(glm::clamp(.65f*wind.z,0.f,6.f)*u*u);
}

inline constexpr float sound_range = 1400.f;
inline float sound_pulse(float time, float distance) {
    return brunaBurst(time-distance/343.f).pulse;
}
} // namespace vibe::volcano::activity
