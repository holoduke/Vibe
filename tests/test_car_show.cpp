// WHERE A CAR IS SHOWN (npc/car_show.h, npc_step.cpp show_car): one even motion at every level of simulation, where the
// car is. The rule alone (a car stepped every step / second step / once a second, levels changing, a stop, a bend), and
// the NPC world under it: a busy hour on a road with a player driving round, the commuters' day seen from far, a blow.
#include <catch2/catch_test_macros.hpp>

#include "npc/brain.h"
#include "npc/car_show.h"
#include "npc/npc.h"
#include "npc/vehicle_space.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace vibe;
namespace cs = vibe::npc::car_show;

namespace {
// A car on a way: place and heading at the distance s along it.
struct Way { float R; };                                    // (a circle of radius R; 0: straight along +x)
glm::vec3 way_at(const Way& w, float s, float* yaw) {
    if (w.R <= 0.0f) { *yaw = 1.5707963f; return glm::vec3(s, 0.0f, 0.0f); }
    const float a = s / w.R;
    *yaw = cs::wrap(1.5707963f + a);                        // (forward = (sin yaw, ., -cos yaw))
    return glm::vec3(w.R * std::sin(a), 0.0f, w.R - w.R * std::cos(a));
}
struct Run { float worst_off = 0.0f, worst_step = 0.0f, worst_back = 0.0f, worst_pace = 0.0f; };
// The car drives `pace(t)` along the way; it is stepped every `every(step)` steps of the world. What is shown against
// where it is, a step at a time.
template <class Pace, class Every> Run drive(const Way& way, Pace pace, Every every, int steps) {
    Run r;
    cs::State s;
    float dist = 0.0f, yaw = 0.0f;
    glm::vec3 p = way_at(way, 0.0f, &yaw);
    cs::begin(s, p, yaw, pace(0.0f)); s.at = p; s.yaw_at = yaw;
    int wait = every(0);
    std::vector<float> true_d(1, 0.0f);
    for (int k = 0; k < steps; ++k) {
        const float t = float(k) * cs::kStep;
        if (--wait <= 0) {
            p = way_at(way, dist, &yaw);
            REQUIRE(cs::anchor(s, p, yaw, pace(t), float(std::max<int>(s.lead, 1)) * cs::kStep));
            wait = every(k + 1);
        }
        const glm::vec3 was = s.at;
        cs::advance(s, false);
        // (what is shown at the end of this step of the world: the car where it is now)
        float ty; const glm::vec3 next = way_at(way, dist, &ty);
        const float moved = glm::distance(s.at, was);
        float fy; way_at(way, dist, &fy);
        const glm::vec2 f(std::sin(fy), -std::cos(fy));
        if (k > 30) {
            r.worst_off = std::max(r.worst_off, glm::distance(s.at, next));
            r.worst_step = std::max(r.worst_step, moved - pace(t) * cs::kStep);
            r.worst_back = std::max(r.worst_back, -(glm::dot(glm::vec2(s.at.x - was.x, s.at.z - was.z), f)));
            r.worst_pace = std::max(r.worst_pace, std::abs(moved / cs::kStep - pace(t)));
        }
        dist += pace(t + cs::kStep) * cs::kStep;            // (the car itself moves every step of the clock, whoever looks)
    }
    return r;
}
}  // namespace

TEST_CASE("A distant car pulling away from a jam eases back into the moving queue", "[recovery][car_show]") {
    cs::State s;
    cs::begin(s,{},1.5707963f,2.5f);
    s.at={2.5f,0,0};
    s.spd=2.5f;
    REQUIRE(cs::anchor(s,{10.f,0,0},1.5707963f,11.f,1.f));
    for (int i=0;i<10;++i) {
        const float x=s.at.x, speed=s.spd;
        cs::advance(s,true);
        s.spd=(s.at.x-x)/cs::kStep;
        CHECK(s.spd<=speed+1.21f);
    }
    CHECK(s.spd>10.f);
}

