// WHO PARKS WHERE (npc/bay_pick.h, npc/bay_turn.h; commute.cpp pick_bay): busiest near the door, nowhere empty, never everybody
// in the same place; and cars that stand side by side get in and out.
#include <catch2/catch_test_macros.hpp>

#include "engine/commute_lanes.h"
#include "npc/bay_pick.h"
#include "npc/npc.h"
#include "npc/vehicle_space.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;

TEST_CASE("parking: most stand near the door, some far off, and another day it is another picture", "[baypick][commute]") {
    using namespace vibe::npc::bay_pick;
    constexpr int kBays = 440, kCars = 150;
    auto day = [&](uint32_t seed) {
        std::vector<int> who(kBays, -1);
        uint32_t r = seed;
        auto chance = [&](int n) { r = r * 1664525u + 1013904223u; return int((r >> 8) % uint32_t(n)); };
        for (int c = 0; c < kCars; ++c) {
            std::vector<Spot> free;
            for (int b = 0; b < kBays; ++b) if (who[size_t(b)] < 0) free.push_back({ b, 90.0f + 0.3f * float(b), int(b > 0 && who[size_t(b) - 1] >= 0) + int(b + 1 < kBays && who[size_t(b) + 1] >= 0), 0 });
            const int b = pick(free, taste(uint32_t(c)), chance);
            REQUIRE(b >= 0);
            REQUIRE(who[size_t(b)] < 0);
            who[size_t(b)] = c;
        }
        return who;
    };
    const std::vector<int> a = day(1), b = day(2);
    int q[4]{}, pairs = 0, same = 0;
    for (int i = 0; i < kBays; ++i) {
        if (a[size_t(i)] >= 0) { ++q[i * 4 / kBays]; if (i > 0 && a[size_t(i) - 1] >= 0) ++pairs; same += a[size_t(i)] == b[size_t(i)]; }
    }
    std::printf("[baypick] 150 cars in 440 bays, by quarter from the door: %d %d %d %d; %d side by side, %d in the same bay the next day\n", q[0], q[1], q[2], q[3], pairs, same);
    CHECK(q[0] > q[1]); CHECK(q[1] > q[2]); CHECK(q[2] >= q[3]);
    CHECK(q[0] < 100);                 // (not all of them by the door)
    CHECK(q[3] >= 4);                  // (nor nobody at the far end)
    CHECK(pairs > 20);
    CHECK(same < 15);
    CHECK(pick({}, taste(1), [](int) { return 0; }) == -1);
}

namespace {
std::vector<glm::vec3> keyed(std::initializer_list<std::pair<glm::vec2, glm::vec2>> k) {
    std::vector<std::pair<glm::vec2, glm::vec2>> v(k);
    std::vector<glm::vec3> out;
    for (size_t i = 0; i + 1 < v.size(); ++i) {
        const glm::vec2 p0 = v[i].first, p1 = v[i + 1].first;
        const float L = glm::distance(p0, p1);
        const glm::vec2 m0 = v[i].second * L, m1 = v[i + 1].second * L;
        const int n = std::max(2, int(L / 2.0f));
        for (int j = i == 0 ? 0 : 1; j <= n; ++j) {
            const float t = float(j) / float(n), t2 = t * t, t3 = t2 * t;
            const glm::vec2 p = (2 * t3 - 3 * t2 + 1) * p0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * p1 + (t3 - t2) * m1;
            out.push_back(glm::vec3(p.x, 0.0f, p.y));
        }
    }
    return out;
}
}  // namespace

