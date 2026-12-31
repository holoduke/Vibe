// Cars striking cars: the staged crashes of the tests, the blows, shoves, folding and overturning; obstacles told to the traffic.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/sector_tunnel.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/road_walk.h"
#include "engine/sector_roads.h"
#include "engine/vk_engine/systems/town_work.h"
#include "engine/vk_engine/systems/injury.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"
#include "engine/vk_engine/systems/race_game.h"
#include "engine/vk_engine/systems/power_station.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/road_furniture.h"
#include "engine/fn_part.h"

namespace vibe {

npc::VehicleSpace* vspace_ptr();       // (vehicle_space_world.cpp)

// =======================================================================================
// CARS STRIKE CARS. One car is simulated on this machine (jeep_); every other car - the
// players' cars that stand, the ones other players drive, the NPC engine's traffic - is a
// place somebody else decides. So that they are solid to each other:
//   * every other car near the simulated one is given to the physics as a body that is moved,
//     not simulated (PhysicsWorld::vehicle_set_cars): the simulated car runs into it, is
//     struck by it and bounces off it as off anything else. In multiplayer every machine does
//     this for its own car against where the others are said to be - two drivers who meet
//     each bounce off the other on their own machine;
//   * a car that is struck must move too, and whoever owns it moves it. A players' car that
//     nobody simulates (it stands where it was left) is this machine's when this machine left
//     it there, or nobody's - then the machine whose car struck it takes it over (it tells the
//     others of it from then on: jeep_net_send). It slides and turns on the ground, less and
//     less, and stops at a wall. An NPC car is the NPC engine's: the blow is handed to it
//     (npc::World::push_car) - by the host directly, by a client as Event::NpcCarPush;
//   * the blow itself: outlines on the ground plan (the car's box between its wheels), the
//     gap between two of them and the speed they close at. What is struck goes off with the
//     striker's share of that speed by weight - what a blow without bounce gives.
// And the NPC engine's traffic is told where the players' cars are (npc_feed_obstacles): it
// keeps behind them, stops for them, and goes round one left on the road when it can.
// Hooks: VIBE_LOG_CARS=1 (every blow), VIBE_NO_CAR_COLLIDE=1 (as before: nothing is solid),
// VIBE_TEST_CAR_CRASH=<frame>[,<metres>] (at that frame another car is stood in the simulated
// car's way), VIBE_NPC_NO_OBSTACLES=1 (the traffic does not see the players' cars).
// (crashes round 5) a struck car's tilt as a matrix in its own frame: pitched about the axle line and rolled about the wheel line it leans to
// (CarTilt, state/car_traffic.h). Identity for a car with none.
// (ROUND 7: A STRUCK CAR'S OWN BEAM CAGE stands on this - the ground only, from the height function cars_collide gives it: no
//  car, nothing else; its only blow is the contact's, handed over from the driven car's cage - struck_cage below)
struct StruckGround : cage_car::World {
    std::function<float(float, float)> h;
    void collide(const cage_car::Car& c, std::vector<cage_car::Contact>& out) override {
        for (const glm::vec3& p : c.contact_points_world()) {
            const float g = h(p.x, p.z);
            if (p.y > g + 0.03f) continue;
            cage_car::Contact k; k.p = p; k.q = glm::vec3(p.x, g, p.z); k.n = glm::vec3(0.0f, 1.0f, 0.0f); k.friction = 0.6f; k.ground = true; k.depth = g - p.y;
            out.push_back(k);
        }
    }
    bool ray(glm::vec3 f, glm::vec3 d, float len, float& t, glm::vec3& n) override {
        if (d.y > -1e-4f) return false;
        const float tt = (f.y - h(f.x, f.z)) / -d.y;
        if (tt < 0.0f || tt > len) return false;
        t = tt; n = glm::vec3(0.0f, 1.0f, 0.0f); return true;
    }
};
static constexpr int kMaxStruckCages = 4;      // (round 7: at most this many struck cars fold by their own beams at once - the rest by the top-up blow)

void CarCrashSys::cars_collide(float dt) {
    if (!eng.jeep_ || !eng.physics_ || !eng.cars_x_ || dt <= 0.0f) return;
    CarTrafficState& X = *eng.cars_x_;
    static const bool off = std::getenv("VIBE_NO_CAR_COLLIDE") != nullptr;
    static const bool lg = std::getenv("VIBE_LOG_CARS") != nullptr;
    static const bool crash_log = std::getenv("VIBE_TEST_CRASH") != nullptr;      // (the staged crashes say what happened)
    JeepState& me = *eng.jeep_;
    const bool home = globe::current().home;
    bool sim = me.spawned && me.posed && home;
    for (auto& kv : X.shove) { kv.second.cool = std::max(0.0f, kv.second.cool - dt); kv.second.claim = std::max(0.0f, kv.second.claim - dt); }
    for (float& t : X.npc_cool) t = std::max(0.0f, t - dt);
    if (off || !home) { if (me.spawned) eng.physics_->vehicle_set_cars(nullptr, 0, dt); return; }
    const float wl = eng.rt_.water_level;
    // (what a car stands on: the ground, or a bridge's deck over it)
    auto surface = [wl](float x, float z) {
        float h = sector_roads::near_tubes().ground(x, z, world_ground_height(x, z, wl, 9)), dh = 0.0f;
        if (highway::deck(x, z, dh)) h = std::max(h, dh);
        return h;
    };
    // body_box estimates the smoke exclusion zone from the wheels.
    // Use the rest cage for longitudinal sweeps and staged bumper gaps.
    auto cage_span=[](const JeepState& car,float& nose,float& tail) {
        if (car.tune.cage_nodes.empty()) return;
        nose=tail=car.tune.cage_nodes.front().z;
        for (const auto& p:car.tune.cage_nodes) {
            nose=std::min(nose,p.z);
            tail=std::max(tail,p.z);
        }
    };
    // VIBE_TEST_CAR_SLAM=<frame>[,<m/s>[,<way>[,<offset m>]]]: at that frame another car is stood next to the simulated one
    // and the simulated one is thrown into it at that speed (tests: a hit and its dents). <way> 0: the other
    // beside it on its left, thrown sideways (a T-bone into its door); 1: behind it, thrown backwards (its
    // rear); 2: ahead of it, thrown forwards (its front); 3 (round 6): ahead of it ACROSS, thrown forwards into its door; 4: ahead of it FACING it, thrown forwards - a head-on. VIBE_TEST_CAR_DROP=<frame>[,<m>]: the simulated car
    // turned upside down that high over where it stands and let fall on its roof.
    vibe::fn_part([&] {
    if (static const char* ts = std::getenv("VIBE_TEST_CAR_SLAM"); ts && sim) {
        int at = 0, way = 0; float sp = 12.0f, off = 0.0f;
        std::sscanf(ts, "%d,%f,%d,%f", &at, &sp, &way, &off);      // (round 5: a fourth number - the other stood that far to the simulated car's right: an offset hit)
        if (static bool stood = false; !stood && int(eng.frame_number_) >= at && eng.jeep_all_.size() > 1) {       // (the first step from that frame on: not every frame has a step)
            stood = true;
            JeepState* t = eng.jeep_all_[eng.jeep_all_[0] == eng.jeep_ ? 1 : 0];
            const glm::vec3 r = glm::normalize(glm::vec3(me.st.body[0].x, 0.0f, me.st.body[0].z));
            const glm::vec3 f = glm::normalize(-glm::vec3(me.st.body[2].x, 0.0f, me.st.body[2].z));
            const float yaw_me = std::atan2(-f.x, -f.z);
            const float half_len = 0.5f * std::abs(me.wheel_pos[2].z - me.wheel_pos[0].z) + 1.0f;
            const glm::vec3 to = way == 1 ? -f : (way >= 2) ? f : -r;        // (where the other stands, and the way thrown)
            const float gap = way == 0 ? 4.0f : way == 3 ? half_len + 1.5f : 4.3f + half_len;      // (the other end on: its nose 0.5 m or so off; round 6, way 3: across ahead - its door 0.5 m off the nose)
            glm::vec3 p = glm::vec3(me.st.body[3]) + to * gap;
            if (way != 0) p += r * off;
            p.y = surface(p.x, p.z);
            eng.sys<CarGroundSys>().car_settle(*t, p, (way == 0 || way == 3) ? yaw_me + 1.5708f : way == 4 ? yaw_me + 3.14159265f : yaw_me);      // (beside: end on, its nose to the door - a T-bone; ahead / behind: in line)
            // VIBE_TEST_PILEUP=1: stage two more parked cars beyond a
            // way-2 slam. The second and third hits must come from the queue.
            if (const char* queue=std::getenv("VIBE_TEST_PILEUP"); way==2 && queue && queue[0]!='0') {
                auto* previous=t;
                int added=0;
                for (auto* next : eng.jeep_all_) {
                    if (next==eng.jeep_ || next==t || next->driving || next->tune.cage_nodes.empty()) continue;
                    float hx,lo,hi,hx2,lo2,hi2;
                    if (added==1 && queue[0]!='1' && next->dir!=std::string("assets/")+queue) continue;
                    previous->body_box(hx,lo,hi);
                    next->body_box(hx2,lo2,hi2);
                    cage_span(*previous,lo,hi);
                    cage_span(*next,lo2,hi2);
                    p+=f*(hi2-lo+0.35f);
                    p.y=surface(p.x,p.z);
                    eng.sys<CarGroundSys>().car_settle(*next,p,yaw_me);
                    log::infof("[pileup] staged %s ahead of %s",next->dir.c_str(),previous->dir.c_str());
                    previous=next;
                    if (++added==2) break;
                }
            }
            const glm::vec3 com(me.st.body * glm::vec4(0.0f, me.tune.com_height, 0.0f, 1.0f));
            eng.physics_->vehicle_impulse(to * (me.tune.mass * sp), com);
            if (eng.cdmg_) eng.cdmg_->blow_skip = 3;      // (the throw is no blow: no dent, no shake from it)
            log::infof("[cars] test: %s stood %s the simulated car; it is thrown into it at %.0f m/s", t->dir.c_str(), way == 1 ? "behind" : way == 2 ? "ahead of" : "beside", double(sp));
        }
    }
    });
    if (static const char* td = std::getenv("VIBE_TEST_CAR_DROP"); td && sim) {
        int at = 0; float h = 3.0f;
        std::sscanf(td, "%d,%f", &at, &h);
        if (int(eng.frame_number_) == at) {
            const glm::vec3 f = glm::normalize(-glm::vec3(me.st.body[2].x, 0.0f, me.st.body[2].z));
            glm::vec3 p(me.st.body[3]);
            p.y = surface(p.x, p.z) + h + 1.6f;
            eng.physics_->vehicle_teleport(p, std::atan2(-f.x, -f.z), 3.14159265f);
            log::infof("[cars] test: the simulated car upside down %.1f m over the ground, let fall", double(h));
        }
    }
    if (static const char* tc = std::getenv("VIBE_TEST_CAR_CRASH"); tc && sim) {
        int at = 0; float ahead = 45.0f;
        std::sscanf(tc, "%d,%f", &at, &ahead);
        if (static bool stood = false; !stood && int(eng.frame_number_) >= at && eng.jeep_all_.size() > 1) {       // (the first step from that frame on: not every frame has a step)
            stood = true;
            JeepState* t = eng.jeep_all_[eng.jeep_all_[0] == eng.jeep_ ? 1 : 0];
            const glm::vec3 f = -glm::vec3(me.st.body[2]);
            glm::vec3 p = glm::vec3(me.st.body[3]) + glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * ahead;
            p.y = surface(p.x, p.z);
            eng.sys<CarGroundSys>().jeep_park(*t, p, std::atan2(-f.x, -f.z) + 0.6f);
            log::infof("[cars] test: %s stood %.0f m ahead of the simulated car, at (%.1f, %.1f, %.1f)", t->dir.c_str(), double(ahead), p.x, p.y, p.z);
        }
    }

    if (sim) { film_throw(me); film_push(me); }
    // VIBE_TEST_CRASH=<frame>,<kind>,<km/h>: a staged crash at that frame; every blow is logged ([cars]).
    //   0  head-on, 1 into its left side (a T-bone): the simulated car is thrown at the nearest car of the traffic
    //      that drives (4 m/s and more, within 400 m), to meet it a second later (a third of a second from the side);
    //   2  a rear-end shunt: another of the players' cars is stood 16 m ahead of the simulated one, in line, and the
    //      simulated one is thrown at it (2026-12-03: thrown after a car of the traffic it never met it - the road
    //      curves, the thrown car coasts; run it with VIBE_NO_NPC=1 on a straight stretch);
    //   3  the traffic rams the player: the simulated car is stood still in the way of the nearest driving car of
    //      the traffic, a second ahead of it, facing the same way (struck from behind);
    //   4  as 3, but across its way (struck in the side);
    //   8  into the side of a real route bus, 9 head-on. Include buses stopped for passengers.
    //   7  (round 7) head-on into a MOVING car that cannot turn away: the simulated car is set down in its lane 0.3 s ahead of it,
    //      facing it, and thrown; the NPC car is made to slide on at its speed from then on (no driver steering it off).
    //   6  a car of the traffic that STANDS (parked, a wreck - its model is laid once: npc_cars_place) struck head-on.
    //      The struck car is logged every 3rd frame for 10 s ("[cars] track"): where it is, its model, the simulated car.
    // With VIBE_NPC_NO_OBSTACLES=1 the traffic does not see it coming. The throw itself is no blow (blow_skip).
    vibe::fn_part([&] {
    if (static const char* tk = std::getenv("VIBE_TEST_CRASH"); tk && sim) {
        static int at = 0, kind = 0; static float kmh = 60.0f; static bool read = false, done = false;
        if (!read) { read = true; std::sscanf(tk, "%d,%d,%f", &at, &kind, &kmh); }
        const float sp = kmh / 3.6f;
        auto thrown = [&](glm::vec3 p, glm::vec3 dir) {
            dir = glm::normalize(glm::vec3(dir.x, (surface(p.x + dir.x * 5.0f, p.z + dir.z * 5.0f) - surface(p.x, p.z)) / 5.0f, dir.z));      // (along the road as it climbs: thrown level at speed, the nose went into the rise)
            eng.physics_->vehicle_impulse(dir * (me.tune.mass * sp), p + glm::vec3(0.0f, me.tune.com_height, 0.0f));
            if (eng.cdmg_) eng.cdmg_->blow_skip = 3;
        };
        vibe::fn_part([&] {
        if (!done && int(eng.frame_number_) >= at && kind == 2 && eng.jeep_all_.size() > 1) {
            done = true;
            JeepState* t = eng.jeep_all_[eng.jeep_all_[0] == eng.jeep_ ? 1 : 0];
            const glm::vec3 f = glm::normalize(-glm::vec3(me.st.body[2].x, 0.0f, me.st.body[2].z));
            glm::vec3 p = glm::vec3(me.st.body[3]) + f * 16.0f;
            p.y = surface(p.x, p.z);
            eng.sys<CarGroundSys>().car_settle(*t, p, std::atan2(-f.x, -f.z));
            thrown(glm::vec3(me.st.body[3]), f);
            log::infof("[cars] test: frame %d, %s (%.0f kg) stood 16 m ahead of the simulated car (%s, %.0f kg), which is thrown at it at %.0f km/h: from behind", int(eng.frame_number_), t->dir.c_str(), double(t->tune.mass), me.dir.c_str(), double(me.tune.mass), double(kmh));
        } else if (!done && int(eng.frame_number_) >= at && kind != 2) {
            const bool shuttle = kind == 8 || kind == 9;
            const NpcCar* best = nullptr; float bd = shuttle ? 700.0f : 400.0f;
            const glm::vec3 mp(me.st.body[3]);
            for (const NpcCar& nc : eng.npc_cars_) {
                if (nc.agent < 0 || !nc.car->posed || size_t(nc.agent) >= eng.npc_views_.size()) continue;
                const npc::View& v = eng.npc_views_[size_t(nc.agent)];
                if (shuttle != bool(v.style & npc::kCarBus)) continue;
                if (!shuttle && (kind == 6 ? !(v.pose == npc::Pose::Park && std::abs(v.speed) < 0.05f) : v.speed < (kind == 7 ? 8.0f : 4.0f))) continue;
                if (kind == 7 && std::abs(v.pos.y - world_ground_height(v.pos.x, v.pos.z, wl, 9)) > 1.0f) continue;      // (round 7: on the ground, not on a bridge - the first try put the jeep on the road under the car)
                if (const float d = glm::distance(v.pos, mp); d < bd) { bd = d; best = &nc; }
            }
            if (best) {
                done = true;
                const npc::View& v = eng.npc_views_[size_t(best->agent)];
                const glm::vec3 nf(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)), right(-nf.z, 0.0f, nf.x);
                const float T1 = shuttle ? .20f : kind == 1 ? 0.35f : kind == 6 ? 0.4f : kind == 7 ? 0.3f : 1.0f;      // (from the side: a short run - the verge may be a bank or a rail)
                glm::vec3 dir, p;
                X.test_agent = best->agent; X.test_until = eng.frame_number_ + 600;
                if (shuttle) {
                    float hw,z0,z1;
                    best->car->body_box(hw,z0,z1);
                    float carWidth,front,back;
                    me.body_box(carWidth,front,back);
                    dir = kind == 8 ? right : -nf;
                    p = v.pos + nf*(v.speed*T1) - dir*(sp*T1 - front + (kind==8 ? hw : -z0));
                } else if (kind == 0 || kind == 7) {
                    dir = -nf;
                    p = v.pos + nf * ((sp + v.speed) * T1 + 5.0f);
                    if (kind == 7 && eng.npc_ && !eng.npc_->replica()) eng.npc_->push_car(best->agent, nf * 0.05f, 0.0f, true);
                }      // (its driver's speed into a slide: on it goes, straight)
                else if (kind == 6) { dir = -nf; p = v.pos + nf * (sp * T1 + 5.0f); }      // (6: a car that STANDS - parked, a wreck - struck head-on)
                else if (kind == 1) { dir = right; p = v.pos + nf * (v.speed * T1) - right * (sp * T1 + 3.4f); }
                else { dir = kind == 4 ? right : nf; p = v.pos + nf * (v.speed * 1.0f + 5.0f); }
                p.y = surface(p.x, p.z) + 0.30f;       // (set down from a hand above: on a slope the nose must not start in the road)
                eng.physics_->vehicle_teleport(p, std::atan2(-dir.x, -dir.z), 0.0f);
                if (kind <= 1 || kind == 6 || kind == 7 || shuttle) thrown(p, dir);
                else if (eng.cdmg_) eng.cdmg_->blow_skip = 3;
                log::infof("[cars] test: frame %d, the simulated car (%s, %.0f kg) %s NPC car %d (%s, %.0f kg, %.0f km/h, %.0f m off): %s", int(eng.frame_number_), me.dir.c_str(), double(me.tune.mass),
                           kind <= 1 || kind >= 6 ? "thrown at" : "stood in the way of", best->agent, best->car->dir.c_str(), double(best->car->tune.mass), double(v.speed * 3.6f), double(bd),
                           kind == 1 || kind == 8 ? "into its left side" : kind == 0 || kind >= 6 ? "head-on" : kind == 4 ? "across its way" : "facing the same way");
            } else if (shuttle && eng.frame_number_ % 120 == 0) log::infof("[cars] test: no shuttle bus within 700 m yet");
            else if (!shuttle && eng.frame_number_ % 120 == 0) log::infof("[cars] test: no car of the traffic %s within 400 m yet", kind == 6 ? "stands" : "drives");
        }
        });
    }
    });
    // (the struck car for 10 s after a staged crash: where the NPC engine has it, where its model and its body for the physics
    //  are, and the simulated car - every 3rd frame. "suddenly somewhere else": a jump of the car; "ghosting": model or body
    //  away from the car, or the two cars' outlines in each other)
    if (crash_log && X.test_agent >= 0 && eng.frame_number_ <= X.test_until && eng.frame_number_ % 3 == 0 && size_t(X.test_agent) < eng.npc_views_.size()) {
        const npc::View& v = eng.npc_views_[size_t(X.test_agent)];
        const NpcCar* nc = nullptr;
        for (const NpcCar& c : eng.npc_cars_) if (c.agent == X.test_agent) { nc = &c; break; }
        const glm::vec3 m = nc ? glm::vec3(nc->car->st.body[3]) : glm::vec3(0.0f);
        npc::View now_v; const bool has_now = eng.npc_ && eng.npc_->view_now(X.test_agent, now_v);      // (round 3: and where it IS - the agent's own place)
        log::infof("[cars] track %llu: NPC car %d at (%.2f, %.2f) %.1f m/s %s; its model %s(%.2f, %.2f), %.2f m from it; it is at (%.2f, %.2f); the simulated car at (%.2f, %.2f) %.1f m/s, %.2f m from it",
                   (unsigned long long)eng.frame_number_, X.test_agent, double(v.pos.x), double(v.pos.z), double(v.speed), v.pose == npc::Pose::Park ? "parked" : "driving",
                   nc ? "" : "NOT SHOWN ", double(m.x), double(m.z), nc ? double(glm::distance(glm::vec2(m.x, m.z), glm::vec2(v.pos.x, v.pos.z))) : -1.0, has_now ? double(now_v.pos.x) : 0.0, has_now ? double(now_v.pos.z) : 0.0,
                   double(me.st.body[3].x), double(me.st.body[3].z), double(glm::length(me.st.velocity)), double(glm::distance(glm::vec2(me.st.body[3].x, me.st.body[3].z), glm::vec2(v.pos.x, v.pos.z))));
    }

