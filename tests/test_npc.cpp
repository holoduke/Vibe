// The NPC engine (src/npc): people and cars that live their own life, with no renderer.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <map>
#include <set>
#include <vector>

#include "game/vault.h"
#include "npc/npc.h"
#include "game/launch_alarm.h"
#include "server/launch_pad.h"
#include "npc/escape_plan.h"
#include "npc/gallery.h"
#include "game/resume.h"
#include "game/live_archive.h"
#include "engine/live_checkpoint.h"
#include "npc/station_fleet.h"
#include "npc/cost.h"
#include "npc/npc_impl.h"       // (dressed(): who is drawn as what - [npc][police])
#include "npc/park_director.h"
#include "npc/vehicle_space.h"
#include <functional>
#include <sstream>
#include "npc/manoeuvre.h"
#include "server/server.h"
#include "npc/car_kinds.h"
#include "engine/car_colours.h"
#include "engine/mall_park.h"
#include "engine/commute_lanes.h"

using namespace vibe;

namespace {

// A straight north-south road at x = 40 that closes far away: 2 km round, a "ring" of two
// straights 6 m apart is not needed - only that s wraps.
npc::Road ring_road() {
    npc::Road r;
    r.length = 2000.0f;
    r.at = [](float s, glm::vec3& pos, glm::vec2& dir) {
        // a circle of 2 km round whose west-most point lies at (40, 0): there it runs toward +z
        const float R = 2000.0f / 6.2831853f;
        const float a = s / R;
        pos = glm::vec3(40.0f + R - R * std::cos(a), 0.0f, R * std::sin(a));
        dir = glm::vec2(std::sin(a), std::cos(a));
        return true;
    };
    return r;
}

// A small site west of that road: a shop node chain, seats, spots, two pump stops in one lane,
// bays on an aisle, ways in and out.
const char* kSite =
    "node w_a -6 0 0\nnode w_b -6 0 10\nnode shop -12 0 10\nnode till -14 0 6\nnode fc 3 0 0\nnode pump13a 10 0 -3\nnode pump13b 10 0 2\n"
    "link w_a w_b\nlink w_b shop\nlink shop till\nlink w_a fc\nlink fc pump13a\nlink fc pump13b\n"
    "seat booth -13 0.5 12 0\nseat booth -13 0.5 13 3.1416\nseat stool -15 0.8 11 1.57\nseat picnic -8 0.5 -6 0\nseat bench -7 0.5 -8 0\nseat chair -14 0.5 14 0\n"
    "spot browse -12 0 8 0\nspot browse -11 0 8 0\nspot pay -14 0 6 1.57\nspot cashier -16 0 6 -1.57\nspot cook -18 0 12 0\nspot serve -16 0 12 0\n"
    "bay -1.25 0 -4 -1.5708\nbay -1.25 0 0 -1.5708\nbay -1.25 0 4 -1.5708\n"
    "stop pump13a 13 0 -2.4 3.1416\nstop pump13b 13 0 2.4 3.1416\n"
    "path in13 38.1 0 -16\npath in13 30 0 -6\npath in13 22 0 -8\npath in13 14 0 -8\npath in13 13 0 -2.4\n"
    "path mid13 13 0 -2.4\npath mid13 13 0 2.4\n"
    "path out13 13 0 2.4\npath out13 14 0 9\npath out13 24 0 8\npath out13 30 0 6\npath out13 38.1 0 17\n"
    "path inpark 38.1 0 -16\npath inpark 30 0 -6\npath inpark 20 0 -12\npath inpark 4 0 -12\npath inpark 3.3 0 -9\n"
    "path aisle 3.3 0 -9\npath aisle 3.3 0 9\n"
    "path outpark 3.3 0 9\npath outpark 8 0 12\npath outpark 24 0 9\npath outpark 30 0 6\npath outpark 38.1 0 17\n";

void run(npc::World& w, float seconds) {
    for (float t = 0.0f; t < seconds; t += 0.05f) w.update(0.05f);
}

}  // namespace

TEST_CASE("A standby resumes active plans and reservations beyond the observer radius","[transport][handoff]") {
    npc::World owner, standby, interrupted;
    for(auto* w:{&owner,&standby,&interrupted}) {
        REQUIRE(w->load_site_text(kSite,glm::vec3(0)));
        w->set_road(ring_road());
        w->populate(7);
    }
    run(owner,43.f);
    auto image=owner.save_handoff();
    REQUIRE(!image.empty());
    standby.show({});
    REQUIRE(standby.resume_authority(image));
    REQUIRE(standby.step_count()==owner.step_count());
    REQUIRE(standby.state().size()==owner.state().size());
    for(size_t i=0;i<owner.state().size();++i) {
        auto& a=owner.state()[i];
        auto& b=standby.state()[i];
        CHECK(a.kind==b.kind);
        CHECK(a.act==b.act);
        CHECK(a.car==b.car);
        CHECK(glm::distance(a.pos,b.pos)<.5f);
    }
    run(standby,5.f);
    CHECK(standby.sane());
    interrupted.show({});
    image.pop_back();
    REQUIRE(interrupted.resume_authority(image));
    CHECK(interrupted.step_count()!=owner.step_count());
    CHECK(interrupted.sane());
}

TEST_CASE("live world preserves moving lanes, headings and speeds", "[npc][live]") {
    npc::World w,copy;
    for (auto* p:{&w,&copy}) {
        REQUIRE(p->load_site_text(kSite,glm::vec3(0)));
        p->set_road(ring_road());
        p->populate(7);
    }
    run(w,36.f);
    auto data=w.moving();
    REQUIRE_FALSE(data.empty());
    const auto pristine=copy.moving();
    REQUIRE_FALSE(copy.restore_moving(data.substr(0,data.size()-1)));
    CHECK(copy.moving()==pristine);
    REQUIRE(copy.restore_moving(data));
    auto& a=w.state();
    auto& b=copy.state();
    REQUIRE(a.size()==b.size());
    int moving=0;
    for (size_t i=0;i<a.size();++i) if (a[i].kind==npc::Kind::Car) {
        CHECK(a[i].pos==b[i].pos);
        CHECK(a[i].yaw==b[i].yaw);
        CHECK(a[i].speed==b[i].speed);
        if (a[i].speed>1) ++moving;
    }
    REQUIRE(moving>0);
    run(copy,3);
    auto frozen=w.capture_moving();
    run(w,3);
    CHECK(w.moving()!=data);
    CHECK(frozen()==data);
}

TEST_CASE("live world rejects corrupt sections and invalid clocks", "[npc][live]") {
    live::Snapshot s,loaded;
    s.stamp=12345678;
    s.traffic=std::string("abc\0d",5);
    s.cars="deformation";
    s.bodies="joint data";
    auto file=s.encode();
    REQUIRE(loaded.decode(file));
    CHECK(loaded.cars==s.cars);
    CHECK(loaded.traffic==s.traffic);
    file.back()^=1;
    CHECK_FALSE(loaded.decode(file));
    CHECK_FALSE(loaded.decode(file.substr(0,20)));
    CHECK(live::elapsed(700,300,true,24).minutes==0);
    CHECK(live::elapsed(700,1700,false,24).minutes==0);
    CHECK(live::elapsed(700,1700,true,0).minutes==0);
    CHECK(live::elapsed(700,3600700,true,60).minutes==1440);
    CHECK(live::hours(23.5f,90)==1.f);
}

TEST_CASE("live autosaves keep their data and finish before a manual save", "[npc][live]") {
    namespace fs=std::filesystem;
    const std::string path=(fs::temp_directory_path()/("vibe-checkpoint-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count())+".live")).string();
    struct Cleanup {
        std::string file;
        ~Cleanup(){ for (auto ending:{"",".bak",".tmp",".bak.tmp"}) { std::error_code ec; fs::remove(file+ending,ec); } }
    } cleanup{path};
    using Result=live::CheckpointWriter::Result;
    live::CheckpointWriter writer;
    live::Snapshot state,read;
    state.stamp=1;
    REQUIRE(writer.write(std::move(state),path,true,[]{ return std::string(256*1024,'a'); }));
    state.traffic="new traffic";
    state.stamp=2;
    // Even a fast worker must be collected before a second writer starts.
    REQUIRE_FALSE(writer.write(std::move(state),path,true));
    CHECK(writer.finish(false)!=Result::Failed);
    REQUIRE(writer.finish(true)==Result::Ready);
    REQUIRE(writer.write(std::move(state),path,false));
    REQUIRE(read.load(path));
    CHECK(read.stamp==2);
    CHECK(read.traffic=="new traffic");
    REQUIRE(read.load(path+".bak"));
    CHECK(read.stamp==1);
    CHECK(read.traffic==std::string(256*1024,'a'));

    // A snapshot that cannot be read back must not displace either good file.
    REQUIRE(writer.write(live::Snapshot{.stamp=3,.hour=25},path,true));
    CHECK(writer.finish(true)==Result::Failed);
    CHECK_FALSE(writer.write(live::Snapshot{},path,false));
    REQUIRE(read.load(path));
    CHECK(read.stamp==2);
    REQUIRE(read.load(path+".bak"));
    CHECK(read.stamp==1);

    // A failed first write after recovery must never rotate a bad primary over the backup.
    std::ofstream(path,std::ios::trunc)<<"bad primary";
    writer.recovered=true;
    REQUIRE(writer.write(live::Snapshot{.stamp=3},path,true,[]()->std::string {
        throw std::runtime_error("invalid traffic");
    }));
    REQUIRE(writer.finish(true)==Result::Failed);
    REQUIRE(writer.recovered);
    REQUIRE(writer.write(live::Snapshot{.stamp=3},path+"/missing",true));
    REQUIRE(writer.finish(true)==Result::Failed);
    REQUIRE(writer.recovered);
    REQUIRE(writer.write(live::Snapshot{.stamp=4},path,true));
    REQUIRE(writer.finish(true)==Result::Ready);
    CHECK_FALSE(writer.recovered);
    REQUIRE(read.load(path));
    CHECK(read.stamp==4);
    REQUIRE(read.load(path+".bak"));
    CHECK(read.stamp==1);
}

TEST_CASE("npc: a world from a site and a road stays whole for half an hour", "[npc]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(7);
    REQUIRE(w.agent_count() > 20);
    REQUIRE(w.agent_count() <= npc::kMaxAgents);
    REQUIRE(w.sane());
    int max_at_site = 0, max_walking = 0, max_sitting = 0;
    for (int minute = 0; minute < 30; ++minute) {
        run(w, 60.0f);
        REQUIRE(w.sane());
        const npc::World::Census c = w.census();
        max_at_site = std::max(max_at_site, c.cars_at_site);
        max_walking = std::max(max_walking, c.walking);
        max_sitting = std::max(max_sitting, c.sitting);
        REQUIRE(c.cars_moving > 0);                    // the traffic never stands still as a whole
    }
    // cars pulled in, people walked and sat
    REQUIRE(max_at_site >= 2);
    REQUIRE(max_walking >= 1);
    REQUIRE(max_sitting >= 1);
    REQUIRE(w.step_count() > 17900);                   // (fixed steps: ten a second whatever the frame time)
    REQUIRE(w.step_count() < 18100);
}

TEST_CASE("npc: the same seed gives the same world", "[npc]") {
    npc::World a, b;
    for (npc::World* w : { &a, &b }) {
        REQUIRE(w->load_site_text(kSite, glm::vec3(100.0f, 5.0f, -30.0f)));
        w->set_road(ring_road());
        w->populate(1234);
    }
    // (stepped in different slices of time: the steps are fixed)
    for (int i = 0; i < 6000; ++i) a.update(0.02f);
    for (int i = 0; i < 1200; ++i) b.update(0.1f);
    std::vector<npc::View> va, vb;
    REQUIRE(a.step_count() > 1000);
    // bring both to the same step
    while (b.step_count() < a.step_count()) b.update(npc::kStep);
    while (a.step_count() < b.step_count()) a.update(npc::kStep);
    std::vector<uint8_t> sa, sb;
    a.serialize(sa); b.serialize(sb);
    REQUIRE(sa == sb);
}

TEST_CASE("Station visitors drive on when a bay or pump lane is occupied", "[npc][traffic][fuelstop]") {
    // Use the same drivers each time. The only change is when physical
    // vehicles occupy the two reachable bays and the far pump in kSite.
    enum Block { None, Full, Late, Pumps };
    auto trip=[](int seed,Block block) {
        npc::VehicleSpace space;
        npc::World w;
        REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
        w.set_road(ring_road());
        w.populate(seed,0);
        w.set_space(&space);
        w.set_eyes({{38,1,-10}});
        const int id=w.add_car(1820.f,1,16.f,0);
        REQUIRE(id>=0);
        bool occupied=false;
        for (int i=0;i<350;++i) {
            const auto& car=w.state()[id];
            REQUIRE_FALSE(car.hidden);
            if (!occupied && block!=None && (block!=Late || car.pos.z>-42.f)) {
                auto park=[&](int k,glm::vec3 p,float yaw) {
                    space.put(npc::vs_box(npc::vs_key(npc::VSys::Player,k),p,yaw,2.22f,1.f,0,npc::kVsParked));
                };
                park(1,{13,0,2.4f},3.1416f);
                if (block!=Pumps) {
                    park(2,{-1.25f,0,0},-1.5708f);
                    park(3,{-1.25f,0,4},-1.5708f);
                }
                occupied=true;
            }
            if (car.pos.x<32.f) return true;
            if (block==Full || block==Late) REQUIRE(car.speed>3.f);
            if (car.pos.z>35.f) {
                REQUIRE(w.sane());
                return false;
            }
            w.update(npc::kStep);
        }
        FAIL("car never reached or passed the forecourt");
        return false;
    };
    int visitors=0;
    for (int seed=1;seed<=24;++seed) {
        CAPTURE(seed);
        if (!trip(seed,None)) continue;
        ++visitors;
        CHECK_FALSE(trip(seed,Full));
        CHECK_FALSE(trip(seed,Late));
        CHECK(trip(seed,Pumps));
    }
    REQUIRE(visitors>=2);
}

TEST_CASE("The longest car of the station's visitors fits behind another at every pump", "[npc][fuelstop]") {
    // (2026-12-29: 4.8 m apart, less than a car is long: the second stood behind the first until that one left)
    std::ifstream f(VIBE_SOURCE_DIR "/levels/city/places/service_station/gasstation.nav");
    REQUIRE(f.good());
    std::map<std::string, glm::vec3> stop;
    for (std::string l; std::getline(f, l);) { std::istringstream is(l); std::string w, n; glm::vec3 p; if (is >> w >> n >> p.x >> p.y >> p.z && w == "stop") stop[n] = p; }
    float longest = 0.0f;
    for (const npc::CarKindInfo& k : npc::kCarKind) if (k.station) longest = std::max(longest, 2.0f * k.half_l);
    for (const char* lane : { "pump13", "pump20" }) {
        REQUIRE(stop.count(std::string(lane) + "a")); REQUIRE(stop.count(std::string(lane) + "b"));
        CHECK(glm::distance(stop[std::string(lane) + "a"], stop[std::string(lane) + "b"]) > longest + 0.7f);
    }
}

TEST_CASE("npc: every car that pulls in drives out again", "[npc]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(99);
    const int parked0 = w.census().cars_at_site;       // those that stand parked from the start
    int seen_more = 0; float longest = 0.0f;
    for (int i = 0; i < 60 * 90; ++i) {                // 90 minutes, a second at a time
        run(w, 1.0f);
        const npc::World::Census c = w.census();
        if (c.cars_at_site > parked0) ++seen_more;
        longest = std::max(longest, c.longest_visit);
    }
    REQUIRE(seen_more > 0);
    REQUIRE(longest > 20.0f);                          // somebody did stop for a while
    REQUIRE(longest < 600.0f);                         // and nobody for good: the longest visit (a meal) is minutes
    REQUIRE(w.sane());
}

TEST_CASE("npc: a state goes over the wire and a replica follows it", "[npc]") {
    npc::World host, peer;
    REQUIRE(host.load_site_text(kSite, glm::vec3(0.0f)));
    host.set_road(ring_road());
    host.populate(5);
    run(host, 30.0f);
    std::vector<uint8_t> msg;
    host.serialize(msg);
    REQUIRE(msg.size() <= 7 + size_t(host.agent_count()) * 31);      // (wire format 8, 31 bytes a view; since 7 the views not in the world are not sent)
    REQUIRE(peer.apply(msg.data(), msg.size()));
    REQUIRE(peer.replica());
    REQUIRE(peer.agent_count() == host.agent_count());
    // a second state a quarter of a second later: the replica blends from the first to it
    run(host, 0.25f);
    peer.update(0.25f);
    host.serialize(msg);
    REQUIRE(peer.apply(msg.data(), msg.size()));
    std::vector<npc::View> hv, pv;
    peer.update(10.0f);                                // (long past the second state: it holds there)
    host.views(hv); peer.views(pv);
    REQUIRE(hv.size() == pv.size());
    for (size_t i = 0; i < hv.size(); ++i) {
        REQUIRE(pv[i].kind == hv[i].kind);
        REQUIRE(pv[i].hidden == hv[i].hidden);
    }
    // "where it is now" is the host's alone: a replica's newest state is ahead of what it draws (2026-12-13 review - a
    // client's car met an oncoming car's outline metres before the car on its screen)
    { npc::View now; CHECK(host.view_now(0, now)); CHECK_FALSE(peer.view_now(0, now)); CHECK_FALSE(host.view_now(-1, now)); }
    // damaged messages are refused
    REQUIRE_FALSE(peer.apply(msg.data(), msg.size() - 1));
    msg[0] = 'X';
    REQUIRE_FALSE(peer.apply(msg.data(), msg.size()));
    REQUIRE_FALSE(peer.apply(nullptr, 0));
}

TEST_CASE("npc: a replica that has to take over starts its own world", "[npc]") {
    npc::World host, peer;
    for (npc::World* w : { &host, &peer }) {
        REQUIRE(w->load_site_text(kSite, glm::vec3(0.0f)));
        w->set_road(ring_road());
        w->populate(5);
    }
    run(host, 5.0f);
    std::vector<uint8_t> msg;
    host.serialize(msg);
    REQUIRE(peer.apply(msg.data(), msg.size()));
    REQUIRE(peer.replica());
    const int steps = peer.step_count();
    run(peer, 2.0f);
    REQUIRE(peer.step_count() == steps);               // (a replica does not step)
    peer.populate(5);                                  // the host left
    REQUIRE_FALSE(peer.replica());
    run(peer, 2.0f);
    REQUIRE(peer.step_count() > 15);
    REQUIRE(peer.sane());
}

TEST_CASE("npc: a car only ever drives - it is never put somewhere, and never turns on the spot", "[npc][traffic]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(99);
    bool watched = false;
    SECTION("unobserved traffic may be recovered after a long stop") {}
    SECTION("the whole route is visible to a player") {
        // The entire ring and site are within 400 m of the centre.
        watched = true;
        w.set_eyes({{358.f,1.f,0.f}});
        w.brain().set_on(false); // Keep the same full-rate simulation in both runs.
    }
    std::vector<int> absent(w.state().size(),0);
    std::vector<npc::View> last = w.state();
    float worst_step = 0.0f, worst_turn = 0.0f, worst_side = 0.0f, worst_askew = 0.0f;
    int parked_in_bay = 0;
    float worst_astray = 0.0f;
    for (int i = 0; i < 10 * 60 * 40; ++i) {           // 40 minutes, step by step
        w.update(npc::kStep);
        const std::vector<npc::View>& now = w.state();
        REQUIRE(now.size() == last.size());
        for (size_t k = 0; k < now.size(); ++k) {
            if (now[k].kind != npc::Kind::Car) continue;
            // Recovery can reuse an absent vehicle's slot for a new car.
            // A visible car must stay continuous for its entire lifetime.
            if (now[k].hidden) {
                REQUIRE_FALSE(watched);
                if (!last[k].hidden) REQUIRE(std::abs(last[k].speed)<0.35f);
                ++absent[k];
                continue;
            }
            if (last[k].hidden) {
                REQUIRE_FALSE(watched);
                REQUIRE(absent[k]*npc::kStep>=40.f);
                absent[k]=0;
                continue;
            }
            const glm::vec2 d(now[k].pos.x - last[k].pos.x, now[k].pos.z - last[k].pos.z);
            float turn = now[k].yaw - last[k].yaw;
            while (turn > 3.14159265f) turn -= 6.2831853f;
            while (turn < -3.14159265f) turn += 6.2831853f;
            // (how far it went against how fast it says it goes; how far of that was sideways)
            worst_step = std::max(worst_step, glm::length(d) - (std::abs(now[k].speed) * npc::kStep + 0.12f));
            worst_turn = std::max(worst_turn, std::abs(turn));
            const glm::vec2 right(std::cos(now[k].yaw), std::sin(now[k].yaw));
            worst_side = std::max(worst_side, std::abs(glm::dot(d, right)));
            // (it stays on the road or the site: the ring is a circle of 318 m round (358, 0), the site lies inside x -20..40)
            const float from_ring = std::abs(glm::length(glm::vec2(now[k].pos.x - (40.0f + 2000.0f / 6.2831853f), now[k].pos.z)) - 2000.0f / 6.2831853f);
            const bool on_site = now[k].pos.x > -25.0f && now[k].pos.x < 45.0f && std::abs(now[k].pos.z) < 30.0f;
            if (!on_site) worst_astray = std::max(worst_astray, from_ring);
            // (a car that has come to rest in a bay stands straight in it: the bays face -pi/2 at x = -1.25)
            if (now[k].pose == npc::Pose::Park && last[k].pose == npc::Pose::Drive && std::abs(now[k].pos.x + 1.25f) < 0.8f) {
                float askew = now[k].yaw + 1.5708f;
                while (askew > 3.14159265f) askew -= 6.2831853f;
                while (askew < -3.14159265f) askew += 6.2831853f;
                worst_askew = std::max(worst_askew, std::abs(askew));
                ++parked_in_bay;
            }
        }
        last = now;
    }
    REQUIRE(worst_step <= 0.0f);                       // no jump
    REQUIRE(worst_turn < 0.11f);                       // what its steering lock allows at the site's 4.2 m/s (v / wheelbase x tan 0.6 = 1.06 rad/s)
    REQUIRE(worst_side < 0.16f);                       // it goes where it points: the body's middle, 1.35 m ahead of the rear axle, swings 14 cm a step at full lock
    REQUIRE(worst_astray < 6.0f);                      // no car leaves the road for the country (one did: its target behind it, it drove straight on)
    REQUIRE(parked_in_bay > 0);
    REQUIRE(worst_askew < 0.21f);                      // within 12 degrees of the bay's line                       // it goes where it points (the body's middle swings a little round the rear axle)
}

TEST_CASE("npc: nobody walks through a car or through somebody else", "[npc]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(99);
    float deepest_in_car = 0.0f, nearest_pair = 1e9f;
    int walkers_seen = 0;
    std::string pair_was;
    for (int i = 0; i < 10 * 60 * 40; ++i) {           // 40 minutes, step by step
        w.update(npc::kStep);
        const std::vector<npc::View>& v = w.state();
        for (size_t a = 0; a < v.size(); ++a) {
            if (v[a].kind != npc::Kind::Person || v[a].hidden || v[a].pose != npc::Pose::Walk) continue;
            ++walkers_seen;
            for (size_t b = 0; b < v.size(); ++b) {
                if (a == b) continue;
                if (v[b].kind == npc::Kind::Person) {
                    if (v[b].hidden || v[b].pose == npc::Pose::Sit) continue;
                    if (const float d = glm::distance(glm::vec2(v[a].pos.x, v[a].pos.z), glm::vec2(v[b].pos.x, v[b].pos.z)); d < nearest_pair) {
                        nearest_pair = d;
                        pair_was = "step " + std::to_string(i) + ": " + std::to_string(a) + " walking at (" + std::to_string(v[a].pos.x) + ", " + std::to_string(v[a].pos.z) + "), " + std::to_string(b) + " pose " + std::to_string(int(v[b].pose)) + " act " +
                                   std::to_string(int(v[b].act)) + " style " + std::to_string(int(v[b].style)) + " at (" + std::to_string(v[b].pos.x) + ", " + std::to_string(v[b].pos.z) + ")";
                    }
                } else if (size_t(v[a].car) != b && v[b].pose == npc::Pose::Park) {
                    // (a car that stands; its own people excepted. Inside its outline by how much?)
                    const glm::vec2 f(std::sin(v[b].yaw), -std::cos(v[b].yaw)), r(std::cos(v[b].yaw), std::sin(v[b].yaw));
                    const glm::vec2 d(v[a].pos.x - v[b].pos.x, v[a].pos.z - v[b].pos.z);
                    const float in = std::min(1.02f - std::abs(glm::dot(d, r)), 2.35f - std::abs(glm::dot(d, f)));
                    deepest_in_car = std::max(deepest_in_car, in);
                }
            }
        }
    }
    REQUIRE(walkers_seen > 1000);
    REQUIRE(deepest_in_car <= 0.0f);                   // never inside a standing car's outline
    INFO(pair_was);
    REQUIRE(nearest_pair > 0.30f);                     // never closer than two bodies side by side
    REQUIRE(w.sane());
}

TEST_CASE("npc: nobody is shown turning round, or put higher, from one picture to the next", "[npc][smooth]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(99);
    std::vector<npc::View> was, now;
    float worst_turn = 0.0f, worst_hop = 0.0f;
    std::string who;
    std::map<std::string, int> many;
    for (int i = 0; i < 60 * 60 * 12; ++i) {           // 12 minutes, picture by picture
        w.update(1.0f / 60.0f);
        w.views(now);
        for (size_t k = 0; i > 600 && k < now.size() && k < was.size(); ++k) {
            const npc::View &a = was[k], &b = now[k];
            if (b.kind != npc::Kind::Person || a.hidden || b.hidden || (a.pose == npc::Pose::Sit) != (b.pose == npc::Pose::Sit) || glm::distance(a.pos, b.pos) > 2.0f) continue;
            const float turn = std::abs(std::remainder(b.yaw - a.yaw, 6.2831853f)) * 60.0f, hop = std::abs(b.pos.y - a.pos.y);
            if (turn > 6.0f) ++many["pose " + std::to_string(int(a.pose)) + " -> " + std::to_string(int(b.pose)) + ", act " + std::to_string(int(a.act)) + " -> " + std::to_string(int(b.act)) + ", style " + std::to_string(int(b.style))];
            if (turn > worst_turn) {
                worst_turn = turn;
                who = "picture " + std::to_string(i) + ": " + std::to_string(k) + " pose " + std::to_string(int(a.pose)) + " -> " + std::to_string(int(b.pose)) + ", act " + std::to_string(int(a.act)) + " -> " + std::to_string(int(b.act)) + ", style " + std::to_string(int(b.style)) + ", yaw " + std::to_string(a.yaw) + " -> " + std::to_string(b.yaw);
            }
            worst_hop = std::max(worst_hop, hop);
        }
        was = now;
    }
    for (const auto& [what, n] : many) who += "\n  " + what + ": " + std::to_string(n) + " x";
    INFO("the fastest turn " << worst_turn << " rad/s: " << who << "; the highest hop " << worst_hop << " m");
    CHECK(worst_turn < 6.0f);
    CHECK(worst_hop < 0.06f);
}

TEST_CASE("npc: somebody shot is gone, and later somebody new is there; the world stays whole", "[npc]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(11);
    run(w, 120.0f);
    std::vector<npc::View> v;
    w.views(v);
    int shot = 0;
    for (const npc::View& p : v)
        if (p.kind == npc::Kind::Person && !p.hidden && shot < 6) { REQUIRE(w.kill(int(p.id))); REQUIRE_FALSE(w.kill(int(p.id))); ++shot; }
    REQUIRE(shot >= 4);
    w.views(v);
    int on_foot = 0;
    for (const npc::View& p : v) if (p.kind == npc::Kind::Person && !p.hidden) ++on_foot;
    run(w, 600.0f);                                    // (their cars leave without them; new people come)
    REQUIRE(w.sane());
    w.views(v);
    int later = 0;
    for (const npc::View& p : v) if (p.kind == npc::Kind::Person && !p.hidden) ++later;
    REQUIRE(later > on_foot);
    REQUIRE(w.census().longest_visit < 420.0f);        // nobody's car waits for the dead
}

TEST_CASE("npc: a standing car with nobody in it can be taken, and the traffic gets another", "[npc]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(5);
    std::vector<npc::View> v;
    int parked = -1, moving = -1;
    // (until a car stands at the site with its people out of it)
    for (int i = 0; i < 2400 && parked < 0; ++i) {
        run(w, 0.5f);
        w.views(v);
        for (const npc::View& c : v) if (c.kind == npc::Kind::Car) { if (parked < 0 && w.can_take_car(int(c.id))) parked = int(c.id); if (c.pose == npc::Pose::Drive && moving < 0) moving = int(c.id); }
    }
    REQUIRE(parked >= 0);
    moving = -1;
    for (const npc::View& c : w.state()) if (c.kind == npc::Kind::Car && c.speed > 5.0f && moving < 0) moving = int(c.id);
    REQUIRE(moving >= 0);
    REQUIRE_FALSE(w.take_car(moving));                 // (not one that drives)
    REQUIRE(w.take_car(parked));
    REQUIRE_FALSE(w.take_car(parked));
    w.views(v);
    REQUIRE(v[size_t(parked)].hidden);
    run(w, 200.0f);
    w.views(v);
    REQUIRE_FALSE(v[size_t(parked)].hidden);           // back, as traffic
    REQUIRE(v[size_t(parked)].pose == npc::Pose::Drive);
    run(w, 900.0f);
    REQUIRE(w.sane());
}

TEST_CASE("npc: the soldiers run their path there and back, in step", "[npc]") {
    npc::World w;
    w.set_road(ring_road());
    w.set_run_path({ glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(100.0f, 0.0f, 0.0f), glm::vec3(100.0f, 0.0f, 80.0f) });
    w.populate(3);
    std::vector<npc::View> v, v0;
    w.views(v0);
    int runners = 0;
    for (const npc::View& p : v0) if (p.kind == npc::Kind::Person && p.pose == npc::Pose::Run) ++runners;
    REQUIRE(runners == 12);
    float far_off = 0.0f, step_max = 0.0f;
    std::vector<npc::View> last = v0;
    for (int i = 0; i < 2400; ++i) {                   // two minutes: more than once there and back
        w.update(0.05f);
        w.views(v);
        for (size_t k = 0; k < v.size(); ++k) {
            if (v[k].pose != npc::Pose::Run) continue;
            step_max = std::max(step_max, glm::distance(v[k].pos, last[k].pos));
            // (never off the path by more than its file's place beside it)
            const glm::vec3 p = v[k].pos;
            const float d1 = glm::distance(glm::vec2(p.x, p.z), glm::vec2(std::clamp(p.x, 0.0f, 100.0f), 0.0f)), d2 = glm::distance(glm::vec2(p.x, p.z), glm::vec2(100.0f, std::clamp(p.z, 0.0f, 80.0f)));
            far_off = std::max(far_off, std::min(d1, d2));
        }
        last = v;
    }
    REQUIRE(step_max < 0.5f);                          // 3.4 m/s: nobody jumps (the turn at an end included)
    REQUIRE(far_off < 2.0f);
    // the wire carries the pose and the style
    std::vector<uint8_t> bytes;
    w.serialize(bytes);
    npc::World r;
    REQUIRE(r.apply(bytes.data(), bytes.size()));
    REQUIRE(r.state().size() == w.state().size());
    for (size_t k = 0; k < r.state().size(); ++k) { REQUIRE(r.state()[k].pose == w.state()[k].pose); REQUIRE(r.state()[k].style == w.state()[k].style); }
}

TEST_CASE("npc: a car on the road stops for a player on its lane, and can be taken with its people in it", "[npc]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(7);
    run(w, 30.0f);
    std::vector<npc::View> v;
    w.views(v);
    // a place on the lane of the cars that carry people: where one of them is now, far from the site
    glm::vec3 P(0.0f); bool found = false;
    for (const npc::View& p : v) {
        if (p.kind != npc::Kind::Person || !p.hidden || p.car == 255) continue;
        const npc::View& c = v[p.car];
        if (c.pose == npc::Pose::Drive && c.speed > 15.0f && std::abs(c.pos.z) > 200.0f) { P = c.pos; found = true; break; }
    }
    REQUIRE(found);
    run(w, 3.0f);                                      // (that car has gone on)
    w.set_walkers({ P });
    int stopped = -1; float nearest = 1e9f;
    for (int i = 0; i < 2400 && stopped < 0; ++i) {
        w.update(0.05f);
        for (const npc::View& c : w.state()) {
            if (c.kind != npc::Kind::Car || c.hidden) continue;
            const float d = glm::distance(c.pos, P);
            nearest = std::min(nearest, d);
            if (d < 14.0f && std::abs(c.speed) < 0.05f) stopped = int(c.id);
        }
    }
    REQUIRE(stopped >= 0);                             // one came, and stands in front of the player
    REQUIRE(nearest > 3.0f);                           // ... and nobody was driven into
    run(w, 5.0f);
    REQUIRE(std::abs(w.state()[size_t(stopped)].speed) < 0.05f);      // it waits as long as he stands there
    const glm::vec3 where = w.state()[size_t(stopped)].pos;
    std::vector<int> inside;
    for (const npc::View& p : w.state()) if (p.kind == npc::Kind::Person && p.hidden && int(p.car) == stopped) inside.push_back(int(p.id));
    REQUIRE(!inside.empty());
    REQUIRE(w.can_take_car(stopped));
    REQUIRE(w.take_car(stopped));
    REQUIRE(w.state()[size_t(stopped)].hidden);
    for (int id : inside) {                            // its people stand beside where it stood
        const npc::View& p = w.state()[size_t(id)];
        REQUIRE_FALSE(p.hidden);
        REQUIRE(p.car == npc::kNoCar);
        REQUIRE(glm::distance(p.pos, where) < 3.0f);
        REQUIRE(glm::distance(p.pos, where) > 1.0f);
    }
    w.set_walkers({});
    run(w, 60.0f);                                     // out on the road there is nowhere to walk to: they are gone
    for (int id : inside) REQUIRE(w.state()[size_t(id)].hidden);
    run(w, 900.0f);
    REQUIRE(w.sane());
    REQUIRE(w.census().cars_moving > 10);              // the traffic drives on
}

TEST_CASE("npc: a driver shot in his car - it rolls to a stop, the others get out, and it is cleared away", "[npc]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(21);
    run(w, 20.0f);
    // ---- a driver of the world's own
    int driver = -1, car = -1;
    for (const npc::View& p : w.state()) {
        if (p.kind != npc::Kind::Person || !p.hidden || p.car == 255 || p.seat != 0) continue;
        const npc::View& c = w.state()[p.car];
        if (c.pose == npc::Pose::Drive && c.speed > 15.0f && std::abs(c.pos.z) > 200.0f) { driver = int(p.id); car = int(p.car); break; }
    }
    REQUIRE(driver >= 0);
    std::vector<int> others;
    for (const npc::View& p : w.state()) if (p.kind == npc::Kind::Person && p.hidden && int(p.car) == car && int(p.id) != driver) others.push_back(int(p.id));
    REQUIRE_FALSE(w.can_take_car(car));                // (it drives)
    REQUIRE_FALSE(w.take_car(car));
    REQUIRE(w.kill(driver));
    REQUIRE_FALSE(w.kill(driver));
    REQUIRE(w.state()[size_t(car)].pose == npc::Pose::Park);       // (nobody at the wheel from this moment)
    const glm::vec3 from = w.state()[size_t(car)].pos;
    float step_max = 0.0f; glm::vec3 last = from;
    for (int i = 0; i < 300; ++i) { w.update(0.05f); const glm::vec3 p = w.state()[size_t(car)].pos; step_max = std::max(step_max, glm::distance(p, last)); last = p; }
    REQUIRE(std::abs(w.state()[size_t(car)].speed) < 0.05f);       // it stands, some way on
    REQUIRE(glm::distance(w.state()[size_t(car)].pos, from) > 20.0f);
    REQUIRE(step_max < 2.5f);                                      // rolled there: not put
    for (int id : others) REQUIRE_FALSE(w.state()[size_t(id)].hidden);      // whoever sat beside him got out
    REQUIRE(w.can_take_car(car));                      // a car that stands can be taken
    // ---- the driver of a car nobody of the world sits in: by the car's number
    int ghost = -1;
    for (const npc::View& c : w.state()) {
        if (c.kind != npc::Kind::Car || c.pose != npc::Pose::Drive || c.speed < 15.0f || int(c.id) == car) continue;
        bool people = false;
        for (const npc::View& p : w.state()) if (p.kind == npc::Kind::Person && int(p.car) == int(c.id)) people = true;
        if (!people) { ghost = int(c.id); break; }
    }
    REQUIRE(ghost >= 0);
    REQUIRE(w.kill(ghost));
    REQUIRE_FALSE(w.kill(ghost));
    REQUIRE(w.state()[size_t(ghost)].pose == npc::Pose::Park);
    run(w, 15.0f);
    REQUIRE(std::abs(w.state()[size_t(ghost)].speed) < 0.05f);
    // ---- two minutes on both are cleared away, and later the traffic has them again
    run(w, 400.0f);
    REQUIRE(w.state()[size_t(car)].pose == npc::Pose::Drive);
    REQUIRE(w.state()[size_t(ghost)].pose == npc::Pose::Drive);
    REQUIRE_FALSE(w.state()[size_t(car)].hidden);
    run(w, 900.0f);
    REQUIRE(w.sane());
}

// ---------------------------------------------------------------------------------------------
// The traffic: drivers of different pace, following, overtaking, the police, what is left on the road.
namespace {

// An oval: two straights of 1500 m (x = 0 driven toward +z, x = 240 driven toward -z) joined by
// half circles of 120 m. A car driving the way s grows keeps right: on the first straight at x = -1.9.
constexpr float kOvalS = 1500.0f, kOvalR = 120.0f;
npc::Road oval_road() {
    npc::Road r;
    r.length = 2.0f * kOvalS + 2.0f * 3.14159265f * kOvalR;
    r.at = [](float s, glm::vec3& pos, glm::vec2& dir) {
        const float arc = 3.14159265f * kOvalR;
        if (s < kOvalS) { pos = glm::vec3(0.0f, 0.0f, s); dir = glm::vec2(0.0f, 1.0f); return true; }
        s -= kOvalS;
        if (s < arc) { const float a = s / kOvalR; pos = glm::vec3(kOvalR - kOvalR * std::cos(a), 0.0f, kOvalS + kOvalR * std::sin(a)); dir = glm::vec2(std::sin(a), std::cos(a)); return true; }
        s -= arc;
        if (s < kOvalS) { pos = glm::vec3(2.0f * kOvalR, 0.0f, kOvalS - s); dir = glm::vec2(0.0f, -1.0f); return true; }
        s -= kOvalS;
        const float a = s / kOvalR;
        pos = glm::vec3(kOvalR + kOvalR * std::cos(a), 0.0f, -kOvalR * std::sin(a)); dir = glm::vec2(-std::sin(a), -std::cos(a));
        return true;
    };
    return r;
}
// The nearest two cars on the road come to each other (centre to centre). Side by side in two
// lanes they are 3.8 m apart, nose to tail 4.7 m: under 2 m they are in each other.
float nearest_pair(const std::vector<npc::View>& v, std::string* what = nullptr) {
    float best = 1e9f;
    for (size_t i = 0; i < v.size(); ++i)
        for (size_t k = i + 1; k < v.size(); ++k)
            if (v[i].kind == npc::Kind::Car && v[k].kind == npc::Kind::Car && !v[i].hidden && !v[k].hidden) {
                const float d = glm::distance(v[i].pos, v[k].pos);
                if (d >= best) continue;
                best = d;
                if (what) {
                    char b[256];
                    std::snprintf(b, sizeof(b), "car %d (kind %d) at (%.1f, %.1f) yaw %.2f %.1f m/s style %d and car %d (kind %d) at (%.1f, %.1f) yaw %.2f %.1f m/s style %d", int(i), npc::car_kind(v[i].look), v[i].pos.x, v[i].pos.z, v[i].yaw, v[i].speed,
                                  int(v[i].style), int(k), npc::car_kind(v[k].look), v[k].pos.x, v[k].pos.z, v[k].yaw, v[k].speed, int(v[k].style));
                    *what = b;
                }
            }
    return best;
}
// ... keeping the worst moment of a run.
struct Nearest {
    float d = 1e9f; std::string what; int step = 0;
    void look(const std::vector<npc::View>& v, int at) { std::string s; const float n = nearest_pair(v, &s); if (n < d) { d = n; what = s; step = at; } }
};

}  // namespace

TEST_CASE("npc traffic: a faster car follows a slower one at a distance, and stops for a car left on its lane", "[npc][traffic]") {
    // (on the ring: a bend all the way round, where nobody overtakes)
    npc::World w;
    w.set_road(ring_road());
    w.populate(3, 0);
    const int slow = w.add_car(300.0f, 1, 12.0f);
    const int fast = w.add_car(100.0f, 1, 22.0f);
    REQUIRE(slow >= 0);
    REQUIRE(fast >= 0);
    float nearest = 1e9f;
    for (int i = 0; i < 10 * 90; ++i) { w.update(npc::kStep); nearest = std::min(nearest, nearest_pair(w.state())); }
    const float gap = glm::distance(w.state()[size_t(slow)].pos, w.state()[size_t(fast)].pos);
    INFO("after 90 s: " << gap << " m apart, the follower at " << w.state()[size_t(fast)].speed << " m/s; nearest ever " << nearest);
    REQUIRE(std::abs(w.state()[size_t(fast)].speed - 12.0f) < 1.0f);      // at the pace of the one in front
    REQUIRE(gap > 12.0f);                                                // 4.7 m of car, 2.5 m and over a second at 12 m/s
    REQUIRE(gap < 40.0f);
    REQUIRE(nearest > 9.0f);
    REQUIRE(w.traffic().overtakes == 0);
    // A car left standing on the lane 150 m ahead of the slow one: both stop short of it.
    const npc::View lead = w.state()[size_t(slow)];
    npc::Obstacle o; o.id = 9;
    {
        glm::vec3 p; glm::vec2 d;
        const npc::Road r = ring_road();
        const float R = 2000.0f / 6.2831853f;
        float a = std::atan2(lead.pos.z, 40.0f + R - lead.pos.x);              // where the slow car is on the ring
        if (a < 0.0f) a += 6.2831853f;
        r.at(std::fmod(a * R + 150.0f, 2000.0f), p, d);
        o.pos = p + glm::vec3(-d.y, 0.0f, d.x) * 1.9f; o.yaw = std::atan2(d.x, -d.y);
    }
    npc::Obstacle o2 = o; o2.id = 10;                 // (and one beside it in the other lane: the road is shut)
    {
        glm::vec3 p; glm::vec2 d;
        const float R = 2000.0f / 6.2831853f;
        float a = std::atan2(lead.pos.z, 40.0f + R - lead.pos.x);
        if (a < 0.0f) a += 6.2831853f;
        ring_road().at(std::fmod(a * R + 150.0f, 2000.0f), p, d);
        o2.pos = p - glm::vec3(-d.y, 0.0f, d.x) * 1.9f;
    }
    float nearest_o = 1e9f;
    for (int i = 0; i < 10 * 60; ++i) {
        w.set_obstacles({ o, o2 });
        w.update(npc::kStep);
        for (int c : { slow, fast }) nearest_o = std::min(nearest_o, glm::distance(w.state()[size_t(c)].pos, o.pos));
    }
    INFO("nearest to the car left on the lane: " << nearest_o << " m; speeds " << w.state()[size_t(slow)].speed << ", " << w.state()[size_t(fast)].speed);
    REQUIRE(nearest_o > 4.7f + 3.0f);                 // not into it
    REQUIRE(nearest_o < 30.0f);                       // and it did come up to it
    REQUIRE(std::abs(w.state()[size_t(slow)].speed) < 0.3f);
    REQUIRE(std::abs(w.state()[size_t(fast)].speed) < 0.3f);
    REQUIRE(w.sane());
}

TEST_CASE("Traffic gives a stationary player a smooth arc with room for both bumpers", "[traffic][walkerpass]") {
    for (int dir : {1, -1}) {
        npc::VehicleSpace space;
        npc::World w;
        w.set_road(oval_road());
        w.populate(3, 0);
        w.set_space(&space);
        const int id = w.add_car(400.f - dir * 130.f, dir, dir > 0 ? 20.f : 13.f);
        REQUIRE(id >= 0);
        const glm::vec3 p(-1.9f * dir, 0.f, 400.f);
        const auto walker = npc::vs_box(npc::vs_key(npc::VSys::Walker, 0), p, 0.f, .35f, .35f, 0.f, npc::kVsPerson);
        space.put(walker);
        w.set_walkers({p});
        w.set_eyes({p});
        float min_gap = 100.f, peak_yaw_rate = 0.f, peak_side = 0.f, start = 0.f, end = 0.f;
        float last_yaw = w.state()[id].yaw, last_x = p.x;
        for (int tick = 0; tick < 350; ++tick) {
            w.update(npc::kStep);
            const auto& car = w.state()[id];
            const auto& kind = npc::kCarKind[npc::car_kind(car.look)];
            const auto box = npc::vs_box(1, car.pos, car.yaw, kind.half_l, kind.half_w);
            // vs_gap uses a bounding circle for disjoint cars. Measure from
            // the actual rotated body to the player's radius throughout.
            const auto delta = walker.c - box.c;
            const float dx = std::max(0.f, std::abs(glm::dot(delta, box.right())) - box.hw);
            const float dz = std::max(0.f, std::abs(glm::dot(delta, box.fwd())) - box.hl);
            min_gap = std::min(min_gap, std::hypot(dx, dz) - walker.hw);
            const float yaw_rate = std::abs(std::remainder(car.yaw - last_yaw, 6.2831853f)) / npc::kStep;
            peak_yaw_rate = std::max(peak_yaw_rate, yaw_rate);
            peak_side = std::max(peak_side, std::abs(car.pos.x - last_x) / npc::kStep);
            last_yaw = car.yaw;
            last_x = car.pos.x;
            end = (car.pos.z - p.z) * dir;
            if (start == 0.f && std::abs(car.pos.x - p.x) > .1f) start = -end;
            if (end > 42.f) break;
        }
        std::printf("[walkerpass] direction %d starts %.1f m out, gap %.2f m, peak turn %.3f rad/s, sideways %.2f m/s\n",
                    dir, start, min_gap, peak_yaw_rate, peak_side);
        CAPTURE(dir, start, end, min_gap, peak_yaw_rate, peak_side, last_x);
        REQUIRE(end > 42.f);
        CHECK(start > 18.f);
        CHECK(min_gap > .8f);
        CHECK(peak_yaw_rate < .36f);
        CHECK(peak_side < 1.9f);
        CHECK(std::abs(last_x - p.x) < .15f);
    }
}

TEST_CASE("Traffic yields to a crossing player and waits for passing room", "[traffic][walkerpass]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    w.set_space(&space);
    const int id = w.add_car(250.f, 1, 16.f);
    REQUIRE(id >= 0);
    const glm::vec3 p(-1.9f, 0.f, 400.f);
    const auto block = npc::vs_key(npc::VSys::Player, 1);
    space.put(npc::vs_box(block, {1.9f, 0.f, 400.f}, 0.f, 2.4f, 1.f));
    w.set_eyes({p});
    for (int i = 0; i < 160; ++i) {
        const auto at = p + glm::vec3(std::clamp(7.f - i * .1f, 0.f, 5.f), 0.f, 0.f);
        w.set_walkers({at});
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Walker, 0), at, 0.f, .35f, .35f, 0.f, npc::kVsPerson));
        w.update(npc::kStep);
        CHECK(std::abs(w.state()[id].pos.x - p.x) < .1f);
    }
    CHECK(w.state()[id].speed < .1f);
    CHECK(w.state()[id].pos.z < p.z - 10.f);
    space.drop(block);
    run(w, 25.f);
    CHECK(w.state()[id].pos.z > p.z + 20.f);
}

