// THE PLACES' TRAFFIC FILES (engine/place_traffic.h): what a file may say, and every shipped one held to its place - its ways keep a
// car's body clear of the place's colliders and of the parked cars, its bays have an aisle, its walks lead through nothing solid.
#include "engine/commute_lanes.h"
#include "engine/package_levels.h"
#include "engine/place_package.h"
#include "engine/place_traffic.h"
#include "engine/resource.h"
#include "npc/vehicle_space.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <set>
#include <sstream>

using namespace vibe;
namespace pt = vibe::place_traffic;

namespace {
const char* kGood = R"(vibe-traffic 1
name a small bar     # the log's
for company jazz
open 17 26
stay 100 200
staff 3 worker later 7 nights
road bar/access 1.75 speed 8
from course
way round 4 : in 0 -10 r6 30 -10 30 10 0 10 out
walk : 5 0 y0.2 5 20
take 0 -8 30 8
clear 1 2 3 4
others 2 5
)";
std::string with(const std::string& from, const std::string& to) { std::string s = kGood; s.replace(s.find(from), from.size(), to); return s; }
}  // namespace

TEST_CASE("place traffic: a file is read as it says, and a wrong one says what is wrong", "[placetraffic]") {
    pt::Traffic T; std::string why;
    REQUIRE(pt::parse(kGood, T, &why));
    CHECK(T.site.name == "a small bar");
    CHECK(T.site.staff == 3); CHECK(T.site.nights); CHECK(T.site.later == 7.0f); CHECK(T.site.dress == 4);
    CHECK(T.site.what == (npc::outings::kCompany | npc::outings::hobby_bit(npc::town::Hobby::Jazz)));
    CHECK(T.site.open(18.0f)); CHECK(T.site.open(1.0f)); CHECK_FALSE(T.site.open(3.0f)); CHECK_FALSE(T.site.open(12.0f));
    REQUIRE(T.ways.size() == 1);
    CHECK(T.ways[0].in); CHECK(T.ways[0].out); CHECK(T.ways[0].pts.size() == 4); CHECK(T.ways[0].pts[1].z == 6.0f);
    REQUIRE(T.walks.size() == 1); CHECK(T.walks[0][1].y == 0.2f);
    CHECK(T.cleared({ 2.0f, 3.0f })); CHECK_FALSE(T.cleared({ 5.0f, 3.0f }));
    CHECK(T.others(2)); CHECK(T.others(7)); CHECK_FALSE(T.others(3));
    for (const std::string& bad : { with("company", "nonsense"), with("open 17 26", "open 26 17"), with("in 0 -10", "0 -10"), with(" out\n", "\n"), with("take 0 -8 30 8", ""), with("walk :", "walk"),
                                    with("vibe-traffic 1", "vibe-traffic 9"), with("road bar/access 1.75 speed 8", ""), with("way round 4 :", "way round 4 back nothing :"), std::string() }) {
        INFO(bad);
        why.clear();
        CHECK_FALSE(pt::parse(bad, T, &why));
        CHECK_FALSE(why.empty());
    }
}

