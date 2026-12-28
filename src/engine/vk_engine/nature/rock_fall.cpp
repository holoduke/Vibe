// ROCKFALLS ON MOUNT BRUNA (engine/bruna_fall.h has the rule): three to five stones come down near who walks or drives there, as
// rigid bodies, with their dust. (Until 2026-12-28 this file also streamed the loose rocks under the cliffs; those are the stone
// carpet's blocks now: engine/stone_carpet.h.) VIBE_LOG_ROCKS=1: each fall.

#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/rock_fall.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/physics_world.h"
#include "engine/gpu_particles.h"
#include "engine/smoke_volume.h"
#include "engine/world_sound.h"
#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/vk_engine/rock_formations.h"
#include "engine/stone_carpet.h"
#include "engine/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace vibe {

namespace {

const bool log_falls = std::getenv("VIBE_LOG_ROCKS") != nullptr;

void stone_impact(WorldSound* sound, glm::vec3 at, glm::vec3 kick, float radius) {
    const float strength = std::clamp(glm::length(kick)*radius*.48f, .15f, 1.f);
    const auto land = volcano::sample(at.x,at.z);
    const bool paved = land.road < volcano::half_width;
    if (sound) sound->impact(paved ? impact_audio::Asphalt : impact_audio::Stone, at, strength);
    if (paved || !gpup::on() || at.y > land.height + radius*2.f + .5f) return;
    gpup::Burst grit;
    grit.kind = gpup::Debris;
    grit.count = uint32_t(2 + 6*strength);
    grit.pos = at;
    grit.vel = glm::normalize(kick)*(1.3f + 2.5f*strength);
    grit.cone = .95f;
    grit.speed_jit = .55f;
    grit.size = .022f;
    grit.size_jit = .5f;
    grit.life = .8f;
    grit.color = {.18f,.14f,.11f};
    grit.floor_y = land.height - .04f;
    gpup::emit(grit);
}

// The dust of a blow as particles: only where the smoke volume does not take it (off, or its field lies elsewhere).
void dust_sprites(glm::vec3 at, glm::vec3 up, float strength, bool paved, float ground) {
    if (!gpup::on()) return;
    gpup::Burst dust;
    dust.kind = gpup::Dust;
    dust.count = uint32_t(2 + 3*strength);
    dust.pos = at;
    dust.pos_jit = glm::vec3(.11f);
    dust.vel = up*(.45f + strength);
    dust.vel_jit = .95f;
    dust.size = .1f + .17f*strength;
    dust.size_jit = .42f;
    dust.life = 1.1f + strength;
    dust.life_jit = .25f;
    dust.color = {.35f,.29f,.24f};
    dust.opacity = (paved ? .05f : .13f)*strength;
    dust.floor_y = ground - .04f;
    gpup::emit(dust);
}
} // namespace

void VulkanEngine::RockFall::clear_fall(PhysicsWorld& physics) {
    for (auto& r : loose) if (r.id) physics.remove_body(r.id);
    if (ground) physics.remove_body(ground);
    loose = {};
    ground = 0;
    released = 0;
    age = 0;
}

