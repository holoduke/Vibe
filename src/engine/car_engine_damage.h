#pragma once
#include "engine/car_engine.h"
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace vibe::car_engine {

constexpr float block_width_fraction=1.f/3.f;
constexpr float block_height=.70f;

// Sump and bellhousing centres measured inboard of the driven engine end.
// The mesh, spill and damage test use the same local coordinates.
struct FloorUnits { float sump, transmission; };
inline FloorUnits floor_units(float front, float rear, bool aft) {
    const float axle=aft ? rear:front, sign=aft ? -1.f:1.f;
    const float bay=std::min(.34f*(rear-front),.95f);
    return {axle+sign*.25f*bay,axle+sign*.80f*bay};
}

// Only called for a confirmed floor blow, after the landing allowance
// and the shared impact history. A broad landing loads the rails and
// spreads the force. A concentrated strike can reach the units between
// them. Use peak intrusion so repeated samples cannot pump up the loss.
inline void strike_floor(RunningGear& gear,FloorUnits units,glm::vec3 p,
                         float speed,float half_width,float half_length,float toughness) {
    const float spread=std::max(half_width,half_length);
    const float depth=crush_of(speed,toughness)*(1.f-smooth(.11f,.48f,spread));
    if (depth<=.075f) return;
    const float side=std::max(0.f,std::abs(p.x)-half_width);
    const auto intrusion=[&](float z,float radius) {
        const float dz=std::max(0.f,std::abs(p.z-z)-half_length)/.31f;
        const float dx=side/radius;
        return depth*(1.f-smooth(.32f,1.f,dx*dx+dz*dz));
    };
    gear.oil_leak=std::max(gear.oil_leak,smooth(.075f,.235f,intrusion(units.sump,.28f)));
    gear.gearbox=std::max(gear.gearbox,smooth(.125f,.36f,intrusion(units.transmission,.22f)));
}

// Project the contact patch towards the power unit over the actual
// crush stroke. A hit outside the block may rupture a radiator hose
// without igniting the engine. Body coordinates have the nose at -Z.
inline bool reaches_block(const std::vector<glm::vec3>& rest,bool aft,glm::vec3 point,
                          glm::vec3 inward,float stroke,float half_width) {
    if (rest.size()<16 || rest.size()%4 || std::abs(inward.z)<1e-4f) return false;
    const size_t mount=aft ? rest.size()-8:4;
    const auto& left=rest[mount];
    const auto& right=rest[mount+1];
    const float travel=std::clamp((left.z-point.z)/inward.z,0.f,stroke);
    const auto at=point+travel*inward;
    const float half=.5f*(right.x-left.x)*block_width_fraction;
    return std::abs(at.x-.5f*(left.x+right.x))<=half+half_width && at.y<=left.y+block_height;
}

struct ShellDamage {
    float bay=0, shell=0, exhaust=0;
};

// Each section has two lower rails followed by two upper corners. Sample
// the most compressed edge of a centred component between the two rails.
// A full-width hit transfers the same depth at both edges.
inline float across_rails(float left,float right,float width_fraction) {
    return std::max(0.f,.5f*(left+right+width_fraction*std::abs(left-right)));
}

// The first two lower rails and their supports two sections back.
inline glm::vec2 radiator_crush(const std::vector<glm::vec3>& rest,const std::vector<glm::vec3>& pos) {
    auto depth=[&](size_t i) { return (pos[i].z-rest[i].z)-(pos[i+8].z-rest[i+8].z); };
    return {depth(0),depth(1)};
}

// Keep the leak inside the core. Bias the outlet toward the more crushed
// rail and let the outlet move with the bent crossmember as it folds.
inline glm::vec3 radiator_outlet(const std::vector<glm::vec3>& rest,const std::vector<glm::vec3>& pos,
                                 glm::vec3 fallback) {
    if (pos.size()!=rest.size() || pos.size()<10) return fallback;
    const auto d=radiator_crush(rest,pos);
    const float t=.5f+.3f*std::clamp((d.y-d.x)/.25f,-1.f,1.f);
    return pos[0]+t*(pos[1]-pos[0]);
}

// Use the same body-local cage for driven cars, remote cars and repairs.
// Mechanical failures accumulate independently of the block's health.
inline ShellDamage assess(const std::vector<glm::vec3>& rest,const std::vector<glm::vec3>& pos,
                          bool aft,RunningGear& gear) {
    ShellDamage damage;
    if (rest.size()!=pos.size() || rest.size()<16 || rest.size()%4) return damage;
    const size_t last=rest.size()-4;
    auto move=[&](size_t i) { return pos[i]-rest[i]; };
    auto cross=[&](size_t i) { return .5f*(move(i)+move(i+1)); };
    const size_t mid=(last/8)*4;
    const auto centre=.5f*(cross(mid)+cross(last-mid));
    const float tail=rest.back().z-.22f*(rest.back().z-rest.front().z);
    for (size_t i=0;i<rest.size();++i) {
        const float d=glm::length(move(i)-centre);
        damage.shell=std::max(damage.shell,d);
        if (rest[i].z>tail && rest[i].y<1.f) damage.exhaust=std::max(damage.exhaust,d);
    }

    // The block occupies roughly the central third. Measure the end and
    // the engine mounts against the next inboard section. A loose bumper
    // can pull away even as the mount is driven into the bulkhead.
    const size_t end=aft ? last:0, mount=aft ? last-4:4, inner=aft ? last-8:8;
    const float inward=aft ? -1.f:1.f;
    auto compression=[&](size_t i) {
        return across_rails(inward*(move(i).z-move(inner).z),
                            inward*(move(i+1).z-move(inner+1).z),block_width_fraction);
    };
    // A direct side blow at the mounts can still pinch the block. Allow
    // room above it under a high cab before a falling roof bears on it.
    const float side=move(mount).x-move(mount+1).x;
    auto vertical=[&](size_t i) {
        const float gap=std::max(0.f,rest[i+2].y-rest[i].y-block_height);
        return move(i).y-move(i+2).y-gap;
    };
    damage.bay=std::max({compression(end),compression(mount),side,
                        across_rails(vertical(mount),vertical(mount+1),block_width_fraction)});

    // The wider radiator remains at the nose even on rear-engine cars.
    const auto rails=radiator_crush(rest,pos);
    const float radiator=across_rails(rails.x,rails.y,2.f/3.f);
    const auto tunnel=cross(mid)-.5f*(cross(4)+cross(last-4));
    const auto relative=cross(mount)-cross(inner);
    const float pinch=inward*relative.z;
    gear.strain(radiator,glm::length(move(mount)-move(mount+1)),
                aft ? 0.f:glm::length(glm::vec2(tunnel)),pinch);
    const auto hose=cross(0)-cross(aft ? 8:mount);
    gear.cradle(glm::length(glm::vec2(relative)),-pinch,
                glm::length(glm::vec2(hose))+.4f*std::max(0.f,-hose.z));
    for (int ax=0;ax<2;++ax) {
        const size_t support=ax ? last-4:4;
        const auto shear=move(support)-move(support+1);
        gear.axle_twist(ax,glm::length(glm::vec2(shear.y,shear.z)));
    }
    return damage;
}

} // namespace vibe::car_engine
