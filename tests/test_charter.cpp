// The charter between home's airfield and Neo City's (src/npc/charter.h): the aircraft as a body in the air and on its wheels
// (jet_body.h), who flies it (jet_pilot.h), its ways over the ground (ground_way.h), the three of them together, and what
// is heard of them (engine/regional_sound.h).
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "engine/npc_feet.h"
#include "engine/regional_sound.h"
#include "npc/airfield_service.h"
#include "npc/charter.h"
#include "npc/npc.h"

using namespace vibe;
using npc::CharterJet;
using npc::CharterLine;
using npc::CharterMap;
using npc::JetBody;
using npc::JetGround;
using R = npc::Regional;

namespace {
constexpr float kFrame = 1.f / 60;
const JetBody::Ground flat = [](float, float) { return JetGround{0.f, {0, 1, 0}}; };
}  // namespace

TEST_CASE("a GH-08 stands still and level on its three legs, and comes to rest after a drop", "[charter][flight]") {
    JetBody b;
    b.place({0, 0, 0}, .7f, flat(0, 0));
    b.want.brake = 1;
    for (int i = 0; i < 240 * 12; ++i) b.step(flat, glm::vec3(0));      // (its engines come up to idle against the brakes)
    const auto at = b.cg;
    for (int i = 0; i < 240 * 10; ++i) b.step(flat, glm::vec3(0));
    CHECK(glm::length(glm::vec3(b.cg - at)) < .02f);
    CHECK(std::abs(b.pitch()) < glm::radians(.4f));
    CHECK(std::abs(b.roll()) < glm::radians(.1f));
    CHECK(std::abs(b.leg[0].load + b.leg[1].load + b.leg[2].load - JetBody::kMass * 9.81f) < .02f * JetBody::kMass * 9.81f);
    CHECK(b.leg[1].load > 3 * b.leg[0].load);      // (the main legs carry it)
    b.cg.y += .35;                                  // let go 35 cm up: it does not hop away
    float again = 0, deepest = 0;
    int   down = -1;
    for (int i = 0; i < 240 * 8; ++i) {
        b.step(flat, glm::vec3(0));
        deepest = std::max({deepest, b.leg[1].squat, b.leg[2].squat});
        if (down < 0 && b.leg[1].down) down = i;
        if (down >= 0 && i > down + 60 && b.flying()) again += JetBody::kStep;
    }
    CHECK(deepest > JetBody::kHang[1] + .05f);
    CHECK(again == 0);
    CHECK(glm::length(b.vel) < .01f);
}