TEST_CASE("A last-second crossing makes a driver brake without swinging across the road", "[traffic][walkerpass]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    w.set_space(&space);
    const int id = w.add_car(370.f, 1, 10.f);
    REQUIRE(id >= 0);
    const auto key = npc::vs_key(npc::VSys::Walker, 0);
    const glm::vec3 p(-1.9f, 0.f, 400.f);
    w.set_eyes({p});
    for (int i = 0; i < 80; ++i) {
        const auto at = p + glm::vec3(std::max(0.f, 2.8f - i * .12f), 0.f, 0.f);
        w.set_walkers({at});
        space.put(npc::vs_box(key, at, 0.f, .35f, .35f, 0.f, npc::kVsPerson));
        w.update(npc::kStep);
        REQUIRE(std::abs(w.state()[id].pos.x - p.x) < .1f);
    }
    CHECK(w.state()[id].speed < .1f);
    CHECK(w.state()[id].pos.z < p.z - 3.f);
    w.set_walkers({});
    space.drop(key);
    run(w, 8.f);
    CHECK(w.state()[id].pos.z > p.z + 15.f);
}

TEST_CASE("A pass waits for an approaching car and holds its line if the player steps away", "[traffic][walkerpass]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    w.set_space(&space);
    const int id = w.add_car(270.f, 1, 16.f);
    const int other = w.add_car(535.f, -1, 14.f);
    REQUIRE(id >= 0);
    REQUIRE(other >= 0);
    const glm::vec3 p(-1.9f, 0.f, 400.f);
    w.set_eyes({p});
    const auto key = npc::vs_key(npc::VSys::Walker, 0);
    bool moved = false;
    float yaw = w.state()[id].yaw, peak = 0.f;
    for (int i = 0; i < 400; ++i) {
        const auto at = p - glm::vec3(moved ? 3.f : 0.f, 0.f, 0.f);
        w.set_walkers({at});
        space.put(npc::vs_box(key, at, 0.f, .35f, .35f, 0.f, npc::kVsPerson));
        w.update(npc::kStep);
        const auto& car = w.state()[id];
        const auto& oncoming = w.state()[other];
        peak = std::max(peak, std::abs(std::remainder(car.yaw - yaw, 6.2831853f)) / npc::kStep);
        yaw = car.yaw;
        if (oncoming.pos.z > car.pos.z - 5.f) REQUIRE(std::abs(car.pos.x - p.x) < .15f);
        if (car.pos.z >= p.z - 6.f && car.pos.z <= p.z + 2.5f) {
            moved = true;
            REQUIRE(car.pos.x - p.x > 2.f);
        }
        if (car.pos.z > p.z + 45.f) break;
    }
    CHECK(moved);
    CHECK(peak < .45f);
    CHECK(w.state()[id].pos.z > p.z + 40.f);
    CHECK(std::abs(w.state()[id].pos.x - p.x) < .15f);
}

TEST_CASE("npc traffic: a car left on a straight road is gone round when nothing comes", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int c = w.add_car(100.0f, 1, 20.0f);
    npc::Obstacle o; o.id = 4; o.pos = glm::vec3(-1.9f, 0.0f, 400.0f); o.yaw = 3.14159265f;      // on the lane, 300 m ahead
    float nearest = 1e9f, slowest = 1e9f;
    for (int i = 0; i < 10 * 60; ++i) {
        w.set_obstacles({ o });
        w.update(npc::kStep);
        nearest = std::min(nearest, glm::distance(w.state()[size_t(c)].pos, o.pos));
        slowest = std::min(slowest, std::abs(w.state()[size_t(c)].speed));
    }
    const npc::View v = w.state()[size_t(c)];
    INFO("nearest to it " << nearest << " m, slowest " << slowest << " m/s, after a minute at z " << v.pos.z << ", x " << v.pos.x << ", " << v.speed << " m/s");
    REQUIRE(nearest > 2.25f);                         // beside it, clear: two car widths are 2.04 m centre to centre
    REQUIRE(v.pos.z > 500.0f);                        // past it
    REQUIRE(std::abs(-v.pos.x - 1.9f) < 0.5f);        // and back in its lane
    REQUIRE(w.traffic().overtakes == 1);
}

TEST_CASE("npc traffic: nobody overtakes a queue that creeps up", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    w.add_car(200.0f, 1, 3.0f);
    const int fast = w.add_car(120.0f, 1, 24.0f);
    float nearest = 1e9f;
    for (int i = 0; i < 10 * 60; ++i) {
        w.update(npc::kStep);
        nearest = std::min(nearest, nearest_pair(w.state()));
        CHECK_FALSE((w.state()[size_t(fast)].style & npc::kCarOvertaking) != 0);
    }
    CHECK(w.traffic().overtakes == 0);
    CHECK(nearest > 4.5f);
}

// (2026-12-29: two cars rolled up to a slow queue; who overtook them found no gap left to pull in and stood in the other lane, nose to nose with what came)
TEST_CASE("npc traffic: who overtakes a car that rolls up to a slower one has room to pull in between them", "[npc][traffic]") {
    int overtakes = 0;
    for (float gap = 40.0f; gap <= 160.0f; gap += 10.0f) {
        npc::World w;
        w.set_road(oval_road());
        w.populate(3, 0);
        const int mid = w.add_car(180.0f, 1, 7.0f), slow = w.add_car(180.0f + gap, 1, 4.3f), fast = w.add_car(150.0f, 1, 12.0f);
        bool out = false, for_one = false, between = true;
        for (int i = 0; i < 10 * 60; ++i) {
            w.update(npc::kStep);
            const auto& v = w.state();
            const float f = v[size_t(fast)].pos.z, m = v[size_t(mid)].pos.z, sl = v[size_t(slow)].pos.z;
            if (f > 650.0f) break;                          // (the straight ends)
            const bool now = (v[size_t(fast)].style & npc::kCarOvertaking) != 0;
            if (now && !out) { for_one = f < m && sl - m > 30.0f; overtakes += for_one; }      // (out for the one: there was room between the two)
            if (!now && out && for_one) between = between && f < sl;                            // (... and there he came back)
            out = now;
        }
        INFO("first gap " << gap << " m");
        CHECK(between);
    }
    CHECK(overtakes > 0);
}

TEST_CASE("npc traffic: a car held up overtakes - after what comes the other way has passed", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int slow = w.add_car(200.0f, 1, 10.0f);
    const int fast = w.add_car(120.0f, 1, 24.0f);
    const int other = w.add_car(620.0f, -1, 21.0f);             // 400 m ahead of the slow one, coming: they meet in 13 s
    float nearest = 1e9f, out_at = -1.0f, met_at = -1.0f, back_at = -1.0f, most_left = 1e9f, lane_after = 1e9f, speed_after = 0.0f, ahead_after = 0.0f;
    for (int i = 0; i < 10 * 80; ++i) {
        w.update(npc::kStep);
        const std::vector<npc::View>& v = w.state();
        nearest = std::min(nearest, nearest_pair(v));
        const float t = float(i) * npc::kStep;
        const npc::View& f = v[size_t(fast)];
        if (met_at < 0.0f && v[size_t(other)].pos.z < f.pos.z) met_at = t;                   // (the first straight runs along +z)
        if (out_at < 0.0f && (f.style & npc::kCarOvertaking)) out_at = t;
        if (out_at >= 0.0f && back_at < 0.0f && !(f.style & npc::kCarOvertaking)) back_at = t;
        if (out_at >= 0.0f && back_at < 0.0f) most_left = std::min(most_left, -f.pos.x);      // (right of the centre line: -x)
        if (back_at >= 0.0f && t < back_at + 6.0f) { lane_after = -f.pos.x; speed_after = f.speed; ahead_after = f.pos.z - v[size_t(slow)].pos.z; }      // (six seconds on: still on the straight)
    }
    const std::vector<npc::View>& v = w.state();
    INFO("pulled out at " << out_at << " s, the oncoming car passed at " << met_at << " s, back in lane at " << back_at << " s; furthest left " << most_left
         << " m right of the centre; nearest two cars ever " << nearest << " m; overtakes " << w.traffic().overtakes << ", given up " << w.traffic().given_up);
    REQUIRE(met_at > 0.0f);
    REQUIRE(out_at > met_at - 1.0f);                  // not out in front of the car that came
    REQUIRE(back_at > out_at);
    REQUIRE(most_left < -1.2f);                       // it did drive in the other lane
    REQUIRE(nearest > 3.0f);                          // and nobody touched anybody
    (void)v;
    REQUIRE(ahead_after > 8.0f);                      // past it
    REQUIRE(std::abs(lane_after - 1.9f) < 0.5f);      // and back in its own lane
    REQUIRE(speed_after > 20.0f);
    REQUIRE(w.traffic().overtakes == 1);
    REQUIRE(w.sane());
}

TEST_CASE("npc traffic: somebody comes while a car is out passing - it gets back in, and nobody is hit", "[npc][traffic]") {
    for (float ahead : { 120.0f, 200.0f, 300.0f }) {
        npc::World w;
        w.set_road(oval_road());
        w.populate(3, 0);
        const int slow = w.add_car(200.0f, 1, 10.0f);
        const int fast = w.add_car(150.0f, 1, 24.0f);
        (void)slow;
        float nearest = 1e9f;
        bool added = false;
        for (int i = 0; i < 10 * 60; ++i) {
            w.update(npc::kStep);
            const std::vector<npc::View>& v = w.state();
            // (the moment it is fully out: a car appears in that lane, coming)
            if (!added && (v[size_t(fast)].style & npc::kCarOvertaking) && -v[size_t(fast)].pos.x < -1.0f) {
                added = true;
                REQUIRE(w.add_car(v[size_t(fast)].pos.z + ahead, -1, 21.0f) >= 0);
            }
            nearest = std::min(nearest, nearest_pair(w.state()));
        }
        INFO("a car appearing " << ahead << " m ahead: nearest two cars ever " << nearest << " m; overtakes " << w.traffic().overtakes << ", given up " << w.traffic().given_up);
        REQUIRE(added);
        REQUIRE(nearest > 2.6f);
        REQUIRE(w.sane());
    }
}

TEST_CASE("npc traffic: slow drivers, speeders and the police share the road for half an hour without touching", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    const npc::World::Traffic t0 = w.traffic();
    REQUIRE(t0.speeders >= 1);
    REQUIRE(t0.police == 2);
    float nearest = 1e9f, fastest = 0.0f;
    int siren_steps = 0;
    Nearest nn;
    for (int i = 0; i < 10 * 60 * 30; ++i) {
        w.update(npc::kStep);
        nn.look(w.state(), i); nearest = nn.d;
        const npc::World::Traffic t = w.traffic();
        fastest = std::max(fastest, t.fastest);
        siren_steps += t.sirens;
    }
    const npc::World::Traffic t = w.traffic();
    INFO("overtakes " << t.overtakes << " (given up " << t.given_up << "), fastest " << fastest << " m/s, siren-seconds " << siren_steps / 10 << ", nearest two cars ever " << nearest << " m: at step " << nn.step << " " << nn.what);
    REQUIRE(t.overtakes > 10);
    REQUIRE(fastest > 34.0f);                         // the speeder got to drive (the rest want 13 .. 28 m/s)
    REQUIRE(siren_steps > 0);
    REQUIRE(nearest > 2.6f);
    REQUIRE(w.sane());
}

TEST_CASE("npc traffic: many kinds of car, and the van and the truck are slow whoever drives them", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    int count[npc::kCarKinds] = {};
    float fastest[npc::kCarKinds] = {};
    std::vector<int> same(256, 0); std::vector<uint8_t> was(256, 255);
    for (int i = 0; i < 10 * 60 * 5; ++i) {
        w.update(npc::kStep);
        for (size_t a = 0; a < w.state().size() && a < 256; ++a) {
            const npc::View& v = w.state()[a];
            if (v.kind != npc::Kind::Car || v.hidden) continue;
            // (an agent that has just become another car - respawned - is not judged for a moment)
            same[a] = v.look == was[a] ? same[a] + 1 : 0; was[a] = v.look;
            const int k = npc::car_kind(v.look);
            if (i == 0) ++count[k];
            if (same[a] > 20) fastest[k] = std::max(fastest[k], std::abs(v.speed));
        }
    }
    int kinds = 0;
    for (int k = 0; k < npc::kCarKinds; ++k) kinds += count[k] > 0 ? 1 : 0;
    INFO("kinds on the road " << kinds << "; van " << count[npc::kVan] << " at most " << fastest[npc::kVan] << " m/s, truck " << count[npc::kTruck] << " at most " << fastest[npc::kTruck] << " m/s");
    REQUIRE(kinds >= 6);
    if (count[npc::kTruck]) REQUIRE(fastest[npc::kTruck] < 20.5f);      // (16 m/s wanted, 18.6 passing; the others up to 22.7, 28 the fast ones)
    if (count[npc::kVan]) REQUIRE(fastest[npc::kVan] < 22.5f);          // (18.5 wanted, 21.3 passing)
    REQUIRE(w.sane());
}

TEST_CASE("npc traffic: the others make way for a siren, and the police car gets through", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int a = w.add_car(260.0f, 1, 16.0f), b = w.add_car(300.0f, 1, 16.0f);
    const int police = w.add_car(100.0f, 1, 20.0f, npc::kCarPolice | npc::kCarSiren);
    float nearest = 1e9f, most_right = 0.0f;
    Nearest nn;
    for (int i = 0; i < 10 * 45; ++i) {
        w.update(npc::kStep);
        nn.look(w.state(), i); nearest = nn.d;
        most_right = std::max(most_right, -w.state()[size_t(a)].pos.x);
    }
    const std::vector<npc::View>& v = w.state();
    INFO("the car behind which the siren came went " << most_right << " m right of the centre; police at z " << v[size_t(police)].pos.z << ", the others at " << v[size_t(a)].pos.z << ", " << v[size_t(b)].pos.z << "; nearest " << nearest << " at step " << nn.step << ": " << nn.what);
    REQUIRE((v[size_t(police)].style & npc::kCarSiren) != 0);
    REQUIRE(most_right > 2.6f);                       // to the edge of the road
    REQUIRE(v[size_t(police)].pos.z > v[size_t(b)].pos.z + 10.0f);
    REQUIRE(nearest > 2.3f);                          // (down the middle past a car at the edge: about 3 m centre to centre)
}

TEST_CASE("A distant military reserve starts on a clear approach lane in the first dispatch frame", "[npc][police][wanted]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    run(w,1.f);
    std::vector<npc::World::PoliceUnit> units;
    w.police_units(units);
    REQUIRE(!units.empty());
    const auto car=units.front();
    const glm::vec3 report(0,0,car.pos.z<kOvalS*.5f ? kOvalS : 0.f);
    REQUIRE(glm::distance(car.pos,report)>570.f);
    REQUIRE(w.equip_police(car.id,npc::Response::Armour,&report));
    const auto& view=w.state()[size_t(car.id)];
    CHECK(view.look==npc::kArmourLook);
    CHECK(glm::distance(view.pos,report)<510.f);
    for (const auto& other : w.state())
        if (other.kind==npc::Kind::Car && other.id!=car.id && !other.hidden)
            CHECK(glm::distance(view.pos,other.pos)>10.f);
}

TEST_CASE("Military reserve cars deliver a soldier, then return to patrol when released", "[npc][police][wanted]") {
    for (auto type : {npc::Response::MilitaryPolice,npc::Response::Armour}) {
        npc::World w;
        w.set_road(oval_road());
        w.populate(11);
        std::vector<npc::World::PoliceUnit> units;
        w.police_units(units);
        REQUIRE(!units.empty());
        const auto car=units.front();
        int crew=-1;
        for (int i=0;i<int(w.state().size());++i) if (w.officer_car(i)==car.id) crew=i;
        REQUIRE(crew>=0);
        REQUIRE(w.equip_police(car.id,type));
        w.police_units(units);
        for (const auto& u : units) CHECK(u.id!=car.id);
        REQUIRE(w.police_send(car.id,car.pos,90.f,12.f));
        REQUIRE(w.police_stop(car.id));
        CHECK_FALSE(w.equip_police(car.id,npc::Response::Patrol));
        run(w,5.f);
        const auto& v=w.state()[size_t(crew)];
        CHECK(npc::response_of(w.state()[size_t(car.id)].look)==type);
        CHECK_FALSE(v.hidden);
        CHECK(npc::role_of(v).armed);
        w.police_release(car.id);
        bool back=false;
        for (int i=0;i<60 && !back;++i) {
            run(w,1.f);
            back=w.equip_police(car.id,npc::Response::Patrol);
        }
        REQUIRE(back);
        run(w,.2f);
        CHECK(npc::is_police(w.state()[size_t(crew)].look));
        CHECK(npc::response_of(w.state()[size_t(car.id)].look)==npc::Response::Patrol);
    }
}

// (2026-12-05 review: respawn() reset the police car whole - its officer's number too - so a police car that was taken
//  came back without one: at its next scene nobody got out of it and it drove off while its officer still walked)
TEST_CASE("npc traffic: a police car taken and come back still has its officer at the next scene", "[npc][traffic][police]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    std::vector<npc::World::PoliceUnit> u;
    w.police_units(u);
    REQUIRE(!u.empty());
    const int car = u[0].id;
    // a place on the road about 250 m from the car (police_send turns it round when the place is behind it)
    const auto place_near = [&]() {
        const glm::vec3 at = w.state()[size_t(car)].pos;
        glm::vec3 best(0.0f), p; glm::vec2 d; float err = 1e9f;
        for (float s = 0.0f; s < oval_road().length; s += 5.0f)
            if (oval_road().at(s, p, d)) { const float e = std::abs(glm::distance(p, at) - 250.0f); if (e < err) { err = e; best = p; } }
        return best;
    };
    const auto unit_state = [&]() { w.police_units(u); for (const auto& x : u) if (x.id == car) return int(x.state); return -1; };
    const auto to_scene = [&]() {
        bool sent = false;
        for (float t = 0.0f; t < 60.0f && !sent; t += 1.0f) { sent = w.police_send(car, place_near(), 30.0f, 20.0f); if (!sent) run(w, 1.0f); }
        REQUIRE(sent);
        bool on = false;
        for (float t = 0.0f; t < 200.0f && !on; t += npc::kStep) { w.update(npc::kStep); on = unit_state() == 2; }
        REQUIRE(on);
        run(w, 6.0f);                                                  // (the officer is out)
    };
    to_scene();
    REQUIRE(w.state()[size_t(car)].pose == npc::Pose::Park);          // nobody at the wheel: he is out
    REQUIRE(w.can_take_car(car));
    bool back = false;
    for (float t = 0.0f; t < 120.0f && !back; t += 1.0f) { run(w, 1.0f); back = unit_state() == 0; }
    REQUIRE(back);
    REQUIRE(w.state()[size_t(car)].pose == npc::Pose::Drive);         // ... and drove on with him in it
}

// THE DRIVER IS THE OFFICER (2026-12-13, npc/officer_scene.h; the owner: "suddenly new police driver is appearing out of
// nowhere"). A police car has one person. While he is out the wheel is empty; the car drives again only after HE walked
// back and got in (Act::CarEnter); shot, nobody takes his place in the car that stands there.
namespace {
int police_officer_out(npc::World& w, int car) {      // (the view number of that car's officer when he is out of it, else -1)
    const auto& v = w.state();
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].kind == npc::Kind::Person && !v[i].hidden && npc::is_police(v[i].look) && w.officer_car(int(i)) == car) return int(i);
    return -1;
}
int police_at_scene(npc::World& w) {                  // (a unit sent to a place 250 m off, at its scene, its officer out)
    std::vector<npc::World::PoliceUnit> u;
    w.police_units(u);
    REQUIRE(!u.empty());
    const int car = u[0].id;
    const glm::vec3 at = w.state()[size_t(car)].pos;
    glm::vec3 best(0.0f), p; glm::vec2 d; float err = 1e9f;
    for (float s = 0.0f; s < oval_road().length; s += 5.0f)
        if (oval_road().at(s, p, d)) { const float e = std::abs(glm::distance(p, at) - 250.0f); if (e < err) { err = e; best = p; } }
    bool sent = false;
    for (float t = 0.0f; t < 60.0f && !sent; t += 1.0f) { sent = w.police_send(car, best, 30.0f, 20.0f); if (!sent) run(w, 1.0f); }
    REQUIRE(sent);
    bool on = false;
    for (float t = 0.0f; t < 200.0f && !on; t += npc::kStep) { w.update(npc::kStep); w.police_units(u); for (const auto& x : u) if (x.id == car) on = x.state == 2; }
    REQUIRE(on);
    run(w, 8.0f);
    return car;
}
}

TEST_CASE("npc police: the car stands empty while its officer is out and drives only after he got back in", "[npc][police]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    const int car = police_at_scene(w);
    const int cop = police_officer_out(w, car);
    REQUIRE(cop >= 0);
    REQUIRE(w.state()[size_t(car)].pose == npc::Pose::Park);
    // his pistol: out on the host's word, back in the holster, never in the car
    REQUIRE(w.officer_gun(cop, true));
    w.update(npc::kStep);
    CHECK(npc::Item(w.state()[size_t(cop)].item & 15) == npc::Item::Pistol);
    REQUIRE(w.officer_gun(cop, false));
    w.update(npc::kStep);
    CHECK((w.state()[size_t(cop)].item & 15) == 0);
    // the call is over: he walks back, opens the door, gets in - and only then the car has a driver
    w.police_release(car);
    bool entered = false, drove = false;
    for (float t = 0.0f; t < 120.0f && !drove; t += npc::kStep) {
        w.update(npc::kStep);
        const npc::View& c = w.state()[size_t(car)];
        const npc::View& o = w.state()[size_t(cop)];
        if (o.act == npc::Act::CarEnter) entered = true;
        if (c.pose == npc::Pose::Drive) {
            drove = true;
            CHECK(entered);                                       // (he got in through the door first)
            CHECK(o.hidden);                                      // (... and is in it: nobody stands outside while it drives)
        } else CHECK(std::abs(c.speed) < 0.6f);                   // (empty: it stands - at most the creep to the shoulder)
    }
    CHECK(drove);
    CHECK_FALSE(w.officer_gun(cop, true));                        // (in the car: no pistol in anybody's hands)
}

TEST_CASE("A patrol recovers a stalled door animation after five minutes of recall", "[npc][police][recall]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    const int car = police_at_scene(w);
    const int cop = police_officer_out(w, car);
    REQUIRE(cop >= 0);
    w.police_release(car);
    // Freeze the officer in the doorway. A second recall must not restart the car's timer.
    constexpr int ticks = int(300.f / npc::kStep);
    int step = 0;
    while (step < 600 && w.state()[cop].act != npc::Act::CarEnter) {
        w.update(npc::kStep);
        ++step;
    }
    REQUIRE(w.state()[cop].act == npc::Act::CarEnter);
    REQUIRE(w.hold(cop, true, w.state()[car].pos));
    for (; step < ticks - 1; ++step) {
        if (step == ticks / 2) w.police_release(car);
        w.update(npc::kStep);
    }
    REQUIRE_FALSE(w.state()[cop].hidden);
    REQUIRE(w.state()[car].pose == npc::Pose::Park);
    const auto at = w.state()[car].pos;
    w.update(npc::kStep);
    CHECK(w.state()[cop].hidden);
    CHECK(w.state()[cop].act == npc::Act::None);
    CHECK(w.officer_car(cop) == car);
    CHECK(w.state()[car].pose == npc::Pose::Drive);
    CHECK((w.state()[car].style & (npc::kCarLights | npc::kCarSiren)) == 0);
    CHECK(glm::distance(w.state()[car].pos, at) < 1.f);
    run(w, 8.f);
    CHECK(glm::distance(w.state()[car].pos, at) > 2.f);
    // The recovered officer must be free to leave the car and board normally next time.
    REQUIRE(police_at_scene(w) == car);
    REQUIRE(police_officer_out(w, car) == cop);
    w.police_release(car);
    bool entered = false;
    for (int i = 0; i < 600 && !w.state()[cop].hidden; ++i) {
        w.update(npc::kStep);
        entered |= w.state()[cop].act == npc::Act::CarEnter;
    }
    CHECK(entered);
    CHECK(w.state()[cop].hidden);
    CHECK(w.sane());
}

TEST_CASE("npc police: an officer shot out of his car is not replaced in view - the car stays empty, no new driver, nobody new gets out", "[npc][police]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    const int car = police_at_scene(w);
    const int cop = police_officer_out(w, car);
    REQUIRE(cop >= 0);
    REQUIRE(w.kill(cop));
    std::vector<npc::World::PoliceUnit> u;
    // 110 s (under the two minutes after which a wreck nobody watches is cleared): the car where it was, nobody at its
    // wheel, nobody of the police on foot beside it, the unit answers no call
    const glm::vec3 at = w.state()[size_t(car)].pos;
    for (float t = 0.0f; t < 110.0f; t += npc::kStep) {
        w.update(npc::kStep);
        const npc::View& c = w.state()[size_t(car)];
        REQUIRE_FALSE(c.hidden);
        REQUIRE(c.pose == npc::Pose::Park);
        REQUIRE(glm::distance(c.pos, at) < 0.5f);
        REQUIRE(police_officer_out(w, car) < 0);
    }
    w.police_units(u);
    for (const auto& x : u) if (x.id == car) { CHECK(x.dead); CHECK_FALSE(x.able); }
    CHECK_FALSE(w.police_send(car, at, 30.0f, 20.0f));
    // cleared away as any wreck; the car that comes in its place (elsewhere on the road) has an officer in it again
    bool again = false;
    for (float t = 0.0f; t < 400.0f && !again; t += 1.0f) {
        run(w, 1.0f);
        w.police_units(u);
        for (const auto& x : u) if (x.id == car && !x.dead && x.able) again = true;
    }
    REQUIRE(again);
    CHECK(glm::distance(w.state()[size_t(car)].pos, at) > 30.0f);
    CHECK(w.state()[size_t(car)].pose == npc::Pose::Drive);
}

// OFF THE LANE BEFORE IT STANDS (2026-12-10, the queue at the service station: a unit at its scene stood with part of its
// body in the lane - it braked to a stand before its move to the shoulder was done - and the lane behind it stood with
// it; held up by the hunt, World::police_stop, it stood in the middle of its lane). Both now stand on the shoulder.
TEST_CASE("live world restores a reinforcement with its officer and a new road car", "[live][npc]") {
    npc::World w,copy;
    for (auto* p:{&w,&copy}) {
        p->set_road(oval_road());
        p->populate(3,0);
    }
    int id=w.add_police({0,0,400},250);
    REQUIRE(id>=0);
    const int other=w.add_car(800,-1,12.f);
    REQUIRE(other>id+1);
    run(w,4.f);
    REQUIRE(copy.restore_moving(w.moving()));
    REQUIRE(copy.agent_count()==w.agent_count());
    CHECK(copy.state()[id].pos==w.state()[id].pos);
    CHECK(copy.state()[other].pos==w.state()[other].pos);
    CHECK(copy.officer_car(id+1)==id);
    run(copy,2.f);
    CHECK(copy.state()[other].pos!=w.state()[other].pos);
}

TEST_CASE("npc traffic: a police car at its scene, or stopped on its way, stands on the shoulder, clear of the lane", "[npc][traffic][police]") {
    const auto unit_state = [](npc::World& w, int car) { std::vector<npc::World::PoliceUnit> u; w.police_units(u); for (const auto& x : u) if (x.id == car) return int(x.state); return -1; };
    for (int held = 0; held < 2; ++held) {
        npc::World w;
        w.set_road(oval_road());
        w.populate(3, 0);
        const int car = w.add_police(glm::vec3(0.0f, 0.0f, 400.0f), 250.0f);      // (on the straight, z 150, northbound: its lane at x -1.9)
        REQUIRE(car >= 0);
        run(w, 2.0f);
        REQUIRE(w.police_send(car, glm::vec3(0.0f, 0.0f, held ? 1300.0f : 500.0f), 30.0f, 10.0f));
        if (held) { run(w, 5.0f); REQUIRE(w.police_stop(car)); }
        bool on = false;
        for (float t = 0.0f; t < 120.0f && !on; t += npc::kStep) { w.update(npc::kStep); on = unit_state(w, car) == 2; }
        REQUIRE(on);
        run(w, 15.0f);
        const npc::View& v = w.state()[size_t(car)];
        INFO((held ? "held up" : "at its scene") << ": the car at x " << v.pos.x << " z " << v.pos.z << ", " << v.speed << " m/s");
        REQUIRE(-v.pos.x > 4.3f);                      // on the shoulder (kCallLat 4.4): clear of what a car in the lane stops for (1.9 + 1.02 + 1.37)
        REQUIRE(std::abs(v.speed) < 0.05f);             // and stands there
        REQUIRE(v.pos.z < 1500.0f);                     // (still on the straight)
    }
}

