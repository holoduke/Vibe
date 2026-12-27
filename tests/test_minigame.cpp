// Mini games (src/game/minigame.h): the level's file, the machine every game goes through; and the first game, the
// dirt track's race (src/game/race.h, src/game/race_cars.h): laps by ordered gates, places, and FOUR AI DRIVERS in
// cage cars racing three laps of the home track without passing through each other. Tags [minigame], [minigame][race].
#include "game/minigame.h"
#include "game/race.h"
#include "game/car_review.h"
#include "game/race_weekend.h"
#include "game/circuit_strategy.h"
#include "engine/car_air.h"
#include "engine/driving_wheel.h"
#include "engine/track_setup.h"
#include "engine/car_engine.h"
#include "game/race_cars.h"
#include "engine/car_damage.h"
#include "engine/race_track.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <fstream>
#include <sstream>

using namespace vibe;
using namespace vibe::game;
using Catch::Matchers::WithinAbs;

TEST_CASE("Live damage uploads retain the first two crash shapes for replay", "[race][carreview]") {
    uint32_t revision[4]{};
    int current=-1;
    for (uint32_t change=1;change<=20;++change) {
        const int next=car_review::write_slot(current,revision,change<11 ? 1:11);
        REQUIRE(next>=0);
        REQUIRE(next<4);
        CHECK(next!=current);
        revision[next]=change;
        current=next;
        auto saved=[&](uint32_t n){return std::find(revision,revision+4,n)!=revision+4;};
        if (change>=2 && change<=10) { CHECK(saved(1)); CHECK(saved(2)); }
        if (change>=11) { CHECK(saved(10)); CHECK(saved(11)); }
    }
}

TEST_CASE("The one second speed trace keeps the cursor and the initial impact in view", "[race][carreview]") {
    using vibe::car_review::Window;
    const auto at=Window::around(2,7,5,5);
    CHECK(at.first==4.75f);
    CHECK(at.last==5.75f);
    for (float marker:{-100.f,2.f,5.f,7.f}) for (int i=0;i<=200;++i) {
        const float t=2.f+i*.025f;
        const auto w=Window::around(2,7,t,marker);
        CHECK(w.first>=2);
        CHECK(w.last<=7);
        CHECK(w.first<=t);
        CHECK(w.last>=t);
    }
    const auto shortClip=Window::around(2,2.1f,2,2);
    CHECK(shortClip.first==2);
    CHECK(shortClip.last==2.1f);
}

TEST_CASE("Replay steps onto the exact damage sample as crash capture speeds up", "[race][carreview]") {
    struct Frame { float time; };
    const std::vector<Frame> frames{{5.f},{5.033f},{5.050f},{5.066f}};
    car_review::Cursor head{5.f};
    auto tick=[&](int step,bool pause=false,bool jump=false) {
        return head.update(frames,.01f,pause,step,jump,5.033f);
    };
    CHECK(tick(0));
    CHECK(head.index(frames)==0);
    CHECK(tick(0,false,true));
    CHECK(head.paused);
    CHECK(head.index(frames)==1);
    CHECK(tick(0));
    CHECK(head.time==frames[1].time);
    CHECK(tick(1));
    CHECK(head.index(frames)==2);
    CHECK(tick(-1));
    CHECK(tick(-1));
    CHECK(tick(-1));
    CHECK(head.time==frames.front().time);
    CHECK(tick(0,true));
    CHECK_FALSE(head.paused);
    CHECK(tick(1));
    CHECK(head.index(frames)==1);
    CHECK(tick(1));
    CHECK(tick(1));
    CHECK(tick(1));
    CHECK(head.index(frames)==3);
    CHECK_FALSE(tick(0,true));
}

TEST_CASE("A damaged plane, floor stall and a close wake change aero balance", "[race][stint]") {
    TrackSetup q; q.active=true;
    auto aero=[&](float front,float rear,float floor,float ride,float draft) {
        return air::forces(3.3f,.6f,55,.45f,ride,ride,draft,front,rear,floor,q);
    };
    const auto normal=aero(0,0,0,0,0);
    const auto broken=aero(1,0,0,0,0);
    CHECK(broken.front<normal.front*.65f);
    CHECK(broken.rear==normal.rear);
    CHECK(aero(0,1,0,0,0).rear<normal.rear*.65f);
    CHECK(aero(0,0,1,0,0).front<normal.front);
    CHECK(aero(0,0,0,.026f,0).front>normal.front);
    CHECK(aero(0,0,0,.060f,0).front<normal.front);
    const auto wake=aero(0,0,0,0,1);
    CHECK(wake.drag<normal.drag);
    CHECK(wake.front/wake.rear<normal.front/normal.rear);
}

TEST_CASE("Rubber, marbles, rain, compound and driver decisions share a circuit", "[race][stint]") {
    race::SurfaceHistory asphalt;
    TrackSetup line,dirty; line.active=dirty.active=true;
    for (int i=0;i<80;i++) asphalt.pass(line,.125f,0,2,.19f,0);
    asphalt.pass(dirty,.125f,3.8f,0,0,0);
    CHECK(line.rubber>.4f);
    CHECK(line.dry>.4f);
    CHECK(dirty.marbles>.2f);
    CHECK(air::surface(line,0,0)>air::surface(dirty,0,0));
    asphalt.clock=90;
    asphalt.pass(line,.125f,0,0,0,1);
    CHECK(line.dry==0);
    const float slick=air::surface(line,1,0);
    line.compound=2;
    CHECK(air::surface(line,1,0)>slick);
    race::Strategy driver;
    driver.start({},1,.7f);
    CHECK(driver.tune.compound==2);
    const auto initial=driver.tune.fuel;
    driver.live.fuel_flow=.035f;
    driver.run(.5f,10,40,.5f,15,1);
    CHECK(driver.tune.fuel<initial);
    CHECK(driver.defence>0);
    const auto fresh=driver.speed_factor;
    driver.live.tyre[0].wear=.9f;
    driver.run(.5f,60,40,.5f,3,1);
    CHECK(driver.speed_factor<fresh);
    CHECK(driver.defence==0);
    CHECK(driver.recover>0);
}

