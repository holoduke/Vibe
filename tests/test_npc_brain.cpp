// THE BRAIN (npc/brain.h): the level of simulation of every NPC agent - the level chosen, hysteresis, who is
// due when, the budget, promotion, determinism. And the cost meter's exclusive times (npc/cost.h).
// The NPC world under it (levels in a living world, a far queue kept, what is shown never jumps): test_npc.cpp
// "[brain]".
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "npc/brain.h"
#include "npc/cost.h"
#include "npc/road_table.h"
#include "npc/traffic_follow.h"

#include <cmath>
#include <vector>

using namespace vibe;
using npc::Brain;
using npc::Lod;

TEST_CASE("Crowded sessions choose the same observers as the exhaustive NPC rules", "[npc][brain]") {
    Brain b;
    for (int n : {240, 16, 11, 0, 83}) {
        std::vector<glm::vec3> at;
        std::vector<glm::vec2> forward;
        for (int i=0; i<n; ++i) {
            at.emplace_back(n==83 ? 15.f : float(i*137%1009),2.f,float(i*241%907));
            if (i%9!=8) forward.emplace_back(std::cos(float(i)),std::sin(float(i)));
        }
        b.set_eyes(at,forward);
        for (int j=0; j<120; ++j) {
            glm::vec3 p(float(j*41%1207)-100,0.f,float(j*79%1223)-130);
            const float r=float(j*11%160);
            bool watched=false;
            float best=1e9f;
            for (size_t i=0; i<at.size(); ++i) {
                const glm::vec2 d(p.x-at[i].x,p.z-at[i].z);
                float dist=glm::length(d);
                watched |= dist<r;
                if (dist>b.config().beside && i<forward.size() && glm::dot(d,forward[i])<.26f*dist)
                    dist*=b.config().behind;
                best=std::min(best,dist);
            }
            REQUIRE(b.watched(p,r)==watched);
            REQUIRE(b.seen(p,r)==Brain::sees(at,forward,p,r));
            REQUIRE(b.distance(p)==Catch::Approx(best));
        }
    }
}


namespace {
// One step with every slot placed where `pos` says (x along +x from the player at the origin, who looks along +x).
void step(Brain& b, const std::vector<float>& x, Lod floor = Lod::Far, Lod ceil = Lod::Full) {
    for (int i = 0; i < b.size(); ++i) b.place(i, glm::vec3(x[size_t(i)], 0.0f, 0.0f), floor, ceil);
    b.begin_step();
}
void eye(Brain& b, glm::vec3 at = glm::vec3(0.0f), glm::vec2 look = glm::vec2(1.0f, 0.0f)) { b.set_eyes({ at }, { look }); }
// Steps until the slot's level has settled (a level changes only when the agent is due).
Lod settle(Brain& b, const std::vector<float>& x, int slot, Lod floor = Lod::Far, Lod ceil = Lod::Full) {
    for (int i = 0; i < 25; ++i) step(b, x, floor, ceil);
    return b.level(slot);
}
}  // namespace

TEST_CASE("brain: the level follows the distance to the nearest player", "[npc][brain]") {
    Brain b; eye(b);
    const int car = b.add(Brain::Kind::Car), man = b.add(Brain::Kind::Person);
    const Brain::Rule rc = b.config().rule[1], rp = b.config().rule[0];
    REQUIRE(settle(b, { 50.0f, 50.0f }, car) == Lod::Full);
    REQUIRE(b.level(man) == Lod::Full);
    REQUIRE(settle(b, { rc.full_out + 20.0f, rp.full_out + 20.0f }, car) == Lod::Medium);
    REQUIRE(b.level(man) == Lod::Medium);
    REQUIRE(settle(b, { rc.far_in + 50.0f, rp.far_in + 50.0f }, car) == Lod::Far);
    REQUIRE(b.level(man) == Lod::Far);
    // (a person is FAR long before a car is)
    REQUIRE(settle(b, { 300.0f, 300.0f }, car) == Lod::Medium);
    REQUIRE(b.level(man) == Lod::Far);
}

TEST_CASE("brain: nobody told where the players are, or switched off - everybody in full detail, every step", "[npc][brain]") {
    Brain b;
    const int a = b.add(Brain::Kind::Car);
    for (int i = 0; i < 30; ++i) { step(b, { 5000.0f }); REQUIRE(b.level(a) == Lod::Full); REQUIRE(b.due(a)); REQUIRE(b.dt(a) == Catch::Approx(0.1f)); }
    eye(b); b.set_on(false);
    for (int i = 0; i < 30; ++i) { step(b, { 5000.0f }); REQUIRE(b.level(a) == Lod::Full); REQUIRE(b.due(a)); }
    b.set_on(true);
    REQUIRE(settle(b, { 5000.0f }, a) == Lod::Far);
}

TEST_CASE("brain: hysteresis - an agent at a radius does not change level back and forth", "[npc][brain]") {
    Brain b; eye(b);
    const int a = b.add(Brain::Kind::Car);
    const Brain::Rule r = b.config().rule[1];
    // (between the two radii the level is whatever it was)
    const float mid = 0.5f * (r.full_in + r.full_out);
    REQUIRE(settle(b, { 10.0f }, a) == Lod::Full);
    REQUIRE(settle(b, { mid }, a) == Lod::Full);
    REQUIRE(settle(b, { r.full_out + 5.0f }, a) == Lod::Medium);
    REQUIRE(settle(b, { mid }, a) == Lod::Medium);
    REQUIRE(settle(b, { r.full_in - 5.0f }, a) == Lod::Full);
    // (wobbling 3 m either side of one radius: no change at all)
    int changes = 0; Lod was = b.level(a);
    for (int i = 0; i < 400; ++i) {
        step(b, { r.full_in + ((i / 7) % 2 ? 3.0f : -3.0f) });
        if (b.level(a) != was) { ++changes; was = b.level(a); }
    }
    REQUIRE(changes == 0);
    const float fmid = 0.5f * (r.far_in + r.far_out);
    REQUIRE(settle(b, { r.far_in + 5.0f }, a) == Lod::Far);
    REQUIRE(settle(b, { fmid }, a) == Lod::Far);
    REQUIRE(settle(b, { r.far_out - 5.0f }, a) == Lod::Medium);
    REQUIRE(settle(b, { fmid }, a) == Lod::Medium);
}

TEST_CASE("brain: behind a player's back counts as further off, right beside him never; the nearest of all players counts", "[npc][brain]") {
    Brain b;
    const int a = b.add(Brain::Kind::Car);
    const Brain::Rule r = b.config().rule[1];
    const float d = r.full_in - 30.0f;                      // FULL when looked at ...
    eye(b, glm::vec3(0.0f), glm::vec2(1.0f, 0.0f));
    REQUIRE(settle(b, { d }, a) == Lod::Full);
    eye(b, glm::vec3(0.0f), glm::vec2(-1.0f, 0.0f));         // ... the same place behind him: not
    REQUIRE(d * b.config().behind > r.full_out);
    REQUIRE(settle(b, { d }, a) == Lod::Medium);
    REQUIRE(settle(b, { 20.0f }, a) == Lod::Full);           // (right behind him: FULL - he can turn round)
    REQUIRE(b.dist(a) == Catch::Approx(20.0f));
    // a second player far off who looks at it from near: his distance counts
    REQUIRE(settle(b, { 3000.0f }, a) == Lod::Far);
    b.set_eyes({ glm::vec3(0.0f), glm::vec3(2950.0f, 0.0f, 0.0f) }, { glm::vec2(1.0f, 0.0f), glm::vec2(1.0f, 0.0f) });
    REQUIRE(settle(b, { 3000.0f }, a) == Lod::Full);
    REQUIRE(b.dist(a) == Catch::Approx(50.0f));
    // seen / watched: one rule for every system
    eye(b, glm::vec3(0.0f), glm::vec2(1.0f, 0.0f));
    REQUIRE(b.seen(glm::vec3(100.0f, 0.0f, 0.0f), 160.0f));
    REQUIRE_FALSE(b.seen(glm::vec3(-100.0f, 0.0f, 0.0f), 160.0f));       // behind his back
    REQUIRE(b.seen(glm::vec3(-10.0f, 0.0f, 0.0f), 160.0f));              // right beside him
    REQUIRE_FALSE(b.seen(glm::vec3(200.0f, 0.0f, 0.0f), 160.0f));
    REQUIRE(b.watched(glm::vec3(-100.0f, 0.0f, 0.0f), 160.0f));
}

