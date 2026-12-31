// One foot to a tread, a hand on the rail (anim/footholds.h, npc/handholds.h): over the jet's stairs and through a bus's door, both ways.
#include "engine/party_comers.h"
#include "npc/bus_ride.h"
#include "npc/handholds.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

using namespace vibe;
using namespace vibe::npc;
namespace fh = vibe::anim::footholds;

namespace {
constexpr float kDt = 1.f / 60.f;
using Aidf = std::function<bool(glm::vec3, float, Aid&)>;
using Floor = std::function<float(float, float)>;      // the height of what is solid under a place

struct Seen { float sunk = 0, slid = 0, fastest = 0, stretch = 0, hip_rate = 0, hip_jump = 0; int places[2] = {0, 0}; int skipped = 0, wrong = 0; float held[2] = {0, 0}, reach = 0; };

Seen walk(const TimedWay& w, bool back, const Aidf& aid, const Floor& floor, bool print) {
    Seen o;
    const fh::Leg leg;
    anim::Footholds was;
    fh::Foot last[2];
    float hip = 0, hipv = 0;
    bool have = false;
    int stood[2] = {-99, -99};
    for (float t = 0; t < w.total(); t += kDt) {
        const auto s = w.step(back ? w.total() - t : t);
        const float yaw = w.facing(back ? w.total() - t : t) + (back ? 3.14159265f : 0.f);
        Aid a;
        if (!aid(s.pos, yaw, a)) { have = false; continue; }
        const glm::mat3 R(std::cos(yaw), 0, -(-std::sin(yaw)), 0, 1, 0, -std::sin(yaw), 0, std::cos(yaw));      // model to world: right, up, back
        for (int h = 0; h < 2; ++h) {
            if (!a.hand[h].kind) continue;
            o.held[h] += kDt;
            const auto p = handholds::palm(a.hand[h], h, glm::transpose(R) * (a.hand[h].at - s.pos));
            const glm::vec3 wrist = p.grip - p.fingers * .064f - p.palm * .028f;
            const float reach = glm::distance(wrist, glm::vec3(h ? .19f : -.19f, 1.42f, 0));
            if (print) std::printf("hand %d at %.2f %.2f %.2f reach %.3f kind %d\n", h, double(s.pos.x), double(s.pos.y), double(s.pos.z), double(reach), int(a.hand[h].kind));
            o.reach = std::max(o.reach, reach);
        }
        if (!a.feet.n) { have = false; continue; }
        const auto& f = a.feet;
        const float hy = fh::hips(f, f.u, leg);
        if (print) std::printf("hips u %.2f at %.2f y %.3f line %.3f t %.2f\n", double(f.u), double(s.pos.x), double(hy), double(f.between(f.u).y + leg.hip), double(t));
        for (int odd = 0; odd < 2; ++odd) {
            const auto q = fh::foot(f, odd, f.u, odd ? .09f : -.09f, leg);
            if (q.w < .999f) { last[odd] = q; continue; }
            const auto an = fh::ankle(f, q, leg);
            const glm::vec3 ahead(f.way.x, 0, f.way.y);
            const float level = std::min({q.ball.y - floor(q.ball.x, q.ball.z), q.ball.y - floor(q.ball.x + ahead.x * .07f, q.ball.z),
                                          an.y - leg.ankle * std::cos(q.heel) - floor(an.x - ahead.x * .05f, an.z)});
            if (print && q.swing >= 0) std::printf("u %.2f foot %d s %.2f ball %.2f %.2f heel %.2f level %.3f\n", double(f.u), odd, double(q.swing), double(q.ball.x), double(q.ball.y), double(q.heel), double(level));
            o.sunk = std::max(o.sunk, -level);
            const glm::vec3 body = f.between(f.u);
            if (q.swing < 0) {
                const float d = glm::length(glm::vec2(an.x - body.x, an.z - body.z) * glm::abs(f.way));
                o.stretch = std::max(o.stretch, std::sqrt(d * d + (hy - an.y) * (hy - an.y)) / leg.length);
                const int in = fh::stands(odd, f.u), k = in + a.before;
                if (k != stood[odd]) { ++o.places[odd]; if (stood[odd] != -99 && k != stood[odd] + 2) ++o.skipped; stood[odd] = k; }
                if (std::abs(q.ball.y - f.place(in).y) > 1e-4f) ++o.wrong;
            }
            if (have && last[odd].w > .999f) {
                const float v = glm::length(q.ball - last[odd].ball) / kDt;
                (q.swing < 0 && last[odd].swing < 0 ? o.slid : o.fastest) = std::max(q.swing < 0 && last[odd].swing < 0 ? o.slid : o.fastest, v);
            }
            last[odd] = q;
        }
        if (have) {
            const float v = (hy - hip) / kDt;
            o.hip_rate = std::max(o.hip_rate, std::abs(v));
            if (hipv < 90.f) o.hip_jump = std::max(o.hip_jump, std::abs(v - hipv) / kDt);
            hipv = v;
        } else hipv = 99.f;
        hip = hy;
        have = true;
        was = f;
    }
    return o;
}
void tell(const char* what, const Seen& s) {
    std::printf("[holds] %-9s places %d + %d, skipped %d, sunk %.3f m, slid %.3f, fastest %.2f m/s, stretch %.3f, hips %.2f m/s %.1f m/s2, hands %.1f %.1f s, reach %.2f\n", what,
                s.places[0], s.places[1], s.skipped, double(s.sunk), double(s.slid), double(s.fastest), double(s.stretch), double(s.hip_rate), double(s.hip_jump), double(s.held[0]), double(s.held[1]), double(s.reach));
}
}  // namespace

