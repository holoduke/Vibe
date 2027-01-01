// A hosted place's own roads: engine/sector_roads.h (what they are) and sector_roads_make.h (the files made of them).
#include "engine/cut_roads.h"
#include "engine/globe.h"
#include "engine/package_levels.h"
#include "engine/place_package.h"
#include "engine/region_tile.h"
#include "engine/resource.h"
#include "engine/sector_check.h"
#include "engine/sector_logic.h"
#include "engine/sector_roads.h"
#include "engine/sector_roads_make.h"
#include "engine/sector_tunnel.h"
#include "engine/terrain.h"
#include "engine/world_places.h"
#include "npc/npc.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace vibe;
namespace sr = vibe::sector_roads;
namespace {
const char* kText = R"(
road ring            # a loop with traffic
  via 200 0  140 140  0 200  -140 140  -200 0
  via -140 -140  0 -200  140 -140
  loop
  cars 4 limit 50
road lane
  width 4
  surface dirt
  via 0 200  10 120  -20 60  0 20
)";
float hills(glm::vec2 p) { return 6.0f * std::sin(p.x * 0.013f) + 4.0f * std::cos(p.y * 0.017f) + 0.3f * std::sin(p.x * 0.31f); }
glm::vec2 flat(glm::vec3 p) { return { p.x, p.z }; }
}  // namespace

TEST_CASE("place roads: what is written is understood, and what cannot be is said", "[sector][roads]") {
    std::vector<sr::Road> v; std::string err;
    REQUIRE(sr::parse(kText, v, &err));
    REQUIRE(v.size() == 2);
    CHECK(v[0].loop); CHECK(v[0].cars == 4); CHECK(v[0].via.size() == 8); CHECK(std::abs(v[0].limit - 50.0f / 3.6f) < 0.01f);
    CHECK(v[1].dirt); CHECK(v[1].width == 4.0f); CHECK_FALSE(v[1].turn);
    for (const char* bad : { "via 0 0", "road a\n via 0 0", "road a\n via 0 0 5", "road a\n via 0 0 90 0\n width 4\n cars 2", "road a\n via 0 0 90 0\n colour red", "road a\n via 0 0 30 0\n cars 1",
                             "road a\n via 0 0 90 0\n cars 1\nroad b\n via 0 9 90 9\n cars 1", "road a\n via 0 0 5000 0", "road a\n via 0 0 90 0\n cars 1 limit 400" }) {
        INFO(bad); std::vector<sr::Road> w; err.clear();
        CHECK_FALSE(sr::parse(bad, w, &err)); CHECK_FALSE(err.empty());
    }
}