TEST_CASE("brain: what the agent's state allows holds the level - a manoeuvre is FULL anywhere, a parked car FAR beside a player", "[npc][brain]") {
    Brain b; eye(b);
    const int a = b.add(Brain::Kind::Car);
    REQUIRE(settle(b, { 4000.0f }, a, Lod::Full) == Lod::Full);
    REQUIRE(b.counts().full_unseen == 1);                    // (FULL where no player would make it so: counted)
    REQUIRE(settle(b, { 4000.0f }, a, Lod::Medium) == Lod::Medium);
    REQUIRE(b.counts().full_unseen == 0);
    REQUIRE(settle(b, { 4000.0f }, a, Lod::Far) == Lod::Far);
    REQUIRE(settle(b, { 5.0f }, a, Lod::Far, Lod::Far) == Lod::Far);
    REQUIRE(settle(b, { 5.0f }, a, Lod::Far, Lod::Medium) == Lod::Medium);
    REQUIRE(settle(b, { 5.0f }, a, Lod::Full, Lod::Far) == Lod::Full);    // (a demand beats what it is worth)
}

TEST_CASE("brain: who is due when - FULL every step, MEDIUM and FAR at their intervals, spread over the steps, no time lost", "[npc][brain]") {
    Brain b; eye(b);
    const Brain::Rule r = b.config().rule[1];
    const int kN = 60;
    std::vector<float> x;
    for (int i = 0; i < kN; ++i) { b.add(Brain::Kind::Car); x.push_back(i < 20 ? 20.0f : i < 40 ? r.full_out + 40.0f : r.far_in + 100.0f); }
    for (int i = 0; i < 40; ++i) step(b, x);                 // (settled)
    REQUIRE(b.counts().level[0] == 20); REQUIRE(b.counts().level[1] == 20); REQUIRE(b.counts().level[2] == 20);
    std::vector<float> t(size_t(kN), 0.0f);
    std::vector<int> n(size_t(kN), 0);
    int most_far = 0, most_med = 0;
    const int kSteps = 200;
    for (int s = 0; s < kSteps; ++s) {
        step(b, x);
        int far_now = 0, med_now = 0;
        for (int i = 0; i < kN; ++i) {
            if (!b.due(i)) continue;
            t[size_t(i)] += b.dt(i); ++n[size_t(i)];
            if (b.level(i) == Lod::Far) ++far_now;
            if (b.level(i) == Lod::Medium) ++med_now;
        }
        most_far = std::max(most_far, far_now); most_med = std::max(most_med, med_now);
        REQUIRE(b.counts().due[0] == 20);
    }
    for (int i = 0; i < kN; ++i) {
        const int every = i < 20 ? 1 : i < 40 ? b.config().medium_every : b.config().far_every;
        REQUIRE(n[size_t(i)] == kSteps / every);                              // its interval, exactly
        REQUIRE(t[size_t(i)] == Catch::Approx(float(kSteps) * 0.1f).margin(1e-3));      // all of the time, whatever the level
    }
    // (spread: no step has all of a level's agents - at most about a share of them)
    REQUIRE(most_far <= 8);            // 20 over 10 steps: 2 a step if perfectly even
    REQUIRE(most_med <= 17);           // 20 over 2 steps
}

TEST_CASE("brain: the budget - no more of a level in one step than allowed, nobody starves, no time is lost", "[npc][brain]") {
    Brain b; eye(b);
    b.config().far_budget = 3; b.config().medium_budget = 5;
    const Brain::Rule r = b.config().rule[1];
    const int kN = 80;
    std::vector<float> x;
    for (int i = 0; i < kN; ++i) { b.add(Brain::Kind::Car); x.push_back(i < 40 ? r.full_out + 40.0f : r.far_in + 100.0f); }
    for (int i = 0; i < 60; ++i) step(b, x);
    std::vector<float> t(size_t(kN), 0.0f);
    std::vector<int> n(size_t(kN), 0), longest(size_t(kN), 0), wait(size_t(kN), 0), first(size_t(kN), -1);
    int deferred = 0;
    const int kSteps = 600;
    for (int s = 0; s < kSteps; ++s) {
        step(b, x);
        REQUIRE(b.counts().due[1] <= 5);
        REQUIRE(b.counts().due[2] <= 3);
        deferred += b.counts().deferred;
        for (int i = 0; i < kN; ++i) {
            ++wait[size_t(i)];
            if (!b.due(i)) continue;
            longest[size_t(i)] = std::max(longest[size_t(i)], wait[size_t(i)]); wait[size_t(i)] = 0;
            ++n[size_t(i)];
            if (first[size_t(i)] < 0) first[size_t(i)] = s; else t[size_t(i)] += b.dt(i);      // (the time from its first step in the window on)
        }
    }
    REQUIRE(deferred > 0);                                   // (40 MEDIUM want 20 a step, 5 are allowed: the budget bites)
    for (int i = 0; i < kN; ++i) {
        REQUIRE(n[size_t(i)] >= kSteps / 30);                // everybody gets his turn: 40 agents, 3 or 5 a step
        REQUIRE(longest[size_t(i)] <= 30);
        REQUIRE(t[size_t(i)] + float(wait[size_t(i)]) * 0.1f == Catch::Approx(float(kSteps - 1 - first[size_t(i)]) * 0.1f).margin(1e-2));
    }
}

TEST_CASE("brain: promotion - at the end of the agent's own interval, at once when its state demands it or a player is suddenly close", "[npc][brain]") {
    Brain b; eye(b);
    const int a = b.add(Brain::Kind::Car);
    const Brain::Rule r = b.config().rule[1];
    REQUIRE(settle(b, { r.far_in + 200.0f }, a) == Lod::Far);
    // a player comes within the MEDIUM radius: the level changes at its next own step, not before
    while (!b.due(a)) step(b, { r.far_in + 200.0f });
    step(b, { r.far_out - 20.0f });
    int waited = 1;
    while (b.level(a) == Lod::Far) { REQUIRE_FALSE(b.due(a)); step(b, { r.far_out - 20.0f }); ++waited; REQUIRE(waited <= b.config().far_every); }
    REQUIRE(b.level(a) == Lod::Medium);
    REQUIRE(b.due(a));                                       // (the step it changes at is a step of its own)
    REQUIRE(b.dt(a) == Catch::Approx(0.1f * float(b.config().far_every)));       // ... with the whole stretch behind it
    // its state demands FULL (struck, a manoeuvre): at once, with the time since its last step
    REQUIRE(settle(b, { r.far_in + 200.0f }, a) == Lod::Far);
    while (!b.due(a)) step(b, { r.far_in + 200.0f });
    step(b, { r.far_in + 200.0f });
    REQUIRE_FALSE(b.due(a));
    step(b, { r.far_in + 200.0f }, Lod::Full);
    REQUIRE(b.due(a)); REQUIRE(b.level(a) == Lod::Full);
    REQUIRE(b.dt(a) == Catch::Approx(0.2f));
    // a player appears right beside it: at once too
    REQUIRE(settle(b, { r.far_in + 200.0f }, a) == Lod::Far);
    while (!b.due(a)) step(b, { r.far_in + 200.0f });
    step(b, { 25.0f });
    REQUIRE(b.due(a)); REQUIRE(b.level(a) == Lod::Full);
}

