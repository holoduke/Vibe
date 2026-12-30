// The traffic's cars: their models, placing them on the road, who sits in them.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/story.h"
#include "engine/cpu_prof.h"
#include "engine/jobs.h"
#include "engine/vk_engine/systems/town_bus.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_lamps.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/car_crash.h"

namespace vibe {
namespace {
// HOW A PLACED CAR RIDES (npc/car_ride.h): each lent NPC car's two axles as masses on springs over the ground
// (the same index as npc_cars_), and whose they are - another agent's car starts at rest.
struct NpcRide { npc::RoadSamples road; npc::AxleRide f, r; uint64_t frame = 0; int agent = -1; float cool = 0.0f; };
std::vector<NpcRide> g_npc_ride;
constexpr int kPolicePool = 8;                               // police car models lent at once (the traffic's 2, up to 3 added by a hunt, the scenes')
}  // namespace

void CarStreamSys::npc_cars_init() {
    if (eng.jeep_all_.size() < 2 || std::getenv("VIBE_NO_NPC")) return;
    // Share each traffic class's existing budget across the bodies available on this map.
    auto lend_models = [&](JeepState& base, int kind, int n, bool parked) {
        auto copies = [&](JeepState& car, int count) {
            for (int i=0; i<count; ++i) {
                npc_car_add(car);
                eng.npc_cars_.back().still=parked;
            }
        };
        for (const auto& variant : npc::kRoadVariants) {
            if (variant.wire!=kind || n<2) continue;
            const int model=npc::road_model(variant.dir);
            for (auto* c : eng.jeep_all_) if (dir_kind(c->dir)==model) {
                const int count=std::max(1,(n+variant.period/2)/variant.period);
                copies(*c,count);
                n-=count;
                break;
            }
        }
        copies(base,n);
    };
    for (int k = 0; k < npc::kCarKinds; ++k) {
        JeepState* m = kind_model(eng.jeep_all_, k);
        if (!m) continue;
        if (k == npc::kBus) continue;                       // (the shuttle bus is drawn by bus_place; its car model is bus_model_)
        static const int pool = std::getenv("VIBE_NPC_CAR_POOL") ? std::atoi(std::getenv("VIBE_NPC_CAR_POOL")) : 40;      // (for cars that move: 26 until 2026-12-01; the cars that stand have a pool of their own, below)
        int n = std::max(2, (int(npc::kCarKind[k].share) * pool + 50) / 100);
        if (k == npc::kAmbulance) n = dir_kind(m->dir) == npc::kAmbulance ? npc::Medic::kFleet : 0;      // (the hospital's fleet, all of it may stand in sight: npc/medic.h)
        if (k == npc::kTipper) n = dir_kind(m->dir) == npc::kTipper ? npc::Quarry::kFleet + npc::Works::kTeams : 0;           // (the quarry's lorries, all of them may be in sight: npc/quarry.h)
        lend_models(*m,k,n,false);
    }
    // (the muscle car: the model of a quarter of the saloons - npc/car_kinds.h car_show_kind)
    JeepState* mm = nullptr;
    for (JeepState* c : eng.jeep_all_) if (dir_kind(c->dir) == npc::kMuscle) { mm = c; break; }
    for (int i = 0; mm && i < 3; ++i) npc_car_add(*mm);
    // (2026-12-05: the jeep - a third of the SUVs - and the depot's recovery trucks: npc/car_kinds.h kJeep, kTow)
    JeepState* jm = nullptr;
    for (JeepState* c : eng.jeep_all_) if (dir_kind(c->dir) == npc::kJeep) { jm = c; break; }
    for (int i = 0; jm && i < 3; ++i) npc_car_add(*jm);
    for (int i = 0; g_tow_model && i < npc::Works::kTows; ++i) npc_car_add(*TOW_MODEL);
    for (JeepState* c : eng.jeep_all_) if (c->dir == "assets/crashtender") {
        for (int i=0; i<npc::FireService::fleet; ++i) npc_car_add(*c);
        break;
    }
    for (int i = 0; g_police_model && i < kPolicePool; ++i) npc_car_add(*POLICE_MODEL);      // (2026-12-10: the police cars - the traffic's two, the hunt's added ones: wanted_world.cpp kMaxAdded)
    for (auto* m : g_reserve) if (m)
        for (int i=0;i<2;++i) npc_car_add(*static_cast<JeepState*>(m));
    // THE CARS THAT STAND (2026-12-01: the commuters fill the tower's car park - npc/commute.h): a pool of its own,
    // lent only to NPC cars that are parked. Such a car is posed once when it is lent (on its four wheels) and then
    // left alone: its parts keep their matrices (this frame's = last frame's: no motion), go through the mesh-part
    // path like every part (culled on the GPU, levels of detail made beforehand, batched draws), and nothing of it is
    // worked out per frame. VIBE_NPC_PARKED_POOL=<n> (150).
    {
        static const int parked = std::getenv("VIBE_NPC_PARKED_POOL") ? std::atoi(std::getenv("VIBE_NPC_PARKED_POOL")) : 150;
        for (int k = 0; k < npc::kCarKinds; ++k) {
            JeepState* m = kind_model(eng.jeep_all_, k);
            if (!m || k == npc::kAmbulance || k == npc::kTruck || k == npc::kTipper || k == npc::kBus) continue;
            const int n = std::max(2, (int(npc::kCarKind[k].share) * parked + 50) / 100);
            lend_models(*m,k,n,true);
        }
        for (int i = 0; mm && i < 6; ++i) { npc_car_add(*mm); eng.npc_cars_.back().still = true; }
        for (int i = 0; jm && i < 8; ++i) { npc_car_add(*jm); eng.npc_cars_.back().still = true; }
    }
    eng.sys<CarSeatsSys>().police_init();                          // (the light bars of the police cars among them)
}

// One more car without physics in the pool lent to the NPC cars: a copy of a loaded kind (the
// same meshes, its own place). Also called when one of the pool became a players' car.
void CarStreamSys::npc_car_add(const JeepState& T) {
    {
        JeepState* c = new JeepState();
        c->loaded = true; c->dir = T.dir; c->tune = T.tune;
        c->head[0] = T.head[0]; c->head[1] = T.head[1]; c->tail[0] = T.tail[0]; c->tail[1] = T.tail[1];
        c->kind = T.kind; c->wheel_hub = T.wheel_hub; c->painted = T.painted; c->local = T.local; c->spots = T.spots; c->lamp_has_brake = T.lamp_has_brake;
        c->hip = T.hip; c->legs = T.legs; c->rim_r = T.rim_r; c->yoke = T.yoke;
        c->door_open_rad = T.door_open_rad; c->door_top[0] = T.door_top[0]; c->door_top[1] = T.door_top[1]; c->entry_variant = T.entry_variant; c->entry_handle_up = T.entry_handle_up; c->entry_t_in = T.entry_t_in; c->lean_rad = T.lean_rad; c->lean_out = T.lean_out;
        c->pedal = T.pedal; c->foot_rest = T.foot_rest; c->floor_y = T.floor_y; c->back_deg = T.back_deg; c->has_feet = T.has_feet;
        c->n_body = T.n_body; c->n_wheel = T.n_wheel; c->n_steer = T.n_steer;
        for (int sd = 0; sd < 2; ++sd) { c->n_door[sd] = T.n_door[sd]; c->door_hinge[sd] = T.door_hinge[sd]; }
        for (int p = 0; p < car_damage::kPieces; ++p) { c->n_piece[p] = T.n_piece[p]; c->n_cap[p] = T.n_cap[p]; c->piece_lo[p] = T.piece_lo[p]; c->piece_hi[p] = T.piece_hi[p]; }
        for (int w = 0; w < 6; ++w) { c->n_win[w] = T.n_win[w]; c->win_host[w] = T.win_host[w]; c->win_lo[w] = T.win_lo[w]; c->win_hi[w] = T.win_hi[w]; }
        for (int w = 0; w < 4; ++w) c->wheel_pos[w] = T.wheel_pos[w];
        c->wheel_radius = T.wheel_radius; c->wheel_width = T.wheel_width; c->rear_lift = T.rear_lift; c->eye_up = T.eye_up;
        c->seat = T.seat; c->steering_hub = T.steering_hub; c->steering_tilt = T.steering_tilt;
        c->boxes = T.boxes;
        c->n_xaxle = T.n_xaxle; c->n_xwheel = T.n_xwheel; c->n_front = T.n_front; c->front_pivot = T.front_pivot;   // (machines: state/jeep.h)
        c->xaxle_dz[0] = T.xaxle_dz[0]; c->xaxle_dz[1] = T.xaxle_dz[1];
        c->net_owner = ~0u;                                   // (so that its brake lights work: braking())
        c->draw_first = eng.jeep_draw_.size();
        const size_t parts = T.n_parts();
        for (size_t i = 0; i < parts; ++i) { CastleMeshGpu g = eng.jeep_draw_[T.draw_first + i]; eng.jeep_draw_.push_back(g); }
        eng.sys<CarCrashSys>().car_damage_restore(T, c->draw_first);      // (a copy of a damaged car: the kind's own meshes, not its bent ones)
        NpcCar nc; nc.car = c;
        eng.npc_cars_.push_back(nc);
        eng.sys<CarGroundSys>().jeep_park(*c, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
        c->posed = false;
    }
}

void CarStreamSys::npc_cars_place(const std::vector<npc::View>& views, float dt, float sim_rate) {
    cpuprof::Lap lap;
    if (eng.sys<StorySys>().story_active()) {                  // (a story scene's bus on rails: one more bus view - levels/city/code/story.cpp)
        std::vector<npc::View> with = views;
        eng.sys<StorySys>().story_bus_views(with);
        eng.sys<TownBusSys>().bus_place(with, dt);
    } else
    eng.sys<TownBusSys>().bus_place(views, dt);
    if (eng.npc_cars_.empty()) return;
    CPU_LAP(lap, "+nc-buses");
    const glm::vec3 eye = eng.player_.eye_position();
    constexpr float kReach = 700.0f;
    // ---- which NPC cars are shown: those lent a car already (while in reach), then the nearest
    const auto want = npc::car_pool::requests(views, eye, kReach, eng.bus_model_ != nullptr);
    // (a car that stands: parked, not rolling - the pool of the cars that stand is lent to it; npc_cars_init)
    auto standing = [](const npc::View& v) { return v.pose == npc::Pose::Park && std::abs(v.speed) < 0.05f && !(v.style & npc::kCarCarried); };      // (one on a recovery truck's bed moves with it: npc.h kCarCarried)
    auto wanted = [&](int agent) { for (const auto& w : want) if (w.agent == agent) return true; return false; };
    // (2026-12-01: a model with a dead body in it - ragdoll.cpp corpse_obstacles, the body's pelvis held to
    //  the car under key 1000 + its place in npc_cars_ - is not let go nor swapped for another while the body
    //  is there: the model went under the ground or to another car and the body stayed in the air)
    auto holds_body = [&](size_t k) {
        for (const Corpse& b : eng.corpses_) if (b.rag && b.car_pin && (b.car_pin & ~0x40000000u) == 1000u + uint32_t(k)) return true;
        return false;
    };
    for (size_t k = 0; k < eng.npc_cars_.size(); ++k) {
        NpcCar& c = eng.npc_cars_[k];
        if (c.agent >= 0 && c.agent < int(views.size()) && !views[size_t(c.agent)].hidden && holds_body(k)) continue;
        const bool changed = c.agent >= 0 && c.agent < int(views.size()) &&
            (((c.car->shuttle_slot >= 0) != bool(views[size_t(c.agent)].style & npc::kCarBus)) ||
             ((c.car->dir=="assets/crashtender") != (views[size_t(c.agent)].look==npc::kFireLook)) ||
             ((views[size_t(c.agent)].style & npc::kCarPolice) && g_police_model &&
              dir_kind(c.car->dir)!=police_model_kind(views[size_t(c.agent)].look)));
        // (2026-12-14: a parked car that drives off - a commuter backing out of its bay - keeps the model it stood as:
        //  that model joins the moving pool and a free one of it takes its place among the standing. Before, the model
        //  was let go and another picked - its dents reset, and of another kind when its own were all lent: "cars
        //  change when pedestrians step in". npc/car_pool.h)
        if (!changed && c.agent >= 0 && c.still && c.agent < int(views.size()) && wanted(c.agent) && !standing(views[size_t(c.agent)]) && !(views[size_t(c.agent)].style & npc::kCarCarried)) {
            const int other = npc::car_pool::hand_over_to_moving(eng.npc_cars_, k, [](const NpcCar& e) { return e.car->dir; },
                [](const NpcCar& e) { return e.car->shuttle_slot < 0; });
            if (std::getenv("VIBE_LOG_COMMUTE") || std::getenv("VIBE_TRACE_CAR"))
                log::infof("[carpool] NPC car %d drives off: model %zu (%s) kept, model %d to the standing pool", c.agent, k, c.car->dir.c_str(), other);
            c.roll = 0.0f; c.pitch = 0.0f; c.steer = 0.0f; c.last_speed = 0.0f;      // (roll was the standing pool's "laid the simple way" flag)
            continue;
        }
        if (c.agent >= 0 && (changed || !(c.agent < int(views.size()) && wanted(c.agent)) || (c.still && !standing(views[size_t(c.agent)]) && !(views[size_t(c.agent)].style & npc::kCarCarried)))) {      // (a wreck's model goes up onto the truck with it: works_world.cpp)
            if (!changed) eng.live_release_car(*c.car,c.agent);
            if (eng.net_) eng.net_->traffic().release(c.agent);
            if (eng.cars_x_) eng.cars_x_->tilt.erase(c.car);
            c.agent = -1;
            if (c.car->shuttle_slot >= 0) {
                c.car->shuttle_hit = false;
                eng.cars_x_->tilt.erase(c.car);
            }
            c.car->snd_running = false;
            eng.sys<CarGroundSys>().jeep_park(*c.car, glm::vec3(0.0f, -20000.0f, 0.0f), 0.0f);
            c.car->posed = false;
        }
    }
    vibe::fn_part([&] {
    for (const auto& w : want) {
        bool has = false;
        for (const NpcCar& c : eng.npc_cars_) if (c.agent == w.agent) {
            c.car->shuttle_slot = w.shuttle_slot;
            has = true;
            break;
        }
        if (has) continue;
        // a free car, of the kind its look asks for if there is one
        const npc::View& v = views[size_t(w.agent)];
        const bool shuttle = w.shuttle_slot >= 0;
        const int wanted = npc::car_show_kind(v.look);
        int pick = -1, best = -1;
        for (size_t k = 0; k < eng.npc_cars_.size(); ++k) {
            if (eng.npc_cars_[k].agent >= 0 || (eng.npc_cars_[k].car->shuttle_slot >= 0) != shuttle) continue;
            if (shuttle) { pick = int(k); break; }
            if (eng.npc_cars_[k].still && !standing(v)) continue;      // (one that moves: only the pool for cars that move)
            if (eng.npc_cars_[k].car->dir=="assets/crashtender") {
                if (v.look==npc::kFireLook) { pick=int(k); break; }
                continue;
            }
            if (v.look==npc::kFireLook) continue;
            const int model=dir_kind(eng.npc_cars_[k].car->dir);
            if ((model == npc::kAmbulance) != (npc::car_kind(v.look) == npc::kAmbulance)) continue;
            if ((v.style & npc::kCarPolice) && g_police_model) {
                if (model==police_model_kind(v.look)) { pick=int(k); break; }
                continue;
            }
            if (model==npc::kPoliceCar || model==npc::kMilitaryModel || model==npc::kArmourModel) continue;
            if ((model == npc::kTipper) != (npc::car_kind(v.look) == npc::kTipper)) continue;
            if ((model == npc::kTow) != (wanted == npc::kTow)) continue;
            // Keep parked cars in their own pool. Prefer an exact body, then a sibling
            // with the same traffic dimensions, before borrowing another class.
            const int score = (eng.npc_cars_[k].still == standing(v) ? 3 : 0)
                + (model == wanted ? 2 : npc::car_wire_kind(model) == npc::car_kind(v.look) ? 1 : 0);
            if (score > best) { best = score; pick = int(k); }
            if (score == 5) break;
        }
        // Route and airport buses use the truck look byte. They always need their own
        // full-length chassis, even if the ordinary traffic pool is exhausted.
        if (pick<0 && (v.style & npc::kCarPolice) && police_model_kind(v.look)!=npc::kPoliceCar) {
            pick=int(eng.npc_cars_.size());
            npc_car_add(*static_cast<JeepState*>(g_reserve[police_model_kind(v.look)-npc::kMilitaryModel]));
        }
        if (pick < 0 && shuttle) {
            pick = int(eng.npc_cars_.size());
            npc_car_add(*eng.bus_model_);
        }
        if (pick < 0) continue;                                // (all of its sort lent: the far ones are not shown)
        NpcCar& c = eng.npc_cars_[size_t(pick)];
        c.car->shuttle_slot = w.shuttle_slot;
        if (eng.net_) eng.net_->traffic().release(w.agent);
        if (eng.cars_x_) eng.cars_x_->tilt.erase(c.car);
        c.agent = w.agent; c.roll = 0.0f; c.pitch = 0.0f; c.steer = 0.0f; c.last = v.pos; c.last_yaw = v.yaw; c.last_speed = v.speed;
        eng.sys<CarCrashSys>().car_damage_reset(*c.car);                              // (the model lent to another car: the last one's shot damage is not its - car_shot.cpp)
        car_plate::assign(eng.jeep_draw_, *c.car, uint16_t(w.agent), true);
        c.car->snow = (v.pose == npc::Pose::Drive && std::abs(v.speed) > 2.0f) ? 0.0f : 1.0f;      // (one that is under way has driven its snow off)
        c.car->posed = false;                                  // (it jumps there: no motion from where it was)
        int ptex = -6;      // (the military police: olive drab, matte; an ambulance white; the finish: car_kinds.h car_finish)
        const glm::vec3 paint = v.look==npc::kFireLook ? glm::vec3(.76f,.028f,.012f) :
            shuttle ? glm::vec3(.93f,.94f,.95f) : npc_paint_of(v.look, (v.style & npc::kCarPolice) != 0, (v.style & npc::kCarAmbulance) != 0, ptex);
        paint_car(eng.jeep_draw_, *c.car, paint, ptex);
    }
    });
    // The local model can be absent for the entire crash. Restore the
    // current shell once per assignment or revision without a new impact.
    if (eng.net_ && eng.cdmg_ && !eng.net_->traffic().empty()) vibe::fn_part([&] {
        auto& traffic = eng.net_->traffic();
        for (const NpcCar& c : eng.npc_cars_) {
            if (c.agent < 0 || !c.car || size_t(c.agent) >= views.size()) continue;
            const auto& v = views[c.agent];
            auto* entry = traffic.find(c.agent,v.look);
            if (!entry || entry->applied == c.car || (v.style & npc::kCarCarried)) continue;
            if (traffic.recording(c.agent)) { entry->applied = c.car; continue; }
            auto* damage = eng.cdmg_->car(*c.car,true);
            if (!damage) continue;
            const auto& s = entry->shape;
            auto next = damage->st;
            uint8_t ignored = 0;
            if (!car_damage::decode(s.bytes.data(),s.bytes.size(),ignored,next)) {
                entry->applied = c.car;
                continue;
            }
            const float age = s.elapsed(uint32_t(eng.net_->session_ms()));
            if (next.fire != crashfx::kNoFire) {
                next.fire_age += age;
                next.fire = uint8_t(crashfx::fire_look(next.fire_age,next.fire_total).stage);
            }
            if (!c.car->posed || age > .35f) {
                damage->lost_seen = next.lost;
                damage->windows_seen = next.windows;
                damage->exploded_seen = next.exploded;
                damage->fire_decided = true;
            }
            if (!damage->st.same_body_mesh(next)) ++damage->changes;
            damage->st = std::move(next);
            damage->placed_dirty = true;
            if (eng.cars_x_ && s.lying) {
                auto& tilt = eng.cars_x_->tilt[c.car];
                float hx,z0,z1;
                c.car->body_box(hx,z0,z1);
                tilt.zmid = .5f*(z0+z1);
                tilt.c.mass = c.car->tune.mass;
                tilt.c.com_h = c.car->tune.com_height;
                tilt.c.half_track = .85f*hx;
                tilt.c.half_wb = .31f*(z1-z0);
                tilt.handoff = {};
                tilt.s = {};
                tilt.s.pitch = s.pitch;
                tilt.s.roll = s.roll;
                tilt.s.lying = tilt.told = true;
                tilt.sent = -2.f;
            }
            entry->applied = c.car;
        }
    });
    CPU_LAP(lap, "+nc-lend");
    // ---- where they are
    const bool dark = eng.sys<CarLampsSys>().cars_need_lights();
    dt = std::max(dt, 1e-4f);
    // (their parts - a hundred matrices and boxes a car, its own alone - are put there after the loop, over all cores)
    struct Placed { JeepState* car; PhysicsWorld::VehicleState was; };
    static std::vector<Placed> placed;
    placed.clear();
    for (NpcCar& c : eng.npc_cars_) {
        if (c.agent < 0) continue;
        const npc::View& v = views[size_t(c.agent)];
        JeepState& J = *c.car;
        // A live chassis already includes the bent mount in its wheel pose.
        // Keep that offset when traffic starts posing the wheels again.
        const auto* damage=eng.cdmg_ ? eng.cdmg_->car(J,false):nullptr;
        auto traffic_wheel=[&](const glm::mat4& body,int w,float steer,float travel,float roll) {
            auto m=jeep_wheel_from(J,body,w,steer,travel,roll);
            if (damage) m[3]+=body*glm::vec4(damage->st.wheel_shift(w,J.wheel_pos[w],J.wheel_radius),0);
            J.st.rolling_scale[w]=0;
            return m;
        };
        if (J.shuttle_slot >= 0) {
            const size_t slot = size_t(J.shuttle_slot);
            if (!J.shuttle_hit && slot < eng.bus_inst_.size() && !eng.bus_inst_[slot].empty()) {
                // Same four-wheel road fit as the visible bus, without another terrain query.
                // Keep its animated doors, lights and audio until actual contact.
                const glm::mat4& B = eng.bus_inst_[slot].front().xf;
                J.body_prev = J.posed ? J.st.body : B;
                J.st.body = B;
                J.st.velocity = -glm::vec3(B[2]) * v.speed;
                J.st.angular_velocity = glm::vec3(0);
                c.roll = std::remainder(c.roll - v.speed * dt / J.wheel_radius, 6.2831853f);
                for (int w=0; w<4; ++w) J.st.wheel[w] = traffic_wheel(B,w,0,0,c.roll);
                J.lights_on = J.snd_running = false;
                J.posed = true;
                c.last = v.pos; c.last_yaw = v.yaw; c.last_speed = v.speed;
                continue;
            }
            if (slot < eng.bus_shown_.size()) eng.bus_shown_[slot] = 0;
        }
        // (a standing model kept for the body in it - above - goes with its car if that drives off after all)
        if (c.still && !(v.style & npc::kCarCarried) && !(std::abs(v.speed) > 0.05f && holds_body(size_t(&c - eng.npc_cars_.data())))) {          // (a car that stands: laid on its wheels once, when it is lent - then left alone)
            // (on its four wheels - car_on_ground - within 320 m of the eye; beyond, at its view's height, and laid again
            //  on its wheels once the eye comes within 320 m: c.roll 1 says it was laid the simple way)
            const bool near_eye = glm::distance(v.pos, eye) < 320.0f;
            // (2026-12-11: and laid again wherever the car has gone since - struck, it slides with its driver's speed 0, still
            //  "standing": its model and its body for the physics stayed where it had been laid, the car itself slid on
            //  unseen, and when the model was lent again it was suddenly somewhere else. npc/car_slide.h still_moved)
            const bool slid = J.posed && npc::car_slide::still_moved(c.last, c.last_yaw, v.pos, v.yaw);
            if (!J.posed || (near_eye && c.roll > 0.5f) || slid) {
                const glm::mat4 G = near_eye ? eng.sys<CarGroundSys>().car_on_ground(J, v.pos, -v.yaw) : glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                const PhysicsWorld::VehicleState was = J.st;
                c.roll = near_eye ? 0.0f : 1.0f;
                J.st.body = (eng.cars_x_ && !eng.cars_x_->tilt.empty()) ? G * crash_tilt_m(eng.cars_x_->tilt, &J) : G; J.st.steer = 0.0f;
                for (int w = 0; w < 4; ++w) J.st.wheel[w] = traffic_wheel(G, w, 0.0f, 0.0f, 0.0f);
                J.lights_on = false; J.snd_running = false; J.brake_in = 0.0f; J.door_want[0] = J.door_want[1] = 0.0f;
                J.body_prev = slid ? was.body : G; J.posed = true;
                eng.sys<CarSeatsSys>().jeep_place(J, slid ? was : J.st, dt);
                c.last = v.pos; c.last_yaw = v.yaw; c.last_speed = 0.0f;
            }
            continue;
        }
        // What the body does on its springs, from how the car moves: it lies on the slope it
        // climbs, leans out of a bend with the sideways pull, squats under power and dips its
        // nose under the brakes. The front wheels point where the turn says they must.
        const glm::vec3 d = v.pos - c.last;
        const float dh = glm::length(glm::vec2(d.x, d.z));
        const float dir = v.speed < 0.0f ? -1.0f : 1.0f;
        if (dh > 0.02f && dh < 5.0f) c.pitch += (std::atan2(d.y * dir, dh) - c.pitch) * std::min(1.0f, dt * 5.0f);
        float turn = v.yaw - c.last_yaw;
        while (turn > 3.14159265f) turn -= 6.2831853f;
        while (turn < -3.14159265f) turn += 6.2831853f;
        const float yaw_rate = turn / dt;
        const float wheelbase = std::abs(J.wheel_pos[2].z - J.wheel_pos[0].z);
        const float steer = std::abs(v.speed) > 0.3f ? glm::clamp(-std::atan(yaw_rate * wheelbase / v.speed), -0.6f, 0.6f) : c.steer;
        c.steer += (steer - c.steer) * std::min(1.0f, dt * 8.0f);
        c.roll = std::remainder(c.roll - v.speed / std::max(J.wheel_radius, 0.1f) * dt, 6.2831853f);
        const bool jump = !J.posed;
        const float accel = jump ? 0.0f : glm::clamp((v.speed - c.last_speed) / dt, -8.0f, 8.0f) * dir;
        const float lean_want = glm::clamp(v.speed * yaw_rate * 0.011f, -0.07f, 0.07f);
        const float dip_want = glm::clamp(accel * 0.009f, -0.035f, 0.03f);
        // THE BODY ON ITS SPRINGS (2026-12-04, npc/car_body.h - the why): it leans and nods as a mass on this kind's
        // springs - how far by its centre of mass, track, wheelbase and springs (npc/car_handling.h, the rows the
        // simulated car of the kind is built from), swinging at its own frequency: a tipper leans four times what a
        // saloon does, slowly, and nods back when it has stopped; a full one more. VIBE_OLD_NPC_LEAN=1: as before
        // (0.011 rad per m/s2 for every kind, eased). VIBE_LOG_NPC_BODY=1: the nearest cars' lean and dive once a second.
        static const bool old_lean = std::getenv("VIBE_OLD_NPC_LEAN") != nullptr;
        if (old_lean) {
            c.lean += (lean_want - c.lean) * std::min(1.0f, dt * 3.5f);
            c.dip += (dip_want - c.dip) * std::min(1.0f, dt * 3.0f);
        } else {
            if (jump) J.sway = npc::BodySway();
            const size_t cut = J.dir.find_last_of("/\\");
            const npc::CarHandling* hd = npc::car_handling(J.dir.c_str() + (cut == std::string::npos ? 0 : cut + 1));
            const float track = std::max(std::abs(J.wheel_pos[1].x - J.wheel_pos[0].x), 1.0f);
            const float h_load = J.load * 0.30f;       // (a tipper's load sits high)
            const npc::BodyTune bt = hd ? npc::body_tune(hd->spring_hz, hd->damping, hd->com_height + h_load, hd->antiroll, J.tune.mass * (1.0f + 0.6f * J.load), track, std::max(wheelbase, 1.5f), J.wheel_radius)
                                        : npc::BodyTune();
            npc::body_sway_step(J.sway, -glm::clamp(v.speed * yaw_rate, -9.0f, 9.0f), accel, bt, dt);
            c.lean = J.sway.roll; c.dip = -J.sway.pitch;
            if (static const bool lgb = std::getenv("VIBE_LOG_NPC_BODY") != nullptr; lgb && eng.frame_number_ % 60 == 0 && glm::distance(v.pos, eng.player_.eye_position()) < 60.0f)
                log::infof("[npc-body] car %d (%s) %.1f m/s: sideways %.2f m/s2, along %.2f m/s2 -> lean %.2f deg (steady %.2f per m/s2, %.2f Hz), dive %.2f deg (%.2f per m/s2, %.2f Hz)", c.agent, J.dir.c_str(), double(v.speed),
                           double(v.speed * yaw_rate), double(accel), double(glm::degrees(J.sway.roll)), double(glm::degrees(bt.roll_per_a)), double(bt.roll_hz), double(glm::degrees(J.sway.pitch)), double(glm::degrees(bt.pitch_per_a)), double(bt.pitch_hz));
        }
        if (jump) { c.lean = 0.0f; c.dip = 0.0f; }
        const PhysicsWorld::VehicleState prev = J.st;
        // (the wheels stand on the road; the body turns about a line a little above the axles)
        // ON ITS FOUR WHEELS (2026-11-27, "NPC cars a bit inside the road or floating"): the NPC
        // engine's height is its lane's centre line - points 20 m apart, eased toward a point ahead,
        // and nothing of a bridge's deck, a paved place, the road's crown where it overtakes, a region's
        // ground; nor is it moved when the car is struck or stands with its driver shot. So within
        // kFitReach of the eye the body is laid on the ground under its four wheels (car_on_ground:
        // the same ground the simulated car stands on), height, pitch and roll; beyond, the lane's
        // height and the pitch of its way are good enough. VIBE_NPC_CAR_LANE_Y=1: as before everywhere.
        static const bool kLaneY = std::getenv("VIBE_NPC_CAR_LANE_Y") != nullptr;
        constexpr float kFitReach = 320.0f;
        glm::mat4 G;
        float ride_susp[2] = { 0.0f, 0.0f };      // (THE RIDE: the wheels' travel, front and rear)
        if (v.style & npc::kCarCarried) {
            // (2026-12-05: ON A RECOVERY TRUCK - npc/works.h Tow: where the truck's winch or bed holds it, nose up by aim.x)
            G = glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), v.aim.x, glm::vec3(1.0f, 0.0f, 0.0f));
            c.lean = 0.0f; c.dip = 0.0f; c.steer = 0.0f;
        } else if (!kLaneY && glm::distance(v.pos, eye) < kFitReach) {
            static double fit_us = 0.0; static int fit_n = 0;
            const auto t0 = std::chrono::steady_clock::now();
            // THE RIDE (2026-12-03, npc/car_ride.h; "its now sticky to the road ... it should take off a bit"): the
            // body is not laid on the ground under its wheels - each axle is a mass on a spring over it. Slowly that
            // is the same thing; over a crater's rim at speed the body is thrown up, the wheels hang, and it comes
            // down on to its springs further on. Height and pitch from the two axles; the roll stays the ground's.
            // VIBE_NPC_NO_RIDE=1: laid on the ground as before. Every flight of 0.12 s or more is logged ("[ride]").
            static const bool kNoRide = std::getenv("VIBE_NPC_NO_RIDE") != nullptr;
            vibe::fn_part([&] {      // (its `return`s are the lambda ground_for's)
            if (kNoRide) {
                G = eng.sys<CarGroundSys>().car_on_ground(J, v.pos, -v.yaw);
            } else {
                if (g_npc_ride.size() != eng.npc_cars_.size()) g_npc_ride.assign(eng.npc_cars_.size(), NpcRide{});
                NpcRide& Rd = g_npc_ride[size_t(&c - eng.npc_cars_.data())];
                const glm::mat4 Ry = glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                // WHICH GROUND (2026-12-03): car_ground knows no height - under a bridge it answers the deck, on a flyover
                // the land beneath. A car that passed such a place had its ground leap by the bridge's height and fall
                // away again: "[ride] ... left the ground ... 5.73 m high", and where it came down the guard held it,
                // sideways across the lane (the pickup in the night picture). The car's own height (the lane's: right
                // to a metre) says which level it is on: where car_ground is more than 2.5 m from it, the deck of the
                // line it is on if that fits, else its lane's own height.
                // THE LOW END OF A FLYOVER (2026-12-04, the owner: "cars stuck inside the exit ramp at the big interchange"):
                // "more than 2.5 m from it" left out the last 30 - 40 m of every flyover, where its deck is LESS than
                // 2.5 m over the land beneath: there car_ground (the land) was taken, and the car was drawn under the
                // deck, up to 2.5 m deep in the ramp - a queue stands just there, at the foot of the commuters' ramp.
                // Where the deck came within reach it leapt up ("[ride] ... left the ground 1.3 s, 1.5 m high"). So:
                // of the land and the deck of the line it is on, the one NEARER the car's own height.
                // VIBE_OLD_LEVEL=1: as before. VIBE_LOG_STUCK=1 says each car the old rule would have put under a deck.
                static const bool kOldLevel = std::getenv("VIBE_OLD_LEVEL") != nullptr, kLogLevel = std::getenv("VIBE_LOG_STUCK") != nullptr;
                int  on_road = -1;      // (the road ground_for found last)
                auto ground_for = [&](float x, float z) {
                    const float g = eng.sys<CarGroundSys>().car_ground(x, z);
                    float dk = 0.0f;
                    const int li = highway::on_line(x, z, v.pos.y);
                    on_road = li;
                    const bool deck = li >= 0 && highway::deck_of(li, x, z, dk) && std::abs(dk - v.pos.y) <= 2.5f;
                    if (kLogLevel && deck && std::abs(g - v.pos.y) <= 2.5f && dk - g > 0.3f && std::abs(dk - v.pos.y) < std::abs(g - v.pos.y)) {
                        static std::vector<uint64_t> said; if (said.size() < views.size()) said.assign(views.size(), 0);
                        if (size_t(c.agent) < said.size() && eng.frame_number_ - said[size_t(c.agent)] > 120) {
                            said[size_t(c.agent)] = eng.frame_number_;
                            log::infof("[level] car %d at (%.1f, %.1f) %.1f m/s on line %d: its lane at %.2f, the deck at %.2f, the land beneath at %.2f - %s", c.agent, double(v.pos.x), double(v.pos.z), double(v.speed), li, double(v.pos.y), double(dk), double(g), kOldLevel ? "DRAWN ON THE LAND, inside the ramp" : "drawn on the deck (the old rule: on the land, inside the ramp)");
                        }
                    }
                    if (!kOldLevel) return npc::car_level(v.pos.y, g, deck, dk);      // (npc/car_level.h)
                    if (std::abs(g - v.pos.y) <= 2.5f) return g;
                    if (deck) return dk;
                    return v.pos.y;
                };
                float h[4];
                const bool tele = jump || Rd.agent != c.agent || dh > 5.0f || Rd.frame + 1 != eng.frame_number_;
                const float eye_dist = glm::distance(v.pos,eye);
                Rd.road.heights(h,v.pos.x,v.pos.z,v.yaw,v.pos.y,eye_dist,
                                dt*sim_rate,tele || Rd.f.air || Rd.r.air,[&](int w) {
                    const glm::vec3 p = glm::vec3(Ry * glm::vec4(J.wheel_pos[w].x, 0.0f, J.wheel_pos[w].z, 0.0f));
                    const float g = ground_for(v.pos.x + p.x, v.pos.z + p.z);
                    // (near enough to see it, its wheels go through the road's potholes too; half as deep: these bodies lean with their wheels at once)
                    float deep; glm::vec2 lean;
                    return eye_dist < 70.f && highway::pothole(on_road, v.pos.x + p.x, v.pos.z + p.z, deep, lean) ? g - .5f*deep : g;
                });
                Rd.frame = eng.frame_number_;
                Rd.agent = c.agent; Rd.cool = std::max(0.0f, Rd.cool - dt);
                npc::RideTune rt; rt.throw_max = std::min(6.0f, 0.35f * std::abs(v.speed));      // (a rim at 20 m/s throws it; a kerb at a walk does not)
                // The change in road height happened over the simulation step.
                // Dividing it by render time launches a truck on an ordinary
                // uphill approach when the traffic clock is accelerated.
                const float ride_dt = dt * sim_rate;
                ride_susp[0] = -npc::ride_step(Rd.f, 0.5f * (h[0] + h[1]), ride_dt, rt, tele);
                ride_susp[1] = -npc::ride_step(Rd.r, 0.5f * (h[2] + h[3]), ride_dt, rt, tele);
                const float zf = 0.5f * (J.wheel_pos[0].z + J.wheel_pos[1].z), zr = 0.5f * (J.wheel_pos[2].z + J.wheel_pos[3].z);
                const float xl = 0.5f * (J.wheel_pos[0].x + J.wheel_pos[2].x), xr = 0.5f * (J.wheel_pos[1].x + J.wheel_pos[3].x);
                const float hl = 0.5f * (h[0] + h[2]), hri = 0.5f * (h[1] + h[3]);
                const float base = std::max(std::abs(zr - zf), 0.5f), track = std::max(std::abs(xr - xl), 0.5f);
                const float pitch = std::atan2(Rd.f.y - Rd.r.y, base), rollg = std::atan2(hri - hl, track);
                const float y = Rd.r.y + (Rd.f.y - Rd.r.y) * (0.0f - zr) / (zf - zr != 0.0f ? zf - zr : 1.0f) + (hri - hl) * (0.0f - 0.5f * (xl + xr)) / track;
                G = glm::translate(glm::mat4(1.0f), glm::vec3(v.pos.x, y, v.pos.z)) * Ry *
                    glm::rotate(glm::mat4(1.0f), pitch, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), rollg, glm::vec3(0.0f, 0.0f, 1.0f));
                for (int ax = 0; ax < 2; ++ax) {
                    const npc::AxleRide& A = ax == 0 ? Rd.f : Rd.r;
                    if (!A.landed || A.flew_t < 0.12f) continue;
                    log::infof("[ride] car %d at (%.0f, %.0f) doing %.1f m/s: its %s wheels left the ground for %.2f s, %.2f m high, and came down at %.1f m/s",
                               c.agent, double(v.pos.x), double(v.pos.z), double(std::abs(v.speed)), ax == 0 ? "front" : "rear", double(A.flew_t), double(A.flew_h), double(A.land_v));
                    // (a hard landing: dust from under the wheels; and its driver is shaken - it loses speed, he stands a moment)
                    if (A.land_v > 2.5f && gpup::on()) {
                        const glm::vec3 fw(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
                        gpup::Burst d; d.kind = gpup::Dust; d.count = uint32_t(std::min(6.0f + 2.0f * A.land_v, 30.0f));
                        d.pos = glm::vec3(v.pos.x, y + 0.2f, v.pos.z) + fw * (ax == 0 ? 1.3f : -1.3f); d.pos_jit = glm::vec3(0.9f, 0.1f, 0.9f);
                        d.vel = fw * (0.3f * std::abs(v.speed)) + glm::vec3(0.0f, 0.8f, 0.0f); d.vel_jit = 1.0f + 0.3f * A.land_v;
                        d.size = 0.35f; d.size_jit = 0.4f; d.life = 2.2f; d.color = glm::vec3(0.46f, 0.40f, 0.32f); d.opacity = 0.30f; d.floor_y = y - 0.3f;
                        gpup::emit(d);
                    }
                    if (A.land_v > 5.0f && Rd.cool <= 0.0f && eng.npc_ && !eng.npc_->replica()) {
                        const glm::vec3 fw(std::sin(v.yaw), 0.0f, -std::cos(v.yaw));
                        eng.npc_->push_car(c.agent, -fw * std::min(0.45f * std::abs(v.speed), 8.0f), 0.0f);
                        Rd.cool = 2.0f;
                    }
                }
            }
            });
            fit_us += double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count()) * 1e-3; ++fit_n;
            if (static const bool lg = std::getenv("VIBE_LOG_NPC_GROUND") != nullptr; lg && eng.frame_number_ % 300 == 0 && fit_n > 0) {
                log::infof("[npc-cars] on the ground: %d cars laid in 300 frames, %.1f us each, %.3f ms a frame; car %d at (%.1f, %.2f, %.1f): the lane said y %.2f, the wheels' ground %.2f",
                           fit_n, fit_us / fit_n, fit_us / 300.0 * 1e-3, c.agent, double(v.pos.x), double(G[3].y), double(v.pos.z), double(v.pos.y), double(G[3].y));
                fit_us = 0.0; fit_n = 0;
            }
        } else {
            G = glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) *
                glm::rotate(glm::mat4(1.0f), c.pitch, glm::vec3(1.0f, 0.0f, 0.0f));
        }
        if (eng.cars_x_ && !eng.cars_x_->tilt.empty()) {
            // (crashes round 5: while the driven car's cage pushes it, it is drawn WHERE THE CAGE HAS IT - its view (a commuter's carried on by
            //  its pace, npc/car_show.h) ran 0.5 m on into the striker in 0.2 s; and struck, it is pitched, rolled, on its side)
            if (const auto ti = eng.cars_x_->tilt.find(&J); ti != eng.cars_x_->tilt.end() && ti->second.fed + 1 >= eng.frame_number_) G = ti->second.plate;
            G = G * crash_tilt_m(eng.cars_x_->tilt, &J);
        }
        {   // (its snow: blown off as it drives, settling again where it stands in falling snow - cars_snow_tick)
            VIBE_CAR_WEATHER_IN(cw_in)
            car_weather_tick(J, std::abs(v.speed), dt, eng.physics_.get(), cw_in, eng.env_->ws_rate);      // (and its wetness: engine/weather_surface.h)
        }
        const glm::vec3 pivot(0.0f, J.wheel_radius + 0.15f, 0.0f);
        const glm::mat4 B = G * glm::translate(glm::mat4(1.0f), pivot) * glm::rotate(glm::mat4(1.0f), c.lean, glm::vec3(0.0f, 0.0f, 1.0f)) *
                            glm::rotate(glm::mat4(1.0f), c.dip, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::translate(glm::mat4(1.0f), -pivot);
        J.st.body = B;
        J.st.steer = c.steer;
        for (int w = 0; w < 4; ++w) J.st.wheel[w] = traffic_wheel(G, w, c.steer, ride_susp[w < 2 ? 0 : 1], c.roll);      // (the wheels at the end of their travel when the body is thrown up: THE RIDE)
        J.lights_on = dark && v.pose == npc::Pose::Drive;
        J.snd_running = J.shuttle_slot < 0 && v.pose == npc::Pose::Drive; // bus_place already voices the shuttle
        // (its doors: open while somebody of its people gets in or out by them - shut again for the last half second)
        J.door_want[0] = J.door_want[1] = 0.0f;
        for (const npc::View& p : views) {
            if (p.kind != npc::Kind::Person || int(p.car) != c.agent || (p.act != npc::Act::CarEnter && p.act != npc::Act::CarExit)) continue;
            if (p.act_t > 0.05f && p.act_t < npc::kActTime[int(p.act)] - 0.55f) J.door_want[p.seat & 1] = 1.0f;
        }
        // (2026-12-03: and while it stands with its driver at the wheel - a queue is a row of brake lights)
        // THE BRAKE LAMP (2026-12-04; engine/car_lamps.h BrakeLamp - the why): from the smoothed deceleration, with
        // two thresholds and a least time on; held at a stand. VIBE_OLD_BRAKE_LAMP=1: the frame's own difference, as
        // before. VIBE_LOG_BRAKE=1: every 10 s how often the lamps of the shown cars came on by each rule.
        vibe::fn_part([&] {
        {
            const bool was = J.brake_lamp.on;
            const bool raw = (accel < -0.8f && std::abs(v.speed) > 0.2f) || (v.pose == npc::Pose::Drive && std::abs(v.speed) < 0.15f);
            if (jump) J.brake_lamp = car_lamps::BrakeLamp();
            const bool lit = car_lamps::brake_lamp_step(J.brake_lamp, accel, std::abs(v.speed), v.pose == npc::Pose::Drive, dt);
            static const bool old_rule = std::getenv("VIBE_OLD_BRAKE_LAMP") != nullptr;
            J.brake_in = (old_rule ? raw : lit) ? 1.0f : 0.0f;
            if (static const bool lb = std::getenv("VIBE_LOG_BRAKE") != nullptr; lb) {
                static int ons_raw = 0, ons_new = 0, short_raw = 0, cars = 0; static float t_acc = 0.0f;
                static std::vector<std::pair<const JeepState*, std::pair<bool, float>>> rawst;      // (per car: the old rule's lamp and how long it has been on)
                auto it = std::find_if(rawst.begin(), rawst.end(), [&](const auto& e) { return e.first == &J; });
                if (it == rawst.end()) { rawst.push_back({ &J, { false, 0.0f } }); it = rawst.end() - 1; }
                if (raw && !it->second.first) { ++ons_raw; it->second.second = 0.0f; }
                if (!raw && it->second.first && it->second.second < 0.3f) ++short_raw;      // (a wink: on for under 0.3 s)
                it->second.first = raw; it->second.second += dt;
                if (lit && !was) ++ons_new;
                if (&c == &eng.npc_cars_.front()) {
                    t_acc += dt;
                    cars = 0; for (const NpcCar& o : eng.npc_cars_) if (o.agent >= 0 && o.car->posed) ++cars;
                    if (t_acc >= 10.0f) {
                        log::infof("[brake] 10 s, %d cars shown: the old rule lit a lamp %d times (%d of them winks under 0.3 s), the new rule %d times", cars, ons_raw, short_raw, ons_new);
                        t_acc = 0.0f; ons_raw = ons_new = short_raw = 0;
                    }
                }
            }
        }
        });
        J.body_prev = jump ? B : prev.body;
        J.posed = true;
        placed.push_back({ &J, jump ? J.st : prev });
        c.last = v.pos; c.last_yaw = v.yaw; c.last_speed = v.speed;
    }
    CPU_LAP(lap, "+nc-ride");
    jobs::parallel_for(int(placed.size()), 2, [&](int a, int b) {
        for (int i = a; i < b; ++i) eng.sys<CarSeatsSys>().jeep_place(*placed[size_t(i)].car, placed[size_t(i)].was, dt);
    });
    CPU_LAP(lap, "+nc-place");
}

