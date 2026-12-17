#pragma once

#include "engine/gpu_particles.h"
#include "engine/smoke_volume.h"

namespace vibe::fire_plume {

// The three grids can follow a distant fire even when the camera is
// outside the coarse field. Extra fires must fit the actual field.
constexpr float kRange = 250.f;

inline smokevol::Source fuel(const gpup::FirePatch& p) {
    smokevol::Source q;
    q.kind = smokevol::KFlame;
    q.radius = glm::clamp(.36f*p.size,.30f,.68f);
    q.patch = q.centre = p.pos + glm::vec3(0,.56f*q.radius,0);
    q.smoke = glm::clamp(.64f*p.size,.08f,1.6f)*p.intensity;
    q.throw_vel.y = 2.4f*std::sqrt(p.size);
    q.heat = 3.f;
    return q;
}

// A fresh wreck produces a short surge of hot soot as the blast dies
// down. The combustion pass makes the rest from the fuel itself.
inline smokevol::Source soot(const gpup::FirePatch& p) {
    const float surge = glm::smoothstep(.2f,1.6f,p.age)*(1.f-glm::smoothstep(2.f,6.f,p.age));
    smokevol::Source q;
    q.kind = smokevol::KEngine;
    q.radius = glm::clamp(.38f*p.size,.32f,.92f);
    q.patch = q.centre = p.pos + glm::vec3(0,.35f+q.radius,0);
    q.soot = .96f;
    q.smoke = (.085f+.22f*surge)*glm::clamp(p.size,.2f,2.f)*p.intensity;
    q.throw_vel.y = (2.1f+1.6f*surge)*std::sqrt(p.size);
    q.heat = 3.2f+1.8f*surge;
    return q;
}

// Called after the wheel/vehicle budget and cascade placement are final.
// Allocate one fuel source per fire first. Extra soot must never displace
// a neighbouring fire or add a wheel to the solver's solid prefix.
inline void feed(smokevol::Inputs& sv, const std::vector<gpup::FirePatch>& fires, uint64_t anchor) {
    if (fires.empty() || !sv.on || !sv.volume) return;
    const auto corner = glm::vec4(smokevol::origin_world_field(
        smokevol::origin_cell_field(sv.focus_field,sv.floor_y)),1.f);
    const gpup::FirePatch* active[smokevol::kMaxSources]{};
    int count = 0;
    for (const auto& p : fires) {
        const auto src = fuel(p);
        if (p.id != anchor && (sv.src.size() >= smokevol::kMaxSources ||
                               !smokevol::in_field(src.patch,corner))) continue;
        if (count >= smokevol::kMaxSources || !gpup::claim_fire(p)) continue;
        if (p.id != anchor) sv.src.push_back(src);
        active[count++] = &p;
    }
    for (int i=0; i<count && sv.src.size()<smokevol::kMaxSources; ++i) {
        auto smoke = soot(*active[i]);
        // A wreck's crater lies under the cabin. Inject its rising soot
        // just clear of the body instead of losing it to solid cells.
        for (const auto& box : sv.boxes)
            if (smokevol::in_body(box,smoke.patch))
                smoke.patch = smoke.centre = smokevol::fire_vent(box,smoke.patch,false);
        sv.src.push_back(smoke);
    }
}

} // namespace vibe::fire_plume