TEST_CASE("three charter jets fly to and fro in every wind: gentle on the runway, never near each other, never in a jump", "[charter][flight]") {
    struct Seen { int landings = 0, offs = 0; float sink = 0, side = 0, first = 1e9f, last = 0, bank = 0, near_ = 1e9f, jump = 0, under = 1e9f, nose = -1e9f, off_most = 0; bool home = false, neo = false; };
    for (const glm::vec3 wind : {glm::vec3(0), glm::vec3(7, 0, 5), glm::vec3(-4, 0, -9)}) {
        CAPTURE(wind.x, wind.z);
        CharterLine L;
        L.wind = wind;
        Seen s;
        glm::vec3 was[CharterLine::kJets];
        R::Phase phase[CharterLine::kJets];
        bool air[CharterLine::kJets]{};
        for (int k = 0; k < CharterLine::kJets; ++k) { was[k] = L.jet[k].p; phase[k] = L.jet[k].phase; air[k] = L.jet[k].state == CharterJet::Flying; }
        for (int i = 0; i < 2600 * 60; ++i) {
            L.step(kFrame);
            for (int k = 0; k < CharterLine::kJets; ++k) {
                const auto& j = L.jet[k];
                const auto& b = j.body;
                if (j.phase != R::Stand) s.jump = std::max(s.jump, glm::distance(j.p, was[k]) - glm::length(j.velocity) * kFrame);
                was[k] = j.p;
                for (int o = 0; o < k; ++o) s.near_ = std::min(s.near_, glm::distance(L.jet[o].p, j.p));
                if (j.state == CharterJet::Flying) {
                    s.bank = std::max(s.bank, std::abs(j.roll));
                    if (!b.flying()) s.bank = std::max(s.bank, 4.f * std::abs(j.roll));      // (on its wheels: a quarter of that)
                    s.under = std::min(s.under, j.p.y - CharterMap::ground(j.p.x, j.p.z).y);
                }
                if (phase[k] != j.phase) {
                    const auto& F = CharterMap::the().field[j.phase == R::Climb ? j.from : j.to].runway;
                    if (j.phase == R::Climb && phase[k] == R::Depart) { ++s.offs; s.off_most = std::max(s.off_most, float(F.of(b.cg).x)); }
                    if (j.phase == R::Roll && phase[k] == R::Approach) {
                        const auto at = F.of(b.cg);
                        ++s.landings; (j.to == R::Home ? s.home : s.neo) = true;
                        s.sink = std::max(s.sink, j.pilot.touch_sink);
                        s.side = std::max(s.side, std::abs(float(at.y)));
                        s.first = std::min(s.first, float(at.x)); s.last = std::max(s.last, float(at.x));
                        s.nose = std::max(s.nose, b.leg[0].down ? 1.f : -1.f);      // (the main wheels first)
                    }
                    phase[k] = j.phase;
                }
            }
        }
        CAPTURE(s.landings, s.offs, s.sink, s.side, s.first, s.last, s.bank, s.near_, s.jump, s.under, s.off_most);
        CHECK(s.landings >= 5);
        CHECK(s.offs >= 5);
        CHECK(s.home);
        CHECK(s.neo);
        CHECK(s.sink < 1.1f);
        CHECK(s.side < 4.f);
        CHECK(s.first > 150);
        CHECK(s.last < 650);
        CHECK(s.off_most < 1050);
        CHECK(s.nose < 0);
        CHECK(s.bank < glm::radians(36.f));
        CHECK(s.near_ > 28.f);
        CHECK(s.jump < .06f);
        CHECK(s.under > -.35f);
    }
}

TEST_CASE("a landing is broken off when the runway is taken, and made on the next round", "[charter][flight]") {
    CharterLine L;
    for (auto& j : L.jet) if (j.field == R::Home) j.park(R::Neo, 0);
    auto& j = L.jet[2];
    j.to = R::Home; j.gate = 0;
    j.fly(CharterMap::the().field[R::Home].arrive.length() - 4300);
    bool gone = false, landed = false;
    float lowest = 1e9f;
    int again = 0;
    for (int i = 0; i < 700 * 60 && !landed; ++i) {
        L.home.runway = gone || j.above > 90 || j.phase != R::Approach;      // (somebody runs on to it when it is 90 m up)
        L.step(kFrame);
        gone |= j.phase == R::Missed;
        if (j.phase == R::Missed) { if (!again) CHECK(L.jet[2].body.gear > .9f); lowest = std::min(lowest, j.above); ++again; }
        landed = j.phase == R::Roll;
    }
    REQUIRE(gone);
    CHECK(lowest > 25);
    REQUIRE(landed);
    CHECK(j.pilot.touch_sink < 1.5f);
    for (int i = 0; i < 260 * 60 && j.state != CharterJet::Parked; ++i) L.step(kFrame);
    CHECK(j.state == CharterJet::Parked);
    CHECK(j.field == R::Home);
    CHECK(glm::distance(j.p, R::stand(R::Home, 0)) < .001f);
}

TEST_CASE("the charter's clock runs as fast as everybody's, whoever moves it on and in whatever order", "[charter][airfield]") {
    constexpr float dt = 1.f / 60.f;
    for (int order = 0; order < 4; ++order) {      // the town first, the frame first, no town at all, a town that comes and goes
        npc::CharterTurn turn;
        float t = 0;
        for (uint64_t frame = 1; frame <= 3600; ++frame) {
            const bool town = order < 2 || (order == 3 && frame / 600 % 2);
            if (town && order == 0) t += turn.share(frame, true, dt);
            t += turn.share(frame, false, dt);
            if (town && order != 0) t += turn.share(frame, true, dt);
        }
        CAPTURE(order, t);
        CHECK(std::abs(t - 60.f) < .15f);
    }
}

