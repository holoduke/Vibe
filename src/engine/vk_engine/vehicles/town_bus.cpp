// THE TOWN'S BUSES AND THEIR STOPS as drawn: the NPC world drives them (npc/npc_bus.cpp), this puts the model, its wheels and doors there.

#include "engine/vk_engine/systems/town_bus.h"

#include "engine/audio.h"
#include "engine/car_plate.h"
#include "engine/globe.h"
#include "engine/highway.h"
#include "engine/log.h"
#include "engine/terrain.h"
#include "engine/vk_engine/internal.h"
#include "engine/vk_engine/settings_types.h"
#include "engine/vk_engine/place_materials.h"
#include "engine/vk_engine/roadside_props.h"
#include "engine/vk_engine/state/car_traffic.h"
#include "engine/vk_engine/stop_parts.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/world_sound.h"
#include "game/level.h"
#include "npc/npc.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace vibe {

// THE SHUTTLE BUS AND ITS STOPS (2026-11-29; tools/bus/make_bus.py; the NPC world drives it and
// lays out the stops: npc.cpp "THE BUS"). Mesh parts with a transform of their own, as the
// aircraft's: one set a bus, one a stop, placed every frame from the NPC world's views.
// The shuttle bus's frame as drawn (its model: x right, y up, -z forward). ON ITS FOUR WHEELS (2026-11-30, the owner: "when
// the bus is going down hill its front or back is inside the concrete and the other side above"): it was set level at
// the height of the lane's centre line. Within reach of the eye (`on_wheels`) it lies on the plane through the ground
// under its four wheels (car_ground, what the cars stand on): height, pitch and roll. Also a story scene's frame for what
// rides in it (story.cpp: the camera inside, the seated people) - the same numbers, so nothing inside moves against it.
glm::mat4 TownBusSys::bus_body_frame(glm::vec3 pos, float yaw, bool on_wheels) const {
    constexpr float kBusAxle = 3.8f, kBusTrack = 1.04f;      // (tools/bus/make_bus.py AXLE; the wheels' middles from the centre line)
    const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
    glm::mat4 M(glm::vec4(right, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-fwd, 0.0f), glm::vec4(pos, 1.0f));
    if (!on_wheels) return M;
    float h[4];         // front right, front left, rear right, rear left (the front is the model's -z)
    for (int k = 0; k < 4; ++k) {
        const glm::vec3 p = pos + right * (k % 2 ? -kBusTrack : kBusTrack) + fwd * (k < 2 ? kBusAxle : -kBusAxle);
        h[k] = eng.sys<CarGroundSys>().car_ground(p.x, p.z);
    }
    const float pitch = std::atan2(0.5f * (h[0] + h[1]) - 0.5f * (h[2] + h[3]), 2.0f * kBusAxle);
    const float roll = std::atan2(0.5f * (h[0] + h[2]) - 0.5f * (h[1] + h[3]), 2.0f * kBusTrack);
    M[3].y = 0.25f * (h[0] + h[1] + h[2] + h[3]);
    return M * glm::rotate(glm::mat4(1.0f), pitch, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), roll, glm::vec3(0.0f, 0.0f, 1.0f));
}