TEST_CASE("A medium update after a distant queue limits catch-up speed", "[car_show][fuelstop]") {
    cs::State s;
    cs::begin(s,{},1.5707963f,14.f);
    s.at={-1.4f,0,0};
    s.spd=14.f;
    cs::advance(s,true);
    REQUIRE(cs::anchor(s,{2.2f,0,0},1.5707963f,22.f,cs::kStep));
    const auto was=s.at;
    cs::advance(s,false);
    const float shown=(s.at.x-was.x)/cs::kStep;
    CHECK(shown>14.f);
    CHECK(shown<=15.21f);
}

TEST_CASE("car show: a steady car is shown where it is at every level - every step, every second, once a second", "[npc][car_show]") {
    for (float R : { 0.0f, 150.0f }) for (int ev : { 1, 2, 10, 13 }) {
        const Run r = drive(Way{ R }, [](float) { return 25.0f; }, [&](int) { return ev; }, 600);
        INFO("radius " << R << ", stepped every " << ev << ": " << r.worst_off << " m off at worst, a step " << r.worst_step << " m longer than its pace");
        CHECK(r.worst_off < (R > 0.0f ? 0.12f : 0.01f));    // (a bend carried on as an arc: centimetres after a second)
        CHECK(r.worst_step < 0.05f);                        // (never a leap: a step is the pace's)
        CHECK(r.worst_pace < 0.5f);
        CHECK(r.worst_back <= 0.0f);
    }
}

TEST_CASE("car show: a level change is no jump - the interval changes, what is shown goes on evenly", "[npc][car_show]") {
    // every step for 5 s, once a second for 10 s, every second step, once in 1.3 s (it waited for the budget), every step ...
    auto every = [](int k) { const int ph = (k / 70) % 5; return ph == 0 ? 1 : ph == 1 ? 10 : ph == 2 ? 2 : ph == 3 ? 13 : 1; };
    auto pace = [](float t) { return 22.0f + 4.0f * std::sin(t * 0.35f); };      // (its pace swells and ebbs, 1.4 m/s2 at most)
    const Run r = drive(Way{ 220.0f }, pace, every, 3000);
    INFO(r.worst_off << " m off at worst, a step " << r.worst_step << " m longer than its pace, pace off by " << r.worst_pace << " m/s");
    CHECK(r.worst_off < 3.0f);                              // (once in 1.3 s, a pace that changes by 1.4 m/s2: seen that late)
    CHECK(r.worst_step < 0.45f);                            // (at 1.8 - 2.6 m a step)
    CHECK(r.worst_pace < 4.5f);
    CHECK(r.worst_back <= 0.0f);
}

TEST_CASE("car show: a car that brakes to a stop is carried to its stop and no further; one that stops dead is not shown driving on", "[npc][car_show]") {
    // 20 m/s, braking 4 m/s2 from t = 4 s, standing from t = 9 s - stepped once a second
    auto pace = [](float t) { return t < 4.0f ? 20.0f : std::max(0.0f, 20.0f - 4.0f * (t - 4.0f)); };
    for (int ev : { 1, 2, 10 }) {
        const Run r = drive(Way{ 0.0f }, pace, [&](int) { return ev; }, 200);
        INFO("stepped every " << ev << ": " << r.worst_off << " m off at worst, " << r.worst_back << " m backwards at worst");
        CHECK(r.worst_off < (ev == 10 ? 3.0f : 0.25f));     // (once a second: the brake is seen a second late - 2 m, eased out)
        CHECK(r.worst_back < (ev == 10 ? 0.3f : 0.03f));
    }
    // stopped dead (the guard held it): a step later it is known, and what is shown ends at the car
    cs::State s; cs::begin(s, glm::vec3(0.0f), 1.5707963f, 20.0f); s.at = glm::vec3(0.0f); s.yaw_at = 1.5707963f;
    glm::vec3 p(0.0f);
    for (int k = 0; k < 20; ++k) { p.x += 2.0f; REQUIRE(cs::anchor(s, p, 1.5707963f, 20.0f, 0.1f)); cs::advance(s, false); }
    CHECK(std::abs(s.at.x - p.x) < 0.001f);                 // (stepped every step: exactly where it is)
    float over = 0.0f;
    for (int k = 0; k < 20; ++k) { REQUIRE(cs::anchor(s, p, 1.5707963f, 0.0f, 0.1f)); cs::advance(s, false); over = std::max(over, s.at.x - p.x); }
    CHECK(over < 0.001f);                                   // (never shown past where it was stopped)
    CHECK(std::abs(s.at.x - p.x) < 0.01f);
    // put somewhere else: said so, never driven there
    CHECK_FALSE(cs::anchor(s, p + glm::vec3(300.0f, 0.0f, 0.0f), 1.5707963f, 0.0f, 0.1f));
}