TEST_CASE("a walk by the clock is as even after a kilometre as at its beginning, and far from home", "[charter][airfield]") {
    // (the rounding of the seconds past 1024 s, times the way walked, shook the walker by 10 cm every other frame)
    for (const glm::vec3 o : { glm::vec3(0.f), glm::vec3(-23900.f, 59.f, 400.f) }) {
        npc::TimedWay w; w.begin(o); w.to(o + glm::vec3(1500.f, 0, 40.f), 1.2f); w.to(o + glm::vec3(1500.f, 0, 90.f), 1.2f);
        float most = 0.f, least = 9.f;
        for (float t = 1000.f; t < 1200.f; t += 1.f / 60.f) { const float v = glm::distance(w.step(t + 1.f / 60.f).pos, w.step(t).pos) * 60.f; most = std::max(most, v); least = std::min(least, v); }
        INFO(o.x); CHECK(most < 1.2f + (o.x < 0 ? .35f : .05f)); CHECK(least > 1.2f - (o.x < 0 ? .35f : .05f));      // (24 km out a place itself is known to 2 mm: 0.12 m/s a frame)
        CHECK(glm::distance(w.step(0.f).pos, o) < .003f); CHECK(glm::distance(w.step(w.total()).pos, o + glm::vec3(1500.f, 0, 90.f)) < .003f);
    }
}

TEST_CASE("who flies with the charter leans as the cabin leans, and jumps out with its speed", "[charter][airfield]") {
    CharterLine L;
    auto& r = L.jet[0];
    REQUIRE(r.phase == R::Stand);
    r.t = r.visit - 2;
    REQUIRE_FALSE(r.board(r.p + glm::vec3(1.7f, 1.8f, -5)));
    REQUIRE_FALSE(r.board(r.p + glm::vec3(0)));
    REQUIRE(r.board(r.p + glm::vec3(0, r.deck + .9f, 0)));
    L.choose({0, 0, 0});
    CHECK(L.aboard() == 0);
    r.walk(1, 0, 0, 10);
    CHECK(r.aisle == -5);
    float most = 0;
    for (int i = 0; i < 400 * 60 && !(r.can_jump() && r.above > 120); ++i) {
        L.step(kFrame);
        most = std::max(most, std::abs(glm::distance(r.passenger_centre(), r.world({0, r.deck + .9f, r.aisle}))));
    }
    CHECK(most < .001f);
    REQUIRE(r.can_jump());
    CHECK(r.pitch > glm::radians(4.f));
    CHECK(r.passenger_centre().y > r.p.y + r.deck + .9f + 5 * std::sin(r.pitch) - .3f);      // (the front of the cabin is higher)
    glm::vec3 centre, velocity;
    r.jump(centre, velocity);
    CHECK_FALSE(r.passenger);
    CHECK(velocity.x < -55);
    CHECK(velocity.z < -5);
}

TEST_CASE("Neo City's passengers walk from the hall to the stairs and back without a jump in height, place or heading", "[charter][airfield]") {
    constexpr float dt = kFrame;
    for (int gate = 0; gate < R::gates; ++gate) for (int visit = 0; visit < 2; ++visit) {
        R f;
        f.field = R::Neo; f.gate = gate; f.arrivals = unsigned(visit);
        f.start(R::Missed);
        f.start(R::Stand);
        std::vector<R::Rider> last(R::passengers);
        std::vector<int> walked(R::passengers);
        for (int k = 0; k * dt < R::visit - 1.1f; ++k) {
            f.t = 1.1f + k * dt;
            for (int i = 0; i < R::passengers; ++i) {
                const auto r = f.rider(i);
                CAPTURE(gate, visit, i, f.t, r.pos.x - R::neo.x, r.pos.y - R::neo.y, r.pos.z - R::neo.z);
                REQUIRE(r.visible);
                if (k) {
                    const auto& b = last[size_t(i)];
                    REQUIRE(glm::distance(r.pos, b.pos) < .035f);
                    REQUIRE(std::abs(r.pos.y - b.pos.y) < .02f);
                    REQUIRE(std::abs(std::remainder(r.yaw - b.yaw, 2 * R::pi)) < .15f);
                }
                if (r.speed > .05f) ++walked[size_t(i)];
                last[size_t(i)] = r;
            }
        }
        for (int i = 0; i < R::passengers; ++i) { CAPTURE(gate, i); CHECK(walked[size_t(i)] > 20 * 60); }
        f.t = R::visit - 2;
        for (int i = 0; i < R::passengers; ++i) { CHECK(f.rider(i).seat_lift > 0); CHECK(f.rider(i).progress >= 1); }
    }
}

