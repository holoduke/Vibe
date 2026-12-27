// vibe_server --traffic <days> [seed=1] [near|far] [log] [lights=<junction>]: DAYS OF TRAFFIC ON THE REAL LAND, with no window and no clock to wait for
// (2026-12-27; the owner: "simulate months of traffic to see its behaviour", "we need to have this system on all places"). The world
// is the live listener's (server_main.cpp): the level, every road, home, workplace and car park, the lights, the gates and the
// service fleets. A day has the game's 24 minutes. `near`: somebody is looking at every place, so that all of it is driven
// and walked in full (npc/brain.h); `far`: nobody is anywhere. Several at a time and what they say together: tools/dev/traffic_months.sh.
//
// It looks once a second at what a player would see. For every place: cars that came to park, the most that stood there, and who
// STOOD that should not - a car with a driver in it, somebody on foot - for more than 2 minutes ("long") or 10 ("stuck").
#include "engine/vk_engine/server_world.h"
#include "engine/jobs.h"
#include "engine/world_places.h"
#include "npc/npc.h"
#include "npc/park_director.h"
#include "npc/vehicle_space.h"
#include "services.h"

#include <set>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

using namespace vibe;

namespace {
constexpr float kDay = 24.0f * 60.0f;        // s
constexpr float kLong = 120.0f, kStuck = 600.0f;
struct Spot { std::string name; glm::vec2 at; float r; };
// Where people drive to: the car parks' middles (r: what belongs to it).
std::vector<Spot> spots() {
    const auto& home = places::home();
    std::vector<Spot> out;
    const auto add = [&](const char* name, const char* id, glm::vec2 off, float r) {
        const glm::vec3 o = home.origin(id, glm::vec3(0.0f));
        if (o != glm::vec3(0.0f)) out.push_back({ name, glm::vec2(o.x, o.z) + off, r });
    };
    add("hotel", "tower", { 160.0f, 30.0f }, 190.0f);
    add("hospital", "hospital", {}, 90.0f);
    add("rocket", "launch_site", {}, 150.0f);
    add("fuel station", "service_station", {}, 90.0f);
    add("castle", "castle_car_park", {}, 60.0f);
    add("shops", "mall", {}, 200.0f);
    add("power station", "power_station", {}, 330.0f);
    add("circuit", "northbank", {}, 420.0f);
    add("airfield", "airfield", {}, 700.0f);
    add("shoreside", "shoreside", {}, 260.0f);
    add("harbour", "harbor", {}, 260.0f);
    add("party centre", "afterglow", {}, 120.0f);
    add("viewpoint", "russet_point", {}, 120.0f);
    add("recycling", "recycling", {}, 90.0f);
    add("quarry", "quarry", {}, 260.0f);
    add("works depot", "works_depot", {}, 90.0f);
    add("tow yard", "tow_yard", {}, 90.0f);
    add("police", "police_station", {}, 110.0f);
    add("dirt track", "race_track", {}, 260.0f);
    return out;
}
struct Seen { glm::vec3 at{0.0f}; float since = 0.0f; bool parked = false, told_long = false, told_stuck = false, have = false; };
struct Tally { int arrived = 0, most = 0, now = 0, long_car = 0, stuck_car = 0, long_foot = 0, stuck_foot = 0; float worst = 0.0f; };
}  // namespace