// A car park of 2.5 m bays either side of one aisle, more than half full, a player beside it (the cars are steered as cars there,
// not carried along their line): they park side by side, nobody touches anybody and nobody is left standing half way in.
// `players`: so many players' cars stand in bays too, and every two minutes one of them is put into another.
static void half_an_hour(uint32_t seed, int players = 0) {
    npc::VehicleSpace space;
    npc::World w;
    w.set_space(&space);
    REQUIRE(w.load_site_text("node a 0 0 0\nnode b 4 0 0\nlink a b\nseat bench 0 0.5 1 0\nspot browse 4 0 1 0\n", glm::vec3(0.0f)));
    npc::Road road; road.length = 2000.0f;
    road.at = [](float s, glm::vec3& p, glm::vec2& d) { const float R = 2000.0f / 6.2831853f, a = s / R; p = glm::vec3(40.0f + R - R * std::cos(a), 0.0f, R * std::sin(a)); d = glm::vec2(std::sin(a), std::cos(a)); return true; };
    w.set_road(road);
    const float X = -1500.0f;
    auto P = [&](float x, float z) { return glm::vec2(X + x, z); };
    const glm::vec2 E(1, 0), W(-1, 0), S(0, 1), N(0, -1);
    npc::CommuteSetup St;
    auto add = [&](const char* nm, std::vector<glm::vec3> p, float v, bool minor, bool attach) {
        npc::CommuteLane L; L.name = nm; L.pts = std::move(p); L.v_max = v; L.minor = minor; L.attach = attach; St.lanes.push_back(L); return int(St.lanes.size()) - 1;
    };
    std::vector<glm::vec3> pe, pw;
    for (float x = -500.0f; x <= 500.0f; x += 2.0f) { pe.push_back(glm::vec3(X + x, 0.0f, 1.9f)); pw.push_back(glm::vec3(X - x, 0.0f, -1.9f)); }
    add("pub-e", pe, 14.0f, false, false); add("pub-w", pw, 14.0f, false, false);
    const int f_out = add("far-out", keyed({ { P(-400, 14), E }, { P(-360, 1.9f), E } }), 12.0f, false, true);
    const int f_in = add("far-in", keyed({ { P(-360, -1.9f), W }, { P(-400, -14), W } }), 12.0f, false, true);
    St.homes.push_back({ "far", f_out, f_in, 1.0f });
    const int aisle = add("aisle", keyed({ { P(300, 1.9f), E }, { P(314, 16), S }, { P(314, 40), S }, { P(300, 54), W }, { P(220, 54), W }, { P(206, 40), N }, { P(206, 10), N }, { P(194, -1.9f), W } }), 4.0f, true, true);
    for (float x = 232.5f; x <= 291.0f; x += 2.5f) for (float side : { -1.0f, 1.0f })
        St.bays.push_back({ glm::vec3(X + x, 0.0f, 54.0f + 5.25f * side), side < 0.0f ? 0.0f : 3.14159265f, aisle });
    for (int k = 0; k < 5; ++k) St.walk.push_back(glm::vec3(X + 226.0f, 0.0f, 62.0f + 3.0f * float(k)));
    REQUIRE(w.set_commute(St, 60));
    w.populate(seed);
    w.set_eyes({ glm::vec3(X + 262.0f, 0.0f, 70.0f) });
    std::map<int, float> still;
    std::map<int, glm::vec3> last;
    float worst = 0.0f; int worst_id = -1; glm::vec3 worst_at(0.0f);
    int touching = 0, most_pairs = 0, most = 0;
    std::set<int> used;
    std::string stuck;
    int swaps = 0;
    std::vector<const npc::VBox*> near;
    const auto put_player = [&](int who, uint32_t from) {      // (into the first bay from `from` on with nothing in it and nobody turning there)
        for (uint32_t n = 0; n < St.bays.size(); ++n) {
            const npc::CommuteSetup::Bay& B = St.bays[(from + n) % St.bays.size()];
            const npc::VBox b = npc::vs_box(npc::vs_key(npc::VSys::Player, uint32_t(who)), B.p, B.yaw, 2.35f, 0.95f, 0.0f, npc::kVsPhysical | npc::kVsParked);
            near.clear(); space.around(b.c, 9.0f, near);
            if (space.free(b, 0.3f) && std::none_of(near.begin(), near.end(), [](const npc::VBox* o) { return !(o->flags & (npc::kVsParked | npc::kVsPhysical | npc::kVsPerson)); })) { space.put(b); return; }
        }
    };
    for (int p = 0; p < players; ++p) put_player(p, uint32_t(p) * 7u + 3u);
    for (int i = 0; float(i) * npc::kStep < 1800.0f; ++i) {      // (half an hour)
        w.update(npc::kStep);
        if (players && i && i % int(120.0f / npc::kStep) == 0) { put_player(swaps % players, uint32_t(swaps) * 11u + 5u); ++swaps; }
        if (i % 20) continue;
        const float dt = 20.0f * npc::kStep;
        touching += space.overlaps(nullptr, 0.05f);      // (somebody on foot may brush a bumper: 4 cm)
        std::istringstream is(w.commute_log());
        for (std::string l; std::getline(is, l);) if (l.find("stuck") != std::string::npos || l.find("no curve") != std::string::npos) stuck += l + "\n";
        std::vector<int> row[2];
        for (const npc::View& v : w.state()) {
            if (v.kind != npc::Kind::Car || v.id < npc::kMaxAgents || v.hidden || std::abs(v.pos.z - 54.0f) > 9.0f) continue;
            const float off = std::abs(v.pos.z - 54.0f);
            const int slot = int(std::lround((v.pos.x - X - 232.5f) / 2.5f));
            if (std::abs(off - 5.25f) < 0.4f) { row[v.pos.z > 54.0f].push_back(slot); used.insert(slot * 2 + (v.pos.z > 54.0f)); still[v.id] = 0.0f; last[v.id] = v.pos; continue; }
            if (last.count(v.id) && glm::distance(last[v.id], v.pos) < 0.05f) still[v.id] += dt; else still[v.id] = 0.0f;
            last[v.id] = v.pos;
            if (still[v.id] > worst) { worst = still[v.id]; worst_id = v.id; worst_at = v.pos; }
        }
        int pairs = 0;
        for (auto& r : row) { std::sort(r.begin(), r.end()); for (size_t k = 1; k < r.size(); ++k) pairs += r[k] == r[k - 1] + 1; }
        most_pairs = std::max(most_pairs, pairs); most = std::max(most, int(row[0].size() + row[1].size()));
    }
    const int trips = w.commute_count().trips;
    std::printf("[baypick] 48 bays, 60 drivers, half an hour: %d trips, at most %d parked and %d pairs side by side, %zu bays used, longest stand in the aisle %.1f s (car %d at %.1f, %.1f)\n",
                trips, most, most_pairs, used.size(), double(worst), worst_id, double(worst_at.x - X), double(worst_at.z));
    INFO(stuck);
    CHECK(touching == 0);
    CHECK(worst < (players ? 60.0f : 45.0f));      // (with players: one backs off before a bay taken under his nose)
    CHECK(most_pairs >= (players ? 6 : 10));
    CHECK(used.size() > 30);
    CHECK(trips > 40);
}
TEST_CASE("parking: cars stand side by side and get past each other (first half hour)", "[baypick][commute]") { half_an_hour(5); }
TEST_CASE("parking: cars stand side by side and get past each other (second half hour)", "[baypick][commute]") { half_an_hour(6); }
TEST_CASE("parking: cars stand side by side and get past each other (third half hour)", "[baypick][commute]") { half_an_hour(7); }
TEST_CASE("parking: nobody drives to a bay a player's car stands in, or waits before it for good", "[baypick][commute]") { half_an_hour(5, 8); }