TEST_CASE("npc traffic: stopped patrol cars can be taken once", "[npc][traffic][police]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int police = w.add_car(300.0f, 1, 0.0f, npc::kCarPolice);
    const int plain = w.add_car(500.0f, 1, 0.0f);
    const int moving = w.add_car(700.0f, 1, 10.0f, npc::kCarPolice);
    REQUIRE_FALSE(w.can_take_car(moving));
    REQUIRE(w.can_take_car(plain));
    REQUIRE(w.can_take_car(police));
    REQUIRE(w.take_car(police));
    REQUIRE(w.state()[size_t(police)].hidden);
    REQUIRE_FALSE(w.take_car(police));
    run(w, 3.0f);
    REQUIRE(w.state()[size_t(police)].hidden);
}

TEST_CASE("npc traffic: a car that is struck is pushed, and drives on", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int c = w.add_car(300.0f, 1, 20.0f);
    run(w, 2.0f);
    const npc::View before = w.state()[size_t(c)];
    REQUIRE(w.push_car(c, glm::vec3(4.0f, 0.0f, -6.0f), 0.8f));          // from the left front: sideways and back
    run(w, 0.25f);
    const npc::View hit = w.state()[size_t(c)];
    INFO("slid " << hit.pos.x - before.pos.x << " m across in 0.25 s");
    REQUIRE(hit.speed < before.speed - 4.0f);         // slowed by what went against it
    REQUIRE(hit.pos.x > before.pos.x + 0.4f);         // and slid sideways (2026-12-12: the tyres scrub at 8 m/s2 - a 4 m/s slide is over in half a second)
    run(w, 40.0f);
    const npc::View after = w.state()[size_t(c)];
    REQUIRE(after.speed > 18.0f);                     // it drives on
    REQUIRE(std::abs(-after.pos.x - 1.9f) < 0.6f);    // in its lane
    REQUIRE(w.sane());
}

// (2026-12-12, round 2, the owner: "a traffic car hit while driving: its driver should brake and the car slide with the blow,
//  not just stop dead") A car at 20 m/s struck hard from the side slides on with its own motion and the blow together,
//  braked, and stands a few car lengths on; a nudge in a queue still only changes its speed.
TEST_CASE("npc traffic: a car struck hard while it drives slides on, braked, with the blow; a nudge does not", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int c = w.add_car(300.0f, 1, 20.0f);
    run(w, 2.0f);
    const npc::View before = w.state()[size_t(c)];
    REQUIRE(before.speed > 15.0f);
    const glm::vec2 fwd(std::sin(before.yaw), -std::cos(before.yaw)), right(-fwd.y, fwd.x);
    REQUIRE(w.push_car(c, glm::vec3(right.x, 0.0f, right.y) * 7.0f, 0.5f));      // a T-bone at about 50 km/h into its left side
    run(w, 0.5f);
    const npc::View mid = w.state()[size_t(c)];
    const glm::vec2 moved(mid.pos.x - before.pos.x, mid.pos.z - before.pos.z);
    INFO("half a second on: " << glm::dot(moved, fwd) << " m on, " << glm::dot(moved, right) << " m aside, its driver's speed " << mid.speed);
    CHECK(glm::dot(moved, fwd) > 5.0f);                 // (it went on with its own motion: not stopped dead)
    CHECK(glm::dot(moved, right) > 1.0f);               // (and with the blow)
    CHECK(std::abs(mid.speed) > 3.0f);                  // (it slides: View::speed is the pace it is SHOWN at since 2026-12-13 - npc/car_show.h - not its driver's, which is 0)
    run(w, 4.0f);
    const npc::View rest = w.state()[size_t(c)];
    const float d = glm::distance(glm::vec2(rest.pos.x, rest.pos.z), glm::vec2(before.pos.x, before.pos.z));
    INFO("it stands " << d << " m from where it was struck");
    CHECK(d < 40.0f);                                   // (braked: 21 m/s with the blow - 0.3 s loose, then 7.5 m/s2 - stops in ~36 m)
    CHECK(d > 15.0f);
    CHECK(w.sane());
}

// (2026-12-12, round 3) a struck car's slide is stopped by the static world - a rail 3 m to its side - and never ends in it
TEST_CASE("npc traffic: a struck car slides into a rail and stops at it, not through it", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int c = w.add_car(300.0f, 1, 20.0f);
    run(w, 2.0f);
    const npc::View before = w.state()[size_t(c)];
    const glm::vec2 fwd(std::sin(before.yaw), -std::cos(before.yaw)), right(-fwd.y, fwd.x);
    const glm::vec2 rail = glm::vec2(before.pos.x, before.pos.z) + right * 3.0f;      // (a plane across the car's right, 3 m off)
    int asked = 0;
    w.set_solid([&](glm::vec3 p, float r) { ++asked; return glm::dot(glm::vec2(p.x, p.z) - rail, right) > -r; });
    REQUIRE(w.push_car(c, glm::vec3(right.x, 0.0f, right.y) * 12.0f, 0.0f));      // thrown hard toward it
    float most = -1e9f;
    for (int i = 0; i < 40; ++i) { run(w, 0.05f); const npc::View v = w.state()[size_t(c)]; most = std::max(most, glm::dot(glm::vec2(v.pos.x, v.pos.z) - rail, right)); }
    INFO("nearest the rail: " << most << " m (its middle); the solid world asked " << asked << " times");
    CHECK(asked > 0);
    CHECK(most < -0.8f);                                // (its middle stays its half width and more from the rail)
    CHECK(w.sane());
}

// (2026-12-13) ... and by a kerb: the ground 15 cm higher from 3 m to its right on (ground, not a box) - its side stops at it
TEST_CASE("npc traffic: a struck car slides to a kerb and stops at it, not over it", "[npc][traffic]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int c = w.add_car(300.0f, 1, 20.0f);
    run(w, 2.0f);
    const npc::View before = w.state()[size_t(c)];
    const glm::vec2 fwd(std::sin(before.yaw), -std::cos(before.yaw)), right(-fwd.y, fwd.x);
    const glm::vec2 kerb = glm::vec2(before.pos.x, before.pos.z) + right * 3.0f;
    w.set_ground([&](float x, float z) { return glm::dot(glm::vec2(x, z) - kerb, right) > 0.0f ? 0.15f : 0.0f; }, [](float, float) { return true; });
    REQUIRE(w.push_car(c, glm::vec3(right.x, 0.0f, right.y) * 12.0f, 0.0f));
    float most = -1e9f;
    for (int i = 0; i < 40; ++i) { run(w, 0.05f); npc::View v; REQUIRE(w.view_now(c, v)); most = std::max(most, glm::dot(glm::vec2(v.pos.x, v.pos.z) - kerb, right)); }
    INFO("nearest the kerb: " << most << " m (its middle)");
    CHECK(most < -0.5f);                                // (its middle stays about its half width from the kerb)
    CHECK(most > -2.0f);                                // (and it did slide up to it)
    CHECK(w.sane());
}

// An added site (the pavilion, the pad): desks with a keyboard each, spots to stand on, a way
// between them - 300 m from the first site.
namespace {
const char* kOffice =
    "seat desk 0 0.5 0 0 0 0.75 -0.6\nseat desk 1.5 0.5 0 0 1.5 0.75 -0.6\nseat desk 3 0.5 0 0 3 0.75 -0.6\nseat desk 4.5 0.5 0 0 4.5 0.75 -0.6\n"
    "seat meet 9 0.5 4 0\nseat sofa 9 0.5 -4 3.1416\n"
    "spot point 0.7 0 0.2 0 0 1.1 -0.9\nspot point 3.7 0 0.2 0 3 1.1 -0.9\nspot window 2 0 6 3.1416 2 20 80\nspot coffee 8 0 0 0\nspot wall -3 0 2 0 -3 2 -2\nspot rail 6 0 6 0\nspot terrace -3 0 6 0\n"
    "spot group 20 0 0 0\nspot group 21 0 0.6 0\nspot group 20.9 0 -0.7 0\nspot watch 24 0 4 0 30 40 0\nspot watch 25 0 5 0 30 40 0\nspot edge 26 0 -5 0\nspot edge 27 0 -6 0\nspot tech 16 0 8 0\nspot tech 17 0 -8 0\n"
    "node a 0 0 2\nnode b 4.5 0 2\nnode c 9 0 2\nnode d 2 0 5\nnode e 20 0 2\nnode f 25 0 2\n"
    "link a b\nlink b c\nlink a d\nlink c e\nlink e f\n";
}

TEST_CASE("npc: an added site's people are there only while a player is near, and the first site is not changed by them", "[npc]") {
    const glm::vec3 at(300.0f, 0.0f, 0.0f);
    npc::World plain, w;
    for (npc::World* x : { &plain, &w }) { REQUIRE(x->load_site_text(kSite, glm::vec3(0.0f))); x->set_road(ring_road()); }
    REQUIRE(w.add_site_text(kOffice, at));
    plain.populate(99); w.populate(99);
    const int n0 = plain.agent_count(), n1 = w.agent_count();
    REQUIRE(n1 > n0 + 8);
    REQUIRE(n1 <= npc::kMaxAgents);
    // Nobody near: none of them is there, and nothing of the first site's life differs.
    run(plain, 120.0f); run(w, 120.0f);
    REQUIRE(w.census().asleep == n1 - n0);
    for (int i = 0; i < n0; ++i) {
        REQUIRE(glm::distance(plain.state()[size_t(i)].pos, w.state()[size_t(i)].pos) < 1e-4f);
        REQUIRE(plain.state()[size_t(i)].pose == w.state()[size_t(i)].pose);
    }
    for (int i = n0; i < n1; ++i) REQUIRE(w.state()[size_t(i)].hidden);
    // A player comes near: they are at their places - at desks (style 4, the keyboard within
    // reach in front), standing where there is something to do - and live on without harm.
    w.set_eyes({ at + glm::vec3(50.0f, 0.0f, 0.0f) });
    run(w, 1.0f);
    REQUIRE(w.census().asleep == 0);
    int at_desk = 0, standing = 0;
    for (int i = n0; i < n1; ++i) {
        const npc::View& v = w.state()[size_t(i)];
        REQUIRE(!v.hidden);
        REQUIRE(glm::distance(v.pos, at) < 60.0f);
        if (v.pose == npc::Pose::Sit && v.style == 4) { ++at_desk; REQUIRE(glm::distance(v.aim, v.pos) < 1.0f); REQUIRE(glm::distance(v.aim, v.pos) > 0.3f); }
        if (v.pose == npc::Pose::Stand && v.style >= 5) ++standing;
    }
    REQUIRE(at_desk >= 2);
    REQUIRE(standing >= 3);
    int walked = 0, pointed = 0;
    for (int minute = 0; minute < 20; ++minute) {
        for (int s = 0; s < 60; ++s) {
            run(w, 1.0f);
            for (int i = n0; i < n1; ++i) {
                const npc::View& v = w.state()[size_t(i)];
                walked += v.pose == npc::Pose::Walk ? 1 : 0;
                pointed += (v.pose == npc::Pose::Stand && v.style == 5) ? 1 : 0;
                REQUIRE(glm::distance(v.pos, at) < 60.0f);
            }
        }
        REQUIRE(w.sane());
    }
    REQUIRE(walked > 50);
    REQUIRE(pointed > 0);
    // The whole world crosses the wire and comes out the same.
    std::vector<uint8_t> m; w.serialize(m);
    npc::World copy;
    REQUIRE(copy.apply(m.data(), m.size()));
    REQUIRE(copy.agent_count() == n1);
    // The player leaves: they are gone again; and back: there again.
    w.set_eyes({ at + glm::vec3(2000.0f, 0.0f, 0.0f) });
    run(w, 1.0f);
    REQUIRE(w.census().asleep == n1 - n0);
    REQUIRE(w.sane());
    w.set_eyes({ at });
    run(w, 1.0f);
    REQUIRE(w.census().asleep == 0);
    REQUIRE(w.sane());
    // Somebody shot at a desk is replaced there after a while.
    int victim = -1;
    for (int i = n0; i < n1; ++i) if (w.state()[size_t(i)].pose == npc::Pose::Sit) { victim = i; break; }
    REQUIRE(victim >= 0);
    REQUIRE(w.kill(victim));
    run(w, 1.0f);
    REQUIRE(w.state()[size_t(victim)].hidden);
    run(w, 80.0f);
    REQUIRE(!w.state()[size_t(victim)].hidden);
    REQUIRE(glm::distance(w.state()[size_t(victim)].pos, at) < 60.0f);
    REQUIRE(w.sane());
}

// ---------------------------------------------------------------------------------------------
// A JAM (npc.cpp): something stands in the lane. Gone round from the head of the queue, one car
// at a time; after what comes the other way; nobody piles up when it cannot be passed; the flow
// goes on when it is cleared.
namespace {
// Three cars on the oval's first straight (driven toward +z, right lane at x = -1.9), nose to tail.
std::vector<int> jam_queue(npc::World& w) {
    w.set_road(oval_road());
    w.populate(3, 0);
    std::vector<int> q;
    for (float s : { 160.0f, 120.0f, 80.0f }) { const int c = w.add_car(s, 1, 20.0f); REQUIRE(c >= 0); q.push_back(c); }
    return q;
}
npc::Obstacle jam_block(uint32_t id, float x, float z) { npc::Obstacle o; o.id = id; o.pos = glm::vec3(x, 0.0f, z); o.yaw = 0.0f; return o; }
// Nearest any car came to any of the obstacles (centre to centre).
float nearest_obstacle(const std::vector<npc::View>& v, const std::vector<npc::Obstacle>& obs) {
    float best = 1e9f;
    for (const npc::View& a : v)
        if (a.kind == npc::Kind::Car && !a.hidden)
            for (const npc::Obstacle& o : obs) best = std::min(best, glm::distance(a.pos, o.pos));
    return best;
}
}  // namespace

TEST_CASE("An uncollected wreck waits for observers and is released exactly once", "[recovery][traffic][tow]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    w.set_road(oval_road());
    w.populate(3,0);
    const int id=w.add_car(160.f,1,12.f);
    REQUIRE(id>=0);
    w.update(npc::kStep);
    REQUIRE(w.kill(id));
    const auto at=w.state()[size_t(id)].pos;
    w.set_eyes({at+glm::vec3(125,0,0)});
    w.set_eye_dirs({{-1,0}});
    for (int i=0;i<2000;++i) w.update(npc::kStep);
    std::vector<npc::World::Wreck> wrecks;
    w.wrecks(wrecks);
    REQUIRE(wrecks.size()==1);
    CHECK(wrecks.front().view==id);
    w.set_eye_dirs({{1,0}});
    for (int i=0;i<50;++i) w.update(npc::kStep);
    w.wrecks(wrecks);
    REQUIRE(wrecks.size()==1);
    for (int i=0;i<80;++i) w.update(npc::kStep);
    w.wrecks(wrecks);
    CHECK(wrecks.empty());
    std::vector<int> cleared;
    w.wrecks_cleared(cleared);
    CHECK(cleared==std::vector<int>{id});
    w.wrecks_cleared(cleared);
    CHECK(cleared.empty());
    CHECK_FALSE(w.tow_wreck(id));
    CHECK(w.sane());
}

TEST_CASE("Ordinary traffic takes a connecting road past a stopped ambulance", "[traffic][jam][trafficjamfix]") {
    npc::VehicleSpace space;
    npc::World w;
    const auto oval = oval_road();
    w.set_space(&space);
    w.set_road(oval);
    npc::RoadGraph::LineIn course, side;
    course.closed = true;
    for (float s = 0.f; s < oval.length; s += 4.f) {
        glm::vec3 p; glm::vec2 f;
        oval.at(s, p, f);
        course.pts.push_back(p);
    }
    side.pts = {{0,0,492}, {-12,0,504}, {-25,0,523}, {-25,0,595}, {-12,0,618}, {0,0,630}};
    w.set_road_lines({course, side});
    w.set_eyes({{0,0,500}});
    w.populate(3, 0);
    const int id = w.add_car(460.f, 1, 8.f);
    REQUIRE(id >= 0);
    std::vector<int> drivers{id};
    bool signal = false, brief = false, guard_only = false;
    SECTION("drivers farther back also find their way through") {
        drivers.push_back(w.add_car(430.f, 1, 8.f));
        drivers.push_back(w.add_car(400.f, 1, 8.f));
        REQUIRE(drivers[1] >= 0);
        REQUIRE(drivers[2] >= 0);
    }
    SECTION("both lanes occupied") {}
    SECTION("the shared collision space is the only warning") { guard_only = true; }
    SECTION("a signal holds the car until green") { signal = true; }
    SECTION("a brief stop clears without a detour") { brief = true; }
    const auto sys = signal ? npc::VSys::None : npc::VSys::Medic;
    std::vector<npc::Obstacle> stopped;
    for (int i = 0; i < 2; ++i) {
        auto o = jam_block(60000u + i, i ? 1.9f : -1.9f, 502.f);
        o.half_l = 3.1f;
        stopped.push_back(o);
        space.put(npc::vs_box(npc::vs_key(sys, 50+i), o.pos, o.yaw, o.half_l, o.half_w, 0.f, 0));
    }
    float lateral = 0.f, closest = 1e5f, farthest = 0.f;
    bool waited = false;
    std::vector<bool> passed(drivers.size()), detoured(drivers.size());
    for (int tick = 0; tick < 1300; ++tick) {
        if ((signal && tick == 390) || (brief && tick == 90)) {
            REQUIRE(w.state()[size_t(id)].pos.z < 498.f);
            stopped.clear();
            for (int i = 0; i < 2; ++i) space.drop(npc::vs_key(sys, 50+i));
        }
        if (!guard_only) w.set_obstacles(stopped);
        w.update(npc::kStep);
        for (size_t j = 0; j < drivers.size(); ++j) {
            if (passed[j]) continue;
            const auto& car = w.state()[size_t(drivers[j])];
            REQUIRE_FALSE(car.hidden);
            waited |= std::abs(car.speed) < .3f;
            lateral = std::max(lateral, -car.pos.x);
            farthest = std::max(farthest, car.pos.z);
            const auto* body = space.get(npc::vs_key(npc::VSys::Traffic, uint32_t(drivers[j])));
            REQUIRE(body);
            for (int i = 0; i < int(stopped.size()); ++i)
                closest = std::min(closest, npc::vs_gap(*body, *space.get(npc::vs_key(sys, 50+i))));
            if (car.pos.x < -20.f) detoured[j] = true;
            if (car.pos.z > 730.f && std::abs(car.pos.x + 1.9f) < 1.f) passed[j] = true;
        }
        if (std::all_of(passed.begin(), passed.end(), [](bool p) { return p; })) break;
    }
    CAPTURE(waited, closest, lateral, farthest);
    REQUIRE(waited);
    REQUIRE(closest >= 0.f);
    if (guard_only) REQUIRE(lateral > 4.f); // already past the turn-off, takes the free shoulder
    else if (signal || brief) REQUIRE(lateral < 3.f);
    else for (bool used_road : detoured) REQUIRE(used_road);
    for (bool reached : passed) REQUIRE(reached);
    REQUIRE(w.sane());
}

TEST_CASE("npc traffic jam: a late patrol and a blocked overtaker resolve the standoff", "[npc][traffic][jam][passjam]") {
    // A patrol appears after the driver has committed to the pass. Vary how much room
    // remains before the parked car and whether the driver can back into the queue.
    float arrival = 491.0f;
    bool siren = false, boxed = false, delayed = false;
    SECTION("alongside the parked car, the driver completes the pass") {}
    SECTION("short of the parked car, the driver backs into the gap left by the queue") { arrival = 486.0f; }
    SECTION("a responding patrol gets through and the queue restarts") { arrival = 486.0f; siren = true; }
    SECTION("no slot behind, the patrol takes the clear shoulder") { arrival = 484.0f; boxed = true; }

    SECTION("both exits blocked, the drivers retry when the shoulder opens") { arrival = 484.0f; boxed = delayed = true; }

    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    w.set_road(oval_road());
    w.populate(3, 0);
    std::vector<int> queue;
    for (float s : { 160.0f, 120.0f, 80.0f }) {
        const int id = w.add_car(s, 1, 20.0f);
        REQUIRE(id >= 0);
        queue.push_back(id);
        if (boxed) break;
    }
    std::vector<npc::Obstacle> parked;
    auto park = [&](uint32_t id, float z) {
        const auto o = jam_block(id, -1.9f, z);
        parked.push_back(o);
        space.put(npc::vs_box(npc::vs_key(npc::VSys::Player, id), o.pos, o.yaw, o.half_l, o.half_w, 0.0f, npc::kVsParked));
    };
    park(4, 500.0f);
    const uint32_t barrier = npc::vs_key(npc::VSys::Works, 1000u);
    int patrol = -1;
    float closest = 1e9f, backed = 0.0f, shoulder = 0.0f;
    bool stopped = false, patrol_clear = false, queue_clear = false;
    for (int i = 0; i < 10 * 80; ++i) {
        if (delayed && i == 380) {
            REQUIRE(patrol >= 0);
            REQUIRE(w.state()[size_t(patrol)].pos.z > 498.0f);
            space.drop(barrier);
        }
        w.set_obstacles(parked);
        w.update(npc::kStep);
        const auto& v = w.state();
        const auto& a = v[size_t(queue.front())];
        if (patrol < 0) {
            if (!(a.style & npc::kCarOvertaking) || a.pos.x < 0.6f || a.pos.z <= arrival) continue;
            if (boxed) { park(5, 490.0f); park(6, 481.0f); park(7, 472.0f); }
            if (delayed) space.put(npc::vs_box(barrier, glm::vec3(4.5f, 0.0f, 494.0f), 0.0f, 5.0f, 1.6f, 0.0f, npc::kVsParked));
            patrol = w.add_car(arrival + 23.0f, -1, 5.0f, npc::kCarPolice | (siren ? npc::kCarSiren : 0));
            REQUIRE(patrol >= 0);
            continue;
        }
        const auto& b = v[size_t(patrol)];
        stopped |= std::abs(a.speed) < 0.1f && std::abs(b.speed) < 0.1f;
        backed += std::max(-a.speed, 0.0f) * npc::kStep;
        shoulder = std::max(shoulder, b.pos.x);
        // Check the actual oriented vehicle bodies throughout, including while reversing.
        for (int id = queue.front(); id <= patrol; ++id) {
            const auto* body = space.get(npc::vs_key(npc::VSys::Traffic, uint32_t(id)));
            if (!body || v[size_t(id)].hidden) FAIL("a vehicle disappeared during the standoff");
            for (const auto& o : parked) {
                const auto* obstacle = space.get(npc::vs_key(npc::VSys::Player, o.id));
                if (!obstacle) FAIL("lost the parked vehicle");
                closest = std::min(closest, npc::vs_gap(*body, *obstacle));
            }
            if (const auto* wall = space.get(barrier)) closest = std::min(closest, npc::vs_gap(*body, *wall));
            for (int j = id + 1; j <= patrol; ++j)
                if (const auto* other = space.get(npc::vs_key(npc::VSys::Traffic, uint32_t(j))))
                    closest = std::min(closest, npc::vs_gap(*body, *other));
        }
        patrol_clear |= b.pos.z < 460.0f && std::abs(b.pos.x - 1.9f) < 0.5f;
        queue_clear = std::all_of(queue.begin(), queue.end(), [&](int id) {
            return v[size_t(id)].pos.z > 535.0f && !(v[size_t(id)].style & npc::kCarOvertaking);
        });
        if (patrol_clear && queue_clear) break;
    }
    CAPTURE(arrival, siren, boxed, delayed, backed, shoulder, closest);
    REQUIRE(stopped);
    REQUIRE(closest >= 0.0f);
    REQUIRE(patrol_clear);
    REQUIRE(queue_clear);
    if (boxed) REQUIRE(shoulder > 3.0f);
    else if (arrival < 490.0f) REQUIRE(backed > 4.0f);
    else REQUIRE(backed < 1.0f);
    REQUIRE(space.closures().empty());
    REQUIRE(w.sane());
}

TEST_CASE("npc traffic jam: a queue behind a car left on the lane goes round it, from the head, one at a time", "[npc][traffic][jam]") {
    npc::World w;
    const std::vector<int> q = jam_queue(w);
    const std::vector<npc::Obstacle> obs = { jam_block(4, -1.9f, 500.0f) };
    float nearest = 1e9f, near_o = 1e9f, fastest_out = 0.0f;
    int most_out = 0, first_out = -1;
    float lane600[3] = { 1e9f, 1e9f, 1e9f };      // how far right of the centre each was where it passed z 850 (past it, back in)
    for (int i = 0; i < 10 * 75; ++i) {
        w.set_obstacles(obs);
        w.update(npc::kStep);
        const std::vector<npc::View>& v = w.state();
        nearest = std::min(nearest, nearest_pair(v));
        near_o = std::min(near_o, nearest_obstacle(v, obs));
        int out = 0;
        for (int c : q)
            if ((v[size_t(c)].style & npc::kCarOvertaking) && v[size_t(c)].pos.x < 30.0f) {
                if (std::abs(v[size_t(c)].pos.z - 500.0f) < 8.0f) ++out;           // (out beside it)
                if (first_out < 0) first_out = c;
                if (std::abs(v[size_t(c)].pos.z - 500.0f) < 6.0f) fastest_out = std::max(fastest_out, std::abs(v[size_t(c)].speed));
            }
        most_out = std::max(most_out, out);
        for (int k = 0; k < 3; ++k) if (lane600[k] > 1e8f && v[size_t(q[k])].pos.x < 30.0f && v[size_t(q[k])].pos.z > 850.0f) lane600[k] = -v[size_t(q[k])].pos.x;
    }
    INFO("nearest two cars " << nearest << " m, nearest to the standing car " << near_o << " m, at most " << most_out << " out at once, the first out was car "
         << first_out << ", fastest beside it " << fastest_out << " m/s; overtakes " << w.traffic().overtakes << "; right of the centre at z 850: " << lane600[0] << " " << lane600[1] << " " << lane600[2]);
    for (float l : lane600) REQUIRE(std::abs(l - 1.9f) < 0.5f);     // all past it, and back in their lane
    REQUIRE(first_out == q[0]);                            // the head of the queue first
    REQUIRE(most_out == 1);                                // one at a time
    REQUIRE(fastest_out < 12.5f);                          // slowly past what stands
    REQUIRE(nearest > 2.6f);
    REQUIRE(near_o > 2.25f);
    REQUIRE(w.traffic().overtakes == 3);
    REQUIRE(w.sane());
}

TEST_CASE("npc traffic jam: with traffic coming the other way it waits for the gap", "[npc][traffic][jam]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(3, 0);
    const int c = w.add_car(300.0f, 1, 20.0f);
    // two cars coming the other way, 60 m apart: they reach the standing car at about 10 and 13 s,
    // just after the car has come up to it (about 9 s)
    const int o1 = w.add_car(700.0f, -1, 20.0f), o2 = w.add_car(760.0f, -1, 20.0f);
    REQUIRE((c >= 0 && o1 >= 0 && o2 >= 0));
    const std::vector<npc::Obstacle> obs = { jam_block(4, -1.9f, 500.0f) };
    float nearest = 1e9f, near_o = 1e9f, out_at = -1.0f, came_by = -1.0f, slowest = 1e9f;
    float lane = 1e9f;                                     // how far right of the centre it was at z 700 (past it, back in)
    for (int i = 0; i < 10 * 90; ++i) {
        w.set_obstacles(obs);
        w.update(npc::kStep);
        const std::vector<npc::View>& v = w.state();
        const float t = float(i) * npc::kStep;
        nearest = std::min(nearest, nearest_pair(v));
        near_o = std::min(near_o, nearest_obstacle(v, obs));
        if (v[size_t(c)].pos.z < 500.0f) slowest = std::min(slowest, std::abs(v[size_t(c)].speed));
        if (came_by < 0.0f && v[size_t(o2)].pos.z < 495.0f) came_by = t;
        if (out_at < 0.0f && (v[size_t(c)].style & npc::kCarOvertaking)) out_at = t;
        if (lane > 1e8f && v[size_t(c)].pos.x < 30.0f && v[size_t(c)].pos.z > 700.0f) lane = -v[size_t(c)].pos.x;
    }
    const npc::View& f = w.state()[size_t(c)];
    INFO("slowest before it " << slowest << " m/s, the second car coming passed the standing car at " << came_by << " s, pulled out at " << out_at << " s; nearest two cars " << nearest
         << " m, nearest to the standing car " << near_o << " m; at z " << f.pos.z);
    REQUIRE(slowest < 10.0f);                              // it had to wait
    REQUIRE(came_by > 0.0f);
    REQUIRE(out_at > came_by - 1.0f);                      // not out in front of what came
    REQUIRE(std::abs(lane - 1.9f) < 0.5f);                // and then past, back in its lane
    REQUIRE(nearest > 3.0f);
    REQUIRE(near_o > 2.25f);
    REQUIRE(w.sane());
}

TEST_CASE("npc traffic jam: both lanes shut - nobody gets through, nobody piles up, and nobody stands there for good", "[npc][traffic][jam]") {
    npc::World w;
    const std::vector<int> q = jam_queue(w);
    const std::vector<npc::Obstacle> obs = { jam_block(4, -1.9f, 500.0f), jam_block(5, 1.9f, 500.0f) };
    float nearest = 1e9f, near_o = 1e9f, furthest = -1e9f;
    for (int i = 0; i < 10 * 130; ++i) {
        w.set_obstacles(obs);
        w.update(npc::kStep);
        const std::vector<npc::View>& v = w.state();
        nearest = std::min(nearest, nearest_pair(v));
        near_o = std::min(near_o, nearest_obstacle(v, obs));
        for (int c : q) if (!v[size_t(c)].hidden && v[size_t(c)].pos.x < 30.0f && std::cos(v[size_t(c)].yaw) < 0.0f) furthest = std::max(furthest, v[size_t(c)].pos.z);
    }
    const std::vector<npc::View>& v = w.state();
    int turned = 0, gone = 0;
    std::string where;
    for (int c : q) {
        const npc::View& a = v[size_t(c)];
        // (turned: on the first straight, driving back toward -z in the other lane - or round the bend already)
        if (a.hidden) ++gone;
        else if (a.pos.x > 120.0f || a.pos.z < 0.0f || std::cos(a.yaw) > 0.5f) ++turned;
        where += " (" + std::to_string(a.pos.x) + ", " + std::to_string(a.pos.z) + " yaw " + std::to_string(a.yaw) + (a.hidden ? " hidden" : "") + ")";
    }
    INFO("nearest two cars " << nearest << " m, nearest to the block " << near_o << " m, furthest any got " << furthest << "; turned " << turned << ", gone " << gone << ":" << where);
    REQUIRE(furthest < 495.0f);                            // nobody through
    REQUIRE(nearest > 2.6f);                               // nobody into anybody
    REQUIRE(near_o > 2.25f);
    REQUIRE(turned + gone == 3);                           // and nobody left standing there
    REQUIRE(w.traffic().overtakes == 0);
    REQUIRE(w.sane());
}

TEST_CASE("npc traffic jam: when the blockage is cleared the queue drives on", "[npc][traffic][jam]") {
    npc::World w;
    const std::vector<int> q = jam_queue(w);
    const std::vector<npc::Obstacle> obs = { jam_block(4, -1.9f, 500.0f), jam_block(5, 1.9f, 500.0f) };
    float nearest = 1e9f;
    for (int i = 0; i < 10 * 40; ++i) { w.set_obstacles(obs); w.update(npc::kStep); nearest = std::min(nearest, nearest_pair(w.state())); }
    for (int c : q) REQUIRE(std::abs(w.state()[size_t(c)].speed) < 0.3f);       // standing in the queue
    for (int i = 0; i < 10 * 35; ++i) { w.set_obstacles({}); w.update(npc::kStep); nearest = std::min(nearest, nearest_pair(w.state())); }
    const std::vector<npc::View>& v = w.state();
    INFO("nearest two cars " << nearest << " m; z " << v[size_t(q[0])].pos.z << " " << v[size_t(q[1])].pos.z << " " << v[size_t(q[2])].pos.z);
    for (int c : q) {
        REQUIRE(v[size_t(c)].pos.z > 700.0f);
        REQUIRE(std::abs(v[size_t(c)].speed) > 15.0f);
        REQUIRE(std::abs(-v[size_t(c)].pos.x - 1.9f) < 0.5f);
    }
    REQUIRE(nearest > 2.6f);
    REQUIRE(w.sane());
}

// THE COMMUTERS (npc/commute.h): from the site's parking aisle (home) round the ring to a car park beside it
// and back. Navigation up front, give way where the car park's aisle runs back into the road, nobody stuck.
TEST_CASE("npc: commuters drive to work, park, go in, come out and drive home", "[npc][commute]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    const npc::Road r = ring_road();
    auto lane_pt = [&](float s, float off, glm::vec2& d) { glm::vec3 p; r.at(s, p, d); return p + glm::vec3(-d.y, 0.0f, d.x) * off; };
    auto sst = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    npc::CommuteSetup S;
    npc::CommuteLane in; in.name = "site:inpark+aisle"; in.v_max = 4.2f;
    npc::CommuteLane out; out.name = "site:outpark"; out.v_max = 4.2f; out.minor = true;
    npc::CommuteLane aisle; aisle.name = "aisle"; aisle.v_max = 5.0f; aisle.minor = true;
    glm::vec2 d;
    for (float s = 500.0f; s <= 700.0f; s += 2.0f) aisle.pts.push_back(lane_pt(s, 1.9f - 25.0f * sst(500.0f, 545.0f, s) * (1.0f - sst(655.0f, 700.0f, s)), d));
    npc::CommuteLane turn; turn.name = "site-turn:inpark"; turn.v_max = 6.0f; turn.minor = true;
    S.lanes = { in, out, aisle, turn };
    S.homes.push_back({ "station", 1, 0, 1.0f });
    for (float s = 560.0f; s <= 640.0f; s += 2.6f) {
        const glm::vec3 p = lane_pt(s, 1.9f - 25.0f - 5.25f, d);
        const glm::vec2 left(d.y, -d.x);
        S.bays.push_back({ p, std::atan2(left.x, -left.y), 2 });
    }
    for (int k = 0; k < 6; ++k) S.walk.push_back(lane_pt(600.0f, 1.9f - 25.0f - 4.0f * float(k), d));
    SECTION("the residential tower uses the same road, bays and driver slots") {
        S.residential_tower=true;
        REQUIRE(w.set_commute(S,24));
        w.populate(3);
        w.set_time_of_day(2);
        run(w,3.f);
        int housed=0;
        for (const auto& v:w.state()) if (v.civic.apartment) {
            REQUIRE(v.kind==npc::Kind::Person);
            REQUIRE(v.civic.apartment/100!=33);
            ++housed;
        }
        CHECK(housed==18);
        CHECK(w.town_stats().tenants==npc::town::kFlats+18);
        CHECK(w.town_stats().indoors>=npc::town::kFlats);
        CHECK(w.sane());
    }
    SECTION("delivery drivers reach the shops and hand over stock") {
        const glm::vec3 at(900,0,0);
        REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/mall/mall.nav",at));
        S.residential_tower=true;
        S.work_share={0.f,1.f};
        for (size_t i=2;i<S.bays.size();++i) S.bays[i].work=1;
        REQUIRE(w.set_commute(S,18));
        w.populate(3);
        w.set_eyes({at+glm::vec3(0,1.7f,-30)});
        bool package=false;
        for (int i=0;i<1800 && !w.town_stats().deliveries;++i) {
            run(w,1.f);
            for (const auto& v:w.state()) if (v.id>=npc::kMaxAgents && !v.hidden &&
                v.kind==npc::Kind::Person && v.item==uint8_t(npc::Item::Box)) package=true;
        }
        CHECK(package);
        CHECK(w.town_stats().sales>0);
        CHECK(w.town_stats().deliveries>0);
        CHECK(w.sane());
    }
    SECTION("a saved arrival in a retired station garage drives out without disappearing") {
        // Add an alternate home along the ring with the original home
        // distribution. Watch the aisle until a driver reaches its end.
        npc::CommuteLane village;
        village.name="village"; village.v_max=7.f;
        for (float s=1180;s<=1330;s+=2)
            village.pts.push_back(lane_pt(s,1.9f+22.f*sst(1180,1210,s)*(1.f-sst(1300,1330,s)),d));
        S.lanes.push_back(village);
        S.homes.push_back({"village",4,4,0.f});
        REQUIRE(w.set_commute(S,24));
        w.populate(3,0);
        w.set_eyes({{3,1,9}});
        int id=-1;
        for (int step=0;step<12000 && id<0;++step) {
            w.update(npc::kStep);
            for (int i=npc::kMaxAgents;i<w.agent_count();i+=2) {
                const auto& car=w.state()[i];
                if (!car.hidden && car.pose==npc::Pose::Park &&
                    glm::distance(car.pos,glm::vec3(3.3f,0,9))<1.5f) { id=i; break; }
            }
        }
        REQUIRE(id>=0);
        npc::World resumed;
        REQUIRE(resumed.load_site_text(kSite,glm::vec3(0)));
        resumed.set_road(ring_road());
        S.homes[0].redirect=1;
        REQUIRE(resumed.set_commute(S,24));
        resumed.populate(3,0);
        REQUIRE(resumed.restore_moving(w.moving()));
        resumed.set_eyes({{3,1,9}});
        glm::vec3 last=w.state()[id].pos;
        bool passed=false;
        for (int step=0;step<500 && !passed;++step) {
            resumed.update(npc::kStep);
            const auto& car=resumed.state()[id];
            REQUIRE_FALSE(car.hidden);
            REQUIRE(glm::distance(car.pos,last)<3.f);
            last=car.pos;
            passed=car.pos.z>35.f && car.pos.x>34.f;
        }
        REQUIRE(passed);
        REQUIRE(resumed.sane());
        REQUIRE(resumed.restore_moving(resumed.moving()));
    }
    SECTION("the original office run") {
        REQUIRE(w.set_commute(S, 24));
        { std::vector<glm::vec4> rt; REQUIRE(w.commute_route("site-turn:inpark", rt)); }      // (the left turn in from the far lane is joined at both ends)
        INFO(w.commute_log());
        w.populate(3);
        REQUIRE(w.commute_count().total == 24);
        run(w, 2400.0f);
        const npc::World::CommuteCount n = w.commute_count();
        INFO(w.commute_census());
        INFO(w.commute_log());
        REQUIRE(w.sane());
        REQUIRE(n.trips >= 4);                              // (cars came home: they got there, parked, and back)
        REQUIRE(n.stuck <= 10);                            // (10 since 2026-12-27: over ten seeds 1 to 9, 4.6 on average, before and after bays side by side - cars behind a customer at the station's own way in; 5, was 4 until 2026-12-02: the count moves with when the station's people do what - one more with the seated people's one committed stay; the station's own cars share its aisle and do not see a commuter that waits behind them: now and then one drives through after 40 s)
        // the wire carries them: a replica has every view, the commuters' cars among them
        std::vector<uint8_t> m; w.serialize(m);
        npc::World copy;
        REQUIRE(copy.apply(m.data(), m.size()));
        REQUIRE(copy.agent_count() == w.agent_count());
        REQUIRE(w.agent_count() == npc::kMaxAgents + 2 * 24);
    }
}

