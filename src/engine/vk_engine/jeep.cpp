// The jeep: a vehicle to get in and drive.
//
//   model      assets/jeep/{body,wheel,steering}.mesh + jeep.json (tools/jeep/make_jeep.py,
//              Blender): one mesh group per material, the wheel once (drawn four times).
//   physics    Jolt's wheeled vehicle (PhysicsWorld::vehicle_*): a 1.25 t body on four sprung
//              wheels, an engine with a torque curve, clutch, four gears and reverse, a
//              differential on each axle, tyres whose grip falls off with slip, anti-roll bars.
//              It is an ordinary rigid body: it rolls over, bounces off trees and rails, and
//              lands as hard as it fell.
//   the world  The home tile has a heightfield in Jolt; the rest of the planet does not. So the
//              ground round the jeep is given to Jolt as a patch (254 m square at 2 m, made on
//              a worker thread from the same formula everything else stands on - the road's
//              shelf, crown and undulation included) that follows the jeep, and what stands
//              near it as boxes: tree trunks, the road's guard rail, buildings.
//   driving    Use (E) at the door gets in and out. Forward / back: accelerate, brake, and -
//              once stopped - reverse. Left / right or the stick: steering, lighter at speed.
//              Jump (space): handbrake - with the throttle from a standstill a burnout. The
//              camera follows behind and a little above (the middle mouse button: nearer,
//              farther, from the driver's seat); the right mouse button looks round, and it
//              swings back when let go.
//
// Drawn through the static-mesh path (CastleMeshGpu with a transform), so it is lit, shadowed
// and ray traced like everything else. Home's chart only (the course lies within it).
#include "engine/road_walk.h"
#include "engine/sector_tunnel.h"
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/resource.h"
#include "engine/vk_engine/systems/water.h"
#include "engine/vk_engine/systems/town_work.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/race_game.h"
#include "engine/vk_engine/systems/pilot.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/sectors.h"