TEST_CASE("brain: a site sleeps when the last player is far from its edge and wakes when one comes near", "[npc][brain]") {
    Brain b;
    const int s = b.add(Brain::Kind::Site);
    const Brain::Rule r = b.config().rule[2];
    auto at = [&](float d) { b.place(s, glm::vec3(d + 40.0f, 0.0f, 0.0f), Lod::Far, Lod::Full, 40.0f); b.begin_step(); return b.awake(s); };
    REQUIRE_FALSE(at(100.0f));                               // (nobody told where the players are: asleep)
    eye(b);
    REQUIRE(at(r.sleep_out - 10.0f));
    REQUIRE(at(0.5f * (r.sleep_in + r.sleep_out)));          // between the radii: as it was
    REQUIRE_FALSE(at(r.sleep_in + 10.0f));
    REQUIRE_FALSE(at(0.5f * (r.sleep_in + r.sleep_out)));
    REQUIRE(at(r.sleep_out - 10.0f));
    b.set_on(false);                                         // (the switch is for people and cars: sites sleep as before)
    REQUIRE_FALSE(at(r.sleep_in + 10.0f));
}

TEST_CASE("brain: the same players and places give the same levels and the same steps", "[npc][brain]") {
    auto run = [](std::vector<int>& out) {
        Brain b;
        std::vector<float> x;
        for (int i = 0; i < 150; ++i) { b.add(i % 3 ? Brain::Kind::Car : Brain::Kind::Person); x.push_back(float(i) * 9.0f); }
        for (int s = 0; s < 500; ++s) {
            b.set_eyes({ glm::vec3(float(s) * 2.5f, 0.0f, 0.0f), glm::vec3(900.0f, 0.0f, 50.0f) }, { glm::vec2(1.0f, 0.0f), glm::vec2(0.0f) });
            for (int i = 0; i < b.size(); ++i) b.place(i, glm::vec3(x[size_t(i)] + 0.01f * float(s), 0.0f, 0.0f), (i + s / 50) % 11 == 0 ? Lod::Full : Lod::Far);
            b.begin_step();
            for (int i = 0; i < b.size(); ++i) out.push_back(int(b.level(i)) * 4 + (b.due(i) ? int(b.dt(i) * 10.0f + 0.5f) * 16 + 1 : 0));
        }
    };
    std::vector<int> a, c;
    run(a); run(c);
    REQUIRE(a == c);
}

TEST_CASE("npc cost: a system's time is its own - a scope inside another takes its time out of the outer one", "[npc][brain][npc_cost]") {
    namespace cost = npc::cost;
    cost::enable(true);
    std::string line;
    while (!cost::end_frame(line, 1)) {}                     // (a window of its own)
    volatile double sink = 0.0;
    {
        cost::Scope outer(cost::Commuters);
        for (int i = 0; i < 20000; ++i) sink = sink + std::sqrt(double(i));
        {
            cost::Scope inner(cost::Planner);
            for (int i = 0; i < 400000; ++i) sink = sink + std::sqrt(double(i));
        }
    }
    cost::note_step();
    REQUIRE(cost::end_frame(line, 1));
    const cost::Window& w = cost::last();
    REQUIRE(w.frames == 1); REQUIRE(w.step_frames == 1);
    REQUIRE(w.sys_mean_us[cost::Planner] > 0.0);
    REQUIRE(w.sys_mean_us[cost::Planner] > 3.0 * w.sys_mean_us[cost::Commuters]);      // (20 times the work inside)
    REQUIRE(w.mean_us == Catch::Approx(w.sys_mean_us[cost::Planner] + w.sys_mean_us[cost::Commuters]).epsilon(1e-6));
    REQUIRE(line.find("[npc-cost]") == 0);
    REQUIRE(line.find("planner") != std::string::npos);
    cost::enable(false);
    REQUIRE_FALSE(cost::end_frame(line, 1));
}

TEST_CASE("npc road table: the table gives the road's own places and directions, asks the function no more, keeps a seam", "[npc][brain][road_table]") {
    long calls = 0;
    npc::Road ring;
    ring.length = 2000.0f;
    ring.at = [&calls](float s, glm::vec3& pos, glm::vec2& dir) {
        ++calls;
        const float R = 2000.0f / 6.2831853f, a = s / R;
        pos = glm::vec3(R - R * std::cos(a), 3.0f + 0.01f * s, R * std::sin(a));
        dir = glm::vec2(std::sin(a), std::cos(a));
        return true;
    };
    const npc::Road tab = npc::road_table(ring);
    REQUIRE(tab.length == ring.length);
    const long built = calls;
    REQUIRE(built <= 2002);
    float worst_p = 0.0f, worst_d = 0.0f;
    for (float s = -30.0f; s < 2030.0f; s += 0.37f) {
        glm::vec3 p; glm::vec2 d;
        REQUIRE(tab.at(s, p, d));
        const float sw = s < 0.0f ? s + 2000.0f : s >= 2000.0f ? s - 2000.0f : s;
        const float R = 2000.0f / 6.2831853f, a = sw / R;
        const glm::vec3 q(R - R * std::cos(a), 3.0f + 0.01f * sw, R * std::sin(a));
        // (the height runs up along this ring and falls back at its seam: the last metre is not compared)
        if (sw < 1999.0f) worst_p = std::max(worst_p, glm::distance(p, q));
        worst_d = std::max(worst_d, glm::distance(d, glm::vec2(std::sin(a), std::cos(a))));
        REQUIRE(std::abs(glm::length(d) - 1.0f) < 1e-4f);
    }
    REQUIRE(calls == built);                                 // (the function is not asked again)
    REQUIRE(worst_p < 0.005f);
    REQUIRE(worst_d < 0.002f);
    // a straight road that jumps back at its end: the last metre runs to the END, not across to the start
    npc::Road line;
    line.length = 500.0f;
    line.at = [](float s, glm::vec3& pos, glm::vec2& dir) { pos = glm::vec3(0.0f, 0.0f, s); dir = glm::vec2(0.0f, 1.0f); return true; };
    const npc::Road lt = npc::road_table(line);
    glm::vec3 p; glm::vec2 d;
    REQUIRE(lt.at(499.6f, p, d));
    REQUIRE(p.z > 499.0f);
}

// ================================================================ THE NPC WORLD UNDER THE BRAIN
#include "npc/npc.h"
#include "npc/vehicle_space.h"

#include <algorithm>
#include <sstream>
#include <string>

namespace {
// A circle of 2 km round whose west-most point lies at (40, 0) (tests/test_npc.cpp's road).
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
}  // namespace

TEST_CASE("brain world: a road with a player on it - every level at once, far cars keep driving, nothing overlaps", "[npc][brain][brain_world]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    w.set_road(ring());
    w.populate(5, 30);
    const glm::vec3 eye = ring_pt(0.0f);
    std::vector<glm::vec3> last;
    std::vector<float> way;
    int most[3] = { 0, 0, 0 };
    for (int s = 0; s < 1800; ++s) {
        w.set_eyes({ eye });
        w.update(npc::kStep);
        const std::vector<npc::View>& v = w.state();
        if (last.size() < v.size()) { last.resize(v.size()); way.resize(v.size(), 0.0f); for (size_t i = 0; i < v.size(); ++i) last[i] = v[i].pos; }
        for (size_t i = 0; i < v.size(); ++i) { if (drives(v[i])) way[i] += glm::distance(last[i], v[i].pos); last[i] = v[i].pos; }
        const npc::Brain::Counts& c = w.brain().counts();
        for (int l = 0; l < 3; ++l) most[l] = std::max(most[l], c.level[l]);
        if (s % 10 == 0) REQUIRE(space.overlaps() == 0);
    }
    REQUIRE(most[0] > 0); REQUIRE(most[1] > 0); REQUIRE(most[2] > 5);       // (the ring is 640 m across: most of it is far from one player)
    REQUIRE(w.sane());
    const std::vector<npc::View>& v = w.state();
    int cars = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        if (!drives(v[i]) || v[i].pose != npc::Pose::Drive) continue;
        ++cars;
        INFO("car " << i << " drove " << way[i] << " m in three minutes, level " << w.level(int(i)));
        REQUIRE(way[i] > 1200.0f);                           // (a slow driver's 12 m/s is 2 km in that time)
    }
    REQUIRE(cars >= 20);
}