TEST_CASE("on the jet's stairs every tread gets a foot, and a hand is on the rail", "[npc][handholds][airfield]") {
    Regional r;
    r.phase = Regional::Stand; r.p = {0, 0, 0}; r.t = 20;
    const bool print = std::getenv("HOLDS_PRINT") != nullptr;
    const Floor floor = [](float x, float) {
        if (x < .99f) return Regional::deck;
        const int k = int((x - Regional::treadAt) / Regional::going);
        return x < 1.175f ? Regional::deck : k < Regional::treads ? 1.44f - Regional::riser * float(k) : 0.f;
    };
    for (const bool down : {true, false}) {
        const auto trip = r.apron_trip(1);
        const auto s = walk(trip.way, !down, [&](glm::vec3 p, float yaw, Aid& a) { return handholds::jet(p, yaw, 1, a); }, floor, print);
        tell(down ? "jet down" : "jet up", s);
        CHECK(s.places[0] + s.places[1] >= 12);
        CHECK(s.skipped == 0);
        CHECK(s.wrong == 0);
        CHECK(s.sunk < .04f);                            // (the edge of the threshold plate; the treads themselves: 7 mm)
        CHECK(s.slid < .01f);
        CHECK(s.fastest < 4.6f);
        CHECK(s.stretch < 1.025f);
        CHECK(s.hip_rate < .75f);
        CHECK(s.held[1] > 3.5f);
        CHECK(s.reach < .625f);
    }
}

TEST_CASE("through a bus's door: a foot on the step, a foot on the floor, a hand on the rail", "[npc][handholds][busride]") {
    const bool print = std::getenv("HOLDS_PRINT") != nullptr;
    const Floor floor = [](float x, float) { return x < .70f ? busride::kFloor : x < 1.21f ? busride::kStepTop : 0.f; };
    const busride::Kerb kerb;
    for (const bool in : {true, false}) {
        const auto ride = in ? busride::way_in(9, busride::queue(0, kerb), kerb) : busride::way_out(9, kerb);
        const auto& w = ride.trip.way;
        const auto s = walk(w, false, [&](glm::vec3 p, float yaw, Aid& a) { return handholds::bus(p, yaw, 0.f, a); }, floor, print);
        tell(in ? "bus in" : "bus out", s);
        CHECK(s.places[0] + s.places[1] >= 3);
        CHECK(s.skipped == 0);
        CHECK(s.wrong == 0);
        CHECK(s.sunk < .02f);
        CHECK(s.slid < .01f);
        CHECK(s.fastest < 4.5f);
        CHECK(s.stretch < 1.03f);
        CHECK(s.hip_rate < 1.1f);
        CHECK(s.held[0] > .8f);
        CHECK(s.held[1] > .5f);
        CHECK(s.reach < .625f);
    }
}

TEST_CASE("on the club's stair every tread gets a foot, and the hand beside the rail is on it", "[npc][handholds][party]") {
    const handholds::Flight f = party::club_stair();
    const bool print = std::getenv("HOLDS_PRINT") != nullptr;
    const Floor floor = [&](float, float z) {
        const float a = f.top.z - z;
        if (a <= 0.f) return f.top.y;
        for (int k = 1; k <= f.treads; ++k) if (a < f.before(k)) return f.top.y - f.riser * float(k);
        return f.top.y - f.riser * float(f.treads + 1);
    };
    std::ifstream file("levels/city/places/afterglow/afterglow.rig"); std::stringstream text; text << file.rdbuf();
    const auto comers = party::Comers::make(party::parse(text.str()));
    REQUIRE(comers.body.size() > 1);
    for (const auto& b : comers.body) {
        if (b.party != 0) continue;
        for (const int way : {0, 2}) {
            const auto s = walk(b.way[way], false, [&](glm::vec3 p, float yaw, Aid& a) { return handholds::flight(f, p, yaw, a); }, floor, print);
            tell(way ? (b.slot ? "club up 2" : "club up") : b.slot ? "club dn 2" : "club down", s);
            CHECK(s.places[0] + s.places[1] >= 37);
            CHECK(s.skipped == 0);
            CHECK(s.wrong == 0);
            CHECK(s.sunk < .04f);
            CHECK(s.slid < .02f);
            CHECK(s.fastest < 4.6f);
            CHECK(s.stretch < 1.03f);
            CHECK(s.hip_rate < .75f);
            CHECK((b.slot == (way ? 0 : 1) ? s.held[0] + s.held[1] == 0.f : s.held[1] > 15.f));      // (down the first one has the rail, up the other one)
            CHECK(s.reach < .66f);
        }
    }
}