// A HOME'S OWN CAR PARK (2026-12-07, the airfield's staff car park: npc.h CommuteSetup::Bay::home). The same world, the
// car park's far half given to the home with a walk of its own: those who come home park there and walk in (no car is
// left at the garage), and leave from there - their cars stand in its bays, never in each other.
TEST_CASE("npc: commuters whose home has a car park of its own park there and walk in", "[npc][commute][staff]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    const npc::Road r = ring_road();
    auto lane_pt = [&](float s, float off, glm::vec2& d) { glm::vec3 p; r.at(s, p, d); return p + glm::vec3(-d.y, 0.0f, d.x) * off; };
    auto sst = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    npc::CommuteSetup S;
    npc::CommuteLane in; in.name = "site:inpark+aisle"; in.v_max = 4.2f;
    npc::CommuteLane out; out.name = "site:outpark"; out.v_max = 4.2f; out.minor = true;
    npc::CommuteLane aisle; aisle.name = "aisle"; aisle.v_max = 5.0f; aisle.minor = true;
    glm::vec2 d;
    for (float s = 500.0f; s <= 700.0f; s += 2.0f) aisle.pts.push_back(lane_pt(s, 1.9f - 25.0f * sst(500.0f, 545.0f, s) * (1.0f - sst(655.0f, 700.0f, s)), d));
    npc::CommuteLane turn; turn.name = "site-turn:inpark"; turn.v_max = 6.0f; turn.minor = true;
    S.lanes = { in, out, aisle, turn };
    S.homes.push_back({ "station", 1, 0, 1.0f });
    std::vector<glm::vec3> home_bays;
    for (float s = 560.0f; s <= 640.0f; s += 2.6f) {
        const glm::vec3 p = lane_pt(s, 1.9f - 25.0f - 5.25f, d);
        const glm::vec2 left(d.y, -d.x);
        const bool own = s > 601.0f;
        S.bays.push_back({ p, std::atan2(left.x, -left.y), 2, own ? 0 : -1, own ? 0 : -1 });
        if (own) home_bays.push_back(p);
    }
    for (int k = 0; k < 6; ++k) S.walk.push_back(lane_pt(600.0f, 1.9f - 25.0f - 4.0f * float(k), d));
    S.walks.push_back({});
    for (int k = 0; k < 6; ++k) S.walks[0].push_back(lane_pt(630.0f, 1.9f - 25.0f - 4.0f * float(k), d));
    REQUIRE(w.set_commute(S, 16));
    const std::string lg = w.commute_log();      // (taken: read once)
    INFO(lg);
    REQUIRE(lg.find("a car park of its own") != std::string::npos);
    w.populate(5);
    int parked_home = 0, max_home = 0;
    for (float t = 0.0f; t < 2400.0f; t += 0.05f) {
        w.update(0.05f);
        if (std::fmod(t, 5.0f) > 0.05f) continue;
        const std::vector<npc::View>& v = w.state();
        int now = 0;
        for (size_t i = size_t(npc::kMaxAgents); i < v.size(); ++i) {
            if (v[i].kind != npc::Kind::Car || v[i].hidden || std::abs(v[i].speed) > 0.05f) continue;
            for (const glm::vec3& b : home_bays) if (glm::distance(glm::vec2(v[i].pos.x, v[i].pos.z), glm::vec2(b.x, b.z)) < 0.6f) { ++now; break; }
        }
        parked_home += now; max_home = std::max(max_home, now);
    }
    const npc::World::CommuteCount n = w.commute_count();
    INFO(w.commute_census());
    REQUIRE(w.sane());
    REQUIRE(n.trips >= 4);                  // (they came home - into the home's bays - and left again)
    REQUIRE(parked_home > 0);               // (cars were seen standing in the home's own bays)
    REQUIRE(max_home <= int(home_bays.size()));
    REQUIRE(n.stuck <= 5);
}

namespace {
// The commuters' test world again (the case above), for what stands in their way.
void commute_world(npc::World& w, int n, int traffic = -1, bool side_road = false, bool tower = false) {
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    const npc::Road r = ring_road();
    auto lane_pt = [&](float s, float off, glm::vec2& d) { glm::vec3 p; r.at(s, p, d); return p + glm::vec3(-d.y, 0.0f, d.x) * off; };
    auto sst = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    npc::CommuteSetup S;
    npc::CommuteLane in; in.name = "site:inpark+aisle"; in.v_max = 4.2f;
    npc::CommuteLane out; out.name = "site:outpark"; out.v_max = 4.2f; out.minor = true;
    npc::CommuteLane aisle; aisle.name = "aisle"; aisle.v_max = 5.0f; aisle.minor = true;
    glm::vec2 d;
    for (float s = 500.0f; s <= 700.0f; s += 2.0f) aisle.pts.push_back(lane_pt(s, 1.9f - 25.0f * sst(500.0f, 545.0f, s) * (1.0f - sst(655.0f, 700.0f, s)), d));
    npc::CommuteLane turn; turn.name = "site-turn:inpark"; turn.v_max = 6.0f; turn.minor = true;
    S.lanes = { in, out, aisle, turn };
    S.homes.push_back({ "station", 1, 0, 1.0f });
    for (float s = 560.0f; s <= 640.0f; s += 2.6f) {
        const glm::vec3 p = lane_pt(s, 1.9f - 25.0f - 5.25f, d);
        const glm::vec2 left(d.y, -d.x);
        S.bays.push_back({ p, std::atan2(left.x, -left.y), 2 });
    }
    for (int k = 0; k < 6; ++k) S.walk.push_back(lane_pt(600.0f, 1.9f - 25.0f - 4.0f * float(k), d));
    if (side_road) {
        npc::CommuteLane exit;
        exit.name = "bypass"; exit.v_max = 10.f;
        for (float s = 239.f; s <= 342.f; s += 1.f)
            exit.pts.push_back(lane_pt(s, 1.9f + 14.f * sst(239.f, 257.f, s) * (1.f - sst(315.f, 342.f, s)), d));
        S.lanes.push_back(exit);
    }
    S.residential_tower=tower;
    REQUIRE(w.set_commute(S, n));
    if (traffic < 0) w.populate(3); else w.populate(3, traffic);
}
// Nearest any commuter's car (the views after the first kMaxAgents) came to a place, and how many stand within 70 m of it.
float commuters_near(const npc::World& w, glm::vec3 at, int* standing = nullptr) {
    const std::vector<npc::View>& v = w.state();
    float best = 1e9f;
    if (standing) *standing = 0;
    for (size_t i = size_t(npc::kMaxAgents); i < v.size(); ++i) {
        if (v[i].kind != npc::Kind::Car || v[i].hidden) continue;
        const float dd = glm::distance(glm::vec2(v[i].pos.x, v[i].pos.z), glm::vec2(at.x, at.z));
        best = std::min(best, dd);
        if (standing && dd < 70.0f && std::abs(v[i].speed) < 0.2f) ++*standing;
    }
    return best;
}
}  // namespace

TEST_CASE("town: tower tenants wait at home overnight and leave for their actual shift","[town][commute]") {
    npc::World w;
    w.set_time_of_day(2);
    commute_world(w,4,0,false,true);
    auto home=[&] {
        int count=0;
        for (int k=0;k<4;++k) {
            const auto& driver=w.state()[npc::kMaxAgents+2*k+1];
            REQUIRE(driver.civic.resident==uint32_t(npc::kTownSlots+k+1));
            if (driver.civic.atHome) ++count;
        }
        return count;
    };
    run(w,450.f);
    REQUIRE(home()==3); // the fourth worker lives at the other end
    run(w,80.f);
    CHECK(home()==3);
    w.set_time_of_day(7.f);
    run(w,65.f);
    CHECK(home()==2);
    w.set_time_of_day(11.f);
    run(w,90.f);
    CHECK(home()==0);
    CHECK(w.sane());
}

TEST_CASE("npc: a driver on foot walks along the aisle's edge, not down its middle where the cars drive", "[npc][commute][aislewalk]") {
    npc::World w;
    commute_world(w, 16, 0);
    const npc::Road r = ring_road();
    int along = 0, middle = 0;
    float nearest = 1e9f;
    for (int k = 0; k < 24000; ++k) {
        w.update(0.05f);
        if (k % 10) continue;
        const std::vector<npc::View>& v = w.state();
        for (size_t i = size_t(npc::kMaxAgents); i < v.size(); ++i) {
            if (v[i].kind == npc::Kind::Car || v[i].hidden || v[i].speed < 0.5f) continue;
            float bd = 1e9f, off = 0.0f; glm::vec2 bt(1.0f, 0.0f);
            for (float s = 555.0f; s <= 645.0f; s += 0.5f) {
                glm::vec3 p; glm::vec2 d; r.at(s, p, d);
                p += glm::vec3(-d.y, 0.0f, d.x) * (1.9f - 25.0f);
                const glm::vec2 q(v[i].pos.x - p.x, v[i].pos.z - p.z);
                if (glm::length(q) < bd) { bd = glm::length(q); off = std::abs(glm::dot(q, glm::vec2(-d.y, d.x))); bt = d; }
            }
            if (bd > 3.2f || std::abs(glm::dot(glm::vec2(std::sin(v[i].yaw), -std::cos(v[i].yaw)), bt)) < 0.95f) continue;
            ++along; nearest = std::min(nearest, off);
            if (off < 1.6f) ++middle;
        }
    }
    INFO(along << " looks at somebody walking along the aisle, " << middle << " of them within 1.6 m of its middle, the nearest " << nearest << " m");
    REQUIRE(along > 100);
    CHECK(middle * 20 < along);
}

TEST_CASE("npc: a commuter behind a lorry that swings wide stays behind it, not beside it", "[npc][commute][lead]") {
    npc::World w;
    commute_world(w, 4, 0);
    const npc::Road r = ring_road();
    auto at = [&](float s, float off, glm::vec2& d) { glm::vec3 p; r.at(s, p, d); return p + glm::vec3(-d.y, 0.0f, d.x) * off; };
    glm::vec2 d;
    const glm::vec3 eye = at(250.0f, 1.9f, d);
    w.set_eyes({ eye });
    // (wait for a commuter on the straight, then the lorry is 12 m ahead of it, both at the lorry's pace)
    int id = -1;
    float s = 0.0f;
    auto along = [&](const npc::View& v) {
        float best = 1e9f, bs = 0.0f;
        for (float x = 150.0f; x < 480.0f; x += 0.5f) { glm::vec2 q; const glm::vec3 p = at(x, 1.9f, q); const float e = glm::distance(glm::vec2(p.x, p.z), glm::vec2(v.pos.x, v.pos.z)); if (e < best) { best = e; bs = x; } }
        return best < 1.5f ? bs : -1.0f;
    };
    float off = 1.9f, gone = 0.0f, least = 1e9f, v = 4.0f;
    for (int i = 0; i < 9000 && gone < 16.0f; ++i) {
        if (id >= 0) {
            gone += npc::kStep; s += v * npc::kStep;
            // 5 s on the lane, over 3.6 m to the side within 2 s, 4 s there, and back in
            const float t = std::clamp((gone - 5.0f) / 2.0f, 0.0f, 1.0f) - std::clamp((gone - 11.0f) / 2.0f, 0.0f, 1.0f);
            const float was = off; off = 1.9f + 3.6f * t;
            npc::Obstacle o; o.pos = at(s, off, d); o.vel = glm::vec3(d.x, 0.0f, d.y) * v + glm::vec3(-d.y, 0.0f, d.x) * ((off - was) / npc::kStep);
            o.yaw = std::atan2(d.x, -d.y); o.half_l = 3.3f; o.half_w = 1.2f;
            w.set_obstacles({ o });
        }
        w.update(npc::kStep);
        const std::vector<npc::View>& c = w.state();
        if (id < 0) {
            for (int j = npc::kMaxAgents; j < int(c.size()) && id < 0; ++j) {
                if (c[size_t(j)].hidden || c[size_t(j)].kind != npc::Kind::Car || c[size_t(j)].speed < 3.0f) continue;
                const float x = along(c[size_t(j)]);
                glm::vec2 q; at(std::max(x, 0.0f), 1.9f, q);
                if (x > 180.0f && x < 220.0f && glm::dot(q, glm::vec2(std::sin(c[size_t(j)].yaw), -std::cos(c[size_t(j)].yaw))) > 0.9f) { id = j; s = x + 40.0f; }
            }
            continue;
        }
        const float x = along(c[size_t(id)]);
        if (x > 0.0f) least = std::min(least, s - x);
    }
    INFO("the nearest the car's middle came to the lorry's, along the road: " << least << " m");
    REQUIRE(id >= 0);
    REQUIRE(gone >= 16.0f);
    CHECK(least > 5.6f);
}

TEST_CASE("A commuter alone behind a stopped ambulance uses the side road", "[commute][reroute][trafficjamfix]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    commute_world(w, 4, 0, true);
    glm::vec3 p; glm::vec2 f;
    ring_road().at(250.f, p, f);
    p += glm::vec3(-f.y, 0.f, f.x) * 1.9f;
    auto ambulance = jam_block(60001, p.x, p.z);
    ambulance.yaw = std::atan2(f.x, -f.y);
    ambulance.half_l = 3.1f;
    w.set_eyes({p});
    w.set_obstacles({ambulance});
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Medic, 1), p, ambulance.yaw, 3.1f, 1.02f, 0.f));
    int id = -1;
    float nearest = 100.f, outside = 0.f, progress = -100.f;
    std::string log;
    for (int tick = 0; tick < 6500 && progress < 110.f; ++tick) {
        w.update(npc::kStep);
        if (tick % 20 == 0) log += w.commute_log();
        const auto& cars = w.state();
        if (id < 0) {
            for (int j = npc::kMaxAgents; j < int(cars.size()); ++j) {
                if (!cars[j].hidden && cars[j].kind == npc::Kind::Car &&
                    glm::distance(cars[j].pos, p) < 18.f && cars[j].speed < .3f) { id = j; break; }
            }
        }
        if (id < 0) continue;
        const auto& car = cars[size_t(id)];
        REQUIRE_FALSE(car.hidden);
        const glm::vec2 d(car.pos.x - p.x, car.pos.z - p.z);
        nearest = std::min(nearest, glm::length(d));
        progress = glm::dot(d, f);
        outside = std::max(outside, glm::dot(d, glm::vec2(-f.y, f.x)));
    }
    CAPTURE(id, nearest, outside, progress);
    INFO(log.substr(log.size() > 900 ? log.size() - 900 : 0));
    REQUIRE(id >= 0);
    REQUIRE(log.find("takes another route") != std::string::npos);
    REQUIRE(nearest > 3.f);
    REQUIRE(outside > 9.f);
    REQUIRE(progress >= 110.f);
}

TEST_CASE("A commuter sees a sideways slide on a bend before the other car enters its lane", "[commute][drivingai]") {
    auto approach = [](float drift) {
        npc::World w;
        commute_world(w, 4, 0);
        glm::vec3 p;
        glm::vec2 along;
        ring_road().at(250.f, p, along);
        w.set_eyes({p});
        for (int tick = 0; tick < 7000; ++tick) {
            w.update(npc::kStep);
            const auto& cars = w.state();
            for (size_t j = npc::kMaxAgents; j < cars.size(); ++j) {
                const auto& c = cars[j];
                if (c.hidden || c.kind != npc::Kind::Car || c.speed < 12.f) continue;
                const float distance = glm::dot(along, glm::vec2(p.x - c.pos.x, p.z - c.pos.z));
                if (distance < 19.f || distance > 22.f || glm::distance(p, c.pos) > 24.f) continue;
                if (glm::dot(along, glm::vec2(std::sin(c.yaw), -std::cos(c.yaw))) < .9f) continue;
                // Identical heading in both runs. Only the direction of slide changes.
                const glm::vec3 right(-along.y, 0.f, along.x);
                npc::Obstacle o;
                o.id = 7; o.pos = p - 1.9f * right;
                o.yaw = std::atan2(along.x, -along.y);
                o.vel = glm::vec3(along.x, 0.f, along.y) * 5.f + drift * right;
                for (int i = 0; i < 5; ++i) {
                    w.set_obstacles({o});
                    w.update(npc::kStep);
                    o.pos += o.vel * npc::kStep;
                }
                return w.state()[j].speed;
            }
        }
        return -1.f;
    };
    const float merging = approach(1.8f), leaving = approach(-1.8f);
    CAPTURE(merging, leaving);
    REQUIRE(merging >= 0.f);
    CHECK(merging < leaving - 1.f);
}

TEST_CASE("Commuters leave the passing lane to an ambulance before going around a wreck", "[commute][drivingai]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    commute_world(w, 4, 0);
    const auto road = ring_road();
    npc::Obstacle wreck;
    wreck.id = 7;
    glm::vec2 f;
    road.at(250.f, wreck.pos, f);
    wreck.pos += glm::vec3(-f.y, 0.f, f.x) * 1.9f;
    wreck.yaw = std::atan2(f.x, -f.y);
    w.set_eyes({wreck.pos});
    const auto ambulance = npc::vs_key(npc::VSys::Medic, 1);
    int id = -1;
    float t = 0.f, along = -100.f, min_lane = 100.f, clearance = 100.f, slowest = 100.f;
    for (int tick = 0; tick < 7000 && t < 45.f && along < 25.f; ++tick) {
        w.update(npc::kStep);
        const auto& cars = w.state();
        if (id < 0) {
            for (int j = npc::kMaxAgents; j < int(cars.size()); ++j) {
                const auto& c = cars[j];
                if (c.hidden || c.kind != npc::Kind::Car || c.speed < 12.f) continue;
                if (glm::distance(c.pos, wreck.pos) > 58.f || glm::dot(f, glm::vec2(std::sin(c.yaw), -std::cos(c.yaw))) < .9f) continue;
                id = j;
                space.put(npc::vs_box(npc::vs_key(npc::VSys::Player, wreck.id), wreck.pos, wreck.yaw, wreck.half_l, wreck.half_w, 0.f, npc::kVsParked));
                break;
            }
        }
        if (id < 0) continue;
        w.set_obstacles({wreck});
        const auto& c = cars[id];
        along = glm::dot(f, glm::vec2(c.pos.x - wreck.pos.x, c.pos.z - wreck.pos.z));
        if (t < 19.f) {
            glm::vec3 p;
            glm::vec2 d;
            road.at(145.f + 7.5f*t, p, d);
            p -= glm::vec3(-d.y, 0.f, d.x) * .8f;
            space.put(npc::vs_box(ambulance, p, std::atan2(d.x, -d.y), 3.f, 1.1f, 7.5f, npc::kVsSiren));
            if (t > 8.f && t < 11.f) {
                // Distance from the centre line of the circular road.
                const float radius = road.length / 6.2831853f;
                min_lane = std::min(min_lane, std::hypot(c.pos.x - 40.f - radius, c.pos.z) - radius);
                slowest = std::min(slowest, c.speed);
            }
            clearance = std::min(clearance, glm::distance(p, c.pos));
        } else space.drop(ambulance);
        t += npc::kStep;
    }
    CAPTURE(id, t, min_lane, clearance, along, slowest);
    REQUIRE(id >= 0);
    CHECK(min_lane > 2.6f);
    CHECK(slowest < .2f);
    CHECK(clearance > 2.5f);
    CHECK(along >= 25.f);
}

TEST_CASE("Commuters follow a curved lane around a stationary player", "[commute][walkerpass]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    commute_world(w, 4, 0);
    glm::vec3 p;
    glm::vec2 f;
    ring_road().at(250.f, p, f);
    p += glm::vec3(-f.y, 0.f, f.x) * 1.9f;
    w.set_walkers({p});
    w.set_eyes({p});
    space.put(npc::vs_box(npc::vs_key(npc::VSys::Walker, 0), p, 0.f, .35f, .35f, 0.f, npc::kVsPerson));
    int id = -1;
    float closest = 1e9f, along = -1e9f, peak_turn = 0.f, yaw = 0.f;
    for (int i = 0; i < 7000 && along < 35.f; ++i) {
        w.update(npc::kStep);
        const auto& cars = w.state();
        if (id < 0) {
            for (int j = npc::kMaxAgents; j < int(cars.size()); ++j) {
                const auto& car = cars[j];
                if (car.hidden || car.kind != npc::Kind::Car || glm::distance(car.pos, p) > 48.f) continue;
                if (glm::dot(f, glm::vec2(std::sin(car.yaw), -std::cos(car.yaw))) < .9f) continue;
                id = j;
                yaw = car.yaw;
                break;
            }
        }
        if (id < 0) continue;
        const auto& car = cars[id];
        const glm::vec2 rel(car.pos.x - p.x, car.pos.z - p.z);
        along = glm::dot(rel, f);
        closest = std::min(closest, glm::length(rel));
        peak_turn = std::max(peak_turn, std::abs(std::remainder(car.yaw - yaw, 6.2831853f)) / npc::kStep);
        yaw = car.yaw;
    }
    CAPTURE(id, along, closest, peak_turn);
    REQUIRE(id >= 0);
    CHECK(along >= 35.f);
    CHECK(closest > 2.1f);
    CHECK(closest < 3.4f);
    CHECK(peak_turn < .45f);
}

TEST_CASE("npc: commuters go round a hole in their lane, and still get to work and home", "[npc][commute][hole]") {
    npc::VehicleSpace space;                                // (going round asks the one space of all vehicles what is beside)
    npc::World w;
    w.set_space(&space);
    commute_world(w, 12);
    glm::vec3 hp; glm::vec2 hd;
    ring_road().at(250.0f, hp, hd);
    hp += glm::vec3(-hd.y, 0.0f, hd.x) * 1.9f;              // in the lane they drive to work in
    npc::Obstacle hole; hole.id = 80001u; hole.pos = hp; hole.half_w = hole.half_l = 2.2f; hole.hole = true;
    float nearest = 1e9f;
    w.planner().set_log(true);
    std::string clg;
    for (float t = 0.0f; t < 2400.0f; t += 0.05f) { w.set_obstacles({ hole }); w.update(0.05f); nearest = std::min(nearest, commuters_near(w, hp)); const std::string l = w.commute_log(); if (clg.size() < 600 && l.find("plans home") == std::string::npos && l.find("lane ") == std::string::npos) clg += l; }
    const npc::World::CommuteCount n = w.commute_count();
    { std::string pl = w.planner().take_log(), cm; std::istringstream is(pl); for (std::string ln; std::getline(is, ln);) if (cm.size() < 9000) cm += ln.substr(0, 110) + "\n"; clg = cm; }
    INFO(clg);
    INFO(w.commute_census());
    INFO("nearest the hole's middle " << nearest << " m; trips " << n.trips << ", stuck " << n.stuck);
    REQUIRE(nearest > 2.2f + 0.8f);                         // nobody through it
    REQUIRE(nearest < 12.0f);                               // (they did come by)
    REQUIRE(n.trips >= 2);                                  // past it to work, and home again
    REQUIRE(w.sane());
}

TEST_CASE("npc: commuters at a hole with no way round turn round in the road and go another way or home - nobody stands there for good", "[npc][commute][hole][turn]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    commute_world(w, 12);
    w.set_solid([](glm::vec3, float) { return true; });    // (nothing off the asphalt)
    glm::vec3 hp; glm::vec2 hd;
    ring_road().at(250.0f, hp, hd);
    npc::Obstacle hole; hole.id = 80001u; hole.pos = hp; hole.half_w = hole.half_l = 9.0f; hole.hole = true;      // (the whole road)
    float nearest = 1e9f; int most_standing = 0; float longest = 0.0f, since = 0.0f;
    for (float t = 0.0f; t < 1500.0f; t += 0.05f) {
        w.set_obstacles({ hole });
        w.update(0.05f);
        int st = 0;
        nearest = std::min(nearest, commuters_near(w, hp, &st));
        most_standing = std::max(most_standing, st);
        since = st > 0 ? since + 0.05f : 0.0f;             // (how long somebody has stood at it without a break)
        longest = std::max(longest, since);
    }
    const std::string log = w.commute_log();
    INFO(w.commute_census());
    INFO(log);
    INFO("nearest the hole's middle " << nearest << " m; most standing at it " << most_standing << ", longest it was stood at " << longest << " s");
    REQUIRE(nearest > 9.0f + 0.9f);                         // nobody through
    REQUIRE(nearest < 40.0f);                               // (they came up to it)
    REQUIRE(log.find("turns round") != std::string::npos);
    REQUIRE(longest < 400.0f);                              // the queue at it does not stand for good
    REQUIRE(w.sane());
    // (2026-12-03, second look) the road is CLOSED there: told once, known while the hole stands, open again when it is gone
    auto count = [&](const std::string& what) { int n = 0; for (size_t at = log.find(what); at != std::string::npos; at = log.find(what, at + 1)) ++n; return n; };
    REQUIRE(count("road closed at") == 1);
    REQUIRE(w.roads_closed() == 1);
    REQUIRE(count("could not turn round") <= count("turns round"));      // (who turns is the last of the queue: it has the room)
    for (float t = 0.0f; t < 30.0f; t += 0.05f) { w.set_obstacles({}); w.update(0.05f); }
    REQUIRE(w.roads_closed() == 0);
    REQUIRE(w.commute_log().find("road open again") != std::string::npos);
}

TEST_CASE("npc: a queue of commuters at a hole goes round it in turn and is gone - nobody turns round, the road is not closed", "[npc][commute][hole][queue]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    commute_world(w, 20, 0);                                // (the commuters alone: the course's own traffic has its own way round - test_security.cpp)
    glm::vec3 hp; glm::vec2 hd;
    ring_road().at(250.0f, hp, hd);
    hp += glm::vec3(-hd.y, 0.0f, hd.x) * 1.9f;              // in the lane they drive to work in
    npc::Obstacle hole; hole.id = 80001u; hole.pos = hp; hole.half_w = hole.half_l = 4.5f; hole.hole = true;      // (a bomb's crater: wider than the lane)
    float nearest = 1e9f, since = 0.0f, longest = 0.0f; int most = 0, late = 0;
    for (float t = 0.0f; t < 2400.0f; t += 0.05f) {
        w.set_obstacles({ hole });
        w.update(0.05f);
        int st = 0;
        nearest = std::min(nearest, commuters_near(w, hp, &st));
        most = std::max(most, st);
        since = st > 0 ? since + 0.05f : 0.0f;             // (how long somebody has stood within 70 m of it without a break)
        longest = std::max(longest, since);
        if (t > 2340.0f) late = std::max(late, st);
    }
    const std::string log = w.commute_log();
    const npc::World::CommuteCount n = w.commute_count();
    INFO(w.commute_census());
    INFO(log);
    INFO("nearest " << nearest << " m; most standing at it " << most << ", longest it was stood at " << longest << " s, standing in the last minute " << late << "; trips " << n.trips);
    REQUIRE(nearest > 4.5f + 0.8f);                         // nobody through it
    REQUIRE((log.find("goes round a hole") != std::string::npos || log.find("drives a planned way round what stands") != std::string::npos));      // (2026-12-03: the way round is a plan - npc/manoeuvre.h)
    REQUIRE(log.find("turns round") == std::string::npos);  // there is a way round: nobody turns
    REQUIRE(log.find("road closed") == std::string::npos);
    REQUIRE(w.roads_closed() == 0);
    REQUIRE(longest < 150.0f);                              // the queue falls to nothing again and again
    REQUIRE(late <= 2);
    REQUIRE(n.trips >= 8);
    REQUIRE(w.sane());
}

// THE HOLE WHERE THEY TURN OFF (2026-12-03; npc/manoeuvre.h). The crater that kept a queue for good lay exactly where
// the commuters leave the highway: their way BENDS there, and "so many metres beside its line" was no way round. Now
// the way round is a plan from where a car stands to its own route beyond the hole. Stepped by the server module
// (src/server), the hole in the one space of all vehicles as the game puts it there.
TEST_CASE("server: a crater exactly where the commuters turn off the highway - each plans its way round onto the road it turns into, the queue drains", "[npc][commute][hole][plan][server]") {
    npc::World w;
    commute_world(w, 20, 0);
    server::World sw;
    server::Server srv(sw);
    srv.attach(&w);
    w.planner().set_log(true);
    // where the lane to the car park swings off the highway's lane (commute_world's "aisle": from s = 500)
    const npc::Road r = ring_road();
    glm::vec3 hp; glm::vec2 hd;
    r.at(516.0f, hp, hd);
    { const float t = (516.0f - 500.0f) / 45.0f; hp += glm::vec3(-hd.y, 0.0f, hd.x) * (1.9f - 25.0f * t * t * (3.0f - 2.0f * t)); }
    npc::Obstacle hole; hole.id = 80001u; hole.pos = hp; hole.half_w = hole.half_l = 4.0f; hole.hole = true;
    const npc::VBox hbox = npc::vs_box(npc::vs_key(npc::VSys::Hazard, 1u), hp, 0.0f, 3.5f, 3.5f, 0.0f, npc::kVsParked);
    float nearest = 1e9f, since = 0.0f, longest = 0.0f; int most = 0, late = 0, in_each_other = 0;
    for (float t = 0.0f; t < 2400.0f; t += 0.05f) {
        srv.space().put(hbox);
        srv.set_obstacles({ hole });
        srv.step(0.05f);
        int st = 0;
        nearest = std::min(nearest, commuters_near(w, hp));
        // (who stands within 32 m of the hole - the car park's bays are further off)
        { const std::vector<npc::View>& v = w.state(); for (size_t i = size_t(npc::kMaxAgents); i < v.size(); ++i) if (v[i].kind == npc::Kind::Car && !v[i].hidden && std::abs(v[i].speed) < 0.2f && glm::distance(glm::vec2(v[i].pos.x, v[i].pos.z), glm::vec2(hp.x, hp.z)) < 32.0f) ++st; }
        most = std::max(most, st);
        since = st > 0 ? since + 0.05f : 0.0f;
        longest = std::max(longest, since);
        if (t > 2340.0f) late = std::max(late, st);
        if (int(t * 20.0f) % 40 == 0) in_each_other = std::max(in_each_other, srv.space().overlaps(nullptr, 0.12f));
    }
    const std::string log = w.commute_log();
    const npc::World::CommuteCount n = w.commute_count();
    const npc::Manoeuvre::Stats ps = w.planner().stats();
    INFO(w.commute_census());
    INFO(log);
    INFO(w.planner().report());
    INFO("nearest " << nearest << " m; most standing at it " << most << ", longest it was stood at " << longest << " s, standing in the last minute " << late << "; trips " << n.trips);
    REQUIRE(nearest > 3.5f + 0.8f);                                  // nobody through it
    REQUIRE(log.find("drives a planned way round what stands") != std::string::npos);
    REQUIRE(ps.found >= 4);                                          // plans were made ...
    REQUIRE(ps.found + ps.reused >= 10);                             // ... and the cars behind took them
    REQUIRE(log.find("road closed") == std::string::npos);           // there is a way round: the road is not closed
    REQUIRE(longest < 150.0f);                                       // the queue falls to nothing again and again
    REQUIRE(late <= 2);
    REQUIRE(n.trips >= 8);                                           // to work past it, and home again
    REQUIRE(in_each_other == 0);                                     // nothing in anything, ever
    REQUIRE(ps.worst_tick_ms < 25.0);                                // (the budget: a tick's search stays a few ms even in a debug-slow run)
    REQUIRE(w.sane());
}

// THE CROWD (npc/crowd.h): the rules by themselves.
TEST_CASE("A dead end has a lateral escape only across walkable floor", "[npc][crowd]") {
    const glm::vec3 feet(20,1,0);
    npc::escape::Choice plan(feet,{0,1,0},0,7,1);
    glm::vec3 goal{};
    auto clear=[](glm::vec3 p,glm::vec3 q) {
        return q.x>=p.x && q.x<p.x+1 && q.z>0 && q.z<10;
    };
    int rays=32;
    REQUIRE(npc::escape::site_exit(plan,feet,rays,clear,[](glm::vec3){return 0.f;},goal));
    CHECK(clear(feet,goal));
    CHECK(goal.z>8.f);
    CHECK(goal.y==feet.y);
    rays=3;
    CHECK_FALSE(npc::escape::site_exit(plan,feet,rays,clear,[](glm::vec3){return 0.f;},goal));
    CHECK(rays==0);
}

TEST_CASE("Depot workers break off work and conversations while a gun fires at the gate", "[npc][crowd]") {
    struct Yard : npc::NavQuery {
        bool benches=false;
        int aisles=0;
        struct Request { glm::vec3 start,goal; bool waiting=true; };
        std::vector<Request> requests;
        uint32_t request_path(glm::vec3 from,glm::vec3 to,float) override {
            requests.push_back({from,to});
            return uint32_t(requests.size());
        }
        bool path_ready(uint32_t id,std::vector<glm::vec3>& out) override {
            auto& r=requests.at(id-1);
            if (r.waiting) { r.waiting=false; return false; }
            out={r.start};
            if (benches && r.start.z<2004.f) {
                ++aisles;
                out.push_back(r.start+glm::vec3(0,0,3));
            }
            out.push_back(r.goal);
            return true;
        }
        bool raycast_walkable(glm::vec3 from,glm::vec3 p) override {
            if (benches && from.z<2004.f) return false;
            return std::abs(p.x-1581.f)<35.5f && std::abs(p.z-2025.f)<25.5f;
        }
        bool line_clear(glm::vec3,glm::vec3) override { return true; }
        void cover_candidates(glm::vec3,float,std::vector<npc::CoverPoint>&) override {}
    } yard;
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    constexpr auto file=VIBE_SOURCE_DIR "/levels/city/places/works_depot/depot.nav";
    REQUIRE(w.add_site(file,{1581,53,2025}));
    w.set_nav(&yard);
    REQUIRE(w.nav_site(file,true));
    const glm::vec3 gun(1535,54.6f,2025);
    w.populate(7);
    w.set_eyes({gun});
    run(w,1.f);
    w.set_hearing([](glm::vec3,glm::vec3){return 22.f;});
    std::vector<npc::View> workers;
    for (const auto& v:w.state()) {
        if (v.kind!=npc::Kind::Person || v.hidden || npc::dress_of(v.look)!=npc::Dress::Worker) continue;
        if (v.pose==npc::Pose::Work || v.pos.z<2004.f) workers.push_back(v);
    }
    REQUIRE(workers.size()>=3);
    SECTION("Open yard") { yard.benches=false; }
    SECTION("Workbenches require a path through an aisle") {
        yard.benches=true;
        REQUIRE(w.nav_site(file,false));  // Even sites using authored daily routes have emergency exits.
    }
    REQUIRE(w.hold(workers.front().id,true,gun));
    // A crash in the same frame used to suppress the gunshot as a duplicate.
    w.threat({gun,npc::crowd::kCrashDb,npc::ThreatKind::Crash});
    w.threat({gun,npc::crowd::kShotDb,npc::ThreatKind::Shot});
    run(w,.6f);
    for (auto v:workers) {
        CAPTURE(v.id,v.pos.x,v.pos.z);
        CHECK(npc::mood_of(w.state()[v.id].mood)==npc::Mood::Flee);
    }
    run(w,2.f);
    for (auto v:workers) {
        CAPTURE(v.id,v.pos.x,v.pos.z);
        CHECK(glm::distance(v.pos,w.state()[v.id].pos)>2.f);
    }
    if (yard.benches) CHECK(yard.aisles>0);
    for (int i=0;i<32;++i) {
        w.threat({gun,npc::crowd::kShotDb,npc::ThreatKind::Shot});
        run(w,1.f);
        for (auto v:workers) {
            const auto& now=w.state()[v.id];
            const auto mood=npc::mood_of(now.mood);
            CHECK((mood==npc::Mood::Flee || mood==npc::Mood::Hide));
            CHECK(now.pose!=npc::Pose::Work);
        }
    }
    run(w,150.f);
    for (auto v:workers) CHECK(npc::mood_of(w.state()[v.id].mood)==npc::Mood::Calm);
    CHECK(w.sane());
}

TEST_CASE("Frightened pedestrians share exits, prefer nearby cover and can change branch", "[npc][crowd]") {
    std::vector<npc::Node> links{
        {"junction",{0,0,0},{1,2,3,4}},
        {"straight",{0,0,-34},{0}},
        {"wall",{-8,0,-8},{0}},
        {"right",{11,0,-12},{0}},
        {"toward",{0,0,6},{0,5}},
        {"beyond",{0,0,-40},{4}},
        {"isolated",{0,0,-12},{}}
    };
    npc::escape::Choice plan({0,0,0},{0,0,8},0,7,1);
    plan.preferred=plan.away;
    auto cover=[](int i) {return (i==2 || i==5 || i==6) ? 29.f:0.f;};
    auto choose=[&](int blocked) {
        auto path=npc::escape::route(links,0,plan,cover,blocked);
        REQUIRE(path.size()==1);
        return path.front();
    };
    CHECK(choose(-1)==2);
    CHECK(choose(2)==1);
    plan.claim(links[2].p,{-8,-8});
    CHECK(choose(-1)==1);
    plan.claim(links[1].p,{0,-34});
    CHECK(choose(-1)==3);
    int exits[4]{};
    for (uint32_t id=0;id<30;++id) {
        npc::escape::Choice runner({0,0,0},{0,0,8},0,id,1);
        for (int j=1;j<=3;++j) for (int n=0;n<exits[j];++n)
            runner.claim(links[j].p,npc::escape::flat(links[j].p));
        auto path=npc::escape::route(links,0,runner,cover);
        REQUIRE(path.size()==1);
        REQUIRE(path.front()>=1);
        REQUIRE(path.front()<=3);
        ++exits[path.front()];
    }
    for (int j=1;j<=3;++j) CHECK(exits[j]>=5);
}