TEST_CASE("brain world: what is shown of a car never jumps - a player driving round, and one who appears beside a far car", "[npc][brain][brain_world]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    w.set_road(ring());
    w.populate(9, 30);
    std::vector<npc::View> was;
    float worst = 0.0f; int promoted = 0;
    std::vector<int> lv;
    auto step = [&](glm::vec3 eye, glm::vec2 look) {
        w.set_eyes({ eye }); w.set_eye_dirs({ look });
        w.update(npc::kStep);
        const std::vector<npc::View>& v = w.state();
        if (lv.size() < v.size()) lv.resize(v.size(), 0);
        for (size_t i = 0; i < v.size() && i < was.size(); ++i) {
            const int l = w.level(int(i));
            if (drives(v[i]) && l < lv[i]) ++promoted;
            lv[i] = l;
            if (!drives(v[i]) || !drives(was[i])) continue;
            const float d = glm::distance(v[i].pos, was[i].pos);
            const float allowed = std::max({ std::abs(v[i].speed), std::abs(was[i].speed), 3.0f }) * npc::kStep * 1.3f + 0.6f;
            worst = std::max(worst, d - allowed);
            INFO("car " << i << " shown " << d << " m further in one step at " << v[i].speed << " m/s (was " << was[i].speed << "), level " << l);
            REQUIRE(d <= allowed);
        }
        was = v;
    };
    // a player driving round the ring at 35 m/s, the way he looks
    for (int s = 0; s < 1200; ++s) { glm::vec2 d; const glm::vec3 e = ring_pt(float(s) * 3.5f, -1.9f, &d); step(e, d); }
    REQUIRE(promoted > 20);                                  // (cars came nearer and were promoted, again and again)
    // ... who then is suddenly somewhere else: beside the car that is furthest from him
    for (int rounds = 0; rounds < 4; ++rounds) {
        const glm::vec3 from = ring_pt(float(rounds) * 500.0f);
        for (int s = 0; s < 60; ++s) step(from, glm::vec2(0.0f));
        int far_car = -1; float fd = 0.0f;
        for (size_t i = 0; i < was.size(); ++i) if (drives(was[i]) && was[i].pose == npc::Pose::Drive && glm::distance(was[i].pos, from) > fd) { fd = glm::distance(was[i].pos, from); far_car = int(i); }
        REQUIRE(far_car >= 0);
        REQUIRE(w.level(far_car) != int(Lod::Full));
        const glm::vec3 beside = was[size_t(far_car)].pos + glm::vec3(8.0f, 0.0f, 0.0f);
        step(beside, glm::vec2(0.0f));
        REQUIRE(w.level(far_car) == int(Lod::Full));          // (at once)
        for (int s = 0; s < 50; ++s) step(beside, glm::vec2(0.0f));
    }
    REQUIRE(worst <= 0.0f);
    REQUIRE(w.sane());
}

TEST_CASE("brain world: a queue that formed far away is that queue when a player arrives", "[npc][brain][brain_world]") {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    w.set_road(ring());
    w.populate(7, 0);
    // both lanes shut at s = 1000 (two cars left across the road), four cars on their way there
    npc::Obstacle a, b;
    a.id = 1; a.pos = ring_pt(1000.0f, 1.9f); b.id = 2; b.pos = ring_pt(1000.0f, -1.9f);
    { glm::vec2 d; ring_pt(1000.0f, 0.0f, &d); a.yaw = b.yaw = std::atan2(d.x, -d.y); }
    std::vector<int> cars;
    for (float s : { 600.0f, 650.0f, 700.0f, 750.0f }) cars.push_back(w.add_car(s, 1, 20.0f));
    for (int c : cars) REQUIRE(c >= 0);
    const glm::vec3 far_eye = ring_pt(0.0f);                 // 640 m from the place
    for (int s = 0; s < 300; ++s) { w.set_eyes({ far_eye }); w.set_obstacles({ a, b }); w.update(npc::kStep); }
    // the queue: all four stand before it, in the order they came, a car's length and more apart - and none in full detail
    std::vector<glm::vec3> stood;
    for (int c : cars) {
        const npc::View& v = w.state()[size_t(c)];
        INFO("car " << c << " at " << v.pos.x << ", " << v.pos.z << " speed " << v.speed << " level " << w.level(c));
        REQUIRE(std::abs(v.speed) < 0.3f);
        REQUIRE(glm::distance(v.pos, a.pos) < 90.0f);
        REQUIRE(w.level(c) != int(Lod::Full));
        stood.push_back(v.pos);
    }
    for (size_t i = 0; i + 1 < stood.size(); ++i) {
        REQUIRE(glm::distance(stood[i], stood[i + 1]) > 4.5f);
        REQUIRE(glm::distance(stood[i], a.pos) > glm::distance(stood[i + 1], a.pos));      // (who started further back stands further back)
    }
    REQUIRE(space.overlaps() == 0);
    // a player arrives beside it
    const glm::vec3 near_eye = ring_pt(960.0f, 14.0f);
    for (int s = 0; s < 30; ++s) {
        w.set_eyes({ near_eye }); w.set_obstacles({ a, b }); w.update(npc::kStep);
        for (size_t i = 0; i < cars.size(); ++i) {
            const npc::View& v = w.state()[size_t(cars[i])];
            INFO("step " << s << " car " << cars[i] << " is " << glm::distance(v.pos, stood[i]) << " m from where it stood");
            REQUIRE(glm::distance(v.pos, stood[i]) < 0.5f);  // (it stands where it stood: not put anywhere, not reset)
        }
        REQUIRE(space.overlaps() == 0);
    }
    for (int c : cars) REQUIRE(w.level(c) == int(Lod::Full));
}

TEST_CASE("brain world: the same seed, the same players and the same steps give the same world", "[npc][brain][brain_world]") {
    auto run = [](std::vector<npc::View>& out) {
        npc::VehicleSpace space;
        npc::World w;
        w.set_space(&space);
        w.set_road(ring());
        w.populate(11, 30);
        for (int s = 0; s < 900; ++s) {
            glm::vec2 d; const glm::vec3 e = ring_pt(float(s) * 2.0f, 3.0f, &d);
            w.set_eyes({ e, ring_pt(1200.0f, 30.0f) }); w.set_eye_dirs({ d, glm::vec2(0.0f) });
            w.update(npc::kStep);
        }
        out = w.state();
    };
    std::vector<npc::View> a, b;
    run(a); run(b);
    REQUIRE(a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        REQUIRE(a[i].pos == b[i].pos);
        REQUIRE(a[i].yaw == b[i].yaw);
        REQUIRE(a[i].speed == b[i].speed);
        REQUIRE(a[i].hidden == b[i].hidden);
    }
}

