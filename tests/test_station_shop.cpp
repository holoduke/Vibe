// THE SERVICE STATION'S SHOP: its people have something to do there and never stand in its furniture (2026-12-26).
// The NPC world runs with the package's own files: the baked navmesh, the site file, the colliders.
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <thread>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <set>
#include <string>
#include <vector>

#include "nav/nav_file.h"
#include "nav/nav_world.h"
#include "npc/avoid.h"
#include "npc/npc.h"

using namespace vibe;

namespace {
// (VIBE_SHOP_TEST_DIR: other files than the package's - an older layout, to compare)
const std::string kPlace = std::getenv("VIBE_SHOP_TEST_DIR") ? std::string(std::getenv("VIBE_SHOP_TEST_DIR")) + "/" : std::string(VIBE_SOURCE_DIR) + "/levels/city/places/service_station/";
constexpr float kFloor = 0.22f;

struct Box { glm::vec3 lo, hi; };
std::vector<Box> furniture() {
    std::vector<Box> out;
    for (const char* f : { "gasstation.col", "detail.col" }) {
        std::ifstream in(kPlace + f);
        REQUIRE(in.good());
        std::string line;
        while (std::getline(in, line)) {
            Box b;
            if (std::sscanf(line.c_str(), "box %f %f %f %f %f %f", &b.lo.x, &b.lo.y, &b.lo.z, &b.hi.x, &b.hi.y, &b.hi.z) != 6) continue;
            if (b.hi.y > kFloor + 0.05f && b.lo.y < kFloor + 1.7f) out.push_back(b);      // (what a standing body meets: not the floor, nothing overhead)
        }
    }
    return out;
}
// How deep a point is inside a box's outline (negative: that far outside it).
float depth_in(const Box& b, glm::vec3 p) {
    const float dx = std::max(b.lo.x - p.x, p.x - b.hi.x), dz = std::max(b.lo.z - p.z, p.z - b.hi.z);
    if (dx <= 0.0f && dz <= 0.0f) return -std::max(dx, dz);
    return -std::hypot(std::max(dx, 0.0f), std::max(dz, 0.0f));
}
float deepest(const std::vector<Box>& bx, glm::vec3 p, const Box** which = nullptr) {
    float d = -1e9f;
    for (const Box& b : bx) if (const float q = depth_in(b, p); q > d) { d = q; if (which) *which = &b; }
    return d;
}
bool in_shop(glm::vec3 p) { return p.x > -25.7f && p.x < -8.3f && p.z > 2.1f && p.z < 21.7f && std::abs(p.y - kFloor) < 1.2f; }

struct Mesh final : npc::NavQuery {      // (as the game asks it: vk_engine/people/nav_glue.cpp StrictNav)
    nav::NavWorld w;
    Mesh() { w.start(); w.add_package("service_station", kPlace + "service_station.navtiles", glm::dmat4(1.0)); REQUIRE(w.wait_idle()); }
    ~Mesh() override { w.stop(); }
    // (the answer is there when the walker asks for it, as fast as the thread makes it: waiting until the whole thread was idle cost
    //  15 - 30 ms of sleep a path, thousands of paths a crowd - two minutes of nothing: 2026-12-26)
    std::map<uint32_t, std::vector<glm::vec3>> answers;
    uint32_t request_path(glm::vec3 a, glm::vec3 b, float r) override {
        const uint32_t id = w.request_path_strict(a, b, r);
        std::vector<glm::vec3> way;
        for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10); std::chrono::steady_clock::now() < end; std::this_thread::yield())
            if (w.path_ready(id, way)) { answers[id] = way; break; }
        return id;
    }
    bool path_ready(uint32_t id, std::vector<glm::vec3>& out) override {
        const auto it = answers.find(id);
        if (it == answers.end()) return w.path_ready(id, out);
        out = it->second; answers.erase(it);
        return true;
    }
    bool raycast_walkable(glm::vec3 a, glm::vec3 b) override { return w.raycast_walkable(a, b); }
    bool line_clear(glm::vec3 a, glm::vec3 b) override { return w.line_clear(a, b); }
    void cover_candidates(glm::vec3 c, float r, std::vector<npc::CoverPoint>& out) override { w.cover_candidates(c, r, out); }
};