TEST_CASE("Bus passengers can exit either end of a shelter inside the highway buffer", "[npc][crowd]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    w.set_ground([](float,float){return 0.f;},[](float x,float){return std::abs(x-40.f)>9.f;});
    w.set_bus({{40,0,0},{675,0,0}},{{0,0,0},{725,0,0}},1);
    w.populate(11);
    run(w,.5f);
    glm::vec3 kerb(0);
    float yaw=0;
    std::vector<int> riders;
    for (int i=0;i<2 && riders.size()<2;++i) {
        REQUIRE(w.bus_stop(i,kerb,yaw));
        riders.clear();
        for (auto& v:w.state())
            if (!v.hidden && v.kind==npc::Kind::Person && glm::distance(v.pos,kerb)<3.5f)
                riders.push_back(v.id);
    }
    REQUIRE(riders.size()>=2);
    npc::escape::Platform platform(kerb,{std::sin(yaw),-std::cos(yaw)});
    const auto source=platform.world(0,-12);
    npc::Threat t;
    t.kind=npc::ThreatKind::Shot; t.loud=npc::crowd::kShotDb; t.pos={source.x,1.5f,source.y};
    w.threat(t);
    for (int tick=0;tick<76;++tick) {
        w.update(.05f);
        for (int id:riders) {
            const auto q=platform.local(npc::escape::flat(w.state()[id].pos));
            CAPTURE(id,tick,q.x,q.y);
            CHECK(q.y>=-.01f);
        }
    }
    int left=0,right=0;
    for (int id:riders) {
        const auto q=platform.local(npc::escape::flat(w.state()[id].pos));
        CAPTURE(id,q.x,q.y);
        if (q.x>3.f) ++right;
        if (q.x<-3.f) ++left;
    }
    INFO(w.crowd_log());
    CHECK(left>=1);
    CHECK(right>=1);
}

TEST_CASE("People stay behind cover on hearing another shot", "[npc][crowd]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    w.populate(7);
    run(w,9.f);
    npc::Threat t;
    t.kind=npc::ThreatKind::Shot; t.loud=npc::crowd::kShotDb; t.pos={0,1.5f,-17.f};
    w.threat(t);
    run(w,12.f);
    const auto hiding=w.crowd_count().hiding;
    REQUIRE(hiding>=2);
    int sheltered=0;
    w.set_cover([&](glm::vec3 from,glm::vec3 head){
        CHECK(from==t.pos);
        CHECK(std::abs(head.y-1.08f)<.2f);
        ++sheltered;
        return true;
    });
    w.threat(t);
    run(w,.2f);
    CHECK(sheltered>=2);
    CHECK(w.crowd_count().hiding>=hiding);
    CHECK(sheltered<=48);
}

TEST_CASE("crowd: what stands between a shot and an ear is asked only when it matters, a few a step, and remembered", "[npc][crowd]") {
    using namespace npc::crowd;
    using npc::ThreatKind;
    // not worth asking: then no loss at all would have frightened him
    for (ThreatKind kind : { ThreatKind::Shot, ThreatKind::Blast, ThreatKind::Crash, ThreatKind::Fall })
        for (float d = 2.0f; d < 1300.0f; d *= 1.35f) for (float fear = 0.0f; fear <= 1.0f; fear += 0.1f)
            for (bool numb : { false, true }) for (bool old : { false, true }) {
                const float db = kind == ThreatKind::Blast ? kBlastDb : kind == ThreatKind::Crash ? kCrashDb : kind == ThreatKind::Fall ? kFallDb : kShotDb;
                if (worth_asking(kind, db, d, fear, numb, old)) continue;
                for (float loss = 0.0f; loss < 50.0f; loss += 7.0f) {
                    const float f = fear_of(kind, db, d, loss);
                    const bool frightened = f >= 0.01f && rearms(fear, f) && !(f < kFlee && (numb || old));
                    REQUIRE_FALSE(frightened);
                }
            }
    // in a world: a burst of 30 s beside the site. Asked ten a step at most, and hardly again while nobody has moved
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(7);
    run(w, 9.0f);
    int asked = 0, most = 0, total = 0;
    w.set_hearing([&](glm::vec3, glm::vec3) { ++asked; return 20.0f; });
    npc::Threat t; t.kind = ThreatKind::Shot; t.loud = kShotDb; t.pos = { 0.0f, 1.5f, -160.0f };
    for (int i = 0; i < 300; ++i) {
        asked = 0;
        if (i % 2 == 0) w.threat(t);
        run(w, 0.1f);
        most = std::max(most, asked); total += asked;
    }
    INFO("asked " << total << " times, " << most << " in one step");
    REQUIRE(total > 0);
    REQUIRE(most <= 20);                 // (a step or two in one run)
    REQUIRE(total < 300);
    const auto c = w.crowd_count();
    REQUIRE(c.fleeing + c.hiding + c.alert > 0);
}

TEST_CASE("crowd rules: fear by distance and by what is between, the moods it asks for, decay, spread", "[npc][crowd]") {
    using namespace npc::crowd;
    using npc::Mood; using npc::ThreatKind;
    // nearer is worse; a hill or a building between (dB lost) makes it less
    const float f50 = fear_of(ThreatKind::Shot, kShotDb, 50.0f, 0.0f), f300 = fear_of(ThreatKind::Shot, kShotDb, 300.0f, 0.0f), f1000 = fear_of(ThreatKind::Shot, kShotDb, 1000.0f, 0.0f);
    REQUIRE(f50 >= kFlee);
    REQUIRE(f300 < f50);
    REQUIRE(f1000 < f300);
    REQUIRE(f1000 >= kAlert);                                      // (a shot a kilometre off: people look up)
    REQUIRE(fear_of(ThreatKind::Shot, kShotDb, 300.0f, 25.0f) < f300 - 0.3f);       // (behind a hill: muffled)
    REQUIRE(fear_of(ThreatKind::Shot, kShotDb, 5.0f, 40.0f) == 1.0f);                // (point blank: whatever is between)
    REQUIRE(fear_of(ThreatKind::Crash, kCrashDb, 10.0f, 0.0f) < kHide);              // (a crash: they look, they do not run)
    REQUIRE(fear_of(ThreatKind::Fall, kFallDb, 8.0f, 0.0f) >= kFlee);                // (somebody falls dead beside you)
    REQUIRE(fear_of(ThreatKind::Fall, kFallDb, 8.0f, 30.0f) < kAlert);               // (... behind a wall: unseen)
    // the moods: worse with fear, never better from a threat
    REQUIRE(react(0.9f, Mood::Calm) == Mood::Flee);
    REQUIRE(react(0.5f, Mood::Calm) == Mood::Hide);
    REQUIRE(react(0.2f, Mood::Calm) == Mood::Alert);
    REQUIRE(react(0.05f, Mood::Calm) == Mood::Calm);
    REQUIRE(react(0.2f, Mood::Flee) == Mood::Flee);
    REQUIRE(add_fear(0.5f, 0.5f) > 0.5f);                          // (heard again: more)
    // decay: held a while, then falling; the moods step down to calm
    REQUIRE(decay(0.8f, 0.1f, 1.0f) == 0.8f);
    float f = 1.0f, t = 0.0f; Mood m = Mood::Hide; float since = 0.0f, in_mood = 0.0f;
    bool saw_alert = false;
    while (m != Mood::Calm && t < 600.0f) {
        f = decay(f, 0.1f, since); since += 0.1f; t += 0.1f; in_mood += 0.1f;
        const Mood n = next_mood(m, f, in_mood, false);
        if (n != m) { m = n; in_mood = 0.0f; saw_alert |= m == Mood::Alert; }
    }
    REQUIRE(m == Mood::Calm);
    REQUIRE(saw_alert);
    REQUIRE(t > 30.0f);                                            // (not at once ...)
    REQUIRE(t < 150.0f);                                           // (... and not for ever)
    REQUIRE(next_mood(Mood::Flee, 1.0f, 1.0f, true) == Mood::Hide);        // (there: down)
    REQUIRE(next_mood(Mood::Flee, 1.0f, kFleeMax + 1.0f, false) == Mood::Hide);
    // panic spreads to who sees it, less with distance, not beyond its range
    REQUIRE(spread(1.0f, 2.0f) >= kFlee);
    REQUIRE(spread(1.0f, 10.0f) < spread(1.0f, 2.0f));
    REQUIRE(spread(1.0f, kSpreadRange + 1.0f) == 0.0f);
    REQUIRE(spread(spread(spread(1.0f, 4.0f), 4.0f), 4.0f) < kHide);      // (it dies out down a chain)
}

TEST_CASE("crowd rules: the ring round a body - who comes when, where they stand, room for the paramedics", "[npc][crowd]") {
    using namespace npc::crowd;
    REQUIRE(gather_limit(10.0f, 40.0f, 100.0f) == 0);              // (too soon)
    REQUIRE(gather_limit(100.0f, 40.0f, 5.0f) == 0);               // (shots still)
    REQUIRE(gather_limit(41.0f, 40.0f, 100.0f) == 1);
    REQUIRE(gather_limit(1000.0f, 40.0f, 100.0f) == kGatherMax);
    for (uint32_t id : { 1u, 77u, 4242u }) {
        const float dl = gather_delay(id);
        REQUIRE(dl >= kGatherDelayMin); REQUIRE(dl <= kGatherDelayMax);
        const glm::vec3 body(10.0f, 2.0f, -5.0f);
        std::vector<glm::vec3> s;
        for (int k = 0; k < kGatherMax; ++k) {
            const glm::vec3 p = ring_slot(body, k, id);
            const float r = glm::distance(glm::vec2(p.x, p.z), glm::vec2(body.x, body.z));
            REQUIRE(r >= kRingMin - 1e-3f); REQUIRE(r <= kRingMax + 1e-3f);
            for (const glm::vec3& q : s) REQUIRE(glm::distance(p, q) > 0.7f);      // (nobody on top of another)
            s.push_back(p);
        }
        // the paramedics come from +x: the ring is wider and that side is clear
        const glm::vec2 room(1.0f, 0.0f);
        for (int k = 0; k < kGatherMax; ++k) {
            const glm::vec3 p = ring_slot(body, k, id, room);
            const glm::vec2 d(p.x - body.x, p.z - body.z);
            REQUIRE(glm::length(d) >= kRingMin + kRoomExtra - 1e-3f);
            REQUIRE(std::acos(std::clamp(glm::dot(glm::normalize(d), room), -1.0f, 1.0f)) >= kRoomSector - 1e-3f);
            REQUIRE(ring_manner(k, id, glm::length(d), true) != npc::kRingKneel);      // (nobody kneels in their way)
        }
    }
}

// THE CROWD in a world: a shot on the site - they run from it and hide, and later go back to their day;
// a body - after a while the curious stand round it; taken away - they go.
TEST_CASE("A fallen walker keeps their identity and stays planted until the stand completes","[npc][pedestrian][getup]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    w.populate(7);
    run(w,9.f);
    std::vector<npc::View> views;
    w.views(views);
    int id=-1;
    for (const auto& v:views)
        if (!v.hidden && v.kind==npc::Kind::Person && v.pose==npc::Pose::Walk && w.fall(v.id,v.look)) {
            id=v.id;
            break;
        }
    REQUIRE(id>=0);
    const auto v=views[id];
    REQUIRE_FALSE(w.fall(id,v.look));
    run(w,3.f);
    w.views(views);
    REQUIRE(views[id].hidden);
    REQUIRE(views[id].car==npc::kNoCar);
    const auto feet=v.pos+glm::vec3(.21f,0,-.18f);
    const auto cue=game::Fall::begin(id,7.2f).cue(game::Landing::Side,-1,42);
    CHECK_FALSE(w.get_up(id,v.look+1,feet,1.f,cue));
    REQUIRE(w.get_up(id,v.look,feet,1.f,cue));
    CHECK_FALSE(w.get_up(id,v.look,feet,1.f,cue));
    run(w,1.3f);
    w.views(views);
    REQUIRE_FALSE(views[id].hidden);
    CHECK(views[id].look==v.look);
    CHECK(views[id].speed==0);
    CHECK(glm::distance(views[id].pos,feet)<.01f);
    CHECK(views[id].traffic.weight==0);
    CHECK(views[id].recovery.serial==42);
    CHECK(std::abs(views[id].recovery.elapsed-1.3f)<.12f);
    float moved=0;
    for (int j=0;j<20;++j) {
        run(w,.25f);
        w.views(views);
        moved=std::max(moved,glm::distance(views[id].pos,feet));
    }
    CAPTURE(id,v.look,int(views[id].pose),int(views[id].act),int(views[id].mood),views[id].speed,v.pos.x,v.pos.z);
    CHECK(moved>.04f);
    REQUIRE(w.fall(id,v.look));
    w.leave_fallen(id,v.look);
    CHECK_FALSE(w.get_up(id,v.look,feet,0.f,cue));
    CHECK_FALSE(w.state()[id].recovery.active());
    w.views(views);
    CHECK(views[id].hidden);
}

TEST_CASE("npc crowd: a shot scatters the site's people, they calm down; a body draws a ring, which goes with it", "[npc][crowd]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(7);
    run(w, 90.0f);
    std::vector<npc::View> before; w.views(before);
    const glm::vec3 gun(-6.0f, 0.0f, 4.0f);
    npc::Threat t; t.pos = gun; t.kind = npc::ThreatKind::Shot; t.loud = npc::crowd::kShotDb;
    w.threat(t);
    run(w, 0.2f);
    npc::World::CrowdCount c = w.crowd_count();
    INFO(w.crowd_log());
    REQUIRE(c.fleeing + c.hiding >= 3);
    REQUIRE(c.threats == 1);
    // the runners get further from the gun
    run(w, 3.0f);
    std::vector<npc::View> v; w.views(v);
    int ran = 0, nearer = 0;
    for (const npc::View& p : v) {
        if (p.kind != npc::Kind::Person || p.hidden || npc::mood_of(p.mood) != npc::Mood::Flee || p.speed < 1.0f) continue;
        ++ran;
        const npc::View& b = before[p.id];
        if (glm::distance(p.pos, gun) < glm::distance(b.pos, gun) - 0.5f) ++nearer;
        REQUIRE(p.pose == npc::Pose::Run);
    }
    c = w.crowd_count();
    INFO(w.crowd_log());
    REQUIRE(c.fleeing + c.hiding >= 3);
    REQUIRE(nearer == 0);
    (void)ran;
    // the replica sees the moods
    { std::vector<uint8_t> m; w.serialize(m); npc::World copy; REQUIRE(copy.apply(m.data(), m.size())); const npc::World::CrowdCount cc = copy.crowd_count(); REQUIRE(cc.fleeing + cc.hiding == c.fleeing + c.hiding); }
    // calm again within a few minutes, and the world is whole
    run(w, 240.0f);
    c = w.crowd_count();
    REQUIRE(c.fleeing == 0); REQUIRE(c.hiding == 0); REQUIRE(c.alert == 0);
    REQUIRE(w.sane());
    // a body on the forecourt: nobody comes at once; after the delay a ring forms 2 - 5 m round it
    const glm::vec3 body(0.0f, 0.0f, 3.0f);
    w.set_bodies({ { 77u, body } });
    run(w, 1.0f);
    REQUIRE(w.crowd_count().gathering == 0);
    w.crowd_log();
    run(w, 170.0f);
    c = w.crowd_count();
    INFO(w.crowd_log());
    REQUIRE(c.bodies == 1);
    REQUIRE(c.gathering >= 2);
    std::vector<npc::View> v0; w.views(v0);
    run(w, 2.0f);                                                 // (who stood still over those two seconds has stopped and turned)
    w.views(v);
    int standing = 0, facing = 0;
    for (const npc::View& p : v) {
        if (p.kind != npc::Kind::Person || p.hidden || npc::mood_of(p.mood) != npc::Mood::Gather || p.speed > 0.05f) continue;
        if (glm::distance(p.pos, v0[p.id].pos) > 0.05f || npc::mood_of(v0[p.id].mood) != npc::Mood::Gather || v0[p.id].act != npc::Act::None) continue;      // (one still arriving, or getting up from his seat: npc.cpp crowd_step, UP FROM THE SEAT FIRST)
        const float r = glm::distance(glm::vec2(p.pos.x, p.pos.z), glm::vec2(body.x, body.z));
        if (r < 1.9f || r > 6.0f) continue;                       // (one still on his way, held up)
        // (one who has stepped aside for a vehicle waits out his seconds as he stepped - npc_people.cpp STEPPING ASIDE; a car
        //  leaving the bay beside the body asks it of the ring again and again. 2026-12-11: the walkers' new turning put
        //  others where it does)
        { const std::string ws = w.walk_state(int(p.id)); const size_t k = ws.find("aside "); if (k != std::string::npos && std::atof(ws.c_str() + k + 6) > 0.0) continue; }
        ++standing;
        const glm::vec2 f(std::sin(p.yaw), -std::cos(p.yaw)), to = glm::normalize(glm::vec2(body.x - p.pos.x, body.z - p.pos.z));
        facing += glm::dot(f, to) > 0.7f;                         // (facing it)
    }
    REQUIRE(standing >= 1);
    REQUIRE(facing == standing);
    REQUIRE(w.sane());
    // a shot near scatters them
    w.threat(t);
    run(w, 0.2f);
    REQUIRE(w.crowd_count().gathering == 0);
    run(w, 240.0f);
    // the body taken away: nobody stands round it any more
    w.set_bodies({});
    run(w, 0.5f);
    REQUIRE(w.crowd_count().gathering == 0);
    REQUIRE(w.crowd_count().bodies == 0);
    REQUIRE(w.sane());
}

TEST_CASE("npc crowd: a wreck draws a few from the side who look at it for a while; nobody is frightened", "[npc][crowd][horn]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(12);
    run(w, 60.0f);
    const glm::vec3 car(0.0f, 0.0f, 4.0f);
    w.set_bodies({ { 0x60000000u, car, true } });
    int most = 0; bool afraid = false;
    for (int i = 0; i < 90; ++i) {
        run(w, 1.0f);
        const auto c = w.crowd_count();
        most = std::max(most, c.gathering); afraid = afraid || c.fleeing + c.hiding > 0;
    }
    INFO(w.crowd_log());
    CHECK(most >= 1); CHECK(most <= npc::crowd::kWreckMax);
    CHECK_FALSE(afraid);
    w.set_bodies({});
    run(w, 1.0f);
    CHECK(w.crowd_count().gathering == 0);
    REQUIRE(w.sane());
}

TEST_CASE("npc crowd: a gun aimed at somebody frightens him; one behind him all the time is asked about, then left behind", "[npc][crowd][unease]") {
    auto world = [](npc::World& w) {
        REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
        w.set_road(ring_road());
        w.populate(12);
        run(w, 40.0f);
    };
    std::vector<npc::View> v;
    int tried = 0, frightened = 0;
    for (int who = 0; who < 40; ++who) {   // aimed at, from 9 m in front of him: each of them in a world of his own
        npc::World w; world(w);
        w.views(v);
        if (size_t(who) >= v.size()) break;
        if (v[size_t(who)].kind != npc::Kind::Person || v[size_t(who)].hidden || v[size_t(who)].pose == npc::Pose::Run || npc::dress_of(v[size_t(who)].look) == npc::Dress::Soldier) continue;
        ++tried;
        bool scared = false;
        for (int i = 0; i < 40 && !scared; ++i) {
            const npc::View p = v[size_t(who)];
            const glm::vec2 f(std::sin(p.yaw), -std::cos(p.yaw));
            w.set_presence({ { p.pos + 9.0f * glm::vec3(f.x, 0.0f, f.y), -f, { 0.0f, 0.0f }, true, true, -0.055f } });
            run(w, 0.1f); w.views(v);
            const auto m = npc::mood_of(v[size_t(who)].mood);
            scared = m == npc::Mood::Flee || m == npc::Mood::Hide;
        }
        frightened += scared;
        if (!scared) std::printf("[unease] view %d does not mind: pose %d mood %d at (%.1f, %.1f, %.1f)\n%s", who, int(v[size_t(who)].pose), int(v[size_t(who)].mood), double(v[size_t(who)].pos.x), double(v[size_t(who)].pos.y), double(v[size_t(who)].pos.z), w.crowd_log().c_str());
        if (tried > 1) continue;
        w.set_presence({});
        run(w, 240.0f);
        CHECK(w.crowd_count().fleeing + w.crowd_count().hiding == 0);
        REQUIRE(w.sane());
    }
    std::printf("[unease] %d of %d run or duck from a gun aimed at them\n", frightened, tried);
    REQUIRE(tried >= 4);
    CHECK(frightened == tried);
    {   // followed: whoever walks has a player three metres behind him, for as long as he walks
        npc::World w; world(w);
        int asked = 0, afraid = 0, who = -1; float line = 0.0f;
        for (int i = 0; i < 3000; ++i) {
            w.views(v);
            if (who >= 0 && (v[size_t(who)].pose != npc::Pose::Walk || v[size_t(who)].hidden) && v[size_t(who)].civic.line != 63 && npc::mood_of(v[size_t(who)].mood) == npc::Mood::Calm) who = -1;
            for (size_t k = 0; k < v.size() && who < 0; ++k)
                if (v[k].kind == npc::Kind::Person && !v[k].hidden && v[k].pose == npc::Pose::Walk && npc::dress_of(v[k].look) != npc::Dress::Soldier) who = int(k);
            if (who >= 0) {
                const npc::View& p = v[size_t(who)];
                const glm::vec2 f(std::sin(p.yaw), -std::cos(p.yaw));
                w.set_presence({ { p.pos - 3.0f * glm::vec3(f.x, 0.0f, f.y), f, 1.3f * f, false, false, 0.0f } });
                if (p.civic.line == 63) line += 0.1f;
            } else w.set_presence({});
            run(w, 0.1f);
            const auto c = w.crowd_count(); afraid = std::max(afraid, c.hiding);
        }
        const std::string log = w.crowd_log();
        for (size_t at = 0; (at = log.find("asks who follows", at)) != std::string::npos; ++at) ++asked;
        INFO(log);
        CHECK(asked >= 1);
        CHECK(line > 1.0f);
        CHECK(afraid == 0);
        REQUIRE(w.sane());
    }
}

TEST_CASE("npc people: who walks in the open hurries in the rain, not under a roof; a horn behind him makes him hurry too", "[npc][horn]") {
    auto fastest = [](float fair, bool roof, bool horn) {
        npc::World w;
        REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
        w.set_road(ring_road());
        w.set_fair_weather(fair);
        w.set_roofs([roof](glm::vec3) { return roof; });
        w.populate(12);
        run(w, 20.0f);
        float top = 0.0f; std::vector<npc::View> v;
        for (int i = 0; i < 700; ++i) {
            run(w, 0.1f);
            w.views(v);
            for (const npc::View& p : v) if (p.kind == npc::Kind::Person && !p.hidden && p.pose == npc::Pose::Walk && npc::dress_of(p.look) != npc::Dress::Soldier) {
                if (horn && i % 20 == 0) w.horn(p.pos + glm::vec3(0.0f, 0.0f, 3.0f), 0.0f);
                top = std::max(top, p.speed / npc::kPace[p.look % 8]);
            }
        }
        REQUIRE(w.sane());
        return top;
    };
    const float dry = fastest(1.0f, false, false), wet = fastest(0.0f, false, false), in = fastest(0.0f, true, false), honked = fastest(1.0f, false, true);
    INFO("dry " << dry << ", wet " << wet << ", under a roof " << in << ", a horn " << honked);
    CHECK(wet > dry * 1.12f);
    CHECK(in < dry * 1.05f);
    CHECK(honked > dry * 1.2f);
}

// A STEP'S SOUND PROBES ARE BOUNDED (2026-12-05): a probe is 0.07 - 0.13 ms of the frame thread; a bombing wave's
// blasts in one step asked 48 each and everyone who fled asked 4 more each - 25 - 33 ms frames at the station.
TEST_CASE("npc crowd: five blasts in one step ask at most the step's probes; the next step has its own", "[npc][crowd][stall]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(40);
    run(w, 30.0f);
    int probes = 0;
    w.set_hearing([&](glm::vec3, glm::vec3) { ++probes; return 6.0f; });
    for (int i = 0; i < 5; ++i) {
        npc::Threat t; t.pos = glm::vec3(-40.0f + 20.0f * float(i), 0.0f, 30.0f); t.kind = npc::ThreatKind::Blast; t.loud = npc::crowd::kShotDb + 20.0f;
        w.threat(t);
    }
    w.update(0.1f);
    INFO(w.crowd_log());
    CHECK(probes > 0);
    CHECK(probes <= 48);
    CHECK(w.crowd_count().fleeing + w.crowd_count().hiding > 0);
    probes = 0;
    npc::Threat t; t.pos = glm::vec3(0.0f, 0.0f, -30.0f); t.kind = npc::ThreatKind::Blast; t.loud = npc::crowd::kShotDb + 20.0f;
    w.threat(t);
    w.update(0.1f);
    CHECK(probes > 0);
    CHECK(probes <= 48);
    REQUIRE(w.sane());
}

// NOBODY IS AFRAID FOR EVER (the owner, 2026-12-01): a weak noise heard again and again does not climb to
// panic or hold the fear up; a burst holds it for a while only; afraid long with nothing close: worn out.
TEST_CASE("crowd rules: far noise again and again is got used to; nobody is afraid for ever", "[npc][crowd]") {
    using namespace npc::crowd;
    float f = 0.0f;
    for (int k = 0; k < 500; ++k) f = add_fear(f, 0.3f);           // (a far gun, a crash on the road, over and over)
    REQUIRE(f < kHide);
    REQUIRE_FALSE(rearms(0.9f, 0.3f));
    REQUIRE(rearms(0.9f, 0.95f));
    REQUIRE(rearms(1.0f, kFlee));                                  // (close shots hold it while they go on)
    REQUIRE_FALSE(rearms(0.6f, 0.44f));                            // (flak in the sky over somebody already afraid)
    REQUIRE(worn_out(kFearMax + 1.0f, kCloseQuiet + 1.0f));
    REQUIRE_FALSE(worn_out(kFearMax + 1.0f, 5.0f));                 // (still being shot at, near)
    REQUIRE_FALSE(worn_out(30.0f, 1e9f));
    REQUIRE(fear_of(npc::ThreatKind::Blast, kBlastDb, 1500.0f, 0.0f) < kHide);          // (a bomb 1.5 km off: look up)
    REQUIRE(fear_of(npc::ThreatKind::Blast, kBlastDb, 200.0f, 0.0f) >= kFlee);         // (200 m: run)
}

TEST_CASE("npc crowd: ten minutes - shots early, then far shots, a gun that keeps firing far off and flak in the sky: all calm 3 min after the last close shot", "[npc][crowd]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.set_ground([](float, float) { return 0.0f; }, [](float, float) { return true; });
    w.populate(7);
    run(w, 60.0f);
    auto shoot = [&](glm::vec3 p, npc::ThreatKind k, float db) { npc::Threat t; t.pos = p; t.kind = k; t.loud = db; w.threat(t); };
    for (int k = 0; k < 5; ++k) { shoot(glm::vec3(-6.0f, 0.0f, 4.0f), npc::ThreatKind::Shot, npc::crowd::kShotDb); run(w, 3.0f); }      // (close shots, a few seconds apart)
    REQUIRE(w.crowd_count().fleeing + w.crowd_count().hiding >= 3);
    // then ten minutes of noise that is not close: a gun 400 m off firing in bursts all the time, flak 300 m up,
    // a crash on the road now and then
    int worst_after = 0;
    for (int s = 0; s < 600; ++s) {
        if (s % 2 == 0) shoot(glm::vec3(400.0f, 0.0f, -50.0f), npc::ThreatKind::Shot, npc::crowd::kShotDb);
        if (s % 7 == 0) shoot(glm::vec3(100.0f, 300.0f, 200.0f), npc::ThreatKind::Blast, npc::crowd::kBlastDb);
        if (s % 23 == 0) shoot(glm::vec3(60.0f, 0.0f, 0.0f), npc::ThreatKind::Crash, npc::crowd::kCrashDb);
        run(w, 1.0f);
        if (s >= 180) { const npc::World::CrowdCount c = w.crowd_count(); worst_after = std::max(worst_after, c.fleeing + c.hiding + c.alert); }
    }
    INFO(w.crowd_log());
    REQUIRE(worst_after == 0);
    REQUIRE(w.sane());
}

TEST_CASE("npc: a car's paint finish comes from its look, a third of the sports cars matte", "[npc][carpaint]") {
    int matte_sport = 0, matte_other = 0, metallic = 0, n_sport = 0, n_other = 0;
    std::vector<glm::vec3> matte;
    for (int slot = 0; slot < 21; ++slot)
        for (int k = 0; k < npc::kCarKinds; ++k) {
            const uint8_t look = uint8_t(slot * npc::kCarKinds + k);
            REQUIRE(npc::car_kind(look) == k);
            const npc::PaintFinish f = npc::car_finish(look);
            if (k == npc::kTipper) { REQUIRE(f == npc::kFinishWork); continue; }
            if (k == npc::kAmbulance || k == npc::kBus) { REQUIRE(f == npc::kFinishGloss); continue; }
            if (!(k == npc::kTruck && slot == npc::kTowSlot))            // (2026-12-05: the recovery trucks' livery - car_look never gives it)
                REQUIRE(npc::car_finish(npc::car_look(k, look)) == f);   // (kept when the kind is set again)
            const bool sport = k == npc::kSportsCar || k == npc::kRoadster;
            (sport ? n_sport : n_other) += 1;
            if (f == npc::kFinishMatte) {
                (sport ? matte_sport : matte_other) += 1;
                const auto tint=car_colour::road(look);
                if (sport && std::find(matte.begin(),matte.end(),tint)==matte.end()) matte.push_back(tint);
            }
            if (f == npc::kFinishMetallic) ++metallic;
        }
    REQUIRE(matte_sport * 3 == n_sport);                     // 7 of 21
    REQUIRE(matte_other * 7 == n_other);                     // 3 of 21
    REQUIRE(metallic > 0);
    REQUIRE(matte.size()>=7);
}

TEST_CASE("Road colours use every traffic slot and survive taking the car", "[carpaint][vehicles]") {
    std::vector<glm::vec3> fleet;
    for (int kind=0;kind<=npc::kTruck;++kind) {
        std::vector<glm::vec3> row;
        for (int slot=0;slot<21;++slot) {
            const auto look=uint8_t(slot*npc::kCarKinds+kind);
            if (look==npc::kTowLook) continue;
            CAPTURE(kind,slot);
            const auto tint=car_colour::road(look);
            CHECK(std::min({tint.r,tint.g,tint.b})>.005f);
            CHECK(std::max({tint.r,tint.g,tint.b})<.85f);
            CHECK(std::find(row.begin(),row.end(),tint)==row.end());
            row.push_back(tint);
            if (std::find(fleet.begin(),fleet.end(),tint)==fleet.end()) fleet.push_back(tint);
            const auto taken=npc::car_model_look(npc::car_show_kind(look),look);
            CHECK(car_colour::road(npc::car_look(kind,taken))==tint);
        }
    }
    CHECK(fleet.size()>=45);
    const glm::vec3 original{.20f,.21f,.23f};
    const car_colour::Factory repainted{original,car_colour::titanium};
    CHECK(repainted.key==original);
    CHECK(repainted.tint==car_colour::titanium);
    const car_colour::Factory livery{original};
    CHECK(livery.tint==livery.key);
}

// HOW PEOPLE CHANGE WHAT THEY DO (2026-12-02, the owner: "sometimes somebody sits down twice, or moves
// erratically"). The real station and the pavilion for 40 minutes: every change of pose and act each
// person makes, counted. A RE-SIT is getting up from a seat and sitting down on the same seat again
// within 20 s (up only to go straight back down: the "sat down twice"); a RESTART is an act begun again
// before it was finished; a FLICKER is a pose left again within half a second of taking it (a walk of a
// step between two stands, a stand of a step in a walk).
namespace {
struct ChangeCount {
    int people_minutes = 0, changes = 0, sit_downs = 0, stand_ups = 0, resits = 0, restarts = 0, flickers = 0, seat_switch = 0;
};
ChangeCount count_changes(npc::World& w, float seconds) {
    ChangeCount c;
    const size_t n = w.state().size();
    std::vector<npc::View> prev = w.state();
    std::vector<float> pose_since(n, 0.0f), up_at(n, -1e9f);
    std::vector<glm::vec3> up_aim(n, glm::vec3(0.0f));
    float person_s = 0.0f;
    const int steps = int(seconds / npc::kStep);
    for (int s = 1; s <= steps; ++s) {
        w.update(npc::kStep);
        const float t = float(s) * npc::kStep;
        const std::vector<npc::View>& now = w.state();
        for (size_t i = 0; i < std::min(n, now.size()); ++i) {
            const npc::View& p = prev[i]; const npc::View& v = now[i];
            if (v.kind != npc::Kind::Person || v.hidden || p.hidden) { pose_since[i] = t; continue; }
            person_s += npc::kStep;
            if (v.pose != p.pose) {
                ++c.changes;
                const bool still = (p.pose == npc::Pose::Stand || p.pose == npc::Pose::Walk) && (v.pose == npc::Pose::Stand || v.pose == npc::Pose::Walk);
                if (still && t - pose_since[i] < 0.5f) ++c.flickers;
                pose_since[i] = t;
            }
            if (v.act != p.act) {
                ++c.changes;
                if (v.act == npc::Act::SitDown) {
                    ++c.sit_downs;
                    if (t - up_at[i] < 20.0f && glm::distance(v.aim, up_aim[i]) < 0.5f) ++c.resits;
                }
                if (v.act == npc::Act::StandUp) { ++c.stand_ups; up_at[i] = t; up_aim[i] = v.aim; }
            } else if (v.act != npc::Act::None && v.act_t + 1e-4f < p.act_t) ++c.restarts;
            if (v.pose == npc::Pose::Sit && p.pose == npc::Pose::Sit && v.act == npc::Act::None && p.act == npc::Act::None && glm::distance(v.pos, p.pos) > 0.3f) ++c.seat_switch;
        }
        prev = now;
    }
    c.people_minutes = int(person_s / 60.0f);
    return c;
}
}  // namespace

TEST_CASE("Pad beacons accelerate at ignition and extinguish after ascent", "[rocket][pad_clearance]") {
    using launch_alarm::pulse;
    CHECK(pulse(0,0,0,false,0)==0);
    CHECK(pulse(1,10,0,false,0)>.95f);
    CHECK(pulse(1,9.5f,0,false,0)<.1f);
    CHECK(pulse(1,2.5f,0,false,0)>.95f);
    CHECK(pulse(1,3,0,true,.5f)<.1f);
    CHECK(pulse(2,0,1,false,0)>.95f);
    CHECK(pulse(2,0,12,false,0)==0);
    CHECK(pulse(3,0,1,false,0)==0);
}

TEST_CASE("Ignition waits for clearance and a peer respects the shared hold", "[rocket][pad_clearance]") {
    float count=10;
    bool hold=false, blocked=true;
    int probes=0;
    auto advance=[&](float dt,bool owner=true) {
        return launch_alarm::advance(count,hold,dt,owner,[&]{++probes;return blocked;});
    };
    CHECK_FALSE(advance(6.95f));
    CHECK(probes==0);
    CHECK(advance(.1f));
    REQUIRE(hold);
    CHECK(count==3);
    CHECK_FALSE(advance(.5f));
    blocked=false;
    CHECK_FALSE(advance(.1f,false));
    CHECK(count==3);
    CHECK(advance(.1f));
    CHECK_FALSE(hold);
    CHECK(count<3);
    CHECK(probes==3);
}

TEST_CASE("An apron loaded during ascent is already clear", "[npc][rocket][pad_clearance]") {
    const glm::vec3 centre(1500,36,830);
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/launch_site/site.nav",centre));
    w.set_road(ring_road());
    w.populate(20261125u,0);
    server::LaunchPad launch;
    launch.receive(w,2,1.5f);
    w.set_eyes({centre});
    for (int step=0;step<12;++step) {
        w.update(npc::kStep);
        CHECK(w.launch_clear());
    }
    int at_edge=0;
    for (const auto& v:w.state()) {
        const auto& pad=w.launch_pad();
        if (v.kind!=npc::Kind::Person || v.hidden || !pad.contains(v.pos)) continue;
        CHECK(npc::PadClearance::extent(pad.local(v.pos))>65.f);
        ++at_edge;
    }
    CHECK(at_edge>20);
    launch.step(w,11.f);
    CHECK_FALSE(w.launch_pad().active);
}

TEST_CASE("Launch crew and visitors leave the mount, watch at the edge and resume work", "[npc][rocket][pad_clearance]") {
    const glm::vec3 centre(1500,36,830);
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/office/office.nav",centre+glm::vec3(0,0,-86)));
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/launch_site/site.nav",centre));
    w.set_road(ring_road());
    w.populate(20261124u,0);
    w.set_eyes({centre+glm::vec3(-90,2,0)});
    for (int i=0;i<20;++i) w.update(npc::kStep);
    auto& pad=w.launch_pad();
    server::LaunchPad launch;
    launch.receive(w,1,10);
    REQUIRE(pad.active);
    REQUIRE(pad.boxes.size()>50);
    CHECK_FALSE(w.launch_clear());
    std::vector<size_t> people;
    for (size_t i=0;i<w.state().size();++i) {
        const auto& v=w.state()[i];
        if (v.kind==npc::Kind::Person && !v.hidden && pad.contains(v.pos)) people.push_back(i);
    }
    REQUIRE(people.size()>20);
    int clear_at=0, running=0;
    for (int step=1;step<=220;++step) {
        const auto prior=w.state();
        w.update(npc::kStep);
        if (!clear_at && w.launch_clear()) clear_at=step;
        if (step>=70) REQUIRE(w.launch_clear());
        for (auto i:people) {
            const auto& v=w.state()[i];
            const auto p=pad.local(v.pos);
            CAPTURE(step,i,p.x,p.y);
            REQUIRE_FALSE(v.hidden);
            REQUIRE(glm::distance(v.pos,prior[i].pos)<1.25f);
            REQUIRE(pad.clear(pad.local(prior[i].pos),p));
            if (step==20 && v.pose==npc::Pose::Run) ++running;
            if (step==220) {
                CHECK(npc::PadClearance::extent(p)>65.f);
                CHECK(v.pose==npc::Pose::Stand);
            }
        }
    }
    std::printf("[pad] %zu on apron, %d running, core clear after %.1f s\n",people.size(),running,clear_at*.1);
    CHECK(running>10);
    CHECK(clear_at>0);
    launch.receive(w,2,11.9f);
    launch.step(w,.2f);
    REQUIRE_FALSE(pad.active);
    for (int i=0;i<80;++i) w.update(npc::kStep);
    CHECK(std::any_of(people.begin(),people.end(),[&](size_t i) {return w.state()[i].pose==npc::Pose::Walk;}));
    CHECK(w.sane());
}

