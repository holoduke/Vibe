// The cars as obstacles: boxes for the player, bodies for whoever falls on them.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/car_crash.h"

namespace vibe {

void CarCrashSys::jeep_player_colliders(std::vector<collision::AABB>& out) const {
    constexpr float kReach = 24.0f;
    if (eng.spacejet_) for (const SpacejetFlight& f : eng.spacejet_->flights) {
        if (f.taxi < 0) continue;
        if (std::abs(f.pos.x - eng.player_.position.x) > kReach || std::abs(f.pos.z - eng.player_.position.z) > kReach) continue;
        const glm::mat4 M = aircraft_body(f.pos, f.fwd);
        for (const auto& b : aircraft_boxes()) {
            const glm::vec3 h = b.half_extents;
            const bool along_z = h.z >= h.x;
            const float len = along_z ? h.z : h.x, wid = along_z ? h.x : h.z;
            const int n = glm::clamp(int(std::ceil(len / std::max(wid, 0.2f))), 1, 8);
            const float seg = len / float(n);
            for (int k = 0; k < n; ++k) {
                const float off = -len + seg * (2.0f * float(k) + 1.0f);
                glm::vec3 lc = b.center, lh = h;
                if (along_z) { lc.z += off; lh.z = seg; } else { lc.x += off; lh.x = seg; }
                glm::vec3 mn, mx;
                world_aabb_of_box(M * glm::translate(glm::mat4(1.0f), lc), lh, mn, mx);
                out.push_back({ mn, mx });
            }
        }
    }
    // (the cars of the NPC engine too: the ones shown)
    std::vector<const JeepState*> cars;
    for (size_t i = 0; i < eng.jeep_all_.size(); ++i) {
        const JeepState& J = *eng.jeep_all_[i];
        if (!J.loaded || !J.posed) continue;
        if (J.driving || int(i) == eng.jeep_ride_) continue;            // (the one this player is in)
        cars.push_back(&J);
    }
    for (const NpcCar& c : eng.npc_cars_) if (c.agent >= 0) cars.push_back(c.car);
    for (const JeepState* jp : cars) {
        const JeepState& J = *jp;
        const glm::vec3 c(J.st.body[3]);
        if (std::abs(c.x - eng.player_.position.x) > kReach || std::abs(c.z - eng.player_.position.z) > kReach) continue;
        for (const auto& b : J.boxes) {
            const glm::vec3 h = b.half_extents;
            const bool along_z = h.z >= h.x;
            const float len = along_z ? h.z : h.x, wid = along_z ? h.x : h.z;
            const int n = glm::clamp(int(std::ceil(len / std::max(wid, 0.2f))), 1, 8);
            const float seg = len / float(n);
            for (int k = 0; k < n; ++k) {
                const float off = -len + seg * (2.0f * float(k) + 1.0f);
                glm::vec3 lc = b.center, lh = h;
                if (along_z) { lc.z += off; lh.z = seg; } else { lc.x += off; lh.x = seg; }
                glm::vec3 mn, mx;
                world_aabb_of_box(J.st.body * glm::translate(glm::mat4(1.0f), lc), lh, mn, mx);
                out.push_back({ mn, mx });
            }
        }
    }
    // WHO STANDS ON ONE GOES WITH IT (engine/platform_carry.h; 2026-12-04). This pass runs once a tick, just before
    // the walker's own step: the player as the last step left him, each car where it was at the last pass (`prev`)
    // and where it is now. Did he stand on a car's box as it was? Then he is moved as that car moved since
    // (game_loop.cpp takes platform::pending()). VIBE_NO_CARRY=1: as before (the floor slides away).
    // VIBE_LOG_CARRY=1: once a second while carried, the car's speed and where he stands on it.
    {
        static std::vector<std::pair<const JeepState*, glm::mat4>> prev;
        static bool was_on = false;
        static const bool no_carry = std::getenv("VIBE_NO_CARRY") != nullptr, log_carry = std::getenv("VIBE_LOG_CARRY") != nullptr;
        platform::Pending& P = platform::pending();
        P.carry = platform::Carry{}; P.got_on = P.got_off = false;
        const glm::vec3 feet = eng.player_.position + glm::vec3(0.0f, eng.player_.shape().min.y, 0.0f);
        if (!no_carry && eng.player_.on_ground && !eng.fly_mode_) {
            for (const auto& [jp, was] : prev) {
                const JeepState* now = nullptr;
                for (const JeepState* c : cars) if (c == jp) { now = c; break; }
                if (!now) continue;
                bool st = false;
                for (const auto& b : now->boxes) if (platform::stands_on(was, b.center, b.half_extents, feet, 0.40f)) { st = true; break; }
                if (!st) continue;
                P.carry = platform::carry(was, now->st.body, eng.player_.position);
                if (!P.carry.on) continue;
                // (the speed: over the game's fixed step, smoothed - the cars move once a frame, this runs once a tick)
                const glm::vec3 v = P.carry.move / (1.0f / 120.0f);
                P.vel = was_on ? glm::mix(P.vel, v, 0.08f) : glm::vec3(now->st.velocity);
                if (log_carry) {
                    static float lt = 0.0f; lt += 1.0f / 120.0f;
                    if (lt >= 1.0f) { lt = 0.0f; const glm::vec3 l(glm::inverse(now->st.body) * glm::vec4(feet, 1.0f)); log::infof("[carry] on %s at %.1f m/s: the feet at (%.2f, %.2f, %.2f) of the car, the player at (%.1f, %.1f, %.1f)", now->dir.c_str(), double(glm::length(P.vel)), double(l.x), double(l.y), double(l.z), double(eng.player_.position.x), double(eng.player_.position.y), double(eng.player_.position.z)); }
                }
                break;
            }
        }
        P.got_on = P.carry.on && !was_on;
        P.got_off = !P.carry.on && was_on;
        if (!P.carry.on && !P.got_off) P.vel = glm::vec3(0.0f);
        was_on = P.carry.on;
        prev.clear();
        for (const JeepState* jp : cars) {
            const glm::vec3 c(jp->st.body[3]);
            if (std::abs(c.x - eng.player_.position.x) < kReach && std::abs(c.z - eng.player_.position.z) < kReach) prev.emplace_back(jp, jp->st.body);
        }
    }
}
namespace {

// engine's, within `reach` of `at`. Not the driven one (it is a vehicle of the physics already).
// THE INSIDE OF A CAR, for a body that died in it (2026-12-01, the owner: "when shooting someone driving
// The cars that have no physics of their own, as bodies for what has fallen beside them
// (ragdoll.cpp corpse_obstacles; PhysicsWorld::corpse_cars_set): the parked ones and the NPC
// a car, the body falls through the car"). The car's collision boxes are solid blocks - the cabin box holds
// the seats - so a ragdoll made in a seat started deep inside a box and the physics pushed it out through
// the floor. A body whose pelvis is inside the cabin gets the cabin's inside instead (kCorpseInside bit on
// the key): floor, firewall, dashboard and the wheel's hub, the two front seats (cushion and back) and a
// rear bench if there is room, doors (sill-high on an open car), roof (if the car has one), back wall -
// boxes 15 cm thick in the car's frame, from the car file's own numbers (hip_driver, steering_hub,
// floor_y, pedal_gas, the collision boxes). corpse_obstacles also pins the pelvis to it (a seat belt).
constexpr uint32_t kCorpseInside = 0x40000000u;
struct CarInside { std::vector<PhysicsWorld::StaticBox> boxes; glm::vec3 lo{0.0f}, hi{0.0f}; };
const CarInside& car_inside(const std::string& dir, glm::vec3 hip_d, glm::vec3 hub, const std::vector<PhysicsWorld::StaticBox>& boxes,
                            bool has_feet, float floor_d, glm::vec3 pedal) {
    static std::map<std::string, CarInside> made;
    auto it = made.find(dir);
    if (it != made.end()) return it->second;
    CarInside& in = made[dir];
    using SB = PhysicsWorld::StaticBox;
    const glm::vec3 hip(std::abs(hip_d.x), hip_d.y, hip_d.z);
    const float T = 0.15f;
    float W = 0.0f, rear = hip.z + 0.45f;
    bool roofed = false;
    float roof_box = 1e9f;
    for (const SB& b : boxes) {
        W = std::max(W, std::abs(b.center.x) + b.half_extents.x);
        const float z0 = b.center.z - b.half_extents.z, z1 = b.center.z + b.half_extents.z, top = b.center.y + b.half_extents.y;
        if (hip.z >= z0 && hip.z <= z1) {
            if (hip.y >= b.center.y - b.half_extents.y && hip.y <= top) rear = std::max(rear, z1);
            if (top > hip.y + 0.75f) { roofed = true; roof_box = std::min(roof_box, top); }
        }
    }
    rear = std::min(rear, hip.z + 1.7f) - 0.05f;
    const float floor_y = has_feet ? floor_d : hip.y - 0.32f;
    const float win = W - 0.12f;                                                 // (the doors' inner face)
    const float roof = roofed ? std::min(hip.y + 0.95f, roof_box - 0.06f) : hip.y + 0.35f;      // (an open car: the sides sill-high, no roof)
    const float dash = hub.z - 0.10f;                                            // (the dashboard's face)
    const float fire = has_feet ? std::min(pedal.z - 0.12f, dash - 0.25f) : dash - 0.55f;
    auto box = [&](glm::vec3 lo, glm::vec3 hi) { in.boxes.push_back({ (lo + hi) * 0.5f, glm::max((hi - lo) * 0.5f, glm::vec3(0.02f)) }); };
    box({ -W, floor_y - T, fire - T }, { W, floor_y, rear + T });                           // floor
    box({ -W, floor_y, fire - T }, { W, hub.y + 0.10f, fire });                             // firewall
    box({ -W, hub.y - 0.22f, fire }, { W, hub.y + 0.08f, dash });                           // dashboard
    box({ -hip.x - 0.12f, hub.y - 0.12f, dash }, { -hip.x + 0.12f, hub.y + 0.12f, hub.z + 0.03f });   // the wheel's hub (driver's side, -x)
    for (float s : { -1.0f, 1.0f }) {
        box({ s * hip.x - 0.24f, floor_y, hip.z - 0.22f }, { s * hip.x + 0.24f, hip.y - 0.13f, hip.z + 0.27f });     // seat cushion
        box({ s * hip.x - 0.24f, hip.y - 0.13f, hip.z + 0.27f }, { s * hip.x + 0.24f, hip.y + 0.62f, hip.z + 0.37f });  // seat back
        box({ s * win, floor_y, fire - T }, { s * (win + T), roof, rear + T });            // door / side
    }
    if (rear - hip.z > 1.15f) {
        box({ -win, floor_y, hip.z + 0.70f }, { win, hip.y - 0.13f, hip.z + 1.15f });       // rear bench
        box({ -win, hip.y - 0.13f, std::min(hip.z + 1.25f, rear - 0.1f) }, { win, hip.y + 0.55f, std::min(hip.z + 1.35f, rear) });
    }
    box({ -W, floor_y, rear }, { W, roof, rear + T });                                       // back wall
    if (roofed) box({ -W, roof, fire - T }, { W, roof + T, rear + T });                     // roof
    // (whose pelvis lies in here is inside)
    in.lo = glm::vec3(-win, floor_y - 0.10f, dash - 0.20f);
    in.hi = glm::vec3(win, (roofed ? roof : hip.y + 0.80f), rear);
    log::infof("[ragdoll] the inside of %s: %zu boxes, %s, floor %.2f, top %.2f, dash %.2f .. back %.2f", dir.c_str(), in.boxes.size(), roofed ? "roofed" : "open", double(floor_y), double(roof), double(dash), double(rear));
    return in;
}
}  // namespace

float CarCrashSys::corpse_car_bodies(glm::vec3 at, float reach, std::vector<PhysicsWorld::CorpseCar>& out, bool exterior) const {
    float cabin = 0.f;
    auto add = [&](const JeepState& J, uint32_t key) {
        if (!J.loaded || !J.posed || J.boxes.empty()) return;
        const glm::vec3 c(J.st.body[3]);
        if (std::abs(c.x - at.x) > reach || std::abs(c.z - at.z) > reach || std::abs(c.y - at.y) > reach) return;
        // (a body in the cabin: the cabin's inside - car_inside)
        const glm::vec3 l = glm::vec3(glm::inverse(J.st.body) * glm::vec4(at, 1.0f));
        const CarInside& in = car_inside(J.dir, J.hip, J.steering_hub, J.boxes, J.has_feet, J.floor_y, J.pedal);
        if (!exterior && glm::all(glm::greaterThanEqual(l, in.lo)) && glm::all(glm::lessThanEqual(l, in.hi))) {
            out.push_back({ key | kCorpseInside, J.st.body, in.boxes.data(), in.boxes.size() });
            // Use this frame's actual cabin bounds. The pin can outlive a car's pool assignment.
            if (eng.cdmg_) {
                const auto it = eng.cdmg_->cars.find(&J);
                if (it != eng.cdmg_->cars.end() && it->second) {
                    const auto& damage = *it->second;
                    const auto& s = damage.st;
                    cabin = std::max(cabin, crashfx::fire_sources(s.fire, s.fire_age, s.fire_total,
                                                                 s.burn, s.exploded, damage.since_blast).cabin);
                }
            }
            return;
        }
        out.push_back({ key, J.st.body, J.boxes.data(), J.boxes.size() });
    };
    for (size_t i = 0; i < eng.jeep_all_.size(); ++i)
        if (!(eng.jeep_all_[i]->driving && eng.jeep_all_[i] == eng.jeep_)) add(*eng.jeep_all_[i], 1u + uint32_t(i));
    for (size_t i = 0; i < eng.npc_cars_.size(); ++i)
        if (eng.npc_cars_[i].agent >= 0) add(*eng.npc_cars_[i].car, 1000u + uint32_t(i));
    return cabin;
}

}  // namespace vibe