void VulkanEngine::RockFall::tick_fall(VulkanEngine& e, float dt) {
    namespace rock = volcano::fall;
    auto& physics = *e.physics_;
    const bool driving = e.jeep_driving();
    const auto eye = driving ? glm::vec3(e.jeep_->st.body[3]) : e.player_.position;
    if (!mesh[0].vertex_buffer || !globe::current().home) {
        if (ground) clear_fall(physics);
        return;
    }
    if (!ground && (eye.y < 480.f || eye.y > 2090.f)) return;
    sequence.wait -= dt;
    if (!ground) {
        if (sequence.wait > 0) return;
        const auto velocity = driving ? e.jeep_->st.velocity : e.player_.velocity;
        const auto v = glm::vec2(velocity.x,velocity.z);
        const float speed = glm::length(v);
        const auto dir = speed > 5.f ? v / speed : glm::vec2(std::sin(e.player_.yaw),-std::cos(e.player_.yaw));
        sequence.wait = 3.f;
        const auto start = std::chrono::steady_clock::now();
        fall = sequence.choose(eye,dir,speed);
        if (!fall.count) return;
        std::array<float,rock::grid*rock::grid> heights;
        if (!rock::heights(fall.middle, heights.data())) return;
        ground = physics.add_ground_patch(heights.data(),rock::grid,fall.middle-rock::half,rock::cell);
        if (!ground) return;
        sequence.wait = 39.f + 36.f*sequence.random();
        if (log_falls) {
            const auto p = fall.stones[0].centre;
            const double ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            log::infof("[rockfall] %d stones at %.2f %.2f %.2f, terrain %.3f ms",fall.count,p.x,p.y,p.z,ms);
        }
    }
    age += dt;
    if (age >= 24.f || glm::distance(glm::vec2(eye.x,eye.z),fall.middle) > 190.f) {
        if (log_falls) log::infof("[rockfall] cleared after %.2f s",age);
        clear_fall(physics);
        return;
    }
    while (released < fall.count && fall.stones[released].delay <= age) {
        const auto& s = fall.stones[released];
        auto& r = loose[released++];
        // A streamed outcrop or other solid prop can already occupy the lip.
        if (physics.raycast(s.centre+glm::vec3(0,4,0),{0,-1,0},4.f+.65f*s.radius).hit) continue;
        std::vector<glm::vec3> points = hull[s.kind];
        for (auto& p : points) p *= s.radius;
        r.id = physics.add_debris_hull(points,s.centre,s.rotation,s.mass(),s.velocity,s.spin);
        if (!r.id) continue;
        r.handle = physics.handle_of(r.id);
        r.velocity = s.velocity;
        if (e.world_sound_) e.world_sound_->impact(impact_audio::Stone,s.centre,.45f);
    }
    bool live = released < fall.count;
    for (int i=0; i<released; ++i) {
        auto& r = loose[i];
        if (!r.id) continue;
        glm::mat4 pose;
        if (!physics.get_body_world_matrix_h(r.handle,pose) || !fall.inside(glm::vec3(pose[3]))) {
            physics.remove_body(r.id);
            r.id = 0;
            continue;
        }
        live = true;
        const auto v = physics.get_linear_velocity_h(r.handle);
        const auto kick = v-r.velocity;
        r.cooldown -= dt;
        const auto& s = fall.stones[i];
        if (glm::dot(kick,kick) > 3.5f*3.5f && r.cooldown <= 0) {
            const auto at = glm::vec3(pose[3]) - glm::normalize(kick)*(.8f*s.radius);
            stone_impact(e.world_sound_.get(),at,kick,s.radius);
            r.cooldown = .23f;
            r.dust = std::max(r.dust, std::clamp(glm::length(kick)*s.radius*.48f, .15f, 1.f));
            r.struck = true;
            if (log_falls) log::infof("[rockfall] #%d %.2fs contact %.1f %.1f %.1f, delta-v %.1f m/s",
                                      i,age,at.x,at.y,at.z,glm::length(kick));
        }
        r.velocity = v;
        if (!driving && !e.fly_mode_ && e.jeep_ride_ < 0 && !e.sys<RestSys>().seat_busy()) {
            const auto dv = rock::deflect(glm::vec3(pose[3])-eye,v-e.player_.velocity,s.radius);
            if (glm::dot(dv,dv) > .0001f) physics.apply_impulse_h(r.handle,dv*s.mass());
        }
        // The mesh stands on a raised origin.
        // Undo it locally, before the rigid rotation, for all three passes.
        if (!e.last_physics_ticks_) r.previous = r.model;
        r.model = glm::scale(pose,glm::vec3(s.radius));
        r.model = glm::translate(r.model,glm::vec3(0,-.3f,0));
        if (age - s.delay <= dt) r.previous = r.model;
    }
    if (!live) clear_fall(physics);
}

