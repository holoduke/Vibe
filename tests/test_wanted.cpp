// Wanted level (game/wanted.h) and armed people (npc/armed.h): the star rules, their decay, an arrest; what an armed
// person sees, how often he fires and how well he aims - all without an engine.
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

#include "game/wanted.h"
#include "game/air_support.h"
#include "engine/traffic_law.h"
#include "npc/pedestrian_contact.h"
#include "engine/restricted_areas.h"
#include "npc/armed.h"
#include "npc/combat_ai.h"
#include "npc/officer_motion.h"

using namespace vibe;
namespace wt = vibe::game::wanted;
namespace ar = vibe::npc::armed;

namespace law = vibe::traffic_law;

TEST_CASE("traffic reports use one star without stacking minor violations into gunfire", "[wanted][roadlaw]") {
    wt::State s;
    for (auto c : {wt::Crime::RedLight,wt::Crime::Speeding,wt::Crime::AutoTheft,wt::Crime::PatrolHit,wt::Crime::OfficerHit}) {
        CHECK(wt::floor_of(c)==1);
        CHECK(wt::needs_witness(c)==(c!=wt::Crime::PatrolHit && c!=wt::Crime::OfficerHit));
        s.crime(c);
        CHECK(s.stars==1);
        CHECK(s.police_only());
    }
    s.crime(wt::Crime::Hurt);
    CHECK_FALSE(s.police_only());
    s.crime(wt::Crime::RedLight);
    CHECK(s.stars==2);
    s.crime(wt::Crime::KillArmed);
    CHECK(s.stars==4);
}

TEST_CASE("soldiers leave traffic stops to police until another offence", "[wanted][roadlaw]") {
    wt::State s;
    s.crime(wt::Crime::Speeding);
    CHECK_FALSE(s.shot(false,false));
    CHECK(s.police_only());
    CHECK_FALSE(s.shot(true,false));  // a heard gunshot also carries one star
    CHECK_FALSE(s.police_only());
    s.crime(wt::Crime::RedLight);
    CHECK_FALSE(s.police_only());
    s.tick(wt::kDecayS+1.f,false);
    CHECK(s.stars==0);
    s.crime(wt::Crime::PatrolHit);
    CHECK(s.police_only());
    s.shot(true,true);
    CHECK_FALSE(s.police_only());
}

TEST_CASE("police feel real knocks but a nudge still brings no stars", "[wanted][roadlaw]") {
    using hit::RoadResponse;
    CHECK(hit::road_response(2,2,false,true,true)==RoadResponse::None);
    CHECK(hit::road_response(4,1,false,true,true)==RoadResponse::None);
    CHECK(hit::road_response(4,4,false,true,true)==RoadResponse::Officer);
    CHECK(hit::road_response(4,4,false,true,false)==RoadResponse::None);
    CHECK(hit::road_response(4,4,false,false,true)==RoadResponse::None);
    CHECK(hit::road_response(7,7,false,true,true)==RoadResponse::Hurt);
    CHECK(hit::road_response(20,20,true,true,true)==RoadResponse::Fatal);
}

TEST_CASE("traffic witnesses need a police identity, a clear view and range", "[wanted][roadlaw]") {
    npc::View witness;
    witness.look=uint8_t(uint8_t(npc::Dress::Garrison)<<4) | npc::kLookPolice;
    const auto visible=[](auto,auto){return true;};
    const auto blocked=[](auto,auto){return false;};
    for (bool car:{false,true}) {
        witness.kind=car ? npc::Kind::Car : npc::Kind::Person;
        witness.style=car ? npc::kCarPolice : 0;
        CHECK(law::sees(witness,{0,1,-30},visible));
        CHECK_FALSE(law::sees(witness,{0,1,-30},blocked));
        CHECK_FALSE(law::sees(witness,{0,1,15},visible));
        CHECK_FALSE(law::sees(witness,{0,1,-90},visible));
        witness.hidden=true;
        CHECK_FALSE(law::sees(witness,{0,1,-15},visible));
        witness.hidden=false;
    }
    witness.style=0;
    CHECK_FALSE(law::sees(witness,{0,1,-10},visible));
    witness.kind=npc::Kind::Person;
    witness.look=uint8_t(uint8_t(npc::Dress::Soldier)<<4);
    CHECK_FALSE(law::sees(witness,{0,1,-10},visible));
}

TEST_CASE("the front bumper crosses the actual inbound stop line on red", "[wanted][roadlaw]") {
    law::Vehicle a,b;
    a.box.c={0,3.3f};
    b.box.c={0,1.3f};
    a.velocity=b.velocity={0,-25};
    const glm::vec2 line{0,0},dir{0,-1};
    REQUIRE(law::continuous(a,b,.08f));
    CHECK(law::ran_red(a,b,line,dir,2,0,true,true));
    CHECK_FALSE(law::ran_red(a,b,line,dir,2,0,false,true));
    CHECK_FALSE(law::ran_red(a,b,line,dir,2,0,true,false));
    CHECK_FALSE(law::ran_red(a,a,line,dir,2,0,true,true));
    CHECK_FALSE(law::ran_red(b,a,line,dir,2,0,true,true));
    CHECK_FALSE(law::ran_red(a,b,line,-dir,2,0,true,true));
    CHECK_FALSE(law::ran_red(a,b,{3,0},dir,2,0,true,true));
    CHECK_FALSE(law::ran_red(a,b,line,dir,2,6,true,true));
    auto c=b;
    c.box.c.y=-2;
    CHECK_FALSE(law::ran_red(b,c,line,dir,2,0,true,true));
    c.box.c.y=-60;
    CHECK_FALSE(law::continuous(a,c,.08f));
    a.box.az=b.box.az={1,0};
    a.box.c={3,0}; b.box.c={1,0};
    CHECK(law::ran_red(a,b,line,{-1,0},2,0,true,true));
}

TEST_CASE("a driver has to close into a patrol vehicle to cause a ram", "[wanted][roadlaw]") {
    law::Vehicle a,b,p,q;
    a.box.c={0,5}; b.box.c={0,4.6f};
    a.velocity={0,-10};
    CHECK(law::rammed(a,b,p,q));
    CHECK_FALSE(law::rammed(a,a,p,q));
    a.velocity={0,-2};
    CHECK_FALSE(law::rammed(a,b,p,q));
    p.velocity={0,15};
    a.velocity={0,0};
    CHECK_FALSE(law::rammed(a,b,p,q));
    a.velocity={0,-12}; p.velocity={0,-11};
    CHECK_FALSE(law::rammed(a,b,p,q));
    p.velocity={0,0}; p.height=5;
    CHECK_FALSE(law::rammed(a,b,p,q));
    p.height=0; a.box.c.x=b.box.c.x=2.4f;
    CHECK_FALSE(law::rammed(a,b,p,q));
}

TEST_CASE("speeding requires sustained speed near the lights", "[wanted][roadlaw]") {
    law::SpeedCheck s;
    for (int i=0;i<30;++i) CHECK_FALSE(s.check(.1f,35,false));
    for (int i=0;i<30;++i) CHECK_FALSE(s.check(.1f,23,true));
    for (int i=0;i<7;++i) CHECK_FALSE(s.check(.1f,26,true));
    CHECK(s.check(.1f,26,true));
    CHECK_FALSE(s.check(.1f,26,true));
    CHECK_FALSE(s.check(.1f,12,true));
    CHECK_FALSE(s.check(.1f,35,true));
}

TEST_CASE("Gannet Rock restricts the guarded ascent and villa, including the back wall", "[wanted][gannet]") {
    using vibe::restricted_areas::stars;
    CHECK(stars({3456,23.8f,830}) == 0);
    CHECK(stars({3472,45,765}) == 0);
    CHECK(stars({3473,23.8f,830}) == 0);
    CHECK(stars({3476,25,830}) == 3);
    CHECK(stars({3494,34.8f,830}) == 3);
    CHECK(stars({3517,45.8f,830}) == 3);
    CHECK(stars({3564,45.8f,850}) == 3);
    CHECK(stars({3540,82,830}) == 0);
}