TEST_CASE("Pit job duration follows damage and requested fuel, with independent service", "[race][stint]") {
    race::PitStop pit;
    pit.plan(0,0);
    CHECK(pit.duration==6);
    pit.plan(45,1);
    CHECK(pit.duration>40);
    pit.job=race::PitStop::Tyres; pit.plan(45,1);
    CHECK(pit.fuel_time==0);
    CHECK_FALSE(pit.step(true,0,3));
    CHECK_FALSE(pit.step(true,2,.5f));
    CHECK(pit.stopped==0);
    CHECK(pit.step(true,0,3.3f));
    CHECK_FALSE(pit.step(false,0,.5f));
    pit.job=race::PitStop::Fuel; pit.plan(16,1);
    CHECK(pit.rubber_time()==0);
    CHECK(pit.duration>6);
    CHECK(pit.duration<7);
}

TEST_CASE("Reference traces compare the same distance and wheel output is bounded", "[race][stint]") {
    race::LapTrace trace;
    for (int k=0;k<512;++k) trace.sample(0,0,k/512.f,{.2f*k,140,1,0},true);
    trace.sample(1,102.4f,.5f,{50,156,1,0},true);
    CHECK(trace.comparable);
    CHECK_THAT(trace.delta,WithinAbs(-1.2f,.001f));
    CHECK(trace.best[256].speed==140);
    CHECK(driving_wheel::pedal(-10000,10000)==1);
    CHECK(driving_wheel::pedal(10000,9999)==0);
    const float on=driving_wheel::feedback(0,12,.01f,1);
    CHECK(on>0);
    CHECK(on<=.031f);
    CHECK(driving_wheel::feedback(on,12,.15f,1)==0);
}

TEST_CASE("Northbank qualifies by lap time and awards three rounds by driver", "[race][weekend]") {
    race::Weekend w;
    w.format=race::Format::Championship;
    w.begin();
    std::array<race::Progress,race::grid> laps{};
    laps[4].best_lap=99; laps[5].best_lap=98;
    race::Order field{0,1,2,3,4,5};
    w.score(field,6);
    CHECK(w.round==0);
    w.qualify(laps,field);
    CHECK(w.slot[5]==0);
    CHECK(w.slot[4]==1);
    CHECK(w.slot[0]==2);
    w.score({5,4,3,2,1,0},5);
    CHECK(w.points[0]==0);
    CHECK(w.points[5]==10);
    w.score(field,6);
    w.score({5,0,1,2,3,4},6);
    CHECK(w.standings()[0]==5);
    CHECK(w.points[5]==21);
    w.begin();
    CHECK(w.round==0);
    CHECK(w.points[5]==0);
    CHECK(race::place_of(field,5)==5);
}

TEST_CASE("Cautions, drafting and setup respect circuit limits", "[race][weekend]") {
    race::RaceControl control;
    control.incident(20,false);
    CHECK(control.limit(975,1000)>0);
    CHECK(control.limit(250,1000)==0);
    control.incident(50,true);
    CHECK(control.limit(400,1000)==21);
    control.step(20);
    CHECK(control.limit(10,1000)==0);
    CHECK(race::wake(995,0,1000,{3,0,35})>.9f);
    CHECK(race::wake(995,0,1000,{3,4,35})==0);
    CHECK(race::wake(3,0,1000,{995,0,35})==0);
    TrackSetup q;
    q.active=true;
    q.change(0,20); q.change(1,-20); q.change(2,20); q.change(3,20); q.change(4,-20);
    CHECK(q.spring==1.2f);
    CHECK(q.differential==4);
    CHECK(q.psi==34);
    CHECK(q.wing==.6f);
    CHECK_THAT(q.brake_share(true,.65f)+q.brake_share(false,.65f),WithinAbs(1.65,.0001));
}

TEST_CASE("A flat spot passes under load once a turn, a seized diff disables only its axle", "[race][car_damage]") {
    FlatSpot flat;
    flat.step(.01f,50,15,.3f,200,3000);
    CHECK(flat.loss()==0);
    flat.step(.01f,0,15,.3f,1000,3000);
    const float depth=flat.loss();
    CHECK(depth>0);
    flat.step(.1f,31.415926f,10,.3f,0,3000);
    CHECK(flat.loss()==0);
    flat.step(.1f,31.415926f,10,.3f,0,3000);
    CHECK_THAT(flat.loss(),WithinAbs(depth,1e-6));
    car_engine::RunningGear gear;
    gear.axle_twist(1,.41f);
    CHECK(gear.transmission(0)==1);
    CHECK(gear.transmission(2)==0);
    CHECK(gear.transmission(3)==0);
}

namespace {
const race_track::Track& home_track() {
    static race_track::Track T;
    static bool done = false;
    if (!done) {
        std::string err;
        const bool ok = race_track::load(VIBE_SOURCE_DIR "/levels/city/world/home.track", T, &err);
        INFO(err);
        REQUIRE(ok);
        done = true;
    }
    return T;
}
minigame::Def race_def() { minigame::Def d; d.id = "race"; d.kind = "race"; d.name = "Race"; return d; }
}  // namespace

TEST_CASE("minigame: the level's file reads; a line not understood is refused with its number", "[minigame]") {
    std::ifstream f(VIBE_SOURCE_DIR "/levels/city/world/home.minigames");
    REQUIRE(f.good());
    std::stringstream ss; ss << f.rdbuf();
    std::vector<minigame::Def> defs; std::string err;
    INFO(err);
    REQUIRE(minigame::parse(ss.str(), defs, &err));
    REQUIRE(!defs.empty());
    const auto cup=std::find_if(defs.begin(),defs.end(),[](auto& d){ return d.id=="northbank"; });
    REQUIRE(cup!=defs.end());
    CHECK(cup->laps==2);
    CHECK(cup->kind=="race");
    const minigame::Def& d = defs[0];
    CHECK(d.kind == "race");
    CHECK(d.laps == 1);
    CHECK(d.countdown == 5.0f);
    CHECK(d.radius >= 2.0f);
    CHECK(d.prize[0] > d.prize[1]);
    CHECK(d.prize[1] > d.prize[2]);
    glm::vec2 at;
    CHECK(minigame::resolve(d, [](const std::string& id, glm::vec2& o) { o = glm::vec2(1339.6f, 2301.5f); return id == "track_grid"; }, at));
    CHECK_FALSE(minigame::resolve(d, [](const std::string&, glm::vec2&) { return false; }, at) != d.place.empty());

    CHECK_FALSE(minigame::parse("minigame a \"A\" kind race at 1 2\nminigame b \"B\" kind race at 1 2 lapz 3\n", defs, &err));
    CHECK(err.find("line 2") != std::string::npos);
    CHECK_FALSE(minigame::parse("minigame a \"A\" at 1 2\n", defs, &err));                    // no kind
    CHECK_FALSE(minigame::parse("minigame a \"A\" kind race\n", defs, &err));                 // nowhere
    CHECK_FALSE(minigame::parse("minigame a \"A\" kind race at 1 2\nminigame a \"B\" kind race at 3 4\n", defs, &err));
    REQUIRE(minigame::parse("# nothing\nminigame a \"A\" kind race at 1 2 radius 4 laps 5 countdown 3 prize 100 50 note \"x\"\n", defs, &err));
    CHECK(defs[0].laps == 5);
    CHECK(defs[0].prize[1] == 50);
    CHECK(defs[0].prize[2] == 0);
    CHECK(minigame::prize_for(defs[0], 0) == 100);
    CHECK(minigame::prize_for(defs[0], 3) == 0);
    CHECK(minigame::prize_for(defs[0], 0, false) == 0);
    CHECK(minigame::cash_text(0) == "$0");
    CHECK(minigame::cash_text(1250) == "$1,250");
    CHECK(minigame::cash_text(1000000) == "$1,000,000");
}

