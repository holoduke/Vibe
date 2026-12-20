#pragma once

#include "engine/gpu_particles.h"
#include "engine/fire_light.h"
#include "engine/smoke_volume.h"

namespace vibe::fire_plume {

// The three grids can follow a distant fire even when the camera is
// outside the coarse field. Extra fires must fit the actual field.
constexpr float kRange = 250.f;

// Velocity of a newly released parcel relative to its vent. As the gas
// mixes with passing air it loses forward momentum. Limit this initial
// slip at high speeds, then let the world-space fluid carry it away.
struct Airflow {
    glm::vec3 vent, slip;
    float strength;

    float lift() const { return 1.f - .55f * strength; }
    glm::vec3 jet(glm::vec3 rise) const { return vent + slip + rise * lift(); }

    // The part of the flow headed from the bonnet towards the
    // windscreen turns up along it. Reverse and side flow stay clear.
    Airflow over_bonnet(glm::vec3 back, float height, float length) const {
        Airflow a = *this;
        const float slope = glm::clamp(height / std::max(.28f * length, .1f), 0.f, .85f);
        a.slip.y = std::max(0.f, glm::dot(slip, back)) * slope;
        return a;
    }

    void inject(smokevol::Source& s, glm::vec3 rise) const {
        s.fire_flow = glm::vec4(slip, strength);
        s.throw_vel = jet(rise);
    }

    // Only the short-lived luminous tongue gets shorter in fast air.
    // The smoke solver still carries the burnt gas after it goes dark.
    void launch(gpup::Burst& b, float rise, float life) const {
        b.flame_emitter = vent;
        b.vel = jet({0.f, rise, 0.f});
        b.life = life * (1.f - .52f * strength);
    }
};

inline Airflow airflow(glm::vec3 vent, glm::vec3 road_wind) {
    glm::vec3 relative = road_wind - vent;
    relative.y = 0.f;
    const float speed2 = glm::dot(relative, relative);
    const float strength = speed2 / (speed2 + 49.f);  // half bend at 7 m/s
    const glm::vec3 slip = relative * (.62f / std::sqrt(1.f + speed2 / 400.f));
    return {vent, slip, strength};
}

inline Airflow vent_airflow(glm::vec3 velocity, glm::vec3 wind, float yaw, glm::vec3 arm) {
    return airflow(velocity + glm::clamp(yaw, -6.f, 6.f) * glm::vec3(arm.z, 0.f, -arm.x), wind);
}

inline glm::vec3 road_wind(glm::vec3 wind) {
    return smokevol::test_wind(wind) * smokevol::wind_share(1.2f);
}

inline smokevol::Source fuel(const gpup::FirePatch& p) {
    smokevol::Source q;
    q.kind = smokevol::KFlame;
    q.radius = glm::clamp(.36f*p.size,.30f,.68f);
    q.patch = q.centre = p.pos + glm::vec3(0,.56f*q.radius,0);
    q.smoke = glm::clamp(.64f*p.size,.08f,1.6f)*p.intensity*fire_light::fuel(p.age, uint32_t(p.id));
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