TEST_CASE("restricted areas leave visitors, released players and overflights alone", "[wanted]") {
    using vibe::restricted_areas::stars;
    const auto at=vibe::police_station::kAt;
    CHECK(stars(at+glm::vec3(11.1f,1.7f,7.f))==0);
    CHECK(stars(at+glm::vec3(4.5f,1.7f,17.f))==0);
    CHECK(stars(at+glm::vec3(4.5f,1.7f,27.f))==2);
    CHECK(stars(at+glm::vec3(-27.f,1.7f,27.5f))==2);
    const auto strip=glm::vec3(500.f,vibe::airfield::level(500.f),vibe::airfield::kRwyZ);
    CHECK(stars(strip+glm::vec3(0,1.6f,0))==2);
    CHECK(stars(strip+glm::vec3(0,18.f,0))==0);
    CHECK(stars(strip+glm::vec3(0,1.6f,28.f))==0);
}

TEST_CASE("wanted: a crime sets a floor, kills add a star from three on", "[wanted]") {
    wt::State s;
    CHECK(s.crime(wt::Crime::ShotsFired));
    CHECK(s.stars == 1);
    CHECK_FALSE(s.crime(wt::Crime::ShotsFired));      // (a burst is not more stars)
    CHECK(s.stars == 1);
    CHECK(s.crime(wt::Crime::Kill));
    CHECK(s.stars == 3);                              // (shooting somebody: three at once)
    s.crime(wt::Crime::Hurt);
    CHECK(s.stars == 3);                              // (never lowered by a lesser crime)
    s.crime(wt::Crime::Kill);
    CHECK(s.stars == 4);
    s.crime(wt::Crime::KillArmed);
    CHECK(s.stars == 5);
    s.crime(wt::Crime::Kill);
    CHECK(s.stars == 6);
    CHECK_FALSE(s.crime(wt::Crime::KillArmed));
    CHECK(s.stars == 6);
    wt::State h; h.crime(wt::Crime::Hurt);
    CHECK(h.stars == 2);
    wt::State k; k.crime(wt::Crime::KillArmed);
    CHECK(k.stars == 4);
    CHECK(wt::units_for(0) == 0);
    CHECK(wt::units_for(3) == 3);
    CHECK(wt::units_for(9) == 6);
}

TEST_CASE("wanted: stars go only while unseen, one every kDecayS", "[wanted]") {
    wt::State s;
    s.crime(wt::Crime::Kill);
    for (int i = 0; i < 600; ++i) s.tick(0.5f, true);            // (five minutes in sight of the police)
    CHECK(s.stars == 3);
    CHECK_FALSE(s.searching());
    s.tick(wt::kSearchAfter + 0.1f, false);
    CHECK(s.searching());
    CHECK(s.stars == 3);
    float t = wt::kSearchAfter + 0.1f;
    while (t < wt::kDecayS - 0.2f) { s.tick(0.1f, false); t += 0.1f; }
    CHECK(s.stars == 3);
    s.tick(0.5f, false);
    CHECK(s.stars == 2);
    s.tick(10.0f, true);                                         // (seen again: the clock starts afresh)
    CHECK_FALSE(s.searching());
    for (int i = 0; i < 100; ++i) s.tick(1.0f, false);
    CHECK(s.stars == 1);                                         // (100 s unseen: one more gone, not two)
    s.tick(2.0f * wt::kDecayS, false);
    CHECK(s.stars == 0);
    CHECK_FALSE(s.searching());
    s.crime(wt::Crime::Kill);
    s.clear();                                                   // (death or arrest)
    CHECK(s.stars == 0);
}

TEST_CASE("wanted: an arrest is an officer beside a player who keeps still", "[wanted]") {
    wt::Arrest a;
    int n = 0;
    for (int i = 0; i < 40; ++i) n += a.tick(0.1f, 3, 1.5f, 0.2f, true) ? 1 : 0;
    CHECK(n == 1);                                               // (three seconds: once)
    wt::Arrest b;
    for (int i = 0; i < 100; ++i) CHECK_FALSE(b.tick(0.1f, 3, 1.5f, 4.0f, true));      // (running)
    for (int i = 0; i < 100; ++i) CHECK_FALSE(b.tick(0.1f, 3, 6.0f, 0.0f, true));      // (too far)
    for (int i = 0; i < 100; ++i) CHECK_FALSE(b.tick(0.1f, 3, 1.0f, 0.0f, false));     // (in a car)
    for (int i = 0; i < 100; ++i) CHECK_FALSE(b.tick(0.1f, 0, 1.0f, 0.0f, true));      // (nothing to arrest for)
}

TEST_CASE("armed: sees within range and field of view, all round when alert", "[armed]") {
    const glm::vec3 eye(0.0f, 1.6f, 0.0f);
    CHECK(ar::in_view(ar::kSoldier, eye, 0.0f, glm::vec3(0.0f, 1.6f, -50.0f), false));       // (straight ahead: -z)
    CHECK_FALSE(ar::in_view(ar::kSoldier, eye, 0.0f, glm::vec3(0.0f, 1.6f, 50.0f), false));  // (behind him)
    CHECK(ar::in_view(ar::kSoldier, eye, 0.0f, glm::vec3(0.0f, 1.6f, 50.0f), true));         // (alert)
    CHECK_FALSE(ar::in_view(ar::kSoldier, eye, 0.0f, glm::vec3(0.0f, 1.6f, -150.0f), true)); // (out of range)
    CHECK(ar::in_view(ar::kOfficer, eye, 1.5707963f, glm::vec3(30.0f, 1.6f, 0.0f), false));  // (yaw +90: looks toward +x)
    CHECK_FALSE(ar::in_view(ar::kOfficer, eye, 0.0f, glm::vec3(0.0f, 1.6f, -60.0f), false)); // (the officer's range is shorter)
}

TEST_CASE("armed: the hit chance falls with distance, speed, a car, and before settling", "[armed]") {
    const float near = ar::hit_chance(ar::kSoldier, 10.0f, 0.0f, false, 5.0f);
    const float far = ar::hit_chance(ar::kSoldier, 100.0f, 0.0f, false, 5.0f);
    CHECK(near > far);
    CHECK(near < 0.5f);
    CHECK(far >= 0.02f);
    CHECK(ar::hit_chance(ar::kSoldier, 30.0f, 6.0f, false, 5.0f) < ar::hit_chance(ar::kSoldier, 30.0f, 0.0f, false, 5.0f));
    CHECK(ar::hit_chance(ar::kSoldier, 30.0f, 0.0f, true, 5.0f) < ar::hit_chance(ar::kSoldier, 30.0f, 0.0f, false, 5.0f));
    CHECK(ar::hit_chance(ar::kSoldier, 30.0f, 0.0f, false, 0.0f) < ar::hit_chance(ar::kSoldier, 30.0f, 0.0f, false, 5.0f));
}

TEST_CASE("armed: a hit's line goes through the body, a miss's beside it", "[armed]") {
    ar::Rng r; r.s = 12345u;
    const glm::vec3 from(0.0f, 1.5f, 0.0f), to(0.0f, 1.3f, -40.0f);
    for (int i = 0; i < 200; ++i) {
        const bool hit = (i & 1) != 0;
        const glm::vec3 d = ar::shot_dir(from, to, hit, r);
        CHECK(std::abs(glm::length(d) - 1.0f) < 1e-4f);
        // (the line's nearest pass by the chest)
        const glm::vec3 w = to - from;
        const float miss = glm::length(w - d * glm::dot(w, d));
        if (hit) CHECK(miss <= 0.21f);
        else { CHECK(miss >= 0.65f); CHECK(miss <= 1.65f); }
    }
}