TEST_CASE("minigame: circle - join - five lights - run - result paid once - reset - circle again", "[minigame]") {
    minigame::Machine m;
    const minigame::Def def = race_def();
    const minigame::Config cfg;
    const float dt = 1.0f / 60.0f;
    minigame::In in;
    in.ready = true;
    CHECK(m.step(in, def, cfg, dt).entered == false);
    CHECK(m.phase == minigame::Phase::Idle);
    in.in_circle = true;
    for (int i = 0; i < 120; ++i) m.step(in, def, cfg, dt);
    CHECK(m.phase == minigame::Phase::Idle);
    in.start_pressed = true;
    CHECK(m.step(in, def, cfg, dt).entered);
    CHECK(m.phase == minigame::Phase::Armed);
    // out of the circle to a car: still about -> armed holds
    in.in_circle = false; in.nearby = true;
    for (int i = 0; i < 600; ++i) m.step(in, def, cfg, dt);
    CHECK(m.phase == minigame::Phase::Armed);
    in.joined = true;
    std::vector<int> beeps;
    int go = 0, frames = 0;
    for (; frames < 1000 && m.phase != minigame::Phase::Running; ++frames) {
        const minigame::Out o = m.step(in, def, cfg, dt);
        if (o.beep) beeps.push_back(o.beep);
        go += o.go ? 1 : 0;
    }
    CHECK(beeps == std::vector<int>{ 5, 4, 3, 2, 1 });
    CHECK(go == 1);
    CHECK_THAT(float(frames) * dt, WithinAbs(5.0f, 0.06f));
    // the game runs until it has its result; the reward is paid in that step and never again
    for (int i = 0; i < 300; ++i) CHECK(m.step(in, def, cfg, dt).pay == 0);
    in.done = true; in.place = 0;
    minigame::Out o = m.step(in, def, cfg, dt);
    CHECK(o.pay == def.prize[0]);
    CHECK(m.phase == minigame::Phase::Finished);
    int paid_again = 0;
    for (int i = 0; i < 60; ++i) paid_again += m.step(in, def, cfg, dt).pay;
    CHECK(paid_again == 0);
    // the results stay a few seconds even when dismissed at once, then the crew resets
    in.dismissed = true;
    CHECK(m.phase == minigame::Phase::Finished);
    for (int i = 0; i < 400 && m.phase == minigame::Phase::Finished; ++i) m.step(in, def, cfg, dt);
    CHECK(m.phase == minigame::Phase::Resetting);
    in = minigame::In{}; in.ready = false; in.in_circle = true; in.start_pressed = true;
    for (int i = 0; i < 600; ++i) m.step(in, def, cfg, dt);
    CHECK(m.phase == minigame::Phase::Resetting);                // (the crew is not done)
    in.reset_done = true; in.ready = true;
    m.step(in, def, cfg, dt);
    CHECK(m.phase == minigame::Phase::Idle);
    // still standing in the circle: it arms again only after stepping out and in
    for (int i = 0; i < 60; ++i) m.step(in, def, cfg, dt);
    CHECK(m.phase == minigame::Phase::Idle);
    in.in_circle = false; m.step(in, def, cfg, dt);
    in.in_circle = true; in.start_pressed = true; m.step(in, def, cfg, dt);
    CHECK(m.phase == minigame::Phase::Armed);
    CHECK(m.games == 1);
}

TEST_CASE("minigame: walking away disarms; giving up aborts without a reward; the grid not ready keeps the circle shut", "[minigame]") {
    const minigame::Def def = race_def();
    const minigame::Config cfg;
    const float dt = 1.0f / 60.0f;
    {
        minigame::Machine m; minigame::In in; in.in_circle = true; in.start_pressed = true;
        m.step(in, def, cfg, dt);
        in.in_circle = false; in.nearby = false;
        m.step(in, def, cfg, dt);
        CHECK(m.phase == minigame::Phase::Idle);
    }
    {
        minigame::Machine m; minigame::In in; in.in_circle = true; in.start_pressed = true; in.ready = false;
        for (int i = 0; i < 10; ++i) m.step(in, def, cfg, dt);
        CHECK(m.phase == minigame::Phase::Idle);
    }
    for (int when : { 0, 1 }) {
        minigame::Machine m; minigame::In in; in.in_circle = true; in.start_pressed = true;
        m.step(in, def, cfg, dt);
        in.joined = true; in.nearby = true;
        for (int i = 0; i < (when ? 400 : 30); ++i) m.step(in, def, cfg, dt);
        CHECK(m.phase == (when ? minigame::Phase::Running : minigame::Phase::Countdown));
        in.left = true;
        const minigame::Out o = m.step(in, def, cfg, dt);
        CHECK(o.aborted);
        CHECK(o.pay == 0);
        CHECK(m.phase == minigame::Phase::Resetting);
        CHECK(m.games == 0);
    }
}

