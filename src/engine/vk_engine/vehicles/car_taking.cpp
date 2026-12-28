// Getting into any car: whose it is, breaking in, taking one from the traffic, the players told.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/hud.h"
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/sectors.h"
#include "engine/globe.h"
#include "engine/vk_engine/systems/custody.h"
#include "engine/vk_engine/systems/car_seats.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/car_ground.h"
#include "engine/vk_engine/systems/packages.h"

namespace vibe {
void hud_notice(const char* text, float seconds);      // (ui/ui_gamehud.cpp: a short line under the crosshair)

// EVERY ROAD VEHICLE (2026-12-01, the owner: "make sure we can drive every car, also from NPCs"): besides the
// NPC world's own cars, a commuter's car (npc::Commute::take, through npc::World::take_car - its view number
// from npc::kMaxAgents), an ambulance (npc::Medic::take: its case goes back to the dispatcher) and a quarry
// lorry (npc::Quarry::take: with its load) are taken the same three steps. Which of the services a view is
// (`service`): 1 an ambulance (k), 2 a lorry (k), 0 neither. The shuttle bus is not (npc::World::can_take_car).
int CarSeatsSys::car_wire_kind(const JeepState& J) const { return dir_kind(J.dir); }      // (the tow yard: what kind a players' car is - npc/car_kinds.h; -1 none)

int CarSeatsSys::npc_service_of(int agent, int& k) const {
    k = -1;
    if (agent < npc::kMaxViews || agent == net::kNoTakeView) return 0;      // (kNoTakeView: a car of the tow yard - nobody's view)
    if (eng.medic_ && eng.medic_->sim && agent >= int(eng.medic_->view0) && agent < int(eng.medic_->view0 + 3 * eng.medic_->units.size()) && (agent - int(eng.medic_->view0)) % 3 == 0) { k = (agent - int(eng.medic_->view0)) / 3; return 1; }
    if (eng.quarry_ && eng.quarry_->sim && agent >= int(eng.quarry_->view0) && agent < int(eng.quarry_->view0 + eng.quarry_->units.size())) { k = agent - int(eng.quarry_->view0); return 2; }
    // (2026-12-05, the owner: "make possible that we can drive all cars": the road works' tipper and pickup, the
    //  recovery trucks, the rollers - 3, k as npc::Works::can_take counts them)
    if (eng.works_ && eng.works_->sim && agent >= int(eng.works_->view0)) {
        const int rel = agent - int(eng.works_->view0), per = 6, teams = int(eng.works_->units.size());
        if (rel < per * teams && rel % per < 2) { k = 2 * (rel / per) + rel % per; return 3; }
        if (rel < per * teams && rel % per == 2) { k = 2 * npc::Works::kTeams + npc::Works::kTows + rel / per; return 3; }      // (the roller: its driver's view names it)
        const int tr = agent - int(eng.works_->tow_view0);
        if (eng.works_->tow_view0 > 0 && tr >= 0 && tr < 2 * int(eng.works_->tows.size()) && tr % 2 == 0) { k = 2 * npc::Works::kTeams + tr / 2; return 3; }
    }
    return 0;
}

car_access::Target CarSeatsSys::fleet_access(int slot) const {
    using namespace car_access;
    if (slot < 0 || size_t(slot) >= eng.jeep_all_.size()) return {};
    const JeepState* c = eng.jeep_all_[size_t(slot)];
    if (!c || !c->posed) return {};
    Mode mode = c->access;
    if (c->net_owner && c->net_driven) {
        // The sender of an empty car only keeps its pose in sync. It uses
        // the same door rules as a local parked car. AI drivers have no seat.
        mode = Mode::Locked;
        if (eng.net_) for (const auto& peer : eng.net_->players()) {
            if (peer.id != c->net_owner || !peer.fresh) continue;
            mode = Mode::Passenger;
            break;
        }
    }
    if (mode != Mode::Passenger && glm::length(c->st.velocity) > npc::kTakeSpeed) mode = Mode::Moving;
    return {mode,slot,-1,c->net_key,car_reach(*c,eng.player_.eye_position())};
}

car_access::Target CarSeatsSys::npc_access(int agent, const JeepState* shown) const {
    using namespace car_access;
    if (!eng.npc_ || agent < 0 || size_t(agent) >= eng.npc_views_.size()) return {};
    const npc::View& v = eng.npc_views_[size_t(agent)];
    int k = -1;
    const int service = npc_service_of(agent,k);
    const bool roller = service == 3 && k >= 2*npc::Works::kTeams + npc::Works::kTows;
    const bool bus = (v.style & npc::kCarBus) != 0;
    if (!roller && (v.kind != npc::Kind::Car || v.hidden)) return {};
    Target result{Mode::Unavailable,-1,agent,v.look};
    if (eng.npc_cars_.empty() || eng.jeep_all_.size() < 4 || eng.jeep_all_.size() >= size_t(net::kMaxCars)) return result;

    // Buses and rollers have their own models, outside the pool lent to traffic.
    auto reach = [&](glm::vec3 pos, float yaw, float height, float half) {
        const glm::vec3 f(std::sin(yaw),0.f,-std::cos(yaw));
        const glm::vec3 d = eng.player_.eye_position() - (pos + glm::vec3(0,height,0));
        return glm::length(d - f * glm::clamp(glm::dot(d,f),-half,half));
    };
    if (roller) {
        const int team = k - 2*npc::Works::kTeams - npc::Works::kTows;
        if (!g_roller_model || size_t(team) >= eng.works_->units.size()) return result;
        const auto& c = eng.works_->units[size_t(team)].car[npc::Works::Roller];
        if (c.gone || !c.parked || std::abs(c.speed) > npc::kTakeSpeed) return result;
        result.distance = reach(c.pos,c.yaw,1.5f,1.6f);
    } else {
        if (v.style & npc::kCarCarried) return result;
        if (std::abs(v.speed) > npc::kTakeSpeed) { result.mode = Mode::Moving; return result; }
        if (bus) {
            if (!eng.bus_model_) return result;
            result.distance = reach(v.pos,v.yaw,1.f,3.8f);
        } else {
            if (!shown) for (const auto& c : eng.npc_cars_)
                if (c.agent == agent && c.car->posed) { shown = c.car; break; }
            if (shown) result.distance = car_reach(*shown,eng.player_.eye_position());
        }
    }
    const bool available = service == 1 ? eng.medic_->sim->replica() || eng.medic_->sim->can_take(k)
                         : service == 2 ? eng.quarry_->sim->replica() || eng.quarry_->sim->can_take(k)
                         : service == 3 ? eng.works_->sim->replica() || eng.works_->sim->can_take(k)
                         : agent < npc::kMaxViews && (eng.npc_->replica() || eng.npc_->can_take_car(agent));
    if (available) result.mode = service || bus || (v.style & npc::kCarPolice)
                                ? Mode::Open : civilian(uint32_t(agent),v.look);
    return result;
}

// A CAR IN A PLACE'S BAY (2026-12-25, the owner: "in some places i cannot find a car to drive in. they are all locked"). The cars on a
// package's `bay` lines were scenery: hundreds of cars nobody could open. Getting in makes one a players' car (npc_car_make, as a car of
// the tow yard: nobody's view) and takes the copy out of its bay, on every machine by its place. `at`: where one is looked for.
car_access::Target CarSeatsSys::parked_access(glm::vec3 at) const {
    using namespace car_access;
    ParkedCar c;
    if (!eng.npc_ || eng.npc_cars_.empty() || eng.jeep_all_.size() < 4 || !eng.sys<PackagesSys>().pkg_parked(at, 6.0f, c)) return {};
    Target t{ eng.jeep_all_.size() >= size_t(net::kMaxCars) ? Mode::Unavailable : Mode::Open, -1, -1, c.id };
    t.parked = int(c.id);
    const glm::vec3 f(std::sin(c.yaw), 0.f, -std::cos(c.yaw)), d = eng.player_.eye_position() - (c.pos + glm::vec3(0.f, 1.f, 0.f));
    t.distance = glm::length(d - f * glm::clamp(glm::dot(d, f), -.75f, .75f));
    return t;
}

// The record of it; `made`: this machine numbered it (alone, or the host), so the caller may step in.
bool CarSeatsSys::take_parked(glm::vec3 at, uint32_t taker) {
    ParkedCar c;
    if (!eng.sys<PackagesSys>().pkg_parked(at, 2.5f, c)) return false;
    net::NpcCarTaken t;
    t.agent = uint16_t(net::kNoTakeView); t.taker = taker;
    const uint8_t slot = uint8_t(uint32_t(std::abs(c.pos.x * 7.f + c.pos.z * 13.f)) % 21u);
    const uint8_t look = uint8_t(slot * npc::kCarKinds + (c.kind == npc::kMuscle ? int(npc::kSaloon) : c.kind));
    t.kind = uint8_t(npc::car_wire_kind(c.kind)); t.look = c.kind == npc::kMuscle ? npc::car_look_muscle(look) : npc::car_model_look(c.kind, look);
    t.p[0] = c.pos.x; t.p[1] = c.pos.y; t.p[2] = c.pos.z; t.yaw = -c.yaw;
    if (eng.net_ && eng.net_->role() == net::Role::Client) {              // (the host numbers it; its answer puts us in: npc_hits.cpp)
        if (eng.npc_take_asked_ > 0.f) return false;
        net::Event e = net::pack_taken(t);
        e.kind = net::Event::NpcCarTake; e.b[1] = float(t.kind); e.b[2] = float(t.look); e.from = eng.net_->id(); e.to = uint32_t(net::kNoTakeView);
        eng.net_->send_event(e);
        eng.npc_take_asked_ = .6f;
        return false;
    }
    return parked_make(t);
}

bool CarSeatsSys::parked_make(net::NpcCarTaken t) {
    if (eng.jeep_all_.size() >= size_t(net::kMaxCars)) return false;
    t.car = uint8_t(eng.jeep_all_.size());
    if (!npc_car_make(t)) return false;
    eng.sys<CustodySys>().wanted_crime(t.taker, int(game::wanted::Crime::AutoTheft), { t.p[0], t.p[1], t.p[2] });
    if (eng.net_) eng.net_->send_event(net::pack_taken(t));
    return true;
}

car_access::Target CarSeatsSys::nearby_car() const {
    using namespace car_access;
    Target closest;
    auto consider = [&](Target t) {
        if (t.within() && t.distance < closest.distance && t.mode != Mode::Unavailable && t.mode != Mode::Moving) closest = t;
    };
    for (size_t i = 0; i < eng.jeep_all_.size(); ++i) consider(fleet_access(int(i)));
    if (!eng.npc_ || eng.npc_cars_.empty()) return closest;
    for (const auto& c : eng.npc_cars_)
        if (c.agent >= 0 && c.car->posed) consider(npc_access(c.agent,c.car));
    consider(parked_access(eng.player_.eye_position()));
    if (eng.bus_model_) for (size_t i = 0; i < eng.npc_views_.size() && i < size_t(npc::kMaxAgents); ++i) {
        const auto& v = eng.npc_views_[i];
        if (v.kind == npc::Kind::Car && (v.style & npc::kCarBus)) consider(npc_access(int(i)));
    }
    if (g_roller_model && eng.works_ && eng.works_->sim)
        for (size_t t = 0; t < eng.works_->units.size(); ++t) consider(npc_access(int(eng.works_->view0) + 6*int(t) + 2));
    return closest;
}

bool CarSeatsSys::enter_target(const car_access::Target& target, bool hacked) {
    using namespace car_access;
    if (!target.within() || target.mode == Mode::None) return false;
    if (target.mode == Mode::Passenger) {
        eng.jeep_ride_ = target.fleet;
        eng.fly_mode_ = false;
        return true;
    }
    if (target.mode != Mode::Open && !(target.mode == Mode::Hackable && hacked)) {
        hud_notice(target.mode == Mode::Hackable ? "LOCKED    /    Press ` for AR" : "VEHICLE LOCKED",1.8f);
        return true;
    }
    int selected = target.fleet;
    if (target.parked >= 0) {
        ParkedCar c;
        if (!eng.sys<PackagesSys>().pkg_parked_id(uint32_t(target.parked), c)) return false;
        selected = int(eng.jeep_all_.size());
        if (!take_parked(c.pos, eng.net_ ? eng.net_->id() : 0u)) return true;
    }
    if (target.agent >= 0) {
        selected = int(eng.jeep_all_.size());
        if (!npc_request_car(target.agent,hacked)) return true;   // remote entry waits for the assigned car number
    }
    if (selected < 0 || size_t(selected) >= eng.jeep_all_.size()) return false;
    if (hacked) eng.jeep_all_[size_t(selected)]->access = Mode::Open;
    return eng.jeep_enter(selected);
}

// Process the same Use binding as boarding. Only a fresh, visible target from
// the last drawn frame can start a hold. Never fall through to a neighbour.
bool CarSeatsSys::ar_vehicle_input(bool pressed, bool held, float dt) {
    using namespace car_access;
    if (!held && !eng.ar_hold_.active()) return false;
    if (!held || eng.state_ != State::Playing || eng.terrain_edit_mode_ || eng.sys<HudSys>().hud_mode() != HudMode::OnFoot ||
        !eng.jeep_ || eng.jeep_driving() || eng.jeep_ride_ >= 0 || car_entry_busy() ||
        eng.ar_vehicle_.mode == Mode::None || eng.frame_number_ > eng.ar_vehicle_frame_ + 1) {
        eng.ar_hold_ = {};
        return false;
    }
    const Target& focus = eng.ar_vehicle_;
    const Target live = focus.fleet >= 0 ? fleet_access(focus.fleet)
                      : focus.agent >= 0 ? npc_access(focus.agent)
                      : focus.parked >= 0 ? parked_access(eng.player_.eye_position()) : focus;
    if (!focus.same(live) || !live.within() || !focus.within()) {
        eng.ar_hold_ = {};
        return false;
    }
    const auto action = eng.ar_hold_.step(live,pressed,held,dt);
    if (action == car_access::Action::Begin && live.agent >= 0 && eng.net_ && eng.net_->role() == net::Role::Client) {
        net::Event e{};
        e.kind = net::Event::NpcCarTake; e.from = eng.net_->id(); e.to = uint32_t(live.agent);
        e.a[0] = 1.f; e.a[1] = float(live.identity);
        eng.net_->send_event(e);
    }
    if (action == car_access::Action::Complete) {
        log::infof("[ar] unlocked fleet %d NPC %d",live.fleet,live.agent);
        enter_target(live,true);
    } else if (pressed && live.mode != Mode::Hackable) enter_target(live);
    return true;
}

// A CAR OF A HOSTED PLACE'S TRAFFIC (places/sector_people.cpp): that world is this machine's alone, so its numbers mean nothing to the
// others - the car goes over as one of a bay does, by where it stands.
bool CarSeatsSys::guest_take(int agent, bool hacked) {
    const auto mode = npc_access(agent).mode;
    if (mode != car_access::Mode::Open && !(mode == car_access::Mode::Hackable && hacked)) return false;
    const bool client = eng.net_ && eng.net_->role() == net::Role::Client;
    if (client && eng.npc_take_asked_ > 0.f) return false;
    net::NpcCarTaken t;
    npc_taken_record(agent, t);
    if (!eng.npc_->can_take_car(agent) || !eng.npc_->take_car(agent)) return false;
    t.agent = uint16_t(net::kNoTakeView); t.taker = eng.net_ ? eng.net_->id() : 0u;
    if (!client) return parked_make(t);
    net::Event e = net::pack_taken(t);
    e.kind = net::Event::NpcCarTake; e.b[1] = float(t.kind); e.b[2] = float(t.look); e.from = eng.net_->id(); e.to = uint32_t(net::kNoTakeView);
    eng.net_->send_event(e);
    eng.npc_take_asked_ = .6f;
    return false;
}

bool CarSeatsSys::npc_request_car(int agent, bool hacked) {
    if (eng.sys<SectorPeopleSys>().here()) return guest_take(agent, hacked);
    const bool replica = eng.npc_->replica();
    int sk = -1;
    const int sv = npc_service_of(agent, sk);
    // (a client never numbers a car itself, even while its copy of the world is not the host's yet - the moment after
    //  joining: the number would be the host's for another car. A CAR'S KEY)
    const bool authority = (sv == 1 ? !eng.medic_->sim->replica() : sv == 2 ? !eng.quarry_->sim->replica() : sv == 3 ? !eng.works_->sim->replica() : !replica) &&
                           !(eng.net_ && eng.net_->role() == net::Role::Client);
    if (authority) return npc_host_take(agent, eng.net_ ? eng.net_->id() : 0u, hacked);
    if (!eng.net_ || eng.npc_take_asked_ > 0.0f) return false;
    net::Event e{};
    e.kind = net::Event::NpcCarTake; e.from = eng.net_->id(); e.to = uint32_t(agent);
    e.a[0] = hacked ? 2.f : 0.f; e.a[1] = float(eng.npc_views_[size_t(agent)].look);
    eng.net_->send_event(e);
    eng.npc_take_asked_ = 0.6f;
    log::infof("[jeep] asked the host for NPC car %d", agent);
    return false;                                              // (not ours yet: the host's answer puts us in it)
}

// What a taken car's record says of it - its kind on the wire, look, paint, where its body stands - from its view and
// the model it is shown with (npc_host_take; the tow yard keeps a towed NPC car by the same record: levels/city/code/tow_yard.cpp).
// t.car and t.taker are the caller's.
void CarSeatsSys::npc_taken_record(int agent, net::NpcCarTaken& t) const {
    t = net::NpcCarTaken{};
    if (agent < 0 || size_t(agent) >= eng.npc_views_.size()) return;
    const npc::View v = eng.npc_views_[size_t(agent)];
    t.agent = uint16_t(agent); t.look = v.look; t.kind = uint8_t(npc::car_kind(v.look));
    t.p[0] = v.pos.x; t.p[1] = v.pos.y; t.p[2] = v.pos.z; t.yaw = -v.yaw;
    if (v.style & npc::kCarBus) t.kind = uint8_t(npc::kBus);      // (the shuttle: its own car model, bus_model_)
    if ((v.style & npc::kCarPolice) && v.kind == npc::Kind::Car) t.paint |= net::kTakenPolice;      // (its paint is decided here, once: npc_car_make)
    // (the model it is shown with here says what kind it is: the look only asks for one)
    for (const NpcCar& c : eng.npc_cars_)
        if (c.agent == agent) {
            if (const int k = dir_kind(c.car->dir); k == npc::kMuscle) { t.kind = uint8_t(npc::kSaloon); t.look = npc::car_look_muscle(t.look); }      // (a saloon on the wire, its look says which model)
            else if (k == npc::kJeep) { t.kind = uint8_t(npc::kSuv); t.look = npc::car_look_jeep(t.look); }      // (2026-12-05: an SUV on the wire, its look says the jeep)
            else if (k == npc::kTow) { t.kind = uint8_t(npc::kTruck); t.look = npc::kTowLook; }                   // (a truck on the wire, the recovery trucks' livery)
            else if (k == npc::kPoliceCar) t.kind = uint8_t(npc::kSaloon);      // (the police model is shown only, no kind of the wire - taken_is_sane refused the record and a towed police wreck "could not be made"; the paint's flag says police)
            else if (k == npc::kMilitaryModel || k == npc::kArmourModel) t.kind=uint8_t(npc::car_kind(t.look));
            else if (k >= 0) {
                t.kind = uint8_t(npc::car_wire_kind(k));
                t.look = npc::car_model_look(k,t.look);
            }
            // (where its body stands now - on its wheels, on the ground - rather than its lane's centre line)
            const glm::vec3 p(c.car->st.body[3]); t.p[0] = p.x; t.p[1] = p.y; t.p[2] = p.z;
        }
}

// The authority's part. `taker`: the player who gets in (this machine's id, or a client's).
// Existing take event, with a begin and finish for cars with electronic locks.
// Recheck the host's own view, proximity and elapsed time before transferring.
void CarSeatsSys::npc_remote_take(const net::Event& e) {
    using namespace car_access;
    const int agent = int(e.to);
    if (agent == net::kNoTakeView) {                               // (a car of a bay: the client says which; he stands beside it, and it is taken once)
        net::NpcCarTaken t;
        t.agent = uint16_t(net::kNoTakeView); t.taker = e.from; t.yaw = e.b[0];
        t.kind = uint8_t(std::clamp(e.b[1], 0.f, 255.f)); t.look = uint8_t(std::clamp(e.b[2], 0.f, 255.f));
        for (int i = 0; i < 3; ++i) t.p[i] = e.a[i];
        const glm::vec3 at(e.a[0], e.a[1], e.a[2]);
        if (!net::taken_is_sane(t, net::kMaxCars)) return;
        for (const JeepState* c : eng.jeep_all_) if (c && c->posed && glm::distance(glm::vec3(c->st.body[3]), at) < 1.5f) return;
        for (const auto& peer : eng.net_->players())
            if (peer.id == e.from && peer.fresh && peer.state.health && glm::distance(glm::vec3(peer.state.px, peer.state.py, peer.state.pz), at) < kReach + 2.5f) { parked_make(t); break; }
        return;
    }
    const Target target = npc_access(agent);
    if (target.mode == Mode::Open && e.a[0] == 0.f) {
        npc_host_take(agent,e.from,false);
        return;
    }
    if (target.mode != Mode::Hackable || e.a[1] != float(target.identity)) return;
    for (const auto& peer : eng.net_->players()) {
        if (peer.id != e.from || !peer.fresh || !peer.state.health) continue;
        const glm::vec3 p(peer.state.px,peer.state.py,peer.state.pz);
        if (glm::distance(p,eng.npc_views_[size_t(agent)].pos) > kReach + 2.5f) break;
        if (e.a[0] == 1.f) eng.ar_remote_[e.from] = {target,eng.frame_clock_s_};
        else {
            auto it = eng.ar_remote_.find(e.from);
            if (e.a[0] == 2.f && it != eng.ar_remote_.end() && it->second.finish(target,eng.frame_clock_s_))
                npc_host_take(agent,e.from,true);
            eng.ar_remote_.erase(e.from);
        }
        break;
    }
}

bool CarSeatsSys::npc_host_take(int agent, uint32_t taker, bool hacked) {
    const auto mode = npc_access(agent).mode;
    if (mode != car_access::Mode::Open && !(mode == car_access::Mode::Hackable && hacked)) return false;
    int sk = -1;
    const int sv = npc_service_of(agent, sk);
    if (sv == 1 ? (eng.medic_->sim->replica() || !eng.medic_->sim->can_take(sk)) : sv == 2 ? (eng.quarry_->sim->replica() || !eng.quarry_->sim->can_take(sk)) : sv == 3 ? (eng.works_->sim->replica() || !eng.works_->sim->can_take(sk))
                : (eng.npc_->replica() || agent >= npc::kMaxViews || !eng.npc_->can_take_car(agent))) return false;
    const npc::View v = eng.npc_views_[size_t(agent)];              // (before it is let go: that moves it away)

    net::NpcCarTaken t;
    npc_taken_record(agent, t);
    t.car = uint8_t(eng.jeep_all_.size()); t.taker = taker;
    if (sv == 3 && sk >= 2 * npc::Works::kTeams + npc::Works::kTows) {      // (a roller: its own wire kind; where it stands is the works' - its view is its driver's)
        const size_t team = size_t(sk - 2 * npc::Works::kTeams - npc::Works::kTows);
        if (!g_roller_model || team >= eng.works_->units.size()) return false;
        const npc::Works::Car& c = eng.works_->units[team].car[npc::Works::Roller];
        t.kind = uint8_t(npc::kRoller); t.look = 0;
        t.p[0] = c.pos.x; t.p[1] = c.pos.y; t.p[2] = c.pos.z; t.yaw = -c.yaw;
    }
    const bool ok = sv == 1 ? eng.medic_->sim->take(sk) : sv == 2 ? eng.quarry_->sim->take(sk) : sv == 3 ? eng.works_->sim->take(sk) : eng.npc_->take_car(agent);
    if (!ok) return false;
    if (!npc_car_make(t)) return false;
    // The host rules on theft once, at the successful transfer. Replays and
    // entering the same car again never create a new report.
    eng.sys<CustodySys>().wanted_crime(taker,int(game::wanted::Crime::AutoTheft),{t.p[0],t.p[1],t.p[2]});
    if (eng.net_) eng.net_->send_event(net::pack_taken(t));
    return true;
}

// Every machine's part: the car with that number is made of a model from the pool. True when
// it is there afterwards (made now, or known already).
bool CarSeatsSys::npc_car_make(const net::NpcCarTaken& t) {
    if (!net::taken_is_sane(t, net::kMaxCars) || eng.jeep_all_.size() < 4) return false;
    if (size_t(t.car) > eng.jeep_all_.size()) {                    // (the ones in front of it first: npc_taken_tick)
        for (const net::NpcCarTaken& w : eng.npc_taken_wait_) if (w.car == t.car) return false;
        eng.npc_taken_wait_.push_back(t);
        return false;
    }
    const uint16_t key = net::taken_slot_key(t, [&](int i) { return eng.jeep_all_[size_t(i)]->net_key; });
    // A CAR'S KEY (net_state.h): a number we have already is the same car only when its key is the record's. Not so: we
    // made another car of the traffic under that number while apart from the host (playing alone, the host lost for a
    // moment) - the host's word counts: its car takes the number, ours goes to the end of the list, a car of this
    // machine only (its states carry its own key, so nobody draws them on another car).
    int displaced = -1;
    if (size_t(t.car) < eng.jeep_all_.size()) {
        if (eng.jeep_all_[t.car]->net_key == key) return true;        // (told again: we have it)
        const bool host_word = eng.net_ && eng.net_->role() == net::Role::Client;           // (a client hears this only from the host)
        if (!host_word || !(eng.jeep_all_[t.car]->net_key & 0x8000u) || eng.jeep_all_.size() >= size_t(net::kMaxCars)) {
            log::warnf("[jeep] the taken car number %d told is another car here (key %04X, told %04X): kept", int(t.car), unsigned(eng.jeep_all_[t.car]->net_key), unsigned(key));
            return false;
        }
        displaced = int(t.car);
    }
    if (eng.npc_cars_.empty()) return false;
    const bool roller = int(t.kind) == npc::kRoller;      // (2026-12-05: a road works' roller - a new copy of its model, as the bus)
    const bool bus = int(t.kind) == npc::kBus || roller;  // (use the struck shuttle itself if it is here)
    JeepState* model = roller ? ROLLER_MODEL : bus ? eng.bus_model_ : kind_model(eng.jeep_all_, int(t.kind));
    const int shown=npc::car_show_kind(t.look);
    if (npc::road_variant(shown) && npc::car_wire_kind(shown)==int(t.kind))
        for (auto* c:eng.jeep_all_) if (dir_kind(c->dir)==shown) { model=c; break; }
    if (int(t.kind) == npc::kSaloon && npc::car_show_kind(t.look) == npc::kMuscle)      // (the muscle car: npc/car_kinds.h)
        for (JeepState* c : eng.jeep_all_) if (dir_kind(c->dir) == npc::kMuscle) { model = c; break; }
    if (int(t.kind) == npc::kSuv && npc::car_show_kind(t.look) == npc::kJeep)          // (the jeep: npc/car_kinds.h kJeep)
        for (JeepState* c : eng.jeep_all_) if (dir_kind(c->dir) == npc::kJeep) { model = c; break; }
    if (int(t.kind) == npc::kTruck && npc::car_show_kind(t.look) == npc::kTow && g_tow_model) model = TOW_MODEL;      // (a recovery truck)
    if ((t.paint & net::kTakenPolice) && g_police_model) {
        const int k=police_model_kind(t.look);
        model=k==npc::kPoliceCar ? POLICE_MODEL : static_cast<JeepState*>(g_reserve[k-npc::kMilitaryModel]);
    }
    if (!model) return false;
    const std::string& kind = model->dir;
    // the model that is shown as this very car, else a free one of its kind, else one of its kind, else any
    const int shown_as = eng.sys<SectorPeopleSys>().here() ? -2 : int(t.agent);      // (at a hosted place the cars shown are that place's: another world's number)
    int pick = -1, rank = 0;
    for (size_t k = 0; k < eng.npc_cars_.size(); ++k) {
        const NpcCar& c = eng.npc_cars_[k];
        if (c.car->shuttle_slot >= 0 && (c.agent != shown_as || !bus)) continue;
        const bool same = c.car->dir == kind;
        const int r = (same && c.agent == shown_as) ? 4 : (same && c.agent < 0) ? 3 : same ? 2 : 1;
        if (r > rank) { rank = r; pick = int(k); }
    }
    const bool bay = !bus && int(t.agent) == net::kNoTakeView && rank < 3;      // (a bay's car, no spare model of its kind: a new one, so that it stays the car it was)
    if ((bus && rank != 4) || bay) {
        eng.sys<CarStreamSys>().npc_car_add(*model);
        pick = int(eng.npc_cars_.size()) - 1;
    }
    JeepState* J = eng.npc_cars_[size_t(pick)].car;
    if (J->shuttle_slot >= 0) {
        if (size_t(J->shuttle_slot) < eng.bus_shown_.size()) eng.bus_shown_[J->shuttle_slot] = 0;
        J->shuttle_slot = -1;
        J->shuttle_hit = false;
    }
    eng.npc_cars_.erase(eng.npc_cars_.begin() + pick);
    if (!bus && !bay) eng.sys<CarStreamSys>().npc_car_add(*model);    // (the pool gets another of that kind: the traffic keeps its looks)
    // (its paint: an ambulance white, a lorry orange, the military police olive - as npc_cars_place shows them)
    int sk = -1;
    const int sv = npc_service_of(int(t.agent), sk);
    const bool police = (t.paint & net::kTakenPolice) != 0;      // (the record's: a late joiner's view of that number is somebody else now)
    int ptex = -6;
    const glm::vec3 paint = bus ? glm::vec3(0.93f, 0.94f, 0.95f)
                          : npc_paint_of(t.look == npc::kTowLook ? t.look : npc::car_look(int(t.kind) % npc::kCarKinds, t.look), police, int(t.kind) == npc::kAmbulance, ptex);      // (and its finish: car_kinds.h car_finish)
    // (2026-12-14, the owner: "sometimes car colour changes when I step in": the very model this machine showed as that car
    //  keeps its paint - the record's look is the wire's, which for a car shown with a model of another kind (all of its
    //  own lent) is re-kinded and so re-painted. Painted from the record only where the car was not shown as this model)
    const bool shown_so = rank == 4 && !police && !bus;
    if (!roller && !shown_so) paint_car(eng.jeep_draw_, *J, paint, ptex);      // (a roller keeps its model's yellow)
    if (glm::vec3 was; eng.sys<PackagesSys>().pkg_parked_take({ t.p[0], t.p[1], t.p[2] }, was)) paint_car(eng.jeep_draw_, *J, was, -6);      // (it stood in a bay: gone from there, its colour kept)
    J->access = car_access::Mode::Open;       // the pool's template may have had a lock
    J->net_owner = 0; J->net_driven = false; J->net_mine = false; J->snd_running = false; J->lights_on = false; J->brake_in = 0.0f;
    // (its own work: a lorry keeps the load it had - every machine reads it from the lorries' last state)
    J->siren = false; J->tip = J->tip_want = 0.0f; J->load = 0.0f;
    if (sv == 2 && sk >= 0 && size_t(sk) < eng.quarry_->units.size()) J->load = eng.quarry_->units[size_t(sk)].load;
    if (sv == 1 && sk >= 0) eng.medic_->gone[sk % npc::Medic::kFleet] = 3.0f;
    if (sv == 2 && sk >= 0) eng.quarry_->gone[sk % npc::Quarry::kFleet] = 3.0f;
    J->door_want[0] = J->door_want[1] = 0.0f; J->door_hold = 0.0f;
    // (upright where it stands: the lean and dip it was shown with are the NPC engine's)
    const glm::vec3 p(t.p[0], t.p[1], t.p[2]);
    car_plate::assign(eng.jeep_draw_, *J, t.agent, true);
    eng.sys<CarGroundSys>().car_settle(*J, p, t.yaw);                                  // (on its four wheels where it stands: not at the NPC engine's height, which is the lane's)
    J->net_key = key;
    eng.jeep_all_.push_back(J);
    if (displaced >= 0) {
        std::swap(eng.jeep_all_[size_t(displaced)], eng.jeep_all_.back());
        eng.npc_taken_.erase(std::remove_if(eng.npc_taken_.begin(), eng.npc_taken_.end(), [&](const net::NpcCarTaken& w) { return int(w.car) == displaced; }), eng.npc_taken_.end());
        if (eng.jeep_ride_ == displaced) eng.jeep_ride_ = int(eng.jeep_all_.size()) - 1;
        log::infof("[jeep] the host's taken car number %d replaces ours (key %04X), which is number %zu now, ours alone", displaced, unsigned(eng.jeep_all_.back()->net_key), eng.jeep_all_.size() - 1);
    }
    eng.npc_taken_.push_back(t);
    // (a copy of the host's world still has the car for a moment: not shown twice)
    if (eng.npc_ && eng.npc_->replica() && !eng.sys<SectorPeopleSys>().here() && t.agent < uint32_t(npc::kMaxViews)) eng.npc_gone_[t.agent] = 3.0f;      // (the commuters' cars too)
    log::infof("[jeep] NPC car %d (%s) at (%.1f, %.1f, %.1f) is a players' car now: number %d of %zu", int(t.agent), J->dir.c_str(), p.x, p.y, p.z, int(t.car), eng.jeep_all_.size());
    return true;
}

// Once a frame (multiplayer.cpp): the cars that waited for the ones in front of them; and a
// second after somebody joined, every machine tells of the cars it knows - where they stand
// now - so the newcomer's list of cars is the others'.
void CarSeatsSys::npc_taken_tick(float dt) {
    eng.npc_take_asked_ = std::max(0.0f, eng.npc_take_asked_ - dt);
    for (auto it = eng.ar_remote_.begin(); it != eng.ar_remote_.end();)
        if (!eng.net_ || eng.net_->role() != net::Role::Host || eng.frame_clock_s_ - it->second.since > car_access::kSeconds + 2.0)
            it = eng.ar_remote_.erase(it);
        else ++it;
    for (bool again = true; again && !eng.npc_taken_wait_.empty();) {
        again = false;
        for (size_t i = 0; i < eng.npc_taken_wait_.size(); ++i) {
            const net::NpcCarTaken t = eng.npc_taken_wait_[i];
            if (size_t(t.car) > eng.jeep_all_.size()) continue;
            eng.npc_taken_wait_.erase(eng.npc_taken_wait_.begin() + ptrdiff_t(i));
            npc_car_make(t);
            again = true;
            break;
        }
    }
    if (!eng.net_) return;
    // (only the host tells: its list is THE list - a client's own, made while apart, would number other cars: A CAR'S KEY)
    if (eng.net_->role() != net::Role::Host) { eng.npc_taken_resend_ = -1.0f; return; }
    if (eng.npc_taken_resend_ < 0.0f) return;
    eng.npc_taken_resend_ -= dt;
    if (eng.npc_taken_resend_ >= 0.0f) return;
    for (net::NpcCarTaken t : eng.npc_taken_) {
        if (size_t(t.car) >= eng.jeep_all_.size()) continue;
        const JeepState& J = *eng.jeep_all_[t.car];
        const glm::vec3 p(J.st.body[3]), f = -glm::vec3(J.st.body[2]);
        t.p[0] = p.x; t.p[1] = p.y; t.p[2] = p.z; t.yaw = std::atan2(-f.x, -f.z); t.taker = 0;
        eng.net_->send_event(net::pack_taken(t));
    }
    log::infof("[jeep] told the newcomer of %zu taken NPC cars", eng.npc_taken_.size());
}

// VIBE_TEST_NPC_CAR=<frame>[,<throttle>[,<mode>]]: the player takes a car of the NPC world
// and drives it (tests; not with VIBE_TEST_HOLD or VIBE_TEST_JEEP).
//   mode 0  at that frame the player is put at the driver's door of the nearest NPC car that
//           stands (a parked one, or one at a pump) and presses Use;
//   mode 1  at that frame the player is put on the lane of the nearest car that drives on the
//           road, 75 m ahead of it, and stands there; when a car has stopped for him he goes to
//           its door and presses Use (whoever sits in it is put out);
//   mode 2  he is put at the door of the nearest car in a place's bay (parked_access) and presses Use.
//   mode 3  "..,3,<x>,<z>": he travels to that spot of any road on the planet (home coordinates), stands there until a car
//           has stopped for him, and takes it as in mode 1 (the roads of the places from outside).
// From then on: <throttle> (default 0.6) straight ahead. The log says each step ("[jeep] test:").
void CarSeatsSys::npc_car_test(InputFrame& in) {
    static const char* spec = std::getenv("VIBE_TEST_NPC_CAR");
    if (!spec || !eng.npc_ || !eng.jeep_) return;
    static int at = -1, mode = 0, phase = 0;
    static float throttle = 0.6f;
    static glm::vec3 stand(0.0f);
    static glm::dvec2 far_spot(0.0);
    if (at < 0) { at = 0; std::sscanf(spec, "%d,%f,%d,%lf,%lf", &at, &throttle, &mode, &far_spot.x, &far_spot.y); }
    const float half = game::Player::kHalfExtents.y;
    auto put = [&](glm::vec3 feet) {
        eng.player_.position = feet + glm::vec3(0.0f, half + 0.05f, 0.0f);
        eng.player_.velocity = glm::vec3(0.0f);
        eng.prev_player_position_ = eng.player_.position;
    };
    // (to the driver's door of that car of the pool, and Use)
    auto take = [&](const NpcCar& c) {
        const JeepState& J = *c.car;
        glm::vec3 door = glm::vec3(J.st.body * glm::vec4(-1.75f, 0.0f, 0.15f, 1.0f));
        door.y = glm::vec3(J.st.body[3]).y;
        put(door);
        const int agent = c.agent;
        const npc::View v = eng.npc_views_[size_t(agent)];
        int inside = 0;
        for (const npc::View& p : eng.npc_views_) if (p.kind == npc::Kind::Person && p.hidden && int(p.car) == agent) ++inside;
        const size_t cars = eng.jeep_all_.size();
        const bool used = eng.jeep_use();
        log::infof("[jeep] test: at the door of NPC car %d (pose %d, %.1f m/s, %d inside) at (%.1f, %.1f, %.1f): use -> %d, driving %d, players' cars %zu -> %zu",
                   agent, int(v.pose), double(v.speed), inside, v.pos.x, v.pos.y, v.pos.z, int(used), int(eng.jeep_driving()), cars, eng.jeep_all_.size());
        phase = eng.jeep_driving() ? 2 : 3;
    };
    if (mode == 2 && phase == 0) {
        ParkedCar c;
        if (int(eng.frame_number_) < at) return;
        if (!eng.sys<PackagesSys>().pkg_parked(eng.player_.position, 300.f, c)) { if (int(eng.frame_number_) == at) log::warnf("[jeep] test: no car in a bay within 300 m"); return; }
        put(c.pos + glm::vec3(-std::cos(c.yaw), 0.f, -std::sin(c.yaw)) * 1.75f);
        const size_t cars = eng.jeep_all_.size();
        const bool used = eng.jeep_use();
        log::infof("[jeep] test: a bay's car (kind %d) at (%.1f, %.1f, %.1f): use -> %d, players' cars %zu -> %zu", c.kind, c.pos.x, c.pos.y, c.pos.z, int(used), cars, eng.jeep_all_.size());
        phase = 2;
        return;
    }
    if (mode == 3 && phase < 2 && int(eng.frame_number_) >= at) {
        const glm::dvec3 G = globe::to_planet(globe::Chart{}, far_spot.x, far_spot.y);
        if (phase == 0) { SectorName n; n.name = "the test's road"; n.G = G; eng.sys<SectorsSys>().travel_to(n); phase = 1; at = int(eng.frame_number_); }
        const glm::dvec2 p = globe::to_chart(globe::current(), G);
        stand = glm::vec3(float(p.x), 0.0f, float(p.y));
        stand.y = eng.sys<CarGroundSys>().people_ground(stand.x, stand.z);
    }
    if (phase == 0 && int(eng.frame_number_) >= at) {
        const glm::vec3 eye = eng.player_.eye_position();
        const NpcCar* best = nullptr; float bd = 1e9f;
        for (const NpcCar& c : eng.npc_cars_) {
            if (c.agent < 0 || !c.car->posed || size_t(c.agent) >= eng.npc_views_.size()) continue;
            const npc::View& v = eng.npc_views_[size_t(c.agent)];
            if (mode == 0 && npc_access(c.agent,c.car).mode != car_access::Mode::Open) continue;
            if (mode == 0 ? !(v.pose == npc::Pose::Park && std::abs(v.speed) < 0.1f) : !(v.pose == npc::Pose::Drive && v.speed > 8.0f)) continue;
            const float d = glm::distance(v.pos, eye);
            if (d < bd) { bd = d; best = &c; }
        }
        if (!best) { if (int(eng.frame_number_) == at) log::warnf("[jeep] test: no NPC car %s near the player yet", mode == 0 ? "that stands" : "that drives"); if (int(eng.frame_number_) > at + 1200) phase = 3; return; }
        if (mode == 0) { take(*best); return; }
        // on its lane, 75 m ahead of it
        const npc::View& v = eng.npc_views_[size_t(best->agent)];
        float d = 0.0f, h = 0.0f, s = 0.0f;
        glm::vec3 c0; glm::vec2 dir;
        if (!highway::nearest(v.pos.x, v.pos.z, 30.0f, d, h, s) || !highway::point_along(s, c0, dir)) return;      // (not on the road just now: next frame)
        const float sgn = glm::dot(dir, glm::vec2(std::sin(v.yaw), -std::cos(v.yaw))) >= 0.0f ? 1.0f : -1.0f;
        const float len = std::max(highway::course_length(), 1.0f);
        if (!highway::point_along(std::fmod(s + sgn * 75.0f + len, len), c0, dir)) return;
        dir *= sgn;
        stand = c0 + glm::vec3(-dir.y, 0.0f, dir.x) * 1.9f;
        put(stand);
        log::infof("[jeep] test: standing on the lane at (%.1f, %.1f, %.1f), %.0f m ahead of NPC car %d that drives at %.1f m/s", stand.x, stand.y, stand.z, double(glm::distance(stand, v.pos)), best->agent, double(v.speed));
        phase = 1;
        return;
    }
    if (phase == 1) {
        put(stand);
        in.fwd = in.back = in.left = in.right = in.jump = false; in.move_x = in.move_y = 0.0f;
        for (const NpcCar& c : eng.npc_cars_) {
            if (c.agent < 0 || !c.car->posed || size_t(c.agent) >= eng.npc_views_.size()) continue;
            const npc::View& v = eng.npc_views_[size_t(c.agent)];
            const float d = glm::distance(v.pos, stand);
            if (mode == 3 && d < 12.0f && v.speed > 0.3f) put(v.pos + glm::vec3(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)) * 5.5f);      // (it would go round him: he stays before it)
            if (eng.frame_number_ % 60 == 0 && d < 120.0f) log::infof("[jeep] test: NPC car %d is %.1f m from the player, %.1f m/s", c.agent, double(d), double(v.speed));
            if (d < 14.0f && std::abs(v.speed) < 0.3f && npc_access(c.agent,c.car).mode == car_access::Mode::Open) { log::infof("[jeep] test: NPC car %d stopped %.1f m from the player", c.agent, double(d)); take(c); return; }
        }
        if (int(eng.frame_number_) > at + (mode == 3 ? 9000 : 2400)) { log::warnf("[jeep] test: no car stopped for the player"); phase = 3; }
        return;
    }
    if (phase == 2 && eng.jeep_driving()) {
        in.move_y = throttle; in.move_x = 0.0f;
        if (eng.frame_number_ % 60 == 0) {
            const glm::vec3 p(eng.jeep_->st.body[3]);
            log::infof("[jeep] test: driving the taken car (%s): at (%.1f, %.1f, %.1f), %.1f m/s", eng.jeep_->dir.c_str(), p.x, p.y, p.z, double(glm::length(eng.jeep_->st.velocity)));
        }
    }
}