// A seat of the car lent to an NPC car (0 the driver's, 1 beside): where the hips are and the
// hands go - on the wheel, or on the knees. False when that car is not shown.
bool CarStreamSys::npc_car_seat(int agent, int seat, glm::mat4& hip, glm::vec3& hand_l, glm::vec3& hand_r, float& legs, anim::CharacterAnimationInput::SeatExtras* more) const {
    if (agent>=race_seat::fleet_base) {
        const size_t slot=size_t(agent-race_seat::fleet_base);
        if (seat!=0 || slot>=eng.jeep_all_.size() || !eng.jeep_all_[slot] || !eng.jeep_all_[slot]->posed) return false;
        eng.sys<CarSeatsSys>().jeep_seat(*eng.jeep_all_[slot],hip,hand_l,hand_r,legs,more);
        return true;
    }
    for (const NpcCar& c : eng.npc_cars_) {
        if (c.agent != agent || !c.car->posed) continue;
        const JeepState& J = *c.car;
        if (seat == 0) { eng.sys<CarSeatsSys>().jeep_seat(J, hip, hand_l, hand_r, legs, more); return true; }
        if (seat != 1) return false;
        const glm::vec3 s(-J.hip.x, J.hip.y, J.hip.z);
        hip = J.st.body * glm::translate(glm::mat4(1.0f), s);
        hand_l = glm::vec3(J.st.body * glm::vec4(s + glm::vec3(-0.17f, 0.14f, -0.36f), 1.0f));
        hand_r = glm::vec3(J.st.body * glm::vec4(s + glm::vec3( 0.17f, 0.14f, -0.36f), 1.0f));
        legs = J.legs;
        if (more) eng.sys<CarSeatsSys>().jeep_seat_feet(J, true, *more);
        return true;
    }
    return false;
}

// Where the cars stand (their bodies' origins): the trail in the grass is pressed under them
// (grass_trail.cpp).
void CarStreamSys::jeep_positions(std::vector<glm::vec3>& out) const {
    out.clear();
    for (const JeepState* c : eng.jeep_all_)
        if (c->posed) out.push_back(glm::vec3(c->st.body[3]));
}

}  // namespace vibe
