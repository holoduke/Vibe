// Scree and boulder fields streamed round the camera (2026-11-26).
//
// The rule is scatter.cpp scree_place (the reference game's rule for its loose rocks: steep rocky
// ground and the ground below a cliff, clumped, sunk, larger further from the foot). Here it is
// run per 40 m chunk near the eye - a few chunks a frame - and chunks out of the draw range are
// freed, so the fields reach as far as the clutter is drawn anywhere on the home tile (the old
// list was made at start-up inside a 220 m square). The rocks are 4 angular meshes of their own
// (scatter.cpp build_scree_mesh_data), drawn by the clutter's pipeline (scatter.vert: rot > 8 pi)
// and its shadow pass, toned by the baked ground under them (scatter.frag sc_ground_colour).
// VIBE_NO_SCREE=1: none. VIBE_LOG_ROCKS=1: the count each time the set changes.

#include "engine/stream_director.h"
#include "engine/vk_engine.h"
#include "engine/vk_engine/systems/rest.h"
#include "engine/vk_engine/systems/rocks.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/state/scree.h"
#include "engine/vk_engine/state/jeep.h"
#include "engine/physics_world.h"
#include "engine/gpu_particles.h"
#include "engine/smoke_volume.h"
#include "engine/world_sound.h"
#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/vk_engine/rock_formations.h"
#include "engine/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace vibe {

namespace {

void chunk_box(ScreeChunk& C) {
    C.mn = glm::vec3(1e9f); C.mx = glm::vec3(-1e9f);
    for (const auto& v : C.rocks)
        for (const ScatterInstance& si : v) {
            const glm::vec3 p(si.pos_scale), e(si.pos_scale.w * 2.0f + 0.5f);
            C.mn = glm::min(C.mn, p - e); C.mx = glm::max(C.mx, p + e);
        }
}
// A chunk beyond the home tile, on a worker: the rule asks for the ground thousands of times, so it reads a grid of it
// made first (the chunk and the 16 m round it in which a cliff counts); only the bed of a stone that is placed is exact.
ScreeChunk far_chunk(const ScatterParams& p, const rockf::Env& env, std::pair<int, int> key) {
    constexpr float step = 1.25f, pad = 17.5f;
    const float side = kScreeCell * float(kScreeChunkCells);
    const float x0 = float(key.first) * side - pad, z0 = float(key.second) * side - pad;
    const int   n = int((side + 2.0f * pad) / step) + 1;
    ScreeChunk C;
    // (most of the world is no cliff: a look every 5 m first)
    std::vector<float> rough(size_t(n) * n, 0.0f);
    bool steep = false;
    for (int j = 0; j < n; j += 4)
        for (int i = 0; i < n; i += 4) {
            const float h = rough[size_t(j) * n + i] = env.ground(x0 + float(i) * step, z0 + float(j) * step);
            if (i && std::abs(h - rough[size_t(j) * n + i - 4]) > 2.6f) steep = true;
            if (j && std::abs(h - rough[size_t(j - 4) * n + i]) > 2.6f) steep = true;
        }
    if (steep) {
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i)
                if ((i & 3) || (j & 3)) rough[size_t(j) * n + i] = env.ground(x0 + float(i) * step, z0 + float(j) * step);
        const auto grid = [&](float x, float z) {
            const float u = std::clamp((x - x0) / step, 0.0f, float(n) - 1.001f), v = std::clamp((z - z0) / step, 0.0f, float(n) - 1.001f);
            const int i = int(u), j = int(v);
            const float a = u - float(i), b = v - float(j);
            const float* r = &rough[size_t(j) * n + i];
            return glm::mix(glm::mix(r[0], r[1], a), glm::mix(r[n], r[n + 1], a), b);
        };
        ScreeWide wide{ env.ground, env.level, env.blocked };
        const int cx = key.first * kScreeChunkCells, cz = key.second * kScreeChunkCells;
        scree_place(p, grid, cx, cx + kScreeChunkCells, cz, cz + kScreeChunkCells, C.rocks, nullptr, &wide);
    }
    chunk_box(C);
    return C;
}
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

void VulkanEngine::ScreeState::clear_fall(PhysicsWorld& physics) {
    for (auto& r : loose) if (r.id) physics.remove_body(r.id);
    if (ground) physics.remove_body(ground);
    loose = {};
    ground = 0;
    released = 0;
    age = 0;
}