// A VEHICLE'S OWN WORK (2026-12-01, "drive every car"). The driver of a players' ambulance switches its siren
// and light bar with the vehicle function key, G (Action::Vehicle; police_place / siren_audio_tick show them for every players' car whose `siren` is on);
// the driver of a players' tipper raises and lowers its body with the same key - up in 6 s, down in 8 s, as the quarry's
// lorries do (npc/quarry.cpp Tip), only while it stands or creeps - and the load it was taken with pours out
// of the tail once the body is past half-way (grit and dust, as at a drop). Every machine sees both through
// net::CarState::extra. In every other car G is the horn, for as long as it is held (2026-12-26; the same bit: car_horn.cpp).
// Hooks: VIBE_TEST_CAR_WORK=<frame>: at that frame the driven car's siren goes on / its
// body goes up (tests).
void CarSeatsSys::car_work_tick(JeepState& J, float dt, bool driven, bool key) {
    const int kind = dir_kind(J.dir);
    if (driven) {
        if (key && !J.prev_g) {
            if (kind == npc::kAmbulance) J.siren = !J.siren;
            if (kind == npc::kTipper) J.tip_want = J.tip_want > 0.5f ? 0.0f : 1.0f;
        }
        if (kind != npc::kAmbulance && kind != npc::kTipper) J.siren = key;      // (any other car: the horn, while it is held - car_horn.cpp)
        J.prev_g = key;
        if (static const int at = std::getenv("VIBE_TEST_CAR_WORK") ? std::atoi(std::getenv("VIBE_TEST_CAR_WORK")) : -1; at >= 0 && int(eng.frame_number_) == at) {
            if (kind == npc::kAmbulance) J.siren = true;
            if (kind == npc::kTipper) J.tip_want = 1.0f;
            log::infof("[car-work] test: %s - siren %d, body up %d, load %.2f", J.dir.c_str(), int(J.siren), int(J.tip_want > 0.5f), double(J.load));
        }
    }
    if (kind != npc::kTipper) { J.tip = J.tip_want = 0.0f; return; }
    const float sp = glm::length(J.st.velocity);
    if (J.tip_want > J.tip && sp < 2.0f) J.tip = std::min(J.tip_want, J.tip + dt / 6.0f);
    else if (J.tip_want < J.tip) J.tip = std::max(J.tip_want, J.tip - dt / 8.0f);
    if (J.tip > 0.5f && J.load > 0.0f) {
        const float was = J.load;
        J.load = std::max(0.0f, J.load - dt / 8.0f * glm::smoothstep(0.5f, 0.9f, J.tip));
        // (what pours: grit off the tail, dust where it lands - the lorries' own look, quarry.cpp)
        const glm::mat4& B = J.st.body;
        const glm::vec3 f = -glm::vec3(B[2]);
        static float acc = 0.0f;
        if (const uint32_t cnt = gpup::take_rate(acc, 120.0f * (was - J.load > 0.0f ? 1.0f : 0.0f), dt)) {
            gpup::Burst b; b.kind = gpup::Debris; b.count = cnt;
            b.pos = glm::vec3(B[3]) - f * 3.9f + glm::vec3(0.0f, 1.2f, 0.0f); b.pos_jit = glm::vec3(0.9f, 0.25f, 0.3f);
            b.vel = -f * 1.4f + glm::vec3(0.0f, -0.5f, 0.0f); b.vel_jit = 0.7f;
            b.size = 0.035f; b.size_jit = 0.5f; b.life = 2.5f; b.life_jit = 0.4f;
            b.color = glm::vec3(0.62f, 0.50f, 0.36f); b.opacity = 1.0f;
            b.floor_y = eng.sys<CarGroundSys>().people_ground(b.pos.x, b.pos.z) - 0.02f;
            gpup::emit(b);
        }
        if (J.load <= 0.0f) log::infof("[car-work] %s: the load is out", J.dir.c_str());
    }
}