// Who stands and drives within 45 m of p, who is on foot within 9 m, and what ground is asked for or claimed there.
static void scene(const npc::World& world, glm::vec3 p, float t) {
    const npc::VehicleSpace& V = srv().space();
    std::vector<const npc::VBox*> all; V.around({ p.x, p.z }, 45.0f, all);
    std::printf("[scene] t %.1f at %.1f %.1f\n", double(t), double(p.x), double(p.z));
    for (const npc::VBox* o : all) if ((p.y == 0.0f || std::abs(o->y - p.y) < 3.0f) && (!(o->flags & (npc::kVsPerson | npc::kVsParked)) || glm::distance(o->c, glm::vec2(p.x, p.z)) < 9.0f)) {
        std::printf("    %s%s at %.1f %.1f yaw %.2f, %.1f x %.1f, %.1f m/s, held %.0f s\n", o->flags & npc::kVsParked ? "parked " : o->flags & npc::kVsSiren ? "siren " : "", npc::VehicleSpace::name(o->key).c_str(), double(o->c.x), double(o->c.y), double(o->yaw), double(o->hl * 2.0f), double(o->hw * 2.0f), double(glm::length(o->vel)),
                    double(V.blocked_for(o->key)));
        if ((npc::vs_sys(o->key) == npc::VSys::People || npc::vs_sys(o->key) == npc::VSys::Traffic) && npc::vs_index(o->key) < npc::kMaxAgents) std::printf("        %s\n", world.walk_state(int(npc::vs_index(o->key))).c_str());
    }
    for (const auto& g : V.director().grounds()) if (glm::distance(g.c, glm::vec2(p.x, p.z)) < 45.0f && !g.sweep.empty())
        std::printf("    ground of %s: %s%s, waited %.0f s, driven %.1f of %.1f m from %.1f %.1f to %.1f %.1f, in its way: %s\n", npc::VehicleSpace::name(g.key).c_str(), g.moving ? "moving" : g.given ? "given" : "asked", g.yields ? ", yields" : "", double(g.waited), double(g.driven), double(g.sweep.back().s),
                    double(g.sweep.front().box.c.x), double(g.sweep.front().box.c.y), double(g.sweep.back().box.c.x), double(g.sweep.back().box.c.y), g.by ? npc::VehicleSpace::name(g.by).c_str() : "nobody");
    for (const auto& o : V.director().claims()) if (glm::distance(o.c, glm::vec2(p.x, p.z)) < o.r + 12.0f)
        std::printf("    claim of %s: %zu pieces to %.1f %.1f%s%s\n", npc::VehicleSpace::name(o.key).c_str(), o.way.size(), double(o.way.back().c.x), double(o.way.back().c.y), o.drives ? "" : ", on foot only", o.please ? ", please" : "");
}
int run_traffic(int argc, char** argv, npc::World& world) {
    const float days = argc > 2 ? float(std::atof(argv[2])) : 1.0f;
    const int seed = argc > 3 ? std::atoi(argv[3]) : 1;
    bool near_all = true, say_all = false;
    std::vector<std::pair<glm::vec2, std::set<uint32_t>>> counters; std::vector<int> passed;      // (pass=<x>,<z>: how many cars a minute come by there)
    std::vector<glm::vec3> views;                              // (scene=<t>,<x>,<z>: who is there at that second)
    std::string watch, told;                                   // (lights=<junction>: every change of its lights, with who waits where)
    for (int i = 4; i < argc; ++i) { if (!std::strcmp(argv[i], "far")) near_all = false; if (!std::strcmp(argv[i], "log")) say_all = true; if (!std::strncmp(argv[i], "lights=", 7)) watch = argv[i] + 7;
        glm::vec3 w; if (std::sscanf(argv[i], "scene=%f,%f,%f", &w.x, &w.y, &w.z) == 3) views.push_back(w);
        glm::vec2 q; if (std::sscanf(argv[i], "pass=%f,%f", &q.x, &q.y) == 2) { counters.push_back({ q, {} }); passed.push_back(0); } }
    if (days <= 0.0f) { std::fprintf(stderr, "Usage: vibe_server --traffic <days> [seed] [near|far] [log]\n"); return 2; }
    jobs::init();
    server::Services services;
    const std::vector<Spot> S = spots();
    for (const Spot& s : S) std::printf("[place] %s %.0f %.0f\n", s.name.c_str(), double(s.at.x), double(s.at.y));
    std::vector<server::PlayerIn> eyes;
    if (near_all) for (const Spot& s : S) {
        if (s.name == "shoreside" || s.name == "harbour") continue;      // (homes: a garage lets a car go when nobody looks, and nobody looks at one for days on end)
        server::PlayerIn p; p.id = uint32_t(eyes.size() + 1);
        // (at the airfield by its mouth and car park: from its middle he would see the garage at the end of its road, day and night)
        const glm::vec2 at = s.name == "airfield" ? glm::vec2(1500.0f, -430.0f) : s.at;
        const float g = world_ground_height(at.x, at.y, 20.9f, 9);
        p.eye = p.feet = glm::vec3(at.x, g + 60.0f, at.y);
        eyes.push_back(p);
    }
    std::map<std::string, Tally> tally;
    std::unordered_map<int, Seen> seen;
    const auto place = [&](glm::vec3 p) -> std::string {
        const Spot* best = nullptr; float bd = 1e9f;
        for (const Spot& s : S) if (const float d = glm::distance(glm::vec2(p.x, p.z), s.at) / s.r; d < 1.0f && d < bd) { bd = d; best = &s; }
        return best ? best->name : "the roads";
    };
    constexpr float dt = 0.1f;
    const float hour0 = 6.0f;
    const auto t0 = std::chrono::steady_clock::now();
    const int steps = int(days * kDay / dt);
    int touches = 0, drives = 0, astray = 0, told_trips = 0, trips0 = world.commute_count().trips;
    std::vector<std::pair<uint32_t, uint32_t>> pairs;
    struct Bus { int at = -1; float since = 0.0f, longest = 0.0f; bool seen = false; };      // (the shuttle buses: which stop, since when on the way to the next)
    std::map<int, Bus> buses; std::map<int, int> bus_calls;
    for (int i = 0; i < steps; ++i) {
        const float t = float(i) * dt;
        srv().set_time_of_day(std::fmod(hour0 + t * 24.0f / kDay, 24.0f));
        srv().set_players(eyes);
        services.obstacles();
        srv().step(dt);
        const std::string said = srv().take_log() + world.commute_log();
        if (say_all && !said.empty()) std::printf("%s", said.c_str());
        else for (size_t a = 0, b; a < said.size(); a = b + 1) {      // (what the systems themselves call trouble)
            b = said.find('\n', a); if (b == std::string::npos) b = said.size();
            const std::string l = said.substr(a, b - a);
            if (l.find("[jam]") != l.npos || l.find("stuck") != l.npos || l.find("struck") != l.npos || l.find("wreck") != l.npos) std::printf("day %.2f %s\n", double(t / kDay), l.c_str());
        }
        if (!watch.empty()) for (const npc::TcJunction& J : srv_world().centre.junctions()) if (J.name == watch) {
            const std::string now = std::to_string(J.phase) + " " + std::to_string(J.stage);
            if (now == told) continue;
            told = now;
            std::printf("[lights] t %.0f phase %d stage %d (%s) box %d stood %.0f walkers %d longest %.0f;", double(t), J.phase, J.stage, J.why, J.box, double(J.box_stand), J.walkers, double(J.max_green));
            for (const npc::TcApproach& A : J.app) std::printf(" %s %d%s%s,", A.name.c_str(), A.queued, A.present ? " at it" : "", A.kc ? " held" : "");
            std::printf("\n");
        }
        if (const int day = int(t / kDay); i > 0 && (i % int(kDay / dt)) == 0) {      // (does it keep going, day after day?)
            const auto c = world.commute_count();
            std::printf("[day] %d trips %d\n", day, c.trips - trips0 - told_trips); told_trips = c.trips - trips0;
        }
        if (say_all && i % int(kDay / dt / 4) == 0) {
            const std::string c = world.commute_census();
            std::printf("[census] day %.2f %s\n", double(t / kDay), c.c_str());
        }
        for (size_t k = 0; k < counters.size(); ++k) {
            std::vector<const npc::VBox*> at; srv().space().around(counters[k].first, 1.0f, at);
            std::set<uint32_t> on;
            for (const npc::VBox* o : at) if (!(o->flags & npc::kVsPerson) && npc::vs_sys(o->key) != npc::VSys::None && npc::vs_gap(*o, npc::vs_box(0, glm::vec3(counters[k].first.x, o->y, counters[k].first.y), 0.0f, 0.3f, 0.3f)) < 0.0f) { on.insert(o->key); passed[k] += !counters[k].second.count(o->key); }
            counters[k].second = std::move(on);
        }
        if (i > 0 && i % 600 == 0 && std::any_of(passed.begin(), passed.end(), [](int n) { return n > 0; })) {
            std::printf("[pass] t %.0f:", double(t)); for (int& n : passed) { std::printf(" %d", n); n = 0; } std::printf("\n");
        }
        if (i % 10) continue;
        {
            const std::string c = world.bus_census();
            for (size_t a = 0, b; a < c.size(); a = b + 1) {
                b = c.find('\n', a); if (b == std::string::npos) b = c.size();
                int id = 0, dir = 0, cs = 0, at = 0; float s = 0.0f, v = 0.0f;
                if (std::sscanf(c.c_str() + a, "[bus] %d s %f dir %d v %f cs %d at %d", &id, &s, &dir, &v, &cs, &at) != 6) continue;
                Bus& B = buses[id];
                if (at >= 0 && at != B.at) { ++bus_calls[at]; if (say_all) std::printf("[bus] t %.0f bus %d at stop %d, %.0f s after the last\n", double(t), id, at, double(t - B.since)); }
                if (at >= 0) { B.since = t; B.seen = true; } else if (B.seen) B.longest = std::max(B.longest, t - B.since);
                B.at = at;
            }
        }
        for (const glm::vec3& w : views) if (int(w.x) == i / 10) scene(world, glm::vec3(w.y, 0.0f, w.z), t);
        for (auto& [n, q] : tally) q.now = 0;
        for (const npc::View& v : world.state()) {
            const bool car = v.kind == npc::Kind::Car;
            Seen& s = seen[int(v.id)];
            if (v.hidden || v.pos.y < -1000.0f || (!car && (v.id < npc::kMaxAgents || v.pose != npc::Pose::Walk))) { s = Seen{}; continue; }      // (one who stands is where he meant to be: at a viewpoint's rail)
            if (const auto b = buses.find(int(v.id)); car && b != buses.end() && b->second.at >= 0) { s = Seen{}; continue; }      // (a bus at its stop waits for its time)
            const bool parked = car && v.pose == npc::Pose::Park;
            if (!s.have || parked != s.parked || glm::distance(s.at, v.pos) > 1.5f) {
                const bool came = car && parked && s.have && !s.parked;
                s = Seen{ v.pos, t, parked, false, false, true };
                if (came) ++tally[place(v.pos)].arrived;
            }
            if (parked) { Tally& q = tally[place(v.pos)]; q.most = std::max(q.most, ++q.now); continue; }
            const float stood = t - s.since;
            if (stood < kLong) continue;
            Tally& q = tally[place(v.pos)];
            q.worst = std::max(q.worst, stood);
            if (!s.told_long) { s.told_long = true; ++(car ? q.long_car : q.long_foot); std::printf("[long] day %.3f %s %d at %.1f %.1f %.1f, %s\n", double(t / kDay), car ? "car" : "person", int(v.id), double(v.pos.x), double(v.pos.y), double(v.pos.z), place(v.pos).c_str()); if (say_all) scene(world, v.pos, t); }
            if (stood >= kStuck && !s.told_stuck) { s.told_stuck = true; ++(car ? q.stuck_car : q.stuck_foot); std::printf("[stuck] day %.3f %s %d at %.1f %.1f %.1f, %s\n", double(t / kDay), car ? "car" : "person", int(v.id), double(v.pos.x), double(v.pos.y), double(v.pos.z), place(v.pos).c_str()); }
        }
        if (i % 5 == 0) for (const npc::ParkDirector::Ground& g : srv().space().director().grounds()) if (g.moving && !g.sweep.empty()) {      // (does he drive where he said he would?)
            const npc::VBox* at = srv().space().get(g.key);
            if (!at) continue;
            float off = 1e9f;
            for (const auto& s : g.sweep) off = std::min(off, glm::distance(s.box.c, at->c) + 1.5f * std::abs(std::sin(s.box.yaw - at->yaw)));
            ++drives; if (off > 1.4f) { ++astray; if (say_all) std::printf("[astray] t %.1f %s at %.1f %.1f yaw %.2f: %.2f m off its ground, driven %.1f\n", double(t), npc::VehicleSpace::name(g.key).c_str(), double(at->c.x), double(at->c.y), double(at->yaw), double(off), double(g.driven)); }
        }
        if (i % 100 == 0) {
            pairs.clear(); srv().space().overlaps(&pairs, 0.05f);      // (not the bars of the lights and the zebras: people walk by them)
            for (const auto& [a, b] : pairs) if (npc::vs_sys(a) != npc::VSys::None && npc::vs_sys(b) != npc::VSys::None) {
                ++touches;
                const npc::VBox* p = srv().space().get(a); const npc::VBox* q = srv().space().get(b);
                std::printf("[touch] day %.3f %s %s at %.1f %.1f, %.2f m\n", double(t / kDay), npc::VehicleSpace::name(a).c_str(), npc::VehicleSpace::name(b).c_str(), p ? double(p->c.x) : 0.0, p ? double(p->c.y) : 0.0, p && q ? -double(npc::vs_gap(*p, *q)) : 0.0);
            }
        }
    }
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const npc::ParkDirector& D = srv().space().director();
    for (const auto& [n, q] : tally) std::printf("[tally] %s; arrived %d most %d long %d stuck %d foot-long %d foot-stuck %d worst %.0f\n", n.c_str(), q.arrived, q.most, q.long_car, q.stuck_car, q.long_foot, q.stuck_foot, double(q.worst));
    float longest = 0.0f; for (const auto& [id, B] : buses) longest = std::max(longest, B.longest);
    std::printf("[buses] %zu;", buses.size()); for (const auto& [at, n] : bus_calls) std::printf(" stop %d: %d", at, n); std::printf("; longest from stop to stop %.0f s\n", double(longest));
    const auto c = world.commute_count();
    std::printf("[total] seed %d days %.2f trips %d touches %d held-40s %d ground-given %d taken-back %d ground-wait %.0f astray %.2f%% wall %.1f s (%.0f x real time)\n", seed, double(days), c.trips - trips0, touches, c.stuck, D.n_given(), D.n_back(), double(D.worst()), 100.0 * astray / std::max(drives, 1), wall, double(days) * kDay / wall);
    jobs::shutdown();
    return 0;
}
