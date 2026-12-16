#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace vibe::blood_particles {

// Same volume convention as the floor solver. A sprite represents a parcel
// of droplets. Its visual size is larger than the equivalent liquid radius.
inline float volume(float size, unsigned ml) {
    return ml ? float(ml)*1.e-6f : .25f*size*size*size;
}

// A bounded, weakly compressible particle model for the dense part of a
// spray. Density uses the normalised 3D poly6 kernel. Pairwise pressure,
// cohesion and viscous impulses are symmetric, even for unequal volumes.
// Separated parcels continue ballistically in the existing collision pass.
class Spray {
    static constexpr int capacity=256;
    static constexpr float h=.034f, h2=h*h;
    static constexpr float kernel=315.f/(64.f*3.14159265f*h*h*h);
    struct Parcel {
        glm::vec3 p, velocity, delta;
        glm::vec3* out;
        float volume, density;
    };
    std::array<Parcel,capacity> particles;
    int count=0;
public:
    bool full() const { return count==capacity; }
    void add(glm::vec3 p,glm::vec3& velocity,float m3) {
        if (full() || !(m3>0.f) || !std::isfinite(m3)) return;
        particles[count++]={p,velocity,glm::vec3(0.f),&velocity,m3,m3*kernel};
    }
    void solve(float dt) {
        if (count<2 || !(dt>0.f)) return;
        for (int i=0;i<count;++i) {
            auto& a=particles[i];
            for (int j=0;j<i;++j) {
                auto& b=particles[j];
                const glm::vec3 d=a.p-b.p;
                const float r2=glm::dot(d,d);
                if (r2>=h2) continue;
                const float q=1.f-r2/h2;
                const float w=kernel*q*q*q;
                a.density+=b.volume*w;
                b.density+=a.volume*w;
            }
        }
        // Limit the integration interval on hitches. The simultaneous
        // velocity update makes the result independent of pair ordering.
        const float step=std::min(dt,1.f/30.f);
        for (int i=0;i<count;++i) {
            auto& a=particles[i];
            for (int j=0;j<i;++j) {
                auto& b=particles[j];
                const glm::vec3 d=a.p-b.p;
                const float r2=glm::dot(d,d);
                if (r2>=h2) continue;
                const float r=std::sqrt(r2), q=1.f-r/h;
                const float density=std::max(a.density,b.density);
                const float weight=kernel*q*q/std::max(.1f,density);
                const float pressure=std::clamp(density-1.f,0.f,2.f)*65.f;
                const float cohesion=6.f*(1.f-q);
                const glm::vec3 exchange=step*weight*((pressure-cohesion)*d/std::max(r,.0001f)
                                            + 15.f*(b.velocity-a.velocity));
                a.delta+=b.volume*exchange;
                b.delta-=a.volume*exchange;
            }
        }
        for (int i=0;i<count;++i) *particles[i].out+=particles[i].delta;
    }
};

// Exact integration of linear drag with constant gravity over one frame.
// Return displacement for a swept collision test.
inline glm::vec3 advance(glm::vec3& velocity,float size,bool mist,float dt) {
    const float drag=mist ? 5.f : std::min(.004f/std::max(size,.002f),3.f);
    const float x=drag*dt;
    const float a=-std::expm1(-x)/drag;
    const float b=x<.01f ? dt*dt*(.5f-x/6.f+x*x/24.f) : (dt-a)/drag;
    const glm::vec3 g(0.f,mist ? -2.f : -9.8f,0.f);
    const auto step=velocity*a+g*b;
    velocity+=(g-velocity*drag)*a;
    return step;
}
} // namespace vibe::blood_particles