TEST_CASE("armed: a reaction time, then bursts with rests; nothing unseen", "[armed]") {
    ar::Rng r; r.s = 7u;
    ar::Gun g;
    const float dt = 1.0f / 60.0f;
    int shots = 0; float first = -1.0f;
    for (int i = 0; i < 600; ++i) {                      // (ten seconds in sight)
        if (g.tick(ar::kSoldier, dt, true, r)) { ++shots; if (first < 0.0f) first = float(i) * dt; }
    }
    CHECK(first >= ar::kSoldier.react_s - dt);
    // (bursts of 3..5 every ~0.4 + 1.4..2.6 s: between 9 and 25 shots in ten seconds)
    CHECK(shots >= 9);
    CHECK(shots <= 25);
    int unseen = 0;
    for (int i = 0; i < 600; ++i) unseen += g.tick(ar::kSoldier, dt, false, r) ? 1 : 0;
    CHECK(unseen == 0);
    CHECK(g.alert == 0.0f);
}

TEST_CASE("armed: who is armed - a guard, a soldier on the run, a police officer on foot", "[armed]") {
    npc::View g; g.kind = npc::Kind::Person; g.look = uint8_t(uint8_t(npc::Dress::Soldier) << 4); g.style = npc::kStyleGuard;
    CHECK(ar::armed_now(g));                                     // (npc.h role_of: a guard)
    npc::View r = g; r.pose = npc::Pose::Run;
    CHECK(ar::armed_now(r));                                     // (a patrol)
    npc::View p; p.kind = npc::Kind::Person; p.look = uint8_t((uint8_t(npc::Dress::Garrison) << 4) | npc::kLookPolice);
    CHECK(ar::armed_now(p));                                     // (an officer out of his car)
    npc::View pc = p; pc.car = 3;
    CHECK_FALSE(ar::armed_now(pc));                              // (in it)
    npc::View pp = p; pp.item = uint8_t(npc::Item::Phone);
    CHECK_FALSE(ar::armed_now(pp));                              // (at a scene with his phone)
    npc::View c; c.kind = npc::Kind::Person; c.look = uint8_t(uint8_t(npc::Dress::Civilian) << 4);
    CHECK_FALSE(ar::armed_now(c));
    npc::View h = g; h.hidden = true;
    CHECK_FALSE(ar::armed_now(h));
}

TEST_CASE("armed: an officer holding a gun is armed, one holding a cup is not", "[armed]") {
    npc::View p; p.kind = npc::Kind::Person; p.look = uint8_t((uint8_t(npc::Dress::Garrison) << 4) | npc::kLookPolice);
    npc::View rifle = p; rifle.item = uint8_t(npc::Item::Rifle);
    CHECK(ar::armed_now(rifle));
    npc::View pistol = p; pistol.item = uint8_t(uint8_t(npc::Item::Pistol) | (uint8_t(npc::Item::Cup) << 4));      // (a cup set down beside him)
    CHECK(ar::armed_now(pistol));
    npc::View cup = p; cup.item = uint8_t(npc::Item::Cup);
    CHECK_FALSE(ar::armed_now(cup));
    npc::View seated = rifle; seated.pose = npc::Pose::Sit;
    CHECK_FALSE(ar::armed_now(seated));
    npc::View civ; civ.kind = npc::Kind::Person; civ.look = uint8_t(uint8_t(npc::Dress::Civilian) << 4); civ.item = uint8_t(npc::Item::Rifle);
    CHECK_FALSE(ar::armed_now(civ));                             // (a gun alone makes nobody an officer)
    CHECK(ar::gun_in_hands(uint8_t(npc::Item::Rifle)));
    CHECK_FALSE(ar::gun_in_hands(uint8_t(uint8_t(npc::Item::Rifle) << 4)));      // (set down, not in the hands)
}

TEST_CASE("armed: a shot's line passes near somebody ahead, not behind or far off", "[armed]") {
    const glm::vec3 o(0.0f), d(0.0f, 0.0f, -1.0f);
    CHECK(ar::shot_passes(o, d, glm::vec3(2.0f, 0.0f, -30.0f), ar::kShotNearM));
    CHECK_FALSE(ar::shot_passes(o, d, glm::vec3(6.0f, 0.0f, -30.0f), ar::kShotNearM));
    CHECK_FALSE(ar::shot_passes(o, d, glm::vec3(0.0f, 0.0f, 30.0f), ar::kShotNearM));      // (behind the shooter)
    CHECK_FALSE(ar::shot_passes(o, d, glm::vec3(0.0f, 0.0f, -500.0f), ar::kShotNearM));    // (beyond the reach)
    CHECK(ar::shot_passes(o, d, glm::vec3(0.0f, 1.0f, 1.0f), ar::kShotNearM));             // (beside the muzzle)
}

TEST_CASE("wanted: a shot at or near the police gives two stars at once, so they fire back", "[wanted]") {
    wt::State s;
    CHECK(s.shot(false, true));
    CHECK(s.stars == 2);
    CHECK(s.stars >= wt::kOfficerFireStars);
    CHECK(s.stars >= wt::kSoldierFireStars);
    // (one star already from shots near civilians: a shot at the police still raises it to two)
    wt::State t;
    CHECK(t.shot(true, false));
    CHECK(t.stars == 1);
    CHECK(t.stars < wt::kOfficerFireStars);
    CHECK_FALSE(t.shot(true, false));
    CHECK(t.stars == 1);
    CHECK(t.shot(true, true));
    CHECK(t.stars == 2);
    // (never lowers; nobody near: nothing)
    wt::State u; u.stars = 4;
    CHECK_FALSE(u.shot(true, true));
    CHECK(u.stars == 4);
    wt::State n;
    CHECK_FALSE(n.shot(false, false));
    CHECK(n.stars == 0);
    // (shooting an officer: at least three - npc_hits.cpp gives KillArmed)
    wt::State k; k.shot(false, true); k.crime(wt::Crime::KillArmed);
    CHECK(k.stars >= 3);
    CHECK(wt::floor_of(wt::Crime::ShotAtArmed) == 2);
}

TEST_CASE("armed: an officer busy at a scene keeps his task until called, then drops it after a short reaction", "[armed]") {
    npc::View p; p.kind = npc::Kind::Person; p.look = uint8_t((uint8_t(npc::Dress::Garrison) << 4) | npc::kLookPolice);
    CHECK_FALSE(ar::busy_officer(p));                            // (on foot, nothing to do: armed, in the fight's hands)
    npc::View kneel = p; kneel.mood = uint8_t(npc::Mood::Gather);
    CHECK(ar::busy_officer(kneel));                              // (at the scene: kneeling, pointing, looking round)
    npc::View phone = p; phone.item = uint8_t(npc::Item::Phone);
    CHECK(ar::busy_officer(phone));
    CHECK_FALSE(ar::armed_now(phone));                           // (not armed with the phone in his hand - but busy: he can be called)
    npc::View in_car = kneel; in_car.car = 2;
    CHECK_FALSE(ar::busy_officer(in_car));
    npc::View soldier = kneel; soldier.look = uint8_t(uint8_t(npc::Dress::Soldier) << 4);
    CHECK_FALSE(ar::busy_officer(soldier));
    // (not called: his task goes on, however long)
    ar::Wake w; ar::Rng r; r.s = 7u;
    for (int i = 0; i < 600; ++i) CHECK_FALSE(w.tick(false, 1.0f / 60.0f, r));
    // (called once: he drops it after kWakeMin .. kWakeMax, even if the call is not repeated)
    float t = 0.0f;
    bool on = w.tick(true, 1.0f / 60.0f, r);
    while (!on && t < 5.0f) { t += 1.0f / 60.0f; on = w.tick(false, 1.0f / 60.0f, r); }
    CHECK(on);
    CHECK(t >= ar::kWakeMin - 0.02f);
    CHECK(t <= ar::kWakeMax + 0.02f);
    CHECK(w.tick(false, 1.0f / 60.0f, r));                      // (stays dropped)
    w.reset();
    CHECK_FALSE(w.tick(false, 1.0f / 60.0f, r));
}