TEST_CASE("place roads: smooth, not too steep, on the ground made for them, and joined where they meet", "[sector][roads]") {
    std::vector<sr::Road> r; std::string err; std::vector<std::string> said;
    REQUIRE(sr::parse(std::string(kText) + "road spur\n via 200 0  300 10  380 60\n turn\n", r, &err));
    std::vector<sr::Line> v;
    REQUIRE(sr::build(r, hills, v, said, &err));
    REQUIRE(v.size() == 3);
    sr::Field f;
    for (const sr::Line& l : v) {
        INFO(l.name);
        f.add(l, sr::kGroundReach);
        REQUIRE(l.p.size() == l.w.size());
        float turn = 0.0f, steep = 0.0f;
        for (size_t i = 1; i < l.p.size(); ++i) {
            const float d = glm::distance(flat(l.p[i]), flat(l.p[i - 1]));
            steep = std::max(steep, std::abs(l.p[i].y - l.p[i - 1].y) / d);
            if (i > 1 && d > 1.0f) turn = std::max(turn, std::acos(std::min(glm::dot(glm::normalize(flat(l.p[i]) - flat(l.p[i - 1])), glm::normalize(flat(l.p[i - 1]) - flat(l.p[i - 2]))), 1.0f)));
        }
        CHECK(steep < 0.16f); CHECK(turn < 0.35f);
    }
    CHECK(glm::distance(v[0].p.front(), v[0].p.back()) < 0.01f);
    CHECK(*std::max_element(v[2].w.begin(), v[2].w.end()) > 9.0f);
    // the lane and the spur begin on the ring: at its height
    for (const int k : { 1, 2 }) { float h = 0.0f; sr::Field ring; ring.add(v[0], 8.0f); const size_t i = k == 1 ? 0 : size_t(std::min_element(v[2].p.begin(), v[2].p.end(), [](glm::vec3 a, glm::vec3 b) { return glm::distance(flat(a), glm::vec2(200, 0)) < glm::distance(flat(b), glm::vec2(200, 0)); }) - v[2].p.begin());
        REQUIRE(ring.floor(v[size_t(k)].p[i].x, v[size_t(k)].p[i].z, h)); INFO(k); CHECK(std::abs(h - v[size_t(k)].p[i].y) < 0.12f); }
    // a short track from a yard at another height into a turning place: joined where it meets it, on the yard at its other end
    {
        std::vector<sr::Road> q; std::vector<sr::Line> u;
        REQUIRE(sr::parse("road lane\n via 0 44  0 90  40 150\n turn\nroad track\n via 0 45  0 36  0 25\n width 3.4\n", q, &err));
        const auto yard = [](glm::vec2 p) { return 0.8f * glm::smoothstep(26.0f, 40.0f, p.y); };
        REQUIRE(sr::build(q, yard, u, said, &err));
        sr::Field place; place.add(u[0], 8.0f);
        for (const glm::vec3& p : u[1].p) if (float d, y; place.near_edge(p.x, p.z, d, y) && d < 0.0f) { INFO(p.z); CHECK(std::abs(p.y - y) < 0.05f); CHECK(d > -4.4f); }
        CHECK(std::abs(u[1].p.back().y - sr::kOver) < 0.10f); CHECK(u[1].p.size() >= 4);
    }
    // the ground under them: just below the surface everywhere on the road, the land's own again further out, no step between
    float over = 1e9f, under = -1e9f, step = 0.0f;
    for (float x = -260.0f; x < 420.0f; x += 1.7f) {
        float was = 0.0f; bool any = false;
        for (float z = -240.0f; z < 260.0f; z += 1.2f) {
            const float land = hills({ x, z }), g = land + sr::ground_delta(f, x, z, land);
            if (float h; f.floor(x, z, h)) { float d, y; f.near_edge(x, z, d, y); if (d < 0.0f) { over = std::min(over, h - g); under = std::max(under, h - g); } }
            if (any) step = std::max(step, std::abs(g - was));
            was = g; any = true;
        }
    }
    INFO("the road is " << over << " .. " << under << " m over its ground; steepest step " << step);
    CHECK(over > sr::kOver - road_wear::kSagDown - road_wear::kDentMost - 0.01f); CHECK(under < sr::kOver + sr::kCrown + road_wear::kSagUp + 0.01f); CHECK(step < 1.3f);
    CHECK(sr::ground_delta(f, 1000.0f, 0.0f, 3.0f) == 0.0f);
    // as the game reads it
    std::vector<sr::Line> w; uint64_t of = 0;
    REQUIRE(sr::parse_ways(sr::ways_text(v, sr::source_of(kText)), w, &of, &err));
    CHECK(of == sr::source_of(kText)); REQUIRE(w.size() == v.size());
    for (size_t k = 0; k < v.size(); ++k) { CHECK(w[k].loop == v[k].loop); CHECK(w[k].dirt == v[k].dirt); CHECK(w[k].turn == v[k].turn); CHECK(w[k].cars == v[k].cars); REQUIRE(w[k].p.size() == v[k].p.size()); CHECK(glm::distance(w[k].p[5], v[k].p[5]) < 0.02f); }
    for (const char* bad : { "vibe-ways 2\n", "road a half 3\n", "vibe-ways 1\nroad a half 3 cars 900 limit 5\n", "vibe-ways 1\nroad a half 3\np 0 0 0 3\np nan 0 0 3\n", "vibe-ways 1\nroad a half 3\np 0 0 0 3\np 1e9 0 0 3\n", "vibe-ways 1\nroad a half 3\np 0 0 0 3\np 2 0 0 3\n" }) { INFO(bad); CHECK_FALSE(sr::parse_ways(bad, w, nullptr, &err)); }
    // asked for the floor a hundred thousand times: a wheel asks some thousand a frame
    const auto t0 = std::chrono::steady_clock::now(); float sum = 0.0f; int hits = 0;
    for (int i = 0; i < 100000; ++i) { float h; if (f.floor(200.0f - 0.01f * float(i % 4000), float(i % 97) * 0.4f, h)) { sum += h; ++hits; } }
    const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / 100000.0;
    WARN("a question on a road: " << ns << " ns (" << hits << " on it, " << sum << ")");
    CHECK(ns < 2000.0);
}