TEST_CASE("npc: the station's and the pavilion's people change what they do as one committed step - nobody gets up to sit straight down again", "[npc][transitions]") {
    npc::World w;
    REQUIRE(w.load_site(VIBE_SOURCE_DIR "/levels/city/places/service_station/gasstation.nav", glm::vec3(0.0f)));
    const glm::vec3 office(600.0f, 0.0f, 0.0f);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/office/office.nav", office));
    w.set_road(ring_road());
    w.populate(20261124u);
    w.set_eyes({ office, glm::vec3(0.0f) });
    const ChangeCount c = count_changes(w, 40.0f * 60.0f);
    const float pm = float(std::max(c.people_minutes, 1));
    std::printf("[transitions] %d person-minutes: %.2f changes a person-minute, %d sit-downs, %d stand-ups, %d re-sits, %d acts restarted, %d stand/walk flickers, %d seat jumps\n",
                c.people_minutes, double(float(c.changes) / pm), c.sit_downs, c.stand_ups, c.resits, c.restarts, c.flickers, c.seat_switch);
    REQUIRE(c.sit_downs > 20);
    REQUIRE(c.resits == 0);
    REQUIRE(c.restarts == 0);
    REQUIRE(c.seat_switch == 0);
    REQUIRE(w.sane());
}

TEST_CASE("server: a crater that takes the whole road - the road is closed in every lane it blocks, the queue drains and stays away, and it opens again when the hole is gone", "[npc][commute][hole][plan][closed]") {
    npc::World w;
    commute_world(w, 20, 0);
    server::World sw;
    server::Server srv(sw);
    srv.attach(&w);
    const npc::Road r = ring_road();
    glm::vec3 hp; glm::vec2 hd;
    r.at(300.0f, hp, hd);
    const glm::vec2 rt(-hd.y, hd.x);
    const float yaw = std::atan2(hd.x, -hd.y);
    npc::Obstacle hole; hole.id = 80001u; hole.pos = hp; hole.half_w = hole.half_l = 9.0f; hole.hole = true; hole.yaw = yaw;
    std::vector<npc::VBox> boxes;
    boxes.push_back(npc::vs_box(npc::vs_key(npc::VSys::Hazard, 1u), hp, yaw, 8.5f, 8.5f, 0.0f, npc::kVsParked));
    std::vector<npc::Obstacle> obs{ hole };
    w.set_solid([](glm::vec3, float) { return true; });    // (nothing off the asphalt: no way round over the field)
    auto standing = [&]() {
        int st = 0;
        const std::vector<npc::View>& v = w.state();
        for (size_t i = size_t(npc::kMaxAgents); i < v.size(); ++i) if (v[i].kind == npc::Kind::Car && !v[i].hidden && std::abs(v[i].speed) < 0.2f && glm::distance(glm::vec2(v[i].pos.x, v[i].pos.z), glm::vec2(hp.x, hp.z)) < 80.0f) ++st;
        return st;
    };
    std::string log; int most = 0, late = 0, closed_most = 0;
    for (float t = 0.0f; t < 900.0f; t += 0.05f) {
        for (const npc::VBox& b : boxes) srv.space().put(b);
        srv.set_obstacles(obs);
        srv.step(0.05f);
        log += w.commute_log();
        const int st = standing();
        most = std::max(most, st);
        if (t > 720.0f) late = std::max(late, st);
        closed_most = std::max(closed_most, w.roads_closed());
    }
    INFO(w.commute_census());
    INFO(log.substr(0, 5000));
    INFO("most standing within 80 m of it " << most << ", in the last three minutes " << late << "; lanes closed " << closed_most);
    REQUIRE(log.find("road closed") != std::string::npos);
    REQUIRE(closed_most >= 1);
    REQUIRE(late <= 1);                                              // the queue is gone, and nobody new drives up to it
    // the hole is filled: open again, and they drive past where it was
    for (const npc::VBox& b : boxes) srv.space().drop(b.key);
    float nearest = 1e9f;
    for (float t = 0.0f; t < 900.0f; t += 0.05f) {
        srv.set_obstacles({});
        srv.step(0.05f);
        log += w.commute_log();
        nearest = std::min(nearest, commuters_near(w, hp));
    }
    INFO("after it was filled: nearest " << nearest << " m, lanes closed " << w.roads_closed());
    REQUIRE(w.roads_closed() == 0);
    REQUIRE(log.find("road open again") != std::string::npos);
    REQUIRE(nearest < 6.0f);                                         // somebody drove over the place again
    REQUIRE(w.sane());
}

TEST_CASE("npc: a commuter's car struck by a crash is pushed aside and turned, its driver stops, then it finds its way on", "[npc][commute][push]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    commute_world(w, 12);
    // one that drives on the course
    int id = -1;
    for (float t = 0.0f; t < 600.0f && id < 0; t += 0.05f) {
        w.update(0.05f);
        const std::vector<npc::View>& v = w.state();
        for (size_t i = size_t(npc::kMaxAgents); i < v.size(); i += 2) if (v[i].kind == npc::Kind::Car && !v[i].hidden && v[i].speed > 12.0f) { id = int(i); break; }
    }
    REQUIRE(id >= npc::kMaxAgents);
    const npc::View before = w.state()[size_t(id)];
    const glm::vec2 f(std::sin(before.yaw), -std::cos(before.yaw)), side(-f.y, f.x);
    REQUIRE_FALSE(w.push_car(id + 1, glm::vec3(side.x, 0.0f, side.y) * 4.0f, 0.5f));      // (the person's number: not a car)
    REQUIRE(w.push_car(id, glm::vec3(-side.x, 0.0f, -side.y) * 4.0f, 1.2f));                // (a blow from its right: 4 m/s to the left, and a turn)
    float most_side = 0.0f, most_turn = 0.0f, least_v = 1e9f; bool stood = false;
    for (float t = 0.0f; t < 4.0f; t += 0.05f) {
        w.update(0.05f);
        const npc::View& n = w.state()[size_t(id)];
        most_side = std::max(most_side, std::abs(glm::dot(glm::vec2(n.pos.x - before.pos.x, n.pos.z - before.pos.z), side)));
        most_turn = std::max(most_turn, std::abs(std::remainder(n.yaw - before.yaw, 6.2831853f)));
        least_v = std::min(least_v, std::abs(n.speed));
        if (std::abs(n.speed) < 0.05f) stood = true;
    }
    INFO("pushed " << most_side << " m aside, turned " << most_turn << " rad, slowest " << least_v << " m/s");
    REQUIRE(most_side > 0.5f);
    REQUIRE(most_turn > 0.1f);
    REQUIRE(stood);                                          // its driver stood on the brake
    // ... and later it drives again
    const glm::vec3 where = w.state()[size_t(id)].pos;
    float went = 0.0f;
    std::string log;
    for (float t = 0.0f; t < 120.0f; t += 0.05f) { w.update(0.05f); log += w.commute_log(); const npc::View& n = w.state()[size_t(id)]; if (!n.hidden) went = std::max(went, glm::distance(n.pos, where)); }
    INFO(log.substr(0, 3000));
    REQUIRE(log.find("was struck") != std::string::npos);
    REQUIRE(went > 30.0f);
    REQUIRE(w.sane());
    // a blow of 20 m/s: a wreck where it stops
    int id2 = -1;
    { const std::vector<npc::View>& v = w.state(); for (size_t i = size_t(npc::kMaxAgents); i < v.size(); i += 2) if (int(i) != id && v[i].kind == npc::Kind::Car && !v[i].hidden && v[i].speed > 8.0f) { id2 = int(i); break; } }
    if (id2 >= 0) {
        const npc::View b2 = w.state()[size_t(id2)];
        REQUIRE(w.push_car(id2, glm::vec3(std::cos(b2.yaw), 0.0f, std::sin(b2.yaw)) * 20.0f, 0.0f));
        for (float t = 0.0f; t < 30.0f; t += 0.05f) w.update(0.05f);
        REQUIRE(std::abs(w.state()[size_t(id2)].speed) < 0.05f);
    }
}

// 2026-12-04, the owner: "a car parked with dozens of people inside". Somebody the views show IN a car can be
// shot (the renderer draws a body in the seat, and makes a fallen body of it when it is hit): the world must let
// him go then, whatever his car is doing - driving, standing at home's garage in sight, waiting in its bay for
// a closed road to open. A refusal left him in the seat: drawn again the next frame, a body more with every shot.
TEST_CASE("npc: whoever the views show in a car can be shot - in a car that stands too; nobody is left in the seat", "[npc][commute][seat]") {
    npc::World w;
    commute_world(w, 24);
    glm::vec3 home; glm::vec2 d;
    { const npc::Road r = ring_road(); r.at(500.0f, home, d); }
    int standing = 0, driving = 0;
    for (int i = 0; i < 10 * 1500; ++i) {
        w.set_eyes({ home });                       // (somebody watches the way home: a car come home stands there)
        w.update(npc::kStep);
        if (i % 50) continue;
        const std::vector<npc::View>& v = w.state();
        for (size_t k = 0; k < v.size(); ++k) {
            const npc::View p = v[k];
            if (p.kind != npc::Kind::Person || !p.hidden || p.car == npc::kNoCar || size_t(p.car) >= v.size()) continue;
            const bool stands = v[p.car].pose == npc::Pose::Park;
            if (!stands && (driving >= 3 || k < size_t(npc::kMaxAgents))) continue;      // (a few of those who drive; every one who stands)
            INFO("person " << k << " in car " << p.car << " (" << (stands ? "standing" : "driving") << ") at step " << i);
            REQUIRE(w.kill(int(k)));
            REQUIRE(w.state()[k].car == npc::kNoCar);       // not in the seat any more
            REQUIRE_FALSE(w.kill(int(k)));
            ++(stands ? standing : driving);
            break;
        }
    }
    INFO("shot in a standing car " << standing << ", in a driving car " << driving);
    REQUIRE(standing >= 1);
    REQUIRE(w.sane());
}

TEST_CASE("Gannet Rock wakes its eleven armed posts together and releases them at distance", "[npc][gannet]") {
    npc::World w;
    const glm::vec3 at(3500,22.2f,830);
    REQUIRE(w.load_site_text(kSite, glm::vec3(0)));
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/gannet/gannet.nav", at));
    w.populate(71);
    w.set_eyes({ at + glm::vec3(-44,1,0) });
    run(w, 2.f);
    int quay = 0, estate = 0;
    for (const npc::View& v : w.state()) {
        if (v.hidden || glm::distance(v.pos,at)>120.f) continue;
        REQUIRE(npc::role_of(v).armed);
        CHECK(v.style == npc::kStyleGuard);
        if (v.pos.y < 30.f) ++quay;
        else ++estate;
    }
    CHECK(quay == 4);
    CHECK(estate == 7);
    w.set_eyes({ glm::vec3(0) });
    run(w, 2.f);
    CHECK(w.census().asleep == 11);
}

TEST_CASE("npc: who is armed - the guards at their posts and the soldiers on the run, from what every machine has", "[npc][guard]") {
    // (2026-12-09, agent cast2: npc.h ARMED GUARDS - role_of reads Kind, pose, the look's dress and the crowd's mood: no byte on the wire)
    using namespace vibe::npc;
    View v; v.kind = Kind::Person; v.look = uint8_t(uint8_t(Dress::Soldier) << 4); v.pose = Pose::Stand; v.style = kStyleGuard;
    CHECK(role_of(v).role == NpcRole::Guard);
    CHECK(role_of(v).armed);
    v.pose = Pose::Walk;                                   // (on his way to his post)
    CHECK(role_of(v).role == NpcRole::Guard);
    v.pose = Pose::Run;
    CHECK(role_of(v).role == NpcRole::Patrol);
    CHECK(role_of(v).armed);
    v.mood = uint8_t(Mood::Flee);
    CHECK_FALSE(role_of(v).armed);
    v.mood = 0; v.look = uint8_t(uint8_t(Dress::Garrison) << 4);
    CHECK(role_of(v).role == NpcRole::None);
    CHECK_FALSE(role_of(v).armed);
    v.kind = Kind::Car; v.look = uint8_t(uint8_t(Dress::Soldier) << 4);
    CHECK(role_of(v).role == NpcRole::None);
    // a police officer: the garrison's dress with both bits
    CHECK(is_police(uint8_t((uint8_t(Dress::Garrison) << 4) | kLookPolice)));
    CHECK_FALSE(is_police(uint8_t((uint8_t(Dress::Garrison) << 4) | 0x80)));
    CHECK_FALSE(is_police(uint8_t((uint8_t(Dress::Civilian) << 4) | kLookPolice)));
}

// (2026-12-10, agent "cops"; the owner: "some police men are dressed as civilians") The driver drawn for a car's view is made
// from the car's look byte. Police reserves in military vehicles wear full kit.
TEST_CASE("npc: patrol and military drivers wear the correct uniforms", "[npc][police]") {
    using namespace npc;
    for (int b = 0; b < 256; ++b) {
        for (uint8_t flags : {kCarPolice,uint8_t(kCarPolice | kCarSiren)}) {
            const auto driver=driver_look(uint8_t(b),flags);
            if (b==kMilitaryLook || b==kArmourLook) CHECK(dress_of(driver)==Dress::Soldier);
            else CHECK(is_police(driver));
        }
        CHECK(driver_look(uint8_t(b), 0) == uint8_t(b));
        CHECK(driver_look(uint8_t(b), kCarBus) == uint8_t(b));
    }
    // and nobody made by a role other than the police cars' officers is one (dressed() clears the pair)
    for (int b = 0; b < 256; ++b) for (int r = 0; r <= int(Shopper); ++r) CHECK_FALSE(is_police(dressed(uint8_t(b), Role(r))));
    // A PILOT (2026-12-10, agent kit): the airfield's pilots and nobody else (a police officer is none)
    for (int b = 0; b < 256; ++b) for (int r = 0; r <= int(Shopper); ++r) CHECK(is_pilot(dressed(uint8_t(b), Role(r))) == (Role(r) == Pilot));
    CHECK_FALSE(is_pilot(uint8_t((uint8_t(Dress::Garrison) << 4) | kLookPolice)));
}

// (2026-12-10, agent "castfix"; the owner's tour: "clerks and food-court staff have no staff clothes") A shop's clerk is told
// from every other office person by the look byte: both staff bits on Dress::Office, and nobody else has them.
TEST_CASE("npc: the shops' staff are told by the look byte, nobody else is", "[npc][police]") {
    using namespace npc;
    for (int b = 0; b < 256; ++b) {
        CHECK(is_shop_staff(dressed(uint8_t(b), Clerk)));
        CHECK_FALSE(is_police(dressed(uint8_t(b), Clerk)));
        CHECK(is_shop_staff(dressed(uint8_t(b), Cashier)));      // (the station's shop: its cashier wears the staff's clothes too, 2026-12-26)
        for (int r = 0; r <= int(Shopper); ++r) if (Role(r) != Clerk && Role(r) != Cashier) CHECK_FALSE(is_shop_staff(dressed(uint8_t(b), Role(r))));
    }
}

// THE SHOPPING CENTRE'S PEOPLE (2026-12-10, agent mall2): the package's own nav (tools/mall/make_mall.py) as an added
// site - a clerk on every till, its shoppers spread over the shops, all of them inside the building, going from goods to
// goods, into queues and onto seats; nobody out of the world's table.
TEST_CASE("npc: the shopping centre's clerks stay at their tills, its shoppers go from shop to shop inside the building", "[npc][mall]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    const glm::vec3 at(900.0f, 0.0f, 0.0f);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/mall/mall.nav", at));
    int clerk_spots = 0;
    {
        std::ifstream f(VIBE_SOURCE_DIR "/levels/city/places/mall/mall.nav");
        std::string line;
        while (std::getline(f, line)) if (line.rfind("spot clerk ", 0) == 0) ++clerk_spots;
    }
    REQUIRE(clerk_spots >= 15);
    npc::World plain;
    REQUIRE(plain.load_site_text(kSite, glm::vec3(0.0f)));
    plain.set_road(ring_road());
    plain.populate(7); w.populate(7);
    const int n0 = plain.agent_count(), n1 = w.agent_count();
    // (a clerk a till, 28 shoppers, and those who stand talking on its "group" spots: every one but each third three)
    int groups = 0;
    {
        std::ifstream f(VIBE_SOURCE_DIR "/levels/city/places/mall/mall.nav");
        std::string line;
        while (std::getline(f, line)) if (line.rfind("spot group ", 0) == 0) ++groups;
    }
    int talkers = 0;
    for (int i = 0; i < groups; ++i) talkers += (i / 3 != 2) ? 1 : 0;
    REQUIRE(n1 == n0 + clerk_spots + 28 + talkers);
    // the first site's people are where they were without the centre (its chairs and benches are not the station's)
    for (int i = 0; i < n0; ++i) REQUIRE(plain.state()[size_t(i)].kind == w.state()[size_t(i)].kind);
    for (int i = 0; i < n0; ++i) REQUIRE(glm::distance(plain.state()[size_t(i)].pos, w.state()[size_t(i)].pos) < 1e-3f);
    REQUIRE(n1 <= npc::kMaxAgents);
    w.set_eyes({ at + glm::vec3(0.0f, 1.7f, -30.0f) });      // (in the building: north of the origin since 2026-12-11)
    // (the building in the game's frame from the plot's origin: x -60 .. 60, z -72 .. -8 - make_mall.py BX0 .. BY1, the front looking
    //  south since 2026-12-11 - and the plaza before its doors)
    auto inside = [&](glm::vec3 p) { return p.x > at.x - 60.5f && p.x < at.x + 60.5f && p.z > at.z - 72.5f && p.z < at.z + 12.0f; };
    int at_till = 0, walked = 0, sat = 0, queued = 0;
    for (int s = 0; s < 600; ++s) {
        run(w, 1.0f);
        int till_now = 0;
        for (int i = n0; i < n1; ++i) {
            const npc::View& v = w.state()[size_t(i)];
            REQUIRE(!v.hidden);
            REQUIRE(inside(v.pos));
            if (v.pose == npc::Pose::Stand && v.style == 12) ++till_now;
            walked += v.pose == npc::Pose::Walk ? 1 : 0;
            sat += v.pose == npc::Pose::Sit ? 1 : 0;
            queued += (v.pose == npc::Pose::Stand && v.style == 0) ? 1 : 0;
        }
        at_till = std::max(at_till, till_now);
        if (s % 60 == 0) REQUIRE(w.sane());
    }
    std::printf("[mall] %d clerks' spots, %d agents of the site; at most %d at the tills at once; %d walking, %d seated, %d queueing person-seconds\n",
                clerk_spots, n1 - n0, at_till, walked, sat, queued);
    REQUIRE(at_till >= clerk_spots * 2 / 3);
    REQUIRE(walked > 1000);
    REQUIRE(sat > 0);
    REQUIRE(queued > 0);
}

TEST_CASE("npc: somebody shot while a fight has him is let go by it - later somebody new is there", "[npc][fight]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(11);
    run(w, 120.0f);
    std::vector<npc::View> v;
    w.views(v);
    int on_foot = 0;
    std::vector<int> shot;
    for (const npc::View& p : v) {
        if (p.kind != npc::Kind::Person || p.hidden) continue;
        ++on_foot;
        if (shot.size() < 4 && w.fight(int(p.id), true, p.pos + glm::vec3(30.0f, 0.0f, 0.0f), 3.0f)) shot.push_back(int(p.id));
    }
    REQUIRE(shot.size() == 4);
    run(w, 1.0f);
    for (int id : shot) { REQUIRE(w.kill(id)); w.fight(id, false); w.hold(id, false); }      // (as wanted_world does: let go after he fell)
    run(w, 1.0f);
    w.views(v);
    for (int id : shot) REQUIRE(v[size_t(id)].hidden);
    std::vector<bool> back(shot.size(), false);        // (each of them: somebody new seen in that place of the list)
    for (int t = 0; t < 30; ++t) {
        run(w, 10.0f);
        for (size_t k = 0; k < shot.size(); ++k) if (!w.state()[size_t(shot[k])].hidden) back[k] = true;
    }
    REQUIRE(w.sane());
    for (size_t k = 0; k < shot.size(); ++k) REQUIRE(back[k]);
    REQUIRE(on_foot >= 4);
}

TEST_CASE("npc traffic: a police car whose driver was shot is a dead unit - it answers no call", "[npc][traffic][police]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    run(w, 5.0f);
    std::vector<npc::World::PoliceUnit> u;
    w.police_units(u);
    REQUIRE(!u.empty());
    for (const auto& x : u) REQUIRE_FALSE(x.dead);
    int shot = -1;
    for (const auto& x : u) if (shot < 0 && w.kill(x.id)) shot = x.id;      // (the driver, by the car's number)
    REQUIRE(shot >= 0);
    w.police_units(u);
    for (const auto& x : u) REQUIRE(x.dead == (x.id == shot));
    for (const auto& x : u) if (x.id == shot) REQUIRE_FALSE(x.able);
}

// 2026-12-10, ROOM FOR A TALK AT THE BAR (npc.h keep_stools): a guest on a stool beside the player sat in his arm in
// the talk's reverse shot. While the stools round a place are kept, whoever sits there gets up and nobody takes one.
TEST_CASE("npc: a kept stool - who sits on it gets up, nobody sits there until it is let go", "[npc][talk]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(7);
    const glm::vec3 stool(-15.0f, 0.8f, 11.0f);
    auto on_stool = [&]() { for (const npc::View& v : w.state()) if (v.kind == npc::Kind::Person && !v.hidden && v.pose == npc::Pose::Sit && glm::distance(v.pos, stool) < 0.4f) return true; return false; };
    float t = 0.0f;
    for (; t < 3600.0f && !on_stool(); t += 0.05f) w.update(0.05f);
    REQUIRE(on_stool());                                    // (somebody took the stool)
    // the player stops beside it: kept every frame
    const glm::vec3 feet = stool + glm::vec3(0.6f, -0.8f, 0.5f);
    CHECK(w.keep_stools(feet, 1.35f) == 1);                 // (he is asked to leave it)
    float up_after = -1.0f;
    for (float s = 0.0f; s < 600.0f; s += 0.05f) {
        w.keep_stools(feet, 1.35f);
        w.update(0.05f);
        if (up_after < 0.0f && !on_stool()) up_after = s;
        if (up_after >= 0.0f) REQUIRE_FALSE(on_stool());    // (and nobody sits there while it is kept)
        REQUIRE(w.sane());
    }
    std::printf("kept stool: the guest was off it %.1f s after the player stopped beside it\n", double(up_after));
    CHECK(up_after >= 0.0f);
    CHECK(up_after < 12.0f);
    // let go: it is a seat like any other again
    w.keep_stools(feet, 0.0f);
    for (t = 0.0f; t < 3600.0f && !on_stool(); t += 0.05f) w.update(0.05f);
    CHECK(on_stool());
}

TEST_CASE("A hiker goes around the player on open ground", "[npc][walkpath]") {
    const bool jogger = GENERATE(false, true);       // (npc/pastime.h: two hikers in seven run)
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_ground([](float,float){return 61.f;},[](float,float){return true;});
    w.set_time_of_day(14.f);
    w.populate(10,0);
    w.set_eyes({{695.f,62.f,-329.f}});
    run(w,2.f);
    int id=-1;
    for (int wait=0; wait<120 && id<0; ++wait) {      // (he may be having a rest)
        for (const auto& person:w.state())
            if (!person.hidden && person.kind==npc::Kind::Person && person.pos.y>60 &&
                (person.look%7u<2u)==jogger && person.speed>.7f) { id=person.id; break; }
        if (id<0) run(w,.5f);
    }
    REQUIRE(id>=0);
    w.set_eyes({w.state()[id].pos+glm::vec3(0,1,0)});
    run(w,1.f);
    // (head on: placed once he goes straight - a runner still turning misses the player without having to go round)
    for (int tick=0, straight=0; tick<900 && straight<8; ++tick) {
        const float yaw=w.state()[id].yaw;
        w.update(npc::kStep);
        straight=w.state()[id].speed>1.f && std::abs(w.state()[id].yaw-yaw)<.002f ? straight+1 : 0;
    }
    const auto start=w.state()[id];
    const glm::vec3 f(std::sin(start.yaw),0,-std::cos(start.yaw));
    const auto player=start.pos+f*2.7f;
    w.set_walkers({player});
    bool passed=false;
    float closest=10.f;
    for (int tick=0;tick<55;++tick) {
        w.update(npc::kStep);
        const auto& v=w.state()[id];
        closest=std::min(closest,glm::distance(v.pos,player));
        if (v.pedestrian.peer<-1 && v.pedestrian.intent==npc::social::Intent::Pass) passed=true;
    }
    CAPTURE(id,closest,jogger);
    CHECK(passed);
    CHECK(closest>=.68f);
    CHECK(glm::dot(w.state()[id].pos-player,f)>1.f);
}

TEST_CASE("With trails known the hikers keep to them, all day, and are gone at night", "[npc][hikers]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0)));
    w.set_ground([](float x, float z) { return 61.f + 2.f*std::sin(x*.02f) + 2.f*std::cos(z*.02f); }, [](float, float) { return true; });
    std::vector<glm::vec2> a, b;
    for (int i = 0; i < 160; ++i) a.push_back({ 3000.f + 7.f*float(i), -900.f + 60.f*std::sin(float(i)*.12f) });
    for (int i = 0; i < 60; ++i) b.push_back({ 3400.f, -700.f + 9.f*float(i) });
    w.set_trails({ a, b });
    w.set_time_of_day(12.f);
    w.populate(10, 0);
    const auto off = [&](glm::vec3 p) {
        float best = 1e9f;
        for (const auto* t : { &a, &b })
            for (size_t i = 1; i < t->size(); ++i) {
                const glm::vec2 u = (*t)[i-1], v = (*t)[i] - u, q(p.x, p.z);
                best = std::min(best, glm::distance(q, u + v*std::clamp(glm::dot(q-u, v)/glm::dot(v, v), 0.f, 1.f)));
            }
        return best;
    };
    const auto hiker = [](const npc::View& v) { return v.kind == npc::Kind::Person && npc::is_hiker(v.look); };
    const glm::vec3 eye(3300.f, 63.f, -600.f);
    w.set_eyes({ eye });
    int seen = 0; float walked = 0.f, worst = 0.f; std::map<int, glm::vec3> last; std::set<int> who;
    for (int t = 0; t < 240*20; ++t) {
        w.update(.05f);
        for (const auto& v : w.state()) {
            if (!hiker(v) || v.hidden) { last.erase(v.id); continue; }
            who.insert(v.id); ++seen;
            worst = std::max(worst, off(v.pos));
            if (last.count(v.id)) { const float d = glm::distance(last[v.id], v.pos); REQUIRE(d < .5f); walked += d; }
            else if (t > 5) CHECK(glm::distance(v.pos, eye) > 100.f);      // (nobody steps out of the air beside a player)
            last[v.id] = v.pos;
        }
    }
    CAPTURE(seen, worst, walked, who.size());
    CHECK(who.size() >= 5);
    CHECK(worst < 1.6f);
    CHECK(walked > 500.f);
    w.set_time_of_day(23.f);
    w.set_eyes({ glm::vec3(3300.f, 63.f, 2600.f) });
    for (int t = 0; t < 200; ++t) w.update(.05f);
    w.set_eyes({ eye });
    for (int t = 0; t < 200; ++t) w.update(.05f);
    for (const auto& v : w.state()) if (hiker(v)) CHECK(v.hidden);
}

TEST_CASE("Hikers sit round the fire of the camp nearest to a player", "[npc][hikers][camps]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0)));
    w.set_ground([](float x, float) { return 61.f + .01f*x; }, [](float, float) { return true; });
    std::vector<glm::vec2> a;
    for (int i = 0; i < 160; ++i) a.push_back({ 3000.f + 7.f*float(i), -900.f });
    w.set_trails({ a });
    std::vector<npc::World::Camp> camps;
    for (const glm::vec2 at : { glm::vec2(3300.f, -880.f), glm::vec2(5200.f, -880.f) }) {
        npc::World::Camp c{ at, {} };
        for (int k = 0; k < 6; ++k) { const float g = float(k)*1.0472f; c.seats.push_back({ at.x - 1.95f*std::sin(g), at.y + 1.95f*std::cos(g), g }); }      // (each looks at the fire)
        camps.push_back(c);
    }
    w.set_camps(camps, .45f);
    w.set_time_of_day(19.f);
    w.populate(10, 0);
    const auto sitting = [&](glm::vec2 fire) {
        int n = 0;
        for (const auto& v : w.state()) if (v.kind == npc::Kind::Person && npc::is_hiker(v.look) && !v.hidden && v.pose == npc::Pose::Sit) {
            const glm::vec2 d(fire.x - v.pos.x, fire.y - v.pos.z);
            if (glm::length(d) > 2.5f) continue;
            CHECK(std::abs(v.pos.y - (61.f + .01f*v.pos.x + .45f)) < .01f);
            CHECK(glm::dot(glm::normalize(d), glm::vec2(std::sin(v.yaw), -std::cos(v.yaw))) > .95f);
            ++n;
        }
        return n;
    };
    w.set_eyes({ glm::vec3(3300.f, 63.f, -700.f) });
    for (int t = 0; t < 60; ++t) w.update(.05f);
    CHECK(sitting(camps[0].fire) == 4);
    CHECK(sitting(camps[1].fire) == 0);
    // (gone over to the other camp when the player is there - also when he comes from nowhere, right beside it)
    w.set_eyes({ glm::vec3(5200.f, 63.f, -872.f) });
    for (int t = 0; t < 60; ++t) w.update(.05f);
    CHECK(sitting(camps[0].fire) == 0);
    CHECK(sitting(camps[1].fire) == 4);
}

TEST_CASE("Only a hiker has a hiker's look", "[npc][hikers]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0)));
    w.set_ground([](float, float) { return 61.f; }, [](float, float) { return true; });
    w.populate(10, 0);
    int n = 0;
    for (const auto& v : w.state()) if (v.kind == npc::Kind::Person && npc::is_hiker(v.look)) ++n;
    CHECK(n == 14);
}

static int begin_straight_walk(npc::World& w) {
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    w.populate(7);
    w.set_eyes({{0,1,0}});
    // Wait for a clear, straight stretch of a planned walk.
    for (int tick=0;tick<1200;++tick) {
        w.update(npc::kStep);
        for (const auto& v:w.state()) {
            if (v.kind!=npc::Kind::Person || v.pose!=npc::Pose::Walk || v.speed<1.f) continue;
            npc::WalkAhead wa; npc::WalkStop st;
            if (!w.walk_ahead(v.id,wa,&st) || wa.n!=6 || (st.stop && st.in>=0 && st.in<4.f)) continue;
            const glm::vec3 f(std::sin(v.yaw),0,-std::cos(v.yaw));
            if (glm::dot(wa.dir[5],glm::vec2(f.x,f.z))<.995f || wa.speed[5]<1.f) continue;
            bool clear=true;
            for (const auto& other:w.state())
                if (other.id!=v.id && glm::distance(other.pos,v.pos+f*2.f)<3.f) clear=false;
            if (clear) return v.id;
        }
    }
    return -1;
}

TEST_CASE("Server uses a crossing player's velocity until they enter a vehicle", "[npc][server][walkpath]") {
    npc::World w;
    const int id=begin_straight_walk(w);
    REQUIRE(id>=0);
    const auto start=w.state()[id].pos;
    const float yaw=w.state()[id].yaw;
    const glm::vec3 f(std::sin(yaw),0,-std::cos(yaw));
    const glm::vec3 right(-f.z,0,f.x);
    server::World sw;
    server::Server srv(sw);
    srv.attach(&w);
    server::PlayerIn passenger,walker;
    passenger.id=4;
    passenger.feet=start+f*.75f;
    passenger.eye=passenger.feet+glm::vec3(0,1,0);
    walker.id=37;
    walker.on_foot=true;
    walker.vel=-right*1.35f;
    bool yielding=false;
    for (int tick=0;tick<10;++tick) {
        walker.feet=start+f*2.35f+right*2.35f+walker.vel*(tick*npc::kStep);
        walker.eye=walker.feet+glm::vec3(0,1,0);
        srv.set_players({passenger,walker});
        srv.step_roads(npc::kStep,1.f);
        const auto& cue=w.state()[id].pedestrian;
        if (cue.peer<-1 && cue.intent==npc::social::Intent::Yield) yielding=true;
    }
    CHECK(yielding);
    CHECK(glm::dot(w.state()[id].pos-start,f)>.5f);
    walker.on_foot=false;
    srv.set_players({passenger,walker});
    for (int i=0;i<5;++i) srv.step_roads(npc::kStep,1.f);
    CHECK(w.state()[id].pedestrian.peer>=-1);
    CHECK(w.state()[id].speed>1.f);
}

TEST_CASE("A pedestrian detours around a player and continues the same trip", "[npc][walkpath]") {
    npc::World w;
    const int id=begin_straight_walk(w);
    REQUIRE(id>=0);
    const auto start=w.state()[id].pos;
    const float yaw=w.state()[id].yaw;
    const glm::vec3 f(std::sin(yaw),0,-std::cos(yaw));
    const glm::vec3 right(-f.z,0,f.x);
    float gap=2.35f;
    glm::vec3 offset{},velocity{};
    SECTION("standing in the way") {}
    SECTION("a late stop") { gap=.8f; }
    SECTION("crossing from the left") { offset=-right*2.35f; velocity=right*1.35f; }
    SECTION("crossing from the right") { offset=right*2.35f; velocity=-right*1.35f; }
    SECTION("walking straight towards the pedestrian") { gap=3.8f; velocity=-f*1.35f; }
    const auto at=start+f*gap+offset;
    float closest=10.f,progress=0.f,slowest=10.f;
    bool passed=false,yielded=false;
    for (int tick=0;tick<90;++tick) {      // (getting up to pace again after giving way takes a second: npc/walk_path.h setting_off)
        const auto player=at+velocity*(float(tick)*npc::kStep);
        if (glm::length(velocity)>0.f)
            w.set_walkers({player},{{37,{velocity.x,velocity.z}}});
        else w.set_walkers({player});
        w.update(npc::kStep);
        const auto& v=w.state()[id];
        const float dist=glm::distance(v.pos,player);
        closest=std::min(closest,dist);
        slowest=std::min(slowest,v.speed);
        progress=std::max(progress,glm::dot(v.pos-start,f));
        if (v.pedestrian.peer<-1) {
            if (v.pedestrian.intent==npc::social::Intent::Pass) passed=true;
            if (v.pedestrian.intent==npc::social::Intent::Yield) yielded=true;
        }
        if (progress>3.7f) break;
    }
    CAPTURE(id,start.x,start.z,f.x,f.z,closest,progress);
    if (glm::length(offset)>0.f) CHECK(yielded);
    else CHECK(passed);
    CHECK(closest>=.68f);
    if (gap>1.f && glm::length(velocity)==0.f) {
        CHECK(closest>.80f);
        CHECK(slowest>.90f);
    }
    CHECK(progress>3.7f);
    CHECK(w.sane());
}

TEST_CASE("npc: walkers on their planned way turn at a bounded rate, and what lies ahead goes on along it", "[npc][walkpath]") {
    // (2026-12-11, the owner: "when they make a turn it looks very robotic" - npc/walk_path.h, npc/walk_ahead.h)
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());
    w.populate(7);
    struct Last { uint32_t step = 0; float yaw = 0.0f; bool on = false; };
    std::vector<Last> last(static_cast<size_t>(npc::kMaxAgents));
    int checked = 0, samples = 0;
    float worst = 0.0f;
    for (int i = 0; i < 10 * 60 * 6; ++i) {
        w.update(npc::kStep);
        for (const npc::View& v : w.state()) {
            if (v.kind != npc::Kind::Person || v.id >= npc::kMaxAgents) continue;
            npc::WalkAhead wa; npc::WalkStop st;
            if (!w.walk_ahead(v.id, wa, &st)) continue;
            Last& L = last[v.id];
            if (wa.n == 0) { L.on = false; continue; }
            if (st.step == L.step && L.on) continue;          // (not stepped since)
            const bool now = int(st.step) + 1 == w.step_count();      // (stepped in this step: the view shows where he is, not a blend)
            REQUIRE(wa.n == 6);
            for (int k = 0; k < 6; ++k) {
                if (k) REQUIRE(wa.t[k] > wa.t[k - 1]);
                REQUIRE(std::isfinite(wa.pos[k].x));
                REQUIRE(std::abs(glm::length(wa.dir[k]) - 1.0f) < 1e-3f);
                // (the first from where he is, each next no further on than he walks in the time between - plus his way back
                //  to his path when the people round him or a car pushed him off it: npc/walk_path.h ahead)
                if (k) REQUIRE(glm::distance(wa.pos[k], wa.pos[k - 1]) <= 3.0f * (wa.t[k] - wa.t[k - 1]) + 0.02f);
                else if (now) REQUIRE(glm::distance(wa.pos[0], glm::vec2(v.pos.x, v.pos.z)) < 1.6f * wa.t[0] + 0.3f);
                ++samples;
            }
            if (L.on && st.step > L.step && v.pose == npc::Pose::Walk) {
                const float d = std::abs(std::remainder(v.yaw - L.yaw, 6.2831853f)) / (float(st.step - L.step) * npc::kStep);
                worst = std::max(worst, d);
                ++checked;
            }
            L.step = st.step; L.yaw = v.yaw; L.on = v.pose == npc::Pose::Walk;
        }
    }
    CHECK(checked > 500);
    CHECK(samples > 3000);
    CHECK(worst <= 2.0f + 0.05f);                          // (kTurnWalk)
    REQUIRE(w.sane());
}