void TownBusSys::bus_place(const std::vector<npc::View>& views, float dt) {
    constexpr int kBusWheels = 4;          // (BusLive has room for six: the first bus had twin rear wheels)
    constexpr float kBusAxle = 3.8f, kBusTrack = 1.04f;      // (tools/bus/make_bus.py AXLE; the wheels' middles from the centre line)
    if (!eng.bus_tried_) {
        eng.bus_tried_ = true;
        eng.cars_x_->shuttle_lamps.clear();
        roadside::stops::reset();
        auto load = [&](const char* file, std::vector<CastleMeshGpu>& out) {
            for (auto& g : game::load_mesh_groups(file)) {
                auto part = stop_damage::Base;
                if (&out==&eng.stop_proto_) {
                    if (const auto sep=g.name.find("__"); sep!=std::string::npos) {
                        part = stop_damage::named(g.name.substr(sep+2));
                        g.name.resize(sep);
                    }
                }
                const auto lamp=car_lamps::section_of(g.name);
                if (&out==&eng.bus_proto_ && (lamp==car_lamps::Tail || lamp==car_lamps::Brake || lamp==car_lamps::Rev)) {
                    eng.cars_x_->shuttle_lamps.push_back({out.size(),lamp});
                    dress_group(g.mesh,lamp==car_lamps::Rev ? "g_roof" : "g_red",glm::vec3(0));
                } else dress_group(g.mesh, g.name, glm::vec3(0.0f));
                game::LevelMesh& m = g.mesh;
                // (2026-12-12, the story's shots inside the bus: its aisle lines, pole rings and screens are guide lights, not the
                //  station's signs whose materials they share - at a sign's strength they stood out neon blue in the cabin by day)
                if (g.name == "g_neon_b" || g.name == "g_lcd") m.emissive *= 0.3f;
                m.bmin = glm::vec3(1e9f); m.bmax = glm::vec3(-1e9f);
                for (const auto& v : m.verts) { m.bmin = glm::min(m.bmin, v.p); m.bmax = glm::max(m.bmax, v.p); }
                if (&out==&eng.stop_proto_) roadside::stops::remember(part,m,g.name);
                std::vector<CastleMeshGpu> one{ eng.sys<PackagesSys>().make_mesh_part(m) };
                eng.sys<PackagesSys>().build_mesh_part_blas(one);
                out.push_back(one[0]);
            }
        };
        load("assets/bus/bus.mesh", eng.bus_proto_);
        if (!eng.bus_proto_.empty()) {
            const auto mounts = car_plate::mounts("bus");
            std::vector<CastleMeshGpu> pair;
            for (auto at : {mounts.front, mounts.rear}) {
                auto plate = car_plate::make(at);
                pair.push_back(eng.sys<PackagesSys>().make_mesh_part(plate.mesh));
            }
            eng.sys<PackagesSys>().build_mesh_part_blas(pair);
            eng.bus_proto_.insert(eng.bus_proto_.end(), pair.begin(), pair.end());
        }
        load("assets/bus/stop.mesh", eng.stop_proto_);
        load("assets/bus/wheel.mesh", eng.wheel_proto_);
        load("assets/bus/door_open.mesh", eng.door_open_proto_);
        load("assets/bus/door_shut.mesh", eng.door_shut_proto_);
        load("assets/bus/door_leaf0.mesh", eng.door_leaf_proto_[0]);      // (2026-12-14, story2: the two leaves apart, shut - they slide: kLeafSlide)
        load("assets/bus/door_leaf1.mesh", eng.door_leaf_proto_[1]);
        log::infof("[bus] the shuttle bus: %zu parts, its stop: %zu parts", eng.bus_proto_.size(), eng.stop_proto_.size());
    }
    if (eng.bus_proto_.empty() || !eng.npc_) return;
    // the stops: once, where the NPC world laid them out (the road toward the model's +z)
    if (eng.stop_inst_.empty() && !eng.stop_proto_.empty()) {
        glm::vec3 kerb; float yaw = 0.0f; bool station = false;
        for (int i = 0; eng.npc_->bus_stop(i, kerb, yaw, &station); ++i) {
            if (station) continue;      // (it has a platform of its own: engine/bus_station.h)
            const glm::vec3 fwd(std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, std::sin(yaw));
            const glm::mat4 M(glm::vec4(-fwd, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-right, 0.0f), glm::vec4(kerb, 1.0f));
            eng.stop_inst_.push_back(eng.stop_proto_);
            for (CastleMeshGpu& g : eng.stop_inst_.back()) { g.xf = g.xf_prev = M; g.bmin = kerb - glm::vec3(6.0f); g.bmax = kerb + glm::vec3(6.0f); }
            roadside::stops::place(unsigned(eng.stop_inst_.size()-1), M);
            log::infof("[bus] stop %d at (%.3f, %.3f, %.3f), yaw %.6f", i, kerb.x, kerb.y, kerb.z, yaw);
        }
        // ... and the stops of the packages' bus places (highway::bus_places - a roads file's `busstop`) that the NPC world
        // does not serve (yet): the same model at the same rule's kerb (npc.cpp: 12 m before the place as each bus comes,
        // 5.3 m right of the centre line, a bay's depth further with a lay-by), so the stop stands there either way.
        const size_t served = eng.stop_inst_.size();
        for (const highway::BusPlace& P : highway::bus_places()) {
            float d = 0.0f, h = 0.0f, s = 0.0f; int li = -1;
            if (!highway::nearest(P.at.x, P.at.y, 6.0f, d, h, s, li) || li != P.line) continue;
            for (float dir : { 1.0f, -1.0f }) {
                glm::vec3 p; glm::vec2 dv;
                if (!highway::point_on(P.line, s - highway::kBayStopOff * dir, p, dv)) continue;
                const glm::vec2 f = dv * dir;
                glm::vec3 k = p + glm::vec3(-f.y, 0.0f, f.x) * (5.3f + (P.bay ? highway::kBayDepth + 0.2f : 0.0f));
                bool have = false;
                for (size_t q = 0; q < served && !have; ++q) have = glm::distance(glm::vec3(eng.stop_inst_[q].front().xf[3]), k) < 10.0f;
                if (have) continue;
                k.y = world_ground_height(k.x, k.z, eng.rt_.water_level, 9);
                const float yw = std::atan2(f.x, -f.y);
                const glm::vec3 fwd(std::sin(yw), 0.0f, -std::cos(yw)), right(std::cos(yw), 0.0f, std::sin(yw));
                const glm::mat4 M(glm::vec4(-fwd, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(-right, 0.0f), glm::vec4(k, 1.0f));
                eng.stop_inst_.push_back(eng.stop_proto_);
                for (CastleMeshGpu& g : eng.stop_inst_.back()) { g.xf = g.xf_prev = M; g.bmin = k - glm::vec3(6.0f); g.bmax = k + glm::vec3(6.0f); }
                roadside::stops::place(unsigned(eng.stop_inst_.size()-1), M);
                log::infof("[bus] stop of %s (not served by a bus yet) at (%.0f, %.1f, %.0f), yaw %.3f", P.id.c_str(), k.x, k.y, k.z, yw);
            }
        }
    }
    // Keep power local to each fixture, including damage received on join.
    for (size_t k=0;k<eng.stop_proto_.size();++k) {
        const auto light=eng.stop_proto_[k].emissive;
        if (light.w==0.f) continue;
        const auto part=roadside::stops::groups[k];
        for (size_t i=0;i<eng.stop_inst_.size();++i)
            eng.stop_inst_[i][k].emissive=prop_break::session().dark(stop_damage::id(unsigned(i),part)) ? glm::vec4(0) : light;
    }
    const glm::vec3 eye = eng.player_.eye_position();
    size_t n = 0;
    for (const npc::View& v : views) {
        if (v.kind != npc::Kind::Car || !(v.style & npc::kCarBus)) continue;
        if (eng.bus_inst_.size() <= n) {
            eng.bus_inst_.push_back(eng.bus_proto_); eng.bus_shown_.push_back(0);
            BusLive L; for (int k = 0; k < kBusWheels; ++k) L.wheel[k] = eng.wheel_proto_;      // (slots past kBusWheels stay empty)
            L.door_open = eng.door_open_proto_; L.door_shut = eng.door_shut_proto_;
            L.leaf[0] = eng.door_leaf_proto_[0]; L.leaf[1] = eng.door_leaf_proto_[1];
            eng.bus_live_.push_back(std::move(L));
        }
        const glm::vec3 fwd(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
        const glm::mat4 M = bus_body_frame(v.pos, v.yaw, glm::distance(v.pos, eye) < 400.0f);
        const bool was = eng.bus_shown_[n] != 0;
        eng.bus_shown_[n] = !v.hidden && glm::distance(v.pos, eye) < 1200.0f;
        for (CastleMeshGpu& g : eng.bus_inst_[n]) {
            if (g.tex_normal == car_plate::material)
                g.uv_scale = float(car_plate::serial(uint16_t(&v - views.data()), true));
            g.xf_prev = was ? g.xf : M; g.xf = M;
            g.bmin = v.pos - glm::vec3(6.0f); g.bmax = v.pos + glm::vec3(6.0f);
        }
        {
            // its wheels (tools/bus/make_bus.py: four single wheels, the axles 3.8 m ahead of and
            // behind the middle; 0.47 m radius) turned by the way gone, and its door
            BusLive& L = eng.bus_live_[n];
            L.speed_prev = L.speed; L.speed = v.speed; L.pos = v.pos; L.fwd = fwd;
            L.spin = std::fmod(L.spin + v.speed * dt / 0.47f, 6.2831853f);
            L.doors = (v.style & npc::kCarBusDoors) != 0;
            auto& brakes=eng.cars_x_->shuttle_brakes;
            if (brakes.size()<=n) brakes.resize(n+1);
            if (!was) brakes[n]={};
            const auto state=car_lamps::shuttle_state(brakes[n],was ? L.speed_prev : L.speed,L.speed,L.doors,dt);
            for (const auto& lamp : eng.cars_x_->shuttle_lamps) {
                const auto rgb=car_lamps::level(lamp.section,state);
                eng.bus_inst_[n][lamp.part].emissive=glm::vec4(rgb.r,rgb.g,rgb.b,rgb.r>0.f ? 2.f : 0.f);
            }
            // (2026-12-14, the owner: "The door of the bus opens instantly. Also weird.") THE DOORS SLIDE: their open amount goes to
            // the doors' state over kDoorTime, eased (smoothstep); each leaf moves by it along its own slide (make_bus.py door():
            // leaf 0 0.045 out and 0.60 back, leaf 1 twice that - slid fully they are door_open.mesh). Story and NPC buses alike
            // (the state is the view's kCarBusDoors, on a LAN client too: it moves there the same way).
            constexpr float kDoorTime = 1.2f;
            L.door_u = std::clamp(L.door_u + (L.doors ? 1.0f : -1.0f) * dt / kDoorTime, 0.0f, 1.0f);
            const float du = L.door_u * L.door_u * (3.0f - 2.0f * L.door_u);
            static const glm::vec3 kLeafSlide[2] = { { 0.045f, 0.0f, 0.60f }, { 0.09f, 0.0f, 1.20f } };
            for (int k = 0; k < 2; ++k) {
                const glm::mat4 D = M * glm::translate(glm::mat4(1.0f), kLeafSlide[k] * du);
                for (CastleMeshGpu& g : L.leaf[k]) { g.xf_prev = was ? g.xf : D; g.xf = D; g.bmin = v.pos - glm::vec3(6.0f); g.bmax = v.pos + glm::vec3(6.0f); }
            }
            // (1.04 m out: the tyre's face 5 cm inside the skin - at 1.09 it stood flush, and past
            //  the body where the nose rounds in, so it looked cut into the bodywork; 2026-11-30)
            static const glm::vec3 kW[kBusWheels] = { { kBusTrack, 0.47f, -kBusAxle }, { -kBusTrack, 0.47f, -kBusAxle }, { kBusTrack, 0.47f, kBusAxle }, { -kBusTrack, 0.47f, kBusAxle } };
            for (int k = 0; k < kBusWheels; ++k) {
                glm::mat4 W = M * glm::translate(glm::mat4(1.0f), kW[k]) * glm::rotate(glm::mat4(1.0f), -L.spin, glm::vec3(1.0f, 0.0f, 0.0f));
                if (kW[k].x < 0.0f) W = W * glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0.0f, 1.0f, 0.0f));
                for (CastleMeshGpu& g : L.wheel[k]) { g.xf_prev = was ? g.xf : W; g.xf = W; g.bmin = v.pos - glm::vec3(6.0f); g.bmax = v.pos + glm::vec3(6.0f); }
            }
            for (auto* d : { &L.door_open, &L.door_shut })
                for (CastleMeshGpu& g : *d) { g.xf_prev = was ? g.xf : M; g.xf = M; g.bmin = v.pos - glm::vec3(6.0f); g.bmax = v.pos + glm::vec3(6.0f); }
        }
        ++n;
    }
    for (size_t i = n; i < eng.bus_shown_.size(); ++i) eng.bus_shown_[i] = 0;
    // ITS ENGINE: one voice, the nearest bus within 220 m (the truck's engine set: a diesel) - idling
    // at a stop, pulling away under load.
    if (eng.audio_) {
        int near_b = -1; float nd = 220.0f;
        for (size_t i = 0; i < n; ++i) { const float d = glm::distance(eng.bus_live_[i].pos, eye); if (eng.bus_shown_[i] && d < nd) { nd = d; near_b = int(i); } }
        if (near_b >= 0 && globe::current().home) {
            if (eng.bus_snd_set_ == -2) eng.bus_snd_set_ = eng.world_sound_->engine_set_load("assets/sounds/engines/bus.txt");
            if (!eng.bus_voice_ && eng.bus_snd_set_ >= 0) { eng.bus_voice_ = eng.world_sound_->engine_start(eng.bus_snd_set_); log::infof("[bus] engine voice %u (set %d)", eng.bus_voice_, eng.bus_snd_set_); }
            if (eng.bus_voice_) {
                const BusLive& L = eng.bus_live_[size_t(near_b)];
                const float acc = (L.speed - L.speed_prev) / std::max(dt, 1e-3f);
                // (its own engine: a straight six baked with the engine simulator at 600 - 2800 rpm - tools/bus/vibe_bus.mr;
                //  four gears of 4.5 m/s each: the revs climb through a gear and fall back into the next; 650 standing)
                const float sp = std::abs(L.speed);
                const int   gear = std::min(int(sp / 4.5f), 3);
                const float bus_rpm = sp < 0.3f ? 650.0f : (gear < 3 ? 1000.0f + 1500.0f * (sp - 4.5f * float(gear)) / 4.5f : 1250.0f + 160.0f * (sp - 13.5f));
                eng.world_sound_->engine_update(eng.bus_voice_, L.pos + glm::vec3(0.0f, 1.0f, 0.0f) - L.fwd * 3.0f, L.fwd * L.speed,
                                      bus_rpm, glm::clamp(0.25f + 0.35f * acc, 0.1f, 1.0f), 0.85f, 0.0f, false, nd < 140.0f);       // (near: simulated as it sounds, if an engine is to be had - world_sound.h)
            }
        } else if (eng.bus_voice_) { eng.world_sound_->engine_stop(eng.bus_voice_); eng.bus_voice_ = 0; }
    }
    if (static const bool lg = std::getenv("VIBE_LOG_BUS") != nullptr; lg && eng.frame_number_ % 120 == 0) {
        for (size_t k = 0; k < views.size(); ++k) {
            const npc::View& v = views[k];
            if (v.kind == npc::Kind::Car && (v.style & npc::kCarBus)) log::infof("[bus] agent %zu at (%.0f, %.1f, %.0f) yaw %.2f speed %.1f", k, v.pos.x, v.pos.y, v.pos.z, v.yaw, v.speed);
        }
        if (eng.frame_number_ % 600 == 0) log::infof("%s", eng.npc_->bus_census().c_str());      // (why each stands: npc.h bus_census)
    }
}