TEST_CASE("minigame: leaving the area warns for `grace` seconds, coming back clears it, staying out fails the game", "[minigame]") {
    std::vector<minigame::Def> defs; std::string err;
    REQUIRE(minigame::parse("minigame a \"A\" kind race at 1 2 leave 80 grace 4\n", defs, &err));
    CHECK(defs[0].leave == 80.0f);
    CHECK(defs[0].grace == 4.0f);
    CHECK_FALSE(minigame::parse("minigame a \"A\" kind race at 1 2 leave 1\n", defs, &err));
    CHECK_FALSE(minigame::parse("minigame a \"A\" kind race at 1 2 grace 0\n", defs, &err));
    minigame::Def def = race_def(); def.grace = 10.0f;
    const minigame::Config cfg;
    const float dt = 0.1f;
    for (bool in_count : { true, false }) {
        minigame::Machine m; minigame::In in; in.in_circle = true; in.start_pressed = true;
        m.step(in, def, cfg, dt);
        in.joined = true; in.nearby = true;
        m.step(in, def, cfg, dt);
        REQUIRE(m.phase == minigame::Phase::Countdown);
        if (!in_count) for (int i = 0; i < 60 && m.phase != minigame::Phase::Running; ++i) m.step(in, def, cfg, dt);
        const minigame::Phase ph = m.phase;
        // out for 6 s: the warning counts 10 .. 4; back in: gone, and the next time it starts from 10 again
        in.outside = true;
        minigame::Out o;
        for (int i = 0; i < 60; ++i) o = m.step(in, def, cfg, dt);
        CHECK(m.phase == (in_count ? minigame::Phase::Running : ph));      // (the count ran on meanwhile)
        CHECK_THAT(o.warn, WithinAbs(4.0f, 0.15f));
        CHECK_FALSE(o.aborted);
        in.outside = false;
        o = m.step(in, def, cfg, dt);
        CHECK(o.warn < 0.0f);
        in.outside = true;
        o = m.step(in, def, cfg, dt);
        CHECK_THAT(o.warn, WithinAbs(9.9f, 0.05f));
        // out for the whole grace: failed, nothing paid, the crew resets
        int steps = 1;
        for (; steps < 200 && !o.failed; ++steps) o = m.step(in, def, cfg, dt);
        CHECK(o.failed);
        CHECK(o.aborted);
        CHECK(o.pay == 0);
        CHECK_THAT(float(steps) * dt, WithinAbs(10.0f, 0.15f));
        CHECK(m.failed);
        CHECK(m.phase == minigame::Phase::Resetting);
        CHECK(m.games == 0);
        // the next game starts unfailed
        in = minigame::In{}; in.reset_done = true;
        for (int i = 0; i < 30; ++i) m.step(in, def, cfg, dt);
        in.in_circle = true; in.start_pressed = true; m.step(in, def, cfg, dt);
        in.joined = true; m.step(in, def, cfg, dt);
        CHECK(m.phase == minigame::Phase::Countdown);
        CHECK_FALSE(m.failed);
    }
}

// ---------------------------------------------------------------------------------------------------------------
TEST_CASE("race: laps count by gates in order; a short cut is a missed gate; backwards is the wrong way", "[minigame][race]") {
    race::Course c; c.length = 1200.0f; c.start_s = 100.0f; c.gates = 8;
    const float dt = 0.1f;
    auto run = [&](race::Progress& p, float from, float to, float v = 30.0f, float d = 0.0f) {
        int laps = 0;
        for (float s = from; v > 0.0f ? s <= to : s >= to; s += v * dt) laps += race::advance(p, c, s, d, true, dt, 3) ? 1 : 0;
        return laps;
    };
    {   // from the grid, three laps
        race::Progress p;
        CHECK(run(p, 80.0f, 110.0f) == 0);
        CHECK(p.started);
        CHECK(p.lap == 0);
        CHECK(run(p, 110.0f, 100.0f + 3.0f * 1200.0f + 20.0f) == 3);
        CHECK(p.finished);
        CHECK(p.lap_times.size() == 3);
        CHECK_THAT(p.best_lap, WithinAbs(40.0f, 0.5f));
        CHECK_FALSE(p.missed);
        CHECK_FALSE(p.wrong_way);
    }
    {   // a short cut: from 300 m past the line straight to 900 m past it - the gates between are missed, the lap does not count
        race::Progress p;
        run(p, 80.0f, 400.0f);
        CHECK(p.next_gate == 1);
        race::advance(p, c, 1000.0f, 0.0f, true, dt, 3);         // (the nearest point jumped)
        CHECK(run(p, 1000.0f, 1280.0f) == 0);
        CHECK(p.missed);
        const float held = p.score(c);
        CHECK(held <= c.gate_at(1) + 0.01f);                     // (and it gains no place by it)
        // over the line: that lap does not count; the next one, through every gate, does
        CHECK(run(p, 1280.0f, 1330.0f) == 0);
        CHECK(p.lap == 0);
        CHECK(run(p, 1330.0f, 1300.0f + 1200.0f + 20.0f) == 1);
        CHECK(p.lap == 1);
        CHECK_FALSE(p.missed);
    }
    {   // off the track beside a gate: it does not count there
        race::Progress p;
        run(p, 80.0f, 240.0f);
        run(p, 240.0f, 400.0f, 30.0f, 40.0f);
        CHECK(p.next_gate == 0);
    }
    {   // backwards
        race::Progress p;
        run(p, 80.0f, 400.0f);
        run(p, 400.0f, 360.0f, -10.0f);
        CHECK(p.wrong_way);
        run(p, 360.0f, 380.0f);
        CHECK_FALSE(p.wrong_way);
    }
    {   // places: laps and gates, then metres; who finished first is first
        std::array<race::Progress, race::kCars> p;
        run(p[0], 80.0f, 700.0f); run(p[1], 80.0f, 900.0f); run(p[2], 80.0f, 100.0f + 1200.0f + 50.0f); run(p[3], 80.0f, 95.0f);
        auto o = race::places(p, c);
        CHECK(o[0] == 2); CHECK(o[1] == 1); CHECK(o[2] == 0); CHECK(o[3] == 3);
        CHECK(race::place_of(o, 0) == 2);
        p[0].finished = true; p[0].finish_t = 200.0f; p[3].finished = true; p[3].finish_t = 190.0f;
        o = race::places(p, c);
        CHECK(o[0] == 3); CHECK(o[1] == 0);
    }
    CHECK(race::time_text(64.37f) == "1:04.37");
    CHECK(race::rubber_band(0.0f) == 1.0f);
    CHECK(race::rubber_band(300.0f) < 0.95f);
    CHECK(race::rubber_band(-300.0f) > 1.04f);
}