// STRUCK AND LEFT WHERE IT SLID (2026-12-11, the owner: "when i am hitting other cars the cars are ghosting or suddenly somewhere
// else"). A commuter's car struck head-on hard enough to be a wreck is thrown back along its way. With a player standing beside
// where it was struck, looking away, it was put back onto its way where the blow had found it (its `s` was the blow's, and
// "lost, unseen" put it there) - 40 m in one step in the owner's game. Now: it never moves further in a step than it slides,
// and where it comes to rest it stays.
TEST_CASE("npc: a commuter's car struck into a wreck stays where it slid to - with a player beside it, looking away", "[npc][commute][crash]") {
    npc::World w;
    commute_world(w, 12, 0);
    int car = -1;
    for (float t = 0.0f; t < 900.0f && car < 0; t += 0.05f) {
        w.update(0.05f);
        const std::vector<npc::View>& v = w.state();
        for (size_t i = size_t(npc::kMaxAgents); i < v.size(); ++i)
            if (v[i].kind == npc::Kind::Car && !v[i].hidden && v[i].speed > 7.0f) { car = int(i); break; }
    }
    REQUIRE(car >= 0);
    const npc::View at_blow = w.state()[size_t(car)];
    const glm::vec3 f(std::sin(at_blow.yaw), 0.0f, -std::cos(at_blow.yaw)), right(-f.z, 0.0f, f.x);
    // the player: 20 m to the car's right, looking further away from it
    const glm::vec3 eye = at_blow.pos + right * 20.0f;
    w.set_eyes({ eye }); w.set_eye_dirs({ glm::vec2(right.x, right.z) });
    REQUIRE(w.push_car(car, -f * 26.0f, 0.0f));          // (head-on: thrown back - a wreck)
    glm::vec3 last = at_blow.pos, rest(0.0f);
    float worst = 0.0f, still_t = 0.0f, rest_off = 0.0f;
    for (float t = 0.0f; t < 90.0f; t += 0.05f) {
        w.set_eyes({ eye }); w.set_eye_dirs({ glm::vec2(right.x, right.z) });
        w.update(0.05f);
        const npc::View& v = w.state()[size_t(car)];
        REQUIRE_FALSE(v.hidden);
        const float step = glm::distance(glm::vec2(v.pos.x, v.pos.z), glm::vec2(last.x, last.z));
        worst = std::max(worst, step);
        if (step < 1e-3f) { if (still_t == 0.0f) rest = v.pos; still_t += 0.05f; rest_off = std::max(rest_off, glm::distance(v.pos, rest)); }
        else { still_t = 0.0f; rest_off = 0.0f; }
        last = v.pos;
    }
    INFO("thrown " << glm::distance(last, at_blow.pos) << " m; the longest step " << worst << " m");
    REQUIRE(glm::distance(last, at_blow.pos) > 8.0f);      // (it was thrown back)
    REQUIRE(worst <= 26.0f * 0.05f + 0.3f);                // (never further in a step than the blow's speed)
    REQUIRE(still_t > 60.0f);                              // (and where it came to rest it stays)
    REQUIRE(w.sane());
}

// WHICH ENTRANCE (2026-12-11, agent "mallx": the shopping centre has two - its main road off the south highway at the
// crossroads, its west road off the coast road - and who drives there is sent the quicker way from where he comes:
// npc_world.cpp commute_setup, the planner of npc/commute.h). The same in small: an L of a public road (south along x = X0,
// round the corner, east along z = 0), a car park in the corner with a gate off each leg, a home at each leg's far end.
// Whoever comes down a leg takes that leg's gate - not round the corner to the other - and the turns he may take at the
// other gate are there (a left turn across, a right turn in), so it is a choice.
namespace {
// a lane through key points (x, z) with the way it runs there: Hermite pieces, a point every 2 m
std::vector<glm::vec3> keyed(std::initializer_list<std::pair<glm::vec2, glm::vec2>> k) {
    std::vector<std::pair<glm::vec2, glm::vec2>> v(k);
    std::vector<glm::vec3> out;
    for (size_t i = 0; i + 1 < v.size(); ++i) {
        const glm::vec2 p0 = v[i].first, p1 = v[i + 1].first;
        const float L = glm::distance(p0, p1);
        const glm::vec2 m0 = glm::normalize(v[i].second) * L, m1 = glm::normalize(v[i + 1].second) * L;
        const int n = std::max(2, int(L / 2.0f));
        for (int j = (i == 0 ? 0 : 1); j <= n; ++j) {
            const float t = float(j) / float(n), t2 = t * t, t3 = t2 * t;
            const glm::vec2 p = (2 * t3 - 3 * t2 + 1) * p0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * p1 + (t3 - t2) * m1;
            out.push_back(glm::vec3(p.x, 0.0f, p.y));
        }
    }
    return out;
}
}  // namespace

TEST_CASE("npc: commuters to a car park with two gates take the gate off the road they come by", "[npc][commute][mall]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());                                  // (the course: far off, nothing here joins it)
    const float X = -1500.0f;
    auto P = [&](float x, float z) { return glm::vec2(X + x, z); };
    const glm::vec2 S(0, 1), N(0, -1), E(1, 0), W(-1, 0);
    npc::CommuteSetup St;
    auto add = [&](const char* nm, std::vector<glm::vec3> p, float v, bool minor, bool attach) {
        npc::CommuteLane L; L.name = nm; L.pts = std::move(p); L.v_max = v; L.minor = minor; L.attach = attach; St.lanes.push_back(L); return int(St.lanes.size()) - 1;
    };
    // the public road: one lane each way, the corner at (X, 0)
    std::vector<glm::vec3> cw, ccw;
    for (float z = -820.0f; z < 1.9f; z += 2.0f) cw.push_back(glm::vec3(X - 1.9f, 0.0f, z));
    for (float x = -1.9f; x <= 820.0f; x += 2.0f) cw.push_back(glm::vec3(X + x, 0.0f, 1.9f));
    for (float x = 820.0f; x > 1.9f; x -= 2.0f) ccw.push_back(glm::vec3(X + x, 0.0f, -1.9f));
    for (float z = -1.9f; z >= -820.0f; z -= 2.0f) ccw.push_back(glm::vec3(X + 1.9f, 0.0f, z));
    add("pub-cw", cw, 20.0f, false, false);
    add("pub-ccw", ccw, 20.0f, false, false);
    // the homes: A at the north end of the leg along x, B at the east end of the leg along z
    const int a_out = add("a-out", keyed({ { P(-14, -800), S }, { P(-1.9f, -760), S } }), 12.0f, false, true);
    const int a_in = add("a-in", keyed({ { P(1.9f, -760), N }, { P(14, -800), N } }), 12.0f, false, true);
    const int b_out = add("b-out", keyed({ { P(800, -14), W }, { P(760, -1.9f), W } }), 12.0f, false, true);
    const int b_in = add("b-in", keyed({ { P(760, 1.9f), E }, { P(800, 14), E } }), 12.0f, false, true);
    St.homes.push_back({ "A", a_out, a_in, 1.0f });
    St.homes.push_back({ "B", b_out, b_in, 1.0f });
    // the car park's aisle in the corner, its bay half way along; a gate 200 m up each leg (its road 9 m/s, as the centre's)
    const int aisle = add("aisle", keyed({ { P(40, -60), E }, { P(120, -60), E } }), 4.0f, true, true);
    add("gate-a", keyed({ { P(-1.9f, -200), S }, { P(12, -186), E }, { P(26, -170), S }, { P(26, -74), S }, { P(40, -60), E } }), 9.0f, true, true);       // (left in, across)
    add("gate-a-r", keyed({ { P(1.9f, -130), N }, { P(10, -146), E }, { P(26, -130), S } }), 6.0f, false, true);                                     // (right in, onto it)
    add("gate-b", keyed({ { P(200, -1.9f), W }, { P(180, -12), W }, { P(50, -12), W }, { P(34, -28), N }, { P(34, -48), N }, { P(46, -60), E } }), 9.0f, false, true);
    add("gate-b-l", keyed({ { P(150, 1.9f), E }, { P(162, -8), N }, { P(150, -12), W } }), 6.0f, true, true);                                        // (left in, across, onto it)
    // the ways out: up the leg along x, and onto the leg along z (east)
    add("exit-a", keyed({ { P(110, -60), E }, { P(124, -74), N }, { P(124, -210), N }, { P(110, -224), W }, { P(14, -224), W }, { P(1.9f, -240), N } }), 8.0f, true, true);
    add("exit-b", keyed({ { P(120, -60), E }, { P(140, -40), S }, { P(140, -14), S }, { P(154, 1.9f), E } }), 6.0f, true, true);
    {
        const glm::vec2 c = P(80, -60), left(E.y, -E.x);
        const glm::vec2 b = c + left * 5.25f;
        St.bays.push_back({ glm::vec3(b.x, 0.0f, b.y), std::atan2(left.x, -left.y), aisle });
        for (int k = 0; k < 4; ++k) { const glm::vec2 q = c + left * (8.0f + 3.0f * float(k)); St.walk.push_back(glm::vec3(q.x, 0.0f, q.y)); }
    }
    REQUIRE(w.set_commute(St, 4));
    const std::string lg = w.commute_log();
    INFO(lg);
    // which gate each one's way runs through
    auto through = [&](const std::vector<glm::vec4>& r, glm::vec2 q) { float d = 1e9f; for (const glm::vec4& p : r) d = std::min(d, glm::distance(glm::vec2(p.x, p.z), q)); return d < 2.5f; };
    const glm::vec2 gate_a = P(26, -120), gate_b = P(100, -12);
    std::vector<glm::vec4> ra, rb;
    REQUIRE(w.commute_route("from:A", ra));
    REQUIRE(w.commute_route("from:B", rb));
    CHECK(through(ra, gate_a)); CHECK_FALSE(through(ra, gate_b));      // down the leg along x: in by gate A
    CHECK(through(rb, gate_b)); CHECK_FALSE(through(rb, gate_a));      // along the leg along z: in by gate B
    // both gates' other turns are joined (the choice was there)
    std::vector<glm::vec4> x;
    CHECK(w.commute_route("gate-a-r", x));
    CHECK(w.commute_route("gate-b-l", x));
}

// (2026-12-11, agent "mallx", traced in the game: a car backing out of the bay beside the marked walkway waited for a
// walker on it who waited for the car, and the aisle's queue stood behind them) No commuter's bay beside the walkway.
TEST_CASE("npc: the shopping centre gives no visitor a bay beside its marked walkway", "[npc][mall]") {
    namespace mp = mall_park;
    int n = 0;
    for (int s = 0; s < 26; ++s)
        for (float sx : { -1.0f, 1.0f }) {
            const float x = sx * (mp::kBay0 + mp::kBayPitch * float(s));
            for (float z : { mp::kAisleZ[1] - mp::kBayMid, mp::kAisleZ[1] + mp::kBayMid }) {
                if (!mp::bay_commuter(x, z)) continue;
                ++n;
                REQUIRE(std::abs(x - mp::kWalkX) > 1.5f * mp::kBayPitch);
                REQUIRE(mp::bay_reserved(x, z));          // (and no parked car of the package in it)
            }
        }
    REQUIRE(n >= 10);
}

// A SIDE ROAD'S MOUTH WITHOUT LIGHTS (2026-12-12, Shoreside's: "shore-left-in and shore-left-out wait on each other for
// ever"). The left turn in and the left turn out cross in the middle of the mouth, both lanes give way, and each waited
// where the other's look along its lane found it "on the place": neither went. The same mouth as the game lays it
// (engine/commute_lanes.h cm_mouth_turns, cornered) on a straight road, a car park 300 m either way so that people come
// home from the east (left in) while others leave for the west (left out). With the ranks of npc_world.cpp's mouth()
// each pair of turns has ONE that waits (the graph's lists), nobody stands there for long and nobody is ever in another's
// car. (Run with every turn of one rank - `ranked` false - this world did not lock either in fifty minutes: the game's
// wait was not reproduced here, the lists are what the test holds.)
static float mouth_worst_stand(bool ranked, int steps, int* overlaps, int* trips, std::string* log, float* park_e_off = nullptr, const std::function<void(npc::VehicleSpace&)>& each = {}) {
    npc::VehicleSpace space;                                // (the guard, as in the game: nobody is moved into anybody)
    npc::World w;
    w.set_space(&space);
    REQUIRE(w.load_site_text(kSite, glm::vec3(0.0f)));
    w.set_road(ring_road());                                  // (the course: far off, nothing here joins it)
    const float X = -1500.0f;
    auto P = [&](float x, float z) { return glm::vec2(X + x, z); };
    const glm::vec2 S(0, 1), N(0, -1), E(1, 0), W(-1, 0);
    npc::CommuteSetup St;
    auto add = [&](const char* nm, std::vector<glm::vec3> p, float v, bool minor, bool attach, int rank = 0) {
        npc::CommuteLane L; L.name = nm; L.pts = std::move(p); L.v_max = v; L.minor = minor; L.attach = attach; L.rank = ranked ? rank : 0; St.lanes.push_back(L); return int(St.lanes.size()) - 1;
    };
    std::vector<glm::vec3> pe, pw, sr;
    for (float x = -900.0f; x <= 900.0f; x += 2.0f) pe.push_back(glm::vec3(X + x, 0.0f, 1.9f));       // (east, the side road's side)
    for (float x = 900.0f; x >= -900.0f; x -= 2.0f) pw.push_back(glm::vec3(X + x, 0.0f, -1.9f));
    for (float z = 0.0f; z <= 200.0f; z += 4.0f) sr.push_back(glm::vec3(X, 0.0f, z));
    add("pub-e", pe, 20.0f, false, false);
    add("pub-w", pw, 20.0f, false, false);
    const std::vector<glm::vec3> s_in = cm_lane(sr, 1.5f, false, 0.0f), s_out = cm_lane(sr, 1.5f, true, 0.0f);
    const int l_in = add("side-in", s_in, 9.0f, false, false), l_out = add("side-out", s_out, 9.0f, false, false);
    CmMouth mt = cm_mouth_turns(pe, pw, s_in, s_out, glm::vec2(X, 0.0f), true);
    REQUIRE(mt.left_in.size() >= 2); REQUIRE(mt.left_out.size() >= 2);
    add("m-right-in", mt.right_in, 6.5f, false, true);
    add("m-left-in", mt.left_in, 6.0f, true, true);
    add("m-right-out", mt.right_out, 6.5f, true, true, 1);
    add("m-left-out", mt.left_out, 6.0f, true, true, 2);
    St.homes.push_back({ "side", l_out, l_in, 1.0f });
    // (through traffic past the mouth, both ways: a second home at the road's west end)
    const int f_out = add("far-out", keyed({ { P(-800, 14), E }, { P(-760, 1.9f), E } }), 12.0f, false, true);
    const int f_in = add("far-in", keyed({ { P(-760, -1.9f), W }, { P(-800, -14), W } }), 12.0f, false, true);
    St.homes.push_back({ "far", f_out, f_in, 1.0f });
    // the east car park (off the lane east, out across it onto the lane west), the west one its mirror image
    // (the east one's aisle begins 0.9 m off the lane's middle - ON the lane, as the shopping centre's aisles on its ring road)
    const int a_e = add("park-e", keyed({ { P(300, 2.8f), E }, { P(314, 16), S }, { P(314, 40), S }, { P(300, 54), W }, { P(230, 54), W }, { P(216, 40), N }, { P(216, 10), N }, { P(204, -1.9f), W } }), 4.0f, true, true);
    const int a_w = add("park-w", keyed({ { P(-300, -1.9f), W }, { P(-314, -16), N }, { P(-314, -40), N }, { P(-300, -54), E }, { P(-230, -54), E }, { P(-216, -40), S }, { P(-216, -10), S }, { P(-204, 1.9f), E } }), 4.0f, true, true);
    St.walks.push_back({});
    for (int side = 0; side < 2; ++side) {
        const float sg = side == 0 ? 1.0f : -1.0f;
        const glm::vec2 d = side == 0 ? W : E, left(d.y, -d.x);
        for (float x = 236.0f; x <= 301.0f; x += 3.6f) {      // (the last one, at 300.8: a car would leave the aisle for it at 307 - still in the aisle's bend)
            const glm::vec2 b = P(sg * x, sg * 54.0f) + left * 5.25f;
            npc::CommuteSetup::Bay B; B.p = glm::vec3(b.x, 0.0f, b.y); B.yaw = std::atan2(left.x, -left.y); B.aisle = side == 0 ? a_e : a_w; B.work = side; B.walk = side == 0 ? -1 : 0;
            St.bays.push_back(B);
        }
        for (int k = 0; k < 4; ++k) { const glm::vec2 q = P(sg * 265.0f, sg * 54.0f) + left * (8.0f + 3.0f * float(k)); (side == 0 ? St.walk : St.walks[0]).push_back(glm::vec3(q.x, 0.0f, q.y)); }
    }
    St.work_share = { 50.0f, 50.0f };
    REQUIRE(w.set_commute(St, 80));
    { std::vector<glm::vec4> rt; REQUIRE(w.commute_route("m-left-in", rt)); REQUIRE(w.commute_route("m-left-out", rt)); }
    if (park_e_off) { std::vector<glm::vec4> rt; REQUIRE(w.commute_route("park-e", rt)); *park_e_off = 1e9f; for (const glm::vec4& q : rt) *park_e_off = std::min(*park_e_off, glm::distance(glm::vec2(q.x, q.z), P(314, 16))); }
    w.populate(5);
    // who stands within 30 m of the mouth, and for how long at a stretch
    std::vector<npc::View> last = w.state();
    std::vector<float> stood(last.size(), 0.0f);
    float worst = 0.0f;
    *overlaps = 0;
    std::string all_log;
    for (int i = 0; i < steps; ++i) {
        if (each) each(space);
        w.update(npc::kStep);
        if (i % 100 == 0) { std::istringstream is(w.commute_log()); for (std::string ln; std::getline(is, ln);) if (ln.find("stuck") != std::string::npos || ln.find("gives way") != std::string::npos || ln.find("given up") != std::string::npos || ln.find(" begins ") != std::string::npos) all_log += ln + "\n"; }
        const std::vector<npc::View>& now = w.state();
        if (now.size() != last.size()) { last = now; stood.assign(now.size(), 0.0f); continue; }
        std::vector<glm::vec2> at;
        for (size_t k = 0; k < now.size(); ++k) {
            if (now[k].kind != npc::Kind::Car || now[k].id < npc::kMaxAgents || now[k].hidden) { stood[k] = 0.0f; continue; }
            const glm::vec2 p(now[k].pos.x, now[k].pos.z);
            if (glm::distance(p, glm::vec2(X, 0.0f)) > 30.0f) { stood[k] = 0.0f; continue; }
            at.push_back(p);
            if (glm::distance(p, glm::vec2(last[k].pos.x, last[k].pos.z)) < 0.002f) stood[k] += npc::kStep; else stood[k] = 0.0f;
            worst = std::max(worst, stood[k]);
        }
        for (size_t a = 0; a < at.size(); ++a) for (size_t b = a + 1; b < at.size(); ++b) if (glm::distance(at[a], at[b]) < 1.5f) ++*overlaps;      // (two cars' middles: one in the other)
        last = now;
    }
    *trips = w.commute_count().trips;
    *log = w.commute_census() + "\n" + all_log;
    return worst;
}
TEST_CASE("npc: at a side road's mouth without lights the turn out gives way to the turn in - nobody waits on each other for good", "[npc][commute][mouth]") {
    // the rule itself: of two lanes that give way, the higher rank waits; a main lane never does
    CHECK(npc::commute_gives_way(true, 2, true, 0));
    CHECK_FALSE(npc::commute_gives_way(true, 0, true, 2));
    CHECK(npc::commute_gives_way(true, 0, false, 0));
    CHECK_FALSE(npc::commute_gives_way(false, 0, true, 0));
    CHECK(npc::commute_gives_way(true, 1, true, 1));            // (one rank: both, as before)
    // (the graph only - the quick run; the fifty minutes of driving are the next case, one of tools/dev/slow_tests.txt)
    int overlaps = 0, trips = 0; std::string lg;
    float park_e_off = 0.0f;
    mouth_worst_stand(true, 1, &overlaps, &trips, &lg, &park_e_off);
    INFO(lg);
    // (the shopping centre's aisle e3, the same day: a lane that begins ON another lane - under 1.5 m from its middle - keeps
    //  its own turn; taken for a lane beside it, its first 35 m became one long curve, 6 m inside this turn's corner)
    INFO("the way through park-e passes " << park_e_off << " m from its turn's point");
    CHECK(park_e_off < 1.0f);
    CHECK(lg.find("lane park-e begins") != std::string::npos);
    // (the fault itself: each of the two left turns had the other in its list of lanes to give way to)
    auto gives = [&](const char* lane, const char* to) {
        const size_t a = lg.find(std::string("lane ") + lane + ":"); if (a == std::string::npos) return false;
        const std::string ln = lg.substr(a, lg.find('\n', a) - a);
        const size_t g = ln.find("gives way to");
        return g != std::string::npos && (ln + " ").find(std::string(" ") + to + "@", g) != std::string::npos;
    };
    CHECK(gives("m-left-out", "m-left-in"));
    CHECK_FALSE(gives("m-left-in", "m-left-out"));
    CHECK(gives("m-left-out", "m-right-out"));
    CHECK_FALSE(gives("m-left-in", "m-right-out"));
    CHECK(gives("m-left-in", "pub-e"));                      // (the oncoming lane: as ever)
    // (the tower's car park, the same day: the first bay after an aisle's bend - one in each car park here - is nobody's)
    { const size_t g = lg.find("bays given up: the aisle still bends"); REQUIRE(g != std::string::npos); const std::string ln = lg.substr(g, lg.find(char(10), g) - g); CHECK(ln.find("(park-e)") != std::string::npos); CHECK(ln.find("(park-w)") != std::string::npos); }
}
// (2026-12-29, the shopping centre's lights: a left turn had been given its way over the junction, its light went red before it, and the way stayed
//  its own; the side road's car stood in the middle for it until the main road had green, and drove into a lorry.)
TEST_CASE("npc: who stands at a red light does not keep the junction for his turn", "[npc][commute][mouth]") {
    const auto bar = npc::vs_key(npc::VSys::None, 0xFFF001u);
    const glm::vec2 at(-1500.0f + 5.5f, -1.6f);            // (across the way of the left turn in, from the east, where it leaves its lane)
    int waited = 0, reds = 0; float held = 0.0f, worst = 0.0f, red = 0.0f;
    int overlaps = 0, trips = 0; std::string lg;
    mouth_worst_stand(true, 11000, &overlaps, &trips, &lg, nullptr, [&](npc::VehicleSpace& V) {
        std::vector<const npc::VBox*> near_v; V.around(at + glm::vec2(12.0f, 0.0f), 16.0f, near_v);
        const auto his = [&](const npc::VBox& b) { for (const auto& g : V.director().grounds()) if (g.key == b.key && g.moving) return true; return false; };
        bool keeps = false;
        red -= npc::kStep;
        for (const npc::VBox* b : near_v) {
            const float before = b->c.x - b->hl - at.x;      // (his nose to the line)
            if (npc::vs_sys(b->key) != npc::VSys::Commute || (b->flags & npc::kVsPerson) || std::abs(b->c.y - at.y) > 1.5f || before < 0.4f) continue;
            // (the light goes red for 15 s as somebody comes to it who has just been given the junction)
            if (red < -5.0f && before > 8.0f && before < 22.0f && his(*b)) { red = 15.0f; ++reds; }
            if (red > 0.0f && before < 6.0f && glm::length(b->vel) < 0.05f) { ++waited; keeps = keeps || his(*b); }
        }
        if (red > 0.0f) V.put(npc::vs_box(bar, { at.x, 0.0f, at.y }, -1.5708f, 0.35f, 1.0f, 0.0f, npc::kVsParked)); else V.drop(bar);
        held = keeps ? held + npc::kStep : 0.0f; worst = std::max(worst, held);
    });
    INFO(reds << " times red, cars stood there for " << float(waited) * npc::kStep << " s in all, one of them kept the junction for " << worst << " s");
    CHECK(reds > 2);
    CHECK(waited > 100);
    CHECK(worst < 1.0f);
    CHECK(overlaps == 0);
}
// (2026-12-29, the airfield's junction: a car had stopped for a bus right at its flank; the bus could not go on for the car's corner, and the car waited for the bus)
TEST_CASE("npc: a commuter who waits at the flank of a bus that cannot go on for him backs up a little", "[npc][commute][mouth]") {
    // (the first at the line, who waits for his turn - and the one behind him, who stands there for the first alone: 2026-12-29, the quarry road's bus stop)
    const float back = GENERATE(14.0f, 21.5f);
    const auto bus = npc::vs_key(npc::VSys::Medic, 77);
    uint32_t who = 0; glm::vec2 from(0.0f); npc::VBox its; float t = 0.0f, backed = 0.0f; int done = 0;
    int overlaps = 0, trips = 0; std::string lg;
    mouth_worst_stand(true, 6000, &overlaps, &trips, &lg, nullptr, [&](npc::VehicleSpace& V) {
        if (!who) {
            t -= npc::kStep;
            std::vector<const npc::VBox*> near_v; V.around(glm::vec2(-1500.0f + 1.5f, back), 3.0f, near_v);      // (where the side road's cars wait)
            for (const npc::VBox* b : near_v)
                if (t < 0.0f && npc::vs_sys(b->key) == npc::VSys::Commute && !(b->flags & npc::kVsPerson) && glm::length(b->vel) < 0.05f) {
                    who = b->key; from = b->c; t = 0.0f;
                    const glm::vec2 c = b->c - b->right() * (b->hw + 1.0f + 0.05f) + b->fwd() * 3.0f;      // (beside its nose, 5 cm off)
                    its = npc::vs_box(bus, { c.x, 0.0f, c.y }, b->yaw, 4.2f, 1.0f);
                    break;
                }
        }
        if (!who) return;
        t += npc::kStep;
        if (t > 14.0f || backed > 0.8f) { done += backed > 0.8f; V.drop(bus); who = 0; t = 20.0f; backed = 0.0f; return; }
        V.put(its); V.note_blocked(bus, true, npc::kStep);
        if (const npc::VBox* b = V.get(who)) backed = std::max(backed, glm::dot(from - b->c, its.fwd()));
    });
    INFO(back << " m from the road's middle: backed up for it " << done << " times");
    CHECK(done > 0);
}
TEST_CASE("npc: fifty minutes at a side road's mouth without lights - nobody stands there for long, nobody is in another's car", "[npc][commute][mouth]") {
    int overlaps = 0, trips = 0; std::string lg;
    const float worst = mouth_worst_stand(true, 10 * 3000, &overlaps, &trips, &lg);
    INFO(lg);
    INFO("the longest anybody stood at the mouth: " << worst << " s; trips " << trips);
    CHECK(worst < 90.0f);
    CHECK(overlaps == 0);
    CHECK(trips >= 20);
}

#include <chrono>
#include "engine/tower.h"
TEST_CASE("town: only a sustained on-foot approach invites a welcome", "[npc][town]") {
    npc::social::Visit visit;
    const glm::vec3 ahead(0,0,-1.7f);
    CHECK_FALSE(visit.notice({0,3,-1}, {}, 0, 42, 0));
    CHECK_FALSE(visit.notice(-ahead, {}, 0, 42, 0));
    CHECK_FALSE(visit.notice(ahead, {0,4}, 0, 42, 0));
    CHECK(visit.notice(ahead, {}, 0, 42, 0));
    CHECK(visit.notice({0,0,.4f}, {}, 0, 42, 0));
    for (int i=0; i<5; ++i) CHECK_FALSE(visit.ready(42,ahead,.1f*i,1.f,false));
    // A replacement in the same slot must wait for their own introduction.
    for (int i=5; i<10; ++i) CHECK_FALSE(visit.ready(87,ahead,.1f*i,1.f,false));
    CHECK(visit.ready(87,ahead,1.f,1.f,false));
    visit.answered=true;
    for (int i=12; i<=650; ++i) REQUIRE_FALSE(visit.ready(87,ahead,.1f*i,1.f,false));
    CHECK_FALSE(visit.same(87,66.f));
    CHECK_FALSE(visit.ready(87,ahead,66.f,1.f,false));
    CHECK_FALSE(visit.answered);
}

TEST_CASE("town: a wall blocks a mall greeting and a group welcomes a visitor once", "[npc][town]") {
    struct Screen : npc::NavQuery {
        bool clear=false;
        int checks=0;
        uint32_t request_path(glm::vec3,glm::vec3,float) override { return 1; }
        bool path_ready(uint32_t,std::vector<glm::vec3>& out) override { out.clear(); return true; }
        bool raycast_walkable(glm::vec3,glm::vec3) override { return true; }
        bool line_clear(glm::vec3,glm::vec3) override { ++checks; return clear; }
        void cover_candidates(glm::vec3,float,std::vector<npc::CoverPoint>&) override {}
    } screen;
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    const glm::vec3 at(900,0,0);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/mall/mall.nav",at));
    w.populate(7);
    w.set_eyes({at+glm::vec3(0,1.7f,-30)});
    run(w,2.f);
    const auto& people=w.state();
    const auto target=std::find_if(people.begin(),people.end(),[](const auto& v) {
        return v.pos.x>800 && v.kind==npc::Kind::Person && !v.hidden && v.civic.canChat &&
            v.pose==npc::Pose::Stand && v.style==7 && v.civic.partner<0;
    });
    REQUIRE(target!=people.end());
    const auto feet=target->pos+glm::vec3(std::sin(target->yaw),0,-std::cos(target->yaw))*1.35f;
    const auto head=feet+glm::vec3(0,1.55f,0);
    w.set_eyes({head});
    w.set_nav(&screen);
    auto greetings=[&]() {
        int count=0;
        for (const auto& v:w.state()) {
            if (v.civic.reaction!=npc::town::Reaction::Greet || v.civic.partner>=0) continue;
            CHECK(glm::distance(v.aim,head)<.01f);
            ++count;
        }
        return count;
    };
    run(w,1.2f);
    CHECK(greetings()==0); // A camera is not a visitor.
    w.set_walkers({feet},{{17,{0,0}}});
    run(w,1.3f);
    REQUIRE(screen.checks>0);
    CHECK(greetings()==0);
    screen.clear=true;
    run(w,1.3f);
    CHECK(greetings()==1);
    run(w,3.2f);
    CHECK(greetings()==0);
}

TEST_CASE("town: companions and remembered friends influence the next gathering", "[npc][town]") {
    npc::town::Population pop;
    pop.init(42,2000,2);
    const float stranger=npc::social::company(pop,0,1);
    pop.meet(0,1,1);
    const float familiar=npc::social::company(pop,0,1);
    CHECK(familiar>stranger);
    CHECK(npc::social::company(pop,1,0)==familiar);
    pop.history[1].life.companion=1;
    CHECK(npc::social::company(pop,0,1)>familiar);
    const auto& h=pop.history[0];
    CHECK(npc::social::interest(h,2,.4f,.9f)>npc::social::interest(h,3,.4f,.9f));
    CHECK(npc::social::interest(h,3,.4f,.9f)<npc::social::interest(h,3,1.f,0.f));
    CHECK(npc::social::company(pop,-1,1)==1.f);
}

TEST_CASE("town: both speakers agree on who opens and when the reply starts", "[npc][town]") {
    using npc::town::Story;
    npc::town::Character quiet{},outgoing{};
    outgoing.sociability=outgoing.confidence=outgoing.patience=1.f;
    const auto a=npc::social::conversation(quiet,outgoing,59,208,99,false,Story::None);
    const auto b=npc::social::conversation(outgoing,quiet,208,59,99,false,Story::None);
    CHECK_FALSE(a.opens);
    CHECK(b.opens);
    CHECK(a.reply==b.reply);
    CHECK(a.finish==b.finish);
    CHECK(a.reply>3.15f);
    CHECK(a.finish-a.reply>3.15f);
    CHECK(a.finish<9.f);
    const auto friends=npc::social::conversation(quiet,outgoing,59,208,99,true,Story::None);
    CHECK(friends.reply<a.reply);
    for (int first : {1, 20, 33, 35}) {
        CHECK(b.line(0.f,first)==first);
        CHECK(a.line(0.f,first)==0);
        CHECK(b.line(a.reply,first)==0);
        CHECK(a.line(a.reply,first)==first+1);
        CHECK(a.turn(a.reply)==0.f);
        CHECK(a.line(a.finish,first)==0);
    }
}

TEST_CASE("town: shoppers meet, take turns speaking and join queues", "[npc][town]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0)));
    w.set_road(ring_road());
    const glm::vec3 at(900,0,0);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/mall/mall.nav",at));
    w.populate(5);      // (7 until 2026-12-26: with kMaxAgents 704 the residents are drawn anew, and 7 is the one of 1 .. 16 whose four minutes have no story)
    w.set_eyes({at+glm::vec3(0,1.7f,-30)});
    bool event=false, queue=false, question=false, reply=false, highOpener=false, lowOpener=false;
    int groups=0, stories=0, approaches=0, shared=0;
    std::vector<double> timings;
    for (int s=0;s<240;++s) {
        const auto start=std::chrono::steady_clock::now();
        run(w,1.f);
        timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        const auto stats=w.town_stats();
        REQUIRE(stats.checks<=stats.budget);
        REQUIRE(stats.budget<=24);
        groups=std::max(groups,stats.groups);
        stories+=stats.stories;
        event|=stats.phase==npc::town::Phase::Active;
        queue|=stats.queues>0;
        for (const auto& v:w.state()) {
            const auto& c=v.civic;
            approaches+=c.arrival>=0;
            if (c.leader>=0 && c.leader!=v.id) {
                REQUIRE(size_t(c.leader)<w.state().size());
                const auto& leader=w.state()[c.leader];
                if (leader.civic.home==c.home && glm::distance(leader.pos,v.pos)<3.f) ++shared;
            }
            if (!c.line || c.reaction!=npc::town::Reaction::Talk) continue;
            REQUIRE(c.partner>=0);
            REQUIRE(size_t(c.partner)<w.state().size());
            const auto& other=w.state()[c.partner].civic;
            REQUIRE(other.reaction==npc::town::Reaction::Listen);
            REQUIRE(other.line==0);
            REQUIRE(other.partner==int(v.id));
            const bool first=c.line>=20 && c.line<=27 ? c.line%2==0 : c.line%2==1;
            question|=first;
            reply|=!first;
            highOpener|=first && v.id>c.partner;
            lowOpener|=first && v.id<c.partner;
        }
    }
    CHECK(event);
    CHECK(queue);
    CHECK(question);
    CHECK(reply);
    CHECK(highOpener);
    CHECK(lowOpener);
    std::sort(timings.begin(),timings.end());
    std::printf("[town] groups %d shared %d stories %d approaches %d, ms per simulated second median %.3f p95 %.3f\n",
                groups,shared,stories,approaches,timings[120],timings[228]);
    CHECK(groups>0);
    CHECK(shared>0);
    CHECK(stories>0);
    CHECK(approaches>0);
    CHECK(w.town_stats().sales>0);
}

TEST_CASE("town: the lobby walk reaches lift B on solid ground past reception", "[town][tower]") {
    std::ifstream input(VIBE_SOURCE_DIR "/levels/city/places/tower/tower.col");
    REQUIRE(input.good());
    struct Bounds { glm::vec3 lo,hi; };
    std::vector<Bounds> boxes;
    glm::vec3 destination(0);
    for (std::string line;std::getline(input,line);) {
        glm::vec3 a{},b{};
        if (std::sscanf(line.c_str(),"box %f %f %f %f %f %f",&a.x,&a.y,&a.z,&b.x,&b.y,&b.z)==6)
            boxes.push_back({glm::min(a,b),glm::max(a,b)});
        float x0,z0,x1,z1,y0,y1;
        if (std::sscanf(line.c_str(),"pad %f %f %f %f %f %f",&x0,&z0,&x1,&z1,&y0,&y1)==6 && y0==y1)
            boxes.push_back({{x0,y0,z0},{x1,y1,z1}});
        if (std::sscanf(line.c_str(),"anchor lobby_lift_b %f %f %f",&a.x,&a.y,&a.z)==3) destination=a;
    }
    REQUIRE(glm::distance(tower::kResidentWalk.back(),destination)<.01f);
    glm::vec3 previous(-32.f,.22f,0.f);
    for (auto point:tower::kResidentWalk) {
        const int steps=int(glm::distance(point,previous)*10)+1;
        for (int j=0;j<=steps;++j) {
            const auto p=glm::mix(previous,point,float(j)/steps);
            bool ground=false, blocked=false;
            for (const auto& b:boxes) {
                if (p.x>b.lo.x && p.x<b.hi.x && p.z>b.lo.z && p.z<b.hi.z && std::abs(b.hi.y-p.y)<.06f)
                    ground=true;
                if (p.x>b.lo.x-.36f && p.x<b.hi.x+.36f && p.z>b.lo.z-.36f && p.z<b.hi.z+.36f &&
                    b.hi.y>p.y+.08f && b.lo.y<p.y+1.85f) blocked=true;
            }
            REQUIRE(ground);
            REQUIRE_FALSE(blocked);
        }
        previous=point;
    }
}

#include "npc/nav_query.h"
#include <map>
#include <filesystem>
TEST_CASE("town: a conversation binds the resident, never just the recycled slot","[town]") {
    struct OpenFloor : npc::NavQuery {
        uint32_t request_path(glm::vec3,glm::vec3,float) override { return 1; }
        bool path_ready(uint32_t,std::vector<glm::vec3>& out) override { out.clear(); return true; }
        bool raycast_walkable(glm::vec3,glm::vec3) override { return true; }
        bool line_clear(glm::vec3,glm::vec3) override { return true; }
        void cover_candidates(glm::vec3,float,std::vector<npc::CoverPoint>&) override {}
    } nav;
    npc::World w;
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    const glm::vec3 at(900,0,0);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/mall/mall.nav",at));
    w.populate(7);
    w.set_eyes({at+glm::vec3(0,1.7f,-30)});
    run(w,1.f);
    using I=npc::town::Interaction;
    for (const auto v:w.state()) {
        const int id=int(v.civic.resident);
        // Only the mall has OpenFloor enabled. Station visitors near the
        // origin use the sparse road graph and cannot walk this arbitrary path.
        if (v.pos.x<800 || !id || w.contact(v.id,id).person.name.empty() || v.pose==npc::Pose::Sit) continue;
        w.local_player(v.pos+glm::vec3(0,0,1),false,false);
        REQUIRE(w.hold(v.id,true,v.pos+glm::vec3(0,1,1)));
        REQUIRE_FALSE(w.interact(v.id,id+1,I::Hello));
        REQUIRE(w.interact(v.id,id,I::Hello));
        REQUIRE(w.interact(v.id,id,I::Chat));
        REQUIRE(w.interact(v.id,id,I::Invite));
        REQUIRE(w.hold(v.id,false));
        run(w,2.f);
        CHECK(w.contact(v.id,id).following);
        CHECK(w.contact(v.id,id).bond.meetings==3);
        w.set_nav(&nav);
        REQUIRE(w.nav_site(VIBE_SOURCE_DIR "/levels/city/places/mall/mall.nav",true));
        const auto destination=v.pos+glm::vec3(5,0,0);
        w.local_player(destination,false,false);
        run(w,5.f);
        const auto arrived=w.state()[v.id].pos;
        CHECK(glm::distance(arrived,destination)<3.f);
        CHECK(glm::distance(arrived,destination)>.6f);
        std::vector<npc::View> shown;
        w.views(shown);
        glm::mat4 hip(1);
        hip[3]=glm::vec4(arrived+glm::vec3(1,.75f,0),1);
        w.companion_ride(&hip,shown);
        CHECK(shown[v.id].style!=npc::kStyleRider);
        w.local_player(arrived,true,true);
        w.companion_ride(&hip,shown);
        REQUIRE(shown[v.id].style==npc::kStyleRider);
        run(w,.5f);
        w.views(shown);
        hip[3].x+=2;
        w.companion_ride(&hip,shown);
        CHECK_FALSE(shown[v.id].hidden);
        CHECK(shown[v.id].pos==glm::vec3(hip[3]));
        w.local_player(arrived,false,false);
        w.companion_ride(nullptr,shown);
        REQUIRE(w.interact(v.id,id,I::Leave));
        CHECK_FALSE(w.contact(v.id,id).following);
        return;
    }
    FAIL("No residents available");
}