TEST_CASE("armed: sight passes see-through things (a fence's mesh), not walls; one clear point and a short memory are enough", "[armed]") {
    // the world along x: a fence (see-through) from 10 to 10.2, a wall from 30 to 30.3
    struct Box { float x0, x1; bool see; };
    std::vector<Box> world = { { 10.0f, 10.2f, true }, { 30.0f, 30.3f, false } };
    auto cast = [&](glm::vec3 p, glm::vec3 u, float len, glm::vec3& hit) {
        float best = 1e9f;
        for (const Box& b : world) {
            if (u.x <= 0.0f) continue;
            const float t = (b.x0 - p.x) / u.x;
            if (t >= 0.0f && t <= len && t < best) best = t;
        }
        if (best > 1e8f) return false;
        hit = p + u * best;
        return true;
    };
    auto screen = [&](glm::vec3 h, glm::vec3 u, float& through) {
        for (const Box& b : world)
            if (h.x >= b.x0 - 0.03f && h.x <= b.x1 + 0.03f) { through = (b.x1 - h.x) / u.x; return b.see; }
        return false;
    };
    const glm::vec3 eye(0.0f, 1.55f, 0.0f);
    CHECK(ar::line_seen(eye, glm::vec3(20.0f, 1.6f, 0.0f), cast, screen));          // (through the fence)
    CHECK_FALSE(ar::line_seen(eye, glm::vec3(40.0f, 1.6f, 0.0f), cast, screen));    // (the wall stops it)
    CHECK(ar::line_seen(eye, glm::vec3(5.0f, 1.6f, 0.0f), cast, screen));           // (nothing between)
    auto no_screen = [](glm::vec3, glm::vec3, float&) { return false; };
    CHECK_FALSE(ar::line_seen(eye, glm::vec3(20.0f, 1.6f, 0.0f), cast, no_screen)); // (as before: the fence's box blocked him)
    // (several points of him: one clear line is enough)
    const glm::vec3 pts[2] = { glm::vec3(40.0f, 1.6f, 0.0f), glm::vec3(20.0f, 1.3f, 0.0f) };
    int asked = 0;
    CHECK(ar::sees_any(pts, 2, [&](glm::vec3 q) { ++asked; return ar::line_seen(eye, q, cast, screen); }));
    CHECK(asked == 2);
    // (a look that fails between two that do not: still seen - no "seen / unseen" by turns)
    ar::Sight s;
    CHECK_FALSE(s.seen());
    s.looked(true); CHECK(s.seen());
    s.tick(0.25f); s.looked(false); CHECK(s.seen());
    s.tick(0.25f); s.looked(true); CHECK(s.seen());
    s.tick(0.3f); s.looked(false); s.tick(0.3f); s.looked(false);
    CHECK_FALSE(s.seen());                                       // (gone for longer than kSightMemoryS)
}

// ---- THE FIGHT (npc/combat_ai.h)
namespace cb = vibe::npc::combat;
namespace {
cb::Sense sense(glm::vec3 me, glm::vec3 target, bool sees, bool hostile = true) {
    cb::Sense s; s.hostile = hostile; s.sees = sees; s.me = me; s.target = target; s.range = ar::kOfficer.range; return s;
}
}

TEST_CASE("fight: not hostile, nothing; seen, he asks for cover, runs there and fires from it by turns", "[fight]") {
    cb::Brain b;
    const glm::vec3 me(0.0f), foe(0.0f, 0.0f, -30.0f);
    CHECK_FALSE(b.tick(sense(me, foe, true, false), 0.1f).fight);
    cb::Order o = b.tick(sense(me, foe, true), 0.1f);
    CHECK(o.fight);
    CHECK(o.want_cover);
    CHECK_FALSE(o.move);
    npc::CoverPoint c; c.pos = glm::vec3(4.0f, 0.0f, -3.0f); c.normal = glm::vec3(0.0f, 0.0f, -1.0f); c.low = true;
    b.cover(&c);
    o = b.tick(sense(me, foe, true), 0.0f);
    CHECK(o.st == cb::State::TakeCover);
    CHECK(o.move);
    CHECK(o.speed == cb::kSprintV);
    CHECK_FALSE(o.may_fire);                                     // (no shots on the run)
    CHECK(glm::distance(o.go, c.pos) < 1e-3f);
    // there: down first, then up and firing, by turns
    o = b.tick(sense(c.pos, foe, true), 0.1f);
    CHECK(o.st == cb::State::Fire);
    CHECK_FALSE(o.move);
    int up = 0, down = 0, crouched = 0;
    for (int i = 0; i < 80; ++i) {
        o = b.tick(sense(c.pos, foe, true), 0.1f);
        REQUIRE(o.st == cb::State::Fire);
        (o.may_fire ? up : down) += 1;
        crouched += o.crouch ? 1 : 0;
        CHECK(!(o.may_fire && o.crouch));
    }
    CHECK(up > 10);
    CHECK(down > 10);
    CHECK(crouched == down);                                     // (a low cover: down is crouched)
}

TEST_CASE("fight: no cover - he fights where he stands", "[fight]") {
    cb::Brain b;
    const glm::vec3 me(0.0f), foe(0.0f, 0.0f, -30.0f);
    cb::Order o = b.tick(sense(me, foe, true), 0.1f);
    REQUIRE(o.want_cover);
    b.cover(nullptr);
    o = b.tick(sense(me, foe, true), 0.0f);
    CHECK(o.st == cb::State::Fire);
    CHECK(o.may_fire);
    CHECK_FALSE(o.crouch);
}

TEST_CASE("fight: lost - he chases to where he saw him, searches, gives up", "[fight]") {
    cb::Brain b;
    glm::vec3 me(0.0f);
    const glm::vec3 foe(0.0f, 0.0f, -30.0f);
    b.tick(sense(me, foe, true), 0.1f);
    b.cover(nullptr);
    b.tick(sense(me, foe, true), 0.0f);
    cb::Order o;
    for (int i = 0; i < 40; ++i) o = b.tick(sense(me, glm::vec3(100.0f), false), 0.1f);
    CHECK(o.st == cb::State::Chase);
    CHECK(o.move);
    CHECK(glm::distance(o.go, foe) < 1e-3f);                    // (where he last saw him, not where he is now)
    me = foe;
    o = b.tick(sense(me, glm::vec3(100.0f), false), 0.1f);
    CHECK(o.st == cb::State::Search);
    CHECK(o.speed == cb::kWalkV);
    for (int i = 0; i < int(cb::kSearchS / 0.1f) + 5; ++i) o = b.tick(sense(me, glm::vec3(100.0f), false), 0.1f);
    CHECK(o.st == cb::State::Idle);
    CHECK_FALSE(o.fight);
}

TEST_CASE("fight: gunfire heard - he goes to where it came from", "[fight]") {
    cb::Brain b;
    cb::Sense s = sense(glm::vec3(0.0f), glm::vec3(0.0f), false);
    s.heard = true; s.heard_at = glm::vec3(20.0f, 0.0f, 0.0f);
    const cb::Order o = b.tick(s, 0.1f);
    CHECK(o.st == cb::State::Chase);
    CHECK(glm::distance(o.go, s.heard_at) < 1e-3f);
}