// ================================================================ the NPC world under it
namespace {
npc::Road ring() {
    npc::Road r;
    r.length = 2000.0f;
    r.at = [](float s, glm::vec3& pos, glm::vec2& dir) {
        const float R = 2000.0f / 6.2831853f, a = s / R;
        pos = glm::vec3(40.0f + R - R * std::cos(a), 0.0f, R * std::sin(a));
        dir = glm::vec2(std::sin(a), std::cos(a));
        return true;
    };
    return r;
}
glm::vec3 ring_pt(float s, float off = 0.0f, glm::vec2* dir = nullptr) {
    glm::vec3 p; glm::vec2 d;
    ring().at(s, p, d);
    if (dir) *dir = d;
    return p + glm::vec3(-d.y, 0.0f, d.x) * off;
}
bool drives(const npc::View& v) { return v.kind == npc::Kind::Car && !v.hidden && v.pos.y > -1000.0f; }

// What is shown of every car, a step of the world at a time.
struct Watch {
    std::vector<npc::View> was;
    std::vector<float> mean;                                // (the pace it was shown at, eased over about a second)
    float worst_step = 0.0f, worst_pace_err = 0.0f, worst_surge = 0.0f, worst_off[3] = { 0.0f, 0.0f, 0.0f };
    int leaps = 0, samples = 0, level_changes = 0;
    std::vector<int> lv, at_lv;                             // (its level, and for how many steps it has had it)
    void look(npc::World& w) {
        const std::vector<npc::View>& v = w.state();
        if (mean.size() < v.size()) { mean.resize(v.size(), -1.0f); lv.resize(v.size(), 0); at_lv.resize(v.size(), 0); }
        for (size_t i = 0; i < v.size(); ++i) {
            if (!drives(v[i])) { mean[i] = -1.0f; continue; }
            const int l = std::clamp(w.level(int(i)), 0, 2);
            if (i < was.size() && drives(was[i])) {
                const float d = glm::distance(glm::vec2(v[i].pos.x, v[i].pos.z), glm::vec2(was[i].pos.x, was[i].pos.z));
                ++samples;
                if (l != lv[i]) { ++level_changes; at_lv[i] = 0; } else ++at_lv[i];
                if (d > 8.0f) { ++leaps; mean[i] = -1.0f; }      // (put somewhere else: counted, and held against what the world says it began anew)
                else {
                    worst_step = std::max(worst_step, d);
                    worst_pace_err = std::max(worst_pace_err, std::abs(std::abs(v[i].speed) * npc::kStep - d));
                    if (mean[i] >= 0.0f) worst_surge = std::max(worst_surge, d / npc::kStep - mean[i]);
                    mean[i] = mean[i] < 0.0f ? d / npc::kStep : mean[i] + 0.1f * (d / npc::kStep - mean[i]);
                }
                // (against the agent's own place at its last step: what is shown is that car a step - or its interval - on)
                npc::View own;
                if (i < size_t(npc::kMaxAgents) && w.view_now(int(i), own) && (l != 0 || at_lv[i] > 20)) worst_off[l] = std::max(worst_off[l], glm::distance(own.pos, v[i].pos) - std::abs(v[i].speed) * npc::kStep * (l == 0 ? 0.0f : l == 1 ? 1.0f : 12.0f));
            }
            lv[i] = l;
        }
        was = v;
    }
};
}  // namespace