void TownBusSys::bus_parts(std::vector<const CastleMeshGpu*>& out) const {
    if (!globe::current().home) return;
    for (size_t i = 0; i < eng.bus_inst_.size(); ++i) {
        if (!eng.bus_shown_[i]) continue;
        for (const CastleMeshGpu& g : eng.bus_inst_[i]) out.push_back(&g);
        const BusLive& L = eng.bus_live_[i];
        for (const auto& w : L.wheel) for (const CastleMeshGpu& g : w) out.push_back(&g);
        if (!L.leaf[0].empty() && !L.leaf[1].empty()) { for (int k = 0; k < 2; ++k) for (const CastleMeshGpu& g : L.leaf[k]) out.push_back(&g); }      // (the sliding leaves)
        else for (const CastleMeshGpu& g : (L.doors ? L.door_open : L.door_shut)) out.push_back(&g);      // (no leaves: the two states)
    }
    const glm::vec3 eye = eng.player_.eye_position();
    for (size_t i=0; i<eng.stop_inst_.size(); ++i) {
        const auto& st = eng.stop_inst_[i];
        if (st.empty() || glm::distance(glm::vec3(st[0].xf[3]), eye) >= 1200.f) continue;
        for (size_t k=0; k<st.size(); ++k) {
            const auto part = roadside::stops::groups[k];
            if (part==stop_damage::Base || roadside::stops::standing(stop_damage::id(unsigned(i),part)))
                out.push_back(&st[k]);
        }
    }
}

// After dusk a bus lights the road ahead of it: a glow light 7 m in front, for the two nearest
// within 250 m (descriptors.cpp, with the aircraft's: pairs of (position, reach), (colour, 0)).
void TownBusSys::bus_lights(std::vector<glm::vec4>& out) const {
    if (!eng.sys<CarLampsSys>().cars_need_lights()) return;
    const glm::vec3 eye = eng.player_.eye_position();
    int given = 0;
    for (size_t i = 0; i < eng.bus_live_.size() && given < 2; ++i) {
        if (i >= eng.bus_shown_.size() || !eng.bus_shown_[i] || glm::distance(eng.bus_live_[i].pos, eye) > 250.0f) continue;
        const BusLive& L = eng.bus_live_[i];
        out.push_back(glm::vec4(L.pos + L.fwd * 9.0f + glm::vec3(0.0f, 1.2f, 0.0f), 16.0f));
        out.push_back(glm::vec4(glm::vec3(1.0f, 0.95f, 0.85f) * 1.6f, 0.0f));
        ++given;
    }
}

} // namespace vibe