npc::Road coast_road() {      // (a ring whose west side passes the plot's east edge, as the highway does)
    npc::Road r;
    r.length = 6000.0f;
    r.at = [](float s, glm::vec3& pos, glm::vec2& dir) {
        const float R = 6000.0f / 6.2831853f, a = s / R;
        pos = glm::vec3(42.0f + R - R * std::cos(a), 0.0f, R * std::sin(a));
        dir = glm::vec2(std::sin(a), std::cos(a));
        return true;
    };
    return r;
}
}  // namespace

TEST_CASE("station shop: a look at who does what", "[station_shop_look][.]") {
    Mesh mesh;
    npc::World w;
    w.configure_town("", {}, 0);
    REQUIRE(w.load_site(kPlace + "gasstation.nav", glm::vec3(0.0f)));
    w.set_road(coast_road());
    w.populate(20261124u, 24);
    w.set_nav(&mesh);
    REQUIRE(w.nav_site(kPlace + "gasstation.nav"));
    w.set_time_of_day(13.0f);
    const std::vector<Box> bx = furniture();
    w.set_eyes({ glm::vec3(-9.0f, 1.7f, 12.0f) });
    int n = 0, still = 0, empty = 0, sum = 0;
    std::map<int, float> worst;
    for (int s = 0; s < 600; ++s) {
        for (int k = 0; k < 10; ++k) w.update(npc::kStep);
        int in = 0, moving = 0;
        for (const npc::View& v : w.state()) {
            if (v.kind != npc::Kind::Person || v.hidden || !in_shop(v.pos)) continue;
            ++in;
            moving += v.pose == npc::Pose::Walk;
            if (v.pose == npc::Pose::Sit || v.act != npc::Act::None) continue;
            const Box* b = nullptr;
            const float d = deepest(bx, v.pos, &b);
            if (d > -0.20f) { std::printf("t %d: person %d (look %d) pose %d style %d at %.2f %.2f: %.2f m from/in box %.2f %.2f .. %.2f %.2f\n", s, int(v.id), int(v.look), int(v.pose), int(v.style), v.pos.x, v.pos.z, d, b->lo.x, b->lo.z, b->hi.x, b->hi.z); }
        }
        ++n; sum += in; empty += in == 0; still += in > 0 && moving == 0;
        if (s % 60 == 0) {
            std::printf("[%4d s] in the shop %d:", s, in);
            for (const npc::View& v : w.state()) if (v.kind == npc::Kind::Person && !v.hidden && in_shop(v.pos)) std::printf("  #%d %s/%d (%.1f,%.1f)", int(v.id), v.pose == npc::Pose::Walk ? "walk" : v.pose == npc::Pose::Work ? "work" : v.pose == npc::Pose::Sit ? "sit" : "stand", int(v.style), v.pos.x, v.pos.z);
            std::printf("\n");
        }
    }
    std::printf("mean %.2f in the shop; %d %% of the seconds nobody, %d %% somebody but nobody moving\n", double(sum) / n, 100 * empty / n, 100 * still / n);
}