void VulkanEngine::ScreeState::tick_fall(VulkanEngine& e, float dt) {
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
        // The scree mesh has a raised origin for bedding static stones.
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
void VulkanEngine::ScreeState::dust_fall(VulkanEngine& e, float dt) {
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

void RocksSys::scree_set_params(const ScatterParams& p) {
    if (!eng.scree_) eng.scree_ = new ScreeState();
    ScreeState& S = *eng.scree_;
    S.params = p;
    S.params.trees = nullptr;                 // (the caller's own list; the rule does not read it)
    S.have_params = true;
    ++S.epoch;
    S.chunks.clear();                         // (the ground or the rule's inputs changed: start again)
    S.dirty = true;
}

// The ground within r of (x, z) has changed (a crater): the chunks there are made again on it.
void RocksSys::scree_ground_changed(float x, float z, float r) {
    if (!eng.scree_) return;
    const float chunk = kScreeCell * float(ScreeState::kChunkCells);
    // (a chunk being made on a worker: made again only when it lies there)
    if (const float jx = float(eng.scree_->job_key.first) * chunk, jz = float(eng.scree_->job_key.second) * chunk; jx < x + r && jx + chunk > x - r && jz < z + r && jz + chunk > z - r) ++eng.scree_->epoch;
    for (auto it = eng.scree_->chunks.begin(); it != eng.scree_->chunks.end();) {
        const float x0 = float(it->first.first) * chunk, z0 = float(it->first.second) * chunk;
        if (x0 < x + r && x0 + chunk > x - r && z0 < z + r && z0 + chunk > z - r) { it = eng.scree_->chunks.erase(it); eng.scree_->dirty = true; }
        else ++it;
    }
}

void RocksSys::scree_poll() {
    static const bool off = std::getenv("VIBE_NO_SCREE") != nullptr;
    if (off || !eng.scree_ || !eng.scree_->have_params) return;
    ScreeState& S = *eng.scree_;
    if (!S.mesh[0].vertex_buffer) {
        for (int k = 0; k < kScreeMeshes; ++k) {
            std::vector<Vertex> v; std::vector<uint32_t> ix;
            build_scree_mesh_data(k, v, ix);
            // Collapse flat-shading duplicates once. Jolt builds its hull
            // from the very same chipped corners as the draw.
            for (const auto& vertex : v) {
                const auto p = vertex.position - glm::vec3(0,.3f,0);
                auto& pts = S.hull[k];
                if (std::find(pts.begin(),pts.end(),p) == pts.end()) pts.push_back(p);
            }
            S.mesh[k] = create_mesh_from_data(eng.device_, eng.allocator_, eng.graphics_queue_, eng.graphics_queue_family_, v.data(), uint32_t(v.size()), ix.data(), uint32_t(ix.size()));
        }
        for (int b = 0; b < ScreeState::kBuffers; ++b) {
            VkBufferCreateInfo bci{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
            bci.size = VkDeviceSize(sizeof(ScatterInstance)) * ScreeState::kCapacity;
            bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
            VmaAllocationCreateInfo aci{};
            aci.usage = VMA_MEMORY_USAGE_AUTO;
            aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
            VmaAllocationInfo ai{};
            vk_check(vmaCreateBuffer(eng.allocator_, &bci, &aci, &S.buf[b], &S.alloc[b], &ai), "scree instances");
            S.mapped[b] = ai.pMappedData;
        }
    }
    const bool home = globe::current().home;
    const glm::vec3 eye = eng.player_.eye_position();
    const float chunk = kScreeCell * float(ScreeState::kChunkCells);
    const float range = std::max(60.0f, eng.rt_.grass_distance * 1.6f) * 0.85f + 10.0f;      // (scatter.vert: scree is seen to 85 % of the clutter's range)
    const director::Second& second = director::the().second;      // (a scene's next shot: its stones too)
    const auto off_by = [&](glm::vec2 c) { return second.nearest(eye, [&](glm::vec3 e) { return glm::distance(c, glm::vec2(e.x, e.z)); }); };
    // free what is out of range (or everything away from home)
    for (auto it = S.chunks.begin(); it != S.chunks.end();) {
        const glm::vec2 c = (glm::vec2(float(it->first.first), float(it->first.second)) + 0.5f) * chunk;
        if (!home || off_by(c) > range + chunk * 1.5f) { it = S.chunks.erase(it); S.dirty = true; }
        else ++it;
    }
    // make up to 6 missing chunks a frame, nearest first
    if (home) {
        const int r = int(std::ceil(range / chunk)) + 1;
        std::vector<std::pair<float, std::pair<int, int>>> want;
        for (const glm::vec3 from : { eye, second.on ? second.at : eye }) {
        if (!want.empty()) break;      // (round the camera first)
        const int ex = int(std::floor(from.x / chunk)), ez = int(std::floor(from.z / chunk));
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                const std::pair<int, int> key(ex + dx, ez + dz);
                const glm::vec2 c = (glm::vec2(float(key.first), float(key.second)) + 0.5f) * chunk;
                const float d = off_by(c);
                if (d > range + chunk * 0.75f || S.chunks.count(key)) continue;
                want.push_back({ d, key });
            }
        }
        std::sort(want.begin(), want.end());
        const auto h_at = [this](float x, float z) { return eng.sample_terrain_height(x, z); };
        // (2026-12-05 "forest": and no more than 1.5 ms of the frame - a chunk on a rocky slope takes ~2 ms, and six
        //  of them in one frame were a 13 ms hitch in low fast flight; one chunk a frame still keeps ahead of 80 m/s)
        const auto t0 = std::chrono::steady_clock::now();
        if (S.job.valid() && S.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            ScreeState::Chunk made = S.job.get();
            if (S.job_epoch == S.epoch) { S.chunks[S.job_key] = std::move(made); S.dirty = true; }
        }
        const auto far_off = [&](std::pair<int, int> k) {
            return std::max(std::abs(float(k.first) + 0.5f), std::abs(float(k.second) + 0.5f)) * chunk > 1000.0f;
        };
        if (!S.job.valid() && rockf::worker_env())
            for (const auto& w : want) {
                if (!far_off(w.second) || S.chunks.count(w.second)) continue;
                const glm::vec2 lo = glm::vec2(float(w.second.first), float(w.second.second)) * chunk - 20.0f;
                rockf::Env env = rockf::worker_env()(lo, lo + chunk + 40.0f);
                S.job_key = w.second; S.job_epoch = S.epoch;
                ScatterParams p = S.params;
                p.road = nullptr; p.rm_params = nullptr; p.paint = nullptr;      // (the home tile's own)
                S.job = std::async(std::launch::async, [p = std::move(p), env = std::move(env), key = w.second] {
                    jobs::Background bg;
                    return far_chunk(p, env, key);
                });
                break;
            }
        std::erase_if(want, [&](const auto& w) { return far_off(w.second); });
        for (size_t i = 0; i < want.size() && i < 6; ++i) {
            if (i > 0 && std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count() > 1.5f) break;
            const auto key = want[i].second;
            ScreeState::Chunk& C = S.chunks[key];
            const int c0x = key.first * ScreeState::kChunkCells, c0z = key.second * ScreeState::kChunkCells;
            scree_place(S.params, h_at, c0x, c0x + ScreeState::kChunkCells, c0z, c0z + ScreeState::kChunkCells, C.rocks);
            chunk_box(C);
            S.dirty = true;
        }
    }
    // VIBE_LOG_SCREE=1: once (frame 60), every stone within 25 m of the eye: where, its size, the
    // ground at its middle, the lowest ground under its outline and how far its bed stands over
    // that (> 0: it floats on its downhill side).
    if (static const bool log_scree = std::getenv("VIBE_LOG_SCREE") != nullptr; log_scree && eng.frame_number_ == 60) {
        int n = 0, floating = 0;
        for (const auto& kv : S.chunks)
            for (int k = 0; k < kScreeMeshes; ++k)
                for (const ScatterInstance& si : kv.second.rocks[k]) {
                    const glm::vec3 p(si.pos_scale);
                    if (glm::distance(glm::vec2(p.x, p.z), glm::vec2(eye.x, eye.z)) > 25.0f) continue;
                    const ScreeExtent ext = scree_mesh_extent(k);
                    const float sc = si.pos_scale.w, R = 0.8f * ext.radius * sc;
                    float gmin = eng.sample_terrain_height(p.x, p.z);
                    for (int a = 0; a < 8; ++a) gmin = std::min(gmin, eng.sample_terrain_height(p.x + R * std::cos(float(a) * 0.785398f), p.z + R * std::sin(float(a) * 0.785398f)));
                    const float gap = p.y + ext.bed * sc - gmin;
                    ++n; floating += gap > 0.02f ? 1 : 0;
                    log::infof("[scree] kind %d at (%.1f, %.2f, %.1f) size %.2f (%.1f m across): ground %.2f, lowest under it %.2f, bed over that %+.2f m",
                               k, double(p.x), double(p.y), double(p.z), double(sc), double(2.0f * ext.radius * sc), double(eng.sample_terrain_height(p.x, p.z)), double(gmin), double(gap));
                }
        log::infof("[scree] %d stones within 25 m, %d with their bed over the ground", n, floating);
    }
    // the instances to the GPU: at most every 4th frame, into the ring buffer not in flight
    if (!S.dirty || eng.frame_number_ < S.last_upload + 4) return;
    S.dirty = false;
    S.last_upload = eng.frame_number_;
    const int b = (S.cur + 1) % ScreeState::kBuffers;
    ScatterInstance* dst = static_cast<ScatterInstance*>(S.mapped[b]);
    uint32_t n = 0;
    for (int k = 0; k < kScreeMeshes; ++k) {
        S.cells[k].clear();
        for (const auto& kv : S.chunks) {
            const auto& v = kv.second.rocks[k];
            if (v.empty()) continue;
            const uint32_t take = std::min<uint32_t>(uint32_t(v.size()), ScreeState::kCapacity - n);
            if (!take) break;
            std::memcpy(dst + n, v.data(), sizeof(ScatterInstance) * take);
            ScatterCell c; c.mn = kv.second.mn; c.mx = kv.second.mx; c.first = n; c.count = take;
            S.cells[k].push_back(c);
            n += take;
        }
    }
    vmaFlushAllocation(eng.allocator_, S.alloc[b], 0, VK_WHOLE_SIZE);
    S.cur = b;
    S.count = n;
    static const bool verbose = std::getenv("VIBE_LOG_ROCKS") != nullptr;
    if (verbose) {
        static uint32_t last = ~0u;
        if (last == ~0u || n / 500 != last / 500) log::infof("[scree] %u loose rocks in %zu chunks round (%.0f, %.0f), range %.0f m", n, S.chunks.size(), double(eye.x), double(eye.z), double(range));
        last = n;
    }
}

// One instanced draw per scree mesh over the visible chunks. The caller has bound the pipeline
// and pushed its constants (the clutter's colour pass or its shadow pass).
void RocksSys::scree_draw(VkCommandBuffer cmd, const std::function<bool(const ScatterCell&)>& visible) {
    if (!eng.scree_ || eng.scree_->cur < 0 || !eng.scree_->count || !globe::current().home) return;
    ScreeState& S = *eng.scree_;
    for (int k = 0; k < kScreeMeshes; ++k) {
        if (S.cells[k].empty()) continue;
        VkBuffer b[2] = { S.mesh[k].vertex_buffer, S.buf[S.cur] };
        VkDeviceSize o[2] = { 0, 0 };
        vkCmdBindVertexBuffers(cmd, 0, 2, b, o);
        vkCmdBindIndexBuffer(cmd, S.mesh[k].index_buffer, 0, VK_INDEX_TYPE_UINT32);
        scatter_draw_cells(cmd, S.mesh[k].index_count, S.cells[k], visible);
    }
}

void RocksSys::scree_destroy() {
    if (!eng.scree_) return;
    ScreeState& S = *eng.scree_;
    if (S.job.valid()) S.job.wait();
    if (eng.physics_) S.clear_fall(*eng.physics_);
    for (int k = 0; k < kScreeMeshes; ++k) if (S.mesh[k].vertex_buffer) destroy_mesh(eng.allocator_, S.mesh[k]);
    for (int b = 0; b < ScreeState::kBuffers; ++b) if (S.buf[b]) vmaDestroyBuffer(eng.allocator_, S.buf[b], S.alloc[b]);
    delete eng.scree_;
    eng.scree_ = nullptr;
}

} // namespace vibe