TEST_CASE("car show world: a busy hour on the road, a player driving round - no car leaps, at any level or level change", "[npc][car_show][car_show_world]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    w.set_road(ring());
    w.populate(9, 60);                                      // (60 cars on 2 km: queues, overtaking, the police)
    Watch x;
    for (int s = 0; s < 36000; ++s) {
        glm::vec2 d; const glm::vec3 e = ring_pt(float(s) * 1.7f, -1.9f, &d);      // (17 m/s: slower and faster cars pass and are passed)
        w.set_eyes({ e }); w.set_eye_dirs({ d });
        w.update(npc::kStep);
        x.look(w);
    }
    const npc::World::ShowCount n = w.show_count();
    std::printf("[car_show] road hour: %d samples, %d level changes; the longest step %.2f m, the most a step was above the car's pace of the second before %.1f m/s; "
                "pace told against the way shown %.4f m a step; off the car's own place beyond its motion: full %.2f m, medium %.2f m, far %.2f m; leaps over 8 m %d (begun anew %d, held a step %d, put at its place %d)\n",
                x.samples, x.level_changes, double(x.worst_step), double(x.worst_surge), double(x.worst_pace_err), double(x.worst_off[0]), double(x.worst_off[1]), double(x.worst_off[2]), x.leaps, n.begun, n.held, n.put);
    CHECK(x.level_changes > 200);
    CHECK(x.leaps <= n.begun);                              // (only a car that the world put somewhere else - back on the road after it left)
    CHECK(x.worst_step < 47.0f * npc::kStep * 1.25f);       // (a police car on a call: 47 m/s)
    CHECK(x.worst_surge < 9.0f);
    CHECK(x.worst_pace_err < 2.5e-3f);                       // (View::speed IS the way shown in the step)
    CHECK(x.worst_off[0] < 0.02f);                          // (a car that has been FULL for two seconds - what its promotion corrected is eased out: shown where it is)
    CHECK(w.sane());
}

TEST_CASE("car show world: a car struck hard goes on from where it is shown - no jump at the blow, the slide shown as it slides", "[npc][car_show]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    w.set_road(ring());
    w.populate(3, 0);
    const int c = w.add_car(300.0f, 1, 20.0f);
    glm::vec3 eye = ring_pt(300.0f);
    for (int s = 0; s < 30; ++s) { w.set_eyes({ eye }); w.update(npc::kStep); }
    const npc::View before = w.state()[size_t(c)];
    npc::View own;
    REQUIRE(w.view_now(c, own));
    INFO("shown " << glm::distance(before.pos, own.pos) << " m from its own place at " << before.speed << " m/s");
    CHECK(glm::distance(before.pos, own.pos) < 0.02f);      // (the car's own place: not a step behind it)
    const glm::vec2 fwd(std::sin(before.yaw), -std::cos(before.yaw)), right(-fwd.y, fwd.x);
    REQUIRE(w.push_car(c, glm::vec3(right.x, 0.0f, right.y) * 7.0f, 0.5f));
    npc::View was = w.state()[size_t(c)];
    CHECK(glm::distance(was.pos, before.pos) < 2.5f);       // (the blow itself moves what is shown no further than a step of its motion)
    float worst = 0.0f, off = 0.0f;
    for (int s = 0; s < 90; ++s) {
        w.set_eyes({ eye }); w.update(npc::kStep);
        const npc::View v = w.state()[size_t(c)];
        worst = std::max(worst, glm::distance(v.pos, was.pos));
        REQUIRE(w.view_now(c, own));
        off = std::max(off, glm::distance(v.pos, own.pos));
        CHECK(std::abs(std::abs(v.speed) * npc::kStep - glm::distance(glm::vec2(v.pos.x, v.pos.z), glm::vec2(was.pos.x, was.pos.z))) < 2.5e-3f);
        was = v;
    }
    INFO("the longest step of the slide " << worst << " m; " << off << " m from its own place beyond its motion");
    CHECK(worst < 2.6f);                                    // (21 m/s with the blow: 2.1 m a step)
    CHECK(off < 0.05f);                                     // (the slide is shown where the car is: a blow lands on the car)
}