// ---- the places themselves: everything the site file names in the shop is somewhere a body can be
TEST_CASE("station shop: every place for people is clear of the furniture and can be walked to", "[station_shop]") {
    const std::vector<Box> bx = furniture();
    std::ifstream f(kPlace + "gasstation.nav");
    REQUIRE(f.good());
    struct Spot { std::string kind; glm::vec3 p{0.0f}; float yaw = 0.0f; bool seat = false, has_aim = false; glm::vec3 aim{0.0f}; };
    std::map<std::string, glm::vec3> node;
    std::vector<std::pair<std::string, std::string>> links;
    std::vector<Spot> places;
    for (std::string l; std::getline(f, l);) {
        std::istringstream is(l);
        std::string w, a, b;
        is >> w;
        if (w == "node") { glm::vec3 p; is >> a >> p.x >> p.y >> p.z; node[a] = p; }
        else if (w == "link") { is >> a; while (is >> b) { links.push_back({ a, b }); a = b; } }
        else if (w == "spot" || w == "seat") {
            Spot s; s.seat = w == "seat";
            is >> s.kind >> s.p.x >> s.p.y >> s.p.z >> s.yaw;
            s.has_aim = bool(is >> s.aim.x >> s.aim.y >> s.aim.z);
            if (in_shop(glm::vec3(s.p.x, kFloor, s.p.z))) places.push_back(s);
        }
    }
    Mesh mesh;
    const glm::vec3 door = node.at("m_door");
    auto reach = [&](glm::vec3 p) {      // (as far from the place as the way by the mesh ends)
        const uint32_t id = mesh.request_path(door, p, npc::kPedestrianRadius);
        std::vector<glm::vec3> pts;
        REQUIRE(mesh.path_ready(id, pts));
        return pts.size() < 2 ? 1e9f : glm::length(glm::vec2(pts.back().x - p.x, pts.back().z - p.z));
    };
    int seats = 0, spots = 0, queue = 0, aims = 0;
    for (const Spot& s : places) {
        INFO(s.kind << " at " << s.p.x << " " << s.p.z);
        if (s.seat) { ++seats; continue; }                // (a seat is in its own box; its people: the run below)
        ++spots; queue += s.kind == "queue"; aims += s.has_aim;
        const Box* b = nullptr;
        const float d = deepest(bx, s.p, &b);
        CHECK(d <= -0.27f);
        CHECK(reach(s.p) < 0.35f);
        if (s.has_aim) CHECK(glm::length(glm::vec2(s.aim.x - s.p.x, s.aim.z - s.p.z)) < (s.kind == "queue" ? 6.0f : 1.1f));
    }
    CHECK(seats >= 10); CHECK(spots >= 40); CHECK(queue >= 5); CHECK(aims == spots);
    for (const auto& [n, p] : node) if (in_shop(p)) { INFO("node " << n); CHECK(deepest(bx, p) <= -0.25f); }
    for (const auto& [a, b] : links) {
        if (!node.count(a) || !node.count(b) || !in_shop(node[a]) || !in_shop(node[b])) continue;
        INFO("link " << a << " - " << b);
        const int n = std::max(1, int(glm::distance(node[a], node[b]) / 0.1f));
        float worst = -1e9f;
        for (int i = 0; i <= n; ++i) worst = std::max(worst, deepest(bx, glm::mix(node[a], node[b], float(i) / float(n))));
        CHECK(worst <= -0.18f);
    }
}