TEST_CASE("place traffic: every shipped place - its ways, bays and walks fit it", "[placetraffic]") {
    int places = 0;
    for (const auto& e : std::filesystem::directory_iterator("levels/city/places")) {
        const std::string id = e.path().filename().string(), root = "levels/city/places/" + id;
        const res::Blob m = res::read("file:" + root + "/place.pkg");
        place_package::Package pk;
        if (!m.ok || !place_package::parse(m.text(), pk) || pk.file_of("traffic").empty()) continue;
        INFO(id);
        ++places;
        const res::Blob b = res::read("file:" + root + "/" + pk.file_of("traffic"));
        REQUIRE(b.ok);
        pt::Traffic T; std::string why;
        const bool good = pt::parse(b.text(), T, &why);
        INFO(why);
        REQUIRE(good);
        // the place's solid things at a car's height, and its bays
        struct Box { glm::vec3 lo, hi; };
        std::vector<Box> solid; std::vector<pt::Bay> bays;
        for (const std::string& col : pk.cols) {
            const res::Blob c = res::read("file:" + root + "/" + col);
            REQUIRE(c.ok);
            std::istringstream in{ std::string(c.text()) };
            for (std::string ln; std::getline(in, ln);) {
                glm::vec3 p, q; float yaw = 0.0f, toward = 0.0f;
                if (std::sscanf(ln.c_str(), "box %f %f %f %f %f %f", &p.x, &p.y, &p.z, &q.x, &q.y, &q.z) == 6) solid.push_back({ glm::min(p, q), glm::max(p, q) });
                else if (std::sscanf(ln.c_str(), "bay %f %f %f %f %f", &p.x, &p.y, &p.z, &yaw, &toward) == 5)
                    bays.push_back({ p, yaw, pk.parked.on && pkg_levels::bay_taken(int(bays.size()), toward, pk.parked.take_far, pk.parked.take_near) && !T.cleared({ p.x, p.z }) });
            }
        }
        // a road of its own line, or 60 m of one that comes the way the first way sets off
        pt::Line road = T.line;
        if (road.empty()) {
            const glm::vec3 a = T.ways[0].pts[0];
            glm::vec3 dir(0.0f); std::istringstream in{ [&] { const res::Blob r = pk.file_of("roads").empty() ? res::Blob{} : res::read("file:" + root + "/" + pk.file_of("roads")); return r.ok ? std::string(r.text()) : std::string(); }() };
            (void)in;
            // (the road ends where the lane it leads to begins: straight on from the first corner, away from the place's middle)
            dir = std::abs(a.x) > std::abs(a.y) && id != "launch_car_park" && id != "gallery" && id != "recycling" && id != "afterglow" ? glm::vec3(a.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, a.y > 0.0f ? 1.0f : -1.0f);
            const float off = T.offset;
            const glm::vec3 right(dir.z, 0.0f, -dir.x);      // (of who comes in, against `dir`)
            const glm::vec3 mid = glm::vec3(a.x, T.level, a.y) - right * off;
            const float edge = id == "hospital" ? 79.0f - a.x : id == "russet_point" ? a.x + 62.5f : id == "gallery" ? a.y + 26.0f : id == "recycling" ? 80.0f - a.y : 60.0f - a.y;
            for (float s = edge + 60.0f; s > edge - 0.1f; s -= 4.0f) road.push_back(mid + dir * s);
        }
        const pt::Line near_a{ road.front() + glm::vec3(-60, 0, 0), road.front() + glm::vec3(-20, 0, 0), road.front() + glm::vec3(20, 0, 0), road.front() + glm::vec3(60, 0, 0) };
        npc::CommuteSetup S;
        const int first = 0, got = pt::append(S, T, id, glm::vec3(0.0f), bays, road, near_a, near_a);
        int cars = 0; for (const pt::Bay& q : bays) cars += q.car;
        std::printf("[placetraffic] %s: %d bays, %d with a car of its own, %d for visitors; ways", id.c_str(), int(bays.size()), cars, got);
        CHECK(got >= 4);
        CHECK(S.sites.size() == npc::outings::first_sites().size() + 1);
        std::set<int> used;
        for (const auto& B : S.bays) { REQUIRE(B.aisle >= 0); used.insert(B.aisle); }
        for (size_t l = size_t(first) + 4; l < S.lanes.size(); ++l) {      // (after the four turns at the mouth: the ways, then the road's two lanes)
            const npc::CommuteLane& L = S.lanes[l];
            if (L.name == id + "-in" || L.name == id + "-out") continue;
            glm::vec3 at(0.0f);
            const float kink = cm_worst_turn(L.pts, &at);
            std::printf(" %s %.0f m (%.0f deg)", L.name.c_str(), double(cm_len(L.pts)), double(kink));
            INFO(L.name << " at " << at.x << ", " << at.z);
            CHECK(kink < 40.0f);
            for (float u = 0.0f; u < cm_len(L.pts); u += 0.5f) {
                glm::vec2 t; const glm::vec3 p = cm_at(L.pts, u, t);
                const npc::VBox me = npc::vs_box(1, p, std::atan2(t.x, -t.y), 2.2f, 0.95f);
                for (const Box& s : solid) {
                    if (s.hi.y < T.level + 0.17f || s.lo.y > T.level + 1.4f) continue;
                    const glm::vec3 c = 0.5f * (s.lo + s.hi), h = 0.5f * (s.hi - s.lo);
                    const float g = npc::vs_gap(me, npc::vs_box(2, c, 0.0f, h.z, h.x));
                    if (g < 0.1f) FAIL_CHECK(L.name << " at " << p.x << ", " << p.z << ": " << g << " m from the box " << s.lo.x << " " << s.lo.z << " .. " << s.hi.x << " " << s.hi.z);
                }
                for (size_t q = 0; q < bays.size(); ++q) if (bays[q].car || T.others(int(q))) {
                    const float g = npc::vs_gap(me, npc::vs_box(3, bays[q].p, bays[q].yaw, 2.6f, 0.95f));
                    if (g < 0.1f) FAIL_CHECK(L.name << " at " << p.x << ", " << p.z << ": " << g << " m from the car in bay " << q << " at " << bays[q].p.x << ", " << bays[q].p.z);
                }
            }
        }
        std::printf("\n");
        for (const auto& W : S.walks) for (size_t i = 1; i < W.size(); ++i) for (const Box& s : solid) {
            const glm::vec3 p = W[i];
            if (s.hi.y < p.y + 0.35f || s.lo.y > p.y + 1.7f) continue;
            if (p.x > s.lo.x - 0.2f && p.x < s.hi.x + 0.2f && p.z > s.lo.z - 0.2f && p.z < s.hi.z + 0.2f)
                FAIL_CHECK("a walk at " << p.x << ", " << p.z << " is in the box " << s.lo.x << " " << s.lo.z << " .. " << s.hi.x << " " << s.hi.z);
        }
    }
    CHECK(places >= 6);
}