// ---------------------------------------------------------------- the commuters under the brain
namespace {
// tests/test_npc.cpp's small site west of the ring and its commuters' world: a home at the site, an aisle with bays
// beside the ring between 500 and 700 m.
const char* kBrainSite =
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

void brain_commute_world(npc::World& w, int n) {
    REQUIRE(w.load_site_text(kBrainSite, glm::vec3(0.0f)));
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
    w.populate(3, 0);                                        // (no traffic of the world's own: the commuters alone - two of the site's visitors backing out of
                                                             //  their bays at once hold each other for good in this small site, in full detail too)
}
struct CommuteRun { std::string log; npc::World::CommuteCount n; int overlaps = 0; int far_most = 0, medium_most = 0; bool sane = false; std::string census; };
// Forty minutes of the commuters' day; `eye`: a player there (null: nobody - everything in full detail).
CommuteRun commute_run(const glm::vec3* eye) {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    brain_commute_world(w, 12);
    CommuteRun r;
    for (int s = 0; s < 24000; ++s) {
        if (eye) w.set_eyes({ *eye });
        w.update(npc::kStep);
        if (s % 20 == 0) r.overlaps = std::max(r.overlaps, space.overlaps());
        if (s % 50 == 0) { const std::string l = w.commute_log(); if (r.log.size() < 6000) { std::istringstream is(l); for (std::string ln; std::getline(is, ln);) if (ln.find("plans ") == std::string::npos) r.log += ln.substr(0, 230) + "\n"; } }
        int lv[3] = { 0, 0, 0 };
        if (s % 10 == 0) {
            const std::vector<npc::View>& v = w.state();
            for (size_t i = size_t(npc::kMaxAgents); i < v.size(); i += 2) if (drives(v[i]) && v[i].pose == npc::Pose::Drive) ++lv[std::min(w.level(int(i)), 2)];
            r.far_most = std::max(r.far_most, lv[2]); r.medium_most = std::max(r.medium_most, lv[1]);
        }
    }
    r.n = w.commute_count();
    r.sane = w.sane();
    r.census = w.commute_census();
    r.log += w.describe_site();
    { const std::vector<npc::View>& v = w.state(); for (size_t i = 0; i < size_t(npc::kMaxAgents) && i < v.size(); ++i) if (v[i].kind == npc::Kind::Car && !v[i].hidden && glm::distance(v[i].pos, glm::vec3(0.0f)) < 60.0f) r.log += "car " + std::to_string(i) + " level " + std::to_string(w.level(int(i))) + " pose " + std::to_string(int(v[i].pose)) + " at " + std::to_string(v[i].pos.x) + " " + std::to_string(v[i].pos.z) + " v " + std::to_string(v[i].speed) + ";  "; }
    return r;
}
}  // namespace

TEST_CASE("brain world: commuters far from every player still drive to work and home - as many trips, nothing overlaps", "[npc][brain][brain_world][commute]") {
    const CommuteRun full = commute_run(nullptr);
    // a player on the far side of the ring: 630 m from the car park, 450 m from the commuters' home
    const glm::vec3 eye = ring_pt(1500.0f, 20.0f);
    const CommuteRun far = commute_run(&eye);
    INFO("in full detail: " << full.census);
    INFO("with a player far off: " << far.census);
    INFO(far.log);
    INFO("levels of the commuters' cars on the road, the most at once: " << far.medium_most << " medium, " << far.far_most << " far");
    REQUIRE(full.n.trips >= 4);
    REQUIRE(far.far_most + far.medium_most >= 3);            // (they were not in full detail)
    REQUIRE(far.far_most >= 1);
    REQUIRE(far.n.trips * 10 >= full.n.trips * 7);           // the day goes on at its pace
    REQUIRE(far.n.stuck <= std::max(full.n.stuck + 3, 5));
    REQUIRE(far.n.off_road == 0);
    REQUIRE(far.n.wrong_way == 0);
    REQUIRE(far.overlaps == 0);                              // no vehicle in another, at any level
    REQUIRE(full.overlaps == 0);
    REQUIRE(far.sane);
}

TEST_CASE("Sleeping residents spend no budget or simulation time until wake", "[npc][brain]") {
    Brain b;
    eye(b);
    for (int i=0;i<300;++i)
        b.place(b.add(Brain::Kind::Person),{400,0,0},Lod::Far,Lod::Full,0,true);
    for (int i=0;i<100;++i) b.begin_step();
    CHECK(b.counts().dormant==300);
    CHECK(b.counts().due[2]==0);
    CHECK(b.counts().deferred==0);
    b.place(0,{1,0,0});
    b.begin_step();
    REQUIRE(b.due(0));
    CHECK(b.level(0)==Lod::Full);
    CHECK(b.dt(0)==Catch::Approx(.1f));
}

TEST_CASE("Shared scheduler lends only unused capacity and preserves urgency", "[npc][brain]") {
    Brain b;
    eye(b);
    b.config().share_budget=true;
    for (int i=0;i<812;++i) b.place(b.add(Brain::Kind::Person),{500,0,0});
    b.begin_step();
    CHECK(b.counts().borrowed==96);
    CHECK(b.counts().due[2]==120);
    b.place(811,{0,0,0},Lod::Full);
    b.begin_step();
    CHECK(b.due(811));
    for (int t=0;t<200;++t) {
        b.begin_step();
        CHECK(b.counts().due[1]+b.counts().due[2]<=120);
        if (t>50) CHECK(b.counts().deferred==0);
    }
    b.set_eyes({},{});
    b.begin_step();
    CHECK(b.counts().due[0]==812);
}

TEST_CASE("A busy plaza keeps immediate interactions at full rate", "[npc][brain]") {
    Brain b;
    eye(b);
    b.config().full_background=4;
    for (int i=0;i<30;++i) b.place(b.add(Brain::Kind::Person),{float(40+i),0,0});
    b.place(b.add(Brain::Kind::Person),{5,0,0});
    b.place(b.add(Brain::Kind::Person),{1000,0,0},Lod::Full);
    b.place(b.add(Brain::Kind::Car),{70,0,0});
    for (int t=0;t<40;++t) {
        b.begin_step();
        CHECK(b.counts().due[0]==7);
        for (int i:{0,1,2,3,30,31,32}) CHECK(b.level(i)==Lod::Full);
        CHECK(b.level(29)==Lod::Medium);
    }
}

#include "npc/town.h"
#include <numeric>
#include <thread>

TEST_CASE("town: staggered jobs produce the same district totals and routines", "[npc][town]") {
    using namespace npc::town;
    Population serial, jobs;
    serial.init(42,50000,23);
    jobs.init(42,50000,23);
    int calls=0;
    jobs.parallel=[&](int n,int,const auto& work) {
        ++calls;
        std::thread worker([&]{work(0,n/2);});
        work(n/2,n);
        worker.join();
    };
    for (int i=0;i<49;++i) {
        serial.advance(14,1);
        jobs.advance(i?2:14,i?0:1);
    }
    REQUIRE(calls==49);
    REQUIRE(jobs.cursor==0);
    REQUIRE(jobs.routine==serial.routine);
    REQUIRE(jobs.demand==serial.demand);
    REQUIRE(jobs.stats.routines==serial.stats.routines);
    REQUIRE(std::accumulate(jobs.demand.begin(),jobs.demand.end(),0)==50000);
    jobs.advance(14,1);
    REQUIRE(calls==49);
    for (int i=0;i<49;++i) jobs.advance(2,0);
    REQUIRE(jobs.stats.routines[0]==50000);
    REQUIRE(std::accumulate(jobs.demand.begin(),jobs.demand.end(),0)==0);
}