// THE DUST OF A ROCKFALL IS THE CARS' SMOKE (2026-12-23, the owner: "smoke of falling rocks is sprite smoke. make it use physics"):
// each stone is a source of dust in the smoke volume (smoke_volume.h), as a wheel on dirt is - it gives off some while it
// rolls and a cloud where it strikes, and as a solid, turning body it stirs what hangs there. Once a frame, before
// car_smoke_tick places the grids.
void VulkanEngine::RockFall::dust_fall(VulkanEngine& e, float dt) {
    if (!ground || dt <= 0.f) return;
    // The volume's grids go along with ONE source. Every stone was one, and the grids ran after the last that still rolled, far
    // down the mountain: the cloud at the road was gone in half a second. Now one stone near the cloud leads and the others only add
    // to it. The cloud comes down with the stones toward whoever is watching and stays where it was nearest: what has rolled on past
    // gives no smoke for as long as it hangs.
    constexpr float kCloudReach = 9.f, kCloudHangs = 7.f;
    const glm::vec3 eye = e.frame_number_ > 2 ? glm::vec3(e.current_frame_view_.inv_view[3]) : e.player_.eye_position();
    cloud_t += dt;
    bool led = false;
    const int first = cloud_lead;      // (the one that leads: it keeps the lead while it gives dust)
    for (int turn=-1; turn<released; ++turn) {
        const int i = turn < 0 ? first : turn;
        if (i < 0 || i >= released || (turn >= 0 && turn == first)) continue;
        auto& r = loose[i];
        if (!r.id) continue;
        const float radius = fall.stones[i].radius;
        glm::mat4 pose;
        if (!e.physics_->get_body_world_matrix_h(r.handle,pose)) continue;
        const glm::vec3 at(pose[3]);
        const auto land = volcano::sample(at.x,at.z);
        const bool paved = land.road < volcano::half_width;
        const float speed = glm::length(r.velocity);
        const bool down = at.y < land.height + radius*1.5f + .15f;
        const float roll = down && !paved ? std::clamp((speed-1.5f)/10.f, 0.f, 1.f)*std::clamp(radius/.3f, .4f, 1.2f)*.45f : 0.f;
        // (2026-12-23, evening, the owner: "dust of falling rocks is not good. reduce it a lot": a puff where one strikes, next to nothing where
        //  it rolls. It was 2.5 and 9)
        const float mass = .22f*roll + r.dust*(paved ? .15f : 1.1f);
        const float gone = r.dust;
        r.dust *= std::exp(-dt/.32f);
        if (r.dust < .02f) r.dust = 0.f;
        const bool struck = r.struck;
        r.struck = false;
        if (mass < .02f) continue;
        const float h = .5f;
        const glm::vec3 n = glm::normalize(glm::vec3(volcano::sample(at.x-h,at.z).height-volcano::sample(at.x+h,at.z).height, 2.f*h,
                                                     volcano::sample(at.x,at.z-h).height-volcano::sample(at.x,at.z+h).height));
        const glm::vec3 patch(at.x, land.height+.05f, at.z);
        glm::vec3 axle = glm::cross(n,r.velocity);
        axle = glm::dot(axle,axle) > .01f ? glm::normalize(axle) : glm::vec3(1,0,0);
        const glm::vec3 thrown = r.velocity*.22f + n*(.6f + 2.2f*gone);
        if (cloud_t > kCloudHangs || glm::distance(patch,eye) < glm::distance(cloud_at,eye) - 1.5f) cloud_at = patch;
        const bool in_reach = glm::distance(patch,cloud_at) < kCloudReach;
        const void* key = in_reach && !led ? static_cast<const void*>(&cloud_at) : static_cast<const void*>(&r);
        if (in_reach && smokevol::feed_dust(key,patch,at,axle,radius,r.velocity,thrown,mass,{.44f,.38f,.32f},radius*.8f,-1.f,n)) {
            if (!led) { led = true; cloud_lead = i; }
            cloud_t = 0.f;
        } else if (struck) dust_sprites(patch,n,gone,paved,land.height);
    }
    if (!led) cloud_lead = -1;
}

// The stones' meshes, once: four of the photo-scanned ones, 1.9 across at size 1, their base 0.3 below their middle. The body in the
// physics is the hull of the same stone's coarse level (it takes no more than 256 points).
void RocksSys::rock_fall_make() {
    if (eng.rock_fall_) return;
    eng.rock_fall_ = new RockFall();
    for (int k = 0; k < volcano::fall::kinds; ++k) {
        for (int level = 2; level >= 1; --level) {
            const scarpet::StoneMesh M = scarpet::make_stone(2 * k, level);
            if (level == 2) { for (const glm::vec3& p : M.p) eng.rock_fall_->hull[k].push_back(1.9f * p); continue; }
            std::vector<Vertex> v;
            for (size_t i = 0; i < M.p.size(); ++i) v.push_back(Vertex{ 1.9f * M.p[i] + glm::vec3(0.0f, 0.3f, 0.0f), M.n[i], glm::vec2(M.p[i].x + M.p[i].y, M.p[i].z) });
            eng.rock_fall_->mesh[k] = create_mesh_from_data(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, v.data(), uint32_t(v.size()), M.idx.data(), uint32_t(M.idx.size()));
        }
    }
}

void RocksSys::rock_fall_destroy() {
    if (!eng.rock_fall_) return;
    if (eng.physics_) eng.rock_fall_->clear_fall(*eng.physics_);
    for (Mesh& m : eng.rock_fall_->mesh) if (m.vertex_buffer) destroy_mesh(eng.allocator_, m);
    delete eng.rock_fall_;
    eng.rock_fall_ = nullptr;
}

} // namespace vibe