namespace {
cage_car::Params bench_car() {
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= 10; ++i) for (int j = 0; j <= 6; ++j) for (int k = 0; k <= 22; ++k)
        if (i == 0 || i == 10 || j == 0 || j == 6 || k == 0 || k == 22)
            pts.push_back({ -0.9f + 0.18f * float(i), 0.2f + 0.2333f * float(j), -2.2f + 0.2f * float(k) });
    const car_damage::Cage cage = car_damage::build_cage(pts.data(), pts.size(), { -0.9f, 0.2f, -2.2f }, { 0.9f, 1.6f, 2.2f });
    cage_car::Params p;
    p.nodes = cage.rest;
    for (const auto& b : cage.beams) p.beams.push_back({ b.a, b.b });
    p.chassis_k = 3.0e7f;
    auto& d = p.d;
    d.mass = 1400.0f; d.gravity = 14.2f; d.com_height = 0.55f; d.front_weight = 0.52f;
    d.wheel_pos[0] = { -0.8f, 0.35f, -1.4f }; d.wheel_pos[1] = { 0.8f, 0.35f, -1.4f };
    d.wheel_pos[2] = { -0.8f, 0.35f, 1.4f };  d.wheel_pos[3] = { 0.8f, 0.35f, 1.4f };
    d.wheel_radius = 0.35f; d.suspension_rest = 0.30f; d.suspension_travel_up = 0.16f; d.suspension_travel_down = 0.12f;
    d.suspension_hz = 1.8f; d.suspension_damping = 0.6f; d.antiroll = 6000.0f;
    d.engine_torque = 400.0f; d.engine_max_rpm = 6500.0f; d.final_drive = 3.9f;
    d.bump_stop = 1.0f;
    return p;
}
}  // namespace

// THE RACE ON THE BENCH: four of the tests' cage cars from the grid, three laps, each with its driver; every car is a
// moving box to the others. They all finish, nobody is ever inside another, the quickest driver's laps are near the
// lap bench's 64 s.
TEST_CASE("a GT sees the near end of a thin pit wall before crossing it at speed", "[race]") {
    const auto p=bench_car();
    cage_car::Car car;
    race::HeightGrid floor;
    floor.fill({-20,-20},{20,20},1.f,[](float,float){return 0.f;});
    race::CarWorld world;
    world.G=&floor;
    // The cage derives centre velocity from the moving nodes on its step.
    car.init(p,glm::translate(glm::mat4(1.f),glm::vec3(-65.f*world.dt,0,0)));
    car.impulse({p.d.mass*65.f,0,0},car.com());
    car.step(world.dt,world);
    REQUIRE(car.velocity().x>63.f);
    race::Solid wall;
    wall.fixed=true;
    wall.lo={1.30f,-1,-50.f};
    wall.hi={1.40f,2,2.f};
    std::vector<cage_car::Contact> contacts;
    race::car_contacts(car,&wall,1,1.f/120.f,contacts);
    REQUIRE_FALSE(contacts.empty());
    for (auto& hit:contacts) {
        CHECK(hit.other==0);
        CHECK_FALSE(hit.ground);
        CHECK(hit.n.x<-.99f);
        CHECK(hit.depth<0);
    }
    world.solids=&wall; world.n_solids=1;
    for (int i=0;i<30;++i) car.step(world.dt,world);
    CHECK(car.finite());
    CHECK(car.com().x<wall.lo.x);
    CHECK(std::max(car.corner(1).severity,car.corner(3).severity)>.1f);
}

TEST_CASE("Northbank uses line crossings for sector records and race order", "[minigame][race]") {
    race::Course c;
    c.length=90; c.gates=3; c.circuit=true;
    race::Progress p;
    auto tick=[&](float x,float dt=1.f) { return race::advance(p,c,x,0,true,dt,2); };
    tick(85,0);
    tick(5);
    CHECK_THAT(p.lap_t,WithinAbs(.5,.0001));
    tick(35); tick(65);
    REQUIRE(tick(5));
    CHECK(p.split==2);
    CHECK_THAT(p.last_lap,WithinAbs(10./3.,.0001));
    CHECK_THAT(p.sector[0]+p.sector[1]+p.sector[2],WithinAbs(p.last_lap,.0001));
    CHECK_FALSE(p.has_delta);
    tick(35,.7f);
    CHECK(p.split==0);
    CHECK(p.has_delta);
    CHECK(p.split_delta<0.f);
    tick(65,1.3f);
    CHECK(p.split_delta>0.f);
    CHECK_THAT(p.best_sector[1],WithinAbs(1.,.0001));
    REQUIRE(tick(5));
    CHECK_THAT(p.finish_t,WithinAbs(7.-1./6.,.0001));
    CHECK_THAT(p.finish_t,WithinAbs(.5+p.lap_times[0]+p.lap_times[1],.0001));
    CHECK_FALSE(tick(10));
}

TEST_CASE("A disabled rival finishes the crash before repair", "[race][racefield]") {
    for (float dt:{1.f/30,1.f/120}) {
        race::Driver driver;
        race::DriverOut out;
        out.throttle=1;
        CHECK_FALSE(driver.slowing_for_repair(false,28.f,dt,out));
        CHECK(out.throttle==1.f);
        REQUIRE(driver.slowing_for_repair(true,28.f,dt,out));
        CHECK(out.throttle==0.f);
        CHECK(out.brake==0.f);
        // A momentary stop between two hits must not clear the damage.
        REQUIRE(driver.slowing_for_repair(true,0.f,.5f,out));
        CHECK(out.brake>0.f);
        REQUIRE(driver.slowing_for_repair(true,9.f,1.5f,out));
        CHECK(out.brake==1.f);
        CHECK_FALSE(driver.slowing_for_repair(true,1.f,dt,out));
        driver.put_back(driver.repair_hold());
        CHECK(std::abs(driver.hold_t+2.f+2.f*dt-6.f)<1e-4f);
        CHECK(driver.disabled_t==0.f);
        float elapsed=0;
        while (driver.slowing_for_repair(true,8.f,dt,out) && elapsed<6.f) elapsed+=dt;
        CHECK(std::abs(elapsed-5.f)<2.f*dt);
        CHECK(driver.repair_hold()==1.f);
        CHECK_FALSE(driver.slowing_for_repair(false,0.f,dt,out));
        CHECK(driver.repair_hold()==6.f);
    }
}