TEST_CASE("town: friendship and reputation survive reload and bad saves are atomic", "[npc][town]") {
    using namespace npc::town;
    Population p,q;
    p.init(17,10000,4);
    q.init(17,10000,4);
    p.meet(0,9999,1);
    p.meet(9999,0,2);
    p.reputation(0,-10,3);
    REQUIRE(p.bus.log[1].what==Change::Reunion);
    const auto data=p.encode();
    REQUIRE(q.restore(data));
    REQUIRE(q.history[0].standing==-5);
    REQUIRE(q.history[9999].friend_id==1);
    REQUIRE(q.history[0].meetings==2);
    REQUIRE_FALSE(q.restore(data.substr(0,data.size()-4)));
    REQUIRE_FALSE(q.restore("town1 17 10000\n0 1 1 0 0\nend\n"));
    REQUIRE_FALSE(q.restore("town1 18 10000\nend\n"));
    REQUIRE_FALSE(q.restore("town1 17 10000\n0 2 2147483648 0 0\nend\n"));
    REQUIRE_FALSE(q.restore("town1 17 10000\n0 2 3-1 0\nend\n"));
    REQUIRE_FALSE(q.restore("town1 17 10000\n0 2 3 1 0\nend\njunk"));
    REQUIRE_FALSE(q.restore("town3 17 10000\n1 0\n1 0 0\n0 2 3 1 0 0 0 0 35 0 0 0 2\nend\n"));
    REQUIRE(q.encode()==data);
}

TEST_CASE("town: bounded signals and event lifecycle", "[npc][town]") {
    using namespace npc::town;
    Bus bus;
    for (unsigned i=0;i<300;++i) bus.send({Change::Welcome,i});
    uint64_t cursor=0;
    unsigned next=172;
    bus.read(cursor,[&](Signal s){ REQUIRE(s.who==next++); });
    REQUIRE(next==300);
    Director d;
    auto tick=[&](float t){ d.tick(t,18,0,0,3,false,false,bus); };
    tick(8);
    REQUIRE(d.event==Event::Shelter);
    REQUIRE(d.invites(3));
    REQUIRE_FALSE(d.invites(4));
    tick(22);
    REQUIRE(d.phase==Phase::Active);
    tick(70);
    REQUIRE_FALSE(d.invites(3));
    tick(79);
    REQUIRE(d.phase==Phase::Quiet);
    d.tick(107,14,1,0,4,false,true,bus);
    REQUIRE(d.event==Event::Reunion);
}

TEST_CASE("town: households, work and unfinished encounters survive loading", "[npc][town]") {
    using namespace npc::town;
    Population p;
    p.init(13,10000,8);
    p.parties[8]=p.parties[9]={8,9,Group::Couple};
    CHECK(p.address(8)==p.address(9));
    CHECK(p.address(8)!=p.address(8+npc::kMaxAgents));
    CHECK(p.destination(8,Routine::Work)==int((p.job(8)-1)/16));
    CHECK(p.encounter(8,11,true,1)==Story::Dispute);
    Population q;
    q.init(13,10000,8);
    REQUIRE(q.restore(p.encode()));
    CHECK(q.job(8)==p.job(8));
    CHECK(q.encounter(11,8,false,34)==Story::Apology);
    CHECK(q.history[8].resolved==1);
    CHECK(q.history[11].contact==0);
    CHECK(q.restore("town1 13 10000\n8 12 3 1 4\nend\n"));
    CHECK(q.history[8].meetings==3);
    CHECK_FALSE(q.restore("town2 13 10000\n8 0 0 0 0 1 12 0\nend\n"));
}

TEST_CASE("town: director varies repeated gatherings and rests longer in busy areas", "[npc][town]") {
    using namespace npc::town;
    Director d;
    Bus b;
    d.tick(8,12,1,0,1,true,false,b);
    REQUIRE(d.event==Event::Market);
    d.tick(22,12,1,0,1,true,false,b);
    d.tick(70,12,1,0,1,true,false,b);
    d.pressure=1;
    d.tick(79,12,1,0,1,true,false,b);
    REQUIRE(d.until==129);
    d.tick(129,12,1,0,1,true,false,b);
    REQUIRE(d.event!=Event::Market);
}

TEST_CASE("town: a shoulder bump requires a close opposing pair on one floor", "[npc][town]") {
    using npc::town::shoulder_contact;
    CHECK(shoulder_contact(.6f,.1f,-1,2));
    CHECK_FALSE(shoulder_contact(.8f,.1f,-1,2));
    CHECK_FALSE(shoulder_contact(.6f,.4f,-1,2));
    CHECK_FALSE(shoulder_contact(.6f,.1f,1,2));
    CHECK_FALSE(shoulder_contact(.6f,.1f,-1,.1f));
}

TEST_CASE("town: the residential floors exclude the podium and story apartment", "[npc][town][tower]") {
    using namespace npc::town;
    Population p;
    p.init(8,10000,4);
    p.tower=true;
    int previous=0;
    for (int i=0;i<kFlats;++i) {
        const int room=p.apartment(1024+i);
        REQUIRE(room>previous);
        CHECK(room/100>=3);
        CHECK(room/100!=33);
        CHECK(room/100<=71);
        CHECK(room%100<=8);
        previous=room;
    }
    CHECK(p.apartment(512)==p.apartment(1024));
    CHECK(p.apartment(1024+kFlats)==0);
    CHECK(shift(0,8));
    CHECK_FALSE(shift(0,22));
    CHECK_FALSE(shift(1,8));
}

TEST_CASE("town: a checkout balances inventory, payment and word of mouth", "[npc][town]") {
    using namespace npc::town;
    Population p;
    p.init(1234,10000,4);
    p.hourChange(23);
    p.shops[2].stock=1;
    CHECK(p.buy(7,2,2));
    CHECK(p.history[7].cash==27);
    CHECK_FALSE(p.buy(8,2,3));
    CHECK(p.history[8].cash==35);
    CHECK(p.shops[2].stock==0);
    CHECK(p.shops[2].sales==1);
    CHECK(p.shops[2].missed==1);
    p.spread(7,9,4);
    p.spread(9,10,5);
    p.spread(10,11,6);
    CHECK(p.history[9].news==2);
    CHECK(p.history[10].news==1);
    CHECK(p.history[11].news==0);
    p.history[11].affinity=-2;
    p.spread(7,11,7);
    CHECK(p.history[11].news==0);
    Population q;
    q.init(1234,10000,4);
    REQUIRE(q.restore(p.encode()));
    REQUIRE(q.encode()==p.encode());
    q.hourChange(0);
    CHECK(q.shops[2].stock==4);
    q.hourChange(0);
    CHECK(q.shops[2].stock==4);
    const auto data=q.encode();
    CHECK_FALSE(q.restore("town3 1234 10000\n1 12\n-1 0 0\nend\n"));
    CHECK(q.encode()==data);
}

TEST_CASE("town: workers earn once per shift across saves", "[npc][town]") {
    using namespace npc::town;
    Population p;
    p.init(8,1024,3);
    p.advance(10,1);
    const auto it=std::find(p.routine.begin(),p.routine.end(),Routine::Work);
    REQUIRE(it!=p.routine.end());
    const int id=int(it-p.routine.begin());
    REQUIRE(p.history[id].cash==47);
    Population q;
    q.init(8,1024,3);
    REQUIRE(q.restore(p.encode()));
    q.advance(10,1);
    REQUIRE(q.history[id].cash==47);
    q.advance(2,1);
    q.advance(10,1);
    CHECK(q.history[id].cash==59);
}

TEST_CASE("town: tower windows wait for the lift, dim for sleep and never bleed into neighbours", "[town][tower]") {
    using namespace npc::town;
    Windows w;
    std::array<bool,kFlats> at{};
    w.update(20,at,15);
    REQUIRE(w.enabled);
    CHECK(w.count==0);
    for (int i:{0,7,8,239,240,543}) at[i]=true;
    for (int t=0;t<59;++t) w.update(20,at,15);
    REQUIRE(w.count==0);
    for (int t=0;t<55;++t) w.update(20,at,15);
    REQUIRE(w.count==6);
    for (int i=0;i<kFlats;++i) {
        REQUIRE((w.level(i)>0)==at[i]);
        const int address=flat(i);
        const int row=address/100-3-(address/100>33);
        const int room=(address%100-1)*4;
        CHECK(int((w.light[row]>>(room&28))&15)==w.level(i));
    }
    const int level=w.level(7);
    at[7]=false;
    w.update(20,at,15);
    REQUIRE(w.level(7)==level-1);
    for (int t=0;t<20;++t) w.update(3,at,15);
    CHECK(w.count==0);
    CHECK(w.mean==0);
}

