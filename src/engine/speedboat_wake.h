#pragma once
#include "engine/speedboat.h"
#include "engine/water_solver_cpu.h"

namespace vibe::speedboat {

// Keep the distant ripple fallback for boats outside the solver window.
bool has_local_wake(glm::vec2 stern);

// Use the very same interpolated transform as boat_parts, even when tied
// up or the solver is asleep. The first three w's bound the water search.
inline void add_drawn_hull(glm::vec4 (&frames)[3*kHulls], const mat4& drawn, vec3 eye) {
    const int n=int(frames[0].w);
    const float d=glm::distance(eye,vec3(drawn[3]));
    if (n>=kHulls || d>kDrawn) return;
    frames[3*n]=glm::vec4(vec3(drawn[3]),0.f);
    frames[3*n+1]=drawn[0];
    frames[3*n+2]=drawn[1];
    frames[0].w=float(n+1);
    frames[1].w=n ? std::min(frames[1].w,d-4.f) : d-4.f;
    frames[2].w=n ? std::max(frames[2].w,d+4.f) : d+4.f;
}

// One moving pressure source and two steered jets per hull. Same layout
// as BoatSource in water_solver.comp. All speeds are metres per second.
struct WakeSource {
    glm::vec4 hull;     // world xz, forward xz
    glm::vec4 motion;   // world velocity xz, wetted hull fraction, full thrust per motor / water density
    glm::vec4 shape;    // half length, half beam, projected aft shaft axis xz
    glm::vec4 props[2]; // hub offset from hull in world xz, signed loaded drive, immersed disc fraction
};
static_assert(sizeof(WakeSource)==80 && kHulls==5);

inline bool wake_source(const Boat& b, WakeSource& out) {
    if (!b.id || b.moored) return false;
    const glm::vec2 v(b.v.x,b.v.z);
    const float wet=std::clamp(b.wet*1.6f,0.f,1.f);
    const float left=b.thrust(0), right=b.thrust(1);
    if ((wet<.02f || glm::dot(v,v)<.16f) && std::max(std::abs(left),std::abs(right))<.001f) return false;
    const auto f=b.ahead();
    const glm::vec2 forward(f.x,f.z);
    if (glm::dot(forward,forward)<.01f) return false;
    out.hull=glm::vec4(b.body[3].x,b.body[3].z,glm::normalize(forward));
    const vec3 axis=b.shaft_axis();
    out.motion=glm::vec4(v,wet,.5f*kMass*kPush/1000.f);
    out.shape=glm::vec4(.5f*kLength,.5f*kBeam,axis.x,axis.z);
    for (int j=0;j<2;++j) {
        const vec3 offset=b.prop_centre(j)-vec3(b.body[3]);
        out.props[j]=glm::vec4(offset.x,offset.z,j ? right : left,b.immersion[j]);
    }
    return true;
}

// The cargo ship (levels/city/code/cargo_ship.cpp): `vel` over the ground, `ahead` where the bow is. The half length tells the shader what it is.
inline WakeSource ship_source(glm::vec2 at, glm::vec2 vel, glm::vec2 ahead, float half_length, float half_beam) {
    WakeSource s{};
    s.hull=glm::vec4(at,ahead); s.motion=glm::vec4(vel,1.f,0.f); s.shape=glm::vec4(half_length,half_beam,0.f,0.f);
    return s;
}

// Deep water normally sleeps. Activate 16x16 workgroups along the recent
// world-space track, allowing the pressure waves to spread after a turn.
// The mask only selects cells. Height, current and foam stay in the solver.
struct WakeArea {
    static constexpr int n=sw::kN/16;
    static constexpr float tile=sw::kCell*16.f;
    static_assert(n==32);
    static constexpr float kLast=7.f;      // seconds of track (2026-12-23: it was 4 - the trail ended 50 m behind a boat at speed)
    static constexpr int kSamples=40;
    static constexpr int kShip=7;          // (points along the cargo ship, each with its own track)
    struct Sample { glm::vec2 p{}; float age=kLast+1.f; };
    struct Trail { Sample samples[kSamples]; int head=0; } trails[kCount + kShip];
    std::array<glm::vec4,n*n/4> mask{};
    bool active=false;

    WakeArea() { mask.fill(glm::vec4(0.f)); }

    void begin(float dt) {
        if (active) mask.fill(glm::vec4(0.f));
        active=false;
        for (auto& trail:trails) for (auto& s:trail.samples) s.age+=dt;
    }
    void mark(int index,glm::vec2 pos) {
        auto& t=trails[index];
        if (t.samples[t.head].age>=.2f) t.head=(t.head+1)%kSamples;
        auto& s=t.samples[t.head];
        if (s.age>=.2f) s={pos,0.f};
    }
    void cover(glm::vec2 org) {
        for (const auto& t:trails) for (const auto& s:t.samples) {
            if (s.age>=kLast) continue;
            const float radius=11.f+std::min(s.age*6.5f,24.f);
            const auto p=(s.p-org)/tile-glm::vec2(.5f);
            const float r=radius/tile;
            if (p.x < -r || p.y < -r || p.x>=n+r || p.y>=n+r) continue;
            const float life=std::min(1.f,(kLast-s.age)*2.f);
            const auto lo=glm::max(glm::ivec2(p-r),glm::ivec2(0));
            const auto hi=glm::min(glm::ivec2(p+r),glm::ivec2(n-1));
            for (int y=lo.y;y<=hi.y;++y) for (int x=lo.x;x<=hi.x;++x) {
                const auto d=glm::vec2(x,y)-p;
                const float weight=std::clamp((r*r-glm::dot(d,d))/(3.f*r),0.f,1.f)*life;
                if (weight<=0.f) continue;
                auto& cell=mask[(y*n+x)/4][x%4];
                cell=std::max(cell,weight);
                active=true;
            }
        }
    }
};

} // namespace vibe::speedboat