    //   5  two of the traffic: of the two cars of the traffic nearest each other (within 60 m, within reach of
    //      here) one is knocked at the other at that speed (npc::World::push_car - the host's).
    vibe::fn_part([&] {
    if (static const char* t5 = std::getenv("VIBE_TEST_CRASH"); t5 && eng.npc_ && !eng.npc_->replica()) {
        int at5 = 0, kind5 = 0; float kmh5 = 40.0f;
        std::sscanf(t5, "%d,%d,%f", &at5, &kind5, &kmh5);
        if (static bool done5 = false; !done5 && kind5 == 5 && int(eng.frame_number_) >= at5) {
            const glm::vec3 here = (sim && me.driving) ? glm::vec3(me.st.body[3]) : eng.player_.position;
            int a = -1, b = -1; float bd = 60.0f;
            for (const NpcCar& x : eng.npc_cars_) for (const NpcCar& y : eng.npc_cars_) {
                if (&x == &y || x.agent < 0 || y.agent < 0 || !x.car->posed || !y.car->posed) continue;
                if (size_t(x.agent) >= eng.npc_views_.size() || size_t(y.agent) >= eng.npc_views_.size()) continue;
                const glm::vec3 px = eng.npc_views_[size_t(x.agent)].pos, py = eng.npc_views_[size_t(y.agent)].pos;
                // (the one knocked DRIVES, and the other is ahead of it: a parked car is not pushed, and two in neighbouring bays are no crash)
                {
                    const npc::View& vx = eng.npc_views_[size_t(x.agent)];
                    if (vx.speed < 3.0f || x.agent >= npc::kMaxAgents) continue;      // (a commuter's car - a view from kMaxAgents on - is not pushed: npc::World::push_car knows the agents only)
                    const glm::vec3 to = py - px;
                    if (glm::dot(glm::vec2(to.x, to.z), glm::vec2(std::sin(vx.yaw), -std::cos(vx.yaw))) < 0.8f * glm::length(glm::vec2(to.x, to.z))) continue;
                }
                if (std::abs(px.x - here.x) > 240.0f || std::abs(px.z - here.z) > 240.0f || std::abs(px.y - py.y) > 2.0f) continue;
                if (const float d = glm::distance(px, py); d < bd && d > 3.0f) { bd = d; a = x.agent; b = y.agent; }
            }
            if (a >= 0) {
                done5 = true;
                const glm::vec3 pa = eng.npc_views_[size_t(a)].pos, pb = eng.npc_views_[size_t(b)].pos;
                const glm::vec3 d = glm::normalize(glm::vec3(pb.x - pa.x, 0.0f, pb.z - pa.z));
                // (to ARRIVE at that speed: a knocked car slows at 5 m/s2 - npc.cpp -, and the other drives on meanwhile)
                const npc::View& vb = eng.npc_views_[size_t(b)];
                const float v0 = std::sqrt((kmh5 / 3.6f) * (kmh5 / 3.6f) + 10.0f * bd);
                const bool took = eng.npc_->push_car(a, d * v0 + glm::vec3(std::sin(vb.yaw), 0.0f, -std::cos(vb.yaw)) * vb.speed, 0.0f);
                log::infof("[cars] test: frame %d, NPC car %d at (%.1f, %.1f) knocked at %.0f km/h at NPC car %d, %.1f m off%s", int(eng.frame_number_), a, pa.x, pa.z, double(kmh5), b, double(bd), took ? "" : " - NOT TAKEN");
            } else if (eng.frame_number_ % 120 == 0) log::infof("[cars] test: no two cars of the traffic within 60 m of each other here yet");
        }
    }
    });