TEST_CASE("town: frame pressure backs off gradually and catches up without starving districts", "[town][brain]") {
    using namespace npc::town;
    Population p;
    p.init(12,50000,20);
    p.budget.sample(.2f,200);
    CHECK(p.budget.tier==0);
    for (int i=0;i<100;++i) p.budget.sample(.04f,200);
    REQUIRE(p.budget.tier==2);
    CHECK(p.budget.searches()==12);
    p.advance(10,1);
    CHECK(p.cursor==512);
    for (int i=1;i<98;++i) p.advance(10,1);
    REQUIRE(p.cursor==0);
    REQUIRE(std::accumulate(p.demand.begin(),p.demand.end(),0)==50000);
    for (int i=0;i<700;++i) p.budget.sample(.012f,20);
    CHECK(p.budget.tier==0);
    CHECK(p.budget.searches()==24);
}

TEST_CASE("town: delivery reopens checkout, market prompts a different site to host an event", "[town]") {
    using namespace npc::town;
    Population p;
    p.init(2,2048,5);
    p.shops[3].stock=0;
    REQUIRE_FALSE(p.buy(4,3,6));
    p.supply(3,7);
    REQUIRE(p.shops[3].stock==16);
    CHECK(p.buy(4,3,8));
    auto& d=p.director;
    uint64_t cursor=0;
    auto read=[&]{p.bus.read(cursor,[&](Signal s){d.hear(s);});};
    read();
    REQUIRE(d.market==3);
    for (float t:{8.f,22.f,70.f,79.f}) {
        d.tick(t,14,1,0,3,false,false,p.bus);
        if (t==8) CHECK(d.event==Event::Market);
        read();
    }
    d.route(4,100);
    d.tick(100,14,1,0,4,false,false,p.bus);
    CHECK(d.festival);
    CHECK(d.zone==4);
    CHECK(d.nextSite==-1);
    d.hear({Change::Supply,3,2,101});
    d.route(2,290);
    CHECK(d.market==-1);
}

TEST_CASE("town: pose audit filters single frame misses and resets after a long gap", "[town]") {
    npc::town::Audit a;
    a.sample(5,0,.4f,0,0);
    a.sample(10,.5f,.4f,0,0);
    CHECK_FALSE(a.jump);
    CHECK(a.floating<3);
    a.sample(15,1,.4f,0,0);
    CHECK(a.floating==3);
    a.sample(20,7,0,0,0);
    CHECK(a.jump);
    CHECK(a.floating==0);
    a.sample(100,19,0,0,0);
    CHECK_FALSE(a.jump);
}

#include "game/resident_dialog.h"
#include <sstream>
TEST_CASE("town: authored profiles reload atomically and choices resolve through the game runner","[town]") {
    using namespace npc::town;
    Community social;
    std::istringstream input("1 31 1 \"Robin Lee\" Baker \"live music\"\n");
    REQUIRE(social.configure(input));
    std::istringstream underage("2 17 1 Lee Cook hiking");
    CHECK_FALSE(social.configure(underage));
    for (int id=1;id<=10000;++id) REQUIRE(social.describe(id,hash(id),1,2).person.age>=18);
    std::istringstream duplicate("1 32 0 Sam Teacher hiking\n1 40 0 Sky Cook football");
    CHECK_FALSE(social.configure(duplicate));
    const auto c=social.describe(1,17,1,2);
    CHECK(c.person.name=="Robin Lee");
    CHECK(c.person.hobby=="live music");
    const auto dialog=game::dialog::resident_dialog(c);
    for (auto& node:dialog.nodes) {
        REQUIRE(node.choices.size()<=game::dialog::kMaxChoices);
        for (auto& choice:node.choices) REQUIRE(dialog.find(choice.next)>=0);
    }
    game::dialog::Runner r;
    long long cash=100;
    r.start(dialog,cash);
    for (int pick:{2,0}) {
        r.line_done(cash);
        REQUIRE(r.choose(pick));
        r.answer_done(cash);
    }
    CHECK(game::dialog::resident_action(r.at().id)==Interaction::Help);
    CHECK(cash==100);
}
TEST_CASE("town: a favour survives saving, counts distinct neighbours and rewards once","[town]") {
    using namespace npc::town;
    Population p;
    p.init(5,50000,8);
    auto& s=p.community;
    auto talk=[&](int id,Interaction interaction) {
        return s.interact(id,1,3,interaction,s.describe(id,17,1,2));
    };
    REQUIRE_FALSE(talk(1,Interaction::Invite));
    REQUIRE(talk(1,Interaction::Help));
    REQUIRE(talk(1,Interaction::Hello));
    REQUIRE(talk(2,Interaction::Chat));
    REQUIRE(talk(2,Interaction::Hello));
    REQUIRE(s.first==2);
    const auto data=p.encode();
    REQUIRE(p.restore(data));
    REQUIRE(p.encode()==data);
    REQUIRE_FALSE(p.restore("town4 5 50000\n1 12\n1 0 0\n1 2 2 0 0\nend\n"));
    CHECK(p.encode()==data);
    REQUIRE(talk(3,Interaction::Hello));
    CHECK(s.issuer==0);
    CHECK(s.bonds.at(1).helped==1);
    CHECK(s.reputation.at(1)==2);
    CHECK(s.reputation.at(3)==1);
    REQUIRE_FALSE(talk(1,Interaction::Help));
    REQUIRE(talk(1,Interaction::Invite));
    REQUIRE(talk(4,Interaction::Reject));
    CHECK(s.bonds.at(4).trust<0);
    REQUIRE(p.restore("town3 5 50000\n1 12\n1 0 0\nend\n"));
    REQUIRE(s.bonds.empty());
}

TEST_CASE("town: a distant resident lives through 3000 hours without paths or frames", "[town][life]") {
    using namespace npc::town;
    Population near,far;
    near.init(194,1024,10);
    far.init(194,1024,10);
    for (int hour=0;hour<3000;++hour) near.advance(float(hour%24),.9f);
    far.minute=near.minute;
    for (int i=0;i<far.stats.population;++i) {
        far.settle(i,far.minute);
        far.settle(i,far.minute);
        const auto& l=far.history[i].life;
        REQUIRE(l.meals+l.missed==375);
        REQUIRE(l.missed==0);
        REQUIRE(l.groceries>0);
        REQUIRE(l.lastMeal>far.minute-480);
        REQUIRE(far.history[i].cash>=0);
        REQUIRE(l.stress<=10);
    }
    far.lastHour=near.lastHour;
    REQUIRE(near.encode()==far.encode());
    CHECK(near.stats.meals==384000);
    CHECK(near.stats.shifts>0);
    CHECK(near.stats.gatherings>0);
}
TEST_CASE("town: a 100k sweep yields to the frame budget and wakeup bypasses its queue","[town][life]") {
    using namespace npc::town;
    Population p,q;
    p.init(408,100000,15);
    p.budget.tier=2;
    p.advance(6.f,1);
    REQUIRE(p.stats.background==512);
    p.observe(14.f);
    p.settle(49999,p.minute);
    REQUIRE(p.history[49999].life.meals==2);
    REQUIRE(p.history[99999].life.through==-1);
    const auto mid=p.encode();
    q.init(408,100000,15);
    REQUIRE(q.restore(mid));
    REQUIRE(q.encode()==mid);
    for (int i=0;i<196;++i) {
        p.advance(14.f,1);
        CHECK(p.stats.background<=512);
        q.advance(14.f,1);
        CHECK(q.stats.background<=1024);
    }
    while (p.cursor) p.advance(14.f,1);
    REQUIRE(p.encode()==q.encode());
    CHECK(p.history[99999].life.meals==2);
    CHECK(p.stats.meals==200000);
    p.advance(14.03f,1);
    CHECK(p.stats.background==0);
    CHECK(p.stats.meals==200000);
}

