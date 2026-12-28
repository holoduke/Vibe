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

uint32_t seed_of(const std::string& id) { uint32_t h = 2166136261u; for (const char c : id) h = (h ^ uint8_t(c)) * 16777619u; return h | 1u; }
}  // namespace

void SectorPeopleSys::frame_of(Guest& g) const {
    const glm::dmat4 X = place_frame::to_chart(globe::current(), g.base);
    g.at = glm::vec3(X[3]);
    g.turn = float(std::atan2(X[0].z, X[0].x));
    g.serial = globe::chart_serial();
}

void SectorPeopleSys::begin(const PkgPeople& p) {
    Guest g;
    g.id = p.id; g.base = p.base; g.reach = p.reach;
    frame_of(g);
    const bool cars = p.roads && globe::current().home && !eng.npc_cars_.empty();
    g.carless = p.roads && !cars && !eng.npc_cars_.empty();
    job_ = std::async(std::launch::async, [g = std::move(g), nav = p.nav, roads = cars ? p.roads : nullptr]() mutable {
        jobs::Background bg;
        const auto t0 = std::chrono::steady_clock::now();
        const res::Blob file = nav.empty() ? res::Blob{} : res::read(nav);
        if (!nav.empty() && !file.ok) { log::warnf("[people] %s: %s", g.id.c_str(), file.error.c_str()); return std::move(g); }
        auto w = std::make_unique<npc::World>();
        w->configure_town({}, {}, npc::kMaxAgents);      // (as many as there can be here, and nothing kept on the disk)
        w->set_hikers(false);
        if (!nav.empty() && !w->add_site_text(std::string(file.text()), g.at, g.turn)) { log::warnf("[people] %s: no `node` in %s", g.id.c_str(), nav.c_str()); return std::move(g); }
        // (its road, and who drives there: engine/sector_roads.h)
        int cars = 0;
        if (roads) for (const sector_roads::Line& l : *roads) if (l.cars > 0) {
            std::vector<glm::vec3> way = sector_roads::course(l);
            const float c = std::cos(g.turn), s = std::sin(g.turn);
            for (glm::vec3& q : way) q = g.at + glm::vec3(c * q.x - s * q.z, q.y, s * q.x + c * q.z);
            w->set_road(npc::road_along(way, l.limit, !l.loop));
            cars = l.cars;
            break;
        }
        w->set_through_cars(ThroughTrafficSys::kCars);
        w->populate(seed_of(g.id), cars);
        const npc::World::Census c = w->census();
        if (c.people + c.cars > 0) g.w = std::move(w);
        log::infof("[people] %s: %d people, %d cars, made in %.1f ms on a worker", g.id.c_str(), c.people, c.cars, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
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
    const glm::vec3 was_at = g_.at; const float was_turn = g_.turn;
    frame_of(g_);
    if (!w) return;
    const bool cars_now = g_.carless && globe::current().home;      // (made without its cars, and here they can drive: made again)
    // Another chart near here is the old one moved (engine/globe.h near_chart); turned by more than a hair it is another country.
    const bool cars_gone = !globe::current().home && w->census().cars > 0;
    if (!cars_now && !cars_gone && std::abs(std::remainder(g_.turn - was_turn, 6.2831853f)) < 0.004f && w->shift(g_.at - was_at)) {
        for (npc::View& v : eng.npc_views_) if (on_) { v.pos += g_.at - was_at; v.aim += g_.at - was_at; }
        return;
    }
    if (on_) leave("another chart");
    g_ = Guest{};
}

void SectorPeopleSys::tick(float dt) {
    static const bool off = std::getenv("VIBE_NO_SECTOR_PEOPLE") != nullptr;      // VIBE_NO_SECTOR_PEOPLE=1: hosted places and villages without their people (what they cost, by difference)
    if (off || !eng.pkgs_) return;
    if (!g_.id.empty() && g_.serial != globe::chart_serial()) carry();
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
    const auto edge = [&](const Guest& g) { return glm::length(glm::vec2(me.x - g.at.x, me.z - g.at.z)) - g.reach; };
    // (round home there is the city: its people, not a neighbour's)
    const bool homes = home_world() && glm::length(globe::home_az(globe::to_planet(globe::current(), double(me.x), double(me.z)))) < kHomes;
    static thread_local std::vector<PkgPeople> near_;
    near_.clear();
    if (!homes) eng.sys<PackagesSys>().pkg_people_list(near_);
    const PkgPeople* best = nullptr; float bd = kCome; Guest probe;
    bool still = false;
    for (const PkgPeople& p : near_) {
        still = still || p.id == g_.id;
        if (p.id == failed_) continue;
        probe.base = p.base; probe.reach = p.reach; frame_of(probe);
        if (const float d = edge(probe); d < bd) { bd = d; best = &p; }
    }
    if (on_) {
        missing_ = still ? 0.0f : missing_ + 0.25f;
        if (homes) leave("home");
        else if (missing_ > 2.0f) { leave("the place left"); g_ = Guest{}; }
        else if (edge(g_) > kGo) leave("far behind");
        else if (best && best->id != g_.id && bd + 60.0f < edge(g_)) leave("another place is nearer");
        return;
    }
    if (!best || job_.valid()) return;
    if (!eng.npc_ && eng.station_pos_ != glm::vec3(0.0f) && !std::getenv("VIBE_NO_NPC")) return;      // (home's are still being made: npc_tick)
    if (g_.id == best->id && g_.w) { enter(); return; }
    begin(*best);
}

void SectorPeopleSys::stop() {
    if (job_.valid()) job_.wait();
    leave("the game ends");
}

}  // namespace vibe