TEST_CASE("Damaged drivers slow down behind traffic and can still go around a wreck", "[race][racefield]") {
    race_track::Track track;
    std::string err;
    REQUIRE(race_track::load(VIBE_SOURCE_DIR "/levels/city/world/northbank.track",track,&err));
    const auto start=race_track::start_s(track);
    glm::vec2 along;
    race::DriverIn in;
    in.pos=race_track::at(track,start,&along);
    in.fwd={along.x,0,along.y};
    in.right={-along.y,0,along.x};
    in.vel=in.fwd*25.f;
    auto follow=[&](race::Driver& driver,float speed) {
        return race::drive(driver,track,race::driver_tune(0),in,{{start+16,0,speed}},
                           14.2f,1.f,1.f/60.f,true);
    };
    race::Driver healthy,damaged,blocked;
    follow(healthy,21);
    REQUIRE(healthy.pass_left>0);
    in.wheel_damage=.85f;
    damaged.pass_left=1.f;
    auto out=follow(damaged,21);
    CHECK(damaged.pass_left==0);
    CHECK(damaged.target_v<healthy.target_v);
    CHECK(out.throttle==0);
    CHECK(out.brake>0);
    follow(blocked,0);
    CHECK(blocked.pass_left>0);
    in.wheel_damage=0;
    in.caution_limit=21;
    race::Driver under_yellow;
    follow(under_yellow,20);
    CHECK(under_yellow.target_v<=21);
    CHECK(under_yellow.pass_left==0);
    in.caution_limit=0;
    follow(under_yellow,20);
    CHECK(under_yellow.pass_left>0);
    in.cooling_down=true;
    follow(under_yellow,20);
    CHECK(under_yellow.pass_left==0);
    race::Driver clear;
    const auto rolling=race::drive(clear,track,race::driver_tune(0),in,{},14.2f,1.f,1.f/60.f,true);
    CHECK(rolling.brake==0);
    CHECK(clear.target_v>25.f);
}

TEST_CASE("Racers leave space for a spin, passing traffic and a queue", "[race][drivingai]") {
    race_track::Track track;
    std::string err;
    REQUIRE(race_track::load(VIBE_SOURCE_DIR "/levels/city/world/northbank.track",track,&err));
    const float s=race_track::start_s(track);
    glm::vec2 along;
    race::DriverIn in;
    in.pos=race_track::at(track,s,&along);
    in.fwd={along.x,0,along.y};
    in.right={-along.y,0,along.x};
    in.vel=in.fwd*25.f;
    const auto& tune=race::driver_tune(0);
    auto step=[&](race::Driver& driver,const std::vector<race::Other>& others) {
        return race::drive(driver,track,tune,in,others,14.2f,1.f,.05f,true);
    };
    SECTION("a broadside car sliding back towards us") {
        race::Solid body;
        body.vel={-5.f,0.f,3.f};
        const auto rival=race::observe(s+22.f,0.f,{1,0},body);
        CHECK(rival.speed==-5.f);
        CHECK(rival.across==3.f);
        CHECK(rival.half_width==2.2f);
        CHECK(rival.tail==.9f);
        race::Driver driver;
        auto out=step(driver,{rival});
        CHECK(out.throttle==0.f);
        CHECK(out.brake>0.f);
        CHECK(driver.pass_lane<=0.f);
    }
    SECTION("a faster rival coming up the right, across the lap boundary") {
        std::vector<race::Other> cars{{s+21,0,15},{race::wrap(s-17,track.length),3,36}};
        race::Driver a,b;
        step(a,cars);
        std::reverse(cars.begin(),cars.end());
        step(b,cars);
        CHECK(a.pass_left>0.f);
        CHECK(a.pass_lane < -2.5f);
        CHECK(b.pass_lane==a.pass_lane);
        // A slower car drifting into that same opening also rules it out.
        race::Driver c;
        step(c,{{s+21,0,15},{s+7,5.8f,23,2.2f,1.f,-2.f}});
        CHECK(c.pass_left>0.f);
        CHECK(c.pass_lane < -2.5f);
    }
    SECTION("an intentional stop never starts stuck recovery") {
        in.vel={0,0,0};
        race::Driver driver;
        const std::vector<race::Other> stopped{{s+6,0,0},{s+6,3,0},{s+6,-3,0}};
        for (int i=0;i<320;++i) {
            const auto out=step(driver,stopped);
            REQUIRE(out.throttle==0.f);
            REQUIRE(out.brake>0.f);
            REQUIRE_FALSE(driver.wants_reset);
        }
        CHECK(driver.tries==0);
        CHECK(step(driver,{}).throttle>0.f);
        driver.back_t=1.f;
        CHECK(step(driver,{{race::wrap(s-6,track.length),0,3}}).throttle>=0.f);
    }
    SECTION("the pass timer expires with the other car still alongside") {
        race::Driver driver;
        driver.pass_left=.01f;
        driver.pass_lane=3.f;
        driver.lane=3.f-tune.line;
        in.pos+=in.right*3.f;
        for (int i=0;i<30;++i)
            step(driver,{{race::wrap(s-2.f,track.length),0,25}});
        CHECK(tune.line+driver.lane>=2.5f);
        for (int i=0;i<30;++i)
            step(driver,{{race::wrap(s-12.f,track.length),0,25}});
        CHECK(tune.line+driver.lane<1.f);
    }
}

TEST_CASE("Northbank at speed, pass a wreck or stop short of a blocked straight", "[race][drivingai]") {
    race_track::Track track;
    std::string err;
    REQUIRE(race_track::load(VIBE_SOURCE_DIR "/levels/city/world/northbank.track",track,&err));
    const float s=race_track::start_s(track);
    const auto p=bench_car();
    race::HeightGrid floor;
    floor.fill({660,-3620},{920,-3580},1.f,[](float,float){return 60.f;});
    race::CarWorld road;
    road.G=&floor;
    for (bool blocked : {false,true}) {
        CAPTURE(blocked);
        cage_car::Car car;
        const auto pose=glm::translate(glm::mat4(1),{680,60,-3600});
        car.init(p,glm::rotate(pose,-1.57079633f,{0,1,0}));
        car.impulse({p.d.mass*44.f,0,0},car.com());
        car.step(road.dt,road);
        REQUIRE(car.velocity().x>42.f);
        std::vector<race::Other> cars{{s+130,0,0}};
        if (blocked) {
            cars.push_back({s+130,-3,0});
            cars.push_back({s+130,3,0});
        }
        race::Driver driver;
        race::DriverIn in;
        float nearest=1000.f;
        for (int tick=0;tick<120*12;++tick) {
            in.pos=car.com(); in.vel=car.velocity();
            in.fwd=-car.rotation()[2]; in.right=car.rotation()[0];
            const auto out=race::drive(driver,track,race::driver_tune(0),in,cars,14.2f,1.f,road.dt,true);
            REQUIRE_FALSE(driver.wants_reset);
            REQUIRE(out.throttle>=0.f);
            for (const auto& other : cars) {
                const auto rival=glm::translate(pose,{130,0,other.d});
                const auto box=glm::rotate(rival,-1.57079633f,{0,1,0});
                const glm::vec3 lo(-.9f,.2f,-2.2f),hi(.9f,1.6f,2.2f);
                nearest=std::min(nearest,race::plan_gap(car.pose(),lo,hi,box,lo,hi));
            }
            if (in.pos.x>828.f) break;
            car.input(out.throttle,out.steer,out.brake,out.hand,out.throttle);
            car.step(road.dt,road);
        }
        CAPTURE(nearest,in.pos.x,in.pos.z,in.vel.x);
        CHECK(nearest>.2f);
        if (blocked) {
            CHECK(in.pos.x<806.f);
            CHECK(in.pos.x>797.f);
            CHECK(std::abs(in.vel.x)<.5f);
        } else CHECK(in.pos.x>828.f);
    }
}