TEST_CASE("town: cached tower lighting follows time jumps, travel and occupancy","[town][tower]") {
    using namespace npc::town;
    Windows cached, reference;
    std::array<bool,kFlats> occupied{};
    for (int tick=0;tick<2000;++tick) {
        if (tick%90==0) occupied[tick%kFlats]=true;
        if (tick==850) occupied.fill(false);
        if (tick==910) occupied.fill(true);
        const float h=float((tick*2)%1440)/60.f;
        const auto seed=tick<1200 ? 14u : 22u;
        reference.validUntil=0; // force every apartment through the full scan
        reference.update(h,occupied,seed);
        cached.update(h,occupied,seed);
        REQUIRE(cached.light==reference.light);
        REQUIRE(cached.travel==reference.travel);
        REQUIRE(cached.count==reference.count);
        REQUIRE(cached.mean==reference.mean);
    }
}

TEST_CASE("town: minute updates match catch-up across midnight and all household offsets","[town][life]") {
    using namespace npc::town;
    Population live,away;
    live.init(29,1024,10);
    away.init(29,1024,10);
    live.minute=away.minute=2*1440+13;
    for (int i=0;i<live.stats.population;++i) {
        for (int minute=0;minute<=live.minute;++minute) live.settle(i,minute);
        away.settle(i,away.minute);
    }
    REQUIRE(live.encode()==away.encode());
}

TEST_CASE("town: background activities agree with detailed plans throughout the day","[town][life]") {
    using namespace npc::town;
    Population p;
    p.init(29,1024,10);
    for (int tick=0;tick<144;++tick) {
        const float hour=(tick*10+1)/60.f;
        p.advance(hour,.8f);
        REQUIRE(p.stats.background==1024);
        for (int i=0;i<p.stats.population;++i)
            REQUIRE(p.routine[i]==p.plan(i,p.sampleMinute/60.f,.8f,p.sampleCold/10.f).routine);
    }
}

TEST_CASE("town: commitments, shortages and exhaustion change leisure plans","[town][life]") {
    using namespace npc::town;
    Population p;
    p.init(98,1024,4);
    std::istringstream input("1 31 1 Robin Baker \"street photography\"\n2 30 1 Sam Cook photography\n");
    REQUIRE(p.community.configure(input));
    p.pair_interests();
    p.observe(17.5f);
    CHECK(p.club[0]==1);
    CHECK(p.club[1]==0);
    CHECK(p.day(0,17.5f,1).hobby==Hobby::Photography);
    CHECK(p.day(0,2,1).intent==Intent::Sleep);
    int id=0;
    while (id<1024 && p.employed(id,0)) ++id;
    REQUIRE(id<1024);
    auto& h=p.history[id];
    CHECK(p.day(id,10,1).intent==Intent::Hobby);
    h.life.stress=8;
    CHECK(p.day(id,10,1).intent==Intent::Rest);
    h.life.pantry=0;
    CHECK(p.day(id,10,1).intent==Intent::Shop);
    p.staff[id]=true;
    CHECK(p.day(id,10,1).intent==Intent::Work);
    p.continuity.people[id].care={0,1800,1900,2100};
    CHECK(p.day(id,10,1).intent==Intent::Recover);
}

TEST_CASE("town: an evening visit resolves a quarrel and both calendars survive a save","[town][life]") {
    using namespace npc::town;
    Population p;
    p.init(42,1024,4);
    p.observe(19);
    REQUIRE(p.encounter(3,8,true,1)==Story::Dispute);
    REQUIRE(p.can_visit(3,8,p.minute));
    CHECK(p.visit_score(3,8,50)<p.visit_score(3,7,10));
    CHECK_FALSE(p.can_visit(3,8,23*60+59));
    p.doorstep_visit(3,8,3);
    CHECK_FALSE(p.can_visit(8,3,p.minute+10));
    CHECK_FALSE(p.can_visit(1,8,p.minute+10));
    Population q;
    q.init(42,1024,4);
    REQUIRE(q.restore(p.encode()));
    for (int id:{3,8}) {
        const auto& h=q.history[id];
        CHECK(h.life.lastGathering==19*60);
        CHECK(h.life.companion==(id==3 ? 9 : 4));
        CHECK(h.pending==Story::None);
        CHECK(h.resolved==1);
    }
    q.continuity.people[8].care={0,1240,1600,1800,3};
    CHECK_FALSE(q.can_visit(3,8,1239));
    CHECK(q.can_visit(3,8,1240));
    CHECK_FALSE(q.can_visit(2,8,1240));
}

TEST_CASE("town: the fleet keeps the same shift for driving, work, pay and catch-up","[town][commute]") {
    using namespace npc::town;
    Population a,b;
    for (auto* p:{&a,&b}) {
        p->init(94,1024,5);
        p->commuters=16;
        p->minute=3*1440;
    }
    for (int k=0;k<16;++k) {
        const int id=npc::kMaxAgents+k;
        const int start=shift_start(k);
        CHECK_FALSE(a.on_duty(id,0,(start-1)/60.f));
        CHECK(a.on_duty(id,0,start/60.f));
        CHECK(a.day(id,start/60.f,1).intent==Intent::Work);
        CHECK_FALSE(a.on_duty(id,0,(start+510)/60.f));
        a.settle(id,start-1);
        CHECK(a.history[id].life.shifts==0);
        a.settle(id,start);
        CHECK(a.history[id].life.shifts==1);
        for (int t=start+1;t<=a.minute;++t) a.settle(id,t);
        b.settle(id,b.minute);
        CHECK(b.history[id].life.shifts==3);
    }
    REQUIRE(a.encode()==b.encode());
}

TEST_CASE("town: a shaken driver in rain leaves room and keeps low-speed manoeuvres","[town][drivingai]") {
    npc::town::Population p;
    p.init(4,1024,5);
    p.minute=800;
    const auto clear=npc::driving_conditions(0,npc::darkness(13),p.driver_strain(3));
    p.history[3].life.stress=8;
    const auto stressed=npc::driving_conditions(0,0,p.driver_strain(3));
    const auto rain=npc::driving_conditions(1,npc::darkness(22),p.driver_strain(3));
    CHECK(clear.speed(25)==25);
    CHECK(clear.gap(1.4f)<stressed.gap(1.4f));
    CHECK(rain.speed(25)<stressed.speed(25));
    CHECK(rain.speed(4)==4);
    CHECK(npc::traffic_follow(18,34,17,rain.gap(1.4f),3,2)<
          npc::traffic_follow(18,34,17,clear.gap(1.4f),3,2));
    CHECK(npc::traffic_follow(0,3,0,rain.gap(1.4f),3,2)==0);
}

TEST_CASE("town: staggered arrivals and departures finish all window fades","[town][tower]") {
    using namespace npc::town;
    Windows incremental, full;
    std::array<bool,kFlats> occupied{};
    for (int tick=0;tick<800;++tick) {
        if (tick==1) occupied.fill(true);
        if (tick==70) for (int i=0;i<kFlats;i+=2) occupied[i]=false;
        if (tick==160) occupied.fill(false);
        if (tick>200 && tick<550 && tick%7==0) occupied[tick%kFlats]=true;
        full.validUntil=0;
        full.update(20.f,occupied,77);
        incremental.update(20.f,occupied,77);
        REQUIRE(incremental.light==full.light);
        REQUIRE(incremental.travel==full.travel);
        REQUIRE(incremental.count==full.count);
        REQUIRE(incremental.mean==full.mean);
    }
    REQUIRE(incremental.pendingCount==0);
    REQUIRE(incremental.count==std::count(occupied.begin(),occupied.end(),true));
}
