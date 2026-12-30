// THE PEOPLE OF THE PLACES FROM OUTSIDE (systems/sector_people.h). One place's at a time: the nearest with a `nav` file, from
// kCome m before its edge until kGo m behind it. Making them is the worker's (a file of a few KB, some milliseconds); the frame's
// part is a pointer changed and what is kept by a person's number put back to nobody.
//
// IN MULTIPLAYER each machine has the people of its own player's place; nothing of them goes over the network
// (net::Session::npc_quiet), and home's world is served on meanwhile (npc_world.cpp: srv_background).
#include "engine/vk_engine/systems/sector_people.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/npcs.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/vk_engine/systems/sectors.h"
#include "engine/vk_engine/systems/through_traffic.h"
#include "engine/vk_engine/server_world.h"
#include "engine/vk_engine/state/npc_dying.h"

#include "engine/cpu_prof.h"
#include "engine/globe.h"
#include "engine/jobs.h"
#include "engine/log.h"
#include "engine/net/net.h"
#include "engine/physics_world.h"
#include "engine/place_frame.h"
#include "engine/resource.h"
#include "engine/sector_logic.h"
#include "engine/sector_roads.h"
#include "server/server.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace vibe {
namespace {
constexpr float kCome = 420.0f, kGo = 560.0f;      // m from a place's edge: its people come, and go
constexpr double kHomes = 9000.0;                  // m round home: the city's own people, and nobody else's

// THE TRAINS OF A PLACE as its people are told of them (npc/train_ride.h). `frame`: the place's own metres -> the chart it stands in now.
npc::trainride::Line line_of(std::shared_ptr<const sector_logic::Program> L, std::shared_ptr<glm::mat4> frame) {
    npc::trainride::Line line;
    const sector_logic::Trains T = sector_logic::trains_of(*L);
    if (!T || int(T.starts.size()) > npc::trainride::kTrainsMost || T.each > npc::trainride::kCarsMost) return line;
    line.trains = int(T.starts.size()); line.cars = T.each;
    line.stand = [L, T](int k, double t) {
        const auto s = T.stand(k, t);
        return npc::trainride::Standing{ s.stop, s.since, s.left, s.stop < 0 ? 0 : -int(T.track->side[size_t(s.stop)]), sector_logic::Track::doors(s) };
    };
    line.car = [L, T, frame](int k, int c, double t) { return *frame * T.car(*L, k, c, t); };
    return line;
}

uint32_t seed_of(const std::string& id) { uint32_t h = 2166136261u; for (const char c : id) h = (h ^ uint8_t(c)) * 16777619u; return h | 1u; }
}  // namespace

void SectorPeopleSys::frame_of(Guest& g) const {
    for (Part& p : g.parts) {
        const glm::dmat4 X = place_frame::to_chart(globe::current(), p.of.base);
        p.at = glm::vec3(X[3]);
        p.turn = float(std::atan2(X[0].z, X[0].x));
        if (p.frame) *p.frame = glm::mat4(X);
    }
    g.serial = globe::chart_serial();
}