// ---- four times ten minutes with a player at the door: the shop lives and nobody stands in anything
static void shop_lives(uint32_t seed) {
    Mesh mesh;
    npc::World w;
    w.configure_town("", {}, 0);
    REQUIRE(w.load_site(kPlace + "gasstation.nav", glm::vec3(0.0f)));
    w.set_road(coast_road());
    CAPTURE(seed);
    w.populate(seed, 24);
    w.set_nav(&mesh);
    REQUIRE(w.nav_site(kPlace + "gasstation.nav"));
    w.set_time_of_day(13.0f);
    w.set_eyes({ glm::vec3(-9.0f, 1.7f, 12.0f) });
    const std::vector<Box> bx = furniture();
    std::vector<glm::vec3> chairs;
    {
        std::ifstream f(kPlace + "gasstation.nav");
        for (std::string l; std::getline(f, l);) { std::istringstream is(l); std::string k, n; glm::vec3 p; if (is >> k >> n >> p.x >> p.y >> p.z && k == "seat") chairs.push_back(p); }
    }
    struct Track { glm::vec3 at{0.0f}; int still = 0; bool in = false; };
    std::map<int, Track> tr;
    int seconds = 0, nobody = 0, frozen = 0, sum = 0, in_box = 0, longest = 0, entered = 0, left = 0, sat = 0, reached = 0, paid = 0;
    std::set<int> payers, sitters;
    std::string bad;
    for (int s = 0; s < 1800; ++s) {
        for (int k = 0; k < 10; ++k) w.update(npc::kStep);
        int in = 0, active = 0;
        for (const npc::View& v : w.state()) {
            if (v.kind != npc::Kind::Person) continue;
            const bool here = !v.hidden && in_shop(v.pos);
            Track& t = tr[int(v.id)];
            if (s > 0) { entered += here && !t.in; left += !here && t.in; }
            t.in = here;
            if (!here) { t.still = 0; t.at = v.pos; continue; }
            ++in;
            active += v.pose == npc::Pose::Walk || v.act != npc::Act::None || v.pose == npc::Pose::Work || v.style == 12 || v.style == 7;
            if (v.pose == npc::Pose::Sit) { sitters.insert(int(v.id)); ++sat; t.still = 0; t.at = v.pos; continue; }
            if (v.act == npc::Act::PickUp) ++reached;
            if (glm::length(glm::vec2(v.pos.x + 15.95f, v.pos.z - 5.95f)) < 0.35f && v.act == npc::Act::PickUp) { ++paid; payers.insert(int(v.id)); }
            if (glm::distance(v.pos, t.at) > 0.25f) { t.at = v.pos; t.still = 0; } else if (v.pose == npc::Pose::Stand && int(v.id) != 0) {
                longest = std::max(longest, ++t.still);
                if (t.still == 75) { char q[160]; std::snprintf(q, sizeof q, "t %d person %d has stood 75 s at %.2f %.2f, style %d; ", s, int(v.id), v.pos.x, v.pos.z, int(v.style)); bad += q; }
            }
            if (v.act != npc::Act::None && v.act != npc::Act::PickUp && v.act != npc::Act::PutDown) continue;      // (sitting down, getting up)
            // (somebody getting up from a chair, or about to sit down on it, is at its edge: that chair's own box does not count)
            std::vector<Box> others;
            for (const Box& q : bx) {
                bool own = false;
                for (const glm::vec3& c : chairs) own = own || (depth_in(q, c) > 0.0f && glm::length(glm::vec2(c.x - v.pos.x, c.z - v.pos.z)) < 0.6f);
                if (!own) others.push_back(q);
            }
            const Box* b = nullptr;
            if (const float d = deepest(others, v.pos, &b); d > 0.03f) {      // (three centimetres: a sleeve along a corner - seen once in ten hours of this, 1 cm)
                ++in_box;
                char q[200]; std::snprintf(q, sizeof q, "t %d person %d at %.2f %.2f, %.2f m in %.2f %.2f .. %.2f %.2f; ", s, int(v.id), v.pos.x, v.pos.z, d, b->lo.x, b->lo.z, b->hi.x, b->hi.z);
                if (bad.size() < 1500) bad += q;
            }
        }
        ++seconds; sum += in; nobody += in == 0; frozen += in > 0 && active == 0;
    }
    std::printf("[station_shop] seed %u: mean %.1f in the shop, %d s nobody, %d s nobody doing anything, longest standing %d s, %d came in, %d left, %d payers, %d sitters, %d s in a box\n",
                seed, double(sum) / seconds, nobody, frozen, longest, entered, left, int(payers.size()), int(sitters.size()), in_box);
    INFO(bad);
    CHECK(in_box == 0);
    CHECK(longest < 75);                    // (before: whoever met somebody between the shelves stood there for good)
    CHECK(frozen < seconds / 50);
    CHECK(nobody < seconds / 50);
    CHECK(sum > 4 * seconds); CHECK(sum < 14 * seconds);
    CHECK(entered >= 10); CHECK(left >= 10);
    CHECK(payers.size() >= 3); CHECK(sitters.size() >= 2); CHECK(reached >= 20);
    (void)sat; (void)paid;
}
TEST_CASE("station shop: people browse, queue, pay, sit and come and go; nobody is stuck or in the furniture", "[station_shop]") { shop_lives(20261124u); }
// (a jam that needs the wrong three people shows in one of these; a minute each, so not in the quick set: tools/dev/slow_tests.txt)
TEST_CASE("station shop, three more crowds: nobody is stuck or in the furniture", "[station_shop]") { for (uint32_t seed : { 7u, 4711u, 99u }) shop_lives(seed); }

// (many more, for after a change of how people walk: vibe_tests "[.shopcrowds]", VIBE_TEST_SEEDS=<from>,<how many>)
TEST_CASE("station shop: any number of crowds", "[.shopcrowds]") {
    int from = 100, n = 8;
    if (const char* e = std::getenv("VIBE_TEST_SEEDS")) std::sscanf(e, "%d,%d", &from, &n);
    for (int s = from; s < from + n; ++s) shop_lives(uint32_t(s));
}

// ---- a wall is a wall every time it is asked: the nav thread took its lock a hundred times a second with nothing to do, and a question that came
//      in that moment was answered "walk on" (2026-12-26: the crowd above ended up in a shelf, with the same seed, one run in a few)
TEST_CASE("station shop: with nothing changing, a way through the furniture is refused every time", "[station_shop]") {
    Mesh mesh;
    const glm::vec3 a(-9.0f, kFloor, 12.0f), b(-23.0f, kFloor, 12.0f);      // (across the shop, through its shelves)
    int asked = 0, open = 0;
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < until) { ++asked; open += mesh.w.raycast_walkable(a, b); }
    INFO(open << " of " << asked << " times open");
    CHECK(asked > 1000);
    CHECK(open == 0);
}