// ---------------------------------------------------------------- the commuters' day, seen from far and from close by
namespace {
// (tests/test_npc_brain.cpp's small site west of the ring and its commuters: a home at the site, an aisle with bays beside the ring)
const char* kShowSite =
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

void show_commute_world(npc::World& w, int n, int traffic) {
    REQUIRE(w.load_site_text(kShowSite, glm::vec3(0.0f)));
    w.set_road(ring());
    auto sst = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
    npc::CommuteSetup S;
    npc::CommuteLane in; in.name = "site:inpark+aisle"; in.v_max = 4.2f;
    npc::CommuteLane out; out.name = "site:outpark"; out.v_max = 4.2f; out.minor = true;
    npc::CommuteLane aisle; aisle.name = "aisle"; aisle.v_max = 5.0f; aisle.minor = true;
    for (float s = 500.0f; s <= 700.0f; s += 2.0f) aisle.pts.push_back(ring_pt(s, 1.9f - 25.0f * sst(500.0f, 545.0f, s) * (1.0f - sst(655.0f, 700.0f, s))));
    npc::CommuteLane turn; turn.name = "site-turn:inpark"; turn.v_max = 6.0f; turn.minor = true;
    S.lanes = { in, out, aisle, turn };
    S.homes.push_back({ "station", 1, 0, 1.0f });
    for (float s = 560.0f; s <= 640.0f; s += 2.6f) {
        glm::vec2 d;
        const glm::vec3 p = ring_pt(s, 1.9f - 25.0f - 5.25f, &d);
        const glm::vec2 left(d.y, -d.x);
        S.bays.push_back({ p, std::atan2(left.x, -left.y), 2 });
    }
    for (int k = 0; k < 6; ++k) S.walk.push_back(ring_pt(600.0f, 1.9f - 25.0f - 4.0f * float(k)));
    REQUIRE(w.set_commute(S, n));
    w.populate(3, traffic);
}
}  // namespace

TEST_CASE("car show world: the commuters' day with the road's traffic, a player far off who then drives round - no car leaps", "[npc][car_show][car_show_world][commute]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    show_commute_world(w, 12, 24);
    Watch x;
    int far_most = 0;
    for (int s = 0; s < 30000; ++s) {
        // 20 minutes from the far side of the ring (630 m from the car park: the commuters at the coarse levels), then driving round
        glm::vec2 d(0.0f); glm::vec3 e = ring_pt(1500.0f, 20.0f);
        if (s >= 12000) e = ring_pt(float(s - 12000) * 1.5f + 1500.0f, -1.9f, &d);
        w.set_eyes({ e }); w.set_eye_dirs({ d });
        w.update(npc::kStep);
        x.look(w);
        if (s % 10 == 0) {
            int far = 0;
            const std::vector<npc::View>& v = w.state();
            for (size_t i = size_t(npc::kMaxAgents); i < v.size(); i += 2) if (drives(v[i]) && v[i].pose == npc::Pose::Drive && w.level(int(i)) == 2) ++far;
            far_most = std::max(far_most, far);
        }
    }
    const npc::World::ShowCount n = w.show_count();
    const npc::World::CommuteCount cc = w.commute_count();
    std::printf("[car_show] commuters: %d samples, %d level changes, %d commuters' cars far at once at most; the longest step %.2f m, the most a step was above the car's pace of the second before %.1f m/s; "
                "pace told against the way shown %.4f m a step; leaps over 8 m %d (begun anew %d, held a step %d, put at its place %d)\n",
                x.samples, x.level_changes, far_most, double(x.worst_step), double(x.worst_surge), double(x.worst_pace_err), x.leaps, n.begun, n.held, n.put);
    (void)cc;
    CHECK(far_most >= 1);
    CHECK(x.leaps <= n.begun);
    CHECK(x.worst_step < 47.0f * npc::kStep * 1.25f);
    CHECK(x.worst_surge < 9.0f);
    CHECK(x.worst_pace_err < 2.5e-3f);
    CHECK(w.sane());
}