    // A car's outline on the ground plan: its middle, its two axes, half its width and length.
    using Box2 = car_crash::Box;
    auto box_of = [&](const JeepState& J, const glm::mat4& B, bool cage=false) {      // (B: where it is - an NPC car's true place, below)
        float hx, z0, z1; J.body_box(hx, z0, z1);
        if (cage) cage_span(J,z0,z1);
        const glm::vec3 c(B * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
        Box2 b;
        b.c = glm::vec2(c.x, c.z);
        const glm::vec2 ax(B[0].x, B[0].z), az(B[2].x, B[2].z);
        if (glm::dot(ax, ax) > 1e-6f) b.ax = glm::normalize(ax);
        if (glm::dot(az, az) > 1e-6f) b.az = glm::normalize(az);
        b.hx = hx; b.hz = 0.5f * (z1 - z0);
        return b;
    };
    // How far apart two outlines are (under 0: how deep in each other) and the way from a to b.
    const auto box_gap = car_crash::gap;
    auto shoving = [&](const JeepState* c) {
        const auto it = X.shove.find(c);
        return it != X.shove.end() && (glm::dot(it->second.v, it->second.v) > 0.0025f || std::abs(it->second.w) > 0.05f);
    };

    // Once an unattended car sleeps, its old parking spot must not keep
    // a second set of kinematic traffic bodies alive across the map.
    // Keep its actual chassis, collision/impact state and ownership intact.
    const auto role=eng.net_ ? eng.net_->role() : net::Role::Off;
    const bool solo=role==net::Role::Off || role==net::Role::Solo;
    const bool park=sim && solo && !me.driving && !me.net_driven && !me.st.active &&
        !eng.sys<CarSeatsSys>().car_entry_busy() && !eng.physics_->vehicle_has_pair() && !eng.physics_->vehicle_pending_hit() &&
        glm::distance(eng.player_.position,glm::vec3(me.st.body[3]))>(X.parked_far?175.f:225.f);
    if (park && !X.parked_far) eng.physics_->vehicle_set_cars(nullptr,0,dt);
    X.parked_far=park;
    if (park) sim=false;

    // ---- everything that has an outline here: the players' cars, and the NPC cars that are shown
    // (race: an AI car of the dirt track's race - its own cage car, race_game.cpp; struck or leaned on, it is given
    //  its share as an impulse there: race_car_impulse)
    struct Car { JeepState* J = nullptr; glm::mat4 B{1.0f}; int agent = -1; uint32_t key = 0; glm::vec2 v{0.0f}; Box2 box, sweep; bool mover = false, target = false; bool reversing = false, race = false; float mass = 1500.0f; };
    std::vector<Car> cars;
    // (a staged crash watched on foot: round the one who watches, not round the car he left somewhere)
    const glm::vec3 at = (sim && !(crash_log && !me.driving)) ? glm::vec3(me.st.body[3]) : eng.player_.position;
    vibe::fn_part([&] {
    for (size_t i = 0; i < eng.jeep_all_.size(); ++i) {
        JeepState* c = eng.jeep_all_[i];
        if (!c->posed || !c->loaded) continue;
        if (c->net_owner && !c->net_mine && c->net_prediction_s<0) {
            // Finish an impulse already in progress during a packet gap.
            // A stale pose may never create or restart a collision.
            glm::mat4 pose(1); glm::vec2 speed(0);
            if (!sim || !eng.physics_->vehicle_in_pair(uint32_t(i)) ||
                !eng.physics_->vehicle_partner_motion(uint32_t(i),pose,speed)) continue;
        }
        Car k; k.J = c; k.B = c->st.body; k.key = uint32_t(i); k.box = box_of(*c, k.B); k.mass = c->tune.mass;
        const bool mine_sim = c == eng.jeep_ && sim;
        const bool slides = shoving(c);
        if (mine_sim || c->net_owner != 0) k.v = glm::vec2(c->st.velocity.x, c->st.velocity.z);
        else if (slides) k.v = X.shove[c].v;
        k.mover = mine_sim || (c->net_owner != 0 && c->net_driven) || slides;
        // (to be moved here: nobody simulates it, and it is this machine's - or nobody's)
        k.target = !mine_sim && !c->driving && !(c == eng.jeep_ && c->spawned) && (c->net_mine || c->net_owner == 0);
        k.race = !mine_sim && c->net_driven && eng.sys<RaceGameSys>().race_car_impulse(*c, glm::vec3(0.0f), glm::vec3(c->st.body[3]), false);
        if (eng.net_ && (eng.net_->role()==net::Role::Host || eng.net_->role()==net::Role::Client) && !k.race && (c->driving || c->net_driven) && !c->boxes.empty()) {
            float hx,lo,hi; c->body_box(hx,lo,hi);
            cage_span(*c,lo,hi);
            float bottom=1e6f,top=-1e6f;
            for (const auto& box:c->boxes) {
                bottom=std::min(bottom,box.center.y-box.half_extents.y);
                top=std::max(top,box.center.y+box.half_extents.y);
            }
            const auto& tune=c->tune;
            const float front=.5f*(tune.wheel_pos[0].z+tune.wheel_pos[1].z);
            const float rear=.5f*(tune.wheel_pos[2].z+tune.wheel_pos[3].z);
            eng.net_->car_geometry(c->net_key,{k.mass,hx,.5f*(hi-lo),.5f*(hi+lo),bottom,top,
                tune.com_height,glm::mix(rear,front,tune.front_weight)});
        }
        if (sim && !mine_sim && !k.race && c->net_driven && c->net_owner && !c->net_mine &&
            std::abs(k.B[3].y-me.st.body[3].y)<2.5f && glm::distance(k.box.c,glm::vec2(at.x,at.z))<40.f) {
            const auto local=box_of(me,me.st.body,eng.physics_->vehicle_is_cage());
            const auto prev=box_of(*c,c->body_prev).c + local.c - box_of(me,me.body_prev,eng.physics_->vehicle_is_cage()).c;
            const auto shift=car_crash::peer_contact_shift(local,k.box,prev,
                k.v-glm::vec2(me.st.velocity.x,me.st.velocity.z),c->net_jump);
            k.B[3].x+=shift.x;
            k.B[3].z+=shift.y;
            k.box.c+=shift;
        }
        cars.push_back(k);
    }
    });
    vibe::fn_part([&] {
    for (const NpcCar& nc : eng.npc_cars_) {
        if (nc.agent < 0 || !nc.car->posed || size_t(nc.agent) >= eng.npc_views_.size()) continue;
        const glm::vec3 p(nc.car->st.body[3]);
        if (std::abs(p.x - at.x) > (crash_log ? 250.0f : 90.0f) || std::abs(p.z - at.z) > (crash_log ? 250.0f : 90.0f)) continue;      // (a staged crash may be further off)
        const npc::View& v = eng.npc_views_[size_t(nc.agent)];
        Car k; k.J = nc.car; k.agent = nc.agent; k.key = 1000u + uint32_t(nc.agent); k.mass = nc.car->tune.mass;
        // (2026-12-13: WHERE IT IS DRAWN IS WHERE IT IS. Crashes round 3 moved the body and the outline from the drawn car to the
        //  agent's own place - the drawn car was a step and more of the NPC world behind it - and the body then went in
        //  jumps of that world's steps, ten a second: leaned on or pushed, it threw the driven car. The NPC world now shows a
        //  car where it is, carried on evenly between its steps - npc/car_show.h - commuters' cars too: the picture, the
        //  body for the physics, the outline for the blows and the dent are one place, moved every frame.)
        k.B = nc.car->st.body;
        k.box = box_of(*nc.car, k.B);
        k.v = glm::vec2(std::sin(v.yaw), -std::cos(v.yaw)) * v.speed;
        k.mover = std::abs(v.speed) > 0.5f;
        k.reversing = v.speed < 0.0f;
        // (2026-12-03: a car of the traffic that SLIDES after a blow - npc.cpp `knock` - moves otherwise than its
        //  view says, which knows the driver's speed only: then it goes as it was seen to move since the last frame.
        //  So a struck car that slides into a third strikes it.)
        {
            static std::vector<glm::vec3> was(size_t(npc::kMaxViews), glm::vec3(0.0f));      // (round 5: by view number - a commuter's car, past kMaxAgents, shared a slot with a traffic car and its speed was garbage)
            static std::vector<uint64_t> was_f(size_t(npc::kMaxViews), ~0ull);
            const size_t ai = size_t(nc.agent) % size_t(npc::kMaxViews);
            if (was_f[ai] + 1 == uint64_t(eng.frame_number_)) {
                const glm::vec2 m((v.pos.x - was[ai].x) / dt, (v.pos.z - was[ai].z) / dt);
                if (glm::length(m - k.v) > 1.0f && glm::length(m) < 60.0f) { k.v = m; k.mover = glm::length(m) > 0.5f; k.reversing = false; }
            }
            was[ai] = v.pos; was_f[ai] = uint64_t(eng.frame_number_);
        }
        cars.push_back(k);
    }
    });

    // Reserve live chassis only for the local driver's collision group.
    static const char* pair_mode = std::getenv("VIBE_SOFT_PAIR");
    // The host can keep simulating parked cars and its own traffic when
    // spectators join. Remote cages remain temporary predictions on both ends.
    const bool local_world=solo || role==net::Role::Host;
    const bool allow_pair=local_world && (!pair_mode || pair_mode[0]!='0');
    // The race owns these live chassis. Do not also create a rigid
    // proxy, promote a copy or deliver the old box impulse for a pair.
    auto* race_field=sim && me.driving && allow_pair && eng.physics_->vehicle_is_cage() &&
        !eng.physics_->vehicle_has_pair() ? eng.sys<RaceGameSys>().prepare_race_field(&me) : nullptr;
    eng.physics_->vehicle_race_field(race_field);
    auto pair_target=[&](const Car& o) {
        return allow_pair && !race_field && (o.agent>=0 ? eng.npc_ && !eng.npc_->replica() : !o.race && o.target);
    };
    const bool soft_pair = sim && eng.physics_->vehicle_is_cage() && (allow_pair || eng.physics_->vehicle_has_pair());
    auto sync_wheels = [&](uint32_t key,const JeepState& vehicle,const CarDamageState::Car& damage) {
        car_engine_health(vehicle);
        const auto& st=damage.st;
        float grip[4];
        PhysicsWorld::WheelFit fit[4]{};
        for (int w=0;w<4;++w) {
            grip[w]=st.axle_grip(w);
            fit[w]={st.align[w].toe,st.axle_camber(w,w%2 ? 1.f:-1.f),bool(st.flat&(1u<<w)),damage.running_gear.transmission(w),st.hub_bend[w],st.arm_peak[w]};
            fit[w].history=st.history[w];
            fit[w].gearbox=damage.running_gear.gearbox;
            fit[w].arch_rub=st.arch_contact(w,vehicle.tune.wheel_pos[w],vehicle.wheel_radius);
            fit[w].spoiler_loss=st.aero_damage(w>=2);
            if (!w) fit[w].impressions=st.impressions;
            if (eng.env_ && vehicle.surf_kind[w]==0)
                fit[w].water=std::clamp(std::max(eng.env_->wet,eng.env_->rain*1.5f),0.f,1.f);
        }
        eng.physics_->vehicle_pair_wheels(key,st.lost>>car_damage::kWheelBit,grip,fit);
    };
    auto activate_pair = [&](const Car& o, float yaw_rate) {
        const uint32_t driver=o.agent<0 && !o.race && o.J->net_driven && !o.J->net_mine ? o.J->net_owner : 0;
        if (driver ? (!sim || (pair_mode && pair_mode[0]=='0') || !eng.physics_->vehicle_is_cage() || o.J->net_jump) : (!soft_pair || !pair_target(o))) return false;
        if (eng.physics_->vehicle_in_pair(o.key)) return true;
        if (eng.physics_->vehicle_pair_full()) return false;
        auto* damage = eng.cdmg_ ? eng.cdmg_->car(*o.J, false) : nullptr;
        std::vector<float> lengths;
        if (damage) {
            lengths.reserve(damage->st.cage.beams.size());
            for (const auto& beam:damage->st.cage.beams) lengths.push_back(beam.rest);
        }
        const bool active=eng.physics_->vehicle_start_pair(o.key, o.J->tune, o.B, {o.v.x,driver ? o.J->st.velocity.y:0.0f,o.v.y}, yaw_rate,
                                                       damage ? &damage->st.cage.pos : nullptr,lengths,driver);
        if (active && eng.cdmg_) {
            eng.cdmg_->car(me,true);
            if (auto* partner=eng.cdmg_->car(*o.J,true)) sync_wheels(o.key,*o.J,*partner);
        }
        return active;
    };
    // ---- 1. the others as bodies for the simulated car
    vibe::fn_part([&] {
    if (eng.net_) {
        net::CrashDecision hit;
        while (eng.net_->take_crash(hit)) {
            const float age=float(eng.net_->car_time_ms()-hit.stamp)*.001f;
            if (age<-.12f || age>.72f) continue;
            const int side=hit.driver[0]==eng.net_->id() ? 0 : (hit.driver[1]==eng.net_->id() ? 1:-1);
            if (side>=0 && sim && me.driving && me.net_key==hit.key[side]) {
                for (const Car& o:cars) if (o.agent<0 && !o.race && o.J->net_driven &&
                   o.J->net_key==hit.key[1-side] && o.J->net_owner==hit.driver[1-side] && !o.J->net_jump) {
                    const glm::vec2 J(hit.impulse[0],hit.impulse[1]);
                    if (hit.closing>0) {
                        const auto self=box_of(me,me.st.body,true);
                        const float range=self.hz+self.hx+1.f+std::max(age,0.f)*(glm::length(me.st.velocity)+hit.closing);
                        if (glm::distance(self.c,glm::vec2(hit.point[0],hit.point[2]))>range) continue;
                    }
                    eng.physics_->vehicle_confirm_crash(o.key,o.J->net_owner,hit.sequence,age,side ? J:-J,hit.yaw[side],hit.closing==0);
                }
            }
            const glm::vec3 point(hit.point[0],hit.point[1],hit.point[2]);
            if (hit.closing>6 && age<.38f && gpup::on() && glm::distance(point,at)<90.f) {
                gpup::Burst sparks; sparks.kind=gpup::Spark;
                sparks.count=uint32_t(std::clamp(std::sqrt(hit.energy)*.09f,4.f,54.f));
                sparks.pos=point; sparks.pos_jit=glm::vec3(.11f);
                sparks.vel=glm::vec3(-hit.normal[1]*hit.slide*.2f,2.f,hit.normal[0]*hit.slide*.2f);
                sparks.vel_jit=std::min(hit.closing*.35f,8.f);
                sparks.size=.007f; sparks.life=.32f; sparks.life_jit=.5f;
                sparks.color={1.f,.62f,.22f}; sparks.opacity=1;
                sparks.floor_y=eng.sys<CarGroundSys>().car_ground(point.x,point.z)-.02f;
                gpup::emit(sparks);
            }
        }
    }
    });
    vibe::fn_part([&] {
    if (sim) {
        std::vector<PhysicsWorld::CarBody> bodies;
        for (const Car& k : cars) {
            if (k.J == eng.jeep_ || k.J->boxes.empty()) continue;
            if (race_field && race_field->contains(k.J)) continue;
            const glm::vec3 p(k.J->st.body[3]);
            if (std::abs(p.x - at.x) > 70.0f || std::abs(p.z - at.z) > 70.0f || std::abs(p.y - at.y) > 30.0f) continue;
            PhysicsWorld::CarBody b;
            b.key = k.key; b.body = k.B; b.boxes = k.J->boxes.data(); b.n_boxes = k.J->boxes.size();
            b.allow_pair = pair_target(k);
            if (k.agent < 0 && !k.race && k.J->net_owner && k.J->net_driven && !k.J->net_mine) {
                b.driver = k.J->net_owner;
                b.peer_offset = {k.B[3].x-k.J->st.body[3].x, k.B[3].z-k.J->st.body[3].z};
                b.velocity = k.J->st.velocity;
                b.angular = k.J->st.angular_velocity;
                b.reset = k.J->net_jump;
            }
            bodies.push_back(b);
        }
        // (the aircraft on the ground: solid for the driven car as the cars are)
        if (eng.spacejet_) for (size_t i = 0; i < eng.spacejet_->flights.size(); ++i) {
            const SpacejetFlight& f = eng.spacejet_->flights[i];
            if (f.taxi < 0) continue;
            if (std::abs(f.pos.x - at.x) > 70.0f || std::abs(f.pos.z - at.z) > 70.0f || std::abs(f.pos.y - at.y) > 30.0f) continue;
            PhysicsWorld::CarBody b;
            if (static uint32_t told = 0; !(told & (1u << (uint32_t(f.taxi) & 31u)))) {
                told |= 1u << (uint32_t(f.taxi) & 31u);
                log::infof("[taxi] aircraft %d at (%.1f, %.1f, %.1f) is a solid body for the driven car at (%.1f, %.1f, %.1f)", f.taxi, f.pos.x, f.pos.y, f.pos.z, at.x, at.y, at.z);
            }
            b.key = 5000u + uint32_t(f.taxi); b.body = aircraft_body(f.pos, f.fwd);
            b.boxes = aircraft_boxes().data(); b.n_boxes = aircraft_boxes().size();
            bodies.push_back(b);
        }
        eng.physics_->vehicle_set_cars(bodies.data(), bodies.size(), dt);
        // (ROUND 6: A CAR ABOUT TO BE STRUCK IS A BODY OF FINITE MASS BEFORE THE TOUCH. The handover below comes when the two boxes
        //  overlap - a frame after the cage first met the other as a kinematic wall: at 90 km/h that frame took 10 m/s off the striker
        //  at once, the "hard first 50 ms" of rounds 4 and 5. Now a car that the driven car closes on above kDynamicClosing and will reach
        //  within two frames is made the body ahead of the touch.)
        if (eng.physics_->vehicle_is_cage()) {
            const Car* M = nullptr;
            for (Car& k : cars) {
                if (k.J==eng.jeep_) M=&k;
                else if (soft_pair && !k.J->net_driven && eng.physics_->vehicle_partner_motion(k.key,k.B,k.v))
                    k.box=box_of(*k.J,k.B);
                k.sweep=(soft_pair || k.J==eng.jeep_ || k.J->net_driven) && glm::distance(k.box.c,glm::vec2(at.x,at.z))<70.0f
                    ? box_of(*k.J,k.B,true) : k.box;
            }
            auto peer=[](const Car& o) {
                return o.agent<0 && !o.race && o.J->net_driven && o.J->net_owner && !o.J->net_mine;
            };
            auto eligible=[&](const Car& o) {
                return peer(o) || o.agent>=0 || (!o.race && !o.J->driving && (o.J->net_mine || o.J->net_owner==0));
            };
            // Check both axes of each car throughout the approach. A close
            // pass in the next lane should not reserve a live chassis.
            struct Approach { const Car* car; float time, closing; };
            std::vector<Approach> imminent;
            if (M) for (const Car& O : cars) {
                if (O.J==eng.jeep_ || !eligible(O) || (peer(O) && O.J->net_prediction_s<0)) continue;
                const glm::vec2 d = O.sweep.c - M->sweep.c;
                const float dl = glm::length(d);
                if (dl < 1e-3f) continue;
                const float horizon=peer(O) ? std::clamp(2.f*dt+.15f*O.J->net_prediction_s,.04f,.085f):2.f*dt;
                if (dl > 12.0f) {
                    const auto radius = [](const Box2& box) { return std::sqrt(box.hx*box.hx + box.hz*box.hz); };
                    if (dl > radius(M->sweep) + radius(O.sweep) + horizon*glm::length(M->v-O.v) + .15f) continue;
                }
                glm::vec2 n(0.0f);
                const float gap = box_gap(M->sweep, O.sweep, n);
                const float closing = glm::dot(M->v - O.v, n);
                if (peer(O)) {
                    // Include rolling side contact and cars approaching a stationary player.
                    if (gap > .08f + std::max(0.f, closing) * horizon || (gap>0 && closing<.05f)) continue;
                } else if (closing < (soft_pair ? 0.05f : crumple::kDynamicClosing) || gap > closing * 2.0f * dt + 0.15f) continue;
                if (std::abs(O.B[3].y - M->B[3].y) > 2.5f) continue;
                const float toi=soft_pair || peer(O) ? car_crash::time_of_impact(M->sweep,M->v,O.sweep,O.v,horizon,peer(O) ? .08f:.15f) : 0.0f;
                if (toi>=0) imminent.push_back({&O,toi,closing});
            }
            std::sort(imminent.begin(),imminent.end(),[](const Approach& a,const Approach& b) {
                if (a.time!=b.time) return a.time<b.time;
                if (a.closing!=b.closing) return a.closing>b.closing;
                return a.car->key<b.car->key;
            });
            for (const auto& approach : imminent) {
                const Car& O=*approach.car;
                float hx, z0, z1; O.J->body_box(hx, z0, z1);
                const glm::vec3 com(O.B * glm::vec4(0.0f, O.J->tune.com_height, 0.5f * (z0 + z1), 1.0f));
                if (peer(O)) {
                    // Predict the peer's share locally until the first post-impact update.
                    // Neither machine may claim the other player's car.
                    if (activate_pair(O,O.J->st.angular_velocity.y)) continue;
                    const float hold = std::clamp(O.J->net_prediction_s + .055f, .08f, .23f);
                    eng.physics_->vehicle_car_crash(O.key, O.mass, car_crash::plate_inertia(O.mass, O.box.hx, O.box.hz),
                        com, O.J->st.velocity, O.J->st.angular_velocity.y, O.B, hold, O.box.hx, O.box.hz, 0.f, O.J->tune.com_height);
                    continue;
                }
                float w0 = 0.0f;
                if (const auto it = X.shove.find(O.J); it != X.shove.end()) w0 = it->second.w;
                if (activate_pair(O,w0) || approach.closing < crumple::kDynamicClosing) continue;
                eng.physics_->vehicle_car_crash(O.key, O.mass, car_crash::plate_inertia(O.mass, O.sweep.hx, O.sweep.hz), com, glm::vec3(O.v.x, 0.0f, O.v.y), w0, O.B, 1.2f, O.sweep.hx, O.sweep.hz, 0.0f, O.J->tune.com_height);
            }
            // Follow only vehicles that are about to touch a live chassis.
            // Re-evaluate after promotion for a tightly packed queue. Use
            // the solved velocity, since the traffic view can be a tick old.
            // Clients may follow a second driven peer along the chain.
            // pair_target still restricts parked/NPC ownership to the host.
            if (eng.physics_->vehicle_has_pair() && !(pair_mode && pair_mode[0]=='0')) {
                // A missing proxy or a car already on the plate solver
                // must not block a different impact in the same frame.
                std::vector<const Car*> rejected;
                while (!eng.physics_->vehicle_pair_full()) {
                    const Car* next=nullptr;
                    float earliest=2.0f;
                    for (const Car& live : cars) {
                        if (live.J==eng.jeep_ || !eng.physics_->vehicle_in_pair(live.key)) continue;
                        for (const Car& other : cars) {
                            if (other.J==eng.jeep_ || eng.physics_->vehicle_in_pair(other.key)) continue;
                            if (peer(other)) {
                                if (other.J->net_prediction_s<0) continue;
                            } else if (!pair_target(other)) continue;
                            if (std::abs(live.B[3].y-other.B[3].y)>2.5f ||
                                glm::distance(live.sweep.c,other.sweep.c)>live.sweep.hz+other.sweep.hz+5.0f) continue;
                            glm::vec2 n(0);
                            const float gap=box_gap(live.sweep,other.sweep,n);
                            const float closing=glm::dot(live.v-other.v,n);
                            // The next car can still be stationary while the
                            // incoming load is travelling through the queue.
                            // Reserve only a narrow gap along the impact path.
                            float time=-1.0f;
                            if (gap<=0.15f+closing*2.0f*dt && (closing>=0.05f || gap<=0.08f))
                                time=car_crash::time_of_impact(live.sweep,live.v,other.sweep,other.v,2.0f*dt,0.15f);
                            if (time<0 && M && !imminent.empty() && gap<=0.5f && closing>=-0.1f &&
                                glm::dot(live.sweep.c-M->sweep.c,n)>0.0f && std::abs(glm::dot(n,live.sweep.az))>0.9f) {
                                const float incoming=glm::dot(M->v-other.v,n);
                                if (incoming>8.0f && gap<=0.15f+incoming*2.0f*dt)
                                    time=2.0f*dt+std::max(gap,0.0f)/incoming;
                            }
                            if (time<0 || (next && (time>earliest || (time==earliest && other.key>=next->key)))) continue;
                            if (std::find(rejected.begin(),rejected.end(),&other)!=rejected.end()) continue;
                            next=&other;
                            earliest=time;
                        }
                    }
                    if (!next) break;
                    const auto shove=X.shove.find(next->J);
                    if (!activate_pair(*next,peer(*next) ? next->J->st.angular_velocity.y : (shove==X.shove.end() ? 0.0f : shove->second.w))) rejected.push_back(next);
                }
            }
        }
    }
    });

    // ---- 2. who strikes whom
    const bool authority = !eng.npc_ || !eng.npc_->replica();
    // CRASHES ROUND 4 (2026-12-14; docs/ARCHITECTURE.md): what the driven car's cage pushed into a car of finite mass over the
    // last steps (PhysicsWorld::vehicle_car_crash) goes to that car's owner frame by frame - an NPC car's to the NPC engine (as a
    // crash slide: its driver's speed goes into it), a players' car that stands to its slide here. So both cars change speed over
    // the crush, as the cage's crumple zone gives, not in one frame.
    // speed, its deceleration, pitch, roll and height, and where the car it struck is ("[crash4] t ...")
    static const bool log4 = std::getenv("VIBE_LOG_CRASH4") != nullptr;      // VIBE_LOG_CRASH4=1: the driven car frame by frame for 1.5 s after its first blow (crashes round 4: speed, g, pitch, roll, the struck car)
    static float t4 = -1.0f, v4 = 0.0f; static const JeepState* o4 = nullptr; static glm::vec3 o4p(0.0f), me4(0.0f);
    if (log4 && sim && t4 >= 0.0f && t4 < 1.5f) {
        const glm::vec3 f = -glm::vec3(me.st.body[2]), u = glm::vec3(me.st.body[1]);
        const float v = glm::length(glm::vec2(me.st.velocity.x, me.st.velocity.z));
        const glm::vec3 op = o4 ? glm::vec3(o4->st.body[3]) : glm::vec3(0.0f);
        log::infof("[crash4] t %.3f s: driven %.2f m/s (%.1f g), pitch %+.1f roll %.1f deg, up %.2f m, moved %.2f m; struck car %.2f m from where it stood, %.2f m from the driven; NPC crash-slide pieces %d, refused by the guard %d",
                   double(t4), double(v), double((v4 - v) / dt / 9.81f), double(glm::degrees(std::asin(std::clamp(f.y, -1.0f, 1.0f)))), double(glm::degrees(std::acos(std::clamp(u.y, -1.0f, 1.0f)))),
                   double(me.st.body[3].y - me4.y), double(glm::distance(glm::vec2(me.st.body[3].x, me.st.body[3].z), glm::vec2(me4.x, me4.z))), double(glm::distance(op, o4p)), double(glm::distance(op, glm::vec3(me.st.body[3]))), [] { int a = 0, b = 0; npc::crash_slide_counts(a, b); return a; }(), [] { int a = 0, b = 0; npc::crash_slide_counts(a, b); return b; }());
        t4 += dt; v4 = v;
    }
    if (sim && eng.physics_) {
        static std::vector<PhysicsWorld::CarPush> pushes;
        eng.physics_->vehicle_take_car_pushes(pushes);
        for (const PhysicsWorld::CarPush& p : pushes) {
            {   // (round 5: its tilt, as the cage has it)
                const void* car = p.key < eng.jeep_all_.size() ? static_cast<const void*>(eng.jeep_all_[p.key]) : nullptr;
                for (const NpcCar& nc : eng.npc_cars_) if (p.key >= 1000u && nc.agent == int(p.key - 1000u)) car = nc.car;
                vibe::fn_part([&] {
                if (car) {
                    CarTilt& T = X.tilt[car];
                    const JeepState* J = static_cast<const JeepState*>(car);
                    if (T.fed == 0) { float hx, z0, z1; J->body_box(hx, z0, z1); T.zmid = 0.5f * (z0 + z1); T.c.mass = J->tune.mass; T.c.com_h = J->tune.com_height; T.c.half_track = 0.85f * hx; T.c.half_wb = 0.31f * (z1 - z0); }
                    T.s.pitch = p.pitch; T.s.roll = p.roll; T.s.wp = p.wp; T.s.wr = p.wr; T.s.lying = p.lying; T.fed = eng.frame_number_; T.plate = p.body;
                    T.handoff={};
                    if (p.soft) {
                        T.ground.w=-1e9f;
                        // The final push owns the last full pose. Release it once,
                        // after the physics world removes the partner. Never
                        // declare a wreck while a live rollover is still in flight.
                        if (!eng.physics_->vehicle_in_pair(p.key)) {
                            const auto& motion=p.soft->motion;
                            const auto back=glm::vec3(motion.body[2]);
                            const float yaw=std::atan2(back.x,back.z);
                            T.plate=eng.sys<CarGroundSys>().car_on_ground(*J,glm::vec3(motion.body[3]),yaw);
                            T.ground=glm::vec4(glm::vec3(T.plate[3]),yaw);
                            T.s=T.handoff.capture(T.plate,motion.body,motion.angular_velocity);
                            if (T.sent<=-2.f) T.sent=-1.f;
                        }
                    }
                    if (p.key < 5000u) {      // (ROUND 8: a car the cage pushes - of the traffic or a players' - is drawn where the cage has it NOW - its own placing came before this in the frame and drew last frame's place: 0.57 m a frame at 124 km/h closing, 0.36 m of drawn overlap)
                        JeepState& NJ = *const_cast<JeepState*>(J);
                        const PhysicsWorld::VehicleState was = NJ.st;
                        if (p.soft) {
                            NJ.st = p.soft->motion;
                            // The shell already carries the structural crush. Add only
                            // sheet-metal detail and abrasion at the loaded material.
                            if (eng.cdmg_ && (p.soft->strongest>3.f || p.soft->bang_speed>0 || p.soft->debris_speed>0)) {
                                if ((p.soft->bang_speed>0 || p.soft->slip>1.2f) && eng.cdmg_->bangs.size()<32)
                                    eng.cdmg_->bangs.push_back({p.at,p.soft->bang_speed,p.soft->slip});
                                if (p.soft->debris_speed>0 && eng.cdmg_->fx_hits.size()<16)
                                    eng.cdmg_->fx_hits.push_back({p.at,-p.n_in,p.soft->debris_speed});
                                auto finish = [&](JeepState& owner,glm::vec3 point,glm::vec3 inward) {
                                    auto* damage = eng.cdmg_->car(owner,true);
                                    // A downstream impact or a landing can change the
                                    // other car's speed without loading this contact.
                                    if (damage) damage->last_closing=std::max(damage->last_closing,
                                        p.soft->debris_speed);
                                    if (damage && car_damage::contact_mark(damage->st,point,
                                            glm::transpose(glm::mat3(owner.st.body))*inward,
                                            p.soft->strongest,p.soft->slip)) ++damage->changes;
                                };
                                finish(me,p.soft->skin_a,-p.n_in);
                                finish(NJ,p.soft->skin_b,p.n_in);
                            }
                            if (eng.cdmg_ && !p.soft->impacts.empty()) {
                                eng.cdmg_->struck_t=0.3f;
                                if (auto* damage=eng.cdmg_->car(NJ,true)) {
                                    damage->last_closing=std::max(damage->last_closing,p.peak);
                                    for (const auto& hit : p.soft->impacts)
                                        if (car_damage::contact_mark(damage->st,hit.point,
                                            glm::transpose(glm::mat3(NJ.st.body))*hit.inward,hit.strength,hit.slip))
                                            ++damage->changes;
                                }
                            }
                            if (eng.cdmg_) {
                                if (!p.soft->driver_dents.empty())
                                    if (auto* damage=eng.cdmg_->car(me,true))
                                        if (car_damage::skin_marks(damage->st,p.soft->driver_dents)) ++damage->changes;
                                bool bent=false;
                                for (int w=0;w<4;++w)
                                    bent |= p.soft->partner_hub[w]!=glm::vec3(0) || p.soft->partner_arms[w]>0;
                                bool worn=false;
                                for (const auto& h:p.soft->history) worn |= h.changed();
                                if (bent || worn || p.soft->impressions[0].mm || !p.soft->partner_dents.empty()) {
                                    if (auto* damage=eng.cdmg_->car(NJ,true)) {
                                        if (damage->st.panels(p.soft->impressions)) ++damage->changes;
                                        if (worn && damage->st.remember(p.soft->history)) {
                                            damage->net_sent=~0u;
                                            damage->placed_dirty=true;
                                        }
                                        if (bent && car_damage::hub_damage(damage->st,p.soft->partner_hub,NJ.tune.wheel_pos,p.soft->partner_arms)) {
                                            damage->net_sent=0xFFFFFFFFu;
                                            damage->placed_dirty=true;
                                            sync_wheels(p.key,NJ,*damage);
                                        }
                                        if (car_damage::skin_marks(damage->st,p.soft->partner_dents)) ++damage->changes;
                                    }
                                }
                            }
                            if (eng.cdmg_ && !p.soft->nodes.empty()) {
                                auto* damage = eng.cdmg_->car(NJ,true);
                                if (damage && damage->st.cage.pos.size() == p.soft->nodes.size() &&
                                    damage->st.cage.beams.size() == p.soft->rest.size()) {
                                    damage->st.cage.pos = p.soft->nodes;
                                    for (size_t i=0; i<p.soft->rest.size(); ++i) damage->st.cage.beams[i].rest = p.soft->rest[i];
                                    car_damage::shell_damage(damage->st,NJ.tune.wheel_pos,NJ.tune.wheel_radius);
                                    // Let the same yielding beams damage nearby parts on either vehicle.
                                    if (!p.soft->point_load.empty())
                                        car_damage::overload(damage->st, damage->model->pieces, p.soft->nodes,
                                            p.soft->point_load, car_damage::kHpPerMetre, &p.soft->beam_load);
                                    ++damage->st.gen; ++damage->changes;
                                    sync_wheels(p.key,NJ,*damage);
                                    damage->placed_dirty = true;
                                }
                            }
                        } else {
                            NJ.st.body = p.body * crash_tilt_m(X.tilt, &NJ);
                            for (int w = 0; w < 4; ++w) {
                                NJ.st.rolling_scale[w]=0;
                                NJ.st.wheel[w]=NJ.st.body*glm::translate(glm::mat4(1),NJ.wheel_pos[w]);
                            }
                        }
                        NJ.body_prev = was.body;
                        if (eng.net_ && p.key >= 1000u && (p.contacts > 0 || (p.soft && !p.soft->impacts.empty())))
                            eng.net_->traffic().touch(int(p.key-1000u),eng.frame_clock_s_);
                        if (NJ.shuttle_slot < 0 || NJ.shuttle_hit || p.contacts > 0 || (p.soft && !p.soft->impacts.empty()))
                            eng.sys<CarSeatsSys>().jeep_place(NJ, was, dt);
                    }
                    // (ROUND 6: THE DRAWN DENTS FOLLOW THE CRUSH - each car's share of the pair's crush, engine/crumple.h. Where the drawn dent is
                    //  8 cm and more short of it, a blow at the contact deepens it - the dent crush_depth gives that closing; so the two crushed
                    //  shapes meet instead of passing into each other: a 90 km/h head-on was 1 - 1.5 m in at its nearest, round 5)
                    if (!p.soft && eng.cdmg_ && p.contacts > 0 && glm::dot(p.n_in, p.n_in) > 0.5f) {
                        auto top_up = [&](JeepState& J, float want, float& drawn, glm::vec3 n_out, int agent) {
                            const float extra = want - drawn;
                            if (extra < 0.08f) return;
                            const float closing = std::min(20.0f, 2.0f + extra / (car_damage::kDentShare * 0.0168f));      // (round 7: 20 m/s a blow at most - a 124 km/h head-on topped the jeep up by 1.4 m in a few blows and folded it in half)
                            if (agent >= 0) car_npc_impact(agent, p.at, n_out, closing, true);
                            else eng.cdmg_->hit(J, p.at, n_out, closing, 0.0f, "the crush of a crash (round 6)");
                            drawn = want;
                        };
                        const int ag = p.key >= 1000u && p.key < 5000u ? int(p.key - 1000u) : -1;
                        // (ROUND 7: THE STRUCK CAR FOLDS BY ITS OWN BEAMS - a cage_car of its own for the crash's seconds (its kind's cage, tune),
                        //  standing on the ground (StruckGround), given at the contact what the driven car's cage gave it - that push at the
                        //  contact and the same back at its centre (it is the plate that moves it: its own cage only folds), more where its
                        //  crush falls behind the pair's share (crumple.h): its beams yield, the bend goes into its drawn damage as the driven
                        //  car's does. off by default since round 9 - VIBE_CRASH_CAGE7=1 turns it on.)
                        static const bool no_cage7 = [] { const char* e = std::getenv("VIBE_CRASH_CAGE7"); return !(e && e[0] == '1'); }();      // VIBE_CRASH_CAGE7=1: a struck car folds by a beam cage of its own (crashes round 7); off by default since round 9 - its drawn crush is the footprint's (exact), and in the round-9 offset run its own cage squashed the struck roadster flat
                        JeepState& SJ = *const_cast<JeepState*>(J);
                        bool caged = false;
                        if (!no_cage7 && SJ.tune.cage_nodes.size() >= 8 && SJ.tune.cage_beams.size() >= 8) {
                            int live = 0; for (const auto& kv : X.tilt) if (kv.second.cage) ++live;
                            if (!T.cage && live < kMaxStruckCages && T.cage_in >= 0.0f) {
                                cage_car::Params P; P.d = SJ.tune; P.nodes = SJ.tune.cage_nodes; P.beams = SJ.tune.cage_beams; P.chassis_k = SJ.tune.chassis_k; P.chassis_damp = SJ.tune.chassis_damp;
                                glm::mat4 pose = p.body; pose[3].y += 0.05f;
                                T.cage = std::make_shared<cage_car::Car>();
                                T.cage->init(P, pose); T.cage->input(0.0f, 0.0f, 1.0f, 1.0f, 0.0f); T.cage_in = 0.0f;
                                if (log4) log::infof("[crash7]   %s folds by its own cage (%zu points, %zu beams)", SJ.dir.c_str(), P.nodes.size(), P.beams.size());
                            }
                            if (T.cage) {
                                caged = true; T.cage_t = 0.0f;
                                const auto t0 = std::chrono::steady_clock::now();
                                cage_car::Car& K = *T.cage;
                                const glm::mat4 toK = K.pose() * glm::inverse(p.body);      // (the plate's frame -> where its cage stands)
                                const glm::vec3 at(toK * glm::vec4(p.at, 1.0f)), nin = glm::normalize(glm::vec3(toK * glm::vec4(p.n_in, 0.0f)));
                                float J = 0.0f;      // (round 8: only what its fold lags the pair's share - the plate's whole push on top folded it 1.28 m for a share of 0.60)
                                J += std::min(SJ.tune.mass * 3.0f, 12000.0f * std::max(0.0f, p.crush_b - T.cage_in));      // (behind the pair's share: pushed on)
                                if (J > 1.0f) { K.local_impulse(nin * J, at, 0.6f); K.local_impulse(-nin * J, at + nin * 3.0f, 1.2f); }      // (round 7: the same back on the same line, at its far end - a squeeze with no turn in it: back at its centre the push tipped the cage on to its roof in the 124 km/h run and its bend was drawn upside down)
                                StruckGround G; G.h = [&](float x, float z) { return surface(x, z); };
                                K.step(dt, G);
                                std::vector<glm::vec3> local; std::vector<float> rest;
                                bool sane = K.rotation()[1].y > 0.85f;      // (round 7: its own cage is only a shape - one that tipped over is no shape to draw: let go, the top-up blow from here)
                                if (!sane) { T.cage.reset(); caged = false; T.cage_in = -1.0f; }      // (cage_in -1: given up - not made again for this crash)
                                if (sane && K.take_bent(local, rest))
                                    if (auto* C = eng.cdmg_->car(SJ, true); C && local.size() == C->st.cage.pos.size() && rest.size() == C->st.cage.beams.size()) {
                                        C->st.cage.pos = local;
                                        for (size_t b = 0; b < rest.size(); ++b) C->st.cage.beams[b].rest = rest[b];
                                        { const glm::vec3 wp[4] = { SJ.wheel_pos[0], SJ.wheel_pos[1], SJ.wheel_pos[2], SJ.wheel_pos[3] }; car_damage::align_from_bend(C->st, wp); }
                                        ++C->st.gen; ++C->changes;
                                        // (how far it has folded where it is struck: the most a point within 0.6 m of the contact moved in)
                                        const glm::vec3 la(glm::inverse(p.body) * glm::vec4(p.at, 1.0f)), ln = glm::normalize(glm::vec3(glm::inverse(p.body) * glm::vec4(p.n_in, 0.0f)));
                                        for (size_t q = 0; q < local.size() && q < SJ.tune.cage_nodes.size(); ++q)
                                            if (glm::distance(SJ.tune.cage_nodes[q], la) < 0.6f) T.cage_in = std::max(T.cage_in, glm::dot(local[q] - SJ.tune.cage_nodes[q], ln));
                                        T.dent = std::max(T.dent, T.cage_in);
                                    }
                                if (log4) log::infof("[crash7]   its own cage: folded %.2f m where struck (the pair's share %.2f), %.3f ms", double(T.cage_in), double(p.crush_b),
                                                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
                            }
                        }
                        // (ROUND 8: THE DRAWN DENT IS THE PHYSICAL CRUSH. Its face toward the driven car is crushed in by ITS share of the pair's
                        //  crush, flat, where the two touch (car_damage::crush_plane) - exactly what the cage's hard contact holds it out of; the
                        //  driven car's own share is in its cage's nodes (cage_car crush_and_hold) and drawn from there. No top-up blows: round 6/7's
                        //  drew more or less than the physics had, and the meshes overlapped. The drawn overlap of the two is measured and logged.)
                        (void)caged; (void)ag;
                        if (auto* C = eng.cdmg_->car(SJ, true); C && glm::dot(p.n_in, p.n_in) > 0.5f) {
                            const glm::mat4 inv = glm::inverse(SJ.st.body);
                            const glm::vec3 nl0(inv * glm::vec4(-p.n_in, 0.0f)), al(inv * glm::vec4(p.at, 1.0f));
                            const glm::vec3 nl = glm::length(glm::vec2(nl0.x, nl0.z)) > 1e-3f ? glm::normalize(glm::vec3(nl0.x, 0.0f, nl0.z)) : glm::vec3(0.0f, 0.0f, -1.0f);      // (round 9: level - a contact turned up the ramp crushed the struck roadster flat from above in the offset run)
                            // (ROUND 9: only where the driven car is - the footprint across its face, tapering 0.3 m beyond - as the physics holds it)
                            const glm::vec3 fw = p.fp1 - p.fp0;
                            if (glm::length(glm::vec2(fw.x, fw.z)) > 0.02f) {
                                const glm::vec3 tl = glm::normalize(glm::vec3(inv * glm::vec4(glm::normalize(glm::vec3(fw.x, 0.0f, fw.z)), 0.0f)));
                                const float ua = glm::dot(glm::vec3(inv * glm::vec4(p.fp0, 1.0f)), tl), ub = glm::dot(glm::vec3(inv * glm::vec4(p.fp1, 1.0f)), tl);
                                // (round 9: counted from its BOX - what the physics holds - not its drawn face: where the drawn nose stands out past the box, by that much more; the
                                //  low roadster's drawn nose stood 0.2 - 0.4 m into the jeep through every crush)
                                float hx = 1.0f, z0 = -2.2f, z1 = 2.2f; SJ.body_box(hx, z0, z1);
                                float boxf = -1e9f, drawf = -1e9f;
                                for (float sx : { -hx, hx }) for (float sz : { z0, z1 }) boxf = std::max(boxf, glm::dot(glm::vec3(sx, 0.0f, sz), glm::vec3(nl.x, 0.0f, nl.z)));
                                for (const glm::vec3& r0 : C->st.cage.rest) drawf = std::max(drawf, glm::dot(glm::vec3(r0.x, 0.0f, r0.z), glm::vec3(nl.x, 0.0f, nl.z)));
                                const float out = std::clamp(drawf - boxf, 0.0f, 0.3f);
                                // (round 10: only while its crush grows - the face then met. Turning after the blow, every face it showed the jeep was crushed by its whole share in turn, and
                                //  the struck roadster ended a flat sliver on the road, round 9's offset runs)
                                if (p.crush_b > T.cb_drawn + 1e-3f) {
                                    if (car_damage::crush_footprint(C->st.cage, nl, tl, std::min(ua, ub), std::max(ua, ub), 0.3f, p.crush_b + out)) { ++C->st.gen; ++C->changes; }
                                    T.cb_drawn = p.crush_b;
                                }
                            }
                            (void)al;
                            if (auto* M = eng.cdmg_->car(me, false); M && !M->morph_pending) {      // (ROUND 8: the driven car's bend read NOW - its damage tick read it before this frame's step: a frame behind, 0.2 - 0.4 m of drawn overlap at 124 km/h)
                                std::vector<glm::vec3> loc; std::vector<float> rst;
                                if (eng.physics_->vehicle_take_cage_bent(loc, rst) && loc.size() == M->st.cage.pos.size() && rst.size() == M->st.cage.beams.size()) {
                                    M->st.cage.pos = loc;
                                    for (size_t b = 0; b < rst.size(); ++b) M->st.cage.beams[b].rest = rst[b];
                                    ++M->st.gen; ++M->changes;
                                }
                            }
                            if (auto* M = eng.cdmg_->car(me, false)) {
                                const float ov = car_damage::cage_overlap(M->st.cage, me.st.body, C->st.cage, SJ.st.body);
                                T.vis = std::max(T.vis, ov);
                                if (log4 || std::getenv("VIBE_LOG_CRASH8")) log::infof("[crash8]   physical overlap past the crushed surfaces %.3f m; drawn overlap now %.3f m (most %.3f m); crush striker %.2f struck %.2f m; the footprint %.2f m wide", double(p.overlap), double(ov), double(T.vis), double(p.crush_a), double(p.crush_b), double(glm::length(glm::vec2(p.fp1.x - p.fp0.x, p.fp1.z - p.fp0.z))));      // VIBE_LOG_CRASH8=1: the drawn overlap of the two crashed cars, frame by frame (crashes round 8)
                            }
                        }
                    }
                }
                });
            }
            if (static const bool lg7 = std::getenv("VIBE_LOG_CRASH7") != nullptr; lg7) log::infof("[crash7] frame %llu: car %u a body of finite mass - %d contacts, its plate at (%.2f, %.2f), the driven car at (%.2f, %.2f)", (unsigned long long)eng.frame_number_, p.key, p.contacts, double(p.body[3].x), double(p.body[3].z), double(me.st.body[3].x), double(me.st.body[3].z));      // VIBE_LOG_CRASH7=1: every frame, every car the driven car's cage has as a body of finite mass (crashes round 7)
            if (glm::length(p.dv) < 1e-3f && std::abs(p.dw) < 1e-3f) continue;
            if (p.key >= 1000u && p.key < 5000u) {
                const int agent = int(p.key - 1000u);
                if (authority) { if (eng.npc_) eng.npc_->push_car(agent, glm::vec3(p.dv.x, 0.0f, p.dv.z), -p.dw, true); }
                else if (eng.net_) {
                    net::Event e{};
                    e.kind = net::Event::NpcCarPush; e.from = eng.net_->id(); e.to = uint32_t(agent);
                    e.a[0] = p.dv.x; e.a[2] = p.dv.z; e.b[0] = -p.dw;
                    e.v = 1.f; // Part of a crush. Transfer the moving driver's speed on the first piece.
                    eng.net_->send_event(e);
                }
            } else if (p.key < eng.jeep_all_.size()) {
                JeepState* c = eng.jeep_all_[p.key];
                if (c == eng.jeep_ || c->driving) continue;
                CarTrafficState::Shove& S = X.shove[c];
                if (!c->net_mine) { c->net_mine = true; c->net_owner = 0; c->net_driven = false; c->net_send = 0.0f; S.claim = 1.5f; }
                S.v += glm::vec2(p.dv.x, p.dv.z); S.w = std::clamp(S.w + p.dw, -3.5f, 3.5f);
                if (p.soft) { S.v = {p.soft->motion.velocity.x,p.soft->motion.velocity.z}; S.w = p.soft->motion.angular_velocity.y; }
                S.loose = npc::car_slide::rule().loose_time;
            }
            if (log4) { const JeepState* oc = p.key < eng.jeep_all_.size() ? eng.jeep_all_[p.key] : nullptr; for (const NpcCar& nc : eng.npc_cars_) if (p.key >= 1000u && nc.agent == int(p.key - 1000u)) oc = nc.car;
                if (oc) log::infof("[crash4]   push %.2f m/s, %d contacts, crushed %.2f of %.2f m%s; the plate %.2f m from the drawn car (plate at %.2f, %.2f; drawn %.2f, %.2f)", double(glm::length(p.dv)), p.contacts, double(p.crushed), double(p.zone), p.unload ? " (unloading)" : "", double(glm::distance(glm::vec2(p.body[3].x, p.body[3].z), glm::vec2(oc->st.body[3].x, oc->st.body[3].z))), double(p.body[3].x), double(p.body[3].z), double(oc->st.body[3].x), double(oc->st.body[3].z)); }
            if (log4) log::infof("[crash7]   what rolled it so far (rad/s): its contact %+.2f, its tyres' scrub %+.2f, a kerb %+.2f; crush: striker %.2f, struck %.2f m", double(p.roll_contact), double(p.roll_trip), double(p.roll_kerb), double(p.crush_a), double(p.crush_b));
            if (crash_log) log::infof("[cars] crash4: car %u pushed by the cage %.2f m/s (most in a step %.2f), turning %+.2f rad/s", p.key, double(glm::length(p.dv)), double(p.peak), double(p.dw));
        }
    }
    // (round 5: a struck car's tilt after the cage let it go - stepped here until it settles; one that lies on its side or roof stays
    //  so, and a car of the traffic that does is its driver's end of the drive: driverless - it stops, its people get out, the
    //  recovery truck comes for it - npc::World::kill)
    vibe::fn_part([&] {
    for (auto it = X.tilt.begin(); it != X.tilt.end();) {
        CarTilt& T = it->second;
        bool here = false; int agent = -1;
        for (const JeepState* k : eng.jeep_all_) if (k == it->first) here = true;
        for (const NpcCar& nc : eng.npc_cars_) if (nc.car == it->first) { here = true; agent = nc.agent; }
        if (!here) { it = X.tilt.erase(it); continue; }
        if (T.fed != eng.frame_number_) {
            T.handoff.advance(dt);
            car_tilt::step(T.s, T.c, dt);
        }
        if (T.cage && T.fed != eng.frame_number_ && (T.cage_t += dt) > 0.6f) T.cage.reset();      // (round 7: its own cage lives while it is pushed, and a little after)
        // (ROUND 6: A STRUCK NPC CAR'S TILT GOES OVER THE NETWORK - Event::CarTilt, protocol 61: the machine whose cage struck it
        //  tells it ten times a second until it settles, and once when it comes to lie; the others step it between - car_tilt_net.h)
        if (T.fed != 0 && agent >= 0 && eng.net_ && T.sent > -2.0f && (T.sent >= 0.0f || !car_tilt::settled(T.s))) {      // (round 7: from its first tip on - a car made a body ahead of a touch that never came, or not tipped yet, was told once as settled and never again)
            T.sent = std::max(T.sent, 0.0f) + dt;
            const bool done7 = T.s.lying || (car_tilt::settled(T.s) && T.fed + 30 < eng.frame_number_);      // (round 7: settled only once the cage has let it go - in the LAN run the first frame of the blow, not yet tipped, read as settled and ended the telling)
            if (T.sent >= 0.1f || done7) {
                net::Event e{};
                e.kind = net::Event::CarTilt; e.from = eng.net_->id(); e.to = uint32_t(agent);
                car_tilt_net::pack(T.s, e.a, e.b);
                if (T.s.lying) eng.net_->traffic().touch(agent,eng.frame_clock_s_);
                eng.net_->send_event(e);
                T.sent = done7 ? -2.0f : 0.0f;
            }
        }
        // (ROUND 6: a players' car still tipping - or lying - after its slide stopped: laid on the ground and tipped by its tilt every
        //  frame, so what is drawn AND its boxes for the physics (st.body: the driven car's contacts, shots, people) follow it on to
        //  its side or roof - round 5 left the body as the slide's last frame had it, upright)
        JeepState* pc = nullptr;
        for (JeepState* k : eng.jeep_all_) if (k == it->first) pc = k;
        if (pc && pc != eng.jeep_ && !pc->driving && pc->net_owner == 0 && pc->posed && T.fed + 1 < eng.frame_number_) {
            const auto sh = X.shove.find(pc);
            glm::vec4& g = T.ground;
            if (sh != X.shove.end() && (glm::length(sh->second.v) >= 0.03f || std::abs(sh->second.w) >= 0.03f)) { /* (sliding: the slide lays it and keeps `ground`) */ }
            else {
                if (g.w < -1e8f) {      // (where it stands untipped: the body less its tilt, once - then kept, nothing drifts)
                    const glm::mat4 G0 = pc->st.body * glm::inverse(crash_tilt_m(X.tilt, pc));
                    const glm::vec3 fw = -glm::vec3(G0[2]);
                    g = glm::vec4(glm::vec3(G0[3]), std::atan2(-fw.x, -fw.z));
                }
                pc->body_prev = pc->st.body;
                pc->st.body = eng.sys<CarGroundSys>().car_on_ground(*pc, glm::vec3(g), g.w) * crash_tilt_m(X.tilt, pc);
                for (int w = 0; w < 4; ++w) pc->st.wheel[w] = pc->st.body * glm::translate(glm::mat4(1.0f), pc->wheel_pos[w]);
                pc->st.velocity = pc->st.angular_velocity = glm::vec3(0.0f);
                eng.sys<CarSeatsSys>().jeep_place(*pc, pc->st, dt);
            }
        }
        if (T.s.lying && !T.told) {
            T.told = true;
            if (agent >= 0 && agent < npc::kMaxAgents && eng.npc_ && authority) eng.npc_->kill(agent);
            log::infof("[cars] a struck car (%s) lies on its %s", static_cast<const JeepState*>(it->first)->dir.c_str(), std::abs(T.s.roll) > 2.5f ? "roof" : "side");
        }
        if (log4 && t4 >= 0.0f && t4 < 1.5f) log::infof("[crash4]   struck car tilt: pitch %+.1f roll %+.1f deg%s", double(glm::degrees(T.s.pitch)), double(glm::degrees(T.s.roll)), T.s.lying ? " (lying)" : "");
        if (T.handoff.remaining<=0 && car_tilt::settled(T.s) && T.fed + 2 < eng.frame_number_) { it = X.tilt.erase(it); continue; }
        ++it;
    }
    });
    vibe::fn_part([&] {
    for (size_t a = 0; a < cars.size(); ++a) {
        const Car A = cars[a];
        if (!A.mover) continue;
        const bool a_mine = A.J == eng.jeep_ && sim;
        if (A.agent >= 0 && !authority) continue;                  // (what an NPC car strikes is the host's to say)
        for (size_t b = 0; b < cars.size(); ++b) {
            if (a == b) continue;
            Car& T = cars[b];
            const bool t_npc = T.agent >= 0;
            const bool t_mine = T.J == eng.jeep_ && sim;
            if (race_field && race_field->contains(A.J) && race_field->contains(T.J)) continue;
            // Traffic inside the group already exchanged its impulse and
            // material damage in the shared solve.
            if (soft_pair && !a_mine && !t_mine &&
                eng.physics_->vehicle_in_pair(A.key) && eng.physics_->vehicle_in_pair(T.key)) continue;
            // (2026-12-03: two cars of the traffic strike each other too - the host's to say, each pair once -, and a
            //  traffic car that runs into the simulated one dents both; else as before: an NPC car is struck by this
            //  machine's own car, a standing players' car by whatever moves)
            //  2026-12-09: the race's AI cars - struck by the simulated car (the pair seen once, from its side: it is always
            //  a mover), and by each other (each pair once)
            if (t_npc && A.agent >= 0) { if (T.mover && b < a) continue; }
            else if (A.race && T.race) { if (b < a) continue; }
            else if (t_mine) { if (A.agent < 0) continue; }
            else if (T.race) { if (!a_mine) continue; }
            else if (t_npc ? !a_mine : !T.target) continue;
            if (glm::distance(A.box.c, T.box.c) > 9.0f || std::abs(A.J->st.body[3].y - T.J->st.body[3].y) > 2.5f) continue;
            glm::vec2 n(0.0f);
            const float gap = box_gap(A.box, T.box, n);
            if (gap > 0.14f + glm::length(A.v - T.v) * dt * 2.0f) continue;      // (out of reach this step and the next; the sweep below says whether they meet)
            // (nobody's car: the machine whose car struck it takes it over)
            const bool a_ours = a_mine || A.agent >= 0 || A.J->net_mine || A.race;
            if (!t_npc && !T.J->net_mine && !a_ours) continue;
            auto take_over = [&](CarTrafficState::Shove& S) {
                if (T.J->net_mine || T.race) return;
                T.J->net_mine = true; T.J->net_owner = 0; T.J->net_driven = false; T.J->net_send = 0.0f;
                S.claim = 1.5f;
            };
            // ONE BLOW FOR BOTH (2026-12-03; engine/car_crash.h, tests [crash]): the impulse from the speed the
            // two points of contact close at, the masses and the inertias, friction along the surfaces; the
            // energy gone split by how stiff each car is where it was struck; each car's share as a speed into
            // a wall - which is what its crumple field takes. Swept over two steps (no tunnelling).
            car_crash::Box ba, bt;
            ba.c = A.box.c; ba.ax = A.box.ax; ba.az = A.box.az; ba.hx = A.box.hx; ba.hz = A.box.hz;
            bt.c = T.box.c; bt.ax = T.box.ax; bt.az = T.box.az; bt.hx = T.box.hx; bt.hz = T.box.hz;
            // WHEN: in the step in which they meet, not before (2026-12-03: it was "this step or the next" and at
            // 35 m/s of closing the blow fell with 1.2 m of air between the cars). `time_of_impact` over two steps
            // (nothing passes through); the blow falls once the contact is within this step - within HALF a step
            // for cars that only this code moves (next step they are within the skin, or a hand's breadth in) -,
            // and it is worked out WHERE THEY MEET: both outlines moved on to the moment of contact.
            float toi = 0.0f;
            if (gap > 0.14f) {
                toi = car_crash::time_of_impact(ba, A.v, bt, T.v, dt * 2.0f, 0.14f);      // (the share of the two steps)
                if (toi >= 0.0f) toi *= dt * 2.0f;
                if (toi < 0.0f || toi > ((a_mine || t_mine) ? dt : dt * 0.5f)) continue;
            }
            Car A2 = A, T2 = T;
            if (toi > 0.0f) {
                A2.box.c += A.v * toi; T2.box.c += T.v * toi;
                ba.c = A2.box.c; bt.c = T2.box.c;
                glm::vec2 n2(0.0f);
                box_gap(A2.box, T2.box, n2);
                if (glm::dot(n2, n2) > 0.5f) n = n2;
            }
            auto body_of = [&](const Car& k) {
                car_crash::Body b;
                b.mass = k.mass; b.pos = k.box.c; b.vel = k.v; b.fwd = -k.box.az; b.half_w = k.box.hx; b.half_l = k.box.hz;
                if (k.J == eng.jeep_ && sim) {
                    b.w = k.J->st.angular_velocity.y;
                    if (const float iy = eng.physics_ ? eng.physics_->vehicle_cage_yaw_inertia() : 0.0f; iy > 0.0f) b.inertia = iy;      // (the cage's own, not the plate's: 2026-12-04 round 4)
                }
                else if (k.race) b.w = k.J->st.angular_velocity.y;      // (a race car turns as its own cage does)
                else if (const auto it = X.shove.find(k.J); it != X.shove.end()) b.w = it->second.w;
                if (eng.cdmg_) if (auto* c = eng.cdmg_->car(*k.J, false); c && c->model) b.toughness = c->model->toughness;
                return b;
            };
            const glm::vec2 hit_p = car_crash::contact(ba, bt);
            const car_crash::Result R = car_crash::solve(body_of(A2), body_of(T2), hit_p, n, -1.0f, -1.0f);
            // (two of the traffic: only a real blow - they brush past each other at junctions and in the bays, and that is
            //  the NPC engine's business, not a crash)
            const bool npc_pair = t_npc && A.agent >= 0;
            // (a car of the traffic that backs - a manoeuvre, npc/manoeuvre.h - and touches something has not rammed it:
            //  as between two of the traffic, only a real blow counts; the physics' body still holds the cars apart)
            const float least = (npc_pair || (A.agent >= 0 && A.reversing)) ? 2.5f : 0.6f;
            const bool scrape = !npc_pair && !(A.agent >= 0 && A.reversing) && !(R.hit && R.closing > 0.6f) && gap < 0.06f && std::abs(R.slide) > 2.5f;
            if ((R.hit && R.closing > least) || scrape) {
                const size_t ta = t_npc ? size_t(T.agent) % size_t(npc::kMaxViews) : 0, aa = A.agent >= 0 ? size_t(A.agent) % size_t(npc::kMaxViews) : 0;
                if (t_npc ? X.npc_cool[ta] > 0.0f : (t_mine ? (A.agent >= 0 && X.npc_cool[aa] > 0.0f) : X.shove[T.J].cool > 0.0f)) continue;
                // CRASHES ROUND 4: the driven car's cage in a real crash with a car it can push (of the traffic, or a players'
                // car that stands) - that car becomes a body of finite mass in the cage's solve for 1.2 s (lengthened by
                // every blow after), and the blow is NOT dealt here in one frame: the cage's contact pushes both over the
                // crush (the pushes are handed over above). The damage below still goes by this solve's energy.
                bool paired = soft_pair && (a_mine || t_mine) && eng.physics_->vehicle_in_pair(a_mine ? T.key : A.key);
                bool dyn = paired;
                if (!paired && !scrape && (a_mine || t_mine) && eng.physics_->vehicle_is_cage() && R.closing >= crumple::kDynamicClosing) {
                    const Car& O = a_mine ? T : A;
                    if (O.agent >= 0 || (!O.race && O.J != eng.jeep_ && !O.J->driving && (O.J->net_mine || O.J->net_owner == 0))) {
                        float hx, z0, z1; O.J->body_box(hx, z0, z1);
                        const glm::vec3 com(O.B * glm::vec4(0.0f, O.J->tune.com_height, 0.5f * (z0 + z1), 1.0f));
                        float w0 = 0.0f;
                        if (const auto it = X.shove.find(O.J); it != X.shove.end()) w0 = it->second.w;
                        paired = activate_pair(O,w0);
                        dyn = paired || eng.physics_->vehicle_car_crash(O.key, O.mass, car_crash::plate_inertia(O.mass, O.box.hx, O.box.hz), com, glm::vec3(O.v.x, 0.0f, O.v.y), w0, O.B, 1.2f, O.box.hx, O.box.hz,
                                                             // (it gives as far as its drawn dent: the share of crush_depth the damage deals for its part of the energy - drawn = real
                                                             // (round 5: and at least 0.3 m - its bumper, foam and crash beam: with the dent alone, 0.1 m at 60 km/h, the contact went rigid in the
                                                             //  first frame - 22 g at 60, 34 g at 90 in the game)
                                                             0.0f, O.J->tune.com_height);      // (round 6: 0 - its crumple zone by its size, engine/crumple.h; its drawn dent follows the crush - the dent top-up after the pushes)
                        if (dyn) { CarTilt& T6 = X.tilt[O.J]; T6.dent = std::max(T6.dent, car_damage::kDentShare * car_deform::crush_depth(a_mine ? R.ebs_b : R.ebs_a, [&] { if (eng.cdmg_) if (auto* dc = eng.cdmg_->car(*O.J, false); dc && dc->model) return dc->model->toughness; return 1.0f; }()));
                                   T6.dent_me = std::max(T6.dent_me, car_damage::kDentShare * car_deform::crush_depth(a_mine ? R.ebs_a : R.ebs_b, 1.0f)); }      // (what the blow's damage draws: the dents the top-up adds to)
                    }
                }
                if (log4 && (a_mine || t_mine) && !scrape && t4 < 0.0f) {
                    t4 = 0.0f; v4 = glm::length(glm::vec2(me.st.velocity.x, me.st.velocity.z));
                    o4 = a_mine ? T.J : A.J; o4p = glm::vec3(o4->st.body[3]); me4 = glm::vec3(me.st.body[3]);
                    log::infof("[crash4] the blow: closing %.1f m/s, %s (%.0f kg on %.0f kg)%s", double(R.closing), car_crash::kind_name(R.kind), double(A.mass), double(T.mass), dyn ? " - over the crush, the other a body of finite mass" : " - one blow (as before)");
                }
                const float cool = scrape ? 0.12f : 0.3f;
                const glm::vec2 dv = (scrape || dyn) ? glm::vec2(0.0f) : R.dv_b, dva = (scrape || dyn) ? glm::vec2(0.0f) : R.dv_a;
                const float spin = (scrape || dyn) ? 0.0f : std::clamp(R.dw_b, -2.5f, 2.5f), spin_a = (scrape || dyn) ? 0.0f : std::clamp(R.dw_a, -2.5f, 2.5f);
                // (an NPC car's blow goes to the NPC engine - whose yaw turns the other way round -: by the host
                //  directly, by a client as Event::NpcCarPush)
                auto push_npc = [&](int agent, glm::vec2 d, float w) {
                    if (authority) { if (eng.npc_) eng.npc_->push_car(agent, glm::vec3(d.x, 0.0f, d.y), -w); }
                    else if (eng.net_) {
                        net::Event e{};
                        e.kind = net::Event::NpcCarPush; e.from = eng.net_->id(); e.to = uint32_t(agent);
                        e.a[0] = d.x; e.a[2] = d.y; e.b[0] = -w;
                        eng.net_->send_event(e);
                    }
                };
                const glm::vec3 p3(hit_p.x, 0.5f * (A.J->st.body[3].y + T.J->st.body[3].y) + 0.6f, hit_p.y), n3(n.x, 0.0f, n.y);
                const glm::vec3 imp_t = n3 * R.jn + glm::vec3(R.tangent.x, 0.0f, R.tangent.y) * R.jt;      // (on the struck car; minus it on the striker)
                if (t_npc) { X.npc_cool[ta] = cool; if (!scrape && !dyn) push_npc(T.agent, dv, spin); }
                else if (T.race) { X.shove[T.J].cool = cool - 0.05f; if (!scrape) eng.sys<RaceGameSys>().race_car_impulse(*T.J, imp_t, p3, true); }
                else if (!t_mine) {
                    CarTrafficState::Shove& S = X.shove[T.J];
                    take_over(S);
                    S.v += dv; S.w = std::clamp(S.w + spin, -2.5f, 2.5f); S.cool = cool - 0.05f;
                    if (!scrape) S.loose = npc::car_slide::rule().loose_time;      // (round 4, dyn: its speed comes from the cage frame by frame)      // (its handbrake does not hold against a blow: it rolls a moment)
                    T.v = S.v;
                }
                // (the striker: an NPC car slows and turns by its own share - it was not touched before; a car that
                //  slides after a blow likewise; a race car by its own cage. The simulated car: below, at the place it struck)
                if (A.agent >= 0) { X.npc_cool[aa] = cool; if (!scrape && !dyn) push_npc(A.agent, dva, spin_a); }
                else if (A.race) { if (!scrape) eng.sys<RaceGameSys>().race_car_impulse(*A.J, -imp_t, p3, true); }
                else if (!a_mine && !scrape) if (const auto it = X.shove.find(A.J); it != X.shove.end()) { it->second.v += dva; it->second.w = std::clamp(it->second.w + spin_a, -2.5f, 2.5f); }
                ++X.strikes;
                // (THE DAMAGE, car_damage.cpp: both cars at the point of contact, each by ITS share of the energy as
                //  a speed into a wall; a side-swipe hands on the sliding speed - a long shallow scrape as the
                //  point moves along the flank. NPC cars: car_npc_impact tells the other machines the blow.)
                const float slide = (scrape || R.kind == car_crash::SideSwipe) ? std::abs(R.slide) : 0.0f;
                if (eng.cdmg_ && paired) eng.cdmg_->struck_t = 0.3f;
                if (eng.cdmg_ && !paired) {
                    eng.cdmg_->struck_t = 0.3f;      // (this blow is dealt here: car_damage_tick does not deal the driven car's loss of speed again)
                    // (an NPC car's blow where it is DRAWN: the point found on its true outline - round 3, above - taken to its model)
                    auto drawn = [](const Car& k, glm::vec3 q, bool dir) { const glm::mat4 M = k.J->st.body * glm::inverse(k.B); return glm::vec3(M * glm::vec4(q, dir ? 0.0f : 1.0f)); };
                    const glm::vec3 pT = drawn(T, p3, false), nT = drawn(T, n3, true), pA = drawn(A, p3, false), nA = drawn(A, n3, true);
                    // (ROUND 8: in a crash over the crush (dyn) the DRIVEN car's dent is its cage's real crush (cage_car crush_and_hold) - its blow here only
                    //  marks and scratches it, 4 m/s at most: the energy's dent on top pulled its nose in a second time, ahead of the crush)
                    const float ebs_me_a = (dyn && A.J == eng.jeep_) ? 0.0f : R.ebs_a, ebs_me_b = (dyn && T.J == eng.jeep_) ? 0.0f : R.ebs_b;      // (round 9: none at all - even a 4 m/s blow set its cage to be morphed, and while that was pending its crush was not read: drawn 0.2 - 0.4 m behind the physics)
                    if (t_npc) { if (R.ebs_b >= 1.0f) car_npc_impact(T.agent, pT, -nT, R.ebs_b, true); else if (slide > 0.0f) eng.cdmg_->hit(*T.J, pT, -nT, 0.0f, slide, "was scraped"); }
                    else if (t_mine || T.J->net_mine || T.race) { if (eng.cdmg_->hit(*T.J, p3, -n3, ebs_me_b, slide, "was struck")) if (auto* tc = eng.cdmg_->car(*T.J, false)) tc->placed_dirty = true; }
                    if (A.agent >= 0) { if (R.ebs_a >= 1.0f) car_npc_impact(A.agent, pA, nA, R.ebs_a, true); else if (slide > 0.0f) eng.cdmg_->hit(*A.J, pA, nA, 0.0f, slide, "scraped a car"); }
                    else if (a_ours) eng.cdmg_->hit(*A.J, p3, n3, ebs_me_a, slide, "struck a car");
                }
                // (the simulated car gives up its share where it struck - the struck car is moved away by this blow
                //  at once, and the physics' own contact then only sees what is left of it)
                if (a_mine && !scrape && !dyn) {
                    const glm::vec3 imp = -(n3 * R.jn + glm::vec3(R.tangent.x, 0.0f, R.tangent.y) * R.jt);
                    if (eng.physics_->vehicle_is_cage()) eng.physics_->vehicle_local_impulse(imp, p3, 1.4f);
                    else eng.physics_->vehicle_impulse(imp * 0.6f, glm::vec3(p3.x, A.J->st.body[3].y + A.J->tune.com_height, p3.z));      // (the rigid car: its contact with the body takes the rest)
                }
                // (2026-12-03: and the simulated car STRUCK by a car of the traffic takes its share the same way - it
                //  was dented and stood where it was until the physics' body shouldered it aside)
                if (t_mine && !scrape && !dyn) {
                    const glm::vec3 imp = n3 * R.jn + glm::vec3(R.tangent.x, 0.0f, R.tangent.y) * R.jt;
                    if (eng.physics_->vehicle_is_cage()) eng.physics_->vehicle_local_impulse(imp, p3, 1.4f);
                    else eng.physics_->vehicle_impulse(imp * 0.6f, glm::vec3(p3.x, T.J->st.body[3].y + T.J->tune.com_height, p3.z));
                }
                // (a real crash: hazard lights on both, and the security centre is told - npc/security.h)
                const float worst = std::max(R.ebs_a, R.ebs_b);
                if (!scrape && worst > 3.0f) { eng.sys<CarLampsSys>().car_lamps_hazard(*A.J, 12.0f); eng.sys<CarLampsSys>().car_lamps_hazard(*T.J, 12.0f); }
                if (!scrape && worst > 5.0f && authority) eng.sys<CustodySys>().security_report(3 /* CarWreck */, p3, std::clamp(worst / 16.0f, 0.2f, 1.0f), 6.0f);
                if (lg || crash_log) log::infof("[cars] %s%s %s %s%s: %s, closing %.1f m/s (restitution %.2f), sliding %.1f (gap %.2f m); impulse %.0f + %.0f N s; it goes off at %.1f m/s turning %.2f rad/s, the striker loses %.1f m/s; %.0f kJ gone: as into a wall at %.0f km/h and %.0f km/h",
                                   A.J->dir.c_str(), a_mine ? " (simulated here)" : A.agent >= 0 ? " (NPC)" : "", glm::dot(A.v, A.v) < glm::dot(T.v, T.v) * 0.25f ? "was struck by" : "struck", T.J->dir.c_str(), t_npc ? " (NPC)" : t_mine ? " (simulated here)" : "", scrape ? "a scrape" : car_crash::kind_name(R.kind),
                                   double(R.closing), double(R.restitution), double(R.slide), double(gap), double(R.jn), double(R.jt), double(glm::length(dv)), double(spin), double(glm::length(dva)), double(R.energy * 0.001f), double(R.ebs_a * 3.6f), double(R.ebs_b * 3.6f));
            }
            else if (a_mine && gap < 0.10f && me.driving && me.throttle_in > 0.2f && !(t_npc && (!authority || !eng.npc_))) {
                // LEANING ON IT UNDER POWER (2026-12-09, the owner: "the player must be able to push other cars better"):
                // the drive force moves both cars - the pair speeds up by it over both masses (npc/car_slide.h push_accel),
                // the pushed car's brakes let go while it is pushed. Every kind of car: a players' car that stands, a car
                // of the traffic or a commuter's (the host's NPC engine), a race car (its own cage). Before: a players'
                // car only, at 9 m/s2 up to 1.8 m/s whatever the masses, and the NPC and race cars were walls.
                glm::vec3 f = -glm::vec3(me.st.body[2]);
                if (me.st.gear < 0) f = -f;
                if (glm::dot(glm::vec2(f.x, f.z), n) < 0.5f) continue;
                const float acc = npc::car_slide::push_accel(me.throttle_in, A.mass, T.mass);
                const float cap = std::max(glm::dot(A.v, n), 0.0f) + 1.0f;      // (it is pushed, not thrown: never more than a step ahead of the pusher)
                if (glm::dot(T.v, n) >= cap) continue;
                if (t_npc) eng.npc_->push_car(T.agent, glm::vec3(n.x, 0.0f, n.y) * (acc * dt), 0.0f);
                else if (T.race) eng.sys<RaceGameSys>().race_car_impulse(*T.J, glm::vec3(n.x, 0.0f, n.y) * (T.mass * acc * dt), glm::vec3(T.J->st.body * glm::vec4(0.0f, T.J->tune.com_height, 0.0f, 1.0f)), false);
                else {
                    CarTrafficState::Shove& S = X.shove[T.J];
                    take_over(S);
                    S.v += n * (acc * dt); S.loose = npc::car_slide::rule().loose_time;
                    T.v = S.v;
                }
                if (lg && eng.frame_number_ % 30 == 0) log::infof("[cars] %s leans on %s%s (%.0f kg on %.0f kg): %.2f m/s2, it moves at %.2f m/s", A.J->dir.c_str(), T.J->dir.c_str(), t_npc ? " (NPC)" : T.race ? " (race)" : "", double(A.mass), double(T.mass), double(acc), double(glm::dot(T.v, n)));
            }
        }
    }
    });

    // ---- 3. the struck cars slide, less and less
    vibe::fn_part([&] {
    for (auto it = X.shove.begin(); it != X.shove.end();) {
        CarTrafficState::Shove& S = it->second;
        JeepState* c = nullptr;
        for (JeepState* k : eng.jeep_all_) if (k == it->first) c = k;
        if (c) if (const auto tf = X.tilt.find(c); tf != X.tilt.end() && tf->second.fed == eng.frame_number_) { ++it; continue; }      // (round 8: the cage has it this frame and it is drawn where the cage has it - above; sliding it on too put it a frame ahead, into the striker's drawn nose: 0.47 m)
        const float sp = glm::length(S.v);
        const bool simulated = c && c == eng.jeep_ && c->spawned;
        if (!c || simulated || c->driving || c->net_owner != 0 || (sp < 0.03f && std::abs(S.w) < 0.03f)) {
            S.v = glm::vec2(0.0f); S.w = 0.0f;
            if (c && !simulated && c->net_owner == 0 && c->posed) {    // (at rest: no speed, and drawn where it stands)
                c->st.velocity = c->st.angular_velocity = glm::vec3(0.0f);
                c->body_prev = c->st.body;
                eng.sys<CarSeatsSys>().jeep_place(*c, c->st, dt);
            }
            if (S.claim <= 0.0f && S.cool <= 0.0f) { it = X.shove.erase(it); continue; }
            ++it;
            continue;
        }
        const PhysicsWorld::VehicleState prev = c->st;
        // (ROUND 6: a tipped car slides from where it STANDS - its untipped place, CarTilt::ground -, not from its tipped body's origin:
        //  that moved by the tilt's pivot every frame and a car rolling over ran off at 100 m/s, round 6's first side run)
        const auto tip6 = X.tilt.find(c);
        const bool tipped6 = tip6 != X.tilt.end() && tip6->second.ground.w > -1e8f;
        const glm::vec3 p0 = tipped6 ? glm::vec3(tip6->second.ground) : glm::vec3(prev.body[3]);
        glm::vec3 p1 = p0 + glm::vec3(S.v.x, 0.0f, S.v.y) * dt;
        // (not through a wall, a tree or a rock: it stops there)
        bool blocked = false;
        {
            float hx, z0, z1; c->body_box(hx, z0, z1);
            const glm::vec3 mid = glm::vec3(prev.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f)) + (p1 - p0) + glm::vec3(S.v.x, 0.0f, S.v.y) * (0.9f / std::max(sp, 0.1f));
            auto in = [&](const collision::AABB& a) {
                if (a.max.y < p0.y + 0.45f || a.min.y > p0.y + 1.6f) return false;
                if (a.max.x - a.min.x > 800.0f || a.max.z - a.min.z > 800.0f) return false;
                return mid.x > a.min.x - 0.9f && mid.x < a.max.x + 0.9f && mid.z > a.min.z - 0.9f && mid.z < a.max.z + 0.9f;
            };
            for (const auto& a : eng.wv_cols_) if (in(a)) { blocked = true; break; }
            if (!blocked) for (const auto& a : eng.world_.aabbs) if (in(a)) { blocked = true; break; }
            if (!blocked) for (const auto& a : eng.sys<PackagesSys>().pkg_colliders()) if (in(a)) { blocked = true; break; }
        }
        // (NO GHOSTING, the 2026-12-10 review: nor into another vehicle - the one space's guard, as an NPC car's knock is
        //  held by it (npc_step.cpp). On its tyres it slides three times as far as it did, and only walls were looked
        //  for: it could come to rest inside the cars of a queue. Out of the car that struck it, it may move - the
        //  guard's own rule. People on foot are car_hits.cpp's, as before.)
        if (!blocked) if (npc::VehicleSpace* VS = vspace_ptr()) {
            size_t ci = 0;
            while (ci < eng.jeep_all_.size() && eng.jeep_all_[ci] != c) ++ci;
            float hx, z0, z1; c->body_box(hx, z0, z1);
            const glm::vec3 cc = glm::vec3(prev.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f)) + (p1 - p0);
            const glm::vec3 fw = -glm::vec3(prev.body[2]);
            const npc::VBox to = npc::vs_box(npc::vs_key(npc::VSys::Player, uint32_t(ci)), cc, std::atan2(fw.x, -fw.z), 0.5f * (z1 - z0), hx, 0.0f, npc::kVsPhysical);
            if (std::isfinite(cc.x + cc.z) && !VS->may_move(to, nullptr, [](const npc::VBox& o) {
                    // (only what is a vehicle stops it: no person, no hole in the road, no cone, no red light's bar)
                    const npc::VSys s = npc::vs_sys(o.key);
                    const bool vehicle = s == npc::VSys::Traffic || s == npc::VSys::Commute || s == npc::VSys::Medic || s == npc::VSys::Quarry || s == npc::VSys::Player ||
                                         s == npc::VSys::Aircraft || (s == npc::VSys::Works && npc::vs_index(o.key) < 1000u);
                    return !vehicle || (o.flags & npc::kVsPerson) != 0;
                })) blocked = true;
        }
        if (blocked) { S.v = glm::vec2(0.0f); S.w = 0.0f; p1 = p0; }
        p1.y += surface(p1.x, p1.z) - surface(p0.x, p0.z);
        const glm::mat4 M = glm::translate(glm::mat4(1.0f), p1) * glm::rotate(glm::mat4(1.0f), S.w * dt, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::translate(glm::mat4(1.0f), -p0);
        c->st.body = M * prev.body;
        for (int w = 0; w < 4; ++w) c->st.wheel[w] = M * prev.wheel[w];
        {   // (on its four wheels where it has slid to: 2026-11-27 - it kept the tilt and the height of where
            //  it was struck, and over a dip or a rise it hung in the air or sank in)
            const glm::vec3 fw = -glm::vec3(c->st.body[2]);
            const float yaw6 = tipped6 ? tip6->second.ground.w + S.w * dt : std::atan2(-fw.x, -fw.z);
            c->st.body = eng.sys<CarGroundSys>().car_on_ground(*c, p1, yaw6) * crash_tilt_m(X.tilt, c);      // (round 5: and tipped as struck)
            if (tip6 != X.tilt.end()) tip6->second.ground = glm::vec4(p1, yaw6);      // (round 6: where it stands, untipped)
            for (int w = 0; w < 4; ++w) c->st.wheel[w] = c->st.body * glm::translate(glm::mat4(1.0f), c->wheel_pos[w]);
        }
        c->st.velocity = glm::vec3(S.v.x, 0.0f, S.v.y);
        c->st.angular_velocity = glm::vec3(0.0f, S.w, 0.0f);
        c->body_prev = prev.body;
        eng.sys<CarSeatsSys>().jeep_place(*c, prev, dt);
        const float left = glm::length(S.v);
        {   // (2026-12-09: on its tyres - it rolls along its axis while its brakes are let go, scrubs across it; it lost
            //  6 m/s every second whichever way before, as on four locked wheels: npc/car_slide.h)
            const glm::vec3 fw = -glm::vec3(c->st.body[2]);
            npc::car_slide::step(S.v, S.w, glm::vec2(fw.x, fw.z), S.loose, dt);
        }
        if (lg && eng.frame_number_ % 30 == 0) log::infof("[cars] %s slides: at (%.1f, %.2f, %.1f), %.1f m/s", c->dir.c_str(), p1.x, p1.y, p1.z, double(left));
        ++it;
    }
    });
    if (lg && sim && eng.frame_number_ % 60 == 0)
        log::infof("[cars] the simulated car: %.1f m/s at (%.1f, %.1f); %zu cars with an outline here, %d blows dealt so far", double(glm::length(me.st.velocity)), at.x, at.z, cars.size(), X.strikes);
}

// (the host's) a client's car struck an NPC car.
void CarCrashSys::npc_car_push(const net::Event& e) {
    if (!eng.npc_ || eng.npc_->replica() || e.to >= uint32_t(npc::kMaxViews)) return;
    if (e.to >= npc::kMaxAgents && ((e.to-npc::kMaxAgents)&1u)) return; // the commuter, not the car
    glm::vec3 dv(e.a[0], 0.0f, e.a[2]);
    if (!std::isfinite(dv.x + dv.z + e.b[0])) return;
    const float l = glm::length(dv);
    if (l > 30.0f) dv *= 30.0f / l;
    eng.npc_->push_car(int(e.to), dv, std::clamp(e.b[0], -2.5f, 2.5f),e.v==1.f);
}

// The players' cars on or by the road, for the NPC engine's traffic (the machine that steps it).
void CarCrashSys::npc_feed_obstacles() {
    if (!eng.npc_ || eng.npc_->replica()) return;
    static const bool off = std::getenv("VIBE_NPC_NO_OBSTACLES") != nullptr;
    std::vector<npc::Obstacle> obs;
    // (whose road: home's, or the hosted place's whose people and cars are here - places/sector_people.cpp)
    const bool guest = eng.sys<SectorPeopleSys>().here();
    const auto off_road = [&](glm::vec3 p, float m) {
        if (!guest) return highway::distance(p.x, p.z) > m;
        float d, y; return !sector_road_floor().near_edge(p.x, p.z, d, y);      // (within 8 m of its edge)
    };
    for (size_t i = 0; !off && i < eng.jeep_all_.size(); ++i) {
        const JeepState& J = *eng.jeep_all_[i];
        if (!J.loaded || !J.posed) continue;
        float hx, z0, z1; J.body_box(hx, z0, z1);
        const glm::vec3 c(J.st.body * glm::vec4(0.0f, 0.0f, 0.5f * (z0 + z1), 1.0f));
        if (off_road(c, 20.0f)) continue;
        npc::Obstacle o;
        o.id = uint32_t(i) + 1u; o.pos = c;
        const glm::vec3 f = -glm::vec3(J.st.body[2]);
        o.yaw = std::atan2(f.x, -f.z);
        const bool moves = (&J == eng.jeep_ && J.spawned) || J.net_owner != 0 || (eng.cars_x_ && eng.cars_x_->shove.count(&J));
        if (moves && std::isfinite(J.st.velocity.x + J.st.velocity.z)) o.vel = J.st.velocity;
        o.half_w = hx; o.half_l = 0.5f * (z1 - z0);
        obs.push_back(o);
    }
    // (and a body lying on the road: the traffic stops for it and goes round it - npc.cpp "A JAM")
    for (size_t k = 0; !off && eng.physics_ && k < eng.corpses_.size(); ++k) {
        const Corpse& c = eng.corpses_[k];
        if (!c.rag) continue;
        glm::vec3 p = c.p0[0]; glm::quat q = c.q0[0];
        eng.physics_->ragdoll_part(c.rag, 0, p, q);
        if (off_road(p, 8.0f)) continue;
        npc::Obstacle o;
        o.id = 50000u + uint32_t(k); o.pos = p;
        o.half_w = 0.6f; o.half_l = 1.0f;
        obs.push_back(o);
    }
    if (!off) eng.sys<InjurySys>().medic_obstacles(obs);        // (and the ambulances: the traffic keeps behind them, goes round one that stands - medic_world.cpp)
    if (!off) eng.sys<PowerStationSys>().quarry_obstacles(obs);       // (and the quarry's lorries: quarry.cpp)
    if (!off) eng.sys<TownWorkSys>().works_obstacles(obs);        // (and the road works' vehicles and cones: works_world.cpp)
    if (!off) eng.sys<CustodySys>().hazard_obstacles(obs);       // (and the holes bombs left in the road: security_world.cpp, npc/hazard.h)
    eng.sys<StorySys>().story_obstacles(obs);                  // (and a story scene's bus on rails: levels/city/code/story.cpp)
    eng.sys<RoadFurnitureSys>().signals_obstacles(obs);                // (and the bars of the red traffic lights: signals.cpp)
    eng.npc_->set_obstacles(obs);
}

}  // namespace vibe