TEST_CASE("fight: under fire he stays down longer and aims worse; flanked he moves", "[fight]") {
    const glm::vec3 foe(0.0f, 0.0f, -30.0f);
    npc::CoverPoint c; c.pos = glm::vec3(0.0f); c.normal = glm::vec3(0.0f, 0.0f, -1.0f); c.low = true;
    auto up_share = [&](bool fire_on_him, float& aim) {
        cb::Brain b;
        b.tick(sense(c.pos, foe, true), 0.1f); b.cover(&c); b.tick(sense(c.pos, foe, true), 0.0f);
        int up = 0; aim = 1.0f;
        for (int i = 0; i < 300; ++i) {
            if (fire_on_him && i % 5 == 0) b.shot_near();
            const cb::Order o = b.tick(sense(c.pos, foe, true), 0.05f);
            up += o.may_fire ? 1 : 0; aim = std::min(aim, o.aim_k);
            if (o.st != cb::State::Fire) break;
        }
        return up;
    };
    float aim_calm = 0.0f, aim_pinned = 0.0f;
    const int calm = up_share(false, aim_calm), pinned = up_share(true, aim_pinned);
    CHECK(pinned < calm / 2);
    CHECK(aim_calm == 1.0f);
    CHECK(aim_pinned < 0.7f);
    // flanked: his cover no longer between them - another one, not this
    cb::Brain b;
    b.tick(sense(c.pos, foe, true), 0.1f); b.cover(&c); b.tick(sense(c.pos, foe, true), 0.0f);
    cb::Sense s = sense(c.pos, foe, true); s.covered = false;
    cb::Order o = b.tick(s, 0.1f);
    for (int i = 0; i < 40 && o.st == cb::State::Fire; ++i) o = b.tick(s, 0.1f);      // (after kFlankedS in it)
    CHECK(o.st == cb::State::Reposition);
    CHECK(o.want_cover);
    REQUIRE(b.avoid() != nullptr);
    CHECK(cb::cover_score(c, c.pos, foe, 55.0f, false, b.avoid()) == cb::kNoCover);
}

TEST_CASE("fight: a cover must face the threat; near beats far; a flank goes round", "[fight]") {
    const glm::vec3 me(0.0f), foe(0.0f, 0.0f, -30.0f);
    npc::CoverPoint good; good.pos = glm::vec3(2.0f, 0.0f, -1.0f); good.normal = glm::vec3(0.0f, 0.0f, -1.0f);
    npc::CoverPoint away = good; away.normal = glm::vec3(0.0f, 0.0f, 1.0f);
    npc::CoverPoint far = good; far.pos = glm::vec3(18.0f, 0.0f, 2.0f);
    CHECK(cb::cover_score(away, me, foe, 55.0f, false) == cb::kNoCover);
    CHECK(cb::cover_score(good, me, foe, 55.0f, false) > cb::cover_score(far, me, foe, 55.0f, false));
    npc::CoverPoint side; side.pos = glm::vec3(12.0f, 0.0f, -18.0f); side.normal = glm::normalize(glm::vec3(-12.0f, 0.0f, -12.0f));
    const std::vector<npc::CoverPoint> cs = { good, away, side };
    CHECK(cb::pick_cover(cs, me, foe, 55.0f, false) == 0);
    CHECK(cb::pick_cover(cs, me, foe, 55.0f, true) == 2);
    CHECK(cb::pick_cover({ away }, me, foe, 55.0f, false) == -1);
    npc::CoverPoint at_him = good; at_him.pos = foe + glm::vec3(0.0f, 0.0f, 3.0f);
    CHECK(cb::cover_score(at_him, me, foe, 55.0f, false) == cb::kNoCover);      // (too near the threat)
}

TEST_CASE("fight: only a cover he can see the threat from when up; none - he fights where he stands", "[fight]") {
    const glm::vec3 me(0.0f), foe(0.0f, 0.0f, -30.0f);
    npc::CoverPoint wall; wall.pos = glm::vec3(2.0f, 0.0f, -1.0f); wall.normal = glm::vec3(0.0f, 0.0f, -1.0f); wall.low = false;
    npc::CoverPoint low = wall; low.pos = glm::vec3(-4.0f, 0.0f, -2.0f); low.low = true;
    const std::vector<npc::CoverPoint> cs = { wall, low };
    CHECK(cb::pick_cover(cs, me, foe, 55.0f, false) == 0);                       // (the best scored: the wall)
    // from behind the wall he would not see him: the low cover he can fire over
    int asked = 0;
    CHECK(cb::pick_cover_seen(cs, me, foe, 55.0f, false, nullptr, [&](const npc::CoverPoint& c) { ++asked; return c.low; }) == 1);
    CHECK(asked == 2);
    CHECK(cb::pick_cover_seen(cs, me, foe, 55.0f, false, nullptr, [](const npc::CoverPoint&) { return true; }) == 0);
    CHECK(cb::pick_cover_seen(cs, me, foe, 55.0f, false, nullptr, [](const npc::CoverPoint&) { return false; }) == -1);
    // (no cover for the brain: FIRE where he stands - and he may fire while he sees him)
    cb::Brain b;
    cb::Order o = b.tick(sense(me, foe, true), 0.016f);
    REQUIRE(o.want_cover);
    b.cover(nullptr);
    o = b.tick(sense(me, foe, true), 0.016f);
    CHECK(o.st == cb::State::Fire);
    CHECK(o.may_fire);
}

TEST_CASE("fight: come to cover with the target unseen on the run, he looks before he chases; flanked only after a while", "[fight]") {
    const glm::vec3 me(0.0f), foe(0.0f, 0.0f, -30.0f);
    cb::Brain b;
    cb::Order o = b.tick(sense(me, foe, true), 0.016f);
    REQUIRE(o.want_cover);
    npc::CoverPoint c; c.pos = glm::vec3(0.0f, 0.0f, -4.0f); c.normal = glm::vec3(0.0f, 0.0f, -1.0f); c.low = true;
    b.cover(&c);
    // he runs there 5 s without seeing him
    glm::vec3 at = me;
    for (int i = 0; i < 300; ++i) { at = glm::mix(me, c.pos, float(i) / 299.0f); o = b.tick(sense(at, foe, false), 1.0f / 60.0f); }
    o = b.tick(sense(c.pos, foe, false), 1.0f / 60.0f);
    CHECK(o.st == cb::State::Fire);                              // (there: he looks - not off on a chase at once)
    for (int i = 0; i < 10; ++i) o = b.tick(sense(c.pos, foe, true), 1.0f / 60.0f);
    CHECK(o.st == cb::State::Fire);
    // his cover no longer between them: not at once ...
    cb::Sense s = sense(c.pos, foe, true); s.covered = false;
    o = b.tick(s, 1.0f / 60.0f);
    CHECK(o.st == cb::State::Fire);
    // ... after kFlankedS in it
    for (int i = 0; i < 120 && o.st == cb::State::Fire; ++i) o = b.tick(s, 1.0f / 60.0f);
    CHECK(o.st != cb::State::Fire);
}

TEST_CASE("wanted: a player at the wheel is in a car - known by the car he owns and sits in, not by a passenger's key", "[wanted]") {
    REQUIRE(ar::drives(7u, true, 7u));                 // his car, and he sits in it
    REQUIRE_FALSE(ar::drives(7u, false, 7u));          // his car, left standing: he is on foot
    REQUIRE_FALSE(ar::drives(9u, true, 7u));           // somebody else's
    REQUIRE_FALSE(ar::drives(0u, true, 0u));           // nobody's car, nobody
}