TEST_CASE("place roads: what lies in the mountain is known by its material, and the road outside is not", "[sector][roads][tunnel]") {
    for (const char* m : { "t_far", "t_vault", "t_base", "t_kerb", "r_tunnel" }) { INFO(m); CHECK(sector_roads::tunnel_material(m)); }
    for (const char* m : { "", "r_asphalt", "r_paint", "r_verge", "t_", "vault", "material" }) { INFO(m); CHECK_FALSE(sector_roads::tunnel_material(m)); }
}

TEST_CASE("place roads: cars stay on them, on their own side, and turn round at the ends", "[sector][roads][npc]") {
    for (const bool loop : { true, false }) {
        INFO((loop ? "a loop" : "two ends"));
        std::vector<sr::Road> r; std::string err; std::vector<std::string> said; std::vector<sr::Line> v;
        REQUIRE(sr::parse(loop ? "road a\n via 90 0  60 70  0 90  -60 70  -90 0  -60 -70  0 -90  60 -70\n loop\n cars 4 limit 50\n" : "road a\n via 0 0  60 10  120 -20  200 0\n cars 3 limit 40\n", r, &err));
        REQUIRE(sr::build(r, [](glm::vec2) { return 0.0f; }, v, said, &err));
        const std::vector<glm::vec3> c = sr::course(v[0]);
        REQUIRE(c.size() > 20); CHECK(glm::distance(c.front(), c.back()) < 0.01f);
        for (size_t i = 1; i < c.size(); ++i) CHECK(glm::distance(c[i], c[i - 1]) < 3.6f);
        sr::Field f; f.add(v[0], 8.0f);
        npc::World w; w.configure_town({}, {}, npc::kTownSlots); w.set_hikers(false);
        w.set_ground([](float, float) { return 0.0f; }, [](float, float) { return true; });
        w.set_road(npc::road_along(c, v[0].limit, !loop));
        w.populate(9u, v[0].cars);
        float worst = -1e9f, fast = 0.0f, still = 0.0f; double way = 0.0;
        std::vector<npc::View> last = w.state();
        for (int i = 0; i < 2400; ++i) {
            w.set_time_of_day(11.0f); w.set_eyes({ glm::vec3(0, 1.7f, 0) }); w.update(0.1f);
            for (size_t k = 0; k < w.state().size(); ++k) {
                const npc::View& q = w.state()[k];
                if (q.kind != npc::Kind::Car || q.hidden || last[k].hidden) continue;
                float d = 9.0f, y;
                if (!f.near_edge(q.pos.x, q.pos.z, d, y)) d = 9.0f;
                worst = std::max(worst, d); fast = std::max(fast, q.speed); way += double(glm::distance(q.pos, last[k].pos)); still += q.speed < 0.2f;
            }
            last = w.state();
        }
        INFO("a car's middle " << worst << " m from the edge at worst (negative: inside), fastest " << fast << " m/s, " << way << " m driven, " << still * 0.1f << " s stood");
        CHECK(worst < -0.6f); CHECK(fast < v[0].limit * 1.15f); CHECK(way > double(v[0].cars) * 240.0 * 2.5); CHECK(w.sane());
    }
}