TEST_CASE("the charter's sound follows its fans: spooled up one after the other, full at take-off, reversed on the runway, out at the stand", "[charter][sound]") {
    CharterLine L;
    auto& f = L.jet[0];
    RegionalPower power;
    for (int i = 0; i < 5 * 60; ++i) { L.step(kFrame); power.step(f, kFrame); }
    CHECK(power.apu > .99f);
    CHECK(power.engine[0].n1 < .05f);
    CHECK(std::abs(glm::distance(power.engine[0].at, power.engine[1].at) - 3.3f) < .001f);
    f.t = R::visit;
    float apart = 0, full = 0, reversed = 0, rolling = 0;
    bool  stopped = false;
    for (int i = 0; i < 1100 * 60 && !stopped; ++i) {
        L.step(kFrame);
        power.step(f, kFrame);
        if (f.phase == R::Push) apart = std::max(apart, power.engine[1].n1 - power.engine[0].n1);
        if (f.phase == R::Depart) full = std::max(full, power.engine[0].n1);
        if (f.phase == R::Roll && f.journey) { reversed = std::max(reversed, power.reverse); if (power.reverse > .9f) rolling = std::max(rolling, power.engine[1].n1); }
        stopped = f.phase == R::Stand && f.field == R::Neo && f.t > 30;
    }
    CHECK(apart > .06f);
    CHECK(full > .95f);
    CHECK(reversed > .95f);
    CHECK(rolling > .5f);
    REQUIRE(stopped);
    CHECK(power.engine[0].n1 < .01f);
    CHECK(power.apu > .99f);
}
TEST_CASE("Neo City's airfield lies where the charter's ways lead: paving under every wheel, nothing in a wing's way, a board at every gate", "[charter][airfield]") {
    struct Box { float x0, y0, z0, x1, y1, z1; };
    std::vector<Box> pads, solids;
    int lamps = 0, angle = 0;
    std::ifstream f(std::string(VIBE_SOURCE_DIR) + "/assets/sectors/neo-airfield/ground.col");
    REQUIRE(f.good());
    for (std::string line; std::getline(f, line);) {
        Box b{};
        if (std::sscanf(line.c_str(), "pad %f %f %f %f", &b.x0, &b.z0, &b.x1, &b.z1) == 4) pads.push_back(b);
        else if (std::sscanf(line.c_str(), "box %f %f %f %f %f %f", &b.x0, &b.y0, &b.z0, &b.x1, &b.y1, &b.z1) == 6) solids.push_back(b);
        else if (line.rfind("rwy_light ", 0) == 0) ++lamps;
        else if (line.rfind("papi ", 0) == 0) ++angle;
    }
    CHECK(pads.size() > 20); CHECK(solids.size() > 100); CHECK(lamps > 400); CHECK(angle == 4);
    const auto paved = [&](glm::dvec2 p) { return std::any_of(pads.begin(), pads.end(), [&](const Box& b) { return p.x > b.x0 && p.x < b.x1 && p.y > b.z0 && p.y < b.z1; }); };
    const auto& neo = CharterMap::the().field[R::Neo];
    const glm::dvec2 middle(R::neo.x, R::neo.z);
    for (const auto* ways : { &neo.in, &neo.out }) for (const auto& w : *ways) for (float s = 0; s < w.length(); s += 1.f) {
        const auto a = w.point(s);
        const glm::dvec2 mains = a.mains - middle, right(std::cos(double(a.yaw)), std::sin(double(a.yaw))), nose = w.nose(s) - middle;
        CAPTURE(s, mains.x, mains.y);
        for (const double side : { -1., 1. }) REQUIRE(paved(mains + right * (side * double(JetBody::kMainX))));
        REQUIRE(paved(nose));
        for (const Box& b : solids) {                        // (its wings are 1.6 m over the ground, its legs and stairs below them)
            const glm::dvec2 near_by(std::clamp(mains.x, double(b.x0), double(b.x1)), std::clamp(mains.y, double(b.z0), double(b.z1)));
            const double d = glm::distance(near_by, mains);
            CAPTURE(b.x0, b.z0, b.x1, b.z1, b.y1);
            if (b.y1 > 1.4f) REQUIRE(d > 9.0); else if (b.y1 > .12f) REQUIRE(d > 2.3);
        }
    }
    std::ifstream h(std::string(VIBE_SOURCE_DIR) + "/assets/kits/neo/airhall.col");
    REQUIRE(h.good());
    int gates = 0;
    for (std::string line; std::getline(h, line);) if (int g = 0; std::sscanf(line.c_str(), "mark board %*f %*f %*f %*f gate%d", &g) == 1) gates |= 1 << g;
    CHECK(gates == 0b1110);
}