// (2026-12-13) NO RUNNING TO AND FRO: seen in the game - an officer behind his car, the player 12 m off, ran between two
// places 2 m apart every 1.3 s: neither hid him (a car is not in the cover check's world), each "flanked" sent him to the other.
TEST_CASE("fight: flanked moves him once; the next place does not send him back for a while", "[fight]") {
    const glm::vec3 foe(0.0f, 0.0f, -12.0f);
    npc::CoverPoint c1; c1.pos = glm::vec3(0.0f); c1.normal = glm::vec3(0.0f, 0.0f, -1.0f); c1.low = true;
    npc::CoverPoint c2 = c1; c2.pos = glm::vec3(3.0f, 0.0f, 0.0f);
    cb::Brain b;
    b.tick(sense(c1.pos, foe, true), 0.1f); b.cover(&c1); b.tick(sense(c1.pos, foe, true), 0.0f);
    cb::Sense s = sense(c1.pos, foe, true); s.covered = false;
    cb::Order o = b.tick(s, 0.1f);
    for (int i = 0; i < 40 && o.st == cb::State::Fire; ++i) o = b.tick(s, 0.1f);
    REQUIRE(o.st == cb::State::Reposition);
    b.cover(&c2);
    s.me = c2.pos;
    int fire = 0, moved = 0;
    for (int i = 0; i < 70; ++i) {                               // 7 s in the new place, still "not covered"
        o = b.tick(s, 0.1f);
        if (o.st == cb::State::Fire) { ++fire; continue; }
        ++moved;
        if (o.want_cover) b.cover(&c1);
    }
    CHECK(moved == 0);
    CHECK(fire == 70);
}

// ---- AN OFFICER'S DUTY BY THE WANTED LEVEL (npc/officer_duty.h, 2026-12-13)
#include "npc/officer_duty.h"
namespace du = vibe::npc::duty;

TEST_CASE("duty: nobody wanted - idle, the pistol holstered", "[duty][wanted]") {
    du::Duty d;
    const du::Out o = d.tick(du::In{}, 0.1f);
    CHECK(o.what == du::Do::Idle);
    CHECK_FALSE(o.gun_out);
    CHECK_FALSE(o.aim);
    CHECK_FALSE(o.call);
}

TEST_CASE("duty: one star - he runs up holstered, draws and warns within reach, walks up, holds a player who keeps still", "[duty][wanted]") {
    du::Duty d;
    du::In in; in.stars = 1; in.fire_from = 2; in.sees = true; in.dist = 40.0f; in.speed = 0.0f;
    du::Out o = d.tick(in, 0.1f);
    CHECK(o.what == du::Do::Approach);
    CHECK_FALSE(o.gun_out);
    CHECK(o.stop_at == du::kStopM);
    // near, but behind a wall: still the approach
    in.dist = 10.0f; in.sees = false;
    CHECK(d.tick(in, 0.1f).what == du::Do::Approach);
    // seen within reach: the pistol out and on him, one call
    in.sees = true;
    o = d.tick(in, 0.1f);
    CHECK(o.what == du::Do::Warn);
    CHECK(o.gun_out);
    CHECK(o.aim);
    CHECK(o.call);
    CHECK(o.stop_at < du::kArrestM);                             // (he comes within arrest distance)
    int calls = 0;
    for (int i = 0; i < 200; ++i) calls += d.tick(in, 0.1f).call ? 1 : 0;      // 20 s, the player standing: no more calls
    CHECK(calls == 0);
    // beside him, the player still: held at gunpoint, told once
    in.dist = 2.4f;
    o = d.tick(in, 0.1f);
    CHECK(o.what == du::Do::Arrest);
    CHECK(o.arrest_call);
    CHECK(o.aim);
    CHECK_FALSE(d.tick(in, 0.1f).arrest_call);
    // arrested: the stars gone - idle at once, the pistol back after a moment
    in.stars = 0;
    o = d.tick(in, 0.1f);
    CHECK(o.what == du::Do::Idle);
    CHECK_FALSE(o.aim);
    CHECK(o.gun_out);
    for (int i = 0; i < 40; ++i) o = d.tick(in, 0.1f);
    CHECK_FALSE(o.gun_out);
}

TEST_CASE("duty: the player runs - called again, chased at a run with the pistol away, drawn again when near", "[duty][wanted]") {
    du::Duty d;
    du::In in; in.stars = 1; in.sees = true; in.dist = 8.0f; in.speed = 5.0f;
    du::Out o = d.tick(in, 0.1f);
    REQUIRE(o.what == du::Do::Warn);
    CHECK(o.call);
    int calls = 0;
    for (int i = 0; i < 170; ++i) calls += d.tick(in, 0.1f).call ? 1 : 0;      // 17 s on the move: called again every 8 s
    CHECK(calls == 2);
    // a moving player is never "held", however near
    in.dist = 2.0f;
    CHECK(d.tick(in, 0.1f).what == du::Do::Warn);
    // out of reach (with a margin: no flicker at 16 m)
    in.dist = 19.0f;
    CHECK(d.tick(in, 0.1f).what == du::Do::Warn);
    in.dist = 30.0f;
    o = d.tick(in, 0.1f);
    CHECK(o.what == du::Do::Approach);
    CHECK_FALSE(o.aim);
    for (int i = 0; i < 40; ++i) o = d.tick(in, 0.1f);
    CHECK_FALSE(o.gun_out);                                      // (put away on the run)
    in.dist = 12.0f;
    o = d.tick(in, 0.1f);
    CHECK(o.what == du::Do::Warn);
    CHECK(o.gun_out);
}

TEST_CASE("duty: in a moving car nobody is held; from the level officers fire at the fight has him, pistol out", "[duty][wanted]") {
    du::Duty d;
    du::In in; in.stars = 1; in.sees = true; in.dist = 2.5f; in.speed = 0.0f; in.can_arrest = false;
    CHECK(d.tick(in, 0.1f).what == du::Do::Warn);
    in.can_arrest = true;
    CHECK(d.tick(in, 0.1f).what == du::Do::Arrest);
    in.stars = 2; in.dist = 30.0f; in.sees = false;
    du::Out o = d.tick(in, 0.1f);
    CHECK(o.what == du::Do::Fight);
    CHECK(o.gun_out);
    CHECK_FALSE(o.aim);                                          // (the fight's own: when he sees him)
    CHECK(o.stop_at > du::kArrestM);
    in.stars = 0;                                                // (down, or the stars gone: over at once)
    CHECK(d.tick(in, 0.1f).what == du::Do::Idle);
}

// (2026-12-13) Seen in the game at two stars: the officer got out at the driver's door, wanted the cover on the car's other
// side and ran on the spot against his own car for 12 s. Now the way goes round the car's nearer end.
TEST_CASE("duty: the way to the other side of his own car goes round its nearer end, never through it", "[duty][wanted]") {
    const glm::vec3 car(10.0f, 0.0f, 20.0f);
    const float yaw = 0.6f, hl = 2.4f, hw = 1.0f;
    const glm::vec2 f(std::sin(yaw), -std::cos(yaw)), r(std::cos(yaw), std::sin(yaw));
    const auto world = [&](float x, float z) { return glm::vec3(car.x + r.x * x + f.x * z, 0.0f, car.z + r.y * x + f.y * z); };
    const auto local = [&](glm::vec3 p) { const glm::vec2 d(p.x - car.x, p.z - car.z); return glm::vec2(glm::dot(d, r), glm::dot(d, f)); };
    const auto inside = [&](glm::vec3 p) { const glm::vec2 l = local(p); return std::abs(l.x) < hw + 0.15f && std::abs(l.y) < hl + 0.15f; };      // (the car and a little: he starts at the door, 1.2 m from its middle)
    glm::vec3 me = world(-1.2f, 0.5f);                           // at the driver's door
    const glm::vec3 goal = world(1.6f, 1.0f);                    // cover: the car's other side
    glm::vec3 via;
    REQUIRE(du::way_round_box(me, goal, car, yaw, hl, hw, via));
    CHECK(local(via).x < 0.0f);                                  // first along his own side ...
    CHECK(local(via).y > hl);                                    // ... to the nearer end (the front: both are forward of the middle)
    // walked: 5 cm steps toward what it says; he arrives, and is never inside the car
    bool there = false;
    for (int i = 0; i < 400 && !there; ++i) {
        glm::vec3 to = goal;
        if (du::way_round_box(me, goal, car, yaw, hl, hw, via)) to = via;
        const glm::vec3 d = to - me;
        const float l = glm::length(d);
        me += l > 0.05f ? d * (0.05f / l) : d;
        REQUIRE_FALSE(inside(me));
        there = glm::distance(me, goal) < 0.1f;
    }
    CHECK(there);
    // nothing in the way: no detour (the same side, and a goal away from the car)
    CHECK_FALSE(du::way_round_box(world(-1.8f, 0.0f), world(-1.8f, 6.0f), car, yaw, hl, hw, via));
    CHECK_FALSE(du::way_round_box(world(-1.8f, 0.0f), world(-9.0f, 3.0f), car, yaw, hl, hw, via));
    // the mover stops 0.3 m short of every point he is sent to: round the corner all the same (2027-01-01: he stood there for good)
    me = world(-1.2f, 0.5f);
    for (int i = 0; i < 400; ++i) {
        glm::vec3 to = goal;
        if (du::way_round_box(me, goal, car, yaw, hl, hw, via)) to = via;
        const glm::vec3 d = to - me;
        const float l = glm::length(d);
        if (l <= 0.3f) break;
        me += d * (0.05f / l);
    }
    CHECK(glm::distance(me, goal) < 0.35f);
}

