#pragma once
#include "engine/car_crash.h"
#include "npc/armed.h"
#include <algorithm>
#include <cmath>

namespace vibe::traffic_law {

struct Vehicle {
    car_crash::Box box;
    glm::vec2 velocity{};
    float height = 0.f;
    glm::vec2 nose() const { return box.c - box.az*box.hz; }
    glm::vec3 position() const { return {box.c.x,height,box.c.y}; }
};

inline bool continuous(const Vehicle& before, const Vehicle& after, float dt) {
    if (!(dt>0.f && dt<=.25f) || std::abs(before.height-after.height)>2.5f ||
        glm::dot(before.box.az,after.box.az)<.7f) return false;
    const float speed = std::max(glm::length(before.velocity),glm::length(after.velocity));
    return glm::distance(before.box.c,after.box.c) <= .6f + dt*(speed+3.f);
}

// A crossing belongs to this approach only. Measure the front bumper where
// it actually traversed the line, even at a low frame rate.
inline bool ran_red(const Vehicle& before, const Vehicle& after, glm::vec2 stop, glm::vec2 dir,
                    float half_width, float road_y, bool was_red, bool red) {
    if (!was_red || !red || std::abs(after.height-road_y)>2.6f ||
        glm::dot(-after.box.az,dir)<.45f || glm::dot(after.box.c-before.box.c,dir)<=0.f) return false;
    const auto a=before.nose()-stop, b=after.nose()-stop;
    const float start=glm::dot(a,dir), end=glm::dot(b,dir);
    if (!(start<0.f && end>=0.f)) return false;
    const auto p=glm::mix(a,b,-start/(end-start));
    return std::abs(glm::dot(p,glm::vec2(-dir.y,dir.x)))<=half_width;
}

// The contact normal points from the player's vehicle to the patrol car.
// A cruiser catching a stationary or retreating player is not a ram.
inline bool rammed(const Vehicle& driver, const Vehicle& now, const Vehicle& patrol, const Vehicle& police_now) {
    if (std::abs(driver.height-patrol.height)>1.65f || std::abs(now.height-police_now.height)>1.65f) return false;
    glm::vec2 n{};
    const float gap=car_crash::gap(driver.box,patrol.box,n);
    const float push=glm::dot(driver.velocity,n), closing=push-glm::dot(patrol.velocity,n);
    if (push<4.f || closing<4.f || gap<-.3f) return false;
    const auto car_step=now.box.c-driver.box.c, police_step=police_now.box.c-patrol.box.c;
    if (gap>.08f && glm::dot(car_step-police_step,n)<=0.f) return false;
    return car_crash::time_of_impact(driver.box,car_step,patrol.box,police_step,1.f,.08f)>=0.f;
}

struct SpeedCheck {
    float fast=0.f, retry=0.f;
    // A passing spike in the solver is insufficient. While the offence
    // continues, sample witnesses at most four times a second.
    bool check(float dt, float speed, bool at_junction) {
        if (!at_junction || speed<25.f) { *this={}; return false; }
        fast+=dt;
        retry-=dt;
        if (fast<.75f || retry>0.f) return false;
        retry=.25f;
        return true;
    }
};

// The caller checks whether a patrol still has a crew. Officers on foot
// need a view of the offence even when they have no weapon drawn.
template<class Clear>
bool sees(const npc::View& v, glm::vec3 at, Clear&& clear) {
    if (v.hidden) return false;
    const bool car=v.kind==npc::Kind::Car;
    if (car ? !(v.style & npc::kCarPolice) : !npc::is_police(v.look) || v.pose==npc::Pose::Sit) return false;
    const auto eye=v.pos+glm::vec3(0,car ? 1.3f : 1.55f,0);
    return npc::armed::in_view(npc::armed::kOfficer,eye,v.yaw,at,false) && clear(eye,at);
}

// ANYBODY WHO SEES IT (2026-12-23, the owner: "when shooting someone and nobody else sees it then i should not get star"): a bystander on
// foot or on a seat, or who drives a car, within kBystanderM with a clear line and it in front of him. Close by a shot turns every head.
constexpr float kBystanderM = 60.f, kStartledM = 15.f;
template<class Clear>
bool bystander_sees(const npc::View& v, glm::vec3 at, Clear&& clear) {
    if (v.hidden) return false;
    const bool car=v.kind==npc::Kind::Car;
    if (car ? v.pose!=npc::Pose::Drive : v.kind!=npc::Kind::Person) return false;
    const auto eye=v.pos+glm::vec3(0,car ? 1.3f : v.pose==npc::Pose::Sit ? 1.2f : 1.55f,0);
    const glm::vec2 d(at.x-eye.x,at.z-eye.z);
    const float far_m=glm::distance(eye,at);
    if (far_m>kBystanderM) return false;
    if (far_m>kStartledM && glm::dot(d,glm::vec2(std::sin(v.yaw),-std::cos(v.yaw)))<-.17f*glm::length(d)) return false;
    return clear(eye,at);
}
} // namespace vibe::traffic_law