TEST_CASE("Neo City's own people have the charter's passengers among them: in the cabin on the way in, on foot to the hall", "[charter][airfield]") {
    npc::World world;
    // (its quarter's file is made round x 270 of the airfield's frame, all in home's: tools/planet/neo_plan.py)
    REQUIRE(world.add_site(std::string(VIBE_SOURCE_DIR) + "/assets/sectors/neo-airport/neo-airport.nav", npc::Regional::neo + glm::vec3(270, 0, 0)));
    world.set_hikers(false);
    world.populate(9, 0);
    npc::Regional f;
    f.field = npc::Regional::Neo;
    const auto seen_at = [&](int id) {
        const auto r = f.rider(id);
        for (const auto& a : world.state())
            if (!a.hidden && a.kind == npc::Kind::Person && glm::distance(a.pos, r.progress < 1 ? r.feet : r.pos + glm::vec3(0, r.seat_lift, 0)) < 0.05f) return true;
        return false;
    };
    // Rolling out, somebody aboard: the four of this flight are in their seats, the four of the next in the hall.
    f.start(npc::Regional::Roll);
    f.p = npc::Regional::neo + glm::vec3(0, 0, 300); f.v = 40; f.passenger = true;
    world.set_eyes({ f.p });
    world.set_regional(f);
    world.update(npc::kStep);
    for (int id = 0; id < npc::Regional::passengers; ++id) { CAPTURE(id); CHECK(seen_at(id)); }
    // At the stand, the whole visit: each is where the timetable has him, and no bus is there.
    f.start(npc::Regional::Stand);
    int walked = 0;
    for (; f.t < 203.0f; f.t += 0.5f) {
        world.set_eyes({ f.p });
        world.set_regional(f);
        world.update(npc::kStep);
        for (int id = 0; id < npc::Regional::passengers; ++id) { CAPTURE(id, f.t); CHECK(seen_at(id)); walked += f.rider(id).speed > 0.05f; }
        for (const auto& a : world.state()) CHECK((a.hidden || a.kind != npc::Kind::Car));
    }
    CHECK(walked > 200);
    // Whoever sat in the cabin before Neo City's people took over is the same person after it, whatever number he has there.
    npc::World home;
    REQUIRE(home.add_site(std::string(VIBE_SOURCE_DIR) + "/levels/city/places/airfield/airfield.nav", glm::vec3(1300, 66, -500)));
    home.set_hikers(false);
    home.populate(9, 0);
    f.start(npc::Regional::Roll); f.passenger = true; f.v = 40;
    std::vector<uint32_t> who[2];
    for (npc::World* w : { &home, &world }) {
        w->set_eyes({ f.p });
        w->set_regional(f);
        w->update(npc::kStep);
        std::vector<npc::View> shown;
        w->views(shown);
        w->ride_along(f, shown);
        for (int id = 0; id < npc::Regional::passengers; ++id) {
            const auto r = f.rider(id);
            for (const auto& a : shown)
                if (!a.hidden && a.cast && glm::distance(a.pos, r.pos + glm::vec3(0, r.seat_lift, 0)) < 0.05f) who[w == &world].push_back(a.cast);
        }
    }
    CHECK(who[0].size() == size_t(npc::Regional::passengers));
    CHECK(who[0] == who[1]);
    f.start(npc::Regional::Stand);
    // In another chart its coordinates mean something else: nobody of them is drawn.
    world.set_regional(f, false);
    world.update(npc::kStep);
    for (int id = 0; id < npc::Regional::passengers; ++id) { CAPTURE(id); CHECK_FALSE(seen_at(id)); }
}