TEST_CASE("fight: barred on the way to a cover he fights where he stands, and does not run at it again at once", "[fight]") {
    const glm::vec3 me(0.0f), foe(0.0f, 0.0f, -12.0f);
    npc::CoverPoint c; c.pos = glm::vec3(3.0f, 0.0f, 0.0f); c.normal = glm::vec3(0.0f, 0.0f, -1.0f); c.low = true;
    cb::Brain b;
    b.tick(sense(me, foe, true), 0.1f); b.cover(&c);
    cb::Order o = b.tick(sense(me, foe, true), 0.1f);
    REQUIRE(o.st == cb::State::TakeCover);
    REQUIRE(o.move);
    b.blocked();
    int fired = 0, asked = 0;
    for (int i = 0; i < 100; ++i) {                              // 10 s: in the open, firing, no new run for cover
        o = b.tick(sense(me, foe, true), 0.1f);
        fired += o.may_fire && !o.move ? 1 : 0;
        asked += o.want_cover ? 1 : 0;
    }
    CHECK(fired == 100);
    CHECK(asked == 0);
    for (int i = 0; i < 80 && !o.want_cover; ++i) o = b.tick(sense(me, foe, true), 0.1f);      // ... later he looks again
    CHECK(o.want_cover);
}

TEST_CASE("officers: open-space runs change sides and follow the player's new position", "[fight][motion]") {
    cb::Brain brain;
    cb::OfficerRoutes routes;
    cb::OfficerMotion motion;
    glm::vec3 me(0), target(0,0,-18);
    int left=0,right=0,advances=0,guards=0,checks=0;
    for (int tick=0;tick<200;++tick) {
        routes.begin();
        if (tick==100) target=me+glm::vec3(18,0,0);
        auto s=sense(me,target,true);
        s.mobile_officer=true;
        auto order=brain.tick(s,.1f);
        if (order.want_cover) { brain.cover(nullptr); order=brain.tick(s,0.f); }
        motion.update(order,s,false,3,.1f,routes,[&](auto,auto) { ++checks; return true; });
        if (!order.move) continue;
        REQUIRE(order.may_fire);
        REQUIRE_FALSE(order.crouch);
        REQUIRE(order.speed==cb::kRunV);
        const auto d=glm::normalize(order.go-me);
        me+=d*(.1f*order.speed);
        if (tick<100) { left+=d.x<-.2f; right+=d.x>.2f; }
        advances+=motion.mode==cb::OfficerMotion::Mode::Advance;
        guards+=motion.mode==cb::OfficerMotion::Mode::Guard;
    }
    CHECK(left>5);
    CHECK(right>5);
    CHECK(advances>10);
    CHECK(guards>10);
    CHECK(checks<30);
    auto s=sense(me,target,false);
    auto order=brain.tick(s,.1f);
    motion.update(order,s,false,3,.1f,routes,[](auto,auto){return true;});
    CHECK_FALSE(motion.moving);
    CHECK_FALSE(order.may_fire);
}

TEST_CASE("officers: respect blocked legs, reserved goals and the shared navigation budget","[fight][motion]") {
    cb::OfficerRoutes routes;
    routes.begin();
    auto s=sense(glm::vec3(0),{0,0,-18},true);
    cb::Order base;
    base.fight=true;
    base.st=cb::State::Fire;
    for (unsigned i:{0u,10u}) {
        cb::OfficerMotion m;
        auto o=base;
        m.update(o,s,false,i,.1f,routes,[](auto,auto){return true;});
        REQUIRE(o.move);
        REQUIRE_FALSE(routes.available(o.go));
        CHECK(m.mode==(i==0 ? cb::OfficerMotion::Mode::Advance : cb::OfficerMotion::Mode::Guard));
    }
    REQUIRE(routes.goals.size()==2);
    REQUIRE(glm::distance(routes.goals[0],routes.goals[1])>=1.5f);
    int probes=0;
    for (unsigned id=0;id<100;++id) {
        cb::OfficerMotion m;
        auto o=base;
        m.update(o,s,false,id,.1f,routes,[&](auto,auto){++probes;return false;});
        REQUIRE_FALSE(o.move);
    }
    CHECK(probes>0);
    CHECK(probes<=12);
    CHECK(routes.probes==0);
}

TEST_CASE("officers: movement preserves the game action only while the player is visible","[fight][motion]") {
    cb::Brain b;
    auto s=sense(glm::vec3(0),{0,0,-18},true);
    s.mobile_officer=true;
    REQUIRE(b.tick(s,.1f).want_cover);
    npc::CoverPoint c;
    c.pos={5,0,0};
    b.cover(&c);
    auto o=b.tick(s,.1f);
    CHECK(o.move);
    CHECK(o.may_fire);
    s.sees=false;
    o=b.tick(s,.1f);
    CHECK_FALSE(o.may_fire);
    s.hostile=false;
    o=b.tick(s,.1f);
    CHECK_FALSE(o.move);
    CHECK_FALSE(o.fight);
}

TEST_CASE("fight: a blocked officer tries a different spot only once", "[fight]") {
    cb::Brain b;
    npc::CoverPoint c;
    c.pos = glm::vec3(3, 0, 0);
    auto s = sense(glm::vec3(0), glm::vec3(0, 0, -20), true);
    REQUIRE(b.tick(s, 0.1f).want_cover);
    b.cover(&c);
    b.blocked(true);
    REQUIRE(b.tick(s, 0.1f).want_cover);
    REQUIRE(b.avoid());
    CHECK(glm::distance(*b.avoid(), c.pos) < 0.01f);
    c.pos.x = -3;
    b.cover(&c);
    b.blocked(true);
    CHECK_FALSE(b.tick(s, 0.1f).want_cover);
    CHECK_FALSE(b.has_cover);
}

TEST_CASE("fight: step out from a corner and return to the resting point", "[fight]") {
    cb::Brain b;
    npc::CoverPoint c;
    c.low = false;
    c.step = glm::vec3(0.85f, 0, 0);
    const glm::vec3 foe(0, 0, -20);
    REQUIRE(b.tick(sense(c.pos, foe, true), 0.1f).want_cover);
    b.cover(&c);
    auto pos = c.pos;
    bool out = false, returned = false, visible = false;
    for (int i = 0; i < 50 && !returned; ++i) {
        const auto o = b.tick(sense(pos, foe, pos.x > 0.5f), 0.1f);
        if (o.move) {
            REQUIRE(o.sidestep);
            REQUIRE_FALSE(o.may_fire);
            if (o.go.x > 0.5f) out = true;
            else returned = out;
            pos = o.go;
        }
        if (o.may_fire) { CHECK(pos.x > 0.5f); visible = true; }
    }
    CHECK(out);
    CHECK(visible);
    CHECK(returned);
}