// VIBE_TEST_ENTER=<kind>[,<frame>[,<throttle>[,<frames>]]] (tests: "drive every car"). kind: car (a car of the
// NPC world's traffic or the station's), commuter (a commuter's car that is parked), ambulance, tipper, bus,
// police selects a stopped patrol car. At
// <frame> (300) the player is put 9 m beside the nearest vehicle of that kind that stands (anywhere in the
// world), 70 frames later at its driver's door, and presses Use (the whole way in: car_entry.cpp); once at the
// wheel he drives <throttle> (0.7) straight on for <frames> (300) frames - an ambulance with its siren on, a
// tipper then stops and raises its body. The log says each step ("[enter]") and at the end "[enter] OK <kind>"
// or "[enter] FAIL <kind>: why". Run without VIBE_TEST_HOLD (it pins the player).
void CarSeatsSys::npc_enter_test(InputFrame& in) {
    static const char* spec = std::getenv("VIBE_TEST_ENTER");
    if (!spec || !eng.npc_ || !eng.jeep_) return;
    static std::string kind;
    static int at = 300, phase = 0, target = -1, t0 = 0, drive_n = 300;
    static float throttle = 0.7f, top = 0.0f;
    static glm::vec3 start(0.0f);
    if (kind.empty()) {
        char k[32] = {};
        std::sscanf(spec, "%31[^,],%d,%f,%d", k, &at, &throttle, &drive_n);
        kind = k[0] ? k : "car";
    }
    if (phase >= 4) return;
    const float half = game::Player::kHalfExtents.y;
    auto put = [&](glm::vec3 feet) {
        eng.player_.position = feet + glm::vec3(0.0f, half + 0.05f, 0.0f);
        eng.player_.velocity = glm::vec3(0.0f);
        eng.prev_player_position_ = eng.player_.position;
        eng.globe_moved_player_ = true;
    };
    auto fail = [&](const char* why) { log::warnf("[enter] FAIL %s: %s", kind.c_str(), why); phase = 4; };
    auto is_kind = [&](size_t i) {
        const npc::View& v = eng.npc_views_[i];
        if (v.kind != npc::Kind::Car || v.hidden) return false;
        int k = -1;
        const int sv = npc_service_of(int(i), k);
        if (kind == "bus") return (v.style & npc::kCarBus) != 0;
        if (v.style & npc::kCarBus) return false;
        if (kind == "ambulance") return sv == 1;
        if (kind == "tipper") return sv == 2;
        if (kind == "arhack") return v.pose == npc::Pose::Park;
        if (kind == "commuter") return i >= size_t(npc::kMaxAgents) && i < size_t(npc::kMaxViews) && v.pose == npc::Pose::Park;
        if (kind == "police") return i < size_t(npc::kMaxAgents) && (v.style & npc::kCarPolice) != 0;
        if (v.style & npc::kCarPolice) return false;
        return i < size_t(npc::kMaxAgents);
    };
    if (phase == 0) {
        if (int(eng.frame_number_) < at) return;
        const glm::vec3 eye = eng.player_.eye_position();
        int best = -1; float bd = 1e18f;
        for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
            if (!is_kind(i) || std::abs(eng.npc_views_[i].speed) > 0.1f) continue;
            if (npc_access(int(i)).mode != (kind == "arhack" ? car_access::Mode::Hackable : car_access::Mode::Open)) continue;
            const float d = glm::distance(eng.npc_views_[i].pos, eye);
            if (d < bd) { bd = d; best = int(i); }
        }
        if (best < 0) { if (int(eng.frame_number_) == at) log::infof("[enter] no %s that stands yet - waiting", kind.c_str()); if (int(eng.frame_number_) > at + 1800) fail("none stood anywhere"); return; }
        target = best; t0 = int(eng.frame_number_);
        const npc::View& v = eng.npc_views_[size_t(best)];
        const glm::vec3 left(-std::cos(v.yaw), 0.0f, -std::sin(v.yaw));
        glm::vec3 p = v.pos + left * 9.0f;
        p.y = eng.sys<CarGroundSys>().people_ground(p.x, p.z);
        put(p);
        eng.player_.yaw = std::atan2(-left.x, left.z);
        log::infof("[enter] %s: view %d at (%.1f, %.1f, %.1f), %.0f m away - the player is put 9 m beside it", kind.c_str(), best, v.pos.x, v.pos.y, v.pos.z, double(bd));
        phase = 1;
        return;
    }
    // VIBE_TEST_ENTER_FRAMES=<prefix>: pictures <prefix>_before.png (seen from 9 m, before the door), _in.png (at the
    // wheel) and _away.png, and the model's paint logged before and after ("[enter] paint") - the car stepped into keeps its look
    static const char* frames = std::getenv("VIBE_TEST_ENTER_FRAMES");
    auto paint_of = [&](const JeepState& J, const char* when) {
        for (size_t i = 0; i < J.n_parts(); ++i) if (J.painted[i]) { const auto& g = eng.jeep_draw_[J.draw_first + i];
            log::infof("[enter] paint %s: %s model %p tint (%.3f, %.3f, %.3f) finish %d", when, J.dir.c_str(), (const void*)&J, double(g.tint.x), double(g.tint.y), double(g.tint.z), int(g.tex_albedo)); return; }
    };
    auto shot = [&](const char* tag) { if (frames && eng.pending_screenshot_path_.empty()) eng.pending_screenshot_path_ = std::string(frames) + "_" + tag + ".png"; };
    if (phase == 1) {
        in.fwd = in.back = in.left = in.right = in.jump = false; in.move_x = in.move_y = 0.0f;
        if (int(eng.frame_number_) == t0 + 60) { shot("before"); for (const NpcCar& c : eng.npc_cars_) if (c.agent == target) paint_of(*c.car, "before"); }
        if (int(eng.frame_number_) < t0 + 70) return;
        const NpcCar* nc = nullptr;
        for (const NpcCar& c : eng.npc_cars_) if (c.agent == target && c.car->posed) { nc = &c; break; }
        if (kind == "bus") {             // (no lent model: bus_place draws its view - to its left side by the driver's seat)
            const npc::View& v = eng.npc_views_[size_t(target)];
            if (v.hidden || std::abs(v.speed) > npc::kTakeSpeed) { if (int(eng.frame_number_) > t0 + 600) fail("the bus drove off"); else { phase = 0; at = int(eng.frame_number_); } return; }
            const glm::vec3 f(std::sin(v.yaw), 0.0f, -std::cos(v.yaw)), left(-std::cos(v.yaw), 0.0f, -std::sin(v.yaw));
            glm::vec3 door = v.pos + left * 2.0f + f * 3.4f;
            door.y = eng.sys<CarGroundSys>().people_ground(door.x, door.z);
            put(door);
            eng.player_.yaw = std::atan2(-left.x, left.z);
            int riders = 0;
            for (const npc::View& p : eng.npc_views_) if (p.kind == npc::Kind::Person && !p.hidden && p.pose == npc::Pose::Sit && glm::distance(p.pos, v.pos) < 5.0f) ++riders;
            const size_t cars = eng.jeep_all_.size();
            const bool used = eng.jeep_use();
            log::infof("[enter] bus: at its driver's side, view %d at (%.1f, %.1f, %.1f), about %d riders seated: use -> %d, players' cars %zu -> %zu, getting in %d", target, v.pos.x, v.pos.y, v.pos.z,
                       riders, int(used), cars, eng.jeep_all_.size(), int(car_entry_busy()));
            if (eng.jeep_all_.size() == cars && !eng.jeep_driving()) { fail("not taken"); return; }
            phase = 2; t0 = int(eng.frame_number_);
            return;
        }
        if (!nc) { if (int(eng.frame_number_) > t0 + 400) fail("no model was lent to it (not drawn)"); return; }
        const JeepState& J = *nc->car;
        glm::vec3 door = glm::vec3(J.st.body * glm::vec4(J.exit_left, 1.0f));
        door.y = eng.sys<CarGroundSys>().people_ground(door.x, door.z);
        put(door);
        const glm::vec3 to = glm::vec3(J.st.body[3]) - door;
        eng.player_.yaw = std::atan2(to.x, -to.z);
        if (kind == "arhack") {   // VIBE_TEST_AR=hold,first,last sends the normal bound action
            eng.player_.pitch = -.4f;
            phase = 2;
            t0 = int(eng.frame_number_);
            log::infof("[enter] AR at the door of NPC %d at frame %d",target,t0);
            return;
        }
        const size_t cars = eng.jeep_all_.size();
        const bool used = eng.jeep_use();
        log::infof("[enter] %s: at the door of view %d (%s) at (%.1f, %.1f, %.1f): use -> %d, players' cars %zu -> %zu, getting in %d", kind.c_str(), target, J.dir.c_str(),
                   door.x, door.y, door.z, int(used), cars, eng.jeep_all_.size(), int(car_entry_busy()));
        if (eng.jeep_all_.size() == cars && !eng.jeep_driving()) { fail("not taken (it moved, or is not takeable)"); return; }
        phase = 2; t0 = int(eng.frame_number_);
        return;
    }
    if (phase == 2) {                            // (getting in: the sequence runs)
        if (eng.jeep_driving() && !car_entry_busy()) {
            const int took = int(eng.frame_number_) - t0;
            start = glm::vec3(eng.jeep_->st.body[3]); t0 = int(eng.frame_number_); top = 0.0f;
            if (dir_kind(eng.jeep_->dir) == npc::kAmbulance) eng.jeep_->siren = true;
            log::infof("[enter] %s: at the wheel of %s (%d frames to get in), entry variant %d, mass %.0f kg, %zu gears, %s", kind.c_str(), eng.jeep_->dir.c_str(), took,
                       eng.jeep_->entry_variant, double(eng.jeep_->tune.mass), eng.jeep_->tune.gears.size(), eng.jeep_->tune.cage ? "driven by its cage" : "rigid");
            phase = 3;
            paint_of(*eng.jeep_, "at the wheel");
        } else if (int(eng.frame_number_) > t0 + 900) fail("never got to the wheel");
        return;
    }
    // phase 3: away
    const int n = int(eng.frame_number_) - t0;
    if (n == 3) {
        shot("in");
        if (kind == "police" && eng.pending_screenshot_path_.empty())
            if (const char* path = std::getenv("VIBE_TEST_ENTER_SHOT")) eng.pending_screenshot_path_ = path;
    }
    if (n == 90) shot("away");
    const float sp = glm::length(eng.jeep_->st.velocity);
    top = std::max(top, sp);
    const bool tipper = dir_kind(eng.jeep_->dir) == npc::kTipper;
    if (n < drive_n) in.move_y = throttle;
    else { in.move_y = 0.0f; in.jump = true; if (tipper && n == drive_n + 60) eng.jeep_->tip_want = 1.0f; }
    if (n == 0 && kind == "bus") {      // (its riders: out by the door when it was taken - npc::World::take_car)
        int sat = 0, close_by = 0;
        for (const npc::View& p : eng.npc_views_) if (p.kind == npc::Kind::Person && !p.hidden && glm::distance(p.pos, start) < 12.0f) { ++close_by; if (p.pose == npc::Pose::Sit) ++sat; }
        log::infof("[enter] bus: people within 12 m of it now %d, of them seated %d", close_by, sat);
    }
    if (n % 60 == 0) log::infof("[enter] %s: driving %s, %.1f m/s, %.1f m from the start, lights %d, siren %d, body %.2f, load %.2f", kind.c_str(), eng.jeep_->dir.c_str(), double(sp),
                                double(glm::distance(glm::vec3(eng.jeep_->st.body[3]), start)), int(eng.jeep_->lights_on), int(eng.jeep_->siren), double(eng.jeep_->tip), double(eng.jeep_->load));
    if (n >= drive_n + (tipper ? 480 : 60)) {
        const float moved = glm::distance(glm::vec3(eng.jeep_->st.body[3]), start);
        if (moved > 3.0f) log::infof("[enter] OK %s: %s drove %.1f m, top speed %.1f m/s%s", kind.c_str(), eng.jeep_->dir.c_str(), double(moved), double(top), tipper ? (eng.jeep_->tip > 0.6f ? ", its body up" : ", its body did not go up") : "");
        else fail("at the wheel but it did not move");
        phase = 4;
    }
}

}  // namespace vibe