void SectorPeopleSys::begin(std::vector<PkgPeople> all) {
    Guest g;
    g.id = name_of(all.front());
    const bool roads = std::any_of(all.begin(), all.end(), [](const PkgPeople& p) { return bool(p.roads); });
    for (PkgPeople& p : all) g.parts.push_back({ std::move(p) });
    frame_of(g);
    const bool drive = roads && globe::current().home && !eng.npc_cars_.empty();
    g.carless = roads && !drive && !eng.npc_cars_.empty();
    job_ = std::async(std::launch::async, [g = std::move(g), drive]() mutable {
        jobs::Background bg;
        const auto t0 = std::chrono::steady_clock::now();
        auto w = std::make_unique<npc::World>();
        w->configure_town({}, {}, npc::kMaxAgents);      // (as many as there can be here, and nothing kept on the disk)
        w->set_hikers(false);
        for (const Part& p : g.parts) if (!p.of.nav.empty()) {
            const res::Blob file = res::read(p.of.nav);
            if (!file.ok) { log::warnf("[people] %s: %s", p.of.id.c_str(), file.error.c_str()); return std::move(g); }
            if (!w->add_site_text(std::string(file.text()), p.at, p.turn)) { log::warnf("[people] %s: no `node` in %s", p.of.id.c_str(), p.of.nav.c_str()); return std::move(g); }
        }
        for (Part& p : g.parts) if (p.of.logic && !g.train) {
            p.frame = std::make_shared<glm::mat4>(1.0f);      // (of the chart it was made for: at and turn say the same)
            *p.frame = glm::rotate(glm::translate(glm::mat4(1.0f), p.at), -p.turn, glm::vec3(0.0f, 1.0f, 0.0f));
            if (auto line = line_of(p.of.logic, p.frame)) { w->set_train(std::move(line)); g.train = true; }
        }
        // (the roads, and who drives there: engine/sector_roads.h. A place has one with cars. Rings go together, each a circuit of its own; a road with two ends
        //  is another kind of course - there and back - and is driven where it is the only one, or the first)
        int cars = 0; float limit = 0.0f; bool one_way = false;
        std::vector<std::vector<glm::vec3>> ways;
        for (const Part& p : g.parts) if (drive && p.of.roads) for (const sector_roads::Line& l : *p.of.roads) if (l.cars > 0) {
            if (!ways.empty() && (one_way || !l.loop)) break;
            ways.push_back(sector_roads::course(l));
            const float c = std::cos(p.turn), s = std::sin(p.turn);
            for (glm::vec3& q : ways.back()) q = p.at + glm::vec3(c * q.x - s * q.z, q.y, s * q.x + c * q.z);
            limit = std::max(limit, l.limit); one_way = !l.loop; cars += l.cars;
            break;
        }
        if (!ways.empty()) w->set_road(npc::roads_along(ways, limit, one_way));
        w->set_through_cars(ThroughTrafficSys::kCars);
        w->populate(seed_of(g.id), cars);
        const npc::World::Census c = w->census();
        if (c.people + c.cars > 0) g.w = std::move(w);
        log::infof("[people] %s%s: %d people, %d cars, made in %.1f ms on a worker", g.id.c_str(), g.parts.size() > 1 ? (" (" + std::to_string(g.parts.size()) + " quarters)").c_str() : "", c.people, c.cars, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        return std::move(g);
    });
}

void SectorPeopleSys::forget_all() {
    std::fill(std::begin(eng.npc_gone_), std::end(eng.npc_gone_), 0.0f);
    std::fill(std::begin(eng.npc_nodriver_), std::end(eng.npc_nodriver_), 0.0f);
    std::fill(std::begin(eng.npc_injury_), std::end(eng.npc_injury_), game::NpcInjury{});
    eng.npc_dying_.clear();
    for (Corpse& c : eng.corpses_) {
        if (c.fallen < 0) { c.source_agent = -1; continue; }
        // (somebody who would have got up again: he has got up)
        if (c.rag && eng.physics_) eng.physics_->remove_ragdoll(c.rag);
        c.rag = 0; c.fallen = -1; c.source_agent = -1; c.av.drawn = false;
    }
    eng.npc_views_.clear();
    eng.sys<CarStreamSys>().npc_cars_place(eng.npc_views_, 0.0f);
    for (MpAvatar& a : eng.npc_bodies_) { a.drawn = false; a.present = false; a.id = 0; }
    // (their outlines in the one space of all vehicles: whoever goes on puts his there again with his next step)
    using npc::VSys;
    for (const VSys s : { VSys::Traffic, VSys::Commute, VSys::Medic, VSys::Quarry, VSys::Walker, VSys::People, VSys::Works }) srv().space().drop_system(s);
}

void SectorPeopleSys::enter() {
    forget_all();
    home_ = std::move(eng.npc_);
    eng.npc_ = std::move(g_.w);
    on_ = true;
    if (home_) eng.npc_->take_through(*home_);      // (who drives the road between the two goes on: npc/through.h)
    eng.sys<NpcsSys>().npc_wire(*eng.npc_);
    if (eng.net_) eng.net_->npc_quiet(true);
    log::infof("[people] %s: its people are there", g_.id.c_str());
}

void SectorPeopleSys::leave(const char* why) {
    if (!on_) return;
    forget_all();
    g_.w = std::move(eng.npc_);
    eng.npc_ = std::move(home_);
    on_ = false;
    if (eng.npc_ && g_.w) eng.npc_->take_through(*g_.w);
    if (eng.net_) eng.net_->npc_quiet(false);
    log::infof("[people] %s: its people are gone (%s)", g_.id.c_str(), why);
}

void SectorPeopleSys::carry() {
    npc::World* w = on_ ? eng.npc_.get() : g_.w.get();
    if (g_.parts.empty()) { g_ = Guest{}; return; }
    const glm::vec3 was_at = g_.parts[0].at; const float was_turn = g_.parts[0].turn;
    frame_of(g_);
    const glm::vec3 now_at = g_.parts[0].at; const float now_turn = g_.parts[0].turn;
    if (!w) return;
    const bool cars_now = g_.carless && globe::current().home;      // (made without its cars, and here they can drive: made again)
    // Another chart near here is the old one moved (engine/globe.h near_chart); turned by more than a hair it is another country.
    const bool cars_gone = !globe::current().home && w->census().cars > 0;
    if (!cars_now && !cars_gone && std::abs(std::remainder(now_turn - was_turn, 6.2831853f)) < 0.004f && w->shift(now_at - was_at)) {
        for (npc::View& v : eng.npc_views_) if (on_) { v.pos += now_at - was_at; v.aim += now_at - was_at; }
        return;
    }
    if (on_) leave("another chart");
    g_ = Guest{};
}

void SectorPeopleSys::tick(float dt) {
    static const bool off = std::getenv("VIBE_NO_SECTOR_PEOPLE") != nullptr;      // VIBE_NO_SECTOR_PEOPLE=1: hosted places and villages without their people (what they cost, by difference)
    if (off || !eng.pkgs_) return;
    if (!g_.id.empty() && g_.serial != globe::chart_serial()) carry();
    if (on_ && g_.train) eng.npc_->train_clock(eng.sys<SectorsSys>().logic_time());      // (what this frame draws its trains by)
    if (job_.valid() && job_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        Guest n = job_.get();
        if (!n.w) failed_ = n.id;
        else if (!on_) { g_ = std::move(n); if (g_.serial != globe::chart_serial()) carry(); }
    }
    look_in_ -= dt;
    if (look_in_ > 0.0f) return;
    look_in_ = 0.25f;
    CPU_SCOPE("+sector-people");
    const glm::vec3 me = eng.player_.position;
    const auto edge = [&](const Guest& g) { float d = 1e9f; for (const Part& p : g.parts) d = std::min(d, glm::length(glm::vec2(me.x - p.at.x, me.z - p.at.z)) - p.of.reach); return d; };
    // (round home there is the city: its people, not a neighbour's)
    const bool homes = home_world() && glm::length(globe::home_az(globe::to_planet(globe::current(), double(me.x), double(me.z)))) < kHomes;
    static thread_local std::vector<PkgPeople> near_;
    near_.clear();
    if (!homes) eng.sys<PackagesSys>().pkg_people_list(near_);
    const PkgPeople* best = nullptr; float bd = kCome; Guest probe; probe.parts.resize(1);
    size_t still = 0;      // (how many of the places whose people these are are still there)
    for (const PkgPeople& p : near_) {
        still += name_of(p) == g_.id;
        if (name_of(p) == failed_) continue;
        probe.parts[0].of.base = p.base; probe.parts[0].of.reach = p.reach; frame_of(probe);
        if (const float d = edge(probe); d < bd) { bd = d; best = &p; }
    }
    if (on_) {
        missing_ = still ? 0.0f : missing_ + 0.25f;
        if (homes) leave("home");
        else if (missing_ > 2.0f) { leave("the place left"); g_ = Guest{}; }
        else if (edge(g_) > kGo) leave("far behind");
        else if (still > g_.parts.size()) { seen_for_ += 0.25f; if (seen_for_ > 3.0f) { leave("another quarter of it came"); g_ = Guest{}; } }
        else if (best && name_of(*best) != g_.id && bd + 60.0f < edge(g_)) leave("another place is nearer");
        return;
    }
    if (!best || job_.valid()) return;
    if (!eng.npc_ && eng.station_pos_ != glm::vec3(0.0f) && !std::getenv("VIBE_NO_NPC")) return;      // (home's are still being made: npc_tick)
    if (g_.id == name_of(*best) && g_.w) { seen_for_ = 0.0f; enter(); return; }
    // (all of the city's quarters that are there, always in one order; and only when none has come in for a second)
    std::vector<PkgPeople> all; std::string who;
    for (const PkgPeople& p : near_) if (name_of(p) == name_of(*best)) all.push_back(p);
    std::sort(all.begin(), all.end(), [](const PkgPeople& a, const PkgPeople& b) { return a.id < b.id; });
    for (const PkgPeople& p : all) who += p.id + " ";
    if (who != seen_) { seen_ = who; seen_for_ = 0.0f; }
    seen_for_ += 0.25f;
    if (best->city.empty() || seen_for_ > 1.0f) begin(std::move(all));
}

void SectorPeopleSys::stop() {
    if (job_.valid()) job_.wait();
    leave("the game ends");
}

}  // namespace vibe