TEST_CASE("dispatch prefers an approaching patrol over one driving away", "[wanted]") {
    CHECK(wt::dispatch_cost(141, -135, 8, true) > 600);
    CHECK(wt::dispatch_cost(275, 266, 12, false) < 600);
    CHECK(wt::dispatch_cost(50, -49, 8, false) == 50);
    CHECK(wt::dispatch_cost(140, -139, 0, false) == 140);
}

#include "engine/impact_audio.h"
TEST_CASE("Impact audio varies each material independently and filters distant hits", "[impact_audio]") {
    using namespace vibe::impact_audio;
    Bank b;
    for (int m = 0; m < Count; ++m) {
        const auto surface = Surface(m);
        unsigned mask = 0;
        int previous = -1;
        for (int n = 0; n < 15; ++n) {
            const Voice v = b.pick(surface, 12.f, .75f);
            REQUIRE(v.sample >= 0);
            REQUIRE(v.sample / variants == m);
            REQUIRE(v.sample != previous);
            CHECK(b.pick(surface, 12.f, .75f).sample == -1);
            previous = v.sample;
            mask |= 1u << (v.sample % variants);
            if (n % variants == variants - 1) { CHECK(mask == 31u); mask = 0; }
            b.tick(.03f);
        }
    }
    const auto nearHit = b.pick(Metal, 1, 1);
    const auto other = b.pick(Wood, 1, 1);
    CHECK(other.sample >= 0);
    b.tick(.1f);
    const auto farHit = b.pick(Metal, 110, 1);
    CHECK(farHit.delay > nearHit.delay);
    CHECK(farHit.gain < nearHit.gain);
    CHECK(farHit.cutoff < nearHit.cutoff);
    CHECK(b.pick(Water, 200, 1).sample == -1);
}

TEST_CASE("Military response escalates and stands down with the stars", "[wanted]") {
    namespace wt=vibe::game::wanted;
    using vibe::npc::Response;
    wt::State s;
    for (int i=0;i<5;++i) s.crime(wt::Crime::Kill);
    REQUIRE(s.stars==6);
    for (int n=6;n>=0;--n) {
        REQUIRE(s.stars==n);
        const auto mp=wt::units_for(n,Response::MilitaryPolice);
        const auto armour=wt::units_for(n,Response::Armour);
        CHECK(mp==(n>=4 ? 1 : 0));
        CHECK(armour==(n>=5 ? 2 : 0));
        CHECK(wt::units_for(n,Response::Patrol)+mp+armour==n);
        CHECK((s.stars>=wt::kFighterStars)==(n==6));
        s.tick(wt::kDecayS,false);
    }
}

TEST_CASE("Fighters cross a report, leave on recall and cannot spot behind them", "[wanted][air]") {
    namespace air=vibe::game::support;
    air::Report r{12,{14,18},true};
    for (unsigned i=0;i<32;++i) {
        const auto dir=air::heading(i);
        CHECK(air::follow(r,12,r.last-dir*1600.f,dir,0.f));
        CHECK_FALSE(air::follow(r,12,r.last+dir*235.f,dir,15.f));
        CHECK_FALSE(air::follow(r,12,r.last,dir,25.f));
        CHECK_FALSE(air::follow(r,10,r.last,dir,10.f));
    }
    CHECK(air::can_spot({0,160,0},{1,0,0},{280,0,0}));
    CHECK_FALSE(air::can_spot({0,160,0},{1,0,0},{-180,0,0}));
    CHECK_FALSE(air::can_spot({0,160,0},{1,0,0},{480,0,0}));
    r.active=false;
    CHECK_FALSE(air::follow(r,12,r.last,air::heading(0),3.f));
}

TEST_CASE("Patrols separate their search and stop leading when sight is lost", "[wanted]") {
    namespace wt = vibe::game::wanted;
    CHECK(wt::pursuit_lead(100, 25, false) == 0.f);
    CHECK(wt::pursuit_lead(12, 25, true) == 0.f);
    CHECK(wt::pursuit_lead(100, 40, true) * 40.f <= 24.01f);
    CHECK(wt::pursuit_lead(55, 10, true) > 0.f);
    CHECK(wt::search_offset(0, 0, 2).x == 0.f);
    for (int n=1; n<=wt::kMaxStars; ++n) {
        for (float t=wt::kSearchAfter; t<80.f; t+=.25f) {
            for (int i=0; i<n; ++i) {
                const auto a=wt::search_offset(t,i,n);
                CHECK(std::hypot(a.x,a.z) <= 22.01f);
                for (int j=0; j<i; ++j) {
                    const auto b=wt::search_offset(t,j,n);
                    CHECK(std::hypot(a.x-b.x,a.z-b.z)>5.f);
                }
            }
        }
    }
}

TEST_CASE("what nobody else sees brings no stars: who counts as a bystander", "[wanted]") {
    for (auto c : {wt::Crime::Hurt,wt::Crime::Kill,wt::Crime::KillArmed}) CHECK(wt::needs_bystander(c));
    for (auto c : {wt::Crime::ShotsFired,wt::Crime::ShotAtArmed,wt::Crime::RedLight,wt::Crime::PatrolHit}) CHECK_FALSE(wt::needs_bystander(c));
    const auto open=[](glm::vec3,glm::vec3){return true;};
    const auto wall=[](glm::vec3,glm::vec3){return false;};
    vibe::npc::View v;                                    // (yaw 0 looks along -z)
    v.kind=vibe::npc::Kind::Person;
    v.pose=vibe::npc::Pose::Stand;
    CHECK(law::bystander_sees(v,{0,1,-40},open));
    CHECK_FALSE(law::bystander_sees(v,{0,1,-40},wall));
    CHECK_FALSE(law::bystander_sees(v,{0,1,-70},open));
    CHECK_FALSE(law::bystander_sees(v,{0,1,30},open));   // behind his back
    CHECK(law::bystander_sees(v,{0,1,10},open));         // so near that he turns to the shot
    v.hidden=true;
    CHECK_FALSE(law::bystander_sees(v,{0,1,-10},open));
    v.hidden=false;
    v.kind=vibe::npc::Kind::Car;
    v.pose=vibe::npc::Pose::Stand;
    CHECK_FALSE(law::bystander_sees(v,{0,1,-10},open));  // a parked car sees nothing
    v.pose=vibe::npc::Pose::Drive;
    CHECK(law::bystander_sees(v,{0,1,-10},open));
}

// Until 2027-01-01 a hit was chance alone: it went through the car the player had ducked behind.
TEST_CASE("what of him shows decides whether a shot can hit, and where it goes", "[wanted][armed]") {
    namespace ar = vibe::npc::armed;
    const glm::vec3 head(0.0f, 1.6f, 0.0f), chest(0.0f, 1.3f, 0.0f);
    CHECK(ar::shown_k(0) == 0.0f);
    CHECK(ar::shown_k(ar::kShowsHead) == 0.5f);
    CHECK(ar::shown_k(ar::kShowsChest) == 1.0f); CHECK(ar::shown_k(ar::kShowsHead | ar::kShowsChest) == 1.0f);
    CHECK(ar::shown_at(ar::kShowsHead, head, chest) == head);
    CHECK(ar::shown_at(ar::kShowsHead | ar::kShowsChest, head, chest) == chest);
    CHECK(ar::shown_at(0, head, chest) == chest);      // (at what hides him)
}