namespace vibe {
namespace {
bool g_test_left = false;       // ([carsnd] VIBE_TEST_KEYS X got the driver out: VIBE_TEST_JEEP does not put him back)
}  // namespace
// [jx 2026-12-11] A road by its NAME as a test drive's route (VIBE_TEST_DRIVE=road:<id>[:<m/s>[:<metres>]] - highway::road_ids:
// tower, hospital, shoreside/access, power_station/access, track/access ...): its centre line from its first point, the
// whole of it or its first <metres>, at <m/s> (default 10). Needs no line number or chainage: it follows a rebake.
static bool g_route_speeds = false;      // (the route's file says how fast: road_route)
static bool road_route(const std::string& spec, std::vector<glm::vec4>& route) {
    // VIBE_TEST_DRIVE=file:<m/s>:<path> (2026-12-28): any route, a point `x y z` a line (home coordinates) - the roads of places and between them;
    // `x y z v`: there at v m/s, braked for as hard as the car can (a film's drive: brake, change down, and away)
    if (spec.rfind("file:", 0) == 0) {
        const size_t c = spec.find(':', 5);
        if (c == std::string::npos) return false;
        const float v = float(std::atof(spec.c_str() + 5));
        std::ifstream in(spec.substr(c + 1));
        route.clear();
        float next = 0.0f, va = v, vb = v; glm::vec3 a(0.0f), b(0.0f); bool first = true;
        g_route_speeds = false;
        for (std::string line; std::getline(in, line);) {      // (every 3 m, as the driver measures it)
            const int n = std::sscanf(line.c_str(), "%f %f %f %f", &b.x, &b.y, &b.z, &vb);
            if (n < 3) continue;
            g_route_speeds = g_route_speeds || n == 4;
            const float length = first ? 0.0f : glm::distance(a, b);
            for (; !first && next < length; next += 3.0f) route.emplace_back(glm::mix(a, b, next / length), glm::mix(va, vb, next / length));
            if (!first) next -= length;
            a = b; va = vb; first = false;
        }
        return route.size() >= 4;
    }
    // VIBE_TEST_DRIVE=road:bruna:<m/s>:<start station>:<end station>
    if (spec.rfind("road:bruna",0)==0) {
        const auto& road=volcano::route();
        int first=4, last=int(road.size());
        float speed=10;
        std::sscanf(spec.c_str(),"road:bruna:%f:%d:%d",&speed,&first,&last);
        route.clear();
        last=std::clamp(last,0,int(road.size()));
        if (first<0 || first>=int(road.size()) || first==last) return false;
        const int step=first<last ? 1 : -1; // descending stations drive down the pass
        // The driver measures braking and look-ahead in 3 m intervals.
        // Survey stations are about 8 m apart. Carry the remainder across bends.
        float next=0;
        for (int i=first;i+step!=last;i+=step) {
            const float length=glm::distance(road[i],road[i+step]);
            for (;next<length;next+=3.f)
                route.emplace_back(glm::mix(road[i],road[i+step],next/length),speed);
            next-=length;
        }
        return route.size()>=4;
    }
    if (spec.rfind("road:", 0) != 0) return false;
    const size_t c = spec.find(':', 5);
    const std::string id = spec.substr(5, c == std::string::npos ? std::string::npos : c - 5);
    float v = 10.0f, metres = 1e9f;
    if (c != std::string::npos) std::sscanf(spec.c_str() + c + 1, "%f:%f", &v, &metres);
    float s0 = 0.0f, s1 = 0.0f;
    if (!highway::road_range(id, s0, s1)) return false;
    route.clear();
    for (float s = s0; s <= std::min(s1, s0 + metres); s += 3.0f) {
        glm::vec3 p; glm::vec2 d;
        if (highway::road_point(id, s, p, d)) route.push_back(glm::vec4(p, v));
    }
    return route.size() >= 4;
}

bool VulkanEngine::jeep_driving() const { return jeep_ && jeep_->driving; }

// Use at the jeep: in, or out. True when the key was taken.
bool VulkanEngine::jeep_use(bool instant) {
    if (sys<CarSeatsSys>().car_entry_busy()) { if (instant) sys<CarSeatsSys>().car_entry_cancel(); else sys<CarSeatsSys>().car_entry_hurry(); return true; }      // (getting in or out: the key again makes it quicker; killed: it stops where it is)
    // (not "and spawned": when another player drives the car this machine had as its own, that
    //  copy is taken out and stays out while he owns it - the check locked this player out of
    //  every car: riding along, an empty one, an NPC's, even getting out as a passenger. The
    //  drive-in branch below spawns the car it takes.)
    if (!jeep_) return false;
    // Riding beside another player's driver: Use gets out, on the passenger's side.
    if (jeep_ride_ >= 0) {
        if (size_t(jeep_ride_) < jeep_all_.size()) {
            const JeepState& R = *jeep_all_[size_t(jeep_ride_)];
            glm::vec3 out = glm::vec3(R.st.body * glm::vec4(R.exit_right, 1.0f));
            out.y = std::max(out.y, sample_terrain_height(out.x, out.z)) + 1.0f;
            player_.position = out;
            player_.velocity = glm::vec3(0.0f);
            prev_player_position_ = player_.position;
        }
        jeep_ride_ = -1; ride_lean_ = 0.0f;
        return true;
    }
    if (!jeep_->driving) {
        // A distant AR target must not take the key away from a nearby door or
        // conversation, or let the fallback select another vehicle behind us.
        if (ar_vehicle_.mode != car_access::Mode::None && frame_number_ <= ar_vehicle_frame_ + 1) return false;
        return sys<CarSeatsSys>().enter_target(sys<CarSeatsSys>().nearby_car());
    }
    JeepState& J = *jeep_;
    if (!instant && sys<CarSeatsSys>().car_entry_begin(J, false)) return true;
    glm::vec3 out = glm::vec3(J.st.body * glm::vec4(J.exit_left, 1.0f));
    out.y = std::max(out.y, sample_terrain_height(out.x, out.z)) + 1.0f;
    J.driving = false;
    player_.position = out;
    player_.velocity = glm::vec3(0.0f);
    prev_player_position_ = player_.position;
    J.burnout = false; physics_->vehicle_burnout(false);
    physics_->vehicle_input(0.0f, 0.0f, 0.0f, 1.0f);
    return true;
}

// The selection can come from the glasses or a transfer confirmed by the host.
bool VulkanEngine::jeep_enter(int selected) {
    if (!jeep_ || jeep_driving() || jeep_ride_ >= 0 || sys<CarSeatsSys>().car_entry_busy()) return false;
    const auto target = sys<CarSeatsSys>().fleet_access(selected);
    if (!target.within() || target.mode != car_access::Mode::Open) return false;
    JeepState* best = jeep_all_[size_t(selected)];
    if (best != jeep_) {
        if (jeep_->patch_busy && jeep_->patch_job.valid()) jeep_->patch_job.wait();
        jeep_->patch_busy = false;
        physics_->vehicle_remove();
        jeep_->spawned = false;
        jeep_ = best;
    }
    JeepState& J = *jeep_;
    J.net_owner = 0;
    J.net_driven = false;
    if (!J.spawned) {
        sys<CarGroundSys>().jeep_spawn();
        if (!J.spawned) return false;
        sys<CarGroundSys>().jeep_feed_world();
    }
    // (in by the door: car_entry.cpp - the walk, the handle, the door, the step in; at once when it is on its side)
    if (sys<CarSeatsSys>().car_entry_begin(J, true)) { fly_mode_ = false; return true; }
    J.driving = true;
    J.net_mine = true;
    J.cam_init = false;
    J.cam_mode = 2;
    J.look_idle = 10.0f;
    fly_mode_ = false;
    return true;
}

// Before the physics ticks: the driver's controls to the vehicle.
void VulkanEngine::jeep_tick(InputFrame& in, float dt) {
    cage_car::set_body_grip(rt_.car_body_grip);      // (the settings key car_body_grip, read live: the car body's own grip on the ground - engine/cage_car.h)
    if (!jeep_ || !jeep_->loaded || !physics_) return;
    tyre::set_brush_from_settings(!rt_.car_tyre_old);      // (the settings key car_tyre_old, read live: the tyre before the brush tyre - engine/tyre_brush.h; VIBE_TYRE_OLD=1 / VIBE_TYRE_BRUSH=1 overrule it)
    if (sys<CarSeatsSys>().car_entry_busy()) {                 // (getting in or out: no walking, no shooting - car_entry.cpp moves the body)
        in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = false;
        in.move_x = in.move_y = 0.0f;
        in.fire = in.fire_held = in.alt_fire_held = false;
    }
    sys<CarSeatsSys>().npc_car_test(in);                       // (VIBE_TEST_NPC_CAR: into a car of the NPC world, and away)
    sys<CarSeatsSys>().npc_enter_test(in);                     // (VIBE_TEST_ENTER: to the nearest vehicle of a kind, in, and away)
    // (VIBE_TEST_RIDE=1: gets in beside the first driver another machine tells of - tests)
    if (static const bool tr = std::getenv("VIBE_TEST_RIDE") != nullptr; tr && jeep_ride_ < 0)
        for (size_t i = 0; i < jeep_all_.size(); ++i)
            if (jeep_all_[i]->posed && jeep_all_[i]->net_owner && jeep_all_[i]->net_driven) { jeep_ride_ = int(i); break; }
    // (VIBE_TEST_RIDE_IN=<car>[,<frame>]: in that car's other seat as a passenger from that frame, nobody driving it - tests: leaning out)
    if (static const char* ri = std::getenv("VIBE_TEST_RIDE_IN"); ri && jeep_ride_ < 0) {
        int car = 0, at = 150; std::sscanf(ri, "%d,%d", &car, &at);
        if (int(frame_number_) >= at && car >= 0 && size_t(car) < jeep_all_.size() && jeep_all_[size_t(car)]->posed) { jeep_ride_ = car; fly_mode_ = false; }
    }
    if (jeep_ride_ >= 0) {                  // (a passenger: looks round and may shoot, does not walk)
        in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = false;
        in.move_x = in.move_y = 0.0f;
        sys<CarSeatsSys>().ride_tick(in, dt);                  // (leaning out of the window while aiming; the arc it may fire in: car_entry.cpp)
    }
    // VIBE_TEST_USE=<frame>: the use key at that frame (tests: into the car the player stands at).
    // (VIBE_TEST_USE=<frame>,<frame>: twice - in, and out again)
    static const int use_at2 = [] { int a = -1, b = -1; if (const char* s = std::getenv("VIBE_TEST_USE")) std::sscanf(s, "%d,%d", &a, &b); return b; }();
    if (static const int use_at = std::getenv("VIBE_TEST_USE") ? std::atoi(std::getenv("VIBE_TEST_USE")) : -1; (use_at >= 0 && int(frame_number_) == use_at) || (use_at2 >= 0 && int(frame_number_) == use_at2))
    {
        const bool used = sys<CustodySys>().weapon_pickup_use() || sys<SectorsSys>().use() || jeep_use();
        log::infof("[jeep] test: use -> %d; driving %d, %zu cars; spawned %d, the eye (%.1f, %.1f, %.1f), the car at (%.1f, %.1f, %.1f)", int(used), int(jeep_->driving), jeep_all_.size(), int(jeep_->spawned),
                   double(player_.eye_position().x), double(player_.eye_position().y), double(player_.eye_position().z), double(jeep_->st.body[3].x), double(jeep_->st.body[3].y), double(jeep_->st.body[3].z));
    }
    if (!jeep_->posed) {
        // Parked outside the pavilion: on the concrete in front of its terrace, in a row.
        if (!((launch_site_placed_ || res::no_level()) && globe::current().home)) return;
        vibe::fn_part([&] {
        for (size_t i = 0; i < jeep_all_.size(); ++i) {
            glm::vec3 p(office_pos_.x + 15.0f - 9.0f * float(i), 0.0f, office_pos_.z + 25.0f);
            float yaw = 1.5708f;
            const auto spot = std::find_if(g_spot_cars.begin(),g_spot_cars.end(),
                [&](const auto& item) { return item.first == jeep_all_[i]; });
            if (spot == g_spot_cars.end() && !parking_bays_.empty()) {
                // (spread over the bays, the same every run. Each car its own bay: with 42
                //  bays a step of 7 came round after six cars, and the seventh and eighth
                //  stood inside the first and second - so a taken bay is passed over)
                size_t bay = (3 + i * 7) % parking_bays_.size();
                for (size_t tries = 0; tries < parking_bays_.size(); ++tries) {
                    bool taken = false;
                    for (size_t j = 0; j < i && !taken; ++j)
                        taken = glm::distance(glm::vec3(jeep_all_[j]->st.body[3]) * glm::vec3(1.0f, 0.0f, 1.0f),
                                              glm::vec3(parking_bays_[bay].x, 0.0f, parking_bays_[bay].z)) < 1.0f;
                    // (nor where an NPC car stands or somebody walks just now - one stood on a man crossing the car
                    //  park: the shared space, vehicle_space_world.cpp. The bay's yaw turns the body, a View's the other way.)
                    if (!taken) { const glm::vec4 b = parking_bays_[bay]; taken = !sys<TownWorkSys>().vspace_free(glm::vec3(b.x, world_ground_height(b.x, b.z, rt_.water_level, 9), b.z), -b.w, 2.6f, 1.1f); }
                    if (!taken) break;
                    bay = (bay + 1) % parking_bays_.size();
                }
                const glm::vec4 b = parking_bays_[bay];
                p = glm::vec3(b.x, 0.0f, b.z); yaw = b.w;
            }
            // THE BANGERS' PLACES (2026-12-04, engine/banger.h): the k-th banger stands on line k of
            // assets/banger/spawns.txt when it has one (placement data: the dirt track's paddock may take them)
            if (banger::is_banger_dir(jeep_all_[i]->dir)) {
                static const std::vector<banger::Spawn> spawns = banger::load_spawns();
                size_t k = 0;
                for (size_t j = 0; j < i; ++j) k += banger::is_banger_dir(jeep_all_[j]->dir) ? 1u : 0u;
                if (k < spawns.size()) { p = glm::vec3(spawns[k].x, 0.0f, spawns[k].z); yaw = spawns[k].yaw; }
            }
            // THE HILL TRACK'S CARS (2026-12-04): in a row along its pull-out, nose downhill-way along the track
            // (highway::hill_pullout: its middle, the way along, the way out to its back edge).
            if (const auto it = std::find(g_hill_cars.begin(), g_hill_cars.end(), static_cast<const void*>(jeep_all_[i])); it != g_hill_cars.end()) {
                glm::vec2 c, along, out;
                if (highway::hill_pullout(c, along, out)) {
                    const float k = float(it - g_hill_cars.begin()) - 0.5f * float(g_hill_cars.size() - 1);
                    const glm::vec2 q = c + along * (6.2f * k) + out * 4.0f;
                    p = glm::vec3(q.x, 0.0f, q.y); yaw = std::atan2(-along.x, -along.y);
                }
            }
            // Map-specific vehicles have a fixed starting bay (x, z, yaw).
            if (spot != g_spot_cars.end()) {
                p = {spot->second.x,0.f,spot->second.y};
                yaw = spot->second.z;
            }
            // (no city, no car park: all of them on the grass where the game starts, eight in a row)
            if (res::no_level()) { p = glm::vec3(1604.0f + 7.0f * float(i % 8), 0.0f, 540.0f + 11.0f * float(i / 8)); yaw = 0.0f; }
            if (const char* at = std::getenv("VIBE_TEST_JEEP_AT"); at && jeep_all_[i] == jeep_)      // "<x>,<z>[,<yaw>]": somewhere else (tests)
            {
                float s = 0.0f; glm::vec3 tp; glm::vec2 td;
                if (std::sscanf(at, "road,%f", &s) == 1 && highway::point_along(s, tp, td)) {      // "road,<metres>": on the course, in its right-hand lane, facing along it (tests)
                    const glm::vec2 lane = glm::vec2(tp.x, tp.z) + glm::vec2(-td.y, td.x) * 1.8f;
                    p = glm::vec3(lane.x, 0.0f, lane.y); yaw = std::atan2(-td.x, -td.y);
                } else std::sscanf(at, "%f,%f,%f", &p.x, &p.z, &yaw);
            }
            // VIBE_TEST_CAR_ROW=<x>,<z>,<yaw>[,<step>[,<first>[,<roll>]]]: parked cars in a row.
            // Optional roll in radians for inspecting the underside of parked cars.
            float row_roll=0.f;
            if (const char* row = std::getenv("VIBE_TEST_CAR_ROW")) {
                float rx = 0.0f, rz = 0.0f, ry = 0.0f, step = 4.5f, roll=0.f; int first = 8;
                // (VIBE_TEST_CAR_PICK=<i>,<j>,...: only these cars, in this order, make the row - three kinds side by side for a picture)
                int slot = int(i) - first;
                if (static const char* pk = std::getenv("VIBE_TEST_CAR_PICK"); pk) {
                    slot = -1; int n = 0;
                    for (const char* c = pk; *c; ++n) { if (std::atoi(c) == int(i)) { slot = n; break; } while (*c && *c != ',') ++c; if (*c == ',') ++c; }
                    first = 0;
                }
                if (std::sscanf(row, "%f,%f,%f,%f,%d,%f", &rx, &rz, &ry, &step, &first,&roll) >= 3 && slot >= 0 && (std::getenv("VIBE_TEST_CAR_PICK") || int(i) >= first)) {
                    row_roll=roll;
                    const float k = step * float(std::getenv("VIBE_TEST_CAR_PICK") ? slot : int(i) - first);
                    p = glm::vec3(rx + std::cos(ry) * k, 0.0f, rz - std::sin(ry) * k); yaw = ry;      // (along the cars' right)
                }
            }
            film_car_at(int(i), p.x, p.z, yaw);
            p.y = world_ground_height(p.x, p.z, rt_.water_level, 9);
            for (const std::vector<collision::AABB>* set : { static_cast<const std::vector<collision::AABB>*>(&world_.aabbs), &sys<PackagesSys>().pkg_colliders() }) for (const auto& a : *set)      // (a slab it stands on: the apron)
                if (p.x > a.min.x && p.x < a.max.x && p.z > a.min.z && p.z < a.max.z && a.max.y > p.y && a.max.y < p.y + 1.0f) p.y = a.max.y;
            sys<CarGroundSys>().car_settle(*jeep_all_[i], p, yaw);        // (on its four wheels: the bay may slope)
            if (row_roll!=0.f && jeep_all_[i]!=jeep_) {
                auto& car=*jeep_all_[i];
                auto& pose=car.st.body;
                pose=glm::rotate(pose,row_roll,glm::vec3(0,0,1));
                float lift=0.f;
                for (const auto& box:car.boxes) {
                    const glm::vec3 up(pose[0].y,pose[1].y,pose[2].y);
                    lift=std::max(lift,glm::dot(glm::abs(up),box.half_extents)-glm::dot(up,box.center));
                }
                pose[3].y+=lift;
                car.body_prev=pose;
                for (int w=0;w<4;++w) car.st.wheel[w]=glm::translate(pose,car.wheel_pos[w]);
                sys<CarSeatsSys>().jeep_place(car,car.st,0.f);
            }
            if (static const bool lo = std::getenv("VIBE_LOG_OVERLAP") != nullptr; lo) log::infof("[overlap] player car %zu put in its bay at (%.1f, %.1f) at frame %d%s", i, p.x, p.z, int(frame_number_), sys<TownWorkSys>().vspace_free(p, -yaw, 2.6f, 1.1f) ? "" : " - NOT FREE");
        }
        });
        // Restore only after regular parking, so the complete fleet can veto an
        // overlap. Fall back to the saved on-foot pose when the site changed.
        if (!showcase::active && (!opts_.max_frames || std::getenv("VIBE_CFG")) && !(npc_ && npc_->replica())) {
            live_fleet();
            const auto saved=game::Resume::load(kSettingsPath);
            if (size_t(saved.slot)<jeep_all_.size()) {
                auto* car=jeep_all_[saved.slot];
                const glm::vec3 pos(saved.x,sys<CarGroundSys>().car_ground(saved.x,saved.z),saved.z);
                bool clear=car && car->loaded && !car->net_owner && !car->net_driven &&
                    game::Resume::key(car->dir)==saved.model && pos.y>rt_.water_level &&
                    std::abs(pos.y-saved.y)<2.5f && sys<TownWorkSys>().vspace_free(pos,-saved.yaw,2.6f,1.08f);
                for (auto* other:jeep_all_) if (clear && other && other!=car && other->posed) {
                    const auto delta=glm::vec3(other->st.body[3])-pos;
                    if (std::abs(delta.y)<2.7f && glm::length(glm::vec2(delta.x,delta.z))<4.8f) clear=false;
                }
                if (clear) {
                    sys<CarGroundSys>().car_settle(*car,pos,saved.yaw);
                    car->net_mine=true;
                    car->access=car_access::Mode::Open;
                    car->driving=false;
                    car->resume_delay=saved.driving ? .6f : 0.f;
                    car->cam_init=false;
                    jeep_=car;
                    log::infof("[resume] restored car %d at %.1f %.1f, driving %d",saved.slot,pos.x,pos.z,int(saved.driving));
                } else log::infof("[resume] car %d unavailable or space occupied, continuing on foot",saved.slot);
            }
        }
    }
    // Put the previous car back in its bay. Two shots use the same circuit,
    // so leaving the first car at its last mark would obstruct the second one.
    if (showcase::active == showcase::Drive) {
        static PhysicsWorld::VehicleState parked;
        const auto index = size_t(showcase::drives[showcase::leg()].car);
        if (index >= jeep_all_.size() || !jeep_all_[index]->posed) return;
        if (jeep_ != jeep_all_[index]) {
            if (jeep_->driving) {
                jeep_->driving = jeep_->was_driving = false;
                jeep_->st = parked;
                jeep_->body_prev = parked.body;
                sys<CarSeatsSys>().jeep_place(*jeep_, parked, 0.f);
            }
            jeep_ = jeep_all_[index];
            jeep_->cam_init = false;
        }
        if (!jeep_->driving && state_ == State::Playing && frame_number_ > 90) {
            parked = jeep_->st;
            jeep_->driving = jeep_->was_driving = true;
        }
        return;
    }
    // The parking pass may have selected a different car.
    JeepState& J = *jeep_;
    if (!J.driving || J.net_owner || sys<CarSeatsSys>().car_entry_busy() || !globe::current().home)
        cars_x_->garage_visit={};
    // A PARKED CAR STANDS ON THE FLOOR THAT CAME AFTER IT (2026-12-12, the owner: "tow car parked inside road"). The
    // tow yard's own recovery truck was put at start-up, before the yard's package had streamed in: its gravel floor
    // (the sidecar's `pad`, 0.45 m over the land sunk under it) was in no ground list yet, so car_ground gave the
    // land and the truck stood 0.45 m in the yard's floor (his log: "[jeep] parked at (1521.5, 52.9, 2044.6)", the pad
    // at 53.35). The same for any players' car stood while nobody was near its place (a towed car put in a yard bay
    // unseen). Whenever the paved pads change, every players' car that stands still here is laid on its ground again
    // - only ever LIFTED (a car is never let down through a floor that went out of reach). Not one another machine
    // owns (its state comes from there), not the driven or simulated one, not one sliding.
    if (static uint64_t pads_seen = ~0ull; sys<PackagesSys>().pkg_lists_gen() * 65536u + drive_pads_.size() != pads_seen) {
        pads_seen = sys<PackagesSys>().pkg_lists_gen() * 65536u + drive_pads_.size();
        for (size_t i = 0; i < jeep_all_.size(); ++i) {
            JeepState& C = *jeep_all_[i];
            if (!C.loaded || !C.posed || C.driving || C.net_driven || (net_ && !C.net_mine) || (&C == jeep_ && C.spawned)) continue;
            if (glm::length(C.st.velocity) > 0.05f || (cars_x_ && cars_x_->shove.count(&C) && glm::length(C.st.velocity) > 0.0f)) continue;
            const glm::vec3 at(C.st.body[3]);
            const float yaw = std::atan2(C.st.body[2].x, C.st.body[2].z);      // (glm::rotate(yaw, y) turns +z to (sin yaw, 0, cos yaw))
            const float y = sys<CarGroundSys>().car_on_ground(C, at, yaw)[3].y;
            if (y < at.y + 0.05f || y > at.y + 2.0f) continue;      // (not under its floor; more than 2 m: a deck overhead, not its floor)
            sys<CarGroundSys>().car_settle(C, glm::vec3(at.x, y, at.z), yaw);
            log::infof("[jeep] parked car %zu (%s) at (%.1f, %.1f) lifted %.2f m onto the floor that streamed in after it was put there", i, C.dir.c_str(), double(at.x), double(at.z), double(y - at.y));
        }
    }
    { CPU_SCOPE("+jeep-cars"); sys<CarCrashSys>().cars_collide(dt); }                       // (the other cars are solid to this one, and what is struck moves: CARS STRIKE CARS, below)
    if (!J.spawned) { if (J.net_owner) return; { CPU_SCOPE("+jeep-spawn"); sys<CarGroundSys>().jeep_spawn(); } if (!J.spawned) return; }      // (another player's machine simulates it: jeep_net_receive)
    if (!globe::current().home) return;                    // (another part of the planet: it waits where it was left)
    { CPU_SCOPE("+jeep-feed"); sys<CarGroundSys>().jeep_feed_world(); }
    if (state_ != State::Playing) return;
    // Start with the parking brake set, like an ordinary parked spawn. Let
    // the suspension and ground contacts settle before enabling driver inputs.
    if (J.resume_delay>0.f && dt>0.f) {
        J.resume_delay=std::max(0.f,J.resume_delay-std::min(dt,.05f));
        if (!J.resume_delay && !J.driving && !J.net_owner && !J.net_driven && !sys<PilotSys>().pilot_flying() &&
            glm::distance(player_.position,glm::vec3(J.st.body[3]))<8.f &&
            J.st.body[1].y>.78f && glm::length(J.st.velocity)<1.5f) {
            J.driving=J.net_mine=true;
            J.cam_init=false;
            fly_mode_=false;
            log::infof("[resume] driver seated after suspension settled");
        }
    }
    if (!J.driving) {
        driving_wheel::release();
        // VIBE_TEST_JEEP=<throttle>[,<steer>]: drives itself (tests).
        static const char* test = std::getenv("VIBE_TEST_JEEP");
        if (test) {
            float th = 0.0f, stv = 0.0f; std::sscanf(test, "%f,%f", &th, &stv);
            if (frame_number_ > 90 && !g_test_left) { J.driving = true; J.net_mine = true; J.cam_init = false; }      // (not again after VIBE_TEST_KEYS X)
            (void)th; (void)stv;
        }
        J.burnout = false; physics_->vehicle_burnout(false);
        physics_->vehicle_input(0.0f, 0.0f, 0.0f, 1.0f);
        { CPU_SCOPE("+jeep-prefetch"); JeepState::prefetch_patch(*this); }      // (the next car's first ground patch, while the player walks to it)
        return;
    }
    {   // L: the head lights. The middle mouse button: the view nearer / farther.
        GLFWwindow* w = window_->handle();
        const bool l = glfwGetKey(w, GLFW_KEY_L) == GLFW_PRESS || in.car.lights;      // (the controller: the driver's table, game/pad_map.h)
        if (l && !J.prev_l) J.lights_on = !J.lights_on;
        if (static const bool tl = std::getenv("VIBE_TEST_JEEP_LIGHTS") != nullptr; tl) J.lights_on = true;      // (tests: the head lights on)
        if (static const char* ts = std::getenv("VIBE_TEST_CAR_SNOW"); ts && frame_number_ < 100) J.snow = float(std::atof(ts));     // (tests: the share of its snow the driven car starts with)
        J.prev_l = l;
        sys<CarSeatsSys>().car_work_tick(J, dt, true, in.vehicle_key);      // (the vehicle function key - G: an ambulance's siren, a tipper's body)
        // (Dusk: a car that is driven puts its lights on by itself - once; after that L is the driver's.)
        if (sys<CarLampsSys>().cars_need_lights()) { if (!J.dusk_lit) { J.dusk_lit = true; J.lights_on = true; } }
        else { if (J.dusk_lit) J.lights_on = false; J.dusk_lit = false; }      // (and off again by itself at dawn: 2026-11-27, lights put on in the dusk burned all day)
        const bool mm = glfwGetMouseButton(w, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS || in.car.camera;
        if (mm && !J.prev_mm) J.cam_mode = (J.cam_mode + 1) % 4;      // (near, medium, far, from the driver's seat)
        if (static const char* tv = std::getenv("VIBE_TEST_JEEP_VIEW"); tv) {       // (tests: which view; "<s>:<view>,<s>:<view>,...": by the seconds at the wheel - carsnd 2026-12-12)
            if (!std::strchr(tv, ':')) J.cam_mode = std::clamp(std::atoi(tv), 0, 3);
            else {
                static float tvt = 0.0f; tvt += dt;
                float s = 0.0f; int v = 0, n = 0;
                for (const char* q = tv; std::sscanf(q, "%f:%d%n", &s, &v, &n) == 2; q += n, q += (*q == ',') ? 1 : 0) if (tvt >= s) J.cam_mode = std::clamp(v, 0, 3);
            }
        }
        J.prev_mm = mm;
    }
    float throttle = (in.fwd ? 1.0f : 0.0f) - (in.back ? 1.0f : 0.0f);
    const auto steering=car_response::driver_axis(float(in.right)-float(in.left),in.move_x,in.car.steer);
    float steer_in=steering.value;
    if (std::abs(in.move_y) > 0.05f) throttle = glm::clamp(in.move_y, -1.0f, 1.0f);
    float hand = in.jump ? 1.0f : 0.0f;
    if (static const char* test = std::getenv("VIBE_TEST_JEEP"); test) {
        hand = 0.0f;
        std::sscanf(test, "%f,%f,%f", &throttle, &steer_in, &hand);      // (a third number: the hand brake - 1 holds a car parked on a slope)
        // (steer 9: it follows the course by itself, in the right-hand lane, at up to <throttle> x 30 m/s)
        if (steer_in > 5.0f) {
            const glm::vec3 p(J.st.body[3]);
            const glm::vec3 f0 = -glm::vec3(J.st.body[2]);
            const float sp = glm::length(J.st.velocity);
            float d = 0.0f, h = 0.0f, s = 0.0f;
            steer_in = 0.0f;
            // VIBE_TEST_DRIVE=<lane>|tower|home (with VIBE_TEST_JEEP=<t>,9): the car is put at the start of a
            // commuters' route through that lane (npc::World::commute_route: R1 .. R4, turn-out, base-mouth-in ...;
            // "tower": the first home to the car park, "home": back) and drives it as they plan it - at the
            // route's own speeds, at most <t> x 30 m/s. The log ([drive]) says every second how far it is off the
            // route and how high its body is over the route's surface, and at the end the worst of each.
            // (several routes one after another: "R1+R2+R3+R4" - the car is put at the start of each in turn)
            // ("hill": the hill track from the castle lane over its bridge up to the saddle - city_roads.cpp build_hill_track - at 8 m/s)
            // ("line:<line>:<from>:<to>[:<m/s>]": a stretch of a road line, no traffic needed - line_route; VIBE_NO_NPC=1 then keeps the road clear)
            static const char* drv_all = std::getenv("VIBE_TEST_DRIVE");
            static std::string drv_list = drv_all ? drv_all : "", drv_name;
            static const char* drv = drv_all ? drv_name.c_str() : nullptr;
            static std::vector<glm::vec4> route; static bool placed = false, done = false; static size_t ri = 0;
            static float worst_off = 0.0f, dy_min = 1e9f, dy_max = -1e9f;
            static float jolt = 0.0f, vy_prev = 0.0f; static glm::vec3 jolt_at(0.0f);      // (the worst change of the body's vertical speed from one frame to the next: a bump)
            static const bool lines_only = (drv_list.rfind("line:",0)==0 || drv_list.rfind("road:bruna",0)==0 || drv_list.rfind("file:",0)==0) &&
                drv_list.find("+R")==std::string::npos && drv_list.find("+h")==std::string::npos;
            if (drv_all && (npc_ || lines_only) && route.empty() && !done) {
                if (drv_list.empty()) done = true;
                else {
                    const size_t plus = drv_list.find('+');
                    drv_name = drv_list.substr(0, plus); drv_list = plus == std::string::npos ? std::string() : drv_list.substr(plus + 1);
                    drv = drv_name.c_str(); placed = false; ri = 0; worst_off = 0.0f; dy_min = 1e9f; dy_max = -1e9f; jolt = 0.0f; vy_prev = 0.0f;
                }
            }
            if (drv_all && (npc_ || lines_only) && route.empty() && !done) {
                if (!(std::string(drv) == "hill" && hill_route(route)) && !line_route(drv_name, route) && !road_route(drv_name, route) && !dirt_route(drv_name, route) && (!npc_ || !npc_->commute_route(drv, route) || route.size() < 4)) { log::warnf("[drive] no route through %s", drv); done = true; route.clear(); }
            }
            if (drv && !route.empty() && !placed) {
                const glm::vec2 t = glm::normalize(glm::vec2(route[3].x - route[0].x, route[3].z - route[0].z));
                physics_->vehicle_teleport(glm::vec3(route[0]) + glm::vec3(0.0f, 0.6f, 0.0f), std::atan2(-t.x, -t.y));
                placed = true;
                float len = 0.0f; for (size_t i = 1; i < route.size(); ++i) len += glm::distance(glm::vec3(route[i]), glm::vec3(route[i - 1]));
                log::infof("[drive] the route through %s: %zu points, %.0f m, from (%.1f, %.1f, %.1f)", drv, route.size(), double(len), route[0].x, route[0].y, route[0].z);
            } else if (drv && !route.empty() && placed) {
                // (the route's point nearest the car, never back)
                for (size_t k = ri, e = std::min(route.size(), ri + 40); k < e; ++k)
                    if (glm::distance(glm::vec2(route[k].x, route[k].z), glm::vec2(p.x, p.z)) < glm::distance(glm::vec2(route[ri].x, route[ri].z), glm::vec2(p.x, p.z))) ri = k;
                const float off = glm::distance(glm::vec2(route[ri].x, route[ri].z), glm::vec2(p.x, p.z));
                const float dy = p.y - route[ri].y;
                // ([jx 2026-12-11] put far from where the player stood, the car fell through ground that was not loaded
                //  yet - and fell for the rest of the run. Under its route by 25 m: put back on it, as often as it takes.)
                if (dy < -25.0f) {
                    const size_t a = std::min(ri, route.size() - 4);
                    const glm::vec2 t = glm::normalize(glm::vec2(route[a + 3].x - route[a].x, route[a + 3].z - route[a].z));
                    physics_->vehicle_teleport(glm::vec3(route[a]) + glm::vec3(0.0f, 0.6f, 0.0f), std::atan2(-t.x, -t.y));
                    log::warnf("[drive] %s: the car fell %.0f m under its route at point %zu (the ground was not there yet) - put back on it", drv, double(-dy), a);
                    return;
                }
                if (ri > 2 && ri + 4 < route.size() && std::abs(J.st.velocity.y - vy_prev) > jolt) { jolt = std::abs(J.st.velocity.y - vy_prev); jolt_at = p; }
                vy_prev = J.st.velocity.y;
                // ([roads 2026-12-05] what stands in the way: rays forward from the bumper's height and the wheel's, 3 m;
                //  a face that is no floor is logged - where, which way it looks, how high over the route - once a second)
                {
                    static int next_wall = 0;
                    const glm::vec3 fw = glm::normalize(glm::vec3(f0.x, 0.0f, f0.z));
                    for (float up : { 0.35f, 0.7f }) {
                        if (frame_number_ < next_wall) break;
                        const PhysicsWorld::RayHit rh = physics_->raycast_static(p + fw * 1.8f + glm::vec3(0.0f, up - 0.4f, 0.0f), fw, 3.0f);
                        if (rh.hit && std::abs(rh.normal.y) < 0.6f) {
                            log::infof("[drive] a wall ahead: at (%.2f, %.2f, %.2f), %.1f m off, looking (%.2f, %.2f, %.2f), %.2f m over the route's surface, %.1f m/s",
                                       double(rh.position.x), double(rh.position.y), double(rh.position.z), double(rh.distance), double(rh.normal.x), double(rh.normal.y), double(rh.normal.z),
                                       double(rh.position.y - route[ri].y), double(sp));
                            next_wall = int(frame_number_) + 60;
                        }
                    }
                }
                if (frame_number_ % 6 == 0 && ri > 2 && ri + 4 < route.size()) { worst_off = std::max(worst_off, off); dy_min = std::min(dy_min, dy); dy_max = std::max(dy_max, dy); }
                const size_t look = std::min(route.size() - 1, ri + size_t(1.5f + (5.0f + sp * 0.4f) / 3.0f));      // (a short look: on a ramp 4.6 m wide a long one cuts the bends)
                const glm::vec2 f2 = glm::normalize(glm::vec2(f0.x, f0.z));
                const glm::vec2 to = glm::normalize(glm::vec2(route[look].x - p.x, route[look].z - p.z) + glm::vec2(1e-6f, 0.0f));
                steer_in = glm::clamp(std::atan2(f2.x * to.y - f2.y * to.x, glm::dot(f2, to)) * 2.5f, -1.0f, 1.0f);
                const bool own = g_route_speeds && drv_name.rfind("file:", 0) == 0;
                float top = own ? 90.0f : throttle * 30.0f; const float brake = own ? 8.0f : 2.5f;
                for (size_t k = ri; k < std::min(route.size(), ri + 30); ++k) top = std::min(top, std::sqrt(route[k].w * route[k].w + 2.0f * brake * 3.0f * float(k - ri)));
                top = std::min(top, std::sqrt(2.0f * 2.5f * std::max(3.0f * float(route.size() - 1 - ri) - 4.0f, 0.0f)));      // (to a stop at its end)
                const bool end = ri + 3 >= route.size();
                if (end) top = 0.0f;
                const bool pass=drv_name.rfind("road:bruna",0)==0;
                if (end && pass && sp<3.f) { hand=1.f; steer_in=0.f; } // hold on the downhill grade
                throttle = sp < top ? 1.0f : (sp > top + 1.5f ? -0.6f : 0.0f);
                if (own) {      // (its foot takes a fifth of a second: the route's speeds go by steps of three metres, and its brake lamps flickered with them)
                    static float foot = 0.0f;
                    foot += (glm::clamp((top - sp) * 0.6f, -0.8f, 1.0f) - foot) * std::min(1.0f, dt * 5.0f);
                    throttle = foot < 0.0f && foot > -0.06f ? 0.0f : foot;
                }
                // VIBE_TEST_DRIVE_GO=<frame>: it stands on its brake till then (how long the ground under it takes to come in differs from run to run; a film's cameras go by frames)
                static const long go = std::getenv("VIBE_TEST_DRIVE_GO") ? std::atol(std::getenv("VIBE_TEST_DRIVE_GO")) : 0;
                // (put down before the road there had come in, it hung in the hill, was pushed out through it, scratched, or stayed wedged and set off seconds late:
                //  in the last 480 frames it is put on its route's start again, as new, until it stands on its four wheels there; the frames take their time meanwhile, so what is on its way comes in)
                static bool stands = false; static int puts = 0;
                if (const long left = go - long(frame_number_); go > 0 && left > 0 && left <= 480 && ri < 3 && !stands) {
                    if (left % 60 == 0) {
                        const glm::vec2 t = glm::normalize(glm::vec2(route[3].x - route[0].x, route[3].z - route[0].z));
                        sys<CarCrashSys>().car_damage_reset(J);
                        physics_->vehicle_service(); physics_->vehicle_teleport(glm::vec3(route[0]) + glm::vec3(0.0f, 0.6f, 0.0f), std::atan2(-t.x, -t.y));
                        physics_->vehicle_state(J.st); J.body_prev = J.st.body; ++puts;
                    } else if (left % 60 == 1) {
                        stands = J.st.wheel_contact[0] && J.st.wheel_contact[1] && J.st.wheel_contact[2] && J.st.wheel_contact[3] && std::abs(dy) < 0.2f && sp < 0.3f;
                        log::infof("[drive] put down %d time(s): %s, the body %.2f m over the route", puts, stands ? "it stands on its wheels" : "it does not stand yet", double(dy));
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(35));
                }
                if (long(frame_number_) < go) { throttle = 0.0f; hand = 1.0f; }
                // VIBE_LOG_DRIVE_ROAD=1: every frame of a VIBE_TEST_DRIVE, what each wheel has under it - the solid surface against the ground as it is laid
                // (car_ground), how far the wheel is over it, its spring; and the body's height and its speed up and down, the frame's time, the seat view's eye (its height, nod and roll). Where a car is thrown up, this says by what.
                static const bool under = std::getenv("VIBE_LOG_DRIVE_ROAD") != nullptr;
                if (under) {
                    char b[300]; int n = std::snprintf(b, sizeof(b), "[under] %.2f %.2f body %.3f vy %.3f v %.1f dt %.4f eye %.4f nod %.5f roll %.5f", double(p.x), double(p.z), double(dy), double(J.st.velocity.y), double(sp), double(dt), double(J.cam_pos.y - p.y), double(player_.pitch), double(J.view_roll));
                    for (int w = 0; w < 4; ++w) {
                        const glm::vec3 q(J.st.wheel[w][3]); const float fh = sys<CarGroundSys>().car_ground(q.x, q.z);
                        const PhysicsWorld::RayHit rh = physics_->raycast_static(q + glm::vec3(0.0f, 0.4f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 3.0f);
                        n += std::snprintf(b + n, sizeof(b) - size_t(n), " | %.3f %.3f %.3f %d", rh.hit ? double(rh.position.y - fh) : 9.0, double(q.y - fh), double(J.st.suspension[w]), int(J.st.wheel_contact[w]));
                    }
                    log::infof("%s", b);
                    static float sp0 = 0.0f;
                    std::vector<std::string> walls; physics_->vehicle_debug_walls(walls);      // (what its body met from the side since the last frame)
                    for (const std::string& t : walls) log::infof("[under] frame %llu, %.1f -> %.1f m/s: %s", static_cast<unsigned long long>(frame_number_), double(sp0), double(sp), t.c_str());
                    sp0 = sp;
                }
                if (frame_number_ % 60 == 0)
                    log::infof("[drive] at (%.1f, %.1f, %.1f) point %zu of %zu, %.2f m off the route, body %.2f m over its surface, %.1f m/s, on line %d", p.x, p.y, p.z, ri, route.size(), double(off), double(dy), double(sp), highway::on_line(p.x, p.z, p.y));
                // ([marks 2026-12-05] the last of the routes on a dirt road (dirt_route): the car stays standing at its end - the ruts behind it are looked at)
                static bool held = false;
                if (end && sp < 0.5f && !done && !held) {
                    std::vector<glm::vec4> tmp;
                    if (drv_list.empty() && (pass || dirt_route(drv_name, tmp))) held = true;
                    else route.clear();          // (the next one, if there is one)
                    log::infof("[drive] done with %s: the worst %.2f m off the route; the body %.2f .. %.2f m over its surface; the worst jolt %.2f m/s in a frame at (%.1f, %.1f, %.1f)", drv, double(worst_off), double(dy_min), double(dy_max), double(jolt), double(jolt_at.x), double(jolt_at.y), double(jolt_at.z));
                }
            } else
            if (highway::nearest(p.x, p.z, 300.0f, d, h, s)) {
                glm::vec3 tp; glm::vec2 td;
                const glm::vec2 f2 = glm::normalize(glm::vec2(f0.x, f0.z));
                // (the way round it already faces)
                static float way = 0.0f;
                if (way == 0.0f && highway::point_along(s, tp, td)) way = glm::dot(td, f2) >= 0.0f ? 1.0f : -1.0f;
                if (highway::point_along(s + way * (12.0f + sp * 0.9f), tp, td)) {
                    td *= way;
                    const glm::vec2 lane = glm::vec2(tp.x, tp.z) + glm::vec2(-td.y, td.x) * 1.8f;
                    const glm::vec2 to = glm::normalize(lane - glm::vec2(p.x, p.z));
                    steer_in = glm::clamp((f2.x * to.y - f2.y * to.x) * 3.0f, -1.0f, 1.0f);
                }
            }
            if (!(drv && placed && !route.empty())) {      // (VIBE_TEST_DRIVE has set its own)
                float top = throttle * 30.0f;
                // VIBE_TEST_JEEP_STEPS="<km/h>:<s>,<km/h>:<s>,...": the speed held in steps, one after the other
                // (the last is kept) - e.g. "0:8,50:12,100:16" for the sound mix at idle, 50 and 100 km/h.
                if (static const char* st = std::getenv("VIBE_TEST_JEEP_STEPS"); st) {
                    static float t_steps = 0.0f; static int last_step = -1;
                    t_steps += dt;
                    float acc = 0.0f, kmh = 0.0f, secs = 0.0f; int idx = 0, n = 0;
                    for (const char* q = st; *q && std::sscanf(q, "%f:%f%n", &kmh, &secs, &n) == 2; q += n, q += (*q == ',') ? 1 : 0, ++idx) {
                        top = kmh / 3.6f;
                        if (t_steps < (acc += secs)) break;
                    }
                    if (idx != last_step) { last_step = idx; log::infof("[sound-mix] step %d: %.0f km/h held (now %.0f km/h)", idx, double(top * 3.6f), double(sp * 3.6f)); }
                }
                throttle = sp < top ? 1.0f : (sp > top + 2.0f ? -0.3f : 0.0f);
            }
        }
    }

    // VIBE_TEST_KEYS="<s>:<keys>;<s>:<keys>;...": THE PLAYER'S OWN KEYS, by the clock (seconds at the wheel; with
    // VIBE_TEST_JEEP=0,0, which puts the driver in). From each <s> on the keys named are held: W throttle, S brake /
    // reverse, A left, D right, H the handbrake (space), B the boost (shift); "-" none. They are turned into the
    // pedal, the wheel and the handbrake exactly as the keyboard's are (the lines above), so everything that stands
    // between a key and the car - the eased throttle, traction control, the steering's limit - is in the way as it
    // is for a player. What a test shows with this is what a player gets. The log says twice a second what the car does.
    if (static const char* tk = std::getenv("VIBE_TEST_KEYS"); tk) {      // VIBE_TEST_KEYS="<s>:<keys>;...": the player's own keys by the clock (W S A D, H handbrake, B boost), through the keyboard's own path
        static float tt = 0.0f, lt = 0.0f;
        tt += dt;
        const char* now = "-";
        for (const char* q = tk; q && *q;) {
            const float s = float(std::atof(q));
            const char* c = std::strchr(q, ':');
            if (!c) break;
            if (tt >= s) now = c + 1;
            q = std::strchr(c, ';');
            if (q) ++q;
        }
        bool kw = false, ks = false, ka = false, kd = false, kh = false, kb = false;
        bool kx = false;
        for (const char* q = now; *q && *q != ';'; ++q) {
            kw |= *q == 'W'; ks |= *q == 'S'; ka |= *q == 'A'; kd |= *q == 'D'; kh |= *q == 'H'; kb |= *q == 'B'; kx |= *q == 'X';
            if (*q >= '0' && *q <= '3') J.cam_mode = *q - '0';      // ([carsnd 2026-12-12] a digit: that view - 3 the driver's seat, 0..2 the chase views)
        }
        if (kx) { g_test_left = true; jeep_use(true); return; }      // ([carsnd] X: out of the car at once - its engine runs down)
        throttle = (kw ? 1.0f : 0.0f) - (ks ? 1.0f : 0.0f);
        steer_in = (kd ? 1.0f : 0.0f) - (ka ? 1.0f : 0.0f);
        hand = kh ? 1.0f : 0.0f;
        in.sprint = kb;
        if (tt - lt >= 0.5f) {
            lt = tt;
            const glm::vec3 f0 = -glm::vec3(J.st.body[2]);
            const float vf = glm::dot(J.st.velocity, f0);
            log::infof("[keys] %.1f s: keys %.*s -> %.0f km/h (%.1f m/s forwards, %.1f sideways), gear %d, %.0f rpm, rear tread %.1f / %.1f m/s, front %.1f / %.1f, slip %.2f %.2f %.2f %.2f, burnout %d, eased to %.2f",
                       double(tt), int(std::strcspn(now, ";")), now, double(glm::length(J.st.velocity) * 3.6f), double(vf), double(glm::dot(J.st.velocity, glm::normalize(glm::vec3(J.st.body[0])))), J.st.gear, double(J.st.rpm),
                       double(J.st.wheel_spin[2] * J.wheel_radius), double(J.st.wheel_spin[3] * J.wheel_radius), double(J.st.wheel_spin[0] * J.wheel_radius), double(J.st.wheel_spin[1] * J.wheel_radius),
                       double(J.st.wheel_slip[0]), double(J.st.wheel_slip[1]), double(J.st.wheel_slip[2]), double(J.st.wheel_slip[3]), J.burnout ? 1 : 0, double(J.tc));
        }
    }
    // VIBE_TEST_JEEP_LIFT=<s>: after <s> seconds at the wheel, the foot off the throttle (tests: the change up on lifting off).
    if (static const char* lf = std::getenv("VIBE_TEST_JEEP_LIFT"); lf) {
        if (!std::getenv("VIBE_TEST_JEEP_SKID") && !std::getenv("VIBE_TEST_JEEP_TURN")) J.test_t += dt;
        if (J.test_t > float(std::atof(lf))) throttle = 0.0f;
    }
    // VIBE_TEST_JEEP_SKID=<s>: after <s> seconds at the wheel, full lock and the handbrake (tests).
    if (static const char* sk = std::getenv("VIBE_TEST_JEEP_SKID"); sk) {
        J.test_t += dt;
        if (J.test_t > float(std::atof(sk))) { hand = 1.0f; steer_in = 1.0f; throttle = 0.0f; }
    }
    // VIBE_TEST_JEEP_TURN=<s>: after <s> seconds at the wheel, full lock, the throttle held (tests: how hard it corners).
    if (static const char* tn = std::getenv("VIBE_TEST_JEEP_TURN"); tn) {
        if (!std::getenv("VIBE_TEST_JEEP_SKID")) J.test_t += dt;
        if (J.test_t > float(std::atof(tn))) {
            steer_in = 1.0f; throttle = 0.6f;
            if (frame_number_ % 12 == 0)
                log::infof("[jeep] turn: %.0f km/h, %.2f g across, steer %.2f", double(glm::length(J.st.velocity) * 3.6f),
                           double(glm::length(glm::cross(J.st.angular_velocity, J.st.velocity)) / 9.81f), double(J.steer));
        }
    }
    // VIBE_TEST_JEEP_PERF=1: how the car goes, as numbers (tests; with VIBE_TEST_JEEP_AT on a long
    // straight). From rest: full throttle straight on until 100 km/h ("0-100 in"); then held at
    // 60 km/h for two seconds; then full lock with the throttle held for four seconds (the most
    // sideways g, the body's most roll); then the brakes to a stop (100-0 is not measured: from 60).
    vibe::fn_part([&] {
    if (static const bool perf = std::getenv("VIBE_TEST_JEEP_PERF") != nullptr; perf) {
        static int phase = 0; static float t = 0.0f, g_max = 0.0f, roll_max = 0.0f, g_lat = 0.0f, g_sum = 0.0f, g_n = 0.0f; static glm::vec3 v_was(0.0f);
        {   // (the sideways acceleration: the change of the velocity across the car, smoothed over a fifth of a second)
            const glm::vec3 a = dt > 0.0f ? (J.st.velocity - v_was) / dt : glm::vec3(0.0f);
            v_was = J.st.velocity;
            const glm::vec3 rgt = glm::normalize(glm::vec3(J.st.body[0]));
            g_lat += (std::abs(glm::dot(a, rgt)) / 9.81f - g_lat) * std::min(1.0f, dt / 0.2f);
        }
        const float sp = glm::length(J.st.velocity);
        t += dt; hand = 0.0f;
        {   // (along the road, in its right-hand lane, as the autopilot of VIBE_TEST_JEEP=<t>,9 steers: it stays on asphalt)
            steer_in = 0.0f;
            glm::vec2 f2(-J.st.body[2].x, -J.st.body[2].z);
            f2 = glm::length(f2) > 1e-3f ? glm::normalize(f2) : glm::vec2(0.0f, -1.0f);
            // (VIBE_TEST_JEEP_PERF=2: on open ground - straight on the way it faced at the start, and a steady
            //  full lock to the right in the third part instead of left and right)
            static const int pmode = std::atoi(std::getenv("VIBE_TEST_JEEP_PERF"));
            static glm::vec2 h0(0.0f);
            if (h0 == glm::vec2(0.0f)) h0 = f2;
            if (pmode == 2) steer_in = glm::clamp((f2.x * h0.y - f2.y * h0.x) * 4.0f, -1.0f, 1.0f);
            else {
            const glm::vec3 p(J.st.body[3]);
            float d = 0.0f, h = 0.0f, s = 0.0f;
            static float way = 0.0f;
            glm::vec3 tp; glm::vec2 td;
            if (highway::nearest(p.x, p.z, 300.0f, d, h, s)) {
                if (way == 0.0f && highway::point_along(s, tp, td)) way = glm::dot(td, f2) >= 0.0f ? 1.0f : -1.0f;
                if (highway::point_along(s + way * (12.0f + sp * 0.9f), tp, td)) {
                    td *= way;
                    const glm::vec2 to = glm::normalize(glm::vec2(tp.x, tp.z) + glm::vec2(-td.y, td.x) * 1.8f - glm::vec2(p.x, p.z));
                    steer_in = glm::clamp((f2.x * to.y - f2.y * to.x) * 3.0f, -1.0f, 1.0f);
                }
            }
            }
        }
        if (phase == 0 && std::atoi(std::getenv("VIBE_TEST_JEEP_PERF")) == 2 && sp * 3.6f >= 60.0f) { phase = 1; t = 3.0f; }      // (on open ground: only up to 60, and a second there - the room is the apron's)
        if (phase == 0) { throttle = 1.0f; if (sp * 3.6f >= 100.0f) { log::infof("[jeep] perf: %s 0-100 km/h in %.2f s", J.dir.c_str(), double(t)); phase = 1; t = 0.0f; } else if (t > 30.0f) { log::infof("[jeep] perf: %s 0-100 not reached in 30 s (%.0f km/h)", J.dir.c_str(), double(sp * 3.6f)); phase = 1; t = 0.0f; } }
        else if (phase == 1) { throttle = sp * 3.6f > 62.0f ? -0.6f : (sp * 3.6f < 58.0f ? 0.7f : 0.25f); if (t > 4.0f) { phase = 2; t = 0.0f; } }
        else if (phase == 2) {
            steer_in = (std::atoi(std::getenv("VIBE_TEST_JEEP_PERF")) == 2 || std::fmod(t, 2.4f) < 1.2f) ? 1.0f : -1.0f; throttle = 0.45f;      // (full lock one way, then the other, 1.2 s each: it stays on the road)
            if (t > 0.8f) {
                g_max = std::max(g_max, g_lat); if (t > 2.0f) { g_sum += g_lat; g_n += 1.0f; }
                roll_max = std::max(roll_max, std::abs(std::asin(glm::clamp(J.st.body[0].y, -1.0f, 1.0f))));
            }
            if (t > 4.8f) { log::infof("[jeep] perf: %s full lock %s from 60 km/h: up to %.2f g sideways (%.2f g on average over the last 2.8 s), body roll up to %.1f deg, %.0f km/h at the end", J.dir.c_str(), std::atoi(std::getenv("VIBE_TEST_JEEP_PERF")) == 2 ? "to the right" : "left and right", double(g_max), double(g_sum / std::max(g_n, 1.0f)), double(glm::degrees(roll_max)), double(sp * 3.6f)); phase = 3; t = 0.0f; }
        } else { throttle = sp > 0.5f ? -1.0f : 0.0f; }
    }
    });
    // VIBE_TEST_JEEP_RUN=<seconds>[,<pedal>[,<steer>]]: from rest, the pedal (1) held for so long, straight on (or the
    // steering given); the log says twice a second for the first 8 s, then every 2.5 s: the speed, the engine, the
    // gear, how much faster than the road the driven tyres run (m/s) and their slip ratio, the throttle the
    // traction control leaves, the slope under the car; and at the end 0-100 km/h, the top speed, the distance, the
    // height gained. With VIBE_TEST_JEEP (which puts the driver in) and VIBE_TEST_JEEP_AT.
    vibe::fn_part([&] {
    if (static const char* rn = std::getenv("VIBE_TEST_JEEP_RUN"); rn) {
        static float secs = 30.0f, ped = 1.0f, str = 99.0f; static bool parsed = false;
        if (!parsed) { parsed = true; std::sscanf(rn, "%f,%f,%f", &secs, &ped, &str); }
        static float t = 0.0f, next = 0.0f, v_top = 0.0f, t100 = -1.0f, slip_max = 0.0f, y0 = 0.0f, pitch_max = 0.0f; static glm::vec3 p0(0.0f); static bool done = false, begun = false;
        const float sp = glm::length(J.st.velocity);
        const float vf = glm::dot(J.st.velocity, -glm::vec3(J.st.body[2]));
        if (!begun) { begun = true; p0 = glm::vec3(J.st.body[3]); y0 = p0.y; }
        t += dt; hand = 0.0f;
        if (!done) {
            throttle = ped; if (str < 9.0f) steer_in = str;      // (no steering given: whatever VIBE_TEST_JEEP steers - 9 follows the course)
            v_top = std::max(v_top, sp);
            const bool front = J.tune.front_drive > 0.5f;
            float ss = 0.0f;
            for (int w = front ? 0 : 2; w < (front ? 2 : 4); ++w) ss = std::max(ss, std::abs(J.st.wheel_spin[w]) * J.wheel_radius - std::abs(vf));
            const float ratio = ss / std::max(std::abs(vf), 1.0f);
            if (t > 0.3f) slip_max = std::max(slip_max, ratio);
            const float pitch = glm::degrees(std::asin(glm::clamp(-J.st.body[2].y, -1.0f, 1.0f)));
            pitch_max = std::max(pitch_max, pitch);
            if (t100 < 0.0f && sp * 3.6f >= 100.0f) { t100 = t; log::infof("[run] %s: 0-100 km/h in %.2f s", J.dir.c_str(), double(t)); }
            if (t >= next) {
                next += t < 8.0f ? 0.5f : 2.5f;
                log::infof("[run] %s %5.1f s: %6.1f km/h, %4.0f rpm, gear %d, driven tyres %+.1f m/s past the road (slip ratio %.2f), throttle left %.2f, nose up %.1f deg, wheels down %d%d%d%d", J.dir.c_str(), double(t), double(vf * 3.6f),
                           double(J.st.rpm), J.st.gear, double(ss), double(ratio), double(J.tc), double(pitch), int(J.st.wheel_contact[0]), int(J.st.wheel_contact[1]), int(J.st.wheel_contact[2]), int(J.st.wheel_contact[3]));
            }
            if (t > secs) {
                done = true;
                const glm::vec3 p1(J.st.body[3]);
                log::infof("[run] %s: 0-100 km/h %s, top speed %.0f km/h, %.0f m driven, %.1f m climbed, steepest nose-up %.1f deg, most slip ratio after the first 0.3 s %.2f", J.dir.c_str(),
                           t100 > 0.0f ? (std::to_string(t100).substr(0, 5) + " s").c_str() : "not reached", double(v_top * 3.6f), double(glm::distance(glm::vec2(p0.x, p0.z), glm::vec2(p1.x, p1.z))), double(p1.y - y0), double(pitch_max), double(slip_max));
            }
        } else throttle = sp > 0.5f ? -1.0f : 0.0f;
    }
    });
    // VIBE_TEST_JEEP_FLIP=<s>: after <s> seconds at the wheel the car is thrown over - a blow up
    // under its left side (tests: the chase view in a roll, VIBE_LOG_JEEP_CAM).
    if (static const char* fl = std::getenv("VIBE_TEST_JEEP_FLIP"); fl) {
        static float ft = 0.0f; static bool done = false;
        ft += dt;
        if (!done && ft > float(std::atof(fl))) {
            done = true;
            const glm::vec3 com(J.st.body * glm::vec4(0.0f, J.tune.com_height, 0.0f, 1.0f));
            physics_->vehicle_impulse(glm::vec3(0.0f, J.tune.mass * 6.5f, 0.0f), com - glm::normalize(glm::vec3(J.st.body[0])) * 0.9f);
            log::infof("[jeep] test: thrown over at %.0f km/h", double(glm::length(J.st.velocity) * 3.6f));
        }
    }
    const glm::vec3 fwd = -glm::vec3(J.st.body[2]);
    const float v_fwd

 = glm::dot(J.st.velocity, fwd), speed = glm::length(J.st.velocity);
    // A BURNOUT: the handbrake (space) and the throttle together from a standstill. The front
    // brakes hold the car, the rear wheels spin under full power - the engine screams, the rear
    // tyres smoke and squeal (jeep_marks, car_tyre_audio). Let go of the handbrake with the
    // throttle still down and it launches. Held until the handbrake is let go; at speed the
    // handbrake is the handbrake (a slide). VIBE_TEST_BURNOUT=<s0>,<s1>[,<steer>[,<hold>]]: held from s0 to s1
    // seconds at the wheel, the throttle down until <hold> (4) s after, the wheel at <steer> (-1..1; with a
    // long hold: round and round on the power) (tests).
    // VIBE_TEST_DONUT=<s0>,<s1>[,<steer>]: from s0 to s1 seconds at the wheel the throttle is down and the wheel at <steer>
    // (1: full lock), and nothing eases the throttle (as with the handbrake, but without its brakes): the car goes round
    // and round on the power, its rear tyres spinning (tests: a doughnut's smoke. A player's foot is eased - see
    // THE MUSCLE CAR'S RIGHT FOOT below - so this is a staged thing, not something the keys do).
    bool donut_now = false;
    if (static const char* td = std::getenv("VIBE_TEST_DONUT"); td) {
        static float s0 = 1.0f, s1 = 12.0f, st = 1.0f, tt = 0.0f; static bool rd = false;
        if (!rd) { rd = true; std::sscanf(td, "%f,%f,%f", &s0, &s1, &st); }
        tt += dt;
        donut_now = tt > s0 && tt < s1;
        hand = 0.0f; throttle = donut_now ? 1.0f : 0.0f; steer_in = donut_now ? st : 0.0f;
        if (static float lt = 0.0f; tt - lt > 0.5f && tt < s1 + 3.0f) {
            lt = tt;
            log::infof("[jeep] doughnut test %.1f s: %.1f km/h, %.0f rpm, gear %d, rear wheels %.1f / %.1f rad/s, heading %.0f deg", double(tt), double(speed * 3.6f), double(J.st.rpm), J.st.gear,
                       double(J.st.wheel_spin[2]), double(J.st.wheel_spin[3]), double(glm::degrees(std::atan2(fwd.x, -fwd.z))));
        }
    }
    // A DOUGHNUT ON THE KEYS (2026-12-04; the owner wants to SEE the tyre smoke in play, and a doughnut is what makes
    // most of it): the handbrake, the throttle AND the wheel hard over, from all but a standstill. Until now that was
    // a standing burnout with the wheels turned - the front brakes held the car and it did not go round. Now, with
    // the wheel over, the brakes are off and nothing eases the throttle (exactly what VIBE_TEST_DONUT stages): the
    // rear steps out and the car goes round on the power for as long as the three are held. Let the wheel go and it
    // is a burnout again (if it stands) or a slide. Nothing else of the handling is touched: the handbrake with the
    // throttle and the wheel straight is the burnout it was, the throttle alone is eased as it was.
    {
        static bool on = false;
        const bool keys = hand > 0.5f && throttle > 0.05f && std::abs(steer_in) > 0.5f;
        if (!keys) on = false;
        else if (!on && speed < 3.0f) on = true;
        if (on) { donut_now = true; hand = 0.0f; }
    }
    {
        static const char* tb = std::getenv("VIBE_TEST_BURNOUT");
        if (tb) {
            static float s0 = 1.0f, s1 = 4.0f, tt = 0.0f, st = 0.0f, hold = 4.0f; static bool rd = false;
            if (!rd) { rd = true; std::sscanf(tb, "%f,%f,%f,%f", &s0, &s1, &st, &hold); }
            tt += dt;
            hand = (tt > s0 && tt < s1) ? 1.0f : 0.0f; throttle = (tt > s0 && tt < s1 + hold) ? 1.0f : 0.0f; steer_in = st;
            if (static float lt = 0.0f; tt - lt > 0.5f && tt < s1 + 5.0f) {
                lt = tt;
                log::infof("[jeep] burnout test %.1f s: %s, %.1f km/h, %.0f rpm, gear %d, rear wheels %.1f / %.1f rad/s, front %.1f / %.1f, squeal %.2f, puffs %zu",
                           double(tt), J.burnout ? "burnout" : "-", double(speed * 3.6f), double(J.st.rpm), J.st.gear, double(J.st.wheel_spin[2]), double(J.st.wheel_spin[3]),
                           double(J.st.wheel_spin[0]), double(J.st.wheel_spin[1]), double(J.squeal), J.puffs.size());
            }
        }
        const bool want = hand > 0.5f && throttle > 0.05f;
        if (!want) J.burnout = false;
        else if (!J.burnout && std::abs(v_fwd) < 3.0f) J.burnout = true;
    }
    // VIBE_TEST_REVERSE=1 (with VIBE_TEST_JEEP): five seconds in reverse (from 12 s: the driver is in his seat by then), then full ahead; the log
    // says every tenth of a second how fast it goes, whether it brakes, and the gear.
    if (static const bool tr = std::getenv("VIBE_TEST_REVERSE") != nullptr; tr) {
        static float tt = 0.0f, lt = -1.0f;
        tt += dt;
        throttle = tt < 12.0f ? 0.0f : tt < 17.0f ? -1.0f : 1.0f; steer_in = 0.0f;
        if (tt > 12.0f && tt < 21.0f && tt - lt >= (tt > 16.9f && tt < 18.2f ? 0.0f : 0.25f)) {
            lt = tt;
            log::infof("[jeep] reverse test %.1f s: %+.2f m/s, brake %d, gear %d, %.0f rpm", double(tt), double(v_fwd), J.brake_in > 0.05f ? 1 : 0, J.st.gear, double(J.st.rpm));
        }
    }
    const auto wheel_input=driving_wheel::read(window_->handle(),physics_->vehicle_rack_torque(),dt);
    if (wheel_input.active) {
        steer_in=wheel_input.steer;
        if (wheel_input.gas>0) throttle=wheel_input.gas;
    }
    // Service the local car in place. The normal damage generation also
    // publishes the restored panels, wheels and glass to other players.
    if (!J.net_owner && !sys<CarSeatsSys>().car_entry_busy()) {
        auto& visit=cars_x_->garage_visit;
        const auto* shop=places::home().find(garage::place);
        if (!shop) visit={};
        else {
            const auto offset=glm::vec3(J.st.body[3])-shop->at;
            if (visit.step(&J,offset,J.st.body[1].y,fwd.x,speed,throttle,dt)) {
                auto* damage=cdmg_ ? cdmg_->car(J,false) : nullptr;
                const auto before=damage ? damage->st.lost : 0u;
                const float health=sys<CarCrashSys>().car_engine_health(J);
                sys<CarCrashSys>().car_damage_reset(J);
                physics_->vehicle_service();
                physics_->vehicle_state(J.st);
                J.body_prev=J.st.body;
                log::infof("[garage] %s serviced, lost parts %x -> %x, engine %.2f -> %.2f",
                    J.dir.c_str(),unsigned(before),damage ? unsigned(damage->st.lost):0u,
                    double(health),double(sys<CarCrashSys>().car_engine_health(J)));
            }
            if (visit.phase==garage::Phase::Service) hand=1.f;
        }
    }
    float forward = throttle, brake = wheel_input.brake;
    // THE OTHER WAY: BRAKE TO A STOP, THEN GO (2026-12-02, the owner: "when reversing and then
    // accelerating I see brake lights flashing and accelerating is difficult. Only after a while").
    // Rolling back with the pedal down the car braked - but only down to 1.2 m/s, where the brake
    // was let go with the car still rolling back and the drive cut for the change of gear: its
    // speed then hung about that very 1.2 m/s, the brake coming on and off with every frame that
    // crossed it. Now it is one decision, held: the brake stays on until the car all but stands
    // (0.3 m/s), and under 2 m/s the box is already told which way it will go (a breath of
    // throttle that way: the automatic changes R <-> 1 on the sign), so the gear is in and the
    // clutch home by the time it stands. VIBE_OLD_REVERSE=1: as before.
    static const bool old_rev = std::getenv("VIBE_OLD_REVERSE") != nullptr;
    if (old_rev) {
        if (throttle < -0.05f && v_fwd > 1.2f) { brake = -throttle; forward = 0.0f; }
        else if (throttle > 0.05f && v_fwd < -1.2f) { brake = throttle; forward = 0.0f; }
    } else {
        if (throttle < -0.05f && v_fwd > 1.2f) J.dir_brake = -1;
        else if (throttle > 0.05f && v_fwd < -1.2f) J.dir_brake = 1;
        if (J.dir_brake > 0 && (throttle <= 0.05f || v_fwd > -0.3f)) J.dir_brake = 0;
        if (J.dir_brake < 0 && (throttle >= -0.05f || v_fwd < 0.3f)) J.dir_brake = 0;
        if (J.dir_brake != 0) {
            brake = std::abs(throttle);
            forward = std::abs(v_fwd) < 2.0f ? 0.02f * float(J.dir_brake) : 0.0f;
        }
    }
    // Speed and lateral slip limit the requested angle. Test scripts
    // and autopilots that replaced the axis retain the key ramp.
    const car_response::SteeringInput driver{steer_in,steering.analog && steer_in==steering.value};
    static const bool old_lock = std::getenv("VIBE_OLD_KEY_LOCK") != nullptr;
    const bool cage=physics_->vehicle_is_cage();
    const auto* axis=cage && !wheel_input.active && !old_lock && !g_car_tune_old ? &driver:nullptr;
    float applied_steer=0;
    if (wheel_input.active) {
        J.steer=applied_steer=wheel_input.steer;
    } else if (axis) {
        // The cage owns the rack. Mirror the last simulated angle for diagnostics.
        J.steer=-J.st.steer/std::max(J.tune.max_steer,.1f);
    } else {
        // Rigid vehicles and the original handling options take a direct angle.
        const float across=glm::dot(J.st.velocity,glm::vec3(J.st.body[0]));
        const bool brush=cage && (J.tune.tyre_model<0 ? tyre::use_brush():J.tune.tyre_model>0);
        const auto kl=car_response::steering_lock(J.tune,driver,J.steer_hold,dt,v_fwd,across,
                                                   brush ? cage_car::brush_peak_angle(J.tune):0.f);
        float limit=cage_car::key_lock(kl);
        if (old_lock) {
            const float lock=std::atan(kl.wheelbase*kl.a_grip/std::max(speed*speed,1.f))+
                             glm::mix(.035f,.085f,kl.held_ramp);
            limit=glm::clamp(lock/std::max(kl.max_steer,.1f),.05f,1.f);
        }
        const float want=steer_in*limit;
        if (g_car_tune_old) {
            const float rate=2.6f/(1.f+speed/25.f)*(std::abs(want)<std::abs(J.steer) ? 2.f:1.f);
            J.steer+=glm::clamp(want-J.steer,-dt*rate,dt*rate);
            applied_steer=J.steer;
        } else {
            const auto turn=car_response::rack_motion(J.steer,want,kl.speed,kl.slip,dt);
            J.steer=turn.end;
            applied_steer=turn.mean;
        }
    }
    // Traction control, as every such car has: when a driven wheel spins (its slip past where
    // a tyre grips best) the throttle is eased until it bites again. Without it full throttle
    // in a low gear spun the rear wheels, and a spinning tyre holds nothing sideways: the
    // car stepped out on a straight road. The handbrake turns it off (a slide is asked for).
    vibe::fn_part([&] {
    {
        float slip = 0.0f;
        for (int w = 0; w < 4; ++w)
            if (J.st.wheel_contact[w] && (w >= 2 || J.tune.front_drive > 0.05f)) slip = std::max(slip, J.st.wheel_slip[w]);
        // (2026-12-04: a WHEELSPIN is a driven wheel turning faster than the road - read from its spin, not from
        //  wheel_slip, which counts a tyre sliding sideways as well: the tyre before the brush tyre reports some of that
        //  on the front wheels at any speed, and the saloon's throttle was held at 43 % from 100 km/h on - 23 s to
        //  160 where it takes 12; and a car sliding through a bend had its power taken away as if it spun its wheels.
        //  VIBE_OLD_TC=1: as before.)
        static const bool old_tc = std::getenv("VIBE_OLD_TC") != nullptr;
        if (!old_tc) {
            slip = 0.0f;
            for (int w = 0; w < 4; ++w)
                if (J.st.wheel_contact[w] && (w >= 2 ? J.tune.front_drive < 0.95f : J.tune.front_drive > 0.05f))
                    slip = std::max(slip, traction::spin_slip(J.st.wheel_spin[w], rolling_radius(J.st,w,J.wheel_radius), v_fwd));
        }
        // (2026-12-03: the muscle car has none worth the name - its wheels may spin twice as far before it eases, and it eases less)
        const bool loose = J.rear_lift > 0.0f && J.tune.front_drive < 0.05f;
        float cut = (hand > 0.5f || donut_now || speed < 4.0f) ? 1.0f : traction::cut_for(slip, loose ? 0.50f : 0.22f, loose ? 1.2f : 2.2f, loose ? 0.65f : 0.40f);      // (from a standstill the wheels may spin: that is how it gets away)
        // THE MUSCLE CAR'S RIGHT FOOT (2026-12-04, the owner: "the muscle car has no grip at all, it only spins.
        // you only hear the engine at full revs"). What it was: 640 Nm x 2.52 x 3.55 is 16 kN at the rear tyres,
        // which hold 8; under 4 m/s nothing eased the throttle at all, and above it only to 65 % - still more than
        // the tyres hold, in first, second AND third. So the wheels spun at the limiter, the box (which changes up
        // by the ROAD's speed) stayed in first, and the engine sat at 6000. Now the throttle is eased by how much
        // FASTER than the road the rear tyres run (their slip speed, m/s): they may run 1 m/s past it (more with
        // speed) - a chirp, the tail light - and from there the throttle comes off, down to 15 %: it
        // launches on a little wheelspin and hooks up. A key is all or nothing, so the pedal goes down over 0.45 s.
        // The handbrake turns it off (a slide asked for); a burnout is the handbrake's. VIBE_OLD_MUSCLE=1: as before.
        static const bool old_muscle = std::getenv("VIBE_OLD_MUSCLE") != nullptr;
        if (loose && !old_muscle) {
            float ss = 0.0f;
            for (int w = 2; w < 4; ++w) if (J.st.wheel_contact[w]) ss = std::max(ss, std::abs(J.st.wheel_spin[w]) * rolling_radius(J.st,w,J.wheel_radius) - std::abs(v_fwd));
            // (measured 2026-12-04 with room 2.2 + 0.06 v over 3: it sat at 4.5 m/s of slip, where the tyres have
            //  let go most of what they hold - 0-100 in 9.3 s. The tyres hold best under 1 m/s.)
            const float room = 1.0f + 0.03f * std::abs(v_fwd);
            cut = hand > 0.5f || donut_now ? 1.0f : glm::clamp(1.0f - (ss - room) / 1.6f, 0.15f, 1.0f);
            static float foot = 0.0f;
            foot = throttle > 0.05f ? std::min(1.0f, foot + dt / 0.45f) : 0.0f;
            if (forward > 0.0f && hand <= 0.5f && !donut_now) forward *= 0.30f + 0.70f * foot;
        }
        if (!old_tc) cut = traction::through_shift(cut, J.tc, J.st.shifting, J.st.clutch);
        J.tc += (cut - J.tc) * std::min(1.0f, dt * (cut < J.tc ? 30.0f : 6.0f));
        if (forward > 0.0f && !sys<RaceGameSys>().circuit_driver_controls()) forward *= J.tc;
    }
    });
    // Sample damage once for both the turbo impulse and the normal motor
    // input. This also updates the drivetrain before fitting each wheel.
    const float epow=sys<CarCrashSys>().car_engine_power(J);
    {   // The turbo boost: a push along the car while Sprint is held and the throttle is down.
        int down = 0;
        for (int w = 0; w < 4; ++w) down += J.st.wheel_contact[w] ? 1 : 0;
        static const bool kTestTurbo = std::getenv("VIBE_TEST_JEEP_TURBO") != nullptr;      // (tests: held all the time)
        const bool want_boost = (in.sprint || kTestTurbo) && !J.tune.electric && !northbank::is_formula(J.dir) &&
                                throttle > 0.05f && epow>0.f && !J.turbo_dry && J.turbo > 0.0f;
        J.boosting = want_boost;
        if (want_boost) {
            J.turbo = std::max(0.0f, J.turbo - dt / 3.2f);
            J.turbo_idle = 0.0f;
            if (J.turbo <= 0.0f) J.turbo_dry = true;
            if (down >= 2) {
                const glm::vec3 com(J.st.body * glm::vec4(0.0f, J.tune.com_height, 0.0f, 1.0f));
                physics_->vehicle_impulse(fwd * (J.tune.mass * 7.5f * dt * epow), com);
            }
            forward = std::max(forward, throttle);      // (no traction control in the way)
        } else {
            J.turbo_idle += dt;
            if (J.turbo_idle > 0.8f) J.turbo = std::min(1.0f, J.turbo + dt / 9.0f);
            if (J.turbo >= 0.25f) J.turbo_dry = false;
        }
    }
    // THE GROUND UNDER EACH WHEEL (2026-11-27, plan A): what the tyre stands on sets its share of the
    // grip and a drag (sand, mud and snow hold a car back). The road, a paved place, a bridge's deck:
    // 1, none. Off them the world's natural ground: sand by the water, snow in winter, rock and
    // scree where it is steep, else grass and dirt. Followed over ~0.15 s (a wheel crossing the
    // road's edge does not jerk the car). VIBE_LOG_CAR_SURFACE=1: every second, what each wheel is on.
    vibe::fn_part([&] {
    {
        static const char* kSurfName[5] = { "road", "grass", "sand", "snow", "rock" };
        static const float kGrip[5] = { 1.00f, 0.80f, 0.68f, 0.52f, 0.86f };
        static const float kDrag[5] = { 0.00f, 0.035f, 0.10f, 0.045f, 0.012f };
        const char* ov = std::getenv("VIBE_CAR_OFFROAD");
        const bool on = !g_car_tune_old && !(ov && ov[0] == '0');
        // VIBE_ROAD_RIDE=<share>: how uneven the roads are to the wheels (engine/road_ride.h; 0: smooth to the millimetre, as they were; default 1)
        static const float kRide = std::getenv("VIBE_ROAD_RIDE") ? float(std::atof(std::getenv("VIBE_ROAD_RIDE"))) : 1.0f;
        float grip[4], drag[4];
        PhysicsWorld::WheelFit fit[4]{};
        const auto* wheel_damage=cdmg_ ? cdmg_->car(J,false):nullptr;
        const bool cage_wheels=physics_->vehicle_is_cage();
        for (int w = 0; w < 4; ++w) {
            int kind = 0;
            float gravel=0.f, rough=0.f;
            if (on) {
                const glm::vec3 c(J.st.wheel[w][3]);
                const glm::vec3 g = c - glm::normalize(glm::vec3(J.st.body[1])) * rolling_radius(J.st,w,J.wheel_radius);
                const float nat = sector_roads::near_tubes().ground(g.x, g.z, world_ground_height(g.x, g.z, rt_.water_level, 9));
                // (a DIRT road - highway::on_dirt, the quarry's haul road - is compacted earth: it grips and rolls as
                //  rock does, kind 4, and is not "road": dust, no squeal, ruts for skid marks - below)
                const bool dirt = on_dirt_road(g.x, g.z);
                const bool hard = !dirt && paved_contact(g,nat);
                // (how even it is: a tunnel's road the most, then a paved place, the city's roads, a place's worn one)
                if (hard) rough = kRide * (sector_road_paved(g.x,g.z,g.y) ? (sector_roads::near_tubes().ground(g.x,g.z,1e6f) < 1e5f ? 0.45f : 1.10f) : highway::distance(g.x,g.z) < 6.0f ? 0.80f : 0.40f);
                if (dirt) kind = 4;
                else if (!hard) {
                    gravel=northbank::gravel_at(g.x,g.z);
                    const float hx = world_ground_height(g.x + 1.0f, g.z, rt_.water_level, 9) - nat;
                    const float hz = world_ground_height(g.x, g.z + 1.0f, rt_.water_level, 9) - nat;
                    const float ny = 1.0f / std::sqrt(1.0f + hx * hx + hz * hz);
                    kind = (nat < rt_.water_level + 1.8f) ? 2 : season_w_[3] > 0.5f ? 3 : ny < 0.80f ? 4 : 1;
                }
            }
            // Use the grit sound and loose chips on gravel. Its own
            // rolling resistance and grip are blended independently.
            J.surf_kind[w] = gravel>.5f ? 4:kind;
            const float k = std::min(1.0f, dt * 7.0f);
            J.surf_rough[w] += (rough - J.surf_rough[w]) * k;
            fit[w].rough = J.surf_rough[w];
            static const bool ray_wheels = std::getenv("VIBE_CAR_RAY_WHEELS") != nullptr;      // VIBE_CAR_RAY_WHEELS=1: wheels without a tyre's give or a weight, dampers without valves (to compare)
            fit[w].rolling = !ray_wheels;
            J.surf_grip[w] += (std::lerp(kGrip[kind],northbank::gravel_grip,gravel) - J.surf_grip[w]) * k;
            J.surf_drag[w] += (std::lerp(kDrag[kind],northbank::gravel_drag,gravel) - J.surf_drag[w]) * k;
            grip[w] = J.surf_grip[w]; drag[w] = J.surf_drag[w];
            fit[w].flat=sys<CarCrashSys>().car_tyre_flat(J,w);
            fit[w].loose=std::max(gravel,kind==1 ? .35f:kind==2 ? .66f:kind==4 ? .52f:0.f);
            if (kind==0 && env_)
                fit[w].water=std::clamp(std::max(env_->wet,env_->rain*1.5f),0.f,1.f);
            if (wheel_damage) {
                const auto& st=wheel_damage->st;
                fit[w].history=st.history[w];
                fit[w].gearbox=wheel_damage->running_gear.gearbox;
                fit[w].spoiler_loss=st.aero_damage(w>=2);
                fit[w].arch_rub=st.arch_contact(w,J.tune.wheel_pos[w],J.wheel_radius);
                if (!w) fit[w].impressions=st.impressions;
                fit[w].transmission=wheel_damage->running_gear.transmission(w);
                fit[w].toe=st.align[w].toe;
                fit[w].camber=st.axle_camber(w,J.tune.wheel_pos[w].x);
                fit[w].hub_bend=st.hub_bend[w];
                fit[w].arm_peak=st.arm_peak[w];
            }
            if (!cage_wheels && fit[w].flat) { grip[w] *= 0.45f; drag[w] += 0.18f; }      // (a tyre shot flat: car_shot.cpp - the car pulls to that side)
            if (cdmg_ && !cdmg_->spills.empty()) {
                const auto foot=glm::vec3(J.st.wheel[w][3])-glm::vec3(J.st.body[1])*rolling_radius(J.st,w,J.wheel_radius);
                float wet=1.f;
                for (const auto& spill:cdmg_->spills) {
                    const auto d=foot-spill.point;
                    if (std::abs(d.y)>.25f || d.x*d.x+d.z*d.z>spill.radius*spill.radius) continue;
                    wet=std::min(wet,1.f-(spill.oil?.45f:.14f)*glm::smoothstep(0.f,5.f,spill.life));
                }
                grip[w]*=wet;
            }
            grip[w] *= sys<CarCrashSys>().car_wheel_grip(J, w);         // (a wheel knocked out of line scrubs: car_deform.h grip_left)
        }
        physics_->vehicle_set_surface(grip, drag,fit);
        // THE CAR IN WATER (2026-11-29, after the reference game, whose solver's read-back moves what is in
        // the water): it was only "sand" - a car driven into the river at speed barely slowed. Now per corner
        // (so it pitches and rolls as the water takes it):
        //  - the water's drag on what is under it: 0.5 rho Cd A |w| w, w = the car's velocity against the
        //    current (water_flow_at), A = the car's width x the depth - never more than stops it in a tick;
        //  - lift: rho g x the corner's quarter of the car x its depth, x 0.35 (not watertight: it floats only
        //    once ~0.7 m deep), and the up/down motion damped there.
        // VIBE_LOG_CAR_WATER=1: depth, drag and lift every second.
        vibe::fn_part([&] {
        if (!g_car_tune_old) {
            constexpr float rho = 1000.0f, kL = 4.2f, kW = 1.9f, kH = 1.3f;
            const glm::vec3 up = glm::normalize(glm::vec3(J.st.body[1]));
            float dmax = 0.0f, lift_sum = 0.0f;
            glm::vec3 drag_sum(0.0f);
            for (int w = 0; w < 4; ++w) {
                const glm::vec3 c(J.st.wheel[w][3]);
                const float floor_y = c.y - 0.5f * J.wheel_radius;      // (the underside: half way down the wheel)
                const float d = std::clamp(sys<WaterSys>().water_surface_live(c.x, c.z) - floor_y, 0.0f, kH);
                if (d <= 0.0f) continue;
                dmax = std::max(dmax, d);
                const glm::vec2 cur = sys<WaterSys>().water_flow_at(c.x, c.z);
                const glm::vec3 vr = J.st.velocity - glm::vec3(cur.x, 0.0f, cur.y);
                const glm::vec3 vh(vr.x, 0.0f, vr.z);
                const float sp = glm::length(vh);
                if (sp > 1e-3f) {
                    const float A = kW * d;
                    const float F = 0.5f * rho * 1.0f * A * sp * sp * 0.25f;      // (a quarter: each corner)
                    const float Imax = 0.25f * J.tune.mass * sp * 0.5f;            // (never more than half stops it in a tick)
                    const glm::vec3 I = -vh / sp * std::min(F * dt, Imax);
                    physics_->vehicle_impulse(I, c);
                    drag_sum += I / std::max(dt, 1e-4f);
                }
                const float lift = rho * J.tune.gravity * 0.35f * (0.25f * kL * kW) * d;      // (the car's own fall, 14.2: its weight is mass x that)
                const float vy = glm::dot(J.st.velocity, up);
                const float damp = -vy * 0.25f * J.tune.mass * 1.2f * (d / kH);
                physics_->vehicle_impulse(up * ((lift + damp) * dt), c);
                lift_sum += lift;
            }
            J.water_depth = dmax;
            if (static const bool lw = std::getenv("VIBE_LOG_CAR_WATER") != nullptr; lw && frame_number_ % 60 == 0 && dmax > 0.0f)
                log::infof("[car] %s in water %.2f m: drag %.0f N, lift %.0f N (weight %.0f N), %.1f km/h",
                           J.dir.c_str(), double(dmax), double(glm::length(drag_sum)), double(lift_sum), double(J.tune.mass * J.tune.gravity), double(speed * 3.6f));
        }
        });
        if (static const bool ls = std::getenv("VIBE_LOG_CAR_SURFACE") != nullptr; ls && frame_number_ % 60 == 0)
            log::infof("[car] %s on %s/%s/%s/%s, grip %.2f %.2f %.2f %.2f, %.0f km/h, springs %.2f %.2f %.2f %.2f",
                       J.dir.c_str(), kSurfName[J.surf_kind[0]], kSurfName[J.surf_kind[1]], kSurfName[J.surf_kind[2]], kSurfName[J.surf_kind[3]],
                       double(grip[0]), double(grip[1]), double(grip[2]), double(grip[3]), double(speed * 3.6f),
                       double(J.st.suspension[0]), double(J.st.suspension[1]), double(J.st.suspension[2]), double(J.st.suspension[3]));
    }
    });
    // AIR CONTROL (plan A): with no wheel on the ground the throttle tips the nose down, the brake
    // up, the steering turns the car - a little, as in the reference off-road game.
    {
        int down = 0;
        for (int w = 0; w < 4; ++w) down += J.st.wheel_contact[w] ? 1 : 0;
        // (only after a third of a second off the ground: a car that drops off an edge or skips over a
        //  bump is not turned by the driver's steering and throttle - that tipped cars sliding off a road
        //  over an embankment, 2026-11-27)
        J.air_t = down == 0 ? J.air_t + dt : 0.0f;
        if (down == 0 && J.air_t > 0.35f && J.tune.air_control > 0.0f && glm::length(J.st.angular_velocity) < 4.0f) {
            const glm::mat3 R(J.st.body);
            const float k = J.tune.air_control * 2.2f * J.tune.mass * 1.1f * dt;      // (about 2 rad/s2: the inertia taken as the mass x 1.1 m2)
            physics_->vehicle_angular_impulse(glm::normalize(R[0]) * (-throttle * k) + glm::normalize(R[1]) * (-steer_in * 0.8f * k));
        }
    }
    // The EVs reverse the same fixed reduction. Taper reverse torque before 30 km/h.
    if (J.tune.electric && forward < 0.f)
        forward *= std::clamp((8.3f + v_fwd) / 2.f, 0.f, 1.f);
    if (epow <= 0.0f) J.burnout = false;
    physics_->vehicle_burnout(J.burnout);
    if (J.burnout) {
        // (all the engine has to the wheels; the brake pedal holds the front ones - the rear's
        //  brake torque is taken away by vehicle_burnout - and the handbrake is not used)
        forward = std::clamp(throttle, 0.0f, 1.0f) * epow; brake = 1.0f;
        J.throttle_in = forward;
        physics_->vehicle_input(forward, applied_steer, brake, 0.0f, dt, forward, axis);
        J.brake_in = 1.0f;
    } else {
    // HILL HOLD (2026-12-04, with the slopes' round): no pedal, the car all but standing on a slope of over 3
    // degrees - the brake holds it (it rolled away down every hill it was stopped on), and for a quarter second
    // after the pedal goes down, while the clutch takes up. Not a brake the driver asked for: the lamps stay dark.
    // VIBE_OLD_SLOPE=1: none.
    float hold = 0.0f;
    {
        static const bool old_slope = std::getenv("VIBE_OLD_SLOPE") != nullptr;
        static float since = 1.0f;
        const glm::vec3 up_b = glm::normalize(glm::vec3(J.st.body[1]));
        const bool steep = up_b.y < 0.9986f && up_b.y > 0.3f;
        since = std::abs(throttle) < 0.05f ? 0.0f : since + dt;
        if (!old_slope && steep && speed < 0.8f && brake <= 0.0f && hand < 0.5f && since < 0.25f && (J.st.wheel_contact[0] || J.st.wheel_contact[1] || J.st.wheel_contact[2] || J.st.wheel_contact[3])) hold = 1.0f;
    }
    forward *= epow;
    J.throttle_in = std::abs(forward);       // (what the engine is asked for: its sound's load)
    const float pedal=forward>0 ? std::max(forward,std::clamp(throttle,0.f,1.f)*epow):0.f;
    physics_->vehicle_input(forward,applied_steer+sys<CarCrashSys>().car_steer_bias(J),std::max(brake,hold),hand,dt,pedal,axis);
    J.brake_in = std::max(brake, hand);
    }
    if (static const bool tp = std::getenv("VIBE_TEST_PAD") != nullptr; tp && frame_number_ % 30 == 0)      // (the synthetic controller's test: what the car made of it - window.cpp)
        log::infof("[pad] car: pedal %+.2f wheel %+.2f handbrake %.0f turbo %d -> %.0f km/h, gear %d, lights %d, view %d, look-back %d, heading %.0f deg",
                   double(throttle), double(steer_in), double(hand), int(in.sprint), double(glm::length(J.st.velocity) * 3.6f), J.st.gear, int(J.lights_on), J.cam_mode, int(J.look_back), double(glm::degrees(std::atan2(-J.st.body[2].x, J.st.body[2].z))));
    // The driver's hands are full: no walking, shooting or jumping.
    in.fwd = in.back = in.left = in.right = in.jump = in.sprint = in.crawl = false;
    in.move_x = in.move_y = 0.0f;
    J.look_held = in.alt_fire_held || in.look_x != 0.0f || in.look_y != 0.0f;      // (the right mouse button, or the controller's right stick: look round - jeep_after_sim)
    if (J.look_back && !in.car.look_back) J.orbit_yaw = J.orbit_pitch = J.cockpit_yaw = J.cockpit_pitch = 0.0f;      // (let go: straight back to the road, no swing round)
    J.look_back = in.car.look_back;
    in.fire = in.fire_held = in.alt_fire_held = false;
}

}  // namespace vibe