TEST_CASE("place roads: made into a place's files, the game's readers take them, and made again they are the same", "[sector][roads][settlements]") {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("vibe_t_roads_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::string root = (dir / "mill").generic_string();
    std::error_code ec;
    fs::create_directories(dir, ec);
    fs::copy("assets/sectors/old-mill", dir / "mill", fs::copy_options::recursive, ec);
    REQUIRE_FALSE(ec);
    const auto text = [&](const char* f) { const res::Blob b = res::read("file:" + root + "/" + f); return std::string(b.text()); };
    const auto put = [&](const char* f, const std::string& t) { std::ofstream o(root + "/" + f, std::ios::binary | std::ios::trunc); o << t; };
    // (as its maker had it before: no roads made)
    std::string pkg = sr::manifest_without(text("place.pkg")); std::istringstream in(pkg); std::string clean;
    for (std::string l; std::getline(in, l); ) if (l.rfind("roads ", 0) != 0) clean += l + "\n";
    put("place.pkg", clean + "roads t.roads\n"); put("old-mill.places", sr::places_without(text("old-mill.places")));
    put("t.roads", "road lane\n via 0 30  10 80  60 130  130 150\n cars 2 limit 30\n");
    if (fs::is_directory(root + "/roads_base", ec)) { fs::copy(root + "/roads_base", root + "/ground", fs::copy_options::overwrite_existing, ec); fs::remove_all(root + "/roads_base", ec); }
    std::vector<std::string> said;
    REQUIRE(sector_check::folder(root, "old-mill", {}, said));
    CHECK(std::any_of(said.begin(), said.end(), [](const std::string& s) { return s.find("not made into roads yet") != std::string::npos; }));
    sr::Made made; std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    const bool ok = sr::make(root, 20.9f, made, &err);
    INFO(err); REQUIRE(ok);
    WARN("made in " << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s: " << made.metres << " m, " << made.tiles << " tiles, " << made.bytes / 1024 << " KB");
    const std::string p1 = text("place.pkg"), q1 = text("old-mill.places");
    place_package::Package p;
    REQUIRE(place_package::parse(p1, p, &err));
    CHECK(p.file_of("ways") == "roads.ways"); CHECK(p.heights.size() >= 4);
    said.clear();
    REQUIRE(sector_check::folder(root, "old-mill", {}, said));
    for (const std::string& s : said) { INFO(s); CHECK(s.find("road") == std::string::npos); }
    // nothing grows on it: the claims
    places::Registry R; REQUIRE(R.parse(q1, &err));
    const glm::vec3 at = R.all()[0].at; const int trees = R.layer("trees"); REQUIRE(trees >= 0);
    CHECK(R.blocked(trees, at.x + 60.0f, at.z + 130.0f)); CHECK(R.blocked(trees, at.x + 130.0f, at.z + 150.0f)); CHECK_FALSE(R.blocked(trees, at.x + 130.0f, at.z + 60.0f));
    // made again: letter for letter, and the ground does not add up
    REQUIRE(sr::make(root, 20.9f, made, &err));
    CHECK(text("place.pkg") == p1); CHECK(text("old-mill.places") == q1);
    fs::remove_all(dir, ec);
}

// (2026-12-29: the city's avenue began 25 cm under the road from home, and a mound of earth lay across that road: both places had raised the land)
TEST_CASE("place roads: joined to a road of another place at its height, and no earth on either", "[sector][roads][settlements]") {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("vibe_t_meets_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::error_code ec; fs::create_directories(dir / "city-old-mill", ec);
    for (const char* who : { "highmill", "old-mill", "city-old-mill/26" }) { fs::copy(fs::path("assets/sectors") / who, dir / who, fs::copy_options::recursive, ec); REQUIRE_FALSE(ec); }
    const std::string root = (dir / "highmill").generic_string(); std::string err;
    const auto text = [&](const std::string& f) { const res::Blob b = res::read("file:" + f); return std::string(b.text()); };
    const std::string said_so = text(root + "/highmill.roads");
    REQUIRE(sr::meets_of(said_so) == std::vector<std::string>{ "../city-old-mill/26", "../old-mill" });
    const auto lies_near = [&](sr::Made& made) { INFO(err); REQUIRE(sr::make(root, 20.9f, made, &err)); return std::any_of(made.said.begin(), made.said.end(), [](const std::string& s) { return s.find("the land comes within") != std::string::npos; }); };
    sr::Made made; CHECK_FALSE(lies_near(made));
    // the avenue's end: level with the asphalt of the road it joins (a hair under it)
    std::vector<sr::Line> own, home; REQUIRE(sr::parse_ways(text(root + "/roads.ways"), own, nullptr, &err)); REQUIRE(sr::parse_ways(text((dir / "city-old-mill/26/roads.ways").generic_string()), home, nullptr, &err));
    const auto stands = [&](const std::string& f) { places::Registry R; REQUIRE(R.parse(text(f), &err)); return glm::vec3(R.all()[0].at); };
    const glm::vec3 off = stands((dir / "city-old-mill/26/road.places").generic_string()) - stands(root + "/highmill.places");
    const auto avenue = std::find_if(own.begin(), own.end(), [](const sr::Line& l) { return l.name == "avenue"; }); REQUIRE(avenue != own.end());
    float best = 1e9f, y = 0.0f;
    for (const auto& q : home[0].p) if (const float d = glm::distance(glm::vec2(q.x + off.x, q.z + off.z), glm::vec2(avenue->p[0].x, avenue->p[0].z)); d < best) { best = d; y = q.y + off.y; }
    CHECK(best < home[0].half); CHECK(std::abs(avenue->p[0].y - y) < 0.05f);
    fs::remove_all(dir, ec);
}

// (2026-12-30: Neo City's quarters, its lookout and its train are places of files; each hangs on a road of its neighbour's)
TEST_CASE("Neo City: its quarters read, and their streets begin on the road they hang on", "[sector][roads][neo]") {
    namespace fs = std::filesystem;
    const fs::path dir = "assets/sectors";
    if (!fs::exists(dir / "neo-north/roads.ways")) SKIP("run from the project's folder");
    std::string err;
    const auto text = [&](const fs::path& f) { const res::Blob b = res::read("file:" + f.generic_string()); INFO(f.generic_string()); REQUIRE(b.ok); return std::string(b.text()); };
    struct Ways { std::vector<sr::Line> l; glm::vec3 at; };
    const auto read = [&](const std::string& id) {
        Ways w; REQUIRE(sr::parse_ways(text(dir / id / "roads.ways"), w.l, nullptr, &err));
        const fs::path own = dir / id / (fs::path(id).filename().string() + ".places"), f = fs::exists(own) ? own : dir / id / "road.places";
        places::Registry R; REQUIRE(R.parse(text(f), &err)); w.at = R.all()[0].at; return w;
    };
    std::vector<Ways> home; for (int i = 1; fs::exists(dir / "city-old-mill" / std::to_string(i)); ++i) home.push_back(read("city-old-mill/" + std::to_string(i)));
    REQUIRE(home.size() > 20);
    for (const auto& [id, street] : { std::pair{ "highmill", "avenue" }, { "neo-north", "gate" }, { "neo-heights", "gate" }, { "neo-lookout", "bay" } }) {
        const Ways w = read(id); INFO(id);
        const auto s = std::find_if(w.l.begin(), w.l.end(), [&](const sr::Line& l) { return l.name == street; }); REQUIRE(s != w.l.end());
        const glm::vec3 p = s->p.front() + w.at; float best = 1e9f, y = 0.0f, half = 0.0f;
        for (const Ways& h : home) for (const sr::Line& l : h.l) for (const glm::vec3& q : l.p) if (const glm::vec3 g = q + h.at; glm::distance(glm::vec2(g.x, g.z), glm::vec2(p.x, p.z)) < best) { best = glm::distance(glm::vec2(g.x, g.z), glm::vec2(p.x, p.z)); y = g.y; half = l.half; }
        CHECK(best < half + 1.3f); CHECK(std::abs(p.y - y) < 0.25f);      // (points lie 2.5 m apart)
    }
    // the train's line is closed, goes round in minutes and stands at seven platforms: five in the city, both sides of the one under its airport
    sector_logic::Program T;
    REQUIRE(sector_logic::parse(text(dir / "neo-line/neo-line.logic"), T, &err)); REQUIRE(T.tracks.size() == 1);
    CHECK(T.tracks[0]->stops.size() == 7); CHECK(T.tracks[0]->length > 8000.0); CHECK(T.tracks[0]->round < 900.0); CHECK(T.wake > 2500.0f);
    { const sector_logic::Trains t = sector_logic::trains_of(T); CHECK(t.cars.size() == 21); CHECK(t.starts.size() == 7); CHECK(t.each == 3); CHECK(T.props.size() > 21); }      // (seven of three cars, and their doors)
    {   // under the airport its rails lie seven metres below the paving, and the station's floor there is where the people of its platforms stand
        float low = 1e9f, high = -1e9f; for (double s = 0.0; s < T.tracks[0]->length; s += 5.0) { const float y = T.tracks[0]->point(s).y; low = std::min(low, y); high = std::max(high, y); }
        CHECK(std::abs(low - (9.94f - 7.42f)) < 0.02f); CHECK(high < 45.0f);
        const std::string n = text(dir / "neo-line/airport.nav"); CHECK(n.find(" 3.44 ") != std::string::npos);
        place_package::Package p; REQUIRE(place_package::parse(text(dir / "neo-metro/place.pkg"), p, &err)); CHECK(p.levels.size() == 3);
    }
    // every lamp inside is one the game can read (a line it cannot read is passed over: the lamps in the train's cars burned nowhere until 2026-12-30, and nothing said so)
    {   int lamps = 0, riding = 0;
        for (const fs::path& root : { fs::path(dir), fs::path(dir).parent_path() / "kits" }) for (const auto& f : fs::recursive_directory_iterator(root)) if (f.path().extension() == ".col") {
            std::istringstream in(text(f.path())); std::string l;
            while (std::getline(in, l)) if (l.rfind("lightin ", 0) == 0) { place_package::RoomLamp r; INFO(f.path().string() + ": " + l); CHECK(place_package::parse_lightin(l.substr(0, l.find(" prop ")), r)); ++lamps; riding += l.find(" prop ") != std::string::npos; }
        }
        CHECK(lamps > 100); CHECK(riding == 42); }
    // one city to its people (the valley was not named so until 2026-12-30: its people and the other quarters' were never about at once), and people on every platform
    for (const char* id : { "highmill", "neo-lake", "neo-north", "neo-heights", "neo-line" }) {
        place_package::Package p; INFO(id); REQUIRE(place_package::parse(text(dir / id / "place.pkg"), p, &err));
        if (std::string(id) == "neo-line") CHECK(p.roomlights);      // (without it the lamps in its cars burn nowhere: in the tunnel one stood in the dark)
        CHECK(p.city == "neo"); CHECK(p.files_of("nav").size() == (std::string(id) == "neo-line" ? 7u : 1u));
        for (const std::string& f : p.files_of("nav")) { INFO(f); const std::string n = text(dir / id / f); const bool platform = std::string(id) == "neo-line";
            CHECK(n.find(platform ? "riders " : "villagers ") != std::string::npos); CHECK(n.find(platform ? "station " : "spot porch0 ") != std::string::npos); }      // (who stands on a platform takes the train: npc_train_ride.cpp)
        if (std::string(id) == "neo-line") continue;
        // its bays have the game's own cars: whoever stands in one can be driven (the owner, 2026-12-30: no fake cars that do not work)
        REQUIRE(p.parked.on); CHECK(p.streams[size_t(p.parked.stream)].name == "bays"); CHECK(p.levels.front().cars); CHECK(p.parked.seed > 0);
        int rows = 0, taken = 0; for (const place_package::Plot& q : p.plots) rows += p.designs[size_t(q.design)].name == "pods";
        for (int i = 0; i < 4 * rows; ++i) taken += pkg_levels::bay_taken(i + p.parked.seed, 1.0f, p.parked.take_far, p.parked.take_near);
        CHECK(rows >= 2); CHECK(taken == 3 * rows);
    }
    const std::string pods = text("assets/kits/neo/pods.col"); int bays = 0;
    for (size_t a = pods.find("\npark "); a != std::string::npos; a = pods.find("\npark ", a + 1)) ++bays;
    CHECK(bays == 4); CHECK(text("assets/kits/neo/pods.mesh").find("pod_") == std::string::npos);      // (the paints of the cars that were part of the model)
}

TEST_CASE("cut rock: a road between places as the rule reads it", "[sector][roads][cut]") {
    using namespace vibe;
    sector_roads::Line l; l.name = "road"; l.half = 4.0f;
    for (int i = 0; i <= 200; ++i) { l.p.push_back({ 2.6f * float(i), 0.1f * float(i), i % 2 ? 0.4f : 0.0f }); l.w.push_back(i > 100 ? 5.0f : 4.0f); }
    l.before = glm::vec3(-2.6f, 0.0f, 0.0f);      // (another piece before it, a place's street behind it)
    l.bores.push_back({ 200.0f, 260.0f, true, true });
    const auto to = [](glm::vec3 p) { return p + glm::vec3(1000.0f, 50.0f, -300.0f); };
    cut_roads::Road r;
    REQUIRE(cut_roads::road_of(l, "a-road", to, r));
    REQUIRE(r.p.size() == r.half.size());
    REQUIRE(r.p.size() == r.shut.size());
    CHECK(glm::distance(r.p.front(), to(l.p.front())) < 0.01f);
    CHECK(glm::distance(r.p.back(), to(l.p.back())) < 0.01f);
    for (size_t i = 1; i < r.p.size(); ++i) { const glm::vec3 d = r.p[i] - r.p[i - 1]; const float m = std::hypot(d.x, d.z); CHECK(m < cut_roads::kStep * 1.02f); CHECK(m > cut_roads::kStep * 0.9f); }
    CHECK(r.half[10] == 4.0f);
    CHECK(r.half[r.half.size() - 10] == 5.0f);
    const auto shut = [&](float m) { return r.shut[size_t(m / cut_roads::kStep)] != 0; };
    CHECK_FALSE(shut(2.0f)); CHECK_FALSE(shut(150.0f)); CHECK(shut(190.0f)); CHECK(shut(230.0f)); CHECK(shut(270.0f)); CHECK_FALSE(shut(300.0f));
    CHECK(r.shut.back() != 0);
    // every metre of it in one block, each block in the cell its first point lies in
    cut_roads::Near n; cut_roads::add(n, l, "a-road", to);
    REQUIRE(n.of.size() == 1);
    std::vector<int> times(r.p.size(), 0);
    for (const auto& [k, v] : n.blocks) for (const cut_roads::Block& b : v) {
        CHECK(b.line == -1);
        const glm::vec3& p = n.of[0].p[size_t(b.i0)];
        CHECK(cut_roads::Near::key(p.x, p.z, n.cell) == k);
        for (int i = b.i0; i < b.i1; ++i) ++times[size_t(i)];
    }
    for (size_t i = 0; i + 1 < times.size(); ++i) CHECK(times[i] == 1);
    sector_roads::Line ring = l; ring.loop = true;
    CHECK_FALSE(cut_roads::road_of(ring, "a-road", to, r));
}