TEST_CASE("Northbank drivers leave the apron along the pit lane and clear the wall before merging", "[race][pitexit]") {
    race_track::Track track;
    std::string err;
    REQUIRE(race_track::load(VIBE_SOURCE_DIR "/levels/city/world/northbank.track",track,&err));
    const auto start=race_track::start_s(track);
    auto params=bench_car();
    race::CarWorld road;
    race::HeightGrid floor;
    floor.fill({580,-3620},{1020,-3560},1.f,[](float,float){return 60.f;});
    road.G=&floor;
    cage_car::Car car;
    const auto pose=glm::translate(glm::mat4(1),{617,60,-3576});
    car.init(params,glm::rotate(pose,-1.57079633f,{0,1,0}));
    race::Driver driver;
    race::DriverIn in;
    const auto& tune=race::driver_tune(0);
    constexpr float dt=1.f/120;
    bool merged=false;
    float closest=100.f;
    for (int tick=0;tick<35*120;++tick) {
        in.pos=car.com(); in.vel=car.velocity();
        in.fwd=-car.rotation()[2]; in.right=car.rotation()[0];
        auto out=race::drive(driver,track,tune,in,{},14.2f,1.f,dt,true);
        REQUIRE_FALSE(driver.wants_reset);
        const float x=race::wrap_signed(driver.last_s-start,track.length);
        if (x<track.pit_to) {
            REQUIRE(driver.pit_lane);
            closest=std::min(closest,driver.last_d-10.95f);
            REQUIRE(driver.last_d<26.f);
        }
        if (x>track.pit_to+track.pit_out+18.f) {
            CHECK_FALSE(driver.pit_lane);
            CHECK(std::abs(driver.last_d)<3.f);
            merged=true;
            break;
        }
        car.input(out.throttle,out.steer,out.brake,out.hand,out.throttle);
        car.step(dt,road);
    }
    CHECK(closest>3.f);
    CHECK(merged);
    // A queue in the fast lane should not trigger reversing or passing.
    in.pos={680,60,-3582}; in.fwd={1,0,0}; in.right={0,0,1}; in.vel={0,0,0};
    for (int i=0;i<80;++i) {
        auto out=race::drive(driver,track,tune,in,{{start+(i<40 ? 6.f:7.7f),18,0}},14.2f,1.f,.05f,true);
        REQUIRE(out.brake>0);
        REQUIRE(out.throttle==0);
    }
    driver.put_back(0);
    in.pos.z=-3590.4f;
    const auto recover=race::drive(driver,track,tune,in,{},14.2f,1.f,dt,true);
    CHECK_FALSE(driver.pit_lane);
    CHECK(recover.steer<0);
    in.pos.z=-3600;
    race::drive(driver,track,tune,in,{},14.2f,1.f,dt,true);
    CHECK_FALSE(driver.pit_lane);
}

TEST_CASE("Northbank timing follows the pit lane and service requires a continuous stop", "[minigame][race]") {
    race_track::Track t;
    std::string err;
    REQUIRE(race_track::load(VIBE_SOURCE_DIR "/levels/city/world/northbank.track",t,&err));
    auto c=race::course_of(t,48);
    c.circuit=true;
    REQUIRE(race_track::grid_slots(t).size()>=4);
    race::Progress p;
    for (float x=-4;x<c.length+1;x+=1.f) {
        const auto s=race::wrap(c.start_s+x,t.length);
        const float d=race_track::pit_offset(t,s);
        race::advance(p,c,s,race::timing_offset(t,s,d),true,1.f/30.f,2);
    }
    CHECK(p.lap==1);
    CHECK_FALSE(p.missed);
    const auto gate=c.start_s+c.gate_at(0);
    race::advance(p,c,gate-3,0,true,.1f,2);
    race::advance(p,c,gate+1,race::timing_offset(t,gate,-9),true,.1f,2);
    CHECK(p.next_gate==0);
    race::PitStop pit;
    CHECK_FALSE(pit.step(true,0,5));
    CHECK_FALSE(pit.step(true,1,1));
    CHECK_FALSE(pit.step(true,0,5));
    CHECK(pit.step(true,0,1));
    CHECK_FALSE(pit.step(true,0,10));
    CHECK_FALSE(pit.step(false,0,1));
    CHECK_FALSE(pit.done);
}