TEST_CASE("town: each resident fits a real home and the six blocks have sixty separate addresses","[town][housing]") {
    using namespace npc::town;
    auto h=read_housing(VIBE_SOURCE_DIR "/levels/city/places/shoreside");
    REQUIRE(h.houses.size()==88);
    REQUIRE(h.beds()==212);
    Population p;
    p.init(17,h.target(),4);
    h.shoreZone=2;
    p.housing=h;
    p.tower=true;
    for (int i=0;i<90;i+=3)
        for (int j=0;j<3;++j) p.parties[i+j]={i,i+2,Group::Family};
    p.assign_homes({107,108,109});
    std::map<int,int> occupancy;
    for (int i=0;i<p.stats.population;++i) {
        REQUIRE(p.homes[i]>=0);
        ++occupancy[p.address(i)];
        if (p.apartment(i)) CHECK(occupancy[p.address(i)]<=3);
        if (i<90) CHECK(p.address(i)==p.address(i-i%3));
    }
    CHECK(occupancy.size()==632);
    for (auto home:h.houses) CHECK(occupancy.at(100000+home.number)<=home.beds);
    CHECK(p.stats.population==1300);
    CHECK(p.stats.tenants==1088);
    CHECK(p.stats.capacity==1844);
    CHECK(p.district(107)==2);
    npc::World w;
    w.configure_town("",{},0);
    REQUIRE(w.load_site(VIBE_SOURCE_DIR "/levels/city/places/service_station/gasstation.nav",glm::vec3(0)));
    w.set_road(ring_road());
    const glm::vec3 at(900,0,0);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/shoreside/shoreside.nav",at));
    w.populate(7);
    REQUIRE(w.town_stats().population==1300);
    w.set_time_of_day(6.f);
    w.set_eyes({at+glm::vec3(0,1.7f,-98)});
    run(w,1.f);
    w.set_eyes({glm::vec3(0,1,0)});
    w.set_time_of_day(14.f);
    run(w,1.f);
    CHECK(w.town_stats().meals==2600);
    CHECK(w.town_stats().tenants==1088);
    w.set_eyes({at+glm::vec3(0,1.7f,-98)});
    run(w,1.f);
    CHECK(w.town_stats().meals==2600);
}

TEST_CASE("town: player checkpoint is precise, optional and safe to ignore when damaged","[town][continuity]") {
    game::Resume r;
    r.cash=1275; r.health=62.5f; r.slot=15; r.model=game::Resume::key("assets/car");
    r.x=1521.5238f; r.y=53.51f; r.z=-2111.282f; r.yaw=-2.83f; r.driving=true;
    std::stringstream s;
    s<<"time_of_day = 12\n";
    r.write(s);
    auto q=game::Resume::read(s);
    CHECK(q.x==r.x);
    CHECK(q.z==r.z);
    CHECK(q.model==r.model);
    CHECK(q.driving);
    CHECK(q.health==r.health);
    CHECK(q.cash==r.cash);
    CHECK_FALSE(q.inventory.empty());
    r.inventory.starter=false;
    std::stringstream confiscated;
    r.write(confiscated);
    const auto empty=game::Resume::read(confiscated);
    CHECK(empty.inventory.empty());
    CHECK(empty.cash==r.cash);
    CHECK(empty.health==r.health);
    CHECK(empty.model==r.model);
    REQUIRE(r.inventory.take(3));
    std::stringstream station;
    r.write(station);
    const auto restored=game::Resume::read(station);
    CHECK(restored.inventory.has(3));
    CHECK_FALSE(restored.inventory.available(3));
    CHECK_FALSE(restored.inventory.has(2));
    CHECK_FALSE(restored.inventory.starter);
    std::istringstream lost("resume_v1 = 71 -1 0 0 0 0 0 0 50 1");
    CHECK(game::Resume::read(lost).inventory.empty());
    for (auto line:{"resume_v1 = 71 -1 0 0 0 0 0 0","resume_v1 = 71 -1 0 0 0 0 0 0 50"}) {
        std::istringstream legacy(line);
        auto saved=game::Resume::read(legacy);
        CHECK(saved.health==71);
        CHECK_FALSE(saved.inventory.empty());
    }
    for (auto line:{"","resume_v1 = 90 2","resume_v1 = 101 1 723 0 0 0 0 0",
                   "resume_v1 = 1 20 123 nan 0 0 0 0","resume_v1 = 80 -1 0 0 0 0 0 1"}) {
        std::istringstream bad(line);
        CHECK(game::Resume::read(bad).slot==-1);
    }
}

TEST_CASE("town: a driver hits a walker, saves, and meets the same recovering resident after reload","[npc][town][continuity]") {
    namespace fs=std::filesystem;
    const auto path=(fs::temp_directory_path()/("vibe-hit-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".town")).string();
    struct Cleanup {
        std::string file;
        ~Cleanup(){ for (auto ending:{"",".bak",".tmp",".bak.tmp"}) { std::error_code ec; fs::remove(file+ending,ec); } }
    } cleanup{path};
    auto start=[&](npc::World& w) {
        w.configure_town(path,{},1300);
        REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
        w.set_road(ring_road());
        w.set_time_of_day(9);
        w.populate(7);
        run(w,1.f);
    };
    int id=-1;
    {
        npc::World w; start(w);
        for (const auto& v:w.state()) {
            if (v.kind==npc::Kind::Person && !v.hidden && v.car==npc::kNoCar && v.pose!=npc::Pose::Sit) {
                id=int(v.id); break;
            }
        }
        REQUIRE(id>=0);
        w.driven_car(42);
        w.road_incident(id,6.8f,false,1,0);
        run(w,.5f);
        REQUIRE(w.state()[id].mood&0x40);
        REQUIRE(w.save_now());
    }
    {
        std::ifstream in(path,std::ios::binary);
        npc::town::Population p; p.init(7,1300,1);
        REQUIRE(p.restore(std::string(std::istreambuf_iterator<char>(in),{})));
        REQUIRE(p.continuity.journal.size()==1);
        CHECK(p.continuity.journal[0].patient==id);
        CHECK(p.continuity.journal[0].car==42);
        CHECK(p.limping(id));
    }
    npc::World q; start(q);
    REQUIRE_FALSE(q.town_stats().save_error);
    CHECK((q.state()[id].mood&0x40)!=0);
    for (int d=0;d<4;++d) {
        q.set_time_of_day(23); run(q,1.f);
        q.set_time_of_day(9); run(q,1.f);
    }
    CHECK((q.state()[id].mood&0x40)==0);
}

TEST_CASE("town: impact memories, visits, work leave and the local economy survive a new session","[town][continuity]") {
    using namespace npc::town;
    Population p; p.init(29,1300,3);
    int id=0;
    while (id<100 && !p.employed(id,0)) ++id;
    REQUIRE(id<100);
    p.minute=420;
    p.history[id].friend_id=402;
    p.history[id].meetings=3;
    p.shops[1].stock=8; p.lastHour=7;
    p.director.zone=2; p.director.event=Event::Market;
    p.director.phase=Phase::Active; p.director.until=110; p.referenceClock=83;
    p.continuity.parking.push_back({2,181,14,-65.125f,31,43.25f});
    p.continuity.stays[26]={26,1,3,7,9,0,3,true,1,2,-1,12.5f};
    p.incident({0,1,id,3,1,426,2.1f,9.3f},{202,203,204,205,206},83);
    REQUIRE(p.continuity.journal.size()==1);
    REQUIRE(p.continuity.find(id)->care.visitor==401);
    REQUIRE(p.continuity.recall(401,420)->response==Response::Visit);
    REQUIRE(p.continuity.recall(202,420,1)->event.patient==id);
    REQUIRE(p.continuity.recall(202,420,0,426));
    CHECK_FALSE(p.continuity.recall(202,420,0,425));
    CHECK_FALSE(p.continuity.recall(300,420));
    CHECK(p.continuity.delayed(1,480));
    p.minute=480; p.hourChange(8);
    CHECK(p.shops[1].stock==8);
    CHECK(p.plan(id,10,1,0).routine==Routine::Home);
    const auto bytes=p.encode();
    Population q; q.init(29,1300,3);
    REQUIRE(q.restore(bytes));
    CHECK(q.encode()==bytes);
    CHECK(q.character(id).caution==p.character(id).caution);
    CHECK(q.director.phase==Phase::Active);
    CHECK(q.director.until==27);
    CHECK(q.continuity.parking.front().remaining==43.25f);
    CHECK(q.continuity.stays.at(26).remaining==12.5f);
    CHECK(q.continuity.recall(202,480,1)->strength(480)<1.f);
    q.supply(1,5);
    CHECK_FALSE(q.continuity.delayed(1,480));
    CHECK(q.shops[1].stock==24);
    q.minute=1350;
    q.settle(id,q.minute);
    CHECK(q.history[id].life.shifts==0);
    CHECK(q.continuity.find(id)->care.visits==1);
    CHECK(q.history[id].life.companion==402);
    q.minute=2500;
    CHECK_FALSE(q.on_leave(id,q.minute));
    CHECK(q.limping(id));
    q.minute=5200;
    CHECK_FALSE(q.limping(id));
    CHECK_FALSE(q.continuity.recall(202,q.minute,1));
    REQUIRE(p.restore(q.encode()));
}

TEST_CASE("town: sparse memories are bounded, network IDs stay private and numeric corruption fails atomically","[town][continuity]") {
    using namespace npc::town;
    Population p; p.init(91,1000,2);
    for (int i=0;i<80;++i) {
        p.minute=i;
        p.incident({0,0,2,1,2879,100u+unsigned(i),-20,2},{10,11},12.f);
    }
    CHECK(p.continuity.journal.size()==48);
    CHECK(p.continuity.find(10)->memories.size()==4);
    CHECK_FALSE(p.limping(2));
    CHECK(p.continuity.recall(10,79,2879));
    const auto bytes=p.encode();
    Population q; q.init(91,1000,2);
    REQUIRE(q.restore(bytes));
    CHECK_FALSE(q.continuity.recall(10,79,2879));
    CHECK(q.continuity.recall(10,79,0,179));
    auto damaged=bytes;
    const auto at=damaged.find("40 0 0");
    REQUIRE(at!=std::string::npos);
    damaged[at]='3';
    CHECK_FALSE(q.restore(damaged));
    CHECK_FALSE(q.restore(bytes.substr(0,bytes.size()-3)));
    CHECK(q.encode()==bytes);
    q.continuity.expire(15*1440);
    CHECK(q.continuity.journal.empty());
    CHECK(q.continuity.people.empty());
}

TEST_CASE("town: explicit shutdown saves, recovery never rotates a corrupt primary, replicas leave the world alone","[town][continuity]") {
    namespace fs=std::filesystem;
    const std::string path=(fs::temp_directory_path()/("vibe-living-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".town")).string();
    struct Cleanup {
        std::string file;
        ~Cleanup(){ for (auto ending:{"",".bak",".tmp",".bak.tmp"}) { std::error_code ec; fs::remove(file+ending,ec); } }
    } cleanup{path};
    auto read=[&](std::string suffix="") {
        std::ifstream input(path+suffix,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input),{});
    };
    auto start=[&](npc::World& w) {
        w.configure_town(path,{},1000);
        REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
        w.set_road(ring_road());
        w.set_time_of_day(9);
        w.populate(7);
        run(w,1.f);
    };
    std::string first;
    {
        npc::World w; start(w);
        REQUIRE(w.save_now());
        first=read();
        REQUIRE(first.starts_with("town8 "));
        w.set_time_of_day(13);
        run(w,1.f);
        REQUIRE(w.save_now());
        CHECK(read()!=first);
        CHECK(read(".bak")==first);
    }
    std::ofstream(path,std::ios::trunc)<<"town7 broken";
    {
        npc::World w; start(w);
        CHECK_FALSE(w.town_stats().save_error);
        REQUIRE(w.save_now());
        CHECK(read(".bak")==first);
        npc::town::Population p; p.init(7,1000,1);
        REQUIRE(p.restore(read()));
        CHECK(p.minute==9*60);
        std::vector<npc::View> replica;
        w.show(replica);
        const auto before=read();
        w.road_incident(0,9,false,1,42);
        REQUIRE(w.save_now());
        CHECK(read()==before);
    }
    std::ofstream(path,std::ios::trunc)<<"bad";
    std::ofstream(path+".bak",std::ios::trunc)<<"bad backup";
    {
        npc::World w; start(w);
        CHECK(w.town_stats().save_error);
        CHECK_FALSE(w.save_now());
    }
    CHECK(read()=="bad");
    CHECK(read(".bak")=="bad backup");
}

TEST_CASE("town: excess legacy identities stay archived without losing their savings","[town][housing]") {
    namespace fs=std::filesystem;
    const auto path=fs::temp_directory_path()/("vibe-town-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".town");
    struct Cleanup {
        fs::path file;
        ~Cleanup(){ std::error_code ec; fs::remove(file,ec); }
    } cleanup{path};
    {
        std::ofstream out(path);
        REQUIRE(out.good());
        out<<"town3 7 10000\n1 12\n10 3 0\n9999 0 0 1 0 0 0 0 111 2 0 0 0\nend\n";
    }
    {
        npc::World w;
        w.configure_town(path.string(),{},0);
        REQUIRE(w.load_site(VIBE_SOURCE_DIR "/levels/city/places/service_station/gasstation.nav",glm::vec3(0)));
        w.set_road(ring_road());
        REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/shoreside/shoreside.nav",glm::vec3(900,0,0)));
        w.populate(7);
        w.set_time_of_day(15);
        run(w,1.f);
        REQUIRE_FALSE(w.town_stats().save_error);
        CHECK(w.town_stats().archived==8700);
        CHECK(w.town_stats().meals==2600);
    }
    npc::town::Population saved;
    saved.init(7,10000,2);
    std::ifstream input(path);
    REQUIRE(saved.restore(std::string(std::istreambuf_iterator<char>(input),{})));
    CHECK(saved.history[9999].cash==111);
    CHECK(saved.history[9999].life.through==-1);
    CHECK(saved.history[1224].life.meals==2);
}

TEST_CASE("town: rent, vacancies, changing contracts and saved leases","[town][housing]") {
    using namespace npc::town;
    auto housing=read_housing(VIBE_SOURCE_DIR "/levels/city/places/shoreside");
    housing.shoreZone=1;
    Population p;
    p.init(92,housing.target(),2); p.housing=housing; p.tower=true;
    p.assign_homes({});
    int changes=0, moves=0;
    for (int i=0;i<p.stats.population;++i) {
        changes+=p.employed(i,0)!=p.employed(i,14);
        if (p.unit(i)>320 && i<npc::kTownSlots) p.history[i].cash=0;
    }
    REQUIRE(changes>0);
    p.minute=42*1440;
    for (int i=0;i<p.stats.population;++i) {
        p.settle(i,p.minute);
        auto& h=p.history[i];
        REQUIRE(h.life.nights==42);
        REQUIRE(h.life.rentPaid>0);
        REQUIRE(h.cash>=0);
        moves+=h.life.moves;
    }
    REQUIRE(moves>0);
    Population q;
    q.init(92,housing.target(),2); q.housing=housing; q.tower=true;
    REQUIRE(q.restore(p.encode()));
    q.assign_homes({});
    CHECK(q.homes==p.homes);
    for (int u=0;u<kFlats;++u) {
        REQUIRE(p.tenants[u]<=3);
        REQUIRE(p.tenants[u]==p.inside[u]);
        REQUIRE(p.tenants[u]==q.tenants[u]);
    }
}

TEST_CASE("town: Shoreside residents wake and walk from their homes","[town][housing]") {
    npc::World w;
    w.configure_town("",{},0);
    REQUIRE(w.load_site(VIBE_SOURCE_DIR "/levels/city/places/service_station/gasstation.nav",glm::vec3(0)));
    w.set_road(ring_road());
    const glm::vec3 at(900,0,0);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/shoreside/shoreside.nav",at));
    w.populate(7);
    w.set_eyes({at+glm::vec3(0,1.7f,-98)});
    auto outside=[&] {
        int n=0;
        for (auto& v:w.state()) if (!v.hidden && v.kind==npc::Kind::Person &&
            v.pos.x>800 && v.civic.home>=100000 && !v.civic.atHome) ++n;
        return n;
    };
    w.set_time_of_day(2);
    run(w,2.f);
    int night=outside();
    REQUIRE(night==0);
    std::array<uint32_t,npc::kTownSlots> overnight{};
    int sleepers=0;
    for (auto& v:w.state()) if (!v.hidden && v.pos.x>800 && v.pose==npc::Pose::Sit && v.style==6) {
        ++sleepers;
        REQUIRE(v.civic.atHome);
        REQUIRE_FALSE(v.civic.canChat);
        REQUIRE(v.civic.resident!=0);
        REQUIRE(v.civic.home>=100000);
        REQUIRE(v.id<overnight.size());
        overnight[v.id]=v.civic.resident;
        REQUIRE(v.pos.y>.7f);
    }
    REQUIRE(sleepers==34);
    w.set_time_of_day(9);
    run(w,5.f);
    REQUIRE(outside()>night+15);
    bool walking=false, dogs=false;
    for (auto& v:w.state()) if (!v.hidden && v.pos.x>800 && v.civic.home>=100000) {
        REQUIRE(v.id<overnight.size());
        REQUIRE(overnight[v.id]==v.civic.resident);
        REQUIRE_FALSE(v.civic.atHome);
        walking|=v.pose==npc::Pose::Walk;
        dogs|=v.item==uint8_t(npc::Item::Leash);
    }
    CHECK(walking);
    CHECK(dogs);
}

TEST_CASE("town: sleeping visitors leave a staffed site quiet until morning","[town][housing]") {
    npc::World w;
    w.configure_town("",{},0);
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    const glm::vec3 at(900,0,0);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/spotting/spotting.nav",at));
    w.set_time_of_day(2);
    w.populate(7);
    w.set_eyes({at+glm::vec3(0,2,60)});
    w.set_eye_dirs({glm::vec2(0,-1)});
    auto visitors=[&] {
        int n=0;
        for (const auto& v:w.state()) {
            if (v.kind!=npc::Kind::Person || v.pos.x<800 || v.hidden) continue;
            REQUIRE(v.civic.resident!=0);
            n+=v.civic.canChat;
        }
        return n;
    };
    run(w,3.f);
    REQUIRE(visitors()==0);
    w.set_time_of_day(11);
    run(w,3.f);
    CHECK(visitors()==0); // watched, no new people appearing at the fence
    w.set_eye_dirs({glm::vec2(0,1)});
    run(w,4.f);
    REQUIRE(visitors()>0);
    bool photographer=false;
    for (const auto& v:w.state()) if (v.civic.canChat && !v.hidden && v.pos.x>800) {
        const auto who=w.contact(v.id,int(v.civic.resident));
        if (who.person.hobby=="photography") {
            CHECK(v.item==uint8_t(npc::Item::Camera));
            photographer=true;
        }
    }
    CHECK(photographer);
    CHECK(w.sane());
}

TEST_CASE("town: inline sites do not shift housing or site navigation indices","[town][housing]") {
    npc::World w;
    w.configure_town("",{},0);
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    const glm::vec3 at(900,0,0);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/shoreside/shoreside.nav",at));
    w.populate(7);
    REQUIRE(w.town_stats().dwellings==632);
    REQUIRE(w.town_stats().population==1300);
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.populate(7);
    CHECK(w.town_stats().dwellings==npc::town::kFlats);
}

TEST_CASE("town: joining another host flushes local progress once","[town][save]") {
    namespace fs=std::filesystem;
    const auto path=fs::temp_directory_path()/("vibe-handoff-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".town");
    struct Cleanup {
        fs::path file;
        ~Cleanup(){ std::error_code ec; fs::remove(file,ec); }
    } cleanup{path};
    npc::World w;
    w.configure_town(path.string(),{},1024);
    REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
    w.set_road(ring_road());
    w.populate(7);
    w.set_time_of_day(14.f);
    run(w,1.f);
    REQUIRE(w.town_stats().meals==2048);
    w.show({});
    std::ifstream file(path);
    REQUIRE(file.good());
    npc::town::Population saved;
    saved.init(7,1024,1);
    REQUIRE(saved.restore(std::string(std::istreambuf_iterator<char>(file),{})));
    CHECK(saved.history[200].life.meals==2);
}

TEST_CASE("town: a larger district does not backdate the rent of new arrivals","[town][save]") {
    namespace fs=std::filesystem;
    const auto path=fs::temp_directory_path()/("vibe-growth-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".town");
    struct Cleanup {
        fs::path file;
        ~Cleanup(){ std::error_code ec; fs::remove(file,ec); }
    } cleanup{path};
    npc::town::Population old;
    old.init(7,1225,2);
    old.minute=120*1440+840;
    for (int i=0;i<1225;++i) old.settle(i,old.minute);
    std::ofstream(path)<<old.encode();
    {
        npc::World w;
        w.configure_town(path.string(),{},0);
        REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
        w.set_road(ring_road());
        REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/shoreside/shoreside.nav",glm::vec3(900,0,0)));
        w.set_time_of_day(14);
        w.populate(7);
        run(w,1.f);
        CHECK(w.town_stats().meals==0);
    }
    npc::town::Population after;
    after.init(7,1300,2);
    std::ifstream input(path);
    REQUIRE(after.restore(std::string(std::istreambuf_iterator<char>(input),{})));
    CHECK(after.history[1224].life.meals==old.history[1224].life.meals);
    CHECK(after.history[1225].life.through==old.minute);
    CHECK(after.history[1225].life.rentPaid==0);
    CHECK(after.history[1225].cash==35);
}

TEST_CASE("The range excludes hiker spawns even when the site is asleep", "[npc][gallery]") {
    // At this seed the first hiker would appear in the middle of the lanes.
    // Move the entire site to check that its exclusion is in package coordinates.
    const glm::vec3 site(777,61,-460);
    auto hiker_count=[&](bool with_range) {
        npc::World w;
        REQUIRE(w.load_site_text(kSite,glm::vec3(0)));
        if (with_range) REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/gallery/gallery.nav",site));
        w.set_ground([](float,float){return 61.f;},[](float,float){return true;});
        w.set_time_of_day(23.f);
        w.populate(10,0);
        w.set_eyes({site+glm::vec3(-82,1,131)});
        run(w,.55f);
        int count=0;
        for (const auto& person:w.state()) {
            const auto p=person.pos-site;
            if (!person.hidden && person.kind==npc::Kind::Person &&
                std::abs(p.x+12)<25 && std::abs(p.z-45)<60) ++count;
        }
        return count;
    };
    CHECK(hiker_count(false)==1);
    CHECK(hiker_count(true)==0);
}

TEST_CASE("Gulls Eye keeps walkers off the lanes while visitors use the bays", "[npc][gallery]") {
    npc::World w;
    REQUIRE(w.load_site_text(kSite, glm::vec3(0)));
    const glm::vec3 site(532,61,1918);
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/gallery/gallery.nav",site));
    w.set_ground([](float,float){return 61.f;},[](float,float){return true;});
    w.set_time_of_day(14.f);
    w.populate(10,0);
    w.set_eyes({site+glm::vec3(-12,1,50)});
    int guests=0, passing=0, fleeing=0;
    for (int step=0;step<2400;++step) {
        if (step==1900) {
            npc::Threat t;
            t.kind=npc::ThreatKind::Shot; t.loud=npc::crowd::kShotDb;
            t.pos=site+glm::vec3(-12,1,-9);
            w.threat(t);
        }
        w.update(.05f);
        int ready=0;
        for (const auto& person:w.state()) {
            if (person.hidden || person.kind!=npc::Kind::Person) continue;
            const auto p=person.pos-site;
            if (std::abs(p.x)>60 || p.z < -45 || p.z>120) continue;
            if (p.x>=-26 && p.x<=2 && p.z>=2.f && p.z<=105.5f) {
                CAPTURE(step,person.id,p.x,p.z);
                FAIL("A person entered the target field");
            }
            if (p.x<0 && std::abs(p.z-1.f)<.1f && person.style==npc::gallery::style) ++ready;
            if (person.pose==npc::Pose::Walk && p.z>8) ++passing;
            if (step>1900 && person.pose==npc::Pose::Run) ++fleeing;
        }
        guests=std::max(ready,guests);
    }
    CHECK(guests==3);
    CHECK(passing>0);
    CHECK(fleeing>0);
    w.set_time_of_day(18.f);
    run(w,1.f);
    for (const auto& person:w.state())
        if (!person.hidden && person.kind==npc::Kind::Person)
            CHECK(person.style!=npc::gallery::style);
    CHECK(w.sane());
}

static void populate_all_sites(npc::World& w) {
    w.configure_town("",{},0);
    const std::string root=VIBE_SOURCE_DIR "/levels/city/places/";
    REQUIRE(w.load_site(root+"service_station/gasstation.nav",glm::vec3(0)));
    w.set_road(ring_road());
    int index=0;
    for (auto file:{"office/office.nav","launch_site/site.nav","launch_gate/gate.nav","airfield/airfield.nav",
                    "quarry/quarry.nav","works_depot/depot.nav","shoreside/shoreside.nav","beach/beach.nav",
                    "power_station/station.nav","spotting/spotting.nav","mall/mall.nav","harbor/harbor.nav",
                    "quayside/quayside.nav","hospital/people.nav","gallery/gallery.nav"}) {
        INFO(file);
        REQUIRE(w.add_site(root+file,glm::vec3(1000.f*++index,0,0)));
    }
    w.populate(20261124u);
}

TEST_CASE("town: Shoreside remains populated with all authored navigation sites","[town][housing]") {
    npc::World w;
    populate_all_sites(w);
    w.set_eyes({glm::vec3(7000,2,-100)});
    w.set_time_of_day(2);
    run(w,2.f);
    int asleep=0;
    for (auto& v:w.state()) if (!v.hidden && std::abs(v.pos.x-7000)<100 && v.pose==npc::Pose::Sit && v.style==6) ++asleep;
    INFO(w.agent_count());
    REQUIRE(asleep>0);
    CHECK(w.sane());
    std::printf("[town] multi-site load: %d agents, %d sleeping residents\n",int(w.agent_count()),asleep);
}

TEST_CASE("town: profile multi-site simulation ticks","[.tickbench]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    populate_all_sites(w);
    struct RestoreMeter {
        bool enabled=npc::cost::on();
        ~RestoreMeter() { npc::cost::enable(enabled); }
    } meter;
    npc::cost::enable(true);
    for (int site:{7,11,0}) {
        w.set_eyes({glm::vec3(site*1000.f,2,0)});
        w.set_time_of_day(site==7 ? 8.f : site==11 ? 13.f : 19.f);
        std::string line;
        std::vector<uint8_t> wire;
        uint32_t checksum=0;
        std::vector<double> samples;
        for (int tick=0;tick<2000;++tick) {
            const auto start=std::chrono::steady_clock::now();
            w.update(.1f);
            samples.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
            npc::cost::end_frame(line,2000);
            if (tick%10==9) {
                w.serialize(wire);
                for (uint8_t b:wire) checksum=31*checksum+b;
            }
        }
        std::sort(samples.begin(),samples.end());
        std::printf("site %d, %d agents, us/tick median %.1f p95 %.1f checksum %u %s\n",
                    site,int(w.agent_count()),samples[1000],samples[1900],checksum,line.c_str());
        REQUIRE(w.sane());
    }
}

TEST_CASE("An injured officer slows in the simulation and can resume pursuit after recovery","[npc][police][injury]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    const int car=police_at_scene(w);
    const int id=police_officer_out(w,car);
    REQUIRE(id>=0);
    const auto start=w.state()[id].pos;
    w.set_eyes({start+glm::vec3(0,2,2)});
    REQUIRE(w.fight(id,true,start+glm::vec3(9,0,0),3.6f));
    w.injury_pace(id,.39f);
    run(w,1.f);
    const float distance=glm::distance(start,w.state()[id].pos);
    CHECK(distance>.2f);
    CHECK(distance<.5f);
    CHECK(w.state()[id].speed<=.391f);
    CHECK(w.state()[id].pose==npc::Pose::Walk);
    w.injury_pace(id,0.f);
    run(w,1.f);
    CHECK(w.state()[id].pose==npc::Pose::Run);
    CHECK(glm::distance(start,w.state()[id].pos)>2.f);
    CHECK(w.sane());
}

TEST_CASE("npc police: an officer accelerates, runs across the scene and settles at the assigned point","[npc][police][motion]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    const int car=police_at_scene(w);
    const int id=police_officer_out(w,car);
    REQUIRE(id>=0);
    const auto start=w.state()[id].pos;
    w.set_eyes({start+glm::vec3(0,2,2)});
    const auto destination=start+glm::vec3(5,0,0);
    REQUIRE(w.fight(id,true,start,0.f,false,start+glm::vec3(0,0,-12)));
    run(w,.5f);
    REQUIRE(w.fight(id,true,destination,3.6f,false,start+glm::vec3(0,0,-12)));
    bool running=false, slowing=false;
    for (int i=0;i<32;++i) {
        w.update(npc::kStep);
        const auto& v=w.state()[id];
        REQUIRE_FALSE(v.hidden);
        REQUIRE(v.speed<=3.61f);
        if (v.pose==npc::Pose::Run) running=true;
        if (running && v.pose==npc::Pose::Walk) slowing=true;
    }
    CHECK(running);
    CHECK(slowing);
    CHECK(w.state()[id].pose==npc::Pose::Stand);
    CHECK(glm::distance(w.state()[id].pos,destination)<.3f);
    CHECK(w.fight(id,false));
    CHECK(w.sane());
}

TEST_CASE("island traffic reserves eight dispersed patrols before other sites fill the world", "[npc][patrol]") {
    npc::World w;
    npc::Road road;
    road.length = 12000.0f;
    road.at = [](float s, glm::vec3& p, glm::vec2& d) {
        p = glm::vec3(s, 0, 0); d = glm::vec2(1, 0); return true;
    };
    w.set_road(road);
    npc::station::Setup station;
    station.cars = 0;
    station.plan.ok = true;
    station.plan.bays.resize(1);
    w.set_police_station(station);
    w.populate(42, 26);
    std::vector<npc::World::PoliceUnit> units;
    w.police_units(units);
    REQUIRE(units.size() == 8);
    for (int i = 0; i < 8; ++i) {
        CHECK(units[i].able);
        const float gap = i ? units[i].pos.x - units[i-1].pos.x : units.front().pos.x + road.length - units.back().pos.x;
        CHECK(gap > 900.0f);
        CHECK(gap < 2250.0f);
    }
}

TEST_CASE("a hold asked over the network ends by itself", "[npc][talkhold]") {
    npc::World w;
    const int id = begin_straight_walk(w);
    const glm::vec3 eye = w.state()[size_t(id)].pos + glm::vec3(1.0f, 1.6f, 0.0f);
    REQUIRE(w.hold(id, true, eye, 6.0f));
    run(w, 4.0f);
    const glm::vec3 at = w.state()[size_t(id)].pos;
    REQUIRE(w.hold(id, true, eye, 6.0f));                 // (told again: the six seconds begin anew)
    run(w, 4.0f);
    CHECK(glm::distance(w.state()[size_t(id)].pos, at) < 0.02f);
    run(w, 12.0f);
    CHECK(glm::distance(w.state()[size_t(id)].pos, at) > 0.5f);      // (nobody spoke any more: he walks on)
}

// A GATE AND ITS GUARDS (2026-12-31): a site with guards was taken for an airbase, with two more on the way between its buildings. The launch site's
// gate and the power station have none: the two stood in each other on the first node, in the middle of the road, for good.
TEST_CASE("npc: nobody stands about at a site that has nothing for him to do", "[npc][gate]") {
    for (const char* nav : { "launch_gate/gate.nav", "power_station/station.nav" }) {
        const glm::vec3 at(1500.0f, 36.0f, 830.0f);
        npc::World w;
        REQUIRE(w.load_site_text(kSite, glm::vec3(0)));
        REQUIRE(w.add_site((std::string(VIBE_SOURCE_DIR "/levels/city/places/") + nav).c_str(), at));
        w.set_road(ring_road());
        w.populate(20261231u, 0);
        w.set_eyes({ at });
        for (float t = 0.0f; t < 20.0f; t += npc::kStep) w.update(npc::kStep);
        const auto& v = w.state(); int seen = 0;
        const auto there = [&](const npc::View& p) { return p.kind == npc::Kind::Person && !p.hidden && glm::distance(p.pos, at) < 250.0f; };
        for (size_t i = 0; i < v.size(); ++i) {
            if (!there(v[i])) continue;
            ++seen;
            for (size_t j = i + 1; j < v.size(); ++j) if (there(v[j])) { CAPTURE(nav, i, j, v[i].pos.x - at.x, v[i].pos.z - at.z); CHECK(glm::distance(v[i].pos, v[j].pos) > 0.3f); }
        }
        CHECK(seen >= 4);      // (the guards are at their posts)
    }
}

// ------------------------------------------------------------------------------------------------ over a rail (npc_hop.cpp)
namespace {
// A road's rail 0.71 m high, `at` metres east of `from`, along z; it stops who walks into it, as the engine's does.
void rail_east_of(npc::World& w, glm::vec3 from, float at, float high = 0.71f) {
    static std::vector<game::Bar> bar;
    bar = { game::Bar{ from + glm::vec3(at, 0.0f, 0.0f), { 0.0f, 1.0f }, 20.0f, 0.06f, high } };
    w.set_solid([from, at](glm::vec3 p, float r) { return std::abs(p.x - from.x - at) < r + 0.06f && std::abs(p.z - from.z) < 20.0f; });
    w.set_barrier([from](glm::vec3 feet, glm::vec2 way, float v, game::VaultPlan& plan) {
        static float floor_y; floor_y = from.y;
        game::VaultWorld k; k.bars = bar; k.ground = [](void*, float, float) { return floor_y; };
        return game::find_climb(feet + glm::vec3(0.0f, 0.9f, 0.0f), 0.9f, way, v, true, v > 2.2f, true, false, {}, 0, &k, plan);
    });
}
}

TEST_CASE("an officer goes over a rail with both hands, and only when where he goes lies beyond it", "[npc][police][hop]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    const int id = police_officer_out(w, police_at_scene(w));
    REQUIRE(id >= 0);
    const glm::vec3 start = w.state()[size_t(id)].pos;
    w.set_eyes({ start + glm::vec3(0, 2, 2) });
    rail_east_of(w, start, 3.0f);
    // up to it: no further
    REQUIRE(w.fight(id, true, start + glm::vec3(2.3f, 0, 0), 3.6f));
    for (int i = 0; i < 60; ++i) { w.update(npc::kStep); REQUIRE(w.state()[size_t(id)].act != npc::Act::Hop); }
    REQUIRE(w.state()[size_t(id)].pos.x < start.x + 2.9f);
    // and now to a place beyond it, from a start
    REQUIRE(w.fight(id, true, start + glm::vec3(-1.0f, 0, 0), 3.6f));
    run(w, 3.0f);
    const glm::vec3 to = start + glm::vec3(9.0f, 0, 0);
    REQUIRE(w.fight(id, true, to, 3.6f));
    REQUIRE(w.officer_gun(id, true));                                   // (his pistol out, and told so all the while)
    float highest = 0.0f, hopped = 0.0f, most = 0.0f;
    glm::vec3 was = w.state()[size_t(id)].pos;
    int over = 0;
    for (float t = 0.0f; t < 7.0f; t += npc::kStep) {
        w.update(npc::kStep);
        CHECK(w.officer_gun(id, true));
        const npc::View v = w.state()[size_t(id)];
        most = std::max(most, glm::distance(v.pos, was));
        was = v.pos;
        highest = std::max(highest, v.pos.y - start.y);
        if (v.act == npc::Act::Hop) {
            hopped += npc::kStep; over = 1;
            CHECK(int(v.style) == int(game::ClimbKind::Hurry));
            CHECK((v.item & 15) == 0);                                  // (his hands are empty)
            CHECK(std::abs(v.aim.x - start.x - 3.0f) < 0.02f);          // (they are on the rail)
            CHECK(std::abs(v.aim.y - start.y - 0.71f) < 0.02f);
        } else CHECK(std::abs(v.pos.x - start.x - 3.0f) > 0.25f);       // (never in the rail on his feet)
    }
    INFO("over it for " << hopped << " s, highest " << highest << " m, the longest step " << most << " m");
    CHECK(over == 1);
    CHECK(hopped > 0.7f);
    CHECK(hopped < 1.6f);
    CHECK(most < 4.2f * npc::kStep + 0.02f);
    CHECK(highest < 0.35f);
    CHECK(glm::distance(was, to) < 0.5f);
    CHECK(std::abs(was.y - start.y) < 0.02f);
    CHECK(npc::Item(w.state()[size_t(id)].item & 15) == npc::Item::Pistol);      // (and drawn again)
    CHECK(w.sane());
}

TEST_CASE("nobody goes over a wall that is too high: it stops him", "[npc][police][hop]") {
    npc::World w;
    w.set_road(oval_road());
    w.populate(11);
    const int id = police_officer_out(w, police_at_scene(w));
    REQUIRE(id >= 0);
    const glm::vec3 start = w.state()[size_t(id)].pos;
    w.set_eyes({ start + glm::vec3(0, 2, 2) });
    rail_east_of(w, start, 3.0f, 1.9f);
    REQUIRE(w.fight(id, true, start + glm::vec3(9.0f, 0, 0), 3.6f));
    for (int i = 0; i < 200; ++i) { w.update(npc::kStep); REQUIRE(w.state()[size_t(id)].act != npc::Act::Hop); REQUIRE(w.state()[size_t(id)].pos.x < start.x + 3.0f); }
}