TEST_CASE("race: four AI drivers race three laps of the home track and never pass through each other", "[minigame][race]") {
    const race_track::Track& T = home_track();
    race::HeightGrid G;
    G.fill(glm::vec2(T.box.x - 30.0f, T.box.y - 30.0f), glm::vec2(T.box.z + 30.0f, T.box.w + 30.0f), 1.0f, [&](float x, float z) {
        race_track::Near nr;
        if (!race_track::nearest(T, x, z, 60.0f, nr)) return -100.0f;
        return nr.h + race_track::delta_at(T, nr.s, nr.d);
    });
    const race::Course C = race::course_of(T);
    const auto slots = race_track::grid_slots(T);
    REQUIRE(slots.size() >= size_t(race::kCars));
    std::array<cage_car::Car, race::kCars> car;
    std::array<race::Driver, race::kCars> drv;
    std::array<race::Progress, race::kCars> prog;
    const float grip[4] = { 0.86f, 0.86f, 0.86f, 0.86f }, drag[4] = { 0.012f, 0.012f, 0.012f, 0.012f };
    const cage_car::Params P = bench_car();
    for (int i = 0; i < race::kCars; ++i) {
        glm::vec3 p = slots[size_t(i)].p;
        p.y = G.at(p.x, p.z) + 0.25f;
        car[size_t(i)].init(P, glm::rotate(glm::translate(glm::mat4(1.0f), p), -slots[size_t(i)].yaw, glm::vec3(0, 1, 0)));
        car[size_t(i)].set_surface(grip, drag);
    }
    const float dt = 1.0f / 120.0f;
    const glm::vec3 lo(-0.9f, 0.2f, -2.2f), hi(0.9f, 1.6f, 2.2f);
    float worst_gap = 1e9f, t = 0.0f;
    int resets = 0, touches = 0, racing_touches = 0;
    const int laps = 3;
    for (int step = 0; step < int(420.0f / dt); ++step) {
        bool all = true;
        for (const auto& p : prog) all = all && p.finished;
        if (all) break;
        std::array<race::Solid, race::kCars> solid;
        std::array<race::Other, race::kCars> where;
        for (int i = 0; i < race::kCars; ++i) {
            solid[size_t(i)].body = car[size_t(i)].pose(); solid[size_t(i)].lo = lo; solid[size_t(i)].hi = hi;
            solid[size_t(i)].vel = car[size_t(i)].velocity(); solid[size_t(i)].key = uint32_t(i);
            race_track::Near nr; const glm::vec3 c = car[size_t(i)].com();
            if (race_track::nearest(T, c.x, c.z, 80.0f, nr)) where[size_t(i)] = race::observe(nr.s,nr.d,nr.dir,solid[size_t(i)]);
        }
        for (int i = 0; i < race::kCars; ++i) for (int j = i + 1; j < race::kCars; ++j) {
            const float g = race::plan_gap(solid[size_t(i)].body, lo, hi, solid[size_t(j)].body, lo, hi);
            worst_gap = std::min(worst_gap, g);
            if (g < 0.02f) {
                ++touches;
                if (!prog[size_t(i)].finished && !prog[size_t(j)].finished) ++racing_touches;
            }
        }
        for (int i = 0; i < race::kCars; ++i) {
            cage_car::Car& K = car[size_t(i)];
            race::DriverIn in;
            const glm::mat3 R = K.rotation();
            in.pos = K.com(); in.fwd = -R[2]; in.right = R[0]; in.vel = K.velocity(); in.up_y = R[1].y;
            in.wheels_down = 0; for (int w = 0; w < 4; ++w) in.wheels_down += K.wheel(w).contact ? 1 : 0;
            std::vector<race::Other> others;
            std::vector<race::Solid> walls;
            for (int j = 0; j < race::kCars; ++j) if (j != i) { others.push_back(where[size_t(j)]); walls.push_back(solid[size_t(j)]); }
            const race::DriverTune& tune = race::driver_tune(i);
            // Parked finishers remain physical obstacles. Running the
            // stuck timer while overriding the throttle would teleport them.
            race::DriverOut o;
            if (prog[size_t(i)].finished) o.brake = 1.f;
            else o = race::drive(drv[size_t(i)], T, tune, in, others, 0.86f * 14.2f, 1.0f, dt);
            if (drv[size_t(i)].wants_reset) {
                glm::vec2 dir; glm::vec3 p = race_track::at(T, race::put_back_s(drv[size_t(i)], T), &dir);
                p.y = G.at(p.x, p.z) + 0.25f;
                K.teleport(glm::rotate(glm::translate(glm::mat4(1.0f), p), -std::atan2(dir.x, -dir.y), glm::vec3(0, 1, 0)));
                drv[size_t(i)].put_back(2.0f);
                ++prog[size_t(i)].resets; ++resets;
                continue;
            }
            const float fwd = o.throttle, brk = o.brake;
            K.input(fwd, o.steer, brk, o.hand, std::max(fwd, 0.0f));
            race::CarWorld W; W.G = &G; W.solids = walls.data(); W.n_solids = walls.size(); W.dt = dt;
            K.step(dt, W);
            REQUIRE(K.finite());
            race_track::Near nr; const glm::vec3 c = K.com();
            const bool on = race_track::nearest(T, c.x, c.z, 80.0f, nr);
            race::advance(prog[size_t(i)], C, nr.s, nr.d, on, dt, laps);
        }
        t += dt;
    }
    const auto order = race::places(prog, C);
    for (int k = 0; k < race::kCars; ++k) {
        const race::Progress& p = prog[size_t(order[size_t(k)])];
        std::printf("[race bench] %s %-6s %s  laps %d  best %s  (%s %s %s)  put back %d x\n", race::place_name(k), race::driver_tune(order[size_t(k)]).name,
                    race::time_text(p.finish_t).c_str(), p.lap, race::time_text(p.best_lap).c_str(),
                    race::time_text(p.lap_times.size() > 0 ? p.lap_times[0] : 0.0f).c_str(), race::time_text(p.lap_times.size() > 1 ? p.lap_times[1] : 0.0f).c_str(),
                    race::time_text(p.lap_times.size() > 2 ? p.lap_times[2] : 0.0f).c_str(), p.resets);
    }
    std::printf("[race bench] %d gates a lap of %.0f m; the closest two cars came: %.2f m (under 0: overlapping), steps touching %d; put back %d times in all; %.0f s\n",
                C.gates, double(C.length), double(worst_gap), touches, resets, double(t));
    std::printf("[race bench] %.2f s touching between active racers\n", racing_touches * dt);
    for (const auto& p : prog) { CHECK(p.finished); CHECK(p.lap == laps); }
    CHECK(worst_gap > -0.35f);                   // (a blow may press two cages a hand's breadth into each other for a step; never through)
    CHECK(resets <= 4);
    const race::Progress& win = prog[size_t(order[0])];
    CHECK(win.best_lap > 58.0f);
    CHECK(win.best_lap < 85.0f);
    CHECK(prog[size_t(order[3])].finish_t - win.finish_t < 60.0f);      // (a field, not a procession)
}

TEST_CASE("minigame: the circle's label shows close up only, fading in", "[minigame]") {
    using namespace vibe::game::minigame;
    CHECK(label_alpha(0.0f) == 1.0f);
    CHECK(label_alpha(kLabelNear) == 1.0f);
    CHECK(label_alpha(kLabelFar) == 0.0f);
    CHECK(label_alpha(600.0f) == 0.0f);
    const float mid = label_alpha(0.5f * (kLabelNear + kLabelFar));
    CHECK(mid > 0.3f); CHECK(mid < 0.7f);
    for (float d = 0.0f; d < 80.0f; d += 1.0f) CHECK(label_alpha(d + 1.0f) <= label_alpha(d));
}
